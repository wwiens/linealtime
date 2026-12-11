// Face 12 · Typewriter Tape: each minute the time is typed onto a paper
// ribbon, letter by letter, and the ribbon advances; the last few minutes
// drift off to the left. Quarter hours are typed in red.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum { desk = 0x1C1A17, paper = 0xEFE6D1, rule = 0xE0D4BA, ink = 0x26221E, red = 0xA3322A, cream = 0xD9CFB8,
       faint = 0x8C8373 };
enum { paper_y = 150, paper_h = 180, spacing = 300, anchor = 1460, stamps = 8, type_ms = 95, feed_ms = 450 };

static lv_obj_t *scr, *track, *labels[stamps], *ticks[stamps], *cursor, *date_l, *part_l;
static int shown_minute = -1, typed;
static bool shown_24h;
static char newest[16];
static lv_timer_t *typer;

static void stamp(int k, int minute)
{
    char t[16];
    minute = (minute + 1440) % 1440;
    lv_label_set_text(labels[k], clock_format(minute, t, sizeof t));
    lv_obj_set_style_text_color(labels[k], lv_color_hex(minute % 15 ? ink : red), 0);
    lv_obj_set_style_text_opa(labels[k], (lv_opa_t)LV_MAX(255 - k * 30, 50), 0);
}

static void place_cursor(void)
{
    char part[16];
    snprintf(part, sizeof part, "%.*s", typed, newest);
    int w = ui_font_text_width(&font_elite_56, 0, part);
    lv_obj_set_x(cursor, anchor + 20 + w + 6);
}

static void type_next(lv_timer_t *t)
{
    if (typed >= (int)strlen(newest)) {
        lv_timer_pause(t);
        return;
    }
    ++typed;
    char part[16];
    snprintf(part, sizeof part, "%.*s", typed, newest);
    lv_label_set_text(labels[0], part);
    place_cursor();
}

static void feed(void *var, int32_t v)
{
    lv_obj_set_x(var, v);
}

static void fill(int minute)
{
    for (int k = 0; k < stamps; ++k) stamp(k, minute - k);
    clock_format(minute, newest, sizeof newest);
    typed = (int)strlen(newest);
    place_cursor();
}

static void update(int minute, int second, bool changed)
{
    // The carriage's mark blinks.
    if (second % 2) lv_obj_add_flag(cursor, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(cursor, LV_OBJ_FLAG_HIDDEN);
    if (!changed) return;
    bool animate = lv_screen_active() == scr && shown_minute >= 0 && (minute - shown_minute + 1440) % 1440 == 1;
    if (minute != shown_minute || clock_24h != shown_24h) {  // the stamps follow 12/24-hour too
        shown_24h = clock_24h;
        fill(minute);
        if (animate) {
            // Advance the ribbon one stamp, then type the new time.
            lv_label_set_text(labels[0], "");
            typed = 0;
            place_cursor();
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, track);
            lv_anim_set_exec_cb(&a, feed);
            lv_anim_set_values(&a, spacing, 0);
            lv_anim_set_duration(&a, feed_ms);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_start(&a);
            lv_timer_set_period(typer, type_ms);
            lv_timer_reset(typer);
            lv_timer_resume(typer);
        } else {
            lv_anim_delete(track, feed);
            lv_obj_set_x(track, 0);
        }
        shown_minute = minute;
    }
    int mo, dd;
    char buf[48];
    if (clock_date(NULL, &mo, &dd, NULL))
        snprintf(buf, sizeof buf, "%s, %d %s", weekday_long[clock_weekday()], dd, month_long[mo - 1]);
    else
        snprintf(buf, sizeof buf, "%s", weekday_long[clock_weekday()]);
    for (char *p = buf; *p; ++p)
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    lv_label_set_text(date_l, buf);
    const char *part = ui_part_of_day(minute);
    snprintf(buf, sizeof buf, "%s", part);
    lv_label_set_text(part_l, buf);
    lv_obj_set_x(part_l, ui_width - 80 - ui_text_width(part_l, buf));
}

face_t tape_create(void)
{
    scr = ui_screen(desk);
    lv_obj_t *p = ui_box(scr, -20, paper_y, ui_width + 40, paper_h, paper, 0);
    lv_obj_set_style_shadow_width(p, 36, 0);
    lv_obj_set_style_shadow_offset_y(p, 10, 0);
    lv_obj_set_style_shadow_opa(p, 150, 0);
    ui_box(p, 0, 26, ui_width + 40, 2, rule, 0);
    ui_box(p, 0, paper_h - 28, ui_width + 40, 2, rule, 0);

    track = ui_layer(p);
    lv_obj_set_size(track, ui_width + 40 + spacing, paper_h);
    int text_y = (paper_h - font_elite_56.line_height) / 2 + 4;
    for (int k = 0; k < stamps; ++k) {
        labels[k] = ui_label(track, &font_elite_56, ink, 0, "");
        lv_obj_set_pos(labels[k], anchor + 20 - k * spacing, text_y);
        ticks[k] = ui_box(track, anchor + 20 - k * spacing, paper_h - 40, 2, 12, faint, 0);
    }
    cursor = ui_box(track, 0, text_y + 12, 4, font_elite_56.line_height - 24, ink, 1);
    lv_obj_set_style_bg_opa(cursor, 170, 0);

    date_l = ui_label(scr, &font_elite_26, cream, 2, "");
    lv_obj_set_pos(date_l, 80, 70);
    part_l = ui_label(scr, &font_elite_26, faint, 2, "");
    lv_obj_set_y(part_l, 70);
    lv_obj_t *n = ui_label(scr, &font_elite_26, faint, 2, "one line a minute \xC2\xB7 red on the quarter hour");
    lv_obj_set_pos(n, 80, paper_y + paper_h + 44);

    typer = lv_timer_create(type_next, type_ms, NULL);
    lv_timer_pause(typer);
    shown_minute = -1;
    return (face_t){ scr, update, NULL };
}
