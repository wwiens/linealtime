// Face 04 · Daylight Band: the whole day as a sky gradient from night through
// sunrise, noon and sunset. Past hours are shaded and a glowing line marks now.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

// Today's sun times for the chosen time zone's city (see sky.c); the band is
// repainted when they change.
static int sunrise = 6 * 60 + 30, sunset = 18 * 60 + 30, painted_rise = -1, painted_set = -1;
static lv_obj_t *canvas;

enum {
    left = 64, right = 1856, span_w = right - left,
    header_bottom = 96, labels_bottom = 144, band_top = 154, band_h = 190,
    now_top = 140, now_h = 218, hours_top = 360, sun_top = 396,
};
enum { bg = 0x0A0D14, text = 0xEEF1F6, sub = 0x8C94A6, label_c = 0xD4D9E3, hour_c = 0x7F889B,
       sun_c = 0xF4C978 };

static lv_obj_t *phrase, *date_l, *time_l, *shade, *now_line, *ev_layer, *band_ev, *sun_layer, *band_clip;
static int built_version = -1, built_day = -1;

static int x_for(int minute)
{
    return minute * span_w / 1440;
}

typedef struct { int minute; uint32_t color; } stop_t;

static void paint_band(void)
{
    // The design's CSS gradient, with stops in minutes of the day.
    const int sr = sunrise, ss = sunset, mid = (sunrise + sunset) / 2;
    stop_t stops[] = {
        { 0, 0x0B1530 }, { sr - 96, 0x101C3E }, { sr, 0xE38E7B }, { sr + 84, 0xA9CFEF },
        { mid, 0xC7E4FA }, { ss - 96, 0xA9CFEF }, { ss - 24, 0xF1C06A }, { ss, 0xDB6F58 },
        { ss + 60, 0x4A3A7A }, { ss + 132, 0x101C3E }, { 1440, 0x0B1530 },
    };
    const int nstops = sizeof stops / sizeof stops[0];
    // Short days and late sunsets squeeze the stops: keep them in order and in the day.
    for (int i = 0; i < nstops; ++i) {
        int lo = i ? stops[i - 1].minute : 0;
        if (stops[i].minute < lo) stops[i].minute = lo;
        if (stops[i].minute > 1440) stops[i].minute = 1440;
    }
    stops[nstops - 1].minute = 1440;
    painted_rise = sunrise;
    painted_set = sunset;
    for (int x = 0; x < span_w; ++x) {
        int m = x * 1440 / span_w;
        int i = 0;
        while (i < nstops - 2 && m >= stops[i + 1].minute) ++i;
        int a = stops[i].minute, b = stops[i + 1].minute;
        int f = b > a ? (m - a) * 255 / (b - a) : 0;
        if (f < 0) f = 0;
        if (f > 255) f = 255;
        lv_color_t c = lv_color_mix(lv_color_hex(stops[i + 1].color), lv_color_hex(stops[i].color), f);
        for (int y = 0; y < band_h; ++y) lv_canvas_set_px(canvas, x, y, c, LV_OPA_COVER);
    }
}

static void draw_sun_icon(lv_event_t *e)
{
    // Sunrise/sunset glyph: horizon, half sun and three rays (24-unit grid).
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    float s = 22.0f / 24.0f;
    lv_draw_line_dsc_t l;
    lv_draw_line_dsc_init(&l);
    l.color = lv_color_hex(sun_c);
    l.width = 2;
    l.round_start = l.round_end = 1;
    static const float seg[][4] = { { 3, 18, 21, 18 }, { 12, 4, 12, 7 }, { 4.9f, 8.9f, 7, 11 },
                                    { 19.1f, 8.9f, 17, 11 } };
    for (int i = 0; i < 4; ++i) {
        l.p1 = (lv_point_precise_t){ a.x1 + (int)(seg[i][0] * s), a.y1 + (int)(seg[i][1] * s) };
        l.p2 = (lv_point_precise_t){ a.x1 + (int)(seg[i][2] * s), a.y1 + (int)(seg[i][3] * s) };
        lv_draw_line(layer, &l);
    }
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.color = lv_color_hex(sun_c);
    arc.width = 2;
    arc.center = (lv_point_t){ a.x1 + (int)(12 * s), a.y1 + (int)(18 * s) };
    arc.radius = (uint16_t)(5 * s + 1);
    arc.start_angle = 180;
    arc.end_angle = 360;
    lv_draw_arc(layer, &arc);
}

static void sun_label(lv_obj_t *parent, int minute, const char *what)
{
    char t[16], buf[32];
    snprintf(buf, sizeof buf, "%s %s", what, clock_format_full(minute, t, sizeof t));
    lv_obj_t *row = ui_layer(parent);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 24);
    lv_obj_t *icon = lv_obj_create(row);
    lv_obj_remove_style_all(icon);
    lv_obj_set_size(icon, 22, 22);
    lv_obj_add_event_cb(icon, draw_sun_icon, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_t *l = ui_label(row, &font_inter_18, sun_c, 0, buf);
    lv_obj_set_pos(l, 30, (22 - font_inter_18.line_height) / 2);
    int w = 30 + ui_text_width(l, buf);
    lv_obj_set_pos(row, left + x_for(minute) - w / 2, sun_top);
    lv_obj_set_user_data(row, (void *)(intptr_t)minute);
}

static void rebuild(int minute)
{
    (void)minute;
    int day = clock_weekday();
    const day_event_t *ev[max_day_events];
    int n = events_on(day, ev, max_day_events);
    lv_obj_clean(ev_layer);
    lv_obj_clean(band_ev);
    lv_obj_clean(sun_layer);  // re-made so 12/24-hour and sun time changes show
    sun_label(sun_layer, sunrise, "Sunrise");
    sun_label(sun_layer, sunset, "Sunset");
    lv_obj_t *rows[max_day_events], *texts[max_day_events];
    int anchor[max_day_events];
    for (int i = 0; i < n; ++i) {
        int x = x_for(ev[i]->start), w = x_for(ev[i]->end) - x;
        lv_obj_t *blk = ui_box(band_ev, x, 0, w, band_h, 0xFFFFFF, 0);
        lv_obj_set_style_bg_opa(blk, 41, 0);
        lv_obj_set_style_border_side(blk, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(blk, 2, 0);
        lv_obj_set_style_border_color(blk, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_opa(blk, 179, 0);

        lv_obj_t *row = rows[i] = ui_layer(ev_layer);
        lv_obj_set_size(row, LV_SIZE_CONTENT, font_inter_18.line_height);
        anchor[i] = left + x;
        lv_obj_set_pos(row, anchor[i], labels_bottom - font_inter_18.line_height);
        ui_box(row, 0, (font_inter_18.line_height - 10) / 2, 10, 10, 0xFFFFFF, LV_RADIUS_CIRCLE);
        lv_obj_t *l = texts[i] = ui_label(row, &font_inter_18, label_c, 0, ev[i]->title);
        lv_obj_set_x(l, 18);
        lv_obj_set_user_data(row, (void *)(intptr_t)ev[i]->end);
    }
    ui_spread_labels(rows, texts, anchor, n, 18, right, 16);
    built_version = events_version;
    built_day = day;
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    sky_sun_times(&sunrise, &sunset);  // the date or the time zone may have changed
    if (sunrise != painted_rise || sunset != painted_set) {
        paint_band();
        lv_obj_invalidate(band_clip);
        built_version = -1;  // move the sunrise and sunset labels too
    }
    if (built_version != events_version || built_day != clock_weekday()) rebuild(minute);

    uint32_t cnt = lv_obj_get_child_count(ev_layer);
    for (uint32_t i = 0; i < cnt; ++i) {
        lv_obj_t *r = lv_obj_get_child(ev_layer, i);
        ui_set_opa(r, (intptr_t)lv_obj_get_user_data(r) <= minute ? 115 : LV_OPA_COVER);
    }

    int x = x_for(minute);
    lv_obj_set_width(shade, x);
    lv_obj_set_x(now_line, left + x - 2);

    char buf[64], d[16], t[16];
    if (minute < sunrise) snprintf(buf, sizeof buf, "Sunrise in %s", clock_duration(sunrise - minute, d, sizeof d));
    else if (minute < sunset - 60) snprintf(buf, sizeof buf, "Daylight \xC2\xB7 sunset in %s", clock_duration(sunset - minute, d, sizeof d));
    else if (minute < sunset) snprintf(buf, sizeof buf, "Golden hour \xC2\xB7 sunset in %s", clock_duration(sunset - minute, d, sizeof d));
    else snprintf(buf, sizeof buf, "After dark \xC2\xB7 sunrise in %s", clock_duration(1440 - minute + sunrise, d, sizeof d));
    lv_label_set_text(phrase, buf);

    lv_label_set_text(time_l, clock_format_full(minute, t, sizeof t));
    int tw = ui_text_width(time_l, t);
    lv_obj_set_x(time_l, right - tw);
    lv_label_set_text(date_l, weekday_long[clock_weekday()]);
    lv_obj_set_x(date_l, right - tw - 18 - ui_text_width(date_l, weekday_long[clock_weekday()]));
}

face_t daylight_create(void)
{
    lv_obj_t *scr = ui_screen(bg);

    phrase = ui_label(scr, &font_inter_light_44, text, 0, "");
    lv_obj_set_pos(phrase, left, header_bottom - font_inter_light_44.line_height);
    int base = ui_baseline(&font_inter_44, header_bottom - font_inter_44.line_height);
    time_l = ui_label(scr, &font_inter_44, text, 0, "");
    lv_obj_set_y(time_l, header_bottom - font_inter_44.line_height);
    date_l = ui_label(scr, &font_inter_20, sub, 0, "");
    lv_obj_set_y(date_l, ui_top_for_baseline(&font_inter_20, base));

    ev_layer = ui_layer(scr);

    // The band: a painted gradient inside a rounded clip.
    lv_obj_t *clip = band_clip = ui_box(scr, left, band_top, span_w, band_h, 0x0B1530, 22);
    lv_obj_set_style_clip_corner(clip, true, 0);
    canvas = lv_canvas_create(clip);
    lv_obj_remove_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_draw_buf_t *buf = lv_draw_buf_create(span_w, band_h, LV_COLOR_FORMAT_RGB565, 0);
    lv_canvas_set_draw_buf(canvas, buf);
    sky_sun_times(&sunrise, &sunset);
    paint_band();
    shade = ui_box(clip, 0, 0, 0, band_h, 0x06080D, 0);
    lv_obj_set_style_bg_opa(shade, 140, 0);
    band_ev = ui_layer(clip);

    now_line = ui_box(scr, left, now_top, 4, now_h, 0xFFFFFF, 2);
    lv_obj_set_style_shadow_width(now_line, 22, 0);
    lv_obj_set_style_shadow_color(now_line, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_shadow_opa(now_line, 230, 0);

    // Hour labels
    for (int i = 0; i <= 8; ++i) {
        int h = i * 3;
        char lab[12];
        if (h == 12) snprintf(lab, sizeof lab, "Noon");
        else if (h % 24 == 0) snprintf(lab, sizeof lab, "Midnight");
        else snprintf(lab, sizeof lab, "%d %s", h % 12, h < 12 ? "am" : "pm");
        lv_obj_t *l = ui_label(scr, &font_inter_18, hour_c, 0, lab);
        int w = ui_text_width(l, lab), x = left + x_for(h * 60);
        lv_obj_set_pos(l, i == 0 ? x : i == 8 ? x - w : x - w / 2, hours_top);
    }

    sun_layer = ui_layer(scr);

    built_version = built_day = -1;
    return (face_t){ scr, update, NULL };
}
