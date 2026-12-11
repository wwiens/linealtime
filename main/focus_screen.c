// Focus screen: opened from Settings, or by pressing and holding a face, or by
// tapping the focus pill. With no timer running it offers the two presets;
// while one runs it shows the countdown in one of two looks, Line (a bar for
// this round over a line of the whole set) or Tiles (one tile per minute,
// going dark as the minutes pass). Swipe sideways to switch looks, down to close;
// the timer keeps running behind the faces.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum { left = 64, right = 1856, top_y = 28, ctl_y = 104, ctl_h = 56 };
enum { bg = 0x0B0B0D, card_bg = 0x141519, amber = 0xFFB15C, amber_pressed = 0xE89A45, ink = 0x2A1A08,
       muted = 0x8E929C, text = 0xF2F3F5, line = 0x2A2C33, btn_bg = 0x16171B, track = 0x1D1F25,
       spent = 0x1A1C24 };
enum { idle_close_ms = 5 * 60 * 1000 };
enum { seg_count = 2 * focus_rounds, max_tiles = 50 };

static lv_obj_t *scr;
static void (*done)(void);
// Start: the two presets
static lv_obj_t *idle_box;
// Running: shared
static lv_obj_t *run_box, *phase_lbl, *pause_lbl, *look_btn[2], *look_lbl[2];
// Line look
static lv_obj_t *line_box, *big_left, *ends_lbl, *then_lbl, *bar_fill, *segs[seg_count], *seg_fill[seg_count],
                *seg_lbl[seg_count];
static int bar_w, seg_x[seg_count], seg_w[seg_count], seg_preset = -1;
// Tiles look
static lv_obj_t *tiles_box, *tiles_left, *tiles_note, *tiles[max_tiles], *tile_fill[max_tiles];
static int tiles_h, tiles_n = -1, tiles_phase = -1;
static int shown_state = -1, shown_left = -1, shown_look = -1, shown_phase = -1, shown_round = -1;

bool focus_screen_showing(void) { return scr && lv_screen_active() == scr; }

static void close_screen(void)
{
    if (done) done();
}

static void tapped_done(lv_event_t *e)
{
    (void)e;
    close_screen();
}

static void set_look(int look)
{
    focus_look = look;
    focus_screen_tick();
}

static void swiped(lv_event_t *e)
{
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (ui_swipe_taken()) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(in);
    lv_indev_wait_release(in);
    if (dir == LV_DIR_BOTTOM) close_screen();
    else if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) set_look(!focus_look);
}

static void tapped_look(lv_event_t *e)
{
    set_look((int)(intptr_t)lv_event_get_user_data(e));
}

static void tapped_preset(lv_event_t *e)
{
    focus_start((int)(intptr_t)lv_event_get_user_data(e));
    focus_screen_tick();
}

static void tapped_pause(lv_event_t *e)
{
    (void)e;
    focus_status_t s;
    focus_get(&s);
    focus_pause(s.state == focus_running);
    focus_screen_tick();
}

static void tapped_skip(lv_event_t *e)
{
    (void)e;
    focus_skip();
    focus_screen_tick();
}

static void tapped_stop(lv_event_t *e)
{
    (void)e;
    focus_stop();
    focus_screen_tick();
}

static lv_obj_t *small_button(lv_obj_t *parent, int x, const char *label, lv_event_cb_t cb, lv_obj_t **lbl,
                              int w)
{
    lv_obj_t *b = ui_button(parent, x, ctl_y, w, ctl_h, btn_bg, line, 14);
    lv_obj_t *l = ui_label(b, &font_inter_18, text, 0, label);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    if (lbl) *lbl = l;
    return b;
}

static lv_obj_t *right_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int y)
{
    lv_obj_t *l = ui_label(parent, font, color, 0, "");
    lv_obj_set_width(l, 900);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(l, right - 900, y);
    return l;
}

static uint32_t phase_color(int phase)
{
    return phase == focus_work ? focus_color : focus_break_color;
}

// "Then a 5 min break", "Then focus, round 3 of 4", "Then the set is done".
static const char *then_text(const focus_status_t *s, char *buf, size_t size)
{
    if (s->next_phase < 0) snprintf(buf, size, "Then the set is done");
    else if (s->next_phase == focus_work) snprintf(buf, size, "Then focus, round %d of %d", s->round + 1, focus_rounds);
    else snprintf(buf, size, "Then a %d min %s", s->next_minutes,
                  s->next_phase == focus_long_break ? "long break" : "break");
    return buf;
}

static const char *ends_text(const focus_status_t *s, char *buf, size_t size)
{
    if (s->state == focus_paused) {
        snprintf(buf, size, "Paused");
        return buf;
    }
    int at = (clock_minute() * 60 + clock_second() + s->left_s) / 60 % 1440;
    char t[16];
    snprintf(buf, size, "Ends %s", clock_format_full(at, t, sizeof t));
    return buf;
}

// ---- Line look ----------------------------------------------------------------------
// The set as a line: each round and break, as long as its minutes.
static void layout_segments(int preset)
{
    seg_preset = preset;
    int minutes[seg_count], total = 0;
    for (int i = 0; i < seg_count; ++i) {
        int p = i % 2 == 0 ? focus_work : i == seg_count - 1 ? focus_long_break : focus_short_break;
        minutes[i] = focus_phase_minutes(preset, p);
        total += minutes[i];
    }
    int gap = 6, room = bar_w - (seg_count - 1) * gap, x = left;
    for (int i = 0; i < seg_count; ++i) {
        int w = i == seg_count - 1 ? left + bar_w - x : room * minutes[i] / total;
        seg_x[i] = x;
        seg_w[i] = w;
        lv_obj_set_pos(segs[i], x, 352);
        lv_obj_set_width(segs[i], w);
        uint32_t c = phase_color(i % 2 == 0 ? focus_work : focus_short_break);
        lv_obj_set_style_bg_color(seg_fill[i], lv_color_hex(c), 0);
        const char *name = i % 2 == 0 ? NULL : i == seg_count - 1 ? "Long break" : "Break";
        char buf[16];
        if (!name) snprintf(buf, sizeof buf, "Round %d", i / 2 + 1);
        lv_label_set_text(seg_lbl[i], name ? name : buf);
        lv_obj_set_pos(seg_lbl[i], x, 378);
        // Hidden where it wouldn't fit under its piece of the line.
        bool fits = ui_text_width(seg_lbl[i], lv_label_get_text(seg_lbl[i])) <= w;
        if (fits) lv_obj_remove_flag(seg_lbl[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(seg_lbl[i], LV_OBJ_FLAG_HIDDEN);
        x += w + gap;
    }
}

static void show_line(const focus_status_t *s)
{
    if (seg_preset != s->preset) layout_segments(s->preset);
    uint32_t c = phase_color(s->phase);
    int done_w = s->total_s ? (int)((int64_t)bar_w * (s->total_s - s->left_s) / s->total_s) : 0;
    lv_obj_set_width(bar_fill, done_w < 24 && done_w > 0 ? 24 : done_w);
    lv_obj_set_style_bg_color(bar_fill, lv_color_hex(c), 0);
    // Pieces of the set: done ones dimmed, this one going, the rest empty.
    int cur = 2 * (s->round - 1) + (s->phase == focus_work ? 0 : 1);
    for (int i = 0; i < seg_count; ++i) {
        int w = i < cur ? seg_w[i] : i > cur ? 0
              : (int)((int64_t)seg_w[i] * (s->total_s - s->left_s) / (s->total_s ? s->total_s : 1));
        lv_obj_set_width(seg_fill[i], w);
        ui_set_opa(seg_fill[i], i < cur ? 110 : LV_OPA_COVER);
        lv_obj_set_style_text_color(seg_lbl[i], lv_color_hex(i == cur ? text : muted), 0);
    }
    char buf[48];
    snprintf(buf, sizeof buf, "%d:%02d", s->left_s / 60, s->left_s % 60);
    lv_label_set_text(big_left, buf);
    ui_set_opa(big_left, s->state == focus_paused ? 110 : LV_OPA_COVER);
    lv_label_set_text(ends_lbl, ends_text(s, buf, sizeof buf));
    lv_label_set_text(then_lbl, then_text(s, buf, sizeof buf));
}

// ---- Tiles look ---------------------------------------------------------------------
static void layout_tiles(int n, int phase)
{
    tiles_n = n;
    tiles_phase = phase;
    int gap = n > 30 ? 6 : 10, w = (right - left - (n - 1) * gap) / n;
    int x = left + (right - left - (n * w + (n - 1) * gap)) / 2;
    for (int i = 0; i < max_tiles; ++i) {
        if (i >= n) {
            lv_obj_add_flag(tiles[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(tiles[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(tiles[i], x + i * (w + gap), 250);
        lv_obj_set_width(tiles[i], w);
        lv_obj_set_width(tile_fill[i], w);
        lv_obj_set_style_bg_color(tile_fill[i], lv_color_hex(phase_color(phase)), 0);
    }
}

static void show_tiles(const focus_status_t *s)
{
    int n = s->total_s / 60;
    if (n > max_tiles) n = max_tiles;
    if (n < 1) n = 1;
    if (n != tiles_n || s->phase != tiles_phase) layout_tiles(n, s->phase);
    // Minutes gone go dark from the left; the minute under way drains from the top.
    int gone = s->total_s - s->left_s, whole = gone / 60, part = gone % 60;
    for (int i = 0; i < n; ++i) {
        int h = i < whole ? 0 : i > whole ? tiles_h : tiles_h * (60 - part) / 60;
        lv_obj_set_height(tile_fill[i], h);
        lv_obj_set_y(tile_fill[i], tiles_h - h);
        ui_set_opa(tile_fill[i], s->state == focus_paused ? 140 : LV_OPA_COVER);
    }
    char buf[64], a[40], b[40];
    snprintf(buf, sizeof buf, "%d:%02d", s->left_s / 60, s->left_s % 60);
    lv_label_set_text(tiles_left, buf);
    ui_set_opa(tiles_left, s->state == focus_paused ? 110 : LV_OPA_COVER);
    snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", ends_text(s, a, sizeof a), then_text(s, b, sizeof b));
    lv_label_set_text(tiles_note, buf);
}

// ---- Refresh --------------------------------------------------------------------------
void focus_screen_tick(void)
{
    if (!focus_screen_showing()) return;
    focus_status_t s;
    focus_get(&s);
    if (s.state == focus_off && lv_display_get_inactive_time(NULL) > idle_close_ms) {
        close_screen();
        return;
    }
    if (s.state == shown_state && s.left_s == shown_left && focus_look == shown_look && s.phase == shown_phase &&
        s.round == shown_round)
        return;
    shown_state = s.state;
    shown_left = s.left_s;
    shown_look = focus_look;
    shown_phase = s.phase;
    shown_round = s.round;

    bool on = s.state != focus_off;
    if (on) {
        lv_obj_add_flag(idle_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(run_box, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(idle_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(run_box, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    char buf[64];
    const char *name = s.phase == focus_work ? "FOCUS" : s.phase == focus_short_break ? "BREAK" : "LONG BREAK";
    snprintf(buf, sizeof buf, "%s%s \xC2\xB7 ROUND %d OF %d", s.state == focus_paused ? "PAUSED \xC2\xB7 " : "", name,
             s.round, focus_rounds);
    lv_label_set_text(phase_lbl, buf);
    lv_obj_set_style_text_color(phase_lbl, lv_color_hex(phase_color(s.phase)), 0);
    lv_label_set_text(pause_lbl, s.state == focus_paused ? "Resume" : "Pause");
    for (int i = 0; i < 2; ++i) {
        bool sel = i == focus_look;
        lv_obj_set_style_bg_opa(look_btn[i], sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(look_lbl[i], lv_color_hex(sel ? text : muted), 0);
    }
    if (focus_look == focus_line) {
        lv_obj_remove_flag(line_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(tiles_box, LV_OBJ_FLAG_HIDDEN);
        show_line(&s);
    } else {
        lv_obj_add_flag(line_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(tiles_box, LV_OBJ_FLAG_HIDDEN);
        show_tiles(&s);
    }
}

void focus_screen_open(void)
{
    shown_state = -1;
    lv_screen_load(scr);
    focus_screen_tick();
}

// ---- Building -------------------------------------------------------------------------
static void build_idle(void)
{
    idle_box = ui_layer(scr);
    lv_obj_set_pos(ui_label(idle_box, &font_inter_18, muted, 4, "START A FOCUS SET"), left, 120);
    int w = (right - left - 24) / 2;
    for (int i = 0; i < focus_preset_count; ++i) {
        int work = focus_phase_minutes(i, focus_work), brk = focus_phase_minutes(i, focus_short_break),
            lng = focus_phase_minutes(i, focus_long_break);
        lv_obj_t *c = ui_button(idle_box, left + i * (w + 24), 168, w, 272, card_bg, line, 20);
        lv_obj_add_event_cb(c, tapped_preset, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        char buf[64];
        snprintf(buf, sizeof buf, "%d / %d", work, brk);
        lv_obj_set_pos(ui_label(c, &font_inter_light_44, text, 0, buf), 36, 32);
        snprintf(buf, sizeof buf, "%d min focus, %d min breaks", work, brk);
        lv_obj_set_pos(ui_label(c, &font_inter_22, text, 0, buf), 36, 104);
        snprintf(buf, sizeof buf, "%d rounds, then a %d min break", focus_rounds, lng);
        lv_obj_set_pos(ui_label(c, &font_inter_18, muted, 0, buf), 36, 142);
        int sw = ui_font_text_width(&font_inter_semibold_18, 0, "Start") + 64;
        lv_obj_t *s = ui_box(c, 36, 272 - 36 - 56, sw, 56, amber, 14);
        lv_obj_remove_flag(s, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_center(ui_label(s, &font_inter_semibold_18, ink, 0, "Start"));
    }
}

static void build_running(void)
{
    run_box = ui_layer(scr);
    phase_lbl = ui_label(run_box, &font_inter_18, focus_color, 4, "");
    lv_obj_set_pos(phase_lbl, left, 120);
    // Pause, Skip and Stop, right-aligned
    static const char *const names[] = { "Pause", "Skip", "Stop" };
    lv_event_cb_t cbs[] = { tapped_pause, tapped_skip, tapped_stop };
    int bw = ui_font_text_width(&font_inter_18, 0, "Resume") + 56, x = right - 3 * bw - 2 * 12;
    for (int i = 0; i < 3; ++i) small_button(run_box, x + i * (bw + 12), names[i], cbs[i], i == 0 ? &pause_lbl : NULL, bw);

    // Line look
    line_box = ui_layer(run_box);
    big_left = ui_label(line_box, &font_bc_light_150, text, 0, "");
    lv_obj_set_pos(big_left, left - 6, 160);
    ends_lbl = right_label(line_box, &font_inter_22, text, 186);
    then_lbl = right_label(line_box, &font_inter_18, muted, 222);
    bar_w = right - left;
    ui_box(line_box, left, 292, bar_w, 24, track, 12);
    bar_fill = ui_box(line_box, left, 292, 0, 24, focus_color, 12);
    for (int i = 0; i < seg_count; ++i) {
        segs[i] = ui_box(line_box, left, 352, 10, 10, track, 5);
        lv_obj_set_style_clip_corner(segs[i], true, 0);
        seg_fill[i] = ui_box(segs[i], 0, 0, 0, 10, focus_color, 0);
        seg_lbl[i] = ui_label(line_box, &font_inter_15, muted, 0, "");
    }

    // Tiles look
    tiles_box = ui_layer(run_box);
    tiles_left = ui_label(tiles_box, &font_bc_light_96, text, 0, "");
    lv_obj_set_pos(tiles_left, left - 4, 158);
    tiles_note = right_label(tiles_box, &font_inter_22, muted, 186);
    tiles_h = 440 - 250;
    for (int i = 0; i < max_tiles; ++i) {
        tiles[i] = ui_box(tiles_box, left, 250, 10, tiles_h, spent, 6);
        lv_obj_set_style_clip_corner(tiles[i], true, 0);
        tile_fill[i] = ui_box(tiles[i], 0, 0, 10, tiles_h, focus_color, 0);
    }
}

lv_obj_t *focus_screen_create(void (*on_done)(void))
{
    done = on_done;
    scr = ui_screen(bg);
    lv_obj_add_event_cb(scr, swiped, LV_EVENT_GESTURE, NULL);
    lv_obj_set_pos(ui_label(scr, &font_inter_18, muted, 4, "FOCUS"), left, 44);
    int dw = ui_font_text_width(&font_inter_semibold_18, 0, "Done") + 80;
    lv_obj_t *b = ui_button(scr, right - dw, top_y, dw, 56, amber, 0, 14);
    lv_obj_set_style_bg_color(b, lv_color_hex(amber_pressed), LV_STATE_PRESSED);
    lv_obj_center(ui_label(b, &font_inter_semibold_18, ink, 0, "Done"));
    lv_obj_add_event_cb(b, tapped_done, LV_EVENT_CLICKED, NULL);
    const char *hint = "Swipe down to close";
    lv_obj_t *h = ui_label(scr, &font_inter_18, muted, 0, hint);
    int hx = right - dw - 28 - ui_text_width(h, hint);
    lv_obj_set_pos(h, hx, 44);

    build_idle();
    build_running();

    // Line or Tiles, beside the hint (only while a timer runs)
    static const char *const looks[] = { "Line", "Tiles" };
    int lw = ui_font_text_width(&font_inter_18, 0, "Tiles") + 48;
    lv_obj_t *seg = ui_box(run_box, hx - 32 - 2 * lw - 8, top_y, 2 * lw + 8, 56, btn_bg, 14);
    lv_obj_set_style_border_width(seg, 1, 0);
    lv_obj_set_style_border_color(seg, lv_color_hex(line), 0);
    for (int i = 0; i < 2; ++i) {
        look_btn[i] = ui_button(seg, 4 + i * lw, 4, lw, 46, line, 0, 11);
        look_lbl[i] = ui_label(look_btn[i], &font_inter_18, text, 0, looks[i]);
        lv_obj_center(look_lbl[i]);
        lv_obj_add_event_cb(look_btn[i], tapped_look, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    lv_obj_add_flag(run_box, LV_OBJ_FLAG_HIDDEN);
    return scr;
}
