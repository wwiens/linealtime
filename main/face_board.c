// World departures: an airport board with a line for here and each chosen
// place: the city, its local time, and whether it's today, tomorrow or
// yesterday there. The flaps fall as the minutes change.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum { bg = 0x0D0D0E, caption_c = 0x6B6D73, glyph = 0xF1EEE6, today_c = 0x9FE1A6, other_c = 0xFFB15C };
enum { tile_w = 56, tile_h = 72, tile_gap = 6, group_gap = 40, rows_y = 100, row_gap = 18 };
enum { city_n = 11, time_n = 5, ampm_n = 2, day_n = 9, per_row = city_n + time_n + ampm_n + day_n };
enum { max_rows = 1 + world_max };

static flap_tile_t tiles[max_rows][per_row];
static lv_obj_t *scr;
static bool started;
static int shown_day[max_rows] = { 9, 9, 9, 9 };

static void put(flap_tile_t *t, int n, const char *text, bool right_align, bool animate)
{
    int len = (int)strlen(text), pad = right_align && len < n ? n - len : 0;
    for (int i = 0; i < n; ++i) {
        int k = i - pad;
        char c[2] = { k >= 0 && k < len ? text[k] : ' ', 0 };
        if (c[0] >= 'a' && c[0] <= 'z') c[0] -= 32;
        flap_tile_show(&t[i], c, animate);
    }
}

static void update(int minute, int second, bool changed)
{
    (void)minute;
    (void)second;
    if (!changed) return;  // it shows minutes, not seconds
    // Flip only while showing; drawn off screen, it just shows the time.
    bool animate = started && lv_screen_active() == scr;
    started = true;
    world_city_t c[max_rows];
    int n = world_cities(c, max_rows);
    for (int r = 0; r < max_rows; ++r) {
        flap_tile_t *t = tiles[r];
        char buf[16];
        if (r >= n) {  // an empty line on the board
            put(t, per_row, "", false, animate);
            continue;
        }
        put(t, city_n, c[r].name, false, animate);
        put(t + city_n, time_n, clock_format(c[r].minute, buf, sizeof buf), true, animate);
        put(t + city_n + time_n, ampm_n, clock_ampm(c[r].minute), false, animate);
        const char *day = c[r].day > 0 ? "Tomorrow" : c[r].day < 0 ? "Yesterday" : "Today";
        put(t + city_n + time_n + ampm_n, day_n, day, false, animate);
        if (shown_day[r] != c[r].day)
            for (int i = 0; i < day_n; ++i)
                flap_tile_color(&t[city_n + time_n + ampm_n + i], c[r].day ? other_c : today_c);
        shown_day[r] = c[r].day;
    }
}

static int caption(const char *text, int x, int y)
{
    lv_obj_t *l = ui_label(scr, &font_inter_semibold_14, caption_c, 4, text);
    lv_obj_set_pos(l, x, y);
    return x;
}

face_t board_create(void)
{
    scr = ui_screen(bg);
    caption("LINEAL TIME \xC2\xB7 WORLD TIME", 64, 36);
    int pitch = tile_w + tile_gap;
    int width = per_row * pitch - 4 * tile_gap + 3 * group_gap;
    int x0 = (ui_width - width) / 2;
    // Where each group starts
    int gx[4], counts[4] = { city_n, time_n, ampm_n, day_n }, x = x0;
    for (int g = 0; g < 4; ++g) {
        gx[g] = x;
        x += counts[g] * pitch - tile_gap + group_gap;
    }
    caption("CITY", gx[0], rows_y - 28);
    caption("LOCAL TIME", gx[1], rows_y - 28);
    caption("DAY", gx[3], rows_y - 28);
    for (int r = 0; r < max_rows; ++r) {
        int y = rows_y + r * (tile_h + row_gap), k = 0;
        for (int g = 0; g < 4; ++g)
            for (int i = 0; i < counts[g]; ++i, ++k)
                flap_tile_make(&tiles[r][k], scr, gx[g] + i * pitch, y, tile_w, tile_h, &font_inter_light_44);
    }
    started = false;
    return (face_t){ scr, update, NULL };
}
