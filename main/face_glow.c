// Face 03 · Glow Columns: 24 hour tiles; events fill the tiles they cover
// with a glow, and a white line marks now.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum {
    left = 64, right = 1856, span_w = right - left, gap = 8,
    labels_bottom = 120, tile_top = 134, tile_h = 252, inner_top = 44, inner_side = 7,
    inner_bottom = 10, footer_top = 404,
};
enum { bg = 0x07080B, tile_bg = 0x101219, tile_line = 0x1B1E27, stripe_a = 0x161922,
       stripe_b = 0x12141B, num_c = 0x6E7484, sub = 0x8A90A0, soft = 0xA9AEBB, text = 0xEEF0F4 };

static lv_obj_t *tiles[24], *nums[24], *inners[24], *now_line;
// One glow per event per hour it touches.
enum { max_fills = 120 };
static lv_obj_t *fills[max_fills];
static int fill_n;
static lv_obj_t *date_l, *alarm_l, *ev_layer, *time_l, *next_l, *remaining;
static int built_version = -1, built_day = -1, last_hour = -1;

static int tile_x(int h)
{
    return left + h * (span_w + gap) / 24;
}

static int tile_w(int h)
{
    return tile_x(h + 1) - tile_x(h) - gap;
}

static void draw_stripes(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(stripe_b);
    int h = lv_area_get_height(&a);
    for (int y = 6; y + 3 <= h - 6; y += 9) {
        lv_area_t s = { a.x1, a.y1 + y, a.x2, a.y1 + y + 2 };
        lv_draw_rect(layer, &d, &s);
    }
}

static void rebuild_events(const day_event_t **ev, int n, int minute)
{
    lv_obj_clean(ev_layer);
    for (int k = 0; k < fill_n; ++k) lv_obj_delete(fills[k]);
    fill_n = 0;
    for (int h = 0; h < 24; ++h) {
        int iw = tile_w(h) - 2 * inner_side;
        for (int i = 0; i < n && fill_n < max_fills; ++i) {
            int a = ev[i]->start > h * 60 ? ev[i]->start : h * 60;
            int b = ev[i]->end < (h + 1) * 60 ? ev[i]->end : (h + 1) * 60;
            if (b <= a) continue;
            int x = (a - h * 60) * iw / 60, w = (b - a) * iw / 60;
            lv_obj_t *f = ui_box(inners[h], x, 0, w > 3 ? w : 3, tile_h - inner_top - inner_bottom,
                                 ev[i]->color, 6);
            lv_obj_set_style_shadow_width(f, 26, 0);
            lv_obj_set_style_shadow_opa(f, LV_OPA_COVER, 0);
            lv_obj_set_style_shadow_color(f, lv_color_hex(ev[i]->color), 0);
            fills[fill_n++] = f;
        }
    }
    lv_obj_move_foreground(now_line);  // the line for now stays over the glows
    lv_obj_t *labels[max_day_events];
    int anchor[max_day_events];
    for (int i = 0; i < n; ++i) {
        lv_obj_t *l = labels[i] = ui_label(ev_layer, &font_inter_medium_18, ev[i]->color, 0, ev[i]->title);
        anchor[i] = left + ev[i]->start * span_w / 1440;
        lv_obj_set_pos(l, anchor[i], labels_bottom - font_inter_medium_18.line_height);
        lv_obj_set_user_data(l, (void *)(intptr_t)ev[i]->end);
    }
    ui_spread_labels(labels, labels, anchor, n, 0, right, 16);
    (void)minute;
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    int day = clock_weekday();
    const day_event_t *ev[max_day_events];
    int n = events_on(day, ev, max_day_events);
    if (built_version != events_version || built_day != day) {
        rebuild_events(ev, n, minute);
        built_version = events_version;
        built_day = day;
    }
    // Dim event labels that are over.
    uint32_t cnt = lv_obj_get_child_count(ev_layer);
    for (uint32_t i = 0; i < cnt; ++i) {
        lv_obj_t *l = lv_obj_get_child(ev_layer, i);
        ui_set_opa(l, (intptr_t)lv_obj_get_user_data(l) <= minute ? 102 : LV_OPA_COVER);
    }

    int hour = minute / 60;
    if (hour != last_hour) {
        for (int h = 0; h < 24; ++h) {
            bool cur = h == hour;
            lv_obj_set_style_text_color(nums[h], lv_color_hex(cur ? 0xFFFFFF : num_c), 0);
            lv_obj_set_style_border_color(tiles[h], cur ? lv_color_hex(0xFFFFFF) : lv_color_hex(tile_line), 0);
            lv_obj_set_style_border_opa(tiles[h], cur ? 140 : LV_OPA_COVER, 0);
            ui_set_opa(tiles[h], h < hour ? 107 : LV_OPA_COVER);
        }
        lv_obj_set_parent(now_line, inners[hour]);
        last_hour = hour;
    }
    int iw = tile_w(hour) - 2 * inner_side;
    lv_obj_set_x(now_line, (minute % 60) * iw / 60 - 1);

    char buf[96], t[16], d[16];
    lv_label_set_text(date_l, weekday_long[day]);
    lv_obj_set_x(date_l, left + ui_font_text_width(&font_inter_semibold_26, 0, "Today") + 16);
    if (alarm_on) snprintf(buf, sizeof buf, "Alarm %s", clock_format_full(alarm_minute, t, sizeof t));
    else buf[0] = 0;
    lv_label_set_text(alarm_l, buf);
    lv_obj_set_x(alarm_l, right - ui_text_width(alarm_l, buf));

    lv_label_set_text(time_l, clock_format_full(minute, t, sizeof t));
    lv_obj_set_x(next_l, left + ui_text_width(time_l, t) + 36);

    const day_event_t *now = NULL, *next = NULL;
    int left_today = 0;
    for (int i = 0; i < n; ++i) {
        if (ev[i]->start <= minute && ev[i]->end > minute && !now) now = ev[i];
        if (ev[i]->start > minute) {
            ++left_today;
            if (!next) next = ev[i];
        }
    }
    if (now) snprintf(buf, sizeof buf, "Now: %s \xC2\xB7 ends in %s", now->title,
                      clock_duration(now->end - minute, d, sizeof d));
    else if (next) snprintf(buf, sizeof buf, "Next: %s in %s", next->title,
                            clock_duration(next->start - minute, d, sizeof d));
    else snprintf(buf, sizeof buf, "Clear for the rest of the day");
    lv_label_set_text(next_l, buf);

    snprintf(buf, sizeof buf, "%d %s left today", left_today, left_today == 1 ? "event" : "events");
    lv_label_set_text(remaining, buf);
    lv_obj_set_x(remaining, right - ui_text_width(remaining, buf));
}

face_t glow_create(void)
{
    lv_obj_t *scr = ui_screen(bg);

    // Header
    int base = ui_baseline(&font_inter_semibold_26, 36 + (40 - font_inter_semibold_26.line_height) / 2);
    lv_obj_t *today = ui_label(scr, &font_inter_semibold_26, text, 0, "Today");
    lv_obj_set_pos(today, left, ui_top_for_baseline(&font_inter_semibold_26, base));
    date_l = ui_label(scr, &font_inter_20, sub, 0, "");
    lv_obj_set_y(date_l, ui_top_for_baseline(&font_inter_20, base));
    alarm_l = ui_label(scr, &font_inter_18, soft, 0, "");
    lv_obj_set_y(alarm_l, ui_top_for_baseline(&font_inter_18, base));

    ev_layer = ui_layer(scr);

    // Tiles
    for (int h = 0; h < 24; ++h) {
        int x = tile_x(h), w = tile_w(h);
        lv_obj_t *t = ui_box(scr, x, tile_top, w, tile_h, tile_bg, 10);
        lv_obj_set_style_border_width(t, 1, 0);
        lv_obj_set_style_border_color(t, lv_color_hex(tile_line), 0);
        tiles[h] = t;
        char buf[4];
        snprintf(buf, sizeof buf, "%02d", h);
        nums[h] = ui_label(t, &font_inter_medium_17, num_c, 0, buf);
        lv_obj_set_pos(nums[h], (w - 2 - ui_text_width(nums[h], buf)) / 2, 11);
        lv_obj_t *in = ui_box(t, inner_side - 1, inner_top - 1, w - 2 * inner_side,
                              tile_h - inner_top - inner_bottom, stripe_a, 6);
        lv_obj_add_event_cb(in, draw_stripes, LV_EVENT_DRAW_MAIN_END, NULL);
        lv_obj_add_flag(in, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        inners[h] = in;
    }
    now_line = ui_box(inners[0], 0, -4, 3, tile_h - inner_top - inner_bottom + 8, 0xFFFFFF, 2);
    lv_obj_set_style_shadow_width(now_line, 14, 0);
    lv_obj_set_style_shadow_color(now_line, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_shadow_opa(now_line, LV_OPA_COVER, 0);

    // Footer
    int fb = ui_baseline(&font_inter_semibold_30, footer_top);
    time_l = ui_label(scr, &font_inter_semibold_30, text, 0, "");
    lv_obj_set_pos(time_l, left, footer_top);
    next_l = ui_label(scr, &font_inter_22, soft, 0, "");
    lv_obj_set_y(next_l, ui_top_for_baseline(&font_inter_22, fb));
    remaining = ui_label(scr, &font_inter_18, sub, 0, "");
    lv_obj_set_y(remaining, ui_top_for_baseline(&font_inter_18, fb));

    built_version = built_day = last_hour = -1;
    return (face_t){ scr, update, NULL };
}
