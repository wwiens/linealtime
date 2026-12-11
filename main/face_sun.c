// Face 08 · Sun Arc: a landscape with the sun (or moon, at night) crossing the
// sky on a real arc from today's sunrise to sunset. The sky's colour follows
// the sun, and a faint trail marks where it has been since dawn.
#include "ui.h"
#include "fonts/fonts.h"
#include <math.h>
#include <stdio.h>

enum { horizon = 372, arc_left = 150, arc_right = 1770, arc_top = 92, trail_dots = 64 };
static const float pi = 3.14159265f;

static lv_obj_t *scr, *hills, *sun, *moon, *dots[trail_dots + 1], *time_l, *ampm_l, *left_l, *rise_l, *set_l,
    *day_l;
static int sun_alt_x100;  // how high the sun is, -100 (deep night) .. 100 (noon), for the colours

typedef struct { int alt; uint32_t top, low, far, near, text; } palette_t;
// Colours by the sun's height, blended between neighbours.
static const palette_t palettes[] = {
    { -100, 0x050914, 0x0D1730, 0x10172A, 0x080C17, 0xC8D2E8 },
    { -15, 0x0E1A3D, 0x2A3B6A, 0x1E2742, 0x10162A, 0xD8DFF0 },
    { 5, 0x2B3F75, 0xE98A5A, 0x3B3550, 0x1F1C2E, 0xFFF3E4 },
    { 30, 0x4C86C6, 0xF2C7A0, 0x4E6378, 0x2D3A4A, 0xFFFFFF },
    { 100, 0x2F74C0, 0xA6D3F2, 0x5B7A8E, 0x34495B, 0xFFFFFF },
};

static uint32_t mix(uint32_t a, uint32_t b, int t)  // t 0..256
{
    uint32_t r = 0;
    for (int s = 0; s < 24; s += 8) {
        int ca = (a >> s) & 0xFF, cb = (b >> s) & 0xFF;
        r |= (uint32_t)(ca + (cb - ca) * t / 256) << s;
    }
    return r;
}

static palette_t palette(int alt)
{
    int n = sizeof palettes / sizeof palettes[0];
    if (alt <= palettes[0].alt) return palettes[0];
    for (int i = 1; i < n; ++i)
        if (alt <= palettes[i].alt) {
            const palette_t *a = &palettes[i - 1], *b = &palettes[i];
            int t = (alt - a->alt) * 256 / (b->alt - a->alt);
            return (palette_t){ alt, mix(a->top, b->top, t), mix(a->low, b->low, t), mix(a->far, b->far, t),
                                mix(a->near, b->near, t), mix(a->text, b->text, t) };
        }
    return palettes[n - 1];
}

// Where on the arc a fraction (0 at sunrise, 1 at sunset) of the day lies.
static lv_point_t arc_point(float f)
{
    float a = pi * f;
    return (lv_point_t){ (int)lroundf((arc_left + arc_right) / 2.0f - (arc_right - arc_left) / 2.0f * cosf(a)),
                         (int)lroundf(horizon - (horizon - arc_top) * sinf(a)) };
}

static int ridge(float x, int layer)  // two rows of hills
{
    if (layer == 0)
        return (int)(horizon - 46 + 22 * sinf(x * 0.0042f + 1.3f) + 14 * sinf(x * 0.011f) + 6 * sinf(x * 0.031f));
    return (int)(horizon + 6 + 26 * sinf(x * 0.0031f + 4.1f) + 10 * sinf(x * 0.0093f + 0.5f) +
                 4 * sinf(x * 0.027f));
}

static void draw_hills(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    palette_t p = palette(sun_alt_x100);
    for (int l = 0; l < 2; ++l) {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = lv_color_hex(l ? p.near : p.far);
        int x0 = LV_MAX(0, layer->_clip_area.x1), x1 = LV_MIN(ui_width - 1, layer->_clip_area.x2);
        for (int x = x0 & ~3; x <= x1; x += 4) {
            lv_area_t col = { x, ridge(x + 2, l), x + 3, ui_height - 1 };
            lv_draw_rect(layer, &d, &col);
        }
    }
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    int rise, set;
    bool known = sky_sun_times(&rise, &set);
    bool day = minute >= rise && minute < set;
    float f;  // through the day (or the night)
    if (day) {
        f = (float)(minute - rise) / (set - rise);
    } else {
        int night = 1440 - (set - rise);
        int since = (minute - set + 1440) % 1440;
        f = night > 0 ? (float)since / night : 0;
    }
    float h = sinf(pi * f);
    // Twilight: the colours ease in during the half hour either side of the horizon.
    int from_edge = day ? LV_MIN(minute - rise, set - minute) : -LV_MIN((rise - minute + 1440) % 1440,
                                                                       (minute - set + 1440) % 1440);
    sun_alt_x100 = day ? LV_MAX((int)(h * 100), LV_MIN(from_edge, 30)) : LV_MAX(-100, from_edge * 15 / 30 - 0);
    if (!day) sun_alt_x100 = from_edge > -30 ? from_edge / 2 : LV_MAX(-100, -15 - (-from_edge - 30));
    palette_t p = palette(sun_alt_x100);

    lv_obj_set_style_bg_color(scr, lv_color_hex(p.top), 0);
    lv_obj_set_style_bg_grad_color(scr, lv_color_hex(p.low), 0);
    lv_obj_invalidate(hills);

    lv_obj_t *body = day ? sun : moon;
    lv_obj_add_flag(day ? moon : sun, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_HIDDEN);
    lv_point_t at = arc_point(f);
    lv_obj_set_pos(body, at.x - lv_obj_get_width(body) / 2, at.y - lv_obj_get_height(body) / 2);
    // The path: faint ahead, brighter where it has been.
    for (int i = 0; i <= trail_dots; ++i) {
        float g = (float)i / trail_dots;
        lv_point_t q = arc_point(g);
        lv_obj_set_pos(dots[i], q.x - 2, q.y - 2);
        lv_obj_set_style_bg_color(dots[i], lv_color_hex(p.text), 0);
        ui_set_opa(dots[i], g <= f ? 150 : 40);
    }

    char t[16], buf[64], d[16];
    lv_label_set_text(time_l, clock_format(minute, t, sizeof t));
    lv_obj_set_style_text_color(time_l, lv_color_hex(p.text), 0);
    lv_label_set_text(ampm_l, clock_ampm(minute));
    lv_obj_set_style_text_color(ampm_l, lv_color_hex(p.text), 0);
    lv_obj_set_x(ampm_l, 64 + ui_text_width(time_l, t) + 14);
    if (day) snprintf(buf, sizeof buf, "%s of daylight left", clock_duration(set - minute, d, sizeof d));
    else snprintf(buf, sizeof buf, "Sunrise in %s", clock_duration((rise - minute + 1440) % 1440, d, sizeof d));
    if (!known) snprintf(buf, sizeof buf, "Sun times need network time");
    lv_label_set_text(left_l, buf);
    lv_obj_set_style_text_color(left_l, lv_color_hex(p.text), 0);
    lv_obj_set_x(left_l, ui_width - 64 - ui_text_width(left_l, buf));
    snprintf(buf, sizeof buf, "%s", weekday_long[clock_weekday()]);
    lv_label_set_text(day_l, buf);
    lv_obj_set_style_text_color(day_l, lv_color_hex(p.text), 0);
    lv_obj_set_x(day_l, ui_width - 64 - ui_text_width(day_l, buf));

    snprintf(buf, sizeof buf, "SUNRISE  %s", clock_format_full(rise, t, sizeof t));
    lv_label_set_text(rise_l, buf);
    snprintf(buf, sizeof buf, "SUNSET  %s", clock_format_full(set, t, sizeof t));
    lv_label_set_text(set_l, buf);
    lv_obj_set_x(set_l, ui_width - 64 - ui_text_width(set_l, buf));
}

face_t sun_create(void)
{
    scr = ui_screen(0x050914);
    lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);

    for (int i = 0; i <= trail_dots; ++i) dots[i] = ui_box(scr, 0, 0, 5, 5, 0xFFFFFF, LV_RADIUS_CIRCLE);

    sun = ui_box(scr, 0, 0, 64, 64, 0xFFD27A, LV_RADIUS_CIRCLE);
    lv_obj_set_style_shadow_width(sun, 70, 0);
    lv_obj_set_style_shadow_spread(sun, 6, 0);
    lv_obj_set_style_shadow_color(sun, lv_color_hex(0xFFB347), 0);
    lv_obj_set_style_shadow_opa(sun, 170, 0);
    moon = ui_box(scr, 0, 0, 46, 46, 0xE6EAF4, LV_RADIUS_CIRCLE);
    lv_obj_set_style_shadow_width(moon, 40, 0);
    lv_obj_set_style_shadow_color(moon, lv_color_hex(0x9FB4E0), 0);
    lv_obj_set_style_shadow_opa(moon, 120, 0);

    hills = lv_obj_create(scr);
    lv_obj_remove_style_all(hills);
    lv_obj_remove_flag(hills, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(hills, 0, horizon - 80);
    lv_obj_set_size(hills, ui_width, ui_height - (horizon - 80));
    lv_obj_add_event_cb(hills, draw_hills, LV_EVENT_DRAW_MAIN, NULL);

    time_l = ui_label(scr, &font_bc_light_96, 0xFFFFFF, 0, "");
    lv_obj_set_pos(time_l, 64, 28);
    ampm_l = ui_label(scr, &font_inter_semibold_26, 0xFFFFFF, 2, "");
    lv_obj_set_y(ampm_l, ui_top_for_baseline(&font_inter_semibold_26, ui_baseline(&font_bc_light_96, 28) - 6));
    day_l = ui_label(scr, &font_inter_semibold_18, 0xFFFFFF, 3, "");
    lv_obj_set_y(day_l, 44);
    left_l = ui_label(scr, &font_inter_22, 0xFFFFFF, 0, "");
    lv_obj_set_y(left_l, 76);
    rise_l = ui_label(scr, &font_inter_semibold_14, 0xC9CED8, 3, "");
    lv_obj_set_pos(rise_l, 64, ui_height - 44);
    set_l = ui_label(scr, &font_inter_semibold_14, 0xC9CED8, 3, "");
    lv_obj_set_y(set_l, ui_height - 44);
    return (face_t){ scr, update, NULL };
}
