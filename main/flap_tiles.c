// Split-flap tiles, shared by the Split-flap and World departures faces. Each
// character is a pair of flaps split across the middle; when it changes, the
// top flap falls to show the new character.
#include "ui.h"
#include <stdio.h>
#include <string.h>

enum { bg = 0x0D0D0E, flap_top = 0x27282B, flap_bottom = 0x1F2023, flap_dark = 0x0F1011, glyph = 0xF1EEE6,
       hinge = 0x3B3C40 };
enum { flip_ms = 300 };
typedef flap_tile_t tile_t;

// Put a character in a label so it sits in the middle of the whole tile
// (offset: where the label's holder starts within the tile).
static void place(lv_obj_t *l, tile_t *t, const char *text, int offset)
{
    lv_label_set_text(l, text);
    // Centre on a digit's actual shape (capitals are the same height).
    lv_font_glyph_dsc_t g;
    lv_font_get_glyph_dsc(t->font, &g, '0', 0);
    int base = t->h / 2 + g.box_h / 2 + g.ofs_y;
    lv_obj_set_pos(l, (t->w - ui_text_width(l, text)) / 2, ui_top_for_baseline(t->font, base) - offset);
}

static lv_obj_t *holder(lv_obj_t *parent, int y, int w, int h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, 0, y);
    lv_obj_set_size(o, w, h);
    return o;
}

void flap_tile_make(tile_t *t, lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font)
{
    t->font = font;
    t->w = w;
    t->h = h;
    t->box = ui_box(parent, x, y, w, h, flap_top, w > 120 ? 14 : 9);
    // Two shades split at the middle: the upper flap catches more light.
    lv_obj_set_style_bg_grad_dir(t->box, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_stop(t->box, 127, 0);
    lv_obj_set_style_bg_grad_stop(t->box, 128, 0);
    lv_obj_set_style_bg_grad_color(t->box, lv_color_hex(flap_bottom), 0);
    lv_obj_t *top = holder(t->box, 0, w, h / 2);
    t->top_l = ui_label(top, font, glyph, 0, "");
    lv_obj_t *bot = holder(t->box, h / 2, w, h - h / 2);
    t->bot_l = ui_label(bot, font, glyph, 0, "");
    t->flap = ui_box(t->box, 0, 0, w, h / 2, flap_top, w > 120 ? 14 : 9);
    t->flap_l = ui_label(t->flap, font, glyph, 0, "");
    lv_obj_add_flag(t->flap, LV_OBJ_FLAG_HIDDEN);
    // The split, and the hinge pins at either side.
    ui_box(t->box, 0, h / 2 - 2, w, 4, bg, 0);
    ui_box(t->box, 0, h / 2 - 9, 5, 18, hinge, 2);
    ui_box(t->box, w - 5, h / 2 - 9, 5, 18, hinge, 2);
    t->shown[0] = t->target[0] = 0;
}

static lv_color_t shade(int v)  // 0..256: how far over the flap has turned
{
    return lv_color_mix(lv_color_hex(flap_dark), lv_color_hex(flap_top), (uint8_t)(v * 200 / 256));
}

// v runs 0..512: the old top flap folds down to the split (0..256), then the
// new bottom flap unfolds from it (256..512).
static void flip_step(void *var, int32_t v)
{
    tile_t *t = var;
    if (v < 256) {
        lv_obj_set_y(t->flap, 0);
        lv_obj_set_style_transform_pivot_y(t->flap, t->h / 2, 0);
        lv_obj_set_style_transform_scale_y(t->flap, 256 - v, 0);
        lv_obj_set_style_bg_color(t->flap, shade(v), 0);
        place(t->flap_l, t, t->shown, 0);
    } else {
        lv_obj_set_y(t->flap, t->h / 2);
        lv_obj_set_style_transform_pivot_y(t->flap, 0, 0);
        lv_obj_set_style_transform_scale_y(t->flap, v - 256, 0);
        lv_obj_set_style_bg_color(t->flap, lv_color_mix(lv_color_hex(flap_bottom), lv_color_hex(flap_dark),
                                                        (uint8_t)((v - 256) * 255 / 256)), 0);
        place(t->flap_l, t, t->target, t->h / 2);
    }
}

static void flip_done(lv_anim_t *a)
{
    tile_t *t = a->var;
    lv_obj_add_flag(t->flap, LV_OBJ_FLAG_HIDDEN);
    strcpy(t->shown, t->target);
    place(t->bot_l, t, t->shown, t->h / 2);
}

void flap_tile_show(tile_t *t, const char *text, bool animate)
{
    if (!strcmp(t->target, text)) return;
    lv_anim_delete(t, NULL);
    if (strcmp(t->shown, t->target)) flip_done(&(lv_anim_t){ .var = t });  // finish the last flip
    snprintf(t->target, sizeof t->target, "%s", text);
    if (!animate) {
        strcpy(t->shown, t->target);
        place(t->top_l, t, t->shown, 0);
        place(t->bot_l, t, t->shown, t->h / 2);
        return;
    }
    // The new character is behind the top flap at once; the bottom keeps the
    // old one until the flap comes down over it.
    place(t->top_l, t, t->target, 0);
    lv_obj_remove_flag(t->flap, LV_OBJ_FLAG_HIDDEN);
    flip_step(t, 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, t);
    lv_anim_set_exec_cb(&a, flip_step);
    lv_anim_set_values(&a, 0, 512);
    lv_anim_set_duration(&a, flip_ms);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&a, flip_done);
    lv_anim_start(&a);
}

void flap_tile_color(tile_t *t, uint32_t color)
{
    lv_color_t c = lv_color_hex(color);
    lv_obj_set_style_text_color(t->top_l, c, 0);
    lv_obj_set_style_text_color(t->bot_l, c, 0);
    lv_obj_set_style_text_color(t->flap_l, c, 0);
}
