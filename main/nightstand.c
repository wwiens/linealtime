// 08 · Nightstand: dim red on black from 6 PM to 8 AM, with the alarm marked.
// Shown automatically at night (see is_night() in settings.c).
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum { left = 120, span_w = 1680, start = 18 * 60, end = 32 * 60, line_y = 240 };
enum { red = 0xD9574A, dim_line = 0x2A0A08, progress_c = 0x7A2119, mark_c = 0x6E1F18,
       footer_c = 0x8A2A21 };

static lv_obj_t *progress, *alarm_tick, *alarm_row, *alarm_l, *dot, *time_l, *footer;

// Minutes from the evening before: the night can run past noon (an 11:59 alarm
// ends it at 12:29), so only times before the line's start belong to tomorrow.
static int night_minute(int minute)
{
    return minute < start ? minute + 1440 : minute;
}

static int x_for(int m)
{
    if (m < start) m = start;
    if (m > end) m = end;
    return left + (m - start) * span_w / (end - start);
}

static void draw_bell(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    float s = 20.0f / 24.0f;
    lv_draw_line_dsc_t l;
    lv_draw_line_dsc_init(&l);
    l.color = lv_color_hex(red);
    l.width = 2;
    l.round_start = l.round_end = 1;
    static const float seg[][4] = { { 6, 8, 6, 12 }, { 6, 12, 3, 17 }, { 18, 8, 18, 12 },
                                    { 18, 12, 21, 17 }, { 3, 17, 21, 17 } };
    for (int i = 0; i < 5; ++i) {
        l.p1 = (lv_point_precise_t){ a.x1 + (int)(seg[i][0] * s), a.y1 + (int)(seg[i][1] * s) };
        l.p2 = (lv_point_precise_t){ a.x1 + (int)(seg[i][2] * s), a.y1 + (int)(seg[i][3] * s) };
        lv_draw_line(layer, &l);
    }
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.color = lv_color_hex(red);
    arc.width = 2;
    arc.center = (lv_point_t){ a.x1 + (int)(12 * s), a.y1 + (int)(8 * s) };
    arc.radius = (uint16_t)(6 * s + 1);
    arc.start_angle = 180;
    arc.end_angle = 360;
    lv_draw_arc(layer, &arc);
    arc.center = (lv_point_t){ a.x1 + (int)(12 * s), a.y1 + (int)(20 * s) };
    arc.radius = (uint16_t)(2 * s + 1);
    arc.start_angle = 0;
    arc.end_angle = 180;
    lv_draw_arc(layer, &arc);
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    int now = night_minute(minute);
    int x = x_for(now);
    lv_obj_set_width(progress, x - left);
    lv_obj_set_x(dot, x - 8);

    char t[16], buf[64];
    lv_label_set_text(time_l, clock_format(minute, t, sizeof t));
    int tw = ui_text_width(time_l, t);
    int tx = x - tw / 2;
    if (tx < 24) tx = 24;
    if (tx + tw > ui_width - 24) tx = ui_width - 24 - tw;
    lv_obj_set_x(time_l, tx);

    if (alarm_on) {
        int am = night_minute(alarm_minute);
        int ax = x_for(am);
        lv_obj_remove_flag(alarm_tick, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(alarm_row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_x(alarm_tick, ax - 1);
        lv_label_set_text(alarm_l, clock_format_full(alarm_minute, t, sizeof t));
        int w = 28 + ui_text_width(alarm_l, t);
        lv_obj_set_width(alarm_row, w);
        lv_obj_set_x(alarm_row, ax - w / 2);
        // The big time sits over the alarm when they meet; hide the label then.
        // An alarm later than the line's end has no place on it.
        if ((ax - x < 160 && x - ax < 160) || am > end) lv_obj_add_flag(alarm_row, LV_OBJ_FLAG_HIDDEN);
        if (am > end) lv_obj_add_flag(alarm_tick, LV_OBJ_FLAG_HIDDEN);
        int left_min = am - now;
        if (left_min > 0) {
            char d[16];
            snprintf(buf, sizeof buf, "ALARM IN %s \xC2\xB7 TAP FOR BRIGHTNESS",
                     clock_duration(left_min, d, sizeof d));
            for (char *c = buf; *c; ++c) if (*c >= 'a' && *c <= 'z') *c -= 32;
        } else {
            snprintf(buf, sizeof buf, "GOOD MORNING");
        }
    } else {
        lv_obj_add_flag(alarm_tick, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(alarm_row, LV_OBJ_FLAG_HIDDEN);
        snprintf(buf, sizeof buf, "NO ALARM SET \xC2\xB7 TAP FOR BRIGHTNESS");
    }
    lv_label_set_text(footer, buf);
    lv_obj_set_x(footer, (ui_width - ui_text_width(footer, buf)) / 2);
}

face_t nightstand_create(void)
{
    lv_obj_t *scr = ui_screen(0x000000);

    ui_box(scr, left, line_y, span_w, 2, dim_line, 0);
    progress = ui_box(scr, left, line_y, 0, 2, progress_c, 0);
    for (int h = 18; h <= 32; h += 2) {
        char lab[4];
        snprintf(lab, sizeof lab, "%d", h % 12 ? h % 12 : 12);
        lv_obj_t *l = ui_label(scr, &font_bc_22, mark_c, 0, lab);
        lv_obj_set_pos(l, x_for(h * 60) - ui_text_width(l, lab) / 2, 262);
    }

    alarm_tick = ui_box(scr, left, 225, 2, 32, red, 0);
    alarm_row = ui_layer(scr);
    lv_obj_set_size(alarm_row, 200, 28);
    lv_obj_set_y(alarm_row, 186);
    lv_obj_t *bell = lv_obj_create(alarm_row);
    lv_obj_remove_style_all(bell);
    lv_obj_set_size(bell, 20, 20);
    lv_obj_set_pos(bell, 0, 4);
    lv_obj_add_event_cb(bell, draw_bell, LV_EVENT_DRAW_MAIN, NULL);
    alarm_l = ui_label(alarm_row, &font_bc_22, red, 0, "");
    lv_obj_set_pos(alarm_l, 28, (28 - font_bc_22.line_height) / 2);

    dot = ui_box(scr, left, 233, 16, 16, red, LV_RADIUS_CIRCLE);
    lv_obj_set_style_shadow_width(dot, 18, 0);
    lv_obj_set_style_shadow_color(dot, lv_color_hex(red), 0);
    lv_obj_set_style_shadow_opa(dot, 179, 0);

    time_l = ui_label(scr, &font_bc_light_96, red, 0, "");
    lv_obj_set_y(time_l, ui_top_lh1(&font_bc_light_96, 110, 96));

    footer = ui_label(scr, &font_bc_22, footer_c, 5, "");
    lv_obj_set_y(footer, ui_height - 64 - font_bc_22.line_height);

    return (face_t){ scr, update, NULL };
}
