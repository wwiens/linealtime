// Face 01 · Spectrum Ruler: 72 quarter-hour segments from 6 AM to midnight,
// lit along a hue ramp. The current segment blinks and glows.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum {
    left = 64, right = 1856, span_w = right - left,
    segs = 72, gap = 7, start_min = 6 * 60, end_min = 24 * 60,
    tick_bottom = 174, seg_top = 182, seg_h = 128, event_top = 322,
    footer_top = 411,
};
enum { bg = 0x0B0B0D, unlit = 0x18191D, tick_c = 0x4A4D55, muted = 0x8E929C,
       soft = 0xD5D7DC, text = 0xF2F3F5, label_c = 0xA4A8B1 };

static lv_obj_t *seg[segs], *hour_label[segs / 4];
static lv_obj_t *weekday, *date_line, *time_l, *ampm, *next_l, *next_rest;
static lv_obj_t *ev_layer, *ev_bar[max_day_events], *ev_label[max_day_events];
static int lit_upto = -2, current = -2, last_hour = -1, built_version = -1, built_day = -1;

static int seg_x(int i)
{
    return left + i * (span_w + gap) / segs;
}

static int hue(int i)
{
    return (i * 275 + (segs - 1) / 2) / (segs - 1);
}

static int x_for(int minute)
{
    return left + (int)((int64_t)(minute - start_min) * span_w / (end_min - start_min));
}

static void place_time(int minute)
{
    char buf[8];
    lv_label_set_text(time_l, clock_format(minute, buf, sizeof buf));
    lv_label_set_text(ampm, clock_ampm(minute));
    int aw = ui_text_width(ampm, clock_ampm(minute));
    int tw = ui_text_width(time_l, buf);
    lv_obj_set_x(ampm, right - aw);
    lv_obj_set_x(time_l, right - aw - (aw ? 10 : 0) - tw);
}

static void update(int minute, int second, bool changed)
{
    int cur = minute >= start_min ? (minute - start_min) / 15 : -1;

    if (changed) {
        if (cur != current || lit_upto != cur) {
            for (int i = 0; i < segs; ++i) {
                bool on = i <= cur;
                lv_obj_set_style_bg_color(seg[i], on ? ui_hsl(hue(i), 85, 58) : lv_color_hex(unlit), 0);
                lv_obj_set_style_shadow_width(seg[i], i == cur ? 28 : 0, 0);
                lv_obj_set_style_shadow_color(seg[i], ui_hsl(hue(i), 90, 60), 0);
                if (i != cur) ui_set_opa(seg[i], LV_OPA_COVER);
            }
            lit_upto = current = cur;
        }

        place_time(minute);
        lv_obj_set_style_text_color(time_l, cur >= 0 && cur < segs ? ui_hsl(hue(cur), 85, 66)
                                                                  : lv_color_hex(text), 0);

        int hour = minute / 60;
        if (hour != last_hour) {
            for (int i = 0; i < segs / 4; ++i)
                lv_obj_set_style_text_color(hour_label[i],
                                            lv_color_hex(6 + i == hour ? 0xFFFFFF : label_c), 0);
            last_hour = hour;
        }

        const day_event_t *ev[max_day_events];
        int day = clock_weekday();
        int n = events_on(day, ev, max_day_events);
        if (built_version != events_version || built_day != day) {
            int anchor[max_day_events];
            lv_obj_clean(ev_layer);
            for (int i = 0; i < n; ++i) {
                int x = x_for(ev[i]->start), w = x_for(ev[i]->end) - x;
                if (ev[i]->end <= start_min) { ev_bar[i] = ev_label[i] = NULL; continue; }
                if (x < left) { w -= left - x; x = left; }
                ev_bar[i] = ui_box(ev_layer, x, event_top, w > 6 ? w : 6, 6, ev[i]->color, 3);
                ev_label[i] = ui_label(ev_layer, &font_bc_20, soft, 0, ev[i]->title);
                lv_obj_set_pos(ev_label[i], x, event_top + 14);
                anchor[i] = x;
            }
            ui_spread_labels(ev_label, ev_label, anchor, n, 0, right, 16);
            built_version = events_version;
            built_day = day;
        }

        char upper[16];
        int k = 0;
        for (const char *c = weekday_long[day]; *c && k < 15; ++c) upper[k++] = (char)(*c & ~0x20);
        upper[k] = 0;
        lv_label_set_text(weekday, upper);
        int left_today = 0;
        const day_event_t *next = NULL;
        for (int i = 0; i < n; ++i) {
            const day_event_t *e = ev[i];
            if (ev_bar[i]) {
                ui_set_opa(ev_bar[i], e->end <= minute ? 89 : LV_OPA_COVER);
                ui_set_opa(ev_label[i], e->end <= minute ? 89 : LV_OPA_COVER);
            }
            if (e->start > minute) {
                ++left_today;
                if (!next) next = e;
            }
        }
        if (left_today) lv_label_set_text_fmt(date_line, "%d %s left today", left_today,
                                              left_today == 1 ? "event" : "events");
        else lv_label_set_text(date_line, "All clear for today");

        char rest[96], t[16], d[16];
        if (next) {
            snprintf(rest, sizeof rest, "\xC2\xB7 %s at %s \xE2\x80\x94 in %s", next->title,
                     clock_format_full(next->start, t, sizeof t),
                     clock_duration(next->start - minute, d, sizeof d));
        } else {
            snprintf(rest, sizeof rest, "\xC2\xB7 Nothing else today");
        }
        lv_label_set_text(next_rest, rest);
    }

    // Blink the current segment once a second.
    if (cur >= 0 && cur < segs) ui_set_opa(seg[cur], second % 2 ? 115 : LV_OPA_COVER);
}

face_t spectrum_create(void)
{
    lv_obj_t *scr = ui_screen(bg);

    // Header
    weekday = ui_label(scr, &font_bc_20, muted, 5, "");
    lv_obj_set_pos(weekday, left, 42);
    date_line = ui_label(scr, &font_bc_30, soft, 0, "");
    lv_obj_set_pos(date_line, left, 104 - font_bc_30.line_height);

    int baseline = ui_baseline(&font_bc_light_72, ui_top_lh1(&font_bc_light_72, 32, 72));
    time_l = ui_label(scr, &font_bc_light_72, text, 0, "");
    lv_obj_set_y(time_l, ui_top_lh1(&font_bc_light_72, 32, 72));
    ampm = ui_label(scr, &font_bc_26, muted, 3, "");
    lv_obj_set_y(ampm, ui_top_for_baseline(&font_bc_26, baseline));

    // Hour labels and ticks
    for (int i = 0; i < segs; ++i) {
        int x = seg_x(i);
        int tick = i % 4 == 0 ? 18 : i % 2 == 0 ? 10 : 5;
        ui_box(scr, x, tick_bottom - tick, 2, tick, tick_c, 1);
        if (i % 4 == 0) {
            int h = 6 + i / 4;
            char buf[4];
            snprintf(buf, sizeof buf, "%d", h % 12 ? h % 12 : 12);
            lv_obj_t *l = ui_label(scr, &font_bc_22, label_c, 0, buf);
            int top = ui_top_lh1(&font_bc_22, tick_bottom - tick - 6 - 22, 22);
            lv_obj_set_pos(l, x - ui_text_width(l, buf) / 2, top);
            hour_label[i / 4] = l;
        }
    }

    // Segments
    for (int i = 0; i < segs; ++i) {
        int x = seg_x(i), w = seg_x(i + 1) - x - gap;
        seg[i] = ui_box(scr, x, seg_top, w, seg_h, unlit, 3);
        lv_obj_set_style_shadow_spread(seg[i], 0, 0);
        lv_obj_set_style_shadow_opa(seg[i], LV_OPA_COVER, 0);
    }

    ev_layer = ui_layer(scr);

    // Footer
    next_l = ui_label(scr, &font_bc_24, muted, 0, "Next");
    lv_obj_set_pos(next_l, left, footer_top);
    next_rest = ui_label(scr, &font_bc_24, text, 0, "");
    lv_obj_set_pos(next_rest, left + ui_text_width(next_l, "Next "), footer_top);

    const char *hint = "SWIPE TO CHANGE FACE \xC2\xB7 SWIPE UP FOR SETTINGS";
    lv_obj_t *h = ui_label(scr, &font_bc_18, muted, 3, hint);
    lv_obj_set_pos(h, right - ui_text_width(h, hint),
                   footer_top + (font_bc_24.line_height - font_bc_18.line_height) / 2);

    lit_upto = current = -2;
    last_hour = built_version = built_day = -1;
    return (face_t){ scr, update, NULL };
}
