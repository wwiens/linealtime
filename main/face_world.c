// World bands: a 24-hour line for here and each chosen place, lined up on
// this clock's day so that one line marks now through all of them. Each hour
// is shaded by what it is there: night, daylight, or working hours (9 to 5,
// Monday to Friday). A green line under each place marks the hours you're
// both working, and one above them all the hours everyone is. Hours already
// gone here are dimmed.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum { left = 64, right = 1856, bar_x = 540, bar_w = right - bar_x, rows_top = 104, rows_bottom = 452,
       row_h = 74, bar_h = 54, cells = 26, name_x = 250 };
enum { bg = 0x0B0B0D, text = 0xF2F3F5, muted = 0x8E929C, amber = 0xFFB15C, green = 0x7EE08A,
       night = 0x111318, day = 0x2A3754, work = 0x3F7FD9, night_t = 0x4A4F5A, day_t = 0xA3B0C8,
       work_t = 0xF2F3F5 };
enum { max_rows = 1 + world_max, slots = 48 };

typedef struct {
    lv_obj_t *box, *time, *ampm, *name, *note, *bar, *cell[cells], *cell_l[cells], *past, *shared[4];
} row_t;
static row_t rows[max_rows];
static lv_obj_t *scr, *overlap_l, *overlap_marks[slots / 2], *now_line, *now_dot;

static int x_at(int minute)  // minute of this clock's day -> x on the bars
{
    return bar_x + minute * bar_w / 1440;
}

static void show_row(row_t *r, const world_city_t *c, int y, int now)
{
    lv_obj_remove_flag(r->box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_y(r->box, y);
    char buf[48];
    lv_label_set_text(r->time, clock_format(c->minute, buf, sizeof buf));
    lv_label_set_text(r->ampm, clock_ampm(c->minute));
    lv_obj_set_x(r->ampm, ui_text_width(r->time, buf) + 8);
    lv_label_set_text(r->name, c->name);
    // "Here", or the day there and how far ahead or behind it is
    if (c->home) snprintf(buf, sizeof buf, "Here \xC2\xB7 %s", weekday_short[c->weekday]);
    else {
        int s = c->shift < 0 ? -c->shift : c->shift;
        char off[16];
        if (s % 60) snprintf(off, sizeof off, "%s%d:%02d", c->shift < 0 ? "\xE2\x88\x92" : "+", s / 60, s % 60);
        else snprintf(off, sizeof off, "%s%d h", c->shift < 0 ? "\xE2\x88\x92" : "+", s / 60);
        snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", c->day > 0 ? "Tomorrow" : c->day < 0 ? "Yesterday" : "Today", off);
        if (!c->shift) snprintf(buf, sizeof buf, "Today \xC2\xB7 same time");
    }
    lv_label_set_text(r->note, buf);
    lv_obj_set_style_text_color(r->note, lv_color_hex(c->day ? amber : muted), 0);

    // The hours there, lined up on this clock's day. Hour h (counted from
    // midnight there on this clock's date) starts at h * 60 - shift here.
    int first = (c->shift >= 0 ? c->shift / 60 : -((-c->shift + 59) / 60));
    int cw = bar_w * 60 / 1440;
    for (int k = 0; k < cells; ++k) {
        int h = first + k;
        int x = (h * 60 - c->shift) * bar_w / 1440;
        int hour = ((h % 24) + 24) % 24, days = (h - hour) / 24;
        int wd = ((c->weekday - c->day + days) % 7 + 7) % 7;
        int mid = hour * 60 + 30;
        bool lit = c->rise < c->set ? mid >= c->rise && mid < c->set : mid >= c->rise || mid < c->set;
        bool working = world_working(mid, wd);
        lv_obj_set_pos(r->cell[k], x + 1, 0);
        lv_obj_set_width(r->cell[k], cw - 2);
        lv_obj_set_style_bg_color(r->cell[k], lv_color_hex(working ? work : lit ? day : night), 0);
        if (hour == 0) snprintf(buf, sizeof buf, "%s", weekday_short[wd]);
        else if (clock_24h) snprintf(buf, sizeof buf, "%d", hour);
        else snprintf(buf, sizeof buf, "%d", hour % 12 ? hour % 12 : 12);
        lv_label_set_text(r->cell_l[k], buf);
        lv_obj_set_style_text_color(r->cell_l[k], lv_color_hex(working ? work_t : lit ? day_t : night_t), 0);
        lv_obj_center(r->cell_l[k]);
    }
    lv_obj_set_width(r->past, x_at(now) - bar_x);
}

// Whether place c is at work at minute m of this clock's day.
static bool at_work(const world_city_t *c, int m)
{
    m += c->shift;
    int d = m < 0 ? -1 : m >= 1440 ? 1 : 0;
    int wd = ((c->weekday - c->day + d) % 7 + 7) % 7;
    return world_working((m % 1440 + 1440) % 1440, wd);
}

// Under a place's line: the half hours when here and there are both at work.
static int show_shared(row_t *r, const world_city_t *here, const world_city_t *c)
{
    int k = 0;
    for (int s = 0; s < slots && !c->home; ++s) {
        bool ok = at_work(here, s * 30 + 15) && at_work(c, s * 30 + 15);
        bool before = s > 0 && at_work(here, s * 30 - 15) && at_work(c, s * 30 - 15);
        if (!ok || before || k >= 4) continue;
        int e = s;
        while (e + 1 < slots && at_work(here, e * 30 + 45) && at_work(c, e * 30 + 45)) ++e;
        lv_obj_set_x(r->shared[k], x_at(s * 30));
        lv_obj_set_width(r->shared[k], x_at((e + 1) * 30) - x_at(s * 30));
        lv_obj_remove_flag(r->shared[k++], LV_OBJ_FLAG_HIDDEN);
    }
    int found = k;
    for (; k < 4; ++k) lv_obj_add_flag(r->shared[k], LV_OBJ_FLAG_HIDDEN);
    return found;
}

// Half hours of this clock's day when everyone shown is at work.
static void show_overlap(const world_city_t *c, int n, int y0, int shared)
{
    bool ok[slots];
    for (int s = 0; s < slots; ++s) {
        ok[s] = n > 1;
        for (int i = 0; i < n && ok[s]; ++i) ok[s] = at_work(&c[i], s * 30 + 15);
    }
    int marks = 0, first = -1, last = -1;
    char a[16], b[16], buf[80];
    for (int s = 0; s < slots; ++s) {
        if (!ok[s] || (s > 0 && ok[s - 1])) continue;
        int e = s;
        while (e + 1 < slots && ok[e + 1]) ++e;
        if (first < 0) first = s, last = e;
        if (marks < slots / 2) {
            lv_obj_t *m = overlap_marks[marks++];
            lv_obj_set_pos(m, x_at(s * 30), y0 - 14);
            lv_obj_set_width(m, x_at((e + 1) * 30) - x_at(s * 30));
            lv_obj_remove_flag(m, LV_OBJ_FLAG_HIDDEN);
        }
    }
    for (int i = marks; i < slots / 2; ++i) lv_obj_add_flag(overlap_marks[i], LV_OBJ_FLAG_HIDDEN);
    if (n < 2) snprintf(buf, sizeof buf, "Choose places in Settings, under Time and night mode");
    else if (first < 0 && !shared) snprintf(buf, sizeof buf, "No working hours in common today");
    else if (first < 0) snprintf(buf, sizeof buf, "Green: the hours you're both working");
    else snprintf(buf, sizeof buf, "Everyone's working %s \xE2\x80\x93 %s%s", clock_format_full(first * 30, a, sizeof a),
                  clock_format_full((last + 1) * 30 % 1440, b, sizeof b), marks > 1 ? " and later" : "");
    lv_label_set_text(overlap_l, buf);
    lv_obj_set_style_text_color(overlap_l, lv_color_hex(n > 1 && (first >= 0 || shared) ? green : muted), 0);
    lv_obj_set_x(overlap_l, right - ui_text_width(overlap_l, buf));
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    world_city_t c[max_rows];
    int n = world_cities(c, max_rows);
    int pitch = row_h + 18, total = n * row_h + (n - 1) * 18;
    int y0 = rows_top + (rows_bottom - rows_top - total) / 2, shared = 0;
    for (int i = 0; i < max_rows; ++i) {
        if (i < n) {
            show_row(&rows[i], &c[i], y0 + i * pitch, minute);
            shared += show_shared(&rows[i], &c[0], &c[i]);
        } else lv_obj_add_flag(rows[i].box, LV_OBJ_FLAG_HIDDEN);
    }
    show_overlap(c, n, y0, shared);
    int x = x_at(minute);
    lv_obj_set_pos(now_line, x - 1, y0 - 4);
    lv_obj_set_height(now_line, total + 10);
    lv_obj_set_pos(now_dot, x - 6, y0 + total + 4);
}

face_t world_create(void)
{
    scr = ui_screen(bg);
    lv_obj_set_pos(ui_label(scr, &font_inter_15, muted, 3, "WORLD CLOCK"), left, 34);
    overlap_l = ui_label(scr, &font_inter_18, green, 0, "");
    lv_obj_set_y(overlap_l, 32);
    for (int i = 0; i < slots / 2; ++i) {
        overlap_marks[i] = ui_box(scr, 0, 0, 10, 6, green, 3);
        lv_obj_add_flag(overlap_marks[i], LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < max_rows; ++i) {
        row_t *r = &rows[i];
        r->box = ui_layer(scr);
        lv_obj_set_size(r->box, ui_width, row_h);
        lv_obj_t *t = ui_layer(r->box);  // the time and AM/PM, on one baseline
        lv_obj_set_pos(t, left, 0);
        lv_obj_set_size(t, name_x - left - 16, row_h);
        r->time = ui_label(t, &font_bc_light_64, text, 0, "");
        int top = (row_h - font_bc_light_64.line_height) / 2;
        lv_obj_set_pos(r->time, 0, top);
        r->ampm = ui_label(t, &font_bc_26, muted, 0, "");
        lv_obj_set_y(r->ampm, ui_top_for_baseline(&font_bc_26, ui_baseline(&font_bc_light_64, top)));
        r->name = ui_label(r->box, &font_inter_22, text, 0, "");
        lv_obj_set_pos(r->name, name_x, 10);
        lv_obj_set_width(r->name, bar_x - name_x - 24);
        lv_label_set_long_mode(r->name, LV_LABEL_LONG_MODE_DOTS);
        r->note = ui_label(r->box, &font_inter_15, muted, 0, "");
        lv_obj_set_pos(r->note, name_x, 42);
        r->bar = ui_box(r->box, bar_x, (row_h - bar_h) / 2, bar_w, bar_h, night, 10);
        lv_obj_set_style_clip_corner(r->bar, true, 0);
        for (int k = 0; k < cells; ++k) {
            r->cell[k] = ui_box(r->bar, 0, 0, 10, bar_h, night, 6);
            r->cell_l[k] = ui_label(r->cell[k], &font_inter_15, night_t, 0, "");
        }
        for (int k = 0; k < 4; ++k) {
            r->shared[k] = ui_box(r->box, 0, (row_h + bar_h) / 2 + 3, 10, 4, green, 2);
            lv_obj_add_flag(r->shared[k], LV_OBJ_FLAG_HIDDEN);
        }
        r->past = ui_box(r->bar, 0, 0, 0, bar_h, 0x000000, 0);
        ui_set_opa(r->past, 120);
        lv_obj_add_flag(r->box, LV_OBJ_FLAG_HIDDEN);
    }
    now_line = ui_box(scr, 0, 0, 3, 10, 0xFFFFFF, 1);
    now_dot = ui_box(scr, 0, 0, 12, 12, 0xFFFFFF, LV_RADIUS_CIRCLE);
    return (face_t){ scr, update, NULL };
}
