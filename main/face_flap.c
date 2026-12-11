// Face 07 · Split-Flap: a departure board. Each character is a pair of flaps
// split across the middle; when it changes, the top flap falls to show the
// new character.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum { bg = 0x0D0D0E, glyph = 0xF1EEE6, caption_c = 0x6B6D73 };
enum { big_w = 200, big_h = 320, big_y = 80, small_w = 90, small_h = 150 };
typedef flap_tile_t tile_t;

enum { t_h1, t_h2, t_m1, t_m2, t_s1, t_s2, t_d1, t_d2, t_d3, t_ap1, t_ap2, t_n1, t_n2, t_mo1, t_mo2, t_mo3,
       tile_count };
static tile_t tiles[tile_count];
static lv_obj_t *scr;
static bool started;

static void show_chars(int first, int n, const char *text, bool animate)
{
    size_t len = strlen(text);
    for (int i = 0; i < n; ++i) {
        char c[2] = { i < (int)len ? text[i] : ' ', 0 };  // past the end: blank tiles
        flap_tile_show(&tiles[first + i], c, animate);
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
    flap_tile_make(&tiles[t_h1], scr, x, big_y, big_w, big_h, big);
    flap_tile_make(&tiles[t_h2], scr, x + big_w + 16, big_y, big_w, big_h, big);
    int colon = x + 2 * big_w + 16 + 20;
    ui_box(scr, colon, big_y + 105, 22, 22, glyph, LV_RADIUS_CIRCLE);
    ui_box(scr, colon, big_y + big_h - 127, 22, 22, glyph, LV_RADIUS_CIRCLE);
    int mx = colon + 22 + 20;
    flap_tile_make(&tiles[t_m1], scr, mx, big_y, big_w, big_h, big);
    flap_tile_make(&tiles[t_m2], scr, mx + big_w + 16, big_y, big_w, big_h, big);
    int sx = mx + 2 * big_w + 16 + 44, sy = big_y + big_h - small_h;
    flap_tile_make(&tiles[t_s1], scr, sx, sy, small_w, small_h, small);
    flap_tile_make(&tiles[t_s2], scr, sx + small_w + 10, sy, small_w, small_h, small);

    int rx = 1340, gap = 10;
    for (int i = 0; i < 3; ++i) flap_tile_make(&tiles[t_d1 + i], scr, rx + i * (small_w + gap), big_y, small_w, small_h, small);
    for (int i = 0; i < 2; ++i)
        flap_tile_make(&tiles[t_ap1 + i], scr, rx + 320 + i * (small_w + gap), big_y, small_w, small_h, small);
    for (int i = 0; i < 2; ++i) flap_tile_make(&tiles[t_n1 + i], scr, rx + i * (small_w + gap), sy, small_w, small_h, small);
    for (int i = 0; i < 3; ++i)
        flap_tile_make(&tiles[t_mo1 + i], scr, rx + 220 + i * (small_w + gap), sy, small_w, small_h, small);

    int cy = big_y + big_h + 22;
    caption("HOURS", x, 2 * big_w + 16, cy);
    caption("MINUTES", mx, 2 * big_w + 16, cy);
    caption("SECONDS", sx, 2 * small_w + 10, cy);
    lv_obj_t *l = ui_label(scr, &font_inter_semibold_14, caption_c, 4, "LINEAL TIME \xC2\xB7 LOCAL TIME");
    lv_obj_set_pos(l, x, 36);

    started = false;
    return (face_t){ scr, update, NULL };
}
