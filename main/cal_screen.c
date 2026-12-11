// Calendar screen, opened from Settings: where to go on a phone or computer to
// link a Google Calendar, and how each linked calendar is doing. The clock
// serves that setup page only while this screen is open. Swipe down or tap
// Done to go back; it also closes itself after five minutes without a touch.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <time.h>

enum { left = 64, right = 1856, gap = 24, card_y = 104, card_h = 336, pad = 32, split = 980, row_h = 78 };
enum { bg = 0x0B0B0D, card_bg = 0x141519, amber = 0xFFB15C, amber_pressed = 0xE89A45, ink = 0x2A1A08,
       muted = 0x8E929C, text = 0xF2F3F5, line = 0x2A2C33, btn_bg = 0x16171B };
enum { idle_close_ms = 5 * 60 * 1000 };

static lv_obj_t *scr, *address, *address_note, *qr, *dots[cal_max], *names[cal_max], *states[cal_max], *empty_name,
    *empty_state, *sync_btn;
static void (*done)(void);
static bool serving;

const char *cal_status_text(const cal_info_t *in, char *buf, int size)
{
    char t[16];
    switch (in->status) {
    case cal_ok: {
        time_t at = (time_t)in->synced;
        struct tm tm;
        localtime_r(&at, &tm);
        snprintf(buf, size, "%d event%s this week \xC2\xB7 updated %s", in->events, in->events == 1 ? "" : "s",
                 clock_format_full(tm.tm_hour * 60 + tm.tm_min, t, sizeof t));
        break;
    }
    case cal_no_network: snprintf(buf, size, "Waiting for Wi-Fi"); break;
    case cal_unreachable: snprintf(buf, size, "Couldn't reach it \xC2\xB7 trying again soon"); break;
    case cal_refused:
        if (in->http == 401 || in->http == 403)
            snprintf(buf, size, "Not allowed \xC2\xB7 link the secret iCal address");
        else
            snprintf(buf, size, in->http == 404 ? "Address not found \xC2\xB7 link it again"
                                                : "Refused (HTTP %d) \xC2\xB7 link it again", in->http);
        break;
    case cal_not_ical: snprintf(buf, size, "That address isn't a calendar feed"); break;
    default: snprintf(buf, size, "Downloading\xE2\x80\xA6"); break;
    }
    return buf;
}

static void close_screen(void)
{
    if (serving) cal_server_stop();
    serving = false;
    if (done) done();
}

static void tapped_done(lv_event_t *e)
{
    (void)e;
    close_screen();
}

static void swiped(lv_event_t *e)
{
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (ui_swipe_taken() || lv_indev_get_gesture_dir(in) != LV_DIR_BOTTOM) return;
    lv_indev_wait_release(in);
    close_screen();
}

static void sync_now(lv_event_t *e)
{
    (void)e;
    cal_sync_now();
}

static lv_obj_t *panel(int x, int w)
{
    lv_obj_t *c = ui_box(scr, x, card_y, w, card_h, card_bg, 20);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(line), 0);
    return c;
}

lv_obj_t *cal_screen_create(void (*on_done)(void))
{
    done = on_done;
    scr = ui_screen(bg);
    lv_obj_add_event_cb(scr, swiped, LV_EVENT_GESTURE, NULL);
    lv_obj_set_pos(ui_label(scr, &font_inter_18, muted, 4, "CALENDAR"), left, 44);
    int dw = ui_font_text_width(&font_inter_semibold_18, 0, "Done") + 80;
    lv_obj_t *b = ui_button(scr, right - dw, 28, dw, 56, amber, 0, 14);
    lv_obj_set_style_bg_color(b, lv_color_hex(amber_pressed), LV_STATE_PRESSED);
    lv_obj_center(ui_label(b, &font_inter_semibold_18, ink, 0, "Done"));
    lv_obj_add_event_cb(b, tapped_done, LV_EVENT_CLICKED, NULL);
    const char *hint = "Swipe down to close";
    lv_obj_t *h = ui_label(scr, &font_inter_18, muted, 0, hint);
    lv_obj_set_pos(h, right - dw - 28 - ui_text_width(h, hint), 44);

    // How to link one
    int lw = split - left - gap / 2;
    lv_obj_t *c = panel(left, lw);
    // A phone can scan this instead of typing the address.
    int qr_size = card_h - 2 * pad;
    qr = ui_qr(c, lw - pad - qr_size, pad, qr_size);
    lv_obj_set_pos(ui_label(c, &font_inter_15, muted, 2, "LINK A GOOGLE CALENDAR"), pad, 28);
    lv_obj_t *l = ui_label(c, &font_inter_22, text, 0, "On a phone or computer on the same Wi-Fi, open");
    lv_obj_set_pos(l, pad, 72);
    address = ui_label(c, &font_inter_light_44, amber, 0, "");
    lv_obj_set_pos(address, pad - 2, 112);
    address_note = ui_label(c, &font_inter_18, muted, 0, "");
    lv_obj_set_pos(address_note, pad, 196);
    lv_obj_set_width(address_note, lw - 3 * pad - qr_size);
    lv_label_set_long_mode(address_note, LV_LABEL_LONG_MODE_WRAP);
    l = ui_label(c, &font_inter_18, muted, 0, "The page works while this screen is open.");
    lv_obj_set_pos(l, pad, card_h - pad - font_inter_18.line_height);

    // Linked calendars
    int rx = split + gap / 2, rw = right - rx;
    c = panel(rx, rw);
    lv_obj_set_pos(ui_label(c, &font_inter_15, muted, 2, "LINKED CALENDARS"), pad, 28);
    for (int i = 0; i < cal_max; ++i) {
        int y = 68 + i * row_h;
        dots[i] = ui_box(c, pad, y + 8, 14, 14, 0xFFFFFF, LV_RADIUS_CIRCLE);
        names[i] = ui_label(c, &font_inter_22, text, 0, "");
        lv_obj_set_pos(names[i], pad + 28, y);
        states[i] = ui_label(c, &font_inter_18, muted, 0, "");
        lv_obj_set_pos(states[i], pad + 28, y + 32);
    }
    empty_name = ui_label(c, &font_inter_22, text, 0, "None yet");
    lv_obj_set_pos(empty_name, pad, 68);
    empty_state = ui_label(c, &font_inter_18, muted, 0, "Until one is linked, the faces show sample appointments.");
    lv_obj_set_pos(empty_state, pad, 100);
    int sw = ui_font_text_width(&font_inter_18, 0, "Sync now") + 56;
    sync_btn = ui_button(c, rw - pad - sw, card_h - pad - 56, sw, 56, btn_bg, line, 14);
    lv_obj_center(ui_label(sync_btn, &font_inter_18, text, 0, "Sync now"));
    lv_obj_add_event_cb(sync_btn, sync_now, LV_EVENT_CLICKED, NULL);
    return scr;
}

static void refresh(void)
{
    char buf[80];
    int n = cal_count();
    for (int i = 0; i < cal_max; ++i) {
        cal_info_t in;
        bool on = i < n && cal_info(i, &in);
        if (on) {
            lv_obj_set_style_bg_color(dots[i], lv_color_hex(in.color), 0);
            lv_label_set_text(names[i], in.name);
            lv_label_set_text(states[i], cal_status_text(&in, buf, sizeof buf));
            lv_obj_set_style_text_color(states[i], lv_color_hex(in.status == cal_ok ? muted : amber), 0);
        }
        ui_set_opa(dots[i], on ? LV_OPA_COVER : LV_OPA_TRANSP);
        if (!on) lv_label_set_text(names[i], ""), lv_label_set_text(states[i], "");
    }
    lv_obj_t *only_empty[] = { empty_name, empty_state }, *only_linked[] = { sync_btn };
    for (int i = 0; i < 2; ++i) lv_obj_update_flag(only_empty[i], LV_OBJ_FLAG_HIDDEN, n > 0);
    lv_obj_update_flag(only_linked[0], LV_OBJ_FLAG_HIDDEN, n == 0);
}

void cal_screen_open(void)
{
    char addr[40];
    serving = cal_server_start(addr, sizeof addr);
    if (serving) {
        lv_label_set_text(address, addr);
        ui_qr_set(qr, addr);
        lv_obj_set_style_text_color(address, lv_color_hex(amber), 0);
        lv_label_set_text(address_note, "Then paste the calendar's secret address in iCal format. "
                                        "The page shows where to find it in Google Calendar.");
    } else {
        lv_label_set_text(address, "Not online");
        ui_qr_set(qr, NULL);
        lv_obj_set_style_text_color(address, lv_color_hex(muted), 0);
        lv_label_set_text(address_note, "The clock needs Wi-Fi to link a calendar. Set it up in Settings, "
                                        "then come back here.");
    }
    refresh();
    lv_screen_load(scr);
}

void cal_screen_tick(void)
{
    if (lv_screen_active() != scr) return;
    if (lv_display_get_inactive_time(NULL) > idle_close_ms) {
        close_screen();
        return;
    }
    refresh();
}
