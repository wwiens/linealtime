// Face 07 · Split-Flap: a departure board. Each character is a pair of flaps
// split across the middle; when it changes, the top flap falls to show the
// new character.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum { bg = 0x0D0D0E, flap_top = 0x27282B, flap_bottom = 0x1F2023, flap_dark = 0x0F1011, glyph = 0xF1EEE6,
       hinge = 0x3B3C40, caption_c = 0x6B6D73 };
enum { big_w = 200, big_h = 320, big_y = 80, small_w = 90, small_h = 150, flip_ms = 300 };

typedef struct {
    lv_obj_t *box, *top_l, *bot_l, *flap, *flap_l;
    const lv_font_t *font;
    int w, h;
    char shown[4], target[4];
} tile_t;

enum { t_h1, t_h2, t_m1, t_m2, t_s1, t_s2, t_d1, t_d2, t_d3, t_ap1, t_ap2, t_n1, t_n2, t_mo1, t_mo2, t_mo3,
       tile_count };
static tile_t tiles[tile_count];
static lv_obj_t *scr;
static bool started;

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

static void make_tile(tile_t *t, int x, int y, int w, int h, const lv_font_t *font)
{
    t->font = font;
    t->w = w;
    t->h = h;
    t->box = ui_box(scr, x, y, w, h, flap_top, w > 120 ? 14 : 9);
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

static void show(tile_t *t, const char *text, bool animate)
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

static void show_chars(int first, int n, const char *text, bool animate)
{
    size_t len = strlen(text);
    for (int i = 0; i < n; ++i) {
        char c[2] = { i < (int)len ? text[i] : ' ', 0 };  // past the end: blank tiles
        show(&tiles[first + i], c, animate);
    }
}

static void update(int minute, int second, bool changed)
{
    (void)changed;
    // Flip only while showing; drawn off screen, it just shows the time.
    bool animate = started && lv_screen_active() == scr;
    started = true;
    char t[16];
    clock_format(minute, t, sizeof t);
    if (strlen(t) == 4) memmove(t + 1, t, 5), t[0] = ' ';  // "9:41" -> " 9:41"
    char hm[5] = { t[0], t[1], t[3], t[4], 0 };
    show_chars(t_h1, 4, hm, animate);
    char s[3] = { (char)('0' + second / 10), (char)('0' + second % 10), 0 };
    show_chars(t_s1, 2, s, animate);
    char day[4];
    snprintf(day, sizeof day, "%s", weekday_short[clock_weekday()]);
    for (char *p = day; *p; ++p)
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    show_chars(t_d1, 3, day, animate);
    show_chars(t_ap1, 2, clock_ampm(minute), animate);
    int mo, dd;
    char num[3] = "", mon[4] = "";
    if (clock_date(NULL, &mo, &dd, NULL)) {
        snprintf(num, sizeof num, "%2d", dd);
        snprintf(mon, sizeof mon, "%.3s", month_long[mo - 1]);
        for (char *p = mon; *p; ++p)
            if (*p >= 'a' && *p <= 'z') *p -= 32;
    }
    show_chars(t_n1, 2, num, animate);
    show_chars(t_mo1, 3, mon, animate);
}

static void caption(const char *text, int x, int w, int y)
{
    lv_obj_t *l = ui_label(scr, &font_inter_semibold_14, caption_c, 4, text);
    lv_obj_set_pos(l, x + (w - ui_text_width(l, text) + 4) / 2, y);
}

face_t flap_create(void)
{
    scr = ui_screen(bg);
    const lv_font_t *big = &font_bc_semibold_250, *small = &font_bc_semibold_96;
    int x = 80;
    make_tile(&tiles[t_h1], x, big_y, big_w, big_h, big);
    make_tile(&tiles[t_h2], x + big_w + 16, big_y, big_w, big_h, big);
    int colon = x + 2 * big_w + 16 + 20;
    ui_box(scr, colon, big_y + 105, 22, 22, glyph, LV_RADIUS_CIRCLE);
    ui_box(scr, colon, big_y + big_h - 127, 22, 22, glyph, LV_RADIUS_CIRCLE);
    int mx = colon + 22 + 20;
    make_tile(&tiles[t_m1], mx, big_y, big_w, big_h, big);
    make_tile(&tiles[t_m2], mx + big_w + 16, big_y, big_w, big_h, big);
    int sx = mx + 2 * big_w + 16 + 44, sy = big_y + big_h - small_h;
    make_tile(&tiles[t_s1], sx, sy, small_w, small_h, small);
    make_tile(&tiles[t_s2], sx + small_w + 10, sy, small_w, small_h, small);

    int rx = 1340, gap = 10;
    for (int i = 0; i < 3; ++i) make_tile(&tiles[t_d1 + i], rx + i * (small_w + gap), big_y, small_w, small_h, small);
    for (int i = 0; i < 2; ++i)
        make_tile(&tiles[t_ap1 + i], rx + 320 + i * (small_w + gap), big_y, small_w, small_h, small);
    for (int i = 0; i < 2; ++i) make_tile(&tiles[t_n1 + i], rx + i * (small_w + gap), sy, small_w, small_h, small);
    for (int i = 0; i < 3; ++i)
        make_tile(&tiles[t_mo1 + i], rx + 220 + i * (small_w + gap), sy, small_w, small_h, small);

    int cy = big_y + big_h + 22;
    caption("HOURS", x, 2 * big_w + 16, cy);
    caption("MINUTES", mx, 2 * big_w + 16, cy);
    caption("SECONDS", sx, 2 * small_w + 10, cy);
    lv_obj_t *l = ui_label(scr, &font_inter_semibold_14, caption_c, 4, "LINEAL TIME \xC2\xB7 LOCAL TIME");
    lv_obj_set_pos(l, x, 36);

    started = false;
    return (face_t){ scr, update, NULL };
}
