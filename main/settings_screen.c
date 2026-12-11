// Settings panel: swipe up from a face to open it. Cards across the screen:
// Time, Wi-Fi (where the board has it), Calendar, Clock format, Night mode and
// Night brightness. Swipe down or tap Done to close.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <time.h>

enum {
    left = 64, right = 1856, gap = 24,
    card_y = 104, card_h = 336, pad = 28, ctl_h = 64, ctl_y = card_h - pad - ctl_h,
    value_y = 60, sub_y = 180,
};
enum { bg = 0x0B0B0D, card_bg = 0x141519, amber = 0xFFB15C, amber_pressed = 0xE89A45,
       ink = 0x2A1A08, muted = 0x8E929C, text = 0xF2F3F5, line = 0x2A2C33, btn_bg = 0x16171B,
       off = 0x3A3D45 };

static lv_obj_t *scr;
static lv_obj_t *time_value, *time_ampm, *time_sub, *time_btn, *time_btn_lbl;
static lv_obj_t *wifi_value, *wifi_sub, *wifi_btn_lbl;
static lv_obj_t *cal_value, *cal_sub, *cal_btn_lbl;
static lv_obj_t *format_value, *format_sub, *format_btn[2], *format_lbl[2];
static lv_obj_t *alarm_value, *alarm_ampm, *alarm_sub, *alarm_sw_bg, *alarm_sw_knob, *alarm_sw_lbl;
static lv_obj_t *night_value, *night_sub, *night_btn[night_level_count], *night_lbl[night_level_count];
static int card_w, card_n, shown_minute = -1, shown_version = -1;
static void (*action)(int action);

static void act(lv_event_t *e)
{
    if (action) action((int)(intptr_t)lv_event_get_user_data(e));
}

static void swiped(lv_event_t *e)
{
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (ui_swipe_taken() || lv_indev_get_gesture_dir(in) != LV_DIR_BOTTOM) return;
    lv_indev_wait_release(in);
    if (action) action(settings_close);
}

// ---- Building blocks -------------------------------------------------------------
static lv_obj_t *card(int i, const char *title)
{
    (void)i;
    int x = left + card_n++ * (card_w + gap);
    lv_obj_t *c = ui_box(scr, x, card_y, card_w, card_h, card_bg, 20);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(line), 0);
    lv_obj_set_pos(ui_label(c, &font_inter_15, muted, 2, title), pad, 26);
    return c;
}

static lv_obj_t *sub_label(lv_obj_t *c)
{
    lv_obj_t *l = ui_label(c, &font_inter_18, muted, 0, "");
    lv_obj_set_pos(l, pad, sub_y);
    lv_obj_set_width(l, card_w - 2 * pad);  // narrow cards: wrap onto a second line
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

// A full-width or partial button at the bottom of a card.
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

// A big Barlow time ("6:30") with AM/PM after it on the same baseline.
static void big_time(lv_obj_t *c, lv_obj_t **value, lv_obj_t **ampm)
{
    *value = ui_label(c, &font_bc_light_96, amber, 0, "");
    lv_obj_set_pos(*value, pad, value_y);
    *ampm = ui_label(c, &font_bc_40, muted, 0, "");
    lv_obj_set_y(*ampm, ui_top_for_baseline(&font_bc_40, ui_baseline(&font_bc_light_96, value_y)));
}

static void show_big_time(lv_obj_t *value, lv_obj_t *ampm, int minute)
{
    char buf[8];
    lv_label_set_text(value, clock_format(minute, buf, sizeof buf));
    lv_label_set_text(ampm, clock_ampm(minute));
    lv_obj_set_x(ampm, pad + ui_text_width(value, buf) + 10);
}

static lv_obj_t *big_text(lv_obj_t *c)
{
    lv_obj_t *l = ui_label(c, &font_inter_light_44, text, 0, "");
    lv_obj_set_pos(l, pad, value_y + 22);
    return l;
}

// ---- Actions -------------------------------------------------------------------
static void pick_format(lv_event_t *e)
{
    bool h24 = (bool)(intptr_t)lv_event_get_user_data(e);
    if (h24 == clock_24h) return;
    clock_24h = h24;
    settings_save();
    shown_minute = -1;  // show the change now, not at the next minute
    settings_screen_update();
}

static void toggle_alarm(lv_event_t *e)
{
    (void)e;
    alarm_on = !alarm_on;
    settings_save();
    shown_minute = -1;  // show the change now, not at the next minute
    settings_screen_update();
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
    shown_minute = -1;  // show the change now, not at the next minute
    settings_screen_update();
}

// ---- Screen --------------------------------------------------------------------
lv_obj_t *settings_screen_create(void (*on_action)(int action))
{
    action = on_action;
    scr = ui_screen(bg);
    lv_obj_add_event_cb(scr, swiped, LV_EVENT_GESTURE, NULL);
    int cards = (clock_manual && net_supported ? 5 : 4) + cal_supported;
    card_n = 0;
    card_w = (right - left - (cards - 1) * gap) / cards;
    int inner = card_w - 2 * pad;

    lv_obj_set_pos(ui_label(scr, &font_inter_18, muted, 4, "SETTINGS"), left, 44);
    int dw = ui_font_text_width(&font_inter_semibold_18, 0, "Done") + 80;
    lv_obj_t *done = ui_button(scr, right - dw, 28, dw, 56, amber, 0, 14);
    lv_obj_set_style_bg_color(done, lv_color_hex(amber_pressed), LV_STATE_PRESSED);
    lv_obj_center(ui_label(done, &font_inter_semibold_18, ink, 0, "Done"));
    lv_obj_add_event_cb(done, act, LV_EVENT_CLICKED, (void *)(intptr_t)settings_close);
    const char *hint = "Swipe down to close";
    lv_obj_t *h = ui_label(scr, &font_inter_18, muted, 0, hint);
    int hx = right - dw - 28 - ui_text_width(h, hint);
    lv_obj_set_pos(h, hx, 44);
    // The cards fill the width, so Focus and Software sit up here.
    int bx = hx - 32;
    if (update_supported) {
        int sw = ui_font_text_width(&font_inter_18, 0, "Software") + 56;
        bx -= sw;
        lv_obj_t *sb = ui_button(scr, bx, 28, sw, 56, btn_bg, line, 14);
        lv_obj_center(ui_label(sb, &font_inter_18, text, 0, "Software"));
        lv_obj_add_event_cb(sb, act, LV_EVENT_CLICKED, (void *)(intptr_t)settings_software);
        bx -= 12;
    }
    int fw = ui_font_text_width(&font_inter_18, 0, "Focus timer") + 56;
    lv_obj_t *fb = ui_button(scr, bx - fw, 28, fw, 56, btn_bg, line, 14);
    lv_obj_center(ui_label(fb, &font_inter_18, text, 0, "Focus timer"));
    lv_obj_add_event_cb(fb, act, LV_EVENT_CLICKED, (void *)(intptr_t)settings_focus);

    // Time
    lv_obj_t *c = card(0, "TIME");
    big_time(c, &time_value, &time_ampm);
    time_sub = sub_label(c);
    if (clock_manual && net_supported) {
        time_btn = card_button(c, pad, inner, "Set time", 0, time_button, &time_btn_lbl);
    } else if (clock_manual) {
        card_button(c, pad, inner, "Set time", settings_set_time, act, NULL);
    } else {
        lv_obj_t *n = ui_label(c, &font_inter_18, muted, 0, "From the system clock");
        lv_obj_set_pos(n, pad, ctl_y + (ctl_h - font_inter_18.line_height) / 2);
    }

    // Wi-Fi
    if (clock_manual && net_supported) {
        c = card(1, "WI-FI");
        wifi_value = big_text(c);
        lv_label_set_long_mode(wifi_value, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(wifi_value, inner);
        wifi_sub = sub_label(c);
        lv_label_set_long_mode(wifi_sub, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(wifi_sub, inner);
        card_button(c, pad, inner, "Change network", settings_wifi, act, &wifi_btn_lbl);
    }

    // Calendar
    if (cal_supported) {
        c = card(1, "CALENDAR");
        cal_value = big_text(c);
        cal_sub = sub_label(c);
        card_button(c, pad, inner, "Link calendar", settings_calendar, act, &cal_btn_lbl);
    }

    // Clock format
    c = card(1, "CLOCK FORMAT");
    format_value = big_text(c);
    format_sub = sub_label(c);
    int half = (inner - 12) / 2;
    static const char *const fmt_names[] = { "12-hour", "24-hour" };
    for (int i = 0; i < 2; ++i)
        format_btn[i] = card_button(c, pad + i * (half + 12), half, fmt_names[i], i, pick_format, &format_lbl[i]);

    // Alarm: an on/off switch and Edit
    // (Called Night mode on screen: it is when the screen brightens again.)
    c = card(2, "NIGHT MODE");
    big_time(c, &alarm_value, &alarm_ampm);
    alarm_sub = sub_label(c);
    int sw_w = 22 + 46 + 14 + ui_font_text_width(&font_inter_18, 0, "Off") + 22;
    lv_obj_t *sw = ui_button(c, pad, ctl_y, sw_w, ctl_h, btn_bg, line, 14);
    alarm_sw_bg = ui_box(sw, 21, (ctl_h - 26) / 2 - 1, 46, 26, off, 13);
    alarm_sw_knob = ui_box(alarm_sw_bg, 3, 3, 20, 20, 0xFFFFFF, LV_RADIUS_CIRCLE);
    alarm_sw_lbl = ui_label(sw, &font_inter_18, text, 0, "");
    lv_obj_align(alarm_sw_lbl, LV_ALIGN_LEFT_MID, 22 + 46 + 14 - 1, 0);
    lv_obj_add_event_cb(sw, toggle_alarm, LV_EVENT_CLICKED, NULL);
    card_button(c, pad + sw_w + 12, inner - sw_w - 12, "Edit", settings_alarm, act, NULL);

    // Night brightness
    c = card(3, "NIGHT BRIGHTNESS");
    night_value = big_text(c);
    night_sub = sub_label(c);
    int third = (inner - 2 * 12) / 3;
    for (int i = 0; i < night_level_count; ++i) {
        char p[8];
        snprintf(p, sizeof p, "%d%%", night_percent(i));
        night_btn[i] = card_button(c, pad + i * (third + 12), third, p, i, pick_night, &night_lbl[i]);
    }

    return scr;
}

void settings_screen_update(void)
{
    char buf[48], a[16], b[16];
    int minute = clock_minute();
    if (lv_screen_active() == scr && minute == shown_minute && events_version == shown_version) return;
    shown_minute = minute;
    shown_version = events_version;

    if (clock_is_set()) {
        show_big_time(time_value, time_ampm, minute);
        lv_label_set_text(time_sub, weekday_long[clock_weekday()]);
    }
    if (wifi_value) {
        int sec, day;
        bool online_time = net_time_now(&sec, &day);
        if (online_time) {
            snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", weekday_long[clock_weekday()], tz_zones[tz_current()].name);
            lv_label_set_text(time_sub, buf);
        }
        lv_label_set_text(time_btn_lbl, online_time ? "Time zone" : "Set time");
        bool saved = net_has_saved();
        lv_label_set_text(wifi_value, saved ? net_saved_ssid() : "Not set up");
        lv_obj_set_style_text_color(wifi_value, lv_color_hex(saved ? text : muted), 0);
        lv_label_set_text(wifi_sub, !saved ? "Sets the time automatically"
                                    : net_status() == net_connected ? "Connected"
                                    : "Offline \xC2\xB7 still trying");
        lv_label_set_text(wifi_btn_lbl, saved ? "Change network" : "Set up Wi-Fi");
    }
    if (cal_value) {
        int n = cal_count();
        snprintf(buf, sizeof buf, "%d linked", n);
        lv_label_set_text(cal_value, n ? buf : "None");
        lv_obj_set_style_text_color(cal_value, lv_color_hex(n ? text : muted), 0);
        // The first calendar with a problem, else when they were last updated.
        cal_info_t in, show = { 0 };
        bool trouble = false;
        for (int i = 0; i < n && cal_info(i, &in); ++i)
            if (i == 0 || (!trouble && in.status != cal_ok)) show = in, trouble = in.status != cal_ok;
        char t[80];
        if (!n) lv_label_set_text(cal_sub, "Faces show samples");
        else if (show.status == cal_ok) {
            time_t at = (time_t)show.synced;
            struct tm tm;
            localtime_r(&at, &tm);
            snprintf(t, sizeof t, "Updated %s", clock_format_full(tm.tm_hour * 60 + tm.tm_min, a, sizeof a));
            lv_label_set_text(cal_sub, t);
        } else lv_label_set_text(cal_sub, cal_status_text(&show, t, sizeof t));
        lv_obj_set_style_text_color(cal_sub, lv_color_hex(n && trouble ? amber : muted), 0);
        lv_label_set_text(cal_btn_lbl, n ? "Manage" : "Link calendar");
    }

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

void settings_screen_open(void)
{
    shown_minute = -1;
    settings_screen_update();
    lv_screen_load(scr);
}
