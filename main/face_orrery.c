// Face 10 · Orrery: the hour, minute and second as planets on tilted brass
// orbits around a glowing sun, read by where each one sits like the hands of
// a clock. Planets on the far side pass behind the sun.
#include "ui.h"
#include "fonts/fonts.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { bg = 0x080B12, brass = 0xC9A46A, dim_brass = 0x6E5B3E, text = 0xE8DCC4 };
enum { cx = 960, cy = 236, segs = 256 };
static const float pi = 3.14159265f;

typedef struct { int rx, ry, size; uint32_t color; } orbit_t;
static const orbit_t orbits[3] = {
    { 860, 196, 46, 0xE9B95E },   // hours
    { 600, 134, 32, 0x7CC6BE },   // minutes
    { 330, 74, 16, 0xF4F1EA },    // seconds
};

static lv_obj_t *scr, *rings, *sun, *planets[3], *time_l, *ampm_l, *day_l, *phase_l;

static lv_point_precise_t at(const orbit_t *o, float a)  // a: 0 at the top, clockwise
{
    return (lv_point_precise_t){ cx + o->rx * sinf(a), cy - o->ry * cosf(a) };
}

// The rings never move, so they are drawn once onto a picture of the whole
// background: hundreds of short lines are slow to draw on every refresh.
static void draw_rings(lv_layer_t *layer)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.width = 2;
    d.round_start = d.round_end = 1;
    for (int k = 0; k < 3; ++k) {
        d.color = lv_color_hex(k ? dim_brass : brass);
        d.opa = k ? 200 : 230;
        for (int i = 0; i < segs; ++i) {
            d.p1 = at(&orbits[k], 2 * pi * i / segs);
            d.p2 = at(&orbits[k], 2 * pi * (i + 1) / segs);
            lv_draw_line(layer, &d);
        }
    }
    // Hour marks on the outer ring, longer at 12, 3, 6 and 9.
    d.color = lv_color_hex(brass);
    d.width = 3;
    for (int h = 0; h < 12; ++h) {
        float a = 2 * pi * h / 12;
        orbit_t in = orbits[0], out = orbits[0];
        int len = h % 3 ? 10 : 20;
        in.rx -= len;
        in.ry -= len * in.ry / in.rx;
        out.rx += len;
        out.ry += len * out.ry / out.rx;
        d.p1 = at(&in, a);
        d.p2 = at(&out, a);
        lv_draw_line(layer, &d);
    }
}

static void place(int k, float a)
{
    const orbit_t *o = &orbits[k];
    lv_point_precise_t p = at(o, a);
    // Nearer (lower on the screen) looks a little bigger.
    float near = (1 - cosf(a)) / 2;
    int s = (int)lroundf(o->size * (0.82f + 0.36f * near));
    lv_obj_set_size(planets[k], s, s);
    lv_obj_set_pos(planets[k], (int)lroundf(p.x) - s / 2, (int)lroundf(p.y) - s / 2);
    // On the far half of the orbit it passes behind the sun.
    if (cosf(a) > 0) lv_obj_move_to_index(planets[k], lv_obj_get_index(sun));
    else lv_obj_move_to_index(planets[k], lv_obj_get_index(sun) + 1);
}

static void update(int minute, int second, bool changed)
{
    place(0, 2 * pi * (minute % 720) / 720.0f);
    place(1, 2 * pi * ((minute % 60) + second / 60.0f) / 60.0f);
    place(2, 2 * pi * second / 60.0f);
    if (!changed) return;
    char t[16];
    lv_label_set_text(time_l, clock_format(minute, t, sizeof t));
    lv_label_set_text(ampm_l, clock_ampm(minute));
    lv_obj_set_x(ampm_l, 64 + ui_text_width(time_l, t) + 10);
    char buf[24];
    snprintf(buf, sizeof buf, "%s", weekday_long[clock_weekday()]);
    for (char *p = buf; *p; ++p)
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    lv_label_set_text(day_l, buf);
    lv_obj_set_x(day_l, ui_width - 64 - ui_text_width(day_l, buf));
    const char *part = ui_part_of_day(minute);
    lv_label_set_text(phase_l, part);
    lv_obj_set_x(phase_l, ui_width - 64 - ui_text_width(phase_l, part));
}

static lv_obj_t *body(int size, uint32_t color, int glow)
{
    lv_obj_t *o = ui_box(scr, 0, 0, size, size, color, LV_RADIUS_CIRCLE);
    lv_obj_set_style_shadow_width(o, glow, 0);
    lv_obj_set_style_shadow_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_shadow_opa(o, 150, 0);
    // A lit side: lighter towards the top left.
    lv_obj_set_style_bg_grad_color(o, lv_color_mix(lv_color_hex(color), lv_color_hex(0x000000), 150), 0);
    lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0);
    return o;
}

face_t orrery_create(void)
{
    scr = ui_screen(bg);
    static lv_draw_buf_t picture;
    uint32_t stride = ui_width * 2;
    void *px = malloc(stride * ui_height);
    rings = lv_canvas_create(scr);
    lv_obj_remove_flag(rings, LV_OBJ_FLAG_CLICKABLE);
    if (px) {
        lv_draw_buf_init(&picture, ui_width, ui_height, LV_COLOR_FORMAT_RGB565, stride, px, stride * ui_height);
        lv_canvas_set_draw_buf(rings, &picture);
        lv_canvas_fill_bg(rings, lv_color_hex(bg), LV_OPA_COVER);
        lv_layer_t layer;
        lv_canvas_init_layer(rings, &layer);
        draw_rings(&layer);
        lv_canvas_finish_layer(rings, &layer);
    }

    sun = ui_box(scr, cx - 44, cy - 44, 88, 88, 0xFFC864, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_grad_color(sun, lv_color_hex(0xE07A2E), 0);
    lv_obj_set_style_bg_grad_dir(sun, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_shadow_width(sun, 90, 0);
    lv_obj_set_style_shadow_spread(sun, 8, 0);
    lv_obj_set_style_shadow_color(sun, lv_color_hex(0xFF9A3C), 0);
    lv_obj_set_style_shadow_opa(sun, 140, 0);
    for (int k = 0; k < 3; ++k) planets[k] = body(orbits[k].size, orbits[k].color, k == 2 ? 10 : 24);

    int ty = ui_height - 36 - font_jost_64.line_height;
    time_l = ui_label(scr, &font_jost_64, text, 0, "");
    lv_obj_set_pos(time_l, 64, ty);
    ampm_l = ui_label(scr, &font_jost_22, brass, 3, "");
    lv_obj_set_y(ampm_l, ui_top_for_baseline(&font_jost_22, ui_baseline(&font_jost_64, ty)));
    day_l = ui_label(scr, &font_jost_medium_24, brass, 6, "");
    lv_obj_set_y(day_l, ui_height - 92);
    phase_l = ui_label(scr, &font_jost_22, dim_brass, 2, "");
    lv_obj_set_y(phase_l, ui_height - 56);

    // A key to which planet is which, top left.
    static const char *names[3] = { "HOUR", "MINUTE", "SECOND" };
    int x = 64;
    for (int k = 0; k < 3; ++k) {
        ui_box(scr, x, 44, 12, 12, orbits[k].color, LV_RADIUS_CIRCLE);
        lv_obj_t *l = ui_label(scr, &font_jost_19, dim_brass, 3, names[k]);
        lv_obj_set_pos(l, x + 22, 50 - font_jost_19.line_height / 2);
        x += 22 + ui_text_width(l, names[k]) + 36;
    }
    return (face_t){ scr, update };
}
