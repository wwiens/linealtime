// Screen 05 · Set Time: big readout, hour/minute steppers, and a track you
// drag along the day (snaps to 5 minutes). Also used to set the alarm.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum {
    left = 64, col_w = 470, area_x = left + col_w + 72, area_w = 1856 - area_x,
    track_y = 76, track_h = 200, labels_y = 290, row_y = 376, btn_h = 64,
};
enum { bg = 0x0B0B0D, amber = 0xFFB15C, ink = 0x2A1A08, muted = 0x8E929C, text = 0xF2F3F5,
       line = 0x2A2C33, btn_bg = 0x16171B, track = 0x141519, tick = 0x3C3F47, off = 0x3A3D45 };

static lv_obj_t *scr, *title, *readout, *ampm, *fill, *handle, *knob, *cancel, *note;
static lv_obj_t *hour_labels[9], *h24_bg, *h24_knob;
static lv_obj_t *days_row, *day_btn[7], *day_lbl[7], *alarm_tog, *alarm_bg, *alarm_knob;
static int selected, weekday;
static bool alarm_mode, alarm_enabled, was_24h;
static void (*done)(bool saved);

static int track_x(int minute)
{
    return area_x + minute * area_w / 1440;
}

static void set_switch(lv_obj_t *bgobj, lv_obj_t *knobobj, bool on)
{
    lv_obj_set_style_bg_color(bgobj, lv_color_hex(on ? amber : off), 0);
    lv_obj_set_x(knobobj, on ? 23 : 3);
}

static void show(void)
{
    char buf[8];
    lv_label_set_text(readout, clock_format(selected, buf, sizeof buf));
    lv_label_set_text(ampm, clock_ampm(selected));
    lv_obj_set_x(ampm, left + ui_text_width(readout, buf) + 12);
    ui_set_opa(readout, alarm_mode && !alarm_enabled ? 102 : LV_OPA_COVER);

    int x = track_x(selected);
    lv_obj_set_width(fill, x - area_x);
    lv_obj_set_x(handle, x - 3);
    lv_obj_set_x(knob, x - 32);

    set_switch(h24_bg, h24_knob, clock_24h);
    set_switch(alarm_bg, alarm_knob, alarm_enabled);

    for (int d = 0; d < 7; ++d) {
        bool on = d == weekday;
        lv_obj_set_style_bg_color(day_btn[d], lv_color_hex(on ? amber : btn_bg), 0);
        lv_obj_set_style_text_color(day_lbl[d], lv_color_hex(on ? ink : text), 0);
    }

    for (int i = 0; i < 9; ++i) {
        int h = i * 3;
        char l[8];
        if (clock_24h) snprintf(l, sizeof l, "%02d:00", h % 24);
        else if (h == 12) snprintf(l, sizeof l, "Noon");
        else snprintf(l, sizeof l, "%d %s", h % 12 ? h % 12 : 12, h % 24 < 12 ? "am" : "pm");
        lv_label_set_text(hour_labels[i], l);
        int w = ui_text_width(hour_labels[i], l);
        int x0 = area_x + h * area_w / 24;
        lv_obj_set_x(hour_labels[i], i == 0 ? x0 : i == 8 ? x0 - w : x0 - w / 2);
    }
}

static void step(lv_event_t *e)
{
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    selected = ((selected + delta) % 1440 + 1440) % 1440;
    show();
}

static void drag(lv_event_t *e)
{
    (void)e;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    int rel = p.x - area_x;
    if (rel < 0) rel = 0;
    if (rel > area_w) rel = area_w;
    int slot = (rel * 288 + area_w / 2) / area_w;  // 5-minute steps
    if (slot >= 288) slot = 287;
    selected = slot * 5;
    show();
}

static void toggle_24h(lv_event_t *e)
{
    (void)e;
    clock_24h = !clock_24h;
    show();
}

static void toggle_alarm(lv_event_t *e)
{
    (void)e;
    alarm_enabled = !alarm_enabled;
    show();
}

static void pick_day(lv_event_t *e)
{
    weekday = (int)(intptr_t)lv_event_get_user_data(e);
    show();
}

static void finish(lv_event_t *e)
{
    bool save = (bool)(intptr_t)lv_event_get_user_data(e);
    if (save) {
        if (alarm_mode) {
            alarm_minute = selected;
            alarm_on = alarm_enabled;
        } else {
            clock_set(selected, weekday);
        }
        settings_save();
    } else {
        clock_24h = was_24h;
    }
    if (done) done(save);
}

static lv_obj_t *switch_button(int x, const char *label, lv_obj_t **sw_bg, lv_obj_t **sw_knob,
                               lv_event_cb_t cb)
{
    int tw = ui_font_text_width(&font_inter_18, 0, label);
    lv_obj_t *b = ui_button(scr, x, row_y, 22 + 46 + 14 + tw + 22, btn_h, btn_bg, line, 14);
    *sw_bg = ui_box(b, 21, (btn_h - 26) / 2 - 1, 46, 26, off, 13);
    *sw_knob = ui_box(*sw_bg, 3, 3, 20, 20, 0xFFFFFF, LV_RADIUS_CIRCLE);
    lv_obj_t *l = ui_label(b, &font_inter_18, text, 0, label);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 22 + 46 + 14 - 1, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    return b;
}

static void stepper(int x, const char *name, int delta)
{
    lv_obj_set_pos(ui_label(scr, &font_inter_15, muted, 0, name), x, 237);
    for (int k = 0; k < 2; ++k) {
        lv_obj_t *b = ui_button(scr, x + k * 86, 263, 76, 64, btn_bg, line, 14);
        lv_obj_center(ui_label(b, &font_inter_30, text, 0, k ? "+" : "\xE2\x88\x92"));
        lv_obj_add_event_cb(b, step, LV_EVENT_CLICKED, (void *)(intptr_t)(k ? delta : -delta));
    }
}

lv_obj_t *set_time_create(void (*on_done)(bool saved))
{
    done = on_done;
    scr = ui_screen(bg);

    // Left column
    title = ui_label(scr, &font_inter_18, muted, 4, "SET TIME");
    lv_obj_set_pos(title, left, 40);
    int top = ui_top_lh1(&font_bc_light_150, 78, 135);
    readout = ui_label(scr, &font_bc_light_150, amber, 0, "");
    lv_obj_set_pos(readout, left, top);
    ampm = ui_label(scr, &font_bc_40, muted, 0, "");
    lv_obj_set_y(ampm, ui_top_for_baseline(&font_bc_40, ui_baseline(&font_bc_light_150, top)));
    stepper(left, "Hour", 60);
    stepper(left + 162 + 28, "Minute", 1);

    // Track
    lv_obj_t *hint = ui_label(scr, &font_inter_18, muted, 0,
                              "Drag anywhere along the day \xE2\x80\x94 snaps to 5 minutes");
    lv_obj_set_pos(hint, area_x, 40);
    note = ui_label(scr, &font_inter_18, muted, 0, "");
    lv_obj_set_y(note, 40);

    lv_obj_t *tr = ui_box(scr, area_x, track_y, area_w, track_h, track, 18);
    lv_obj_add_flag(tr, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_set_style_clip_corner(tr, true, 0);
    lv_obj_add_event_cb(tr, drag, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(tr, drag, LV_EVENT_PRESSING, NULL);
    fill = ui_box(tr, 0, 0, 0, track_h, amber, 0);
    lv_obj_set_style_bg_opa(fill, 41, 0);
    for (int i = 0; i <= 96; ++i) {
        int h = i % 12 == 0 ? 40 : i % 4 == 0 ? 24 : 10;
        int x = i * area_w / 96;
        ui_box(tr, x >= area_w - 1 ? area_w - 2 : x, track_h - h, 2, h, tick, 0);
    }
    handle = ui_box(scr, area_x, track_y - 8, 6, track_h + 16, amber, 3);
    lv_obj_set_style_shadow_width(handle, 24, 0);
    lv_obj_set_style_shadow_color(handle, lv_color_hex(amber), 0);
    lv_obj_set_style_shadow_opa(handle, 204, 0);
    knob = ui_box(scr, area_x - 32, track_y + track_h / 2 - 32, 64, 64, amber, LV_RADIUS_CIRCLE);
    // Left/right chevrons (the design's 24-unit icon drawn at 28 px).
    static lv_point_precise_t left_chev[] = { { 10, 7 }, { 3, 14 }, { 10, 21 } };
    static lv_point_precise_t right_chev[] = { { 18, 7 }, { 25, 14 }, { 18, 21 } };
    for (int k = 0; k < 2; ++k) {
        lv_obj_t *l = lv_line_create(knob);
        lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
        lv_line_set_points(l, k ? right_chev : left_chev, 3);
        lv_obj_set_pos(l, 18, 18);
        lv_obj_set_style_line_width(l, 3, 0);
        lv_obj_set_style_line_rounded(l, true, 0);
        lv_obj_set_style_line_color(l, lv_color_hex(ink), 0);
    }

    for (int i = 0; i < 9; ++i) {
        hour_labels[i] = ui_label(scr, &font_inter_17, muted, 0, "");
        lv_obj_set_y(hour_labels[i], labels_y);
    }

    // Bottom row: 24-hour toggle, weekday (or alarm on/off), Cancel, Save
    lv_obj_t *t24 = switch_button(area_x, "24-hour", &h24_bg, &h24_knob, toggle_24h);
    int after_toggle = area_x + lv_obj_get_style_width(t24, 0) + 14;
    alarm_tog = switch_button(after_toggle, "Alarm on", &alarm_bg, &alarm_knob, toggle_alarm);

    int sw = ui_font_text_width(&font_inter_semibold_18, 0, "Save") + 80;
    int cw = ui_font_text_width(&font_inter_18, 0, "Cancel") + 60;
    lv_obj_t *save = ui_button(scr, 1856 - sw, row_y, sw, btn_h, amber, 0, 14);
    lv_obj_set_style_bg_color(save, lv_color_hex(0xE89A45), LV_STATE_PRESSED);
    lv_obj_center(ui_label(save, &font_inter_semibold_18, ink, 0, "Save"));
    lv_obj_add_event_cb(save, finish, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    cancel = ui_button(scr, 1856 - sw - 14 - cw, row_y, cw, btn_h, bg, line, 14);
    lv_obj_center(ui_label(cancel, &font_inter_18, 0xC9CCD3, 0, "Cancel"));
    lv_obj_add_event_cb(cancel, finish, LV_EVENT_CLICKED, (void *)(intptr_t)0);

    // Weekday picker between the toggle and Cancel
    int dw = 84, dg = 8, total = 7 * dw + 6 * dg;
    int dx = after_toggle + (1856 - sw - 14 - cw - 28 - after_toggle - total) / 2;
    days_row = ui_layer(scr);
    for (int d = 0; d < 7; ++d) {
        day_btn[d] = ui_button(days_row, dx + d * (dw + dg), row_y, dw, btn_h, btn_bg, line, 14);
        day_lbl[d] = ui_label(day_btn[d], &font_inter_18, text, 0, weekday_short[d]);
        lv_obj_center(day_lbl[d]);
        lv_obj_add_event_cb(day_btn[d], pick_day, LV_EVENT_CLICKED, (void *)(intptr_t)d);
    }
    return scr;
}

static void open_common(bool alarm, bool allow_cancel)
{
    alarm_mode = alarm;
    was_24h = clock_24h;
    if (allow_cancel) lv_obj_remove_flag(cancel, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(cancel, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(title, alarm ? "SET ALARM" : "SET TIME");
    const char *n = alarm ? "Nightstand mode runs from 10 PM until 30 min after the alarm"
                          : "Manual time \xC2\xB7 pick today's weekday below";
    lv_label_set_text(note, n);
    lv_obj_set_x(note, area_x + area_w - ui_text_width(note, n));
    if (alarm) {
        lv_obj_add_flag(days_row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(alarm_tog, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(days_row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(alarm_tog, LV_OBJ_FLAG_HIDDEN);
    }
    show();
    lv_screen_load(scr);
}

void set_time_open(bool allow_cancel)
{
    selected = clock_is_set() ? clock_minute() : 12 * 60;
    weekday = clock_is_set() ? clock_weekday() : 0;
    open_common(false, allow_cancel);
}

void alarm_open(void)
{
    selected = alarm_minute;
    alarm_enabled = alarm_on;
    open_common(true, true);
}
