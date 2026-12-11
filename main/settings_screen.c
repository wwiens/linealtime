// Settings: swipe up from a face to open it. The main page has a card each for
// Time, Wi-Fi, Calendar, the focus timer and Software (Wi-Fi, Calendar and
// Software where the board has them). The Time card opens the Time page: the
// time, clock format, night mode, night brightness, reminders and the world
// clock's places. Swipe down
// or tap Done to close; on the Time page, swipe down or tap Settings to go back.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

enum {
    left = 64, right = 1856, gap = 24,
    card_y = 108, card_h = 332, pad = 28, icon_sz = 52, ctl_h = 60, ctl_y = card_h - pad - ctl_h,
    value_y = 102, time_y = 92, sub_y = 178,
};
enum { bg = 0x0B0B0D, card_bg = 0x141519, amber = 0xFFB15C, amber_pressed = 0xE89A45,
       ink = 0x2A1A08, muted = 0x8E929C, text = 0xF2F3F5, line = 0x2A2C33, btn_bg = 0x1A1B20,
       off = 0x3A3D45, good = 0x7EE08A };
// Each card's colour, used for its icon and status.
enum { c_time = 0xFFB15C, c_wifi = 0x5AA9FF, c_cal = 0xB59CFF, c_focus = focus_color, c_soft = 0x4FD1C5,
       c_format = 0x7FB2FF, c_night = 0x9B8CFF, c_bright = 0xFFD66B, c_remind = 0x7EE08A,
       c_world = 0x5CC8E8 };

typedef struct {
    lv_obj_t *scr;
    int count, n, w;  // cards on the page, built so far, and their width
} page_t;
static page_t main_pg, time_pg;
static bool on_time_page;
static void (*action)(int action);
static int shown_minute = -1, shown_version = -1, shown_focus = -1;

// Main page
static lv_obj_t *mt_value, *mt_ampm, *mt_sub;
static lv_obj_t *wifi_chip, *wifi_value, *wifi_sub, *wifi_btn_lbl;
static lv_obj_t *cal_chip, *cal_value, *cal_sub, *cal_btn_lbl;
static lv_obj_t *focus_chip, *focus_ring, *focus_value, *focus_sub, *focus_idle_btns, *focus_run_btns;
static lv_obj_t *soft_value, *soft_sub;
// Time page
static lv_obj_t *time_value, *time_ampm, *time_sub, *time_btn, *time_btn_lbl;
static lv_obj_t *format_icon, *format_value, *format_sub, *format_btn[2], *format_lbl[2];
static lv_obj_t *alarm_value, *alarm_ampm, *alarm_sub, *alarm_sw_bg, *alarm_sw_knob, *alarm_sw_lbl;
static lv_obj_t *night_value, *night_sub, *night_btn[night_level_count], *night_lbl[night_level_count];
static lv_obj_t *remind_value, *remind_sub, *remind_btn_lbl;
static lv_obj_t *world_value, *world_sub;

static uint32_t mix(uint32_t a, uint32_t b, int pct)  // pct of a over b
{
    uint32_t r = 0;
    for (int s = 0; s < 24; s += 8)
        r |= ((((a >> s) & 255) * pct + ((b >> s) & 255) * (100 - pct)) / 100) << s;
    return r;
}

static void refresh(void)
{
    shown_minute = -1;  // show a change now, not at the next minute
    settings_screen_update();
}

// ---- Navigation ------------------------------------------------------------------
static void show_page(bool time_page)
{
    on_time_page = time_page;
    refresh();
    lv_screen_load(time_page ? time_pg.scr : main_pg.scr);
}

static void act(lv_event_t *e)
{
    if (action) action((int)(intptr_t)lv_event_get_user_data(e));
}

static void close_settings(void)
{
    on_time_page = false;
    if (action) action(settings_close);
}

static void tapped_done(lv_event_t *e)
{
    (void)e;
    close_settings();
}

static void tapped_time_page(lv_event_t *e)
{
    (void)e;
    show_page(true);
}

static void tapped_back(lv_event_t *e)
{
    (void)e;
    show_page(false);
}

static void swiped(lv_event_t *e)
{
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (ui_swipe_taken() || lv_indev_get_gesture_dir(in) != LV_DIR_BOTTOM) return;
    lv_indev_wait_release(in);
    if (lv_screen_active() == time_pg.scr) show_page(false);
    else close_settings();
}

// ---- Icons ------------------------------------------------------------------------
// Drawn from shapes in a rounded tile of the card's colour, 52 px square.
static lv_obj_t *stroke(lv_obj_t *tile, const lv_point_precise_t *pts, int n, uint32_t color, int w)
{
    lv_obj_t *l = lv_line_create(tile);
    lv_line_set_points(l, pts, n);
    lv_obj_set_style_line_width(l, w, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    lv_obj_set_pos(l, 0, 0);
    return l;
}

static lv_obj_t *ring(lv_obj_t *tile, int x, int y, int size, int w, uint32_t color)
{
    lv_obj_t *o = ui_box(tile, x, y, size, size, 0, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(o, w, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(color), 0);
    return o;
}

static lv_obj_t *arc(lv_obj_t *tile, int cx, int cy, int r, int w, int a0, int a1, uint32_t color, uint32_t track)
{
    lv_obj_t *a = lv_arc_create(tile);
    lv_obj_remove_style_all(a);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(a, 2 * r, 2 * r);
    lv_obj_set_pos(a, cx - r, cy - r);
    lv_arc_set_bg_angles(a, a0, a1);
    lv_obj_set_style_arc_width(a, w, LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(track), LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, w, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    lv_arc_set_value(a, 0);
    return a;
}

enum { icon_clock, icon_wifi, icon_cal, icon_focus, icon_soft, icon_format, icon_moon, icon_sun, icon_remind,
       icon_globe };

static lv_obj_t *draw_icon(lv_obj_t *tile, int kind, uint32_t c, uint32_t tile_bg)
{
    static const lv_point_precise_t hands[] = { { 26, 17 }, { 26, 26 }, { 32, 30 } };
    static const lv_point_precise_t shaft[] = { { 26, 12 }, { 26, 32 } };
    static const lv_point_precise_t head[] = { { 18, 25 }, { 26, 33 }, { 34, 25 } };
    static const lv_point_precise_t base[] = { { 14, 40 }, { 38, 40 } };
    static const lv_point_precise_t rim[] = { { 12, 34 }, { 40, 34 } };
    static const lv_point_precise_t equator[] = { { 12, 26 }, { 40, 26 } };
    static const lv_point_precise_t rays[8][2] = {
        { { 37, 26 }, { 42, 26 } }, { { 15, 26 }, { 10, 26 } }, { { 26, 37 }, { 26, 42 } },
        { { 26, 15 }, { 26, 10 } }, { { 34, 34 }, { 37, 37 } }, { { 18, 34 }, { 15, 37 } },
        { { 18, 18 }, { 15, 15 } }, { { 34, 18 }, { 37, 15 } },
    };
    switch (kind) {
    case icon_clock:
        ring(tile, 11, 11, 30, 3, c);
        stroke(tile, hands, 3, c, 3);
        break;
    case icon_wifi:
        arc(tile, 26, 37, 21, 4, 225, 315, c, c);
        arc(tile, 26, 37, 13, 4, 225, 315, c, c);
        ui_box(tile, 22, 33, 8, 8, c, LV_RADIUS_CIRCLE);
        break;
    case icon_cal: {
        lv_obj_t *o = ring(tile, 11, 14, 30, 3, c);
        lv_obj_set_height(o, 27);
        lv_obj_set_style_radius(o, 6, 0);
        ui_box(tile, 11, 14, 30, 9, c, 6);
        ui_box(tile, 11, 19, 30, 4, c, 0);
        ui_box(tile, 18, 10, 3, 8, c, 2);
        ui_box(tile, 31, 10, 3, 8, c, 2);
        for (int i = 0; i < 3; ++i) ui_box(tile, 17 + i * 7, 29, 4, 4, c, 1);
        break;
    }
    case icon_focus: {
        lv_obj_t *a = arc(tile, 26, 26, 15, 4, 0, 360, c, mix(c, tile_bg, 30));
        lv_arc_set_rotation(a, 270);
        lv_arc_set_value(a, 70);
        return a;
    }
    case icon_soft:
        stroke(tile, shaft, 2, c, 3);
        stroke(tile, head, 3, c, 3);
        stroke(tile, base, 2, c, 3);
        break;
    case icon_format: {
        lv_obj_t *l = ui_label(tile, &font_inter_semibold_18, c, 0, "12");
        lv_obj_center(l);
        return l;
    }
    case icon_moon:
        ui_box(tile, 13, 13, 26, 26, c, LV_RADIUS_CIRCLE);
        ui_box(tile, 22, 7, 24, 24, tile_bg, LV_RADIUS_CIRCLE);
        break;
    case icon_sun:
        ui_box(tile, 19, 19, 14, 14, c, LV_RADIUS_CIRCLE);
        for (int i = 0; i < 8; ++i) stroke(tile, rays[i], 2, c, 3);
        break;
    case icon_remind:  // a bell
        ui_box(tile, 16, 13, 20, 22, c, 10);
        ui_box(tile, 16, 24, 20, 10, c, 0);
        stroke(tile, rim, 2, c, 4);
        ui_box(tile, 23, 37, 6, 6, c, LV_RADIUS_CIRCLE);
        ui_box(tile, 24, 9, 4, 6, c, 2);
        break;
    case icon_globe: {
        ring(tile, 11, 11, 30, 3, c);
        lv_obj_t *o = ring(tile, 19, 11, 14, 3, c);
        lv_obj_set_height(o, 30);
        stroke(tile, equator, 2, c, 3);
        break;
    }
    }
    return NULL;
}

// ---- Building blocks ----------------------------------------------------------------
// A card with an icon, a title and (hidden until set) a status chip. *extra
// gets what the icon wants to change later, if anything.
static lv_obj_t *card(page_t *p, int icon, uint32_t color, const char *title, lv_obj_t **chip, lv_obj_t **extra)
{
    int x = left + p->n++ * (p->w + gap);
    lv_obj_t *c = ui_box(p->scr, x, card_y, p->w, card_h, card_bg, 22);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(line), 0);
    uint32_t tile_bg = mix(color, card_bg, 16);
    lv_obj_t *tile = ui_box(c, pad, pad, icon_sz, icon_sz, tile_bg, 15);
    lv_obj_t *x_obj = draw_icon(tile, icon, color, tile_bg);
    if (extra) *extra = x_obj;
    lv_obj_t *t = ui_label(c, &font_inter_medium_18, text, 0, title);
    lv_obj_set_pos(t, pad + icon_sz + 16, pad + (icon_sz - font_inter_medium_18.line_height) / 2);
    if (chip) {
        *chip = ui_box(c, 0, pad + (icon_sz - 30) / 2, 100, 30, card_bg, 15);
        ui_box(*chip, 12, 11, 8, 8, color, LV_RADIUS_CIRCLE);
        ui_label(*chip, &font_inter_15, text, 0, "");
        lv_obj_add_flag(*chip, LV_OBJ_FLAG_HIDDEN);
    }
    return c;
}

// The chip at the top right of a card: a dot and a word or two. NULL hides it.
static void set_chip(lv_obj_t *chip, const char *what, uint32_t color)
{
    if (!what) {
        lv_obj_add_flag(chip, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_t *dot = lv_obj_get_child(chip, 0), *l = lv_obj_get_child(chip, 1);
    lv_label_set_text(l, what);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(mix(color, card_bg, 14)), 0);
    int w = 12 + 8 + 8 + ui_text_width(l, what) + 14;
    lv_obj_set_pos(l, 28, (30 - font_inter_15.line_height) / 2);
    lv_obj_set_width(chip, w);
    lv_obj_t *c = lv_obj_get_parent(chip), *title = lv_obj_get_child(c, 1);
    int x = lv_obj_get_width(c) - pad - w;
    lv_obj_set_x(chip, x);
    // Narrow cards: no room beside the title, so no chip (the line below says it too).
    int title_end = lv_obj_get_x(title) + ui_text_width(title, lv_label_get_text(title));
    if (x < title_end + 10) lv_obj_add_flag(chip, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(chip, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *sub_label(page_t *p, lv_obj_t *c)
{
    lv_obj_t *l = ui_label(c, &font_inter_18, muted, 0, "");
    lv_obj_set_pos(l, pad, sub_y);
    lv_obj_set_width(l, p->w - 2 * pad);  // narrow cards: wrap onto a second line
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

static lv_obj_t *big_text(page_t *p, lv_obj_t *c)
{
    lv_obj_t *l = ui_label(c, &font_inter_light_44, text, 0, "");
    lv_obj_set_pos(l, pad, value_y);
    lv_obj_set_width(l, p->w - 2 * pad);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    return l;
}

// A big Barlow time ("6:30") with AM/PM after it on the same baseline.
static void big_time(lv_obj_t *c, lv_obj_t **value, lv_obj_t **ampm)
{
    *value = ui_label(c, &font_bc_light_96, amber, 0, "");
    lv_obj_set_pos(*value, pad, time_y);
    *ampm = ui_label(c, &font_bc_40, muted, 0, "");
    lv_obj_set_y(*ampm, ui_top_for_baseline(&font_bc_40, ui_baseline(&font_bc_light_96, time_y)));
}

static void show_big_time(lv_obj_t *value, lv_obj_t *ampm, int minute)
{
    char buf[8];
    lv_label_set_text(value, clock_format(minute, buf, sizeof buf));
    lv_label_set_text(ampm, clock_ampm(minute));
    lv_obj_set_x(ampm, pad + ui_text_width(value, buf) + 10);
}

// A button at the bottom of a card.
static lv_obj_t *card_button(lv_obj_t *c, int x, int w, const char *label, int user, lv_event_cb_t cb,
                             lv_obj_t **lbl_out)
{
    lv_obj_t *b = ui_button(c, x, ctl_y, w, ctl_h, btn_bg, line, 14);
    lv_obj_t *l = ui_label(b, &font_inter_18, text, 0, label);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)user);
    if (lbl_out) *lbl_out = l;
    return b;
}

static void mark(lv_obj_t *b, lv_obj_t *l, bool on)
{
    lv_obj_set_style_bg_color(b, lv_color_hex(on ? amber : btn_bg), 0);
    lv_obj_set_style_border_width(b, on ? 0 : 1, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(on ? ink : text), 0);
}

// A chevron, 8 x 14.
static void chevron(lv_obj_t *parent, int x, int y, uint32_t color, bool pointing_left)
{
    static const lv_point_precise_t r[] = { { 0, 0 }, { 7, 7 }, { 0, 14 } };
    static const lv_point_precise_t l[] = { { 7, 0 }, { 0, 7 }, { 7, 14 } };
    lv_obj_t *o = stroke(parent, pointing_left ? l : r, 3, color, 3);
    lv_obj_set_pos(o, x, y);
}

// Header: the title, "Swipe down to ..." and Done.
static void header(lv_obj_t *scr, int title_x, const char *title, const char *hint)
{
    lv_obj_set_pos(ui_label(scr, &font_inter_18, muted, 4, title), title_x, 44);
    int dw = ui_font_text_width(&font_inter_semibold_18, 0, "Done") + 80;
    lv_obj_t *done = ui_button(scr, right - dw, 28, dw, 56, amber, 0, 14);
    lv_obj_set_style_bg_color(done, lv_color_hex(amber_pressed), LV_STATE_PRESSED);
    lv_obj_center(ui_label(done, &font_inter_semibold_18, ink, 0, "Done"));
    lv_obj_add_event_cb(done, tapped_done, LV_EVENT_CLICKED, NULL);
    lv_obj_t *h = ui_label(scr, &font_inter_18, muted, 0, hint);
    lv_obj_set_pos(h, right - dw - 28 - ui_text_width(h, hint), 44);
}

static void page_init(page_t *p, int count)
{
    p->scr = ui_screen(bg);
    lv_obj_add_event_cb(p->scr, swiped, LV_EVENT_GESTURE, NULL);
    p->count = count;
    p->n = 0;
    p->w = (right - left - (count - 1) * gap) / count;
}

// ---- Actions -------------------------------------------------------------------------
static void pick_format(lv_event_t *e)
{
    bool h24 = (bool)(intptr_t)lv_event_get_user_data(e);
    if (h24 == clock_24h) return;
    clock_24h = h24;
    settings_save();
    refresh();
}

static void toggle_alarm(lv_event_t *e)
{
    (void)e;
    alarm_on = !alarm_on;
    settings_save();
    refresh();
}

// Set time while the clock is manual; time zone once Wi-Fi keeps it right.
static void time_button(lv_event_t *e)
{
    (void)e;
    int sec, day;
    if (action) action(net_time_now(&sec, &day) ? settings_time_zone : settings_set_time);
}

static void pick_night(lv_event_t *e)
{
    night_level = (int)(intptr_t)lv_event_get_user_data(e);
    settings_save();
    refresh();
}

static void start_focus(lv_event_t *e)
{
    focus_start((int)(intptr_t)lv_event_get_user_data(e));
    on_time_page = false;
    if (action) action(settings_focus);
}

static void stop_focus(lv_event_t *e)
{
    (void)e;
    focus_stop();
    refresh();
}

// ---- Main page ---------------------------------------------------------------------
static void build_main(void)
{
    bool wifi = clock_manual && net_supported;
    page_init(&main_pg, 2 + wifi + cal_supported + update_supported);
    page_t *p = &main_pg;
    header(p->scr, left, "SETTINGS", "Swipe down to close");
    int inner = p->w - 2 * pad, half = (inner - 12) / 2;

    // Time: opens the Time page
    lv_obj_t *c = card(p, icon_clock, c_time, "Time", NULL, NULL);
    big_time(c, &mt_value, &mt_ampm);
    mt_sub = sub_label(p, c);
    lv_obj_t *b = card_button(c, pad, inner, "Time and night mode", 0, tapped_time_page, NULL);
    lv_obj_align(lv_obj_get_child(b, 0), LV_ALIGN_LEFT_MID, 22, 0);
    chevron(b, inner - 22 - 8, (ctl_h - 14) / 2, muted, false);

    if (wifi) {
        c = card(p, icon_wifi, c_wifi, "Wi-Fi", &wifi_chip, NULL);
        wifi_value = big_text(p, c);
        wifi_sub = sub_label(p, c);
        card_button(c, pad, inner, "Change network", settings_wifi, act, &wifi_btn_lbl);
    }
    if (cal_supported) {
        c = card(p, icon_cal, c_cal, "Calendar", &cal_chip, NULL);
        cal_value = big_text(p, c);
        cal_sub = sub_label(p, c);
        card_button(c, pad, inner, "Link calendar", settings_calendar, act, &cal_btn_lbl);
    }

    // Focus timer: start a set here, or open the one running
    c = card(p, icon_focus, c_focus, "Focus timer", &focus_chip, &focus_ring);
    focus_value = big_text(p, c);
    focus_sub = sub_label(p, c);
    focus_idle_btns = ui_layer(c);
    for (int i = 0; i < focus_preset_count; ++i) {
        char name[16];
        snprintf(name, sizeof name, "%d / %d", focus_phase_minutes(i, focus_work),
                 focus_phase_minutes(i, focus_short_break));
        card_button(focus_idle_btns, pad + i * (half + 12), half, name, i, start_focus, NULL);
    }
    focus_run_btns = ui_layer(c);
    int ow = inner - half / 2 - 12;
    lv_obj_t *ob = card_button(focus_run_btns, pad, ow, "Open", settings_focus, act, NULL);
    lv_obj_set_style_bg_color(ob, lv_color_hex(amber), 0);
    lv_obj_set_style_bg_color(ob, lv_color_hex(amber_pressed), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(ob, 0, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(ob, 0), lv_color_hex(ink), 0);
    card_button(focus_run_btns, pad + ow + 12, inner - ow - 12, "Stop", 0, stop_focus, NULL);

    if (update_supported) {
        c = card(p, icon_soft, c_soft, "Software", NULL, NULL);
        soft_value = big_text(p, c);
        soft_sub = sub_label(p, c);
        card_button(c, pad, inner, "Install update", settings_software, act, NULL);
    }
}

// ---- Time page -----------------------------------------------------------------------
static void build_time(void)
{
    page_init(&time_pg, 6);
    page_t *p = &time_pg;
    // Back to Settings, then the page's name
    int bw = 22 + 8 + 12 + ui_font_text_width(&font_inter_18, 0, "Settings") + 26;
    lv_obj_t *back = ui_button(p->scr, left, 28, bw, 56, btn_bg, line, 14);
    chevron(back, 22, (56 - 14) / 2, text, true);
    lv_obj_t *bl = ui_label(back, &font_inter_18, text, 0, "Settings");
    lv_obj_align(bl, LV_ALIGN_LEFT_MID, 22 + 8 + 12, 0);
    lv_obj_add_event_cb(back, tapped_back, LV_EVENT_CLICKED, NULL);
    header(p->scr, left + bw + 28, "TIME AND NIGHT MODE", "Swipe down to go back");
    int inner = p->w - 2 * pad, half = (inner - 12) / 2;

    // Time
    lv_obj_t *c = card(p, icon_clock, c_time, "Time", NULL, NULL);
    big_time(c, &time_value, &time_ampm);
    time_sub = sub_label(p, c);
    if (clock_manual && net_supported) {
        time_btn = card_button(c, pad, inner, "Set time", 0, time_button, &time_btn_lbl);
    } else if (clock_manual) {
        card_button(c, pad, inner, "Set time", settings_set_time, act, NULL);
    } else {
        lv_obj_t *n = ui_label(c, &font_inter_18, muted, 0, "From the system clock");
        lv_obj_set_pos(n, pad, ctl_y + (ctl_h - font_inter_18.line_height) / 2);
    }

    // Clock format
    c = card(p, icon_format, c_format, "Clock format", NULL, &format_icon);
    format_value = big_text(p, c);
    format_sub = sub_label(p, c);
    static const char *const fmt_names[] = { "12-hour", "24-hour" };
    for (int i = 0; i < 2; ++i)
        format_btn[i] = card_button(c, pad + i * (half + 12), half, fmt_names[i], i, pick_format, &format_lbl[i]);

    // Night mode: when the screen brightens again (the alarm), an on/off switch and Edit
    c = card(p, icon_moon, c_night, "Night mode", NULL, NULL);
    big_time(c, &alarm_value, &alarm_ampm);
    alarm_sub = sub_label(p, c);
    int sw_w = 22 + 46 + 14 + ui_font_text_width(&font_inter_18, 0, "Off") + 22;
    lv_obj_t *sw = ui_button(c, pad, ctl_y, sw_w, ctl_h, btn_bg, line, 14);
    alarm_sw_bg = ui_box(sw, 21, (ctl_h - 26) / 2 - 1, 46, 26, off, 13);
    alarm_sw_knob = ui_box(alarm_sw_bg, 3, 3, 20, 20, 0xFFFFFF, LV_RADIUS_CIRCLE);
    alarm_sw_lbl = ui_label(sw, &font_inter_18, text, 0, "");
    lv_obj_align(alarm_sw_lbl, LV_ALIGN_LEFT_MID, 22 + 46 + 14 - 1, 0);
    lv_obj_add_event_cb(sw, toggle_alarm, LV_EVENT_CLICKED, NULL);
    card_button(c, pad + sw_w + 12, inner - sw_w - 12, "Edit", settings_alarm, act, NULL);

    // Night brightness
    c = card(p, icon_sun, c_bright, "Night brightness", NULL, NULL);
    night_value = big_text(p, c);
    night_sub = sub_label(p, c);
    int third = (inner - 2 * 12) / 3;
    for (int i = 0; i < night_level_count; ++i) {
        char pct[8];
        snprintf(pct, sizeof pct, "%d%%", night_percent(i));
        night_btn[i] = card_button(c, pad + i * (third + 12), third, pct, i, pick_night, &night_lbl[i]);
    }

    // Reminders
    c = card(p, icon_remind, c_remind, "Reminders", NULL, NULL);
    remind_value = big_text(p, c);
    remind_sub = sub_label(p, c);
    card_button(c, pad, inner, "Add reminder", settings_reminders, act, &remind_btn_lbl);

    // World clock: the places the World bands and World departures faces show
    c = card(p, icon_globe, c_world, "World clock", NULL, NULL);
    world_value = big_text(p, c);
    world_sub = sub_label(p, c);
    card_button(c, pad, inner, "Choose places", settings_world, act, NULL);
}

lv_obj_t *settings_screen_create(void (*on_action)(int action))
{
    action = on_action;
    build_main();
    build_time();
    return main_pg.scr;
}

// ---- Readouts ------------------------------------------------------------------------
static void show_wifi(void)
{
    if (!wifi_value) return;
    bool saved = net_has_saved(), online = net_status() == net_connected;
    lv_label_set_text(wifi_value, saved ? net_saved_ssid() : "Not set up");
    lv_obj_set_style_text_color(wifi_value, lv_color_hex(saved ? text : muted), 0);
    lv_label_set_text(wifi_sub, !saved ? "Sets the time and syncs calendars"
                                : online ? "Keeps the time and calendars up to date"
                                : "Still trying to connect");
    if (!saved) set_chip(wifi_chip, NULL, 0);
    else set_chip(wifi_chip, online ? "Connected" : "Offline", online ? good : amber);
    lv_label_set_text(wifi_btn_lbl, saved ? "Change network" : "Set up Wi-Fi");
}

static void show_calendar(void)
{
    if (!cal_value) return;
    char t[80], a[16];
    int n = cal_count();
    snprintf(t, sizeof t, "%d linked", n);
    lv_label_set_text(cal_value, n ? t : "None");
    lv_obj_set_style_text_color(cal_value, lv_color_hex(n ? text : muted), 0);
    // The first calendar with a problem, else when they were last updated.
    cal_info_t in, show = { 0 };
    bool trouble = false;
    for (int i = 0; i < n && cal_info(i, &in); ++i)
        if (i == 0 || (!trouble && in.status != cal_ok)) show = in, trouble = in.status != cal_ok;
    if (!n) lv_label_set_text(cal_sub, "Faces show samples until you link one");
    else if (show.status == cal_ok) {
        time_t at = (time_t)show.synced;
        struct tm tm;
        localtime_r(&at, &tm);
        snprintf(t, sizeof t, "Updated %s", clock_format_full(tm.tm_hour * 60 + tm.tm_min, a, sizeof a));
        lv_label_set_text(cal_sub, t);
    } else lv_label_set_text(cal_sub, cal_status_text(&show, t, sizeof t));
    lv_obj_set_style_text_color(cal_sub, lv_color_hex(n && trouble ? amber : muted), 0);
    set_chip(cal_chip, !n ? NULL : trouble ? "Needs a look" : "Synced", trouble ? amber : good);
    lv_label_set_text(cal_btn_lbl, n ? "Manage" : "Link calendar");
}

static void show_focus(void)
{
    focus_status_t s;
    focus_get(&s);
    char buf[64], left_txt[24];
    if (s.state == focus_off) {
        lv_label_set_text(focus_value, "Not running");
        lv_obj_set_style_text_color(focus_value, lv_color_hex(muted), 0);
        snprintf(buf, sizeof buf, "%d rounds with breaks between, then a long break", focus_rounds);
        lv_label_set_text(focus_sub, buf);
        set_chip(focus_chip, NULL, 0);
        lv_arc_set_value(focus_ring, 70);
        lv_obj_set_style_arc_color(focus_ring, lv_color_hex(c_focus), LV_PART_INDICATOR);
        lv_obj_remove_flag(focus_idle_btns, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(focus_run_btns, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    uint32_t c = s.phase == focus_work ? focus_color : focus_break_color;
    lv_label_set_text(focus_value, focus_left_text(s.left_s, left_txt, sizeof left_txt));
    lv_obj_set_style_text_color(focus_value, lv_color_hex(text), 0);
    snprintf(buf, sizeof buf, "%s \xC2\xB7 round %d of %d", focus_phase_name(s.phase), s.round, focus_rounds);
    lv_label_set_text(focus_sub, buf);
    set_chip(focus_chip, s.state == focus_paused ? "Paused" : s.phase == focus_work ? "Running" : "Break",
             s.state == focus_paused ? muted : c);
    lv_arc_set_value(focus_ring, s.total_s ? 100 * (s.total_s - s.left_s) / s.total_s : 0);
    lv_obj_set_style_arc_color(focus_ring, lv_color_hex(c), LV_PART_INDICATOR);
    lv_obj_add_flag(focus_idle_btns, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(focus_run_btns, LV_OBJ_FLAG_HIDDEN);
}

static void show_software(void)
{
    if (!soft_value) return;
    lv_label_set_text(soft_value, update_version());
    const char *note = update_note();
    char buf[64];
    if (note[0]) lv_label_set_text(soft_sub, note);
    else {
        snprintf(buf, sizeof buf, "Built %s", update_built());
        lv_label_set_text(soft_sub, buf);
    }
    lv_obj_set_style_text_color(soft_sub, lv_color_hex(note[0] && update_note_is_problem() ? amber : muted), 0);
}

static void show_reminders(void)
{
    // Saved reminders, counted once however many days they repeat on.
    const day_event_t *ev[max_day_events], *seen[max_events];
    int count = 0;
    for (int d = 0; d < 7; ++d) {
        int n = events_on(d, ev, max_day_events);
        for (int i = 0; i < n; ++i) {
            if (!ev[i]->user) continue;
            bool dup = false;
            for (int k = 0; k < count && !dup; ++k) dup = seen[k] == ev[i];
            if (!dup && count < max_events) seen[count++] = ev[i];
        }
    }
    char buf[64], t[16];
    snprintf(buf, sizeof buf, "%d saved", count);
    lv_label_set_text(remind_value, count ? buf : "None");
    lv_obj_set_style_text_color(remind_value, lv_color_hex(count ? text : muted), 0);
    lv_label_set_text(remind_btn_lbl, count ? "Edit reminders" : "Add reminder");
    // The next one today
    int now = clock_minute(), n = events_on(clock_weekday(), ev, max_day_events);
    for (int i = 0; i < n; ++i)
        if (ev[i]->user && ev[i]->start > now) {
            snprintf(buf, sizeof buf, "Next: %s at %s", ev[i]->title, clock_format_full(ev[i]->start, t, sizeof t));
            lv_label_set_text(remind_sub, buf);
            return;
        }
    lv_label_set_text(remind_sub, count ? "None left today" : "Add one and it shows on every face");
}

static void show_world(void)
{
    world_city_t c[1 + world_max];
    int n = world_cities(c, 1 + world_max) - 1;
    char buf[96] = "";
    snprintf(buf, sizeof buf, n == 1 ? "%d place" : "%d places", n);
    lv_label_set_text(world_value, n ? buf : "None");
    lv_obj_set_style_text_color(world_value, lv_color_hex(n ? text : muted), 0);
    buf[0] = 0;
    for (int i = 1; i <= n; ++i) {
        size_t len = strlen(buf);
        snprintf(buf + len, sizeof buf - len, "%s%s", i > 1 ? ", " : "", c[i].name);
    }
    lv_label_set_text(world_sub, n ? buf : "Shown on the two world faces");
}

void settings_screen_update(void)
{
    char buf[48], a[16], b[16];
    int minute = clock_minute();
    focus_status_t fs;
    focus_get(&fs);
    int focus_key = fs.state * 100000 + fs.phase * 10000 + (fs.left_s + 59) / 60;
    if (settings_screen_showing() && minute == shown_minute && events_version == shown_version &&
        focus_key == shown_focus)
        return;
    shown_minute = minute;
    shown_version = events_version;
    shown_focus = focus_key;

    int sec, day;
    bool online_time = clock_manual && net_supported && net_time_now(&sec, &day);
    if (clock_is_set()) {
        if (online_time) snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", weekday_long[clock_weekday()],
                                  tz_zones[tz_current()].name);
        else snprintf(buf, sizeof buf, "%s", weekday_long[clock_weekday()]);
        show_big_time(mt_value, mt_ampm, minute);
        show_big_time(time_value, time_ampm, minute);
        lv_label_set_text(mt_sub, buf);
        lv_label_set_text(time_sub, buf);
    }
    if (time_btn_lbl) lv_label_set_text(time_btn_lbl, online_time ? "Time zone" : "Set time");
    show_wifi();
    show_calendar();
    show_focus();
    show_software();
    show_reminders();
    show_world();

    lv_label_set_text(format_icon, clock_24h ? "24" : "12");
    lv_obj_center(format_icon);
    lv_label_set_text(format_value, clock_24h ? "24-hour" : "12-hour");
    lv_label_set_text(format_sub, clock_24h ? "Times look like 15:05" : "Times look like 3:05 PM");
    for (int i = 0; i < 2; ++i) mark(format_btn[i], format_lbl[i], i == clock_24h);

    show_big_time(alarm_value, alarm_ampm, alarm_minute);
    ui_set_opa(alarm_value, alarm_on ? LV_OPA_COVER : 102);
    ui_set_opa(alarm_ampm, alarm_on ? LV_OPA_COVER : 102);
    lv_label_set_text(alarm_sub, !alarm_on                ? "Night mode is off"
                                 : is_night(alarm_minute) ? "Screen brightens at this time"
                                                          : "A banner shows at this time");
    lv_obj_set_style_bg_color(alarm_sw_bg, lv_color_hex(alarm_on ? amber : off), 0);
    lv_obj_set_x(alarm_sw_knob, alarm_on ? 23 : 3);
    lv_label_set_text(alarm_sw_lbl, alarm_on ? "On" : "Off");

    snprintf(buf, sizeof buf, "%d%%", night_percent(night_level));
    lv_label_set_text(night_value, buf);
    snprintf(buf, sizeof buf, "Nightstand\n%s \xE2\x80\x93 %s", clock_format_full(night_start, a, sizeof a),
             clock_format_full(night_end(), b, sizeof b));
    lv_label_set_text(night_sub, buf);
    for (int i = 0; i < night_level_count; ++i) mark(night_btn[i], night_lbl[i], i == night_level);
}

bool settings_screen_showing(void)
{
    lv_obj_t *s = lv_screen_active();
    return s == main_pg.scr || s == time_pg.scr;
}

void settings_screen_open(bool fresh)
{
    if (fresh) on_time_page = false;
    shown_minute = -1;
    settings_screen_update();
    lv_screen_load(on_time_page ? time_pg.scr : main_pg.scr);
}
