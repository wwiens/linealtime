// Sliding between faces on the ESP32-P4 board, following the finger at the
// panel's full 60 Hz.
//
// Drawing a whole screen here takes 100-450 ms, and even copying one takes
// 40 ms, so a slide can't be drawn frame by frame. Instead it never draws
// during the slide at all. The panel is portrait (480 x 1920) and the UI is
// turned 90 degrees, so one column of the clock is one row of the panel's
// memory, and the clock's left-to-right is the memory's start-to-end. Three
// screens laid end to end in memory, [previous][current][next], make a strip;
// moving the panel's read address along that strip slides the picture
// sideways, one pixel per row.
//
// The panel's DMA reads each frame from one address held in a descriptor
// (esp_lcd_panel_dpi.c in ESP-IDF 5.5). A timer rewrites that address 250
// times a second; the DMA picks up the new one at the start of each frame.
// The neighbours are drawn into the strip ahead of time; the current screen
// is copied from the panel's own frame buffer when a finger touches down.
//
// Up and down is harder: the clock's top-to-bottom runs along each panel row,
// so moving the read address by k pixels shifts every row along and makes it
// wrap into the next one. But the k pixels at the start of each row that the
// wrap reads are exactly the ones no longer shown as the old screen. So the
// incoming screen's pixels are written there, a few columns at a time as the
// slide uncovers them, and the read address does the rest. A copy of the old
// screen puts them back if the slide goes back.
//
// The driver's internals are not public, so the layout below is checked
// against what the driver does publish before anything is changed; if it
// doesn't match, sliding stays off and swipes switch instantly as before.
#include "ui.h"
#include "bsp/esp32_p4_platform.h"
#include "esp_async_memcpy.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_interface.h"
#include "esp_log.h"
#include "esp_private/dw_gdma.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "hal/dw_gdma_ll.h"
#include "hal/lcd_types.h"
#include "core/lv_refr_private.h"
#include "display/lv_display_private.h"
#include <math.h>
#include <string.h>

static const char *TAG = "slide";

enum { panel_w = 480, panel_h = 1920, row_bytes = panel_w * 2, fb_bytes = row_bytes * panel_h };
enum { side_prev, side_next };

// The start of esp_lcd_dpi_panel_t (ESP-IDF 5.5, esp_lcd_panel_dpi.c).
typedef struct {
    esp_lcd_panel_t base;
    void *bus;
    uint8_t virtual_channel;
    uint8_t cur_fb_index;
    uint8_t num_fbs;
    uint8_t *fbs[3];
    uint32_t h_pixels;
    uint32_t v_pixels;
    size_t fb_size;
    size_t bits_per_pixel;
    lcd_color_format_t in_color_format;
    lcd_color_format_t out_color_format;
    dw_gdma_channel_handle_t dma_chan;
    intr_handle_t brg_intr;
    dw_gdma_link_list_handle_t link_lists[3];
} dpi_panel_view_t;

enum { mode_idle, mode_drag, mode_settle, mode_done };

static volatile dpi_panel_view_t *dpi;
static uint8_t *strip;          // [previous][current][next], panel layout
// A screen is drawn off screen in bands of columns: each band is drawn in
// fast internal memory, then turned, and lands as one run of panel rows.
enum { band_w = 64 };
static uint16_t *band;
static lv_draw_buf_t band_buf;
static async_memcpy_handle_t copier;
static esp_timer_handle_t mover;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool available, side_ok[2], current_ok;
static volatile bool copy_done = true;
static volatile int mode, finger, result_target;
static volatile uint8_t touched;  // frame buffers whose descriptor was moved
static float settle_from, settle_speed, settle_to;
static int64_t settle_start;
static int lo, hi;              // how far the strip can show, in pixels
// Up/down slides: vdir is +1 when the picture moves down (the new screen comes
// from the top), -1 when it moves up. v_written columns of the new screen are
// in place in the current slot.
static bool vert;
static int vdir, v_written;
static uint8_t *abak;           // the screen that was showing, to put back
static struct { int64_t t; int a; } vhist[8];
static int vhist_n, stat_vwork;
// Measurements for each slide, logged when it ends.
static int64_t stat_last_move, stat_last_drag, stat_began;
static int stat_move_gap, stat_drag_gap, stat_drags, stat_switches, stat_last_fb, stat_moves;

static uint8_t *slot(int i) { return strip + (size_t)i * fb_bytes; }

static dw_gdma_lli_handle_t descriptor(int fb)
{
    return dw_gdma_link_list_get_item(dpi->link_lists[fb], 0);
}

// Show the strip shifted by pos pixels: negative shows the next screen coming
// in from the right, positive the previous one from the left.
// Point the panel at addr, whichever of its buffers it is on: if it switches
// buffers mid-slide it must not show the real one for a frame.
static void point_at(uint32_t addr)
{
    portENTER_CRITICAL_SAFE(&lock);
    int fb = dpi->cur_fb_index;
    if (fb != stat_last_fb) {
        stat_switches++;
        stat_last_fb = fb;
    }
    for (int i = 0; i < 3; ++i) dw_gdma_ll_lli_set_src_addr(descriptor(i), addr);
    touched = 7;
    portEXIT_CRITICAL_SAFE(&lock);
}

static void show(int pos)
{
    if (pos < lo) pos = lo;
    if (pos > hi) pos = hi;
    point_at((uint32_t)(slot(1) - (ptrdiff_t)pos * row_bytes));
}

// The current slot and the row either side of it, rounded out to whole cache lines.
static uint8_t *v_area(void) { return slot(1) - 1024; }
enum { v_area_bytes = fb_bytes + 2048 };

// Put columns [from, to) of the uncovered band in place: the new screen's
// pixels (put_new) or the old screen's again.
static void vwrite(int from, int to, bool put_new)
{
    if (from >= to) return;
    uint16_t *m = (uint16_t *)slot(1);
    const uint16_t *in = (const uint16_t *)slot(vdir > 0 ? 0 : 2), *old = (const uint16_t *)abak;
    int j0 = vdir > 0 ? from : panel_w - to, n = (to - from) * 2;
    for (int r = 0; r < panel_h; ++r) {
        int row = r + vdir;  // the row that wraps into panel row r
        if (put_new) memcpy(m + (ptrdiff_t)row * panel_w + j0, in + (size_t)r * panel_w + j0, n);
        else if (row >= 0 && row < panel_h) memcpy(m + (size_t)row * panel_w + j0, old + (size_t)row * panel_w + j0, n);
    }
}

// Show the picture moved k pixels down (or up, for k < 0).
static void vshow(int k)
{
    if (k < lo) k = lo;
    if (k > hi) k = hi;
    int a = (k < 0 ? -k : k) & ~3;  // the panel reads from 8-byte boundaries
    int64_t now = esp_timer_get_time();
    bool dirty = false;
    if (a > v_written) {
        vwrite(v_written, a, true);
        v_written = a;
        dirty = true;
    }
    // Columns the slide has backed off from are put back only once no frame
    // still being shown can be reading them.
    vhist[vhist_n++ % 8] = (typeof(vhist[0])){ now, a };
    int keep = a;
    for (int i = 0; i < 8; ++i)
        if (now - vhist[i].t < 40000 && vhist[i].a > keep) keep = vhist[i].a;
    if (keep < v_written) {
        vwrite(keep, v_written, false);
        v_written = keep;
        dirty = true;
    }
    if (dirty) esp_cache_msync(v_area(), v_area_bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    int work = (int)(esp_timer_get_time() - now);
    if (work > stat_vwork) stat_vwork = work;
    point_at((uint32_t)(slot(1) + (ptrdiff_t)vdir * a * 2));
}

static void restore(void)
{
    portENTER_CRITICAL_SAFE(&lock);
    for (int i = 0; i < 3; ++i)
        if (touched & (1 << i)) dw_gdma_ll_lli_set_src_addr(descriptor(i), (uint32_t)dpi->fbs[i]);
    touched = 0;
    portEXIT_CRITICAL_SAFE(&lock);
}

// A critically damped spring that starts with the finger's speed, so the
// picture carries on at the speed it was let go and eases into place.
static void move(void *arg)
{
    (void)arg;
    int64_t now = esp_timer_get_time();
    if (stat_last_move) {
        int gap = (int)(now - stat_last_move);
        if (gap > stat_move_gap) stat_move_gap = gap;
    }
    stat_last_move = now;
    stat_moves++;
    int m = mode;
    if (m == mode_drag) {
        if (vert) vshow(finger);
        else show(finger);
    } else if (m == mode_settle) {
        const float w = 20.0f;
        float t = (esp_timer_get_time() - settle_start) / 1e6f;
        float e0 = settle_from - settle_to;
        float e = (e0 + (settle_speed + w * e0) * t) * expf(-w * t);
        // Never past the target: the strip ends there.
        if ((e0 > 0 && e < 0) || (e0 < 0 && e > 0)) e = 0;
        if (fabsf(e) < 0.5f || t > 0.8f) {
            e = 0;
            mode = mode_done;
        }
        if (vert) vshow((int)lroundf(settle_to + e));
        else show((int)lroundf(settle_to + e));
    }
}

static bool on_copied(async_memcpy_handle_t h, async_memcpy_event_t *e, void *arg)
{
    (void)h, (void)e, (void)arg;
    copy_done = true;
    return false;
}

static bool check_driver(void)
{
    void *fb[3] = { 0 };
    esp_lcd_panel_handle_t panel = bsp_display_get_panel_handle();
    if (!panel || esp_lcd_dpi_panel_get_frame_buffer(panel, 3, &fb[0], &fb[1], &fb[2]) != ESP_OK) return false;
    dpi = (volatile dpi_panel_view_t *)panel;
    if (dpi->num_fbs != 3 || dpi->h_pixels != panel_w || dpi->v_pixels != panel_h || dpi->fb_size != fb_bytes ||
        dpi->bits_per_pixel != 16)
        return false;
    for (int i = 0; i < 3; ++i) {
        if (dpi->fbs[i] != fb[i] || !dpi->link_lists[i]) return false;
        dw_gdma_lli_handle_t d = descriptor(i);
        if (!d || d->sar_lo.sar0 != (uint32_t)fb[i]) return false;
    }
    return true;
}

static void start(void)
{
    if (!check_driver()) {
        ESP_LOGW(TAG, "Panel driver layout not recognised; swipes switch instantly");
        return;
    }
    strip = heap_caps_aligned_alloc(128, 3 * (size_t)fb_bytes, MALLOC_CAP_SPIRAM);
    band = heap_caps_malloc(band_w * ui_height * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!band) band = heap_caps_malloc(band_w * ui_height * 2, MALLOC_CAP_SPIRAM);
    async_memcpy_config_t cfg = ASYNC_MEMCPY_DEFAULT_CONFIG();
    // One copy at a time: each copy holds ~450 DMA descriptors in internal
    // memory until its slot is reused, so more slots would use it all up.
    cfg.backlog = 1;
    const esp_timer_create_args_t targs = { .callback = move, .name = "slide" };
    if (!strip || !band || esp_async_memcpy_install_gdma_axi(&cfg, &copier) != ESP_OK ||
        esp_timer_create(&targs, &mover) != ESP_OK) {
        ESP_LOGW(TAG, "Not enough memory to slide; swipes switch instantly");
        return;
    }
    available = true;
    abak = heap_caps_aligned_alloc(128, fb_bytes, MALLOC_CAP_SPIRAM);
    ESP_LOGI(TAG, "Sliding between faces is on%s", abak ? ", up and down too" : "; up and down switch instantly");
}

bool slide_available(void)
{
    static bool tried;
    if (!tried) {
        tried = true;
        start();
    }
    return available;
}

void slide_forget(void)
{
    side_ok[side_prev] = side_ok[side_next] = false;
}

bool slide_has(int side) { return available && side_ok[side]; }

// Wait for the copy in flight, if any (one takes about 40 ms).
static bool wait_copy(int64_t us)
{
    int64_t t0 = esp_timer_get_time();
    while (!copy_done && esp_timer_get_time() - t0 < us) {}
    return copy_done;
}

// Draw a screen into the strip, turned to the panel's way round: the UI's
// (x, y) is the panel's row x, column 479 - y. This is what lv_snapshot does,
// a band of columns at a time.
static void draw_into(uint16_t *dst, lv_obj_t *screen)
{
    lv_display_t *disp = lv_obj_get_display(screen);
    lv_obj_update_layout(screen);
    for (int x0 = 0; x0 < ui_width; x0 += band_w) {
        lv_area_t a = { x0, 0, x0 + band_w - 1, ui_height - 1 };
        lv_draw_buf_init(&band_buf, band_w, ui_height, LV_COLOR_FORMAT_RGB565, band_w * 2, band,
                         band_w * ui_height * 2);
        lv_layer_t layer;
        lv_layer_init(&layer);
        layer.draw_buf = &band_buf;
        layer.buf_area = a;
        layer.color_format = LV_COLOR_FORMAT_RGB565;
        layer._clip_area = a;
        layer.phy_clip_area = a;
        lv_display_t *disp_old = lv_refr_get_disp_refreshing();
        lv_layer_t *layer_old = disp->layer_head;
        disp->layer_head = &layer;
        lv_refr_set_disp_refreshing(disp);
        lv_obj_redraw(&layer, screen);
        while (layer.draw_task_head) {
            lv_draw_dispatch_wait_for_request();
            lv_draw_dispatch();
        }
        disp->layer_head = layer_old;
        lv_refr_set_disp_refreshing(disp_old);
        for (int bx = 0; bx < band_w; ++bx) {
            uint16_t *row = dst + (size_t)(x0 + bx) * panel_w + panel_w - 1;
            const uint16_t *col = band + bx;
            for (int y = 0; y < ui_height; ++y, col += band_w) row[-y] = *col;
        }
    }
    esp_cache_msync(dst, fb_bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
}

void slide_prepare(int side, lv_obj_t *screen)
{
    if (!available || !wait_copy(200000)) return;  // the slot may still be being copied from
    int64_t t0 = esp_timer_get_time();
    draw_into((uint16_t *)slot(side == side_prev ? 0 : 2), screen);
    side_ok[side] = true;
    ESP_LOGD(TAG, "Drew the %s face in %lld ms", side == side_prev ? "previous" : "next",
             (esp_timer_get_time() - t0) / 1000);
}

// After a slide to one side, the screen that was showing becomes the
// neighbour on the other side: keep it rather than draw it again.
void slide_keep_current_as(int side)
{
    if (!available || !wait_copy(200000)) return;
    copy_done = false;
    esp_err_t err = esp_async_memcpy(copier, slot(side == side_prev ? 0 : 2), slot(1), fb_bytes, on_copied, NULL);
    if (err != ESP_OK) {
        copy_done = true;
        ESP_LOGW(TAG, "Copy of the old face didn't start: %s", esp_err_to_name(err));
        return;
    }
    side_ok[side] = wait_copy(200000);
}

// A finger is down: copy what the panel shows now, ready to slide it.
// A finger came down while the slide was still landing: put it in place now.
void slide_finish_now(void)
{
    if (mode != mode_settle) return;
    esp_timer_stop(mover);
    mode = mode_done;
    if (vert) vshow(settle_to);
    else show(settle_to);
}

// After a slide finished early, the face it landed on is already drawn in the
// strip: use that as the copy of the screen instead of waiting on the panel.
void slide_adopt(int side)
{
    if (!available || !wait_copy(100000)) return;
    copy_done = false;
    esp_err_t err = esp_async_memcpy(copier, slot(1), slot(side == side_prev ? 0 : 2), fb_bytes, on_copied, NULL);
    current_ok = err == ESP_OK;
    if (!current_ok) {
        copy_done = true;
        ESP_LOGW(TAG, "Copy of the new face didn't start: %s", esp_err_to_name(err));
    }
}

void slide_touch(void)
{
    if (!available || mode != mode_idle || !wait_copy(100000)) return;
    copy_done = false;
    esp_err_t err = esp_async_memcpy(copier, slot(1), dpi->fbs[dpi->cur_fb_index], fb_bytes, on_copied, NULL);
    if (err != ESP_OK) {
        copy_done = true;  // leaves the copy unusable: the drag will switch instantly
        current_ok = false;
        ESP_LOGW(TAG, "Copy of the screen didn't start: %s", esp_err_to_name(err));
        return;
    }
    current_ok = true;
}

bool slide_drag(int dx)
{
    if (!available) return false;
    if (mode == mode_idle) {
        if (!current_ok || !wait_copy(100000)) {
            ESP_LOGW(TAG, "Can't slide: the copy of the screen %s", current_ok ? "took too long" : "failed");
            return false;
        }
        lo = side_ok[side_next] ? -ui_width : 0;
        hi = side_ok[side_prev] ? ui_width : 0;
        finger = dx;
        stat_began = esp_timer_get_time();
        stat_last_move = stat_last_drag = 0;
        stat_move_gap = stat_drag_gap = stat_drags = stat_switches = stat_moves = 0;
        stat_last_fb = dpi->cur_fb_index;
        mode = mode_drag;
        esp_timer_start_periodic(mover, 4000);
    }
    finger = dx;
    int64_t now = esp_timer_get_time();
    if (stat_last_drag) {
        int gap = (int)(now - stat_last_drag);
        if (gap > stat_drag_gap) stat_drag_gap = gap;
    }
    stat_last_drag = now;
    stat_drags++;
    return true;
}

bool slide_vertical_available(void) { return slide_available() && abak; }

// Start sliding up or down to a screen (already loaded but not drawn).
bool slide_vstart(int dir, lv_obj_t *screen)
{
    if (!slide_vertical_available() || mode != mode_idle) return false;
    if (!current_ok || !wait_copy(100000)) {
        ESP_LOGW(TAG, "Can't slide: the copy of the screen %s", current_ok ? "took too long" : "failed");
        return false;
    }
    int64_t t0 = esp_timer_get_time();
    // Keep the old screen while the new one is drawn on the far side of it.
    copy_done = false;
    if (esp_async_memcpy(copier, abak, slot(1), fb_bytes, on_copied, NULL) != ESP_OK) {
        copy_done = true;
        return false;
    }
    side_ok[side_prev] = side_ok[side_next] = false;  // both get written over
    vdir = dir;
    draw_into((uint16_t *)slot(dir > 0 ? 0 : 2), screen);
    if (!wait_copy(100000)) return false;
    esp_cache_msync(abak, fb_bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    esp_cache_msync(v_area(), v_area_bytes, ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    ESP_LOGD(TAG, "Drew the screen to slide %s in %lld ms", dir > 0 ? "down" : "up",
             (esp_timer_get_time() - t0) / 1000);
    vert = true;
    v_written = 0;
    memset(vhist, 0, sizeof vhist);
    lo = dir > 0 ? 0 : -ui_height;
    hi = dir > 0 ? ui_height : 0;
    finger = 0;
    stat_began = esp_timer_get_time();
    stat_last_move = stat_last_drag = 0;
    stat_move_gap = stat_drag_gap = stat_drags = stat_switches = stat_moves = stat_vwork = 0;
    stat_last_fb = dpi->cur_fb_index;
    mode = mode_drag;
    esp_timer_start_periodic(mover, 4000);
    return true;
}

void slide_release(int pos, float speed)
{
    if (mode != mode_drag) return;
    // Where it would come to rest if it coasted a little: past halfway goes on.
    int span = vert ? ui_height : ui_width;
    float coast = pos + speed * 0.12f;
    int target = coast < -span / 2 && lo < 0 ? -span : coast > span / 2 && hi > 0 ? span : 0;
    if (speed > 8000) speed = 8000;
    if (speed < -8000) speed = -8000;
    settle_from = pos < lo ? lo : pos > hi ? hi : pos;
    settle_speed = speed;
    settle_to = target;
    result_target = target;
    settle_start = esp_timer_get_time();
    mode = mode_settle;
}

int slide_result(void)
{
    if (mode != mode_done) return slide_moving;
    return result_target < 0 ? slide_to_next : result_target > 0 ? slide_to_prev : slide_back;
}

bool slide_busy(void) { return mode != mode_idle; }

// The real screen has been drawn into the panel's frame buffers: point the
// panel back at them.
void slide_end(void)
{
    esp_timer_stop(mover);
    int was = mode;
    mode = mode_idle;
    restore();
    if (was == mode_idle) return;
    ESP_LOGD(TAG, "%s %d ms: %d finger updates (longest gap %d ms), %d panel moves (longest gap %d ms, "
             "longest %d us), %d buffer switches, ended %s",
             vert ? "up/down slide" : "slide",
             (int)((esp_timer_get_time() - stat_began) / 1000), stat_drags, stat_drag_gap / 1000, stat_moves,
             stat_move_gap / 1000, stat_vwork, stat_switches,
             !result_target ? "back" : vert ? "on the new screen" : result_target < 0 ? "next" : "previous");
    vert = false;
}

void slide_log(const char *what, int ms)
{
    ESP_LOGD(TAG, "%s %d ms", what, ms);
}

