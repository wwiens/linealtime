// Software screen, opened from Settings: this clock's version, and where to
// send a new one. The clock accepts a new version only while this screen is
// open. Swipe down or tap Done to go back; it also closes itself after five
// minutes without a touch (but not while a file is arriving).
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum { left = 64, right = 1856, gap = 24, card_y = 104, card_h = 336, pad = 32, split = 980 };
enum { bg = 0x0B0B0D, card_bg = 0x141519, amber = 0xFFB15C, amber_pressed = 0xE89A45, ink = 0x2A1A08,
       muted = 0x8E929C, text = 0xF2F3F5, line = 0x2A2C33, track = 0x24262C, good = 0x8FD694 };
enum { idle_close_ms = 5 * 60 * 1000 };

static lv_obj_t *scr, *address, *address_note, *qr, *version, *built, *chip, *note, *state, *bar, *bar_fill;
static void (*done)(void);
static bool serving;
static int bar_w;

static void close_screen(void)
{
    if (serving) update_server_stop();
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

static lv_obj_t *panel(int x, int w)
{
    lv_obj_t *c = ui_box(scr, x, card_y, w, card_h, card_bg, 20);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(line), 0);
    return c;
}

static lv_obj_t *wrapped(lv_obj_t *c, const lv_font_t *font, uint32_t color, int x, int y, int w)
{
    lv_obj_t *l = ui_label(c, font, color, 0, "");
    lv_obj_set_pos(l, x, y);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

lv_obj_t *update_screen_create(void (*on_done)(void))
{
    done = on_done;
    scr = ui_screen(bg);
    lv_obj_add_event_cb(scr, swiped, LV_EVENT_GESTURE, NULL);
    lv_obj_set_pos(ui_label(scr, &font_inter_18, muted, 4, "SOFTWARE"), left, 44);
    int dw = ui_font_text_width(&font_inter_semibold_18, 0, "Done") + 80;
    lv_obj_t *b = ui_button(scr, right - dw, 28, dw, 56, amber, 0, 14);
    lv_obj_set_style_bg_color(b, lv_color_hex(amber_pressed), LV_STATE_PRESSED);
    lv_obj_center(ui_label(b, &font_inter_semibold_18, ink, 0, "Done"));
    lv_obj_add_event_cb(b, tapped_done, LV_EVENT_CLICKED, NULL);
    const char *hint = "Swipe down to close";
    lv_obj_t *h = ui_label(scr, &font_inter_18, muted, 0, hint);
    lv_obj_set_pos(h, right - dw - 28 - ui_text_width(h, hint), 44);

    // Where to send a new version
    int lw = split - left - gap / 2;
    lv_obj_t *c = panel(left, lw);
    // A phone can scan this instead of typing the address.
    int qr_size = card_h - 2 * pad;
    qr = ui_qr(c, lw - pad - qr_size, pad, qr_size);
    lv_obj_set_pos(ui_label(c, &font_inter_15, muted, 2, "INSTALL A NEW VERSION"), pad, 28);
    lv_obj_t *l = ui_label(c, &font_inter_22, text, 0, "On a computer on the same Wi-Fi, open");
    lv_obj_set_pos(l, pad, 72);
    address = ui_label(c, &font_inter_light_44, amber, 0, "");
    lv_obj_set_pos(address, pad - 2, 112);
    address_note = wrapped(c, &font_inter_18, muted, pad, 196, lw - 3 * pad - qr_size);
    l = ui_label(c, &font_inter_18, muted, 0, "The page works while this screen is open.");
    lv_obj_set_pos(l, pad, card_h - pad - font_inter_18.line_height);

    // This clock
    int rx = split + gap / 2, rw = right - rx;
    c = panel(rx, rw);
    lv_obj_set_pos(ui_label(c, &font_inter_15, muted, 2, "THIS CLOCK"), pad, 28);
    version = ui_label(c, &font_inter_light_44, text, 0, "");
    lv_obj_set_pos(version, pad - 2, 60);
    built = ui_label(c, &font_inter_18, muted, 0, "");
    lv_obj_set_pos(built, pad, 124);
    chip = ui_label(c, &font_inter_18, muted, 0, "");
    lv_obj_set_pos(chip, pad, 152);
    note = wrapped(c, &font_inter_18, muted, pad, 192, rw - 2 * pad);
    state = wrapped(c, &font_inter_22, text, pad, card_h - pad - 22 - 36, rw - 2 * pad);
    bar_w = rw - 2 * pad;
    bar = ui_box(c, pad, card_h - pad - 10, bar_w, 10, track, 5);
    bar_fill = ui_box(bar, 0, 0, 0, 10, amber, 5);
    return scr;
}

static void refresh(void)
{
    update_status_t st;
    update_get_status(&st);
    char buf[96];
    switch (st.state) {
    case update_receiving:
        snprintf(buf, sizeof buf, "Installing a new version\xE2\x80\xA6 %d%%", st.percent);
        break;
    case update_installed: snprintf(buf, sizeof buf, "Installed. Restarting\xE2\x80\xA6"); break;
    case update_failed: snprintf(buf, sizeof buf, "%s", st.why); break;
    default: buf[0] = 0; break;
    }
    lv_label_set_text(state, buf);
    lv_obj_set_style_text_color(state, lv_color_hex(st.state == update_failed ? amber : text), 0);
    bool busy = st.state == update_receiving || st.state == update_installed;
    lv_obj_update_flag(bar, LV_OBJ_FLAG_HIDDEN, !busy);
    lv_obj_set_width(bar_fill, bar_w * (st.state == update_installed ? 100 : st.percent) / 100);

    const char *n = update_note();
    lv_label_set_text(note, n);
    lv_obj_set_style_text_color(note, lv_color_hex(update_note_is_problem() ? amber : good), 0);
}

void update_screen_open(void)
{
    char addr[40];
    serving = update_server_start(addr, sizeof addr);
    if (serving) {
        lv_label_set_text(address, addr);
        ui_qr_set(qr, addr);
        lv_obj_set_style_text_color(address, lv_color_hex(amber), 0);
        lv_label_set_text(address_note, "Then choose the firmware file. If the new version doesn't work, "
                                        "the clock goes back to this one.");
    } else {
        lv_label_set_text(address, "Not online");
        ui_qr_set(qr, NULL);
        lv_obj_set_style_text_color(address, lv_color_hex(muted), 0);
        lv_label_set_text(address_note, "The clock needs Wi-Fi to receive a new version. Set it up in "
                                        "Settings, then come back here.");
    }
    char buf[64];
    lv_label_set_text(version, update_version());
    snprintf(buf, sizeof buf, "Built %s", update_built());
    lv_label_set_text(built, buf);
    const char *cv = update_chip_version();
    if (cv[0]) snprintf(buf, sizeof buf, "Wi-Fi chip firmware %s", cv);
    else buf[0] = 0;
    lv_label_set_text(chip, buf);
    refresh();
    lv_screen_load(scr);
}

void update_screen_tick(void)
{
    if (lv_screen_active() != scr) return;
    update_status_t st;
    update_get_status(&st);
    if (st.state != update_receiving && lv_display_get_inactive_time(NULL) > idle_close_ms) {
        close_screen();
        return;
    }
    refresh();
}
