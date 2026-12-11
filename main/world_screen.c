// World clock places, opened from Settings: every time zone the clock knows,
// with its time now. Tap up to three to show beside your own on the World
// bands and World departures faces. Swipe down or tap Done to go back.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <time.h>

enum { left = 64, right = 1856, cols = 5, col_gap = 16, grid_y = 160, btn_h = 62, row_gap = 12 };
enum { bg = 0x0B0B0D, card_bg = 0x141519, amber = 0xFFB15C, amber_pressed = 0xE89A45, ink = 0x2A1A08,
       muted = 0x8E929C, text = 0xF2F3F5, line = 0x2A2C33, sel_bg = 0x2B2218 };
enum { idle_close_ms = 2 * 60 * 1000 };

static lv_obj_t *scr, *count_l, *btn[tz_count], *name_l[tz_count], *time_l[tz_count], *tick_box[tz_count];
static void (*done)(void);
static int shown_minute = -1;
static bool showing;

static void close_screen(void)
{
    showing = false;
    if (done) done();
}

static void tapped_done(lv_event_t *e)
{
    (void)e;
    close_screen();
}

static void swiped(lv_event_t *e)
{
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (ui_swipe_taken() || lv_indev_get_gesture_dir(in) != LV_DIR_BOTTOM) return;
    lv_indev_wait_release(in);
    close_screen();
}

static int home_zone(void)
{
    return clock_manual && tz_chosen() ? tz_current() : -1;
}

static void refresh(void)
{
    int minute, weekday;
    clock_now(&minute, &weekday);
    int here = sky_utc_offset();
    int64_t utc = (int64_t)time(NULL);
    int n = world_choice_count(), home = home_zone();
    char buf[48], t[16];
    snprintf(buf, sizeof buf, "%d of %d chosen", n, world_max);
    lv_label_set_text(count_l, buf);
    lv_obj_set_x(count_l, right - ui_text_width(count_l, buf));
    for (int z = 0; z < tz_count; ++z) {
        bool on = world_chosen(z) && z != home, is_home = z == home;
        int m = minute + world_tz_offset(tz_zones[z].posix, utc) - here;
        int d = m < 0 ? -1 : m >= 1440 ? 1 : 0;
        m = (m % 1440 + 1440) % 1440;
        if (is_home) snprintf(buf, sizeof buf, "Here");
        else snprintf(buf, sizeof buf, "%s%s", clock_format_full(m, t, sizeof t),
                      d > 0 ? " +1" : d < 0 ? " \xE2\x88\x92" "1" : "");
        lv_label_set_text(time_l[z], buf);
        lv_obj_set_style_bg_color(btn[z], lv_color_hex(on ? sel_bg : card_bg), 0);
        lv_obj_set_style_border_color(btn[z], lv_color_hex(on ? amber : line), 0);
        lv_obj_set_style_border_width(btn[z], on ? 2 : 1, 0);
        lv_obj_set_style_text_color(name_l[z], lv_color_hex(is_home ? muted : text), 0);
        lv_obj_set_style_text_color(time_l[z], lv_color_hex(on ? amber : muted), 0);
        if (on) lv_obj_remove_flag(tick_box[z], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(tick_box[z], LV_OBJ_FLAG_HIDDEN);
    }
}

static void tapped_zone(lv_event_t *e)
{
    int z = (int)(intptr_t)lv_event_get_user_data(e);
    if (z == home_zone()) return;
    bool ok = world_toggle(z);
    // Full: say so where the count is
    lv_obj_set_style_text_color(count_l, lv_color_hex(ok ? muted : amber), 0);
    if (!ok) {
        lv_label_set_text(count_l, "Three at most: tap one to remove it first");
        lv_obj_set_x(count_l, right - ui_text_width(count_l, lv_label_get_text(count_l)));
        return;
    }
    refresh();
}

void world_screen_tick(void)
{
    if (!showing || lv_screen_active() != scr) {
        showing = false;
        return;
    }
    if (lv_display_get_inactive_time(NULL) > idle_close_ms) {
        close_screen();
        return;
    }
    if (clock_minute() != shown_minute) {
        shown_minute = clock_minute();
        refresh();
    }
}

void world_screen_open(void)
{
    showing = true;
    shown_minute = clock_minute();
    lv_obj_set_style_text_color(count_l, lv_color_hex(muted), 0);
    refresh();
    lv_screen_load(scr);
}

lv_obj_t *world_screen_create(void (*on_done)(void))
{
    done = on_done;
    scr = ui_screen(bg);
    lv_obj_add_event_cb(scr, swiped, LV_EVENT_GESTURE, NULL);
    lv_obj_set_pos(ui_label(scr, &font_inter_18, muted, 4, "WORLD CLOCK"), left, 44);
    int dw = ui_font_text_width(&font_inter_semibold_18, 0, "Done") + 80;
    lv_obj_t *b = ui_button(scr, right - dw, 28, dw, 56, amber, 0, 14);
    lv_obj_set_style_bg_color(b, lv_color_hex(amber_pressed), LV_STATE_PRESSED);
    lv_obj_center(ui_label(b, &font_inter_semibold_18, ink, 0, "Done"));
    lv_obj_add_event_cb(b, tapped_done, LV_EVENT_CLICKED, NULL);
    const char *hint = "Swipe down to go back";
    lv_obj_t *h = ui_label(scr, &font_inter_18, muted, 0, hint);
    lv_obj_set_pos(h, right - dw - 28 - ui_text_width(h, hint), 44);

    lv_obj_t *l = ui_label(scr, &font_inter_22, text, 0, "Choose up to three places to show beside your own");
    lv_obj_set_pos(l, left, 108);
    count_l = ui_label(scr, &font_inter_18, muted, 0, "");
    lv_obj_set_y(count_l, 112);

    int w = (right - left - (cols - 1) * col_gap) / cols;
    for (int z = 0; z < tz_count; ++z) {
        int x = left + (z % cols) * (w + col_gap), y = grid_y + (z / cols) * (btn_h + row_gap);
        btn[z] = ui_button(scr, x, y, w, btn_h, card_bg, line, 14);
        lv_obj_add_event_cb(btn[z], tapped_zone, LV_EVENT_CLICKED, (void *)(intptr_t)z);
        name_l[z] = ui_label(btn[z], &font_inter_18, text, 0, tz_zones[z].name);
        lv_obj_align(name_l[z], LV_ALIGN_LEFT_MID, 20, 0);
        time_l[z] = ui_label(btn[z], &font_inter_15, muted, 0, "");
        lv_obj_align(time_l[z], LV_ALIGN_RIGHT_MID, -20, 0);
        // An amber dot marks the places chosen
        tick_box[z] = ui_box(btn[z], 0, 0, 8, 8, amber, LV_RADIUS_CIRCLE);
        lv_obj_align(tick_box[z], LV_ALIGN_LEFT_MID, 8, 0);
        lv_obj_add_flag(tick_box[z], LV_OBJ_FLAG_HIDDEN);
    }
    return scr;
}
