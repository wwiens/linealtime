// Face 07 · Week Strip: Monday to Sunday as rows from 6 AM to midnight, with
// today highlighted and a line marking now.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum {
    left = 64, names_w = 110, area_x = left + names_w + 20, area_w = 1856 - area_x,
    top = 30, labels_h = 28, rows_top = top + labels_h + 6, row_h = 50, row_gap = 6,
    start_min = 6 * 60, end_min = 24 * 60,
};
enum { bg = 0x0B0B0D, row_bg = 0x141519, today_bg = 0x1D1F25, past_c = 0x6E7380,
       future_c = 0xC9CCD3, label_c = 0x8E929C };

static lv_obj_t *names[7], *dots[7], *rows[7], *now_line, *now_dot;
static int built_version = -1, built_day = -1;

static int x_for(int minute)
{
    if (minute < start_min) minute = start_min;
    if (minute > end_min) minute = end_min;
    return (minute - start_min) * area_w / (end_min - start_min);
}

static void rebuild(int today)
{
    for (int d = 0; d < 7; ++d) {
        bool is_today = d == today;
        lv_obj_t *r = rows[d];
        lv_obj_clean(r);
        lv_obj_set_style_bg_color(r, lv_color_hex(is_today ? today_bg : row_bg), 0);
        ui_set_opa(r, d < today ? 102 : LV_OPA_COVER);
        lv_obj_set_style_text_color(names[d], lv_color_hex(is_today ? 0xFFFFFF : d < today ? past_c : future_c), 0);
        lv_obj_set_style_text_font(names[d], is_today ? &font_inter_semibold_18 : &font_inter_18, 0);
        lv_obj_set_style_bg_opa(dots[d], is_today ? LV_OPA_COVER : LV_OPA_TRANSP, 0);

        const day_event_t *ev[max_day_events];
        int n = events_on(d, ev, max_day_events);
        for (int i = 0; i < n; ++i) {
            if (ev[i]->end <= start_min) continue;
            int x = x_for(ev[i]->start), w = x_for(ev[i]->end) - x;
            if (w < 4) w = 4;
            lv_obj_t *b = ui_box(r, x, 7, w, row_h - 14, ev[i]->color, 7);
            if (w >= area_w * 45 / 1000) {
                lv_obj_t *l = ui_label(b, &font_inter_semibold_14, 0x0B0B0D, 0, ev[i]->title);
                lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
                lv_obj_set_width(l, w - 20);
                lv_obj_set_pos(l, 10, (row_h - 14 - font_inter_semibold_14.line_height) / 2);
            }
        }
    }
    built_version = events_version;
    built_day = today;
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    int today = clock_weekday();
    if (built_version != events_version || built_day != today) rebuild(today);
    int x = area_x + x_for(minute);
    lv_obj_set_x(now_line, x - 1);
    lv_obj_set_pos(now_dot, x - 7, rows_top + today * (row_h + row_gap) + row_h / 2 - 7);
}

face_t week_create(void)
{
    lv_obj_t *scr = ui_screen(bg);

    for (int d = 0; d < 7; ++d) {
        int y = rows_top + d * (row_h + row_gap);
        dots[d] = ui_box(scr, left, y + row_h / 2 - 4, 8, 8, 0xFFFFFF, LV_RADIUS_CIRCLE);
        names[d] = ui_label(scr, &font_inter_18, future_c, 0, weekday_short[d]);
        lv_obj_set_pos(names[d], left + 18, y + (row_h - font_inter_18.line_height) / 2);
        rows[d] = ui_box(scr, area_x, y, area_w, row_h, row_bg, 10);
        lv_obj_set_style_clip_corner(rows[d], false, 0);
    }

    static const int marks[] = { 6, 9, 12, 15, 18, 21, 24 };
    for (int i = 0; i < 7; ++i) {
        int h = marks[i];
        char lab[12];
        if (h == 12) snprintf(lab, sizeof lab, "Noon");
        else if (h == 24) snprintf(lab, sizeof lab, "Midnight");
        else snprintf(lab, sizeof lab, "%d %s", h % 12, h < 12 ? "am" : "pm");
        lv_obj_t *l = ui_label(scr, &font_inter_16, label_c, 0, lab);
        int w = ui_text_width(l, lab), x = area_x + x_for(h * 60);
        lv_obj_set_pos(l, i == 0 ? x : i == 6 ? x - w : x - w / 2, top + 4);
    }

    now_line = ui_box(scr, area_x, top + 26, 2, ui_height - top - 26 - 30 + 6, 0xFFFFFF, 0);
    lv_obj_set_style_shadow_width(now_line, 12, 0);
    lv_obj_set_style_shadow_color(now_line, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_shadow_opa(now_line, 204, 0);
    now_dot = ui_box(scr, area_x, rows_top, 14, 14, 0xFFFFFF, LV_RADIUS_CIRCLE);

    built_version = built_day = -1;
    return (face_t){ scr, update };
}
