// Face 06 · Tide Line: water fills the screen at noon and drains by midnight.
// The time floats just above the surface, and its reflection wavers in the
// water below.
#include "ui.h"
#include "fonts/fonts.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { sky_top = 0x0A1424, sky_low = 0x1D3A5C, water_top = 0x1F5A73, water_deep = 0x061620,
       crest = 0x7FB6C8, ink = 0xEAF2F8, mist = 0x8FA9BF };
enum { high_y = 212, low_y = 404, wave_h = 7, col_w = 4, margin = 24 };  // margin: room for the ripple

static lv_obj_t *scr, *time_l, *ampm_l, *water, *reflection, *state_l, *day_l;
static int surface = low_y;
static float phase;           // ripple phase, advanced by a timer while showing
static char time_text[16];

// How full the water is: 1 at noon, 0 at midnight.
static float fullness(int minute)
{
    return 0.5f + 0.5f * cosf(2 * 3.14159265f * (minute - 720) / 1440);
}

static int wave(int x)
{
    return (int)lroundf(wave_h * (0.6f * sinf(x * 0.011f + phase) + 0.4f * sinf(x * 0.027f - phase * 1.7f)));
}

// The water: a deep gradient with a moving crest along the top, drawn in
// narrow columns so the surface can follow the wave.
static void draw_water(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int base = a.y1 + 2 * wave_h;  // the calm level within the object
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(water_top);
    d.bg_grad.dir = LV_GRAD_DIR_VER;
    d.bg_grad.stops_count = 2;
    d.bg_grad.stops[0].color = lv_color_hex(water_top);
    d.bg_grad.stops[0].frac = 0;
    d.bg_grad.stops[0].opa = LV_OPA_COVER;
    d.bg_grad.stops[1].color = lv_color_hex(water_deep);
    d.bg_grad.stops[1].frac = 255;
    d.bg_grad.stops[1].opa = LV_OPA_COVER;
    lv_area_t body = { a.x1, base + wave_h, a.x2, a.y2 };
    lv_draw_rect(layer, &d, &body);
    lv_draw_rect_dsc_t c;
    lv_draw_rect_dsc_init(&c);
    c.bg_color = lv_color_hex(water_top);
    lv_draw_rect_dsc_t hl;
    lv_draw_rect_dsc_init(&hl);
    hl.bg_color = lv_color_hex(crest);
    int x0 = LV_MAX(a.x1, layer->_clip_area.x1), x1 = LV_MIN(a.x2, layer->_clip_area.x2);
    for (int x = x0 - (x0 - a.x1) % col_w; x <= x1; x += col_w) {
        int top = base + wave(x);
        lv_area_t col = { x, top, x + col_w - 1, base + wave_h };
        lv_draw_rect(layer, &c, &col);
        hl.bg_opa = (lv_opa_t)(110 + 60 * sinf(x * 0.004f + phase * 0.5f));
        lv_area_t line = { x, top, x + col_w - 1, top + 1 };
        lv_draw_rect(layer, &hl, &line);
    }
}

// The reflection: the time drawn upside down one row at a time, each row
// nudged sideways by the ripple and fading with depth.
static void draw_reflection(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    const lv_font_t *f = &font_bc_light_150;
    int h = f->line_height, w = lv_area_get_width(&a) - 2 * margin;
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.font = f;
    d.text = time_text;
    d.color = lv_color_hex(0xBFD8E6);
    lv_area_t clip = layer->_clip_area;
    for (int r = 0; r < h && a.y1 + r <= a.y2; ++r) {
        lv_area_t row = { a.x1, a.y1 + r, a.x2, a.y1 + r };
        lv_area_t c = { LV_MAX(row.x1, clip.x1), LV_MAX(row.y1, clip.y1), LV_MIN(row.x2, clip.x2),
                        LV_MIN(row.y2, clip.y2) };
        if (c.x1 > c.x2 || c.y1 > c.y2) continue;
        int src = h - 1 - r;  // the mirrored row of the text
        float depth = (float)r / h;
        d.opa = (lv_opa_t)(120 * (1 - depth) * (1 - depth));
        if (d.opa < 4) continue;
        int dx = (int)lroundf((1.5f + 4.5f * depth) * sinf(r * 0.2f + phase * 2.2f));
        lv_area_t at = { a.x1 + margin + dx, a.y1 + r - src, a.x1 + margin + dx + w - 1, a.y1 + r - src + h - 1 };
        layer->_clip_area = c;
        lv_draw_label(layer, &d, &at);
    }
    layer->_clip_area = clip;
}

static void ripple(lv_timer_t *t)
{
    (void)t;
    if (lv_screen_active() != scr) return;
    phase += 0.12f;
    lv_obj_invalidate(reflection);
    lv_area_t band;
    lv_obj_get_coords(water, &band);
    band.y2 = band.y1 + 4 * wave_h;
    lv_obj_invalidate_area(water, &band);
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    float f = fullness(minute);
    surface = (int)lroundf(low_y - f * (low_y - high_y));
    lv_obj_set_pos(water, 0, surface - 2 * wave_h);
    lv_obj_set_height(water, ui_height - surface + 2 * wave_h);

    clock_format(minute, time_text, sizeof time_text);
    lv_label_set_text(time_l, time_text);
    const lv_font_t *tf = &font_bc_light_150;
    int tw = ui_text_width(time_l, time_text);
    const char *ap = clock_ampm(minute);
    int aw = *ap ? ui_text_width(ampm_l, ap) + 18 : 0;
    int x = (ui_width - tw - aw) / 2;
    // The digits' baseline sits a little above the water.
    int base = surface - 16;
    int top = ui_top_for_baseline(tf, base);
    lv_obj_set_pos(time_l, x, top);
    lv_label_set_text(ampm_l, ap);
    lv_obj_set_pos(ampm_l, x + tw + 18, ui_top_for_baseline(&font_inter_semibold_30, base - 8));
    // Mirror about the waterline: row k above it shows k below.
    lv_obj_set_pos(reflection, x - margin, 2 * surface - (top + tf->line_height));
    lv_obj_set_size(reflection, tw + 2 * margin, tf->line_height);

    const char *state = minute < 720 ? "RISING \xC2\xB7 HIGH TIDE AT NOON" : "FALLING \xC2\xB7 LOW TIDE AT MIDNIGHT";
    lv_label_set_text(state_l, state);
    char buf[40];
    snprintf(buf, sizeof buf, "%s \xC2\xB7 %d%% FULL", weekday_long[clock_weekday()], (int)lroundf(f * 100));
    for (char *p = buf; *p; ++p)
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    lv_label_set_text(day_l, buf);
    lv_obj_set_x(day_l, ui_width - 64 - ui_text_width(day_l, buf));
}

face_t tide_create(void)
{
    scr = ui_screen(sky_top);
    lv_obj_set_style_bg_grad_color(scr, lv_color_hex(sky_low), 0);
    lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);

    state_l = ui_label(scr, &font_inter_semibold_14, mist, 3, "");
    lv_obj_set_pos(state_l, 64, 40);
    day_l = ui_label(scr, &font_inter_semibold_14, mist, 3, "");
    lv_obj_set_y(day_l, 40);

    time_l = ui_label(scr, &font_bc_light_150, ink, 0, "");
    ampm_l = ui_label(scr, &font_inter_semibold_30, ink, 2, "");

    water = lv_obj_create(scr);
    lv_obj_remove_style_all(water);
    lv_obj_remove_flag(water, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(water, ui_width);
    lv_obj_add_event_cb(water, draw_water, LV_EVENT_DRAW_MAIN, NULL);

    reflection = lv_obj_create(scr);
    lv_obj_remove_style_all(reflection);
    lv_obj_remove_flag(reflection, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(reflection, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(reflection, draw_reflection, LV_EVENT_DRAW_MAIN, NULL);

    lv_timer_create(ripple, 110, NULL);
    return (face_t){ scr, update };
}
