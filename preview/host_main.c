// Preview harness: runs the Lineal Time UI against LVGL on a desktop computer,
// simulates touches and writes each screen as a raw RGB565 frame.
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- Fakes for the board ----------------------------------------------------
static int64_t fake_uptime;
static int64_t up(void) { return fake_uptime; }
static void brightness(int percent) { printf("  brightness -> %d%%\n", percent); }
bool storage_load(const char *key, void *buf, size_t size) { (void)key; (void)buf; (void)size; return false; }
void storage_save(const char *key, const void *buf, size_t size) { (void)buf; printf("  saved %s (%zu bytes)\n", key, size); }

// ---- Display and touch --------------------------------------------------------
static uint32_t ms;
static uint32_t tick_cb(void) { return ms; }
static uint16_t fb[1920 * 480];
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; ++y)
        memcpy(&fb[y * 1920 + a->x1], px + (y - a->y1) * w * 2, w * 2);
    lv_display_flush_ready(d);
}
static int touch_x, touch_y, touching;
static void read_cb(lv_indev_t *i, lv_indev_data_t *d)
{ (void)i; d->point.x = touch_x; d->point.y = touch_y; d->state = touching ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED; }
static void run(int n) { for (int i = 0; i < n; ++i) { ms += 300; lv_timer_handler(); } }
static void step_ms(int t) { for (int k = 0; k < t; k += 30) { ms += 30; lv_timer_handler(); } }
static void press(int x, int y, int hold_ms) { touch_x = x; touch_y = y; touching = 1; step_ms(hold_ms); touching = 0; run(2); }
static void drag(int x0, int x1, int y) { touch_x = x0; touch_y = y; touching = 1; step_ms(60);
    for (int k = 1; k <= 10; ++k) { touch_x = x0 + (x1 - x0) * k / 10; step_ms(30); } touching = 0; run(2); }
static void swipe(int x0, int y0, int x1, int y1) { touch_x = x0; touch_y = y0; touching = 1; step_ms(60);
    for (int k = 1; k <= 10; ++k) { touch_x = x0 + (x1 - x0) * k / 10; touch_y = y0 + (y1 - y0) * k / 10; step_ms(30); }
    touching = 0; run(2); }
static void swipe_left(void) { swipe(1400, 240, 500, 240); }
static void swipe_right(void) { swipe(500, 240, 1400, 240); }
static void swipe_up(void) { swipe(960, 420, 960, 80); }
static void swipe_down(void) { swipe(960, 80, 960, 420); }
static void dump(const char *name)
{
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(NULL);
    char path[64]; snprintf(path, sizeof path, "out_%s.raw", name);
    FILE *f = fopen(path, "wb"); fwrite(fb, 2, 1920 * 480, f); fclose(f);
    printf("wrote %s\n", path);
}

// Find a label by its text (on the active screen or the top layer) and tap it.
// With button_only, only labels sitting on something clickable count.
static lv_obj_t *find(lv_obj_t *o, const char *text, bool button_only)
{
    if (lv_obj_check_type(o, &lv_label_class) && !strcmp(lv_label_get_text(o), text) &&
        !lv_obj_has_flag_any(o, LV_OBJ_FLAG_HIDDEN) &&
        (!button_only || lv_obj_has_flag(lv_obj_get_parent(o), LV_OBJ_FLAG_CLICKABLE))) return o;
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return NULL;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) {
        lv_obj_t *r = find(lv_obj_get_child(o, i), text, button_only);
        if (r) return r;
    }
    return NULL;
}
static void tap(const char *text)
{
    lv_obj_t *o = NULL;
    for (int pass = 0; pass < 2 && !o; ++pass) {
        o = find(lv_layer_top(), text, pass == 0);
        if (!o) o = find(lv_screen_active(), text, pass == 0);
    }
    if (!o) { printf("!! no '%s' on screen\n", text); return; }
    lv_area_t a; lv_obj_get_coords(o, &a);
    press((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, 90);
}
static lv_obj_t *find_ta(lv_obj_t *o)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(o, &lv_textarea_class)) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) {
        lv_obj_t *r = find_ta(lv_obj_get_child(o, i));
        if (r) return r;
    }
    return NULL;
}
static void type_text(const char *t) { lv_obj_t *ta = find_ta(lv_screen_active()); if (ta) lv_textarea_set_text(ta, t); run(1); }
static void set_clock(int minute) { fake_uptime += ((minute - clock_minute()) % 1440 + 1440) % 1440 * 60 - clock_second(); run(3); }

int main(int argc, char **argv)
{
    int minute = argc > 1 ? atoi(argv[1]) : 14 * 60 + 45;
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(1920, 480);
    static uint8_t buf[1920 * 480 * 2];
    lv_display_set_buffers(d, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(d, flush);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, read_cb);

    ui_start(up, brightness);
    run(3);

    // First boot: Wi-Fi setup. The stand-in network layer (net_stub.c) lists a
    // few networks and rejects the password "wrong".
    dump("00a_wifi_welcome");
    tap("Choose Wi-Fi network");
    dump("00b_wifi_scanning");
    run(8);
    dump("00c_wifi_networks");
    tap("Maple Street");
    // The keyboard: Shift for one capital, then the symbols page for "^".
    press(380, 363, 60);          // Shift
    press(380, 217, 60);          // q -> Q
    press(509, 217, 60);          // w (back to lower case)
    tap("Show");
    dump("00d0_keyboard_letters");
    press(380, 436, 60);          // #+=
    press(1024, 217, 60);         // ^
    dump("00d1_keyboard_symbols");
    press(380, 436, 60);          // abc
    tap("Hide");
    type_text("wrong");
    dump("00d_wifi_password");
    tap("Join");
    dump("00e_wifi_connecting");
    run(10);
    dump("00f_wifi_bad_password");
    tap("Try again");
    type_text("correct horse");
    tap("Show");
    dump("00g_wifi_password_shown");
    tap("Join");
    run(10);
    dump("00h_time_zone");
    tap("Central");
    run(3);
    dump("00i_after_setup");
    settings_screen_open(true);
    run(1);
    dump("00i2_settings_online");
    // From Settings: the connected network opens its details, and Forget asks first.
    wifi_setup_open(setup_networks);
    run(8);
    dump("00j_networks_from_settings");
    tap("Maple Street");
    dump("00k_network_details");
    tap("Forget this network");
    dump("00l_forget_confirm");
    tap("Forget");
    run(8);
    dump("00m_after_forget");

    // The rest runs without Wi-Fi: forget it and set the time by hand.
    net_forget();
    set_time_open(false);
    run(3);
    dump("01_set_time_boot");

    // Set the time by dragging the track, pick Saturday, save.
    int area_x = 64 + 470 + 72, area_w = 1856 - area_x;
    press(area_x + minute * area_w / 1440, 176, 90);
    tap("Sat");
    dump("02_set_time");
    tap("Save");
    run(3);
    // Swipe left through every face (the last swipe wraps to the first), then right.
    const char *names[] = { "03_spectrum", "04_walnut", "05_glow", "06_daylight", "07_flap", "07b_sun",
                            "07c_words", "07d_moon", "07e_tape", "07f_world_bands", "07g_world_board" };
    for (int i = 0; i < ui_face_count(); ++i) {
        char extra[32];
        snprintf(extra, sizeof extra, "07z_private_%d", i - 11);
        dump(i < 11 ? names[i] : extra);
        swipe_left();
    }
    swipe_right();
    dump("07b_last_after_swipe_right");
    press(900, 450, 90);  // a tap still steps to the next face
    run(2);

    // Swipe up for settings, then add a reminder from 5:00 to 6:00 PM.
    swipe_up();
    dump("08_settings");
    tap("Manage");
    run(1);
    dump("08b_calendar");
    tap("Done");  // back to Settings
    tap("Install update");
    run(1);
    dump("08c_software");
    tap("Done");  // back to Settings
    tap("Time and night mode");
    dump("08d_time_page");
    tap("Add reminder");
    dump("09_add_reminder");
    drag(64 + (17 * 60 - 360) * 1792 / 1080, 64 + (18 * 60 - 360) * 1792 / 1080, 172);
    tap("Workout");
    tap("Daily");
    dump("10_add_reminder_edit");
    tap("Custom\xE2\x80\xA6");
    dump("11_keyboard");
    // Type a name and press the keyboard's OK key.
    {
        lv_obj_t *scr = lv_screen_active(), *ta = NULL, *kb = NULL;
        for (uint32_t i = 0; i < lv_obj_get_child_count(scr); ++i) {
            lv_obj_t *p = lv_obj_get_child(scr, i);
            for (uint32_t j = 0; j < lv_obj_get_child_count(p); ++j) {
                lv_obj_t *c = lv_obj_get_child(p, j);
                if (lv_obj_check_type(c, &lv_textarea_class)) ta = c;
                if (lv_obj_check_type(c, &lv_keyboard_class)) kb = c;
            }
        }
        lv_textarea_set_text(ta, "Water the plants");
        run(1);
        dump("11b_keyboard_typed");
        lv_obj_send_event(kb, LV_EVENT_READY, NULL);
        run(2);
    }
    tap("Add to day");
    run(3);
    dump("12a_time_page_with_reminder");
    tap("Done");
    run(3);
    dump("12_spectrum_with_reminder");
    swipe_left();
    dump("12b_walnut_with_reminder");  // 5:00 and 6:30 labels stagger
    swipe_right();

    // Re-open it from settings and tap the saved one to delete it.
    swipe_up();
    tap("Time and night mode");
    tap("Edit reminders");
    press(64 + (17 * 60 + 30 - 360) * 1792 / 1080, 172, 90);
    dump("13_delete_reminder");
    tap("Cancel");
    run(2);

    // Alarm editor from settings, then change settings on the panel.
    tap("Edit");
    dump("14_alarm");
    tap("Cancel");
    tap("24-hour");
    tap("50%");
    tap("On");  // alarm off
    dump("14b_settings_changed");
    tap("12-hour");
    tap("Off");  // alarm back on
    tap("25%");
    swipe_down();  // back to the main page
    run(2);
    dump("14b2_settings_after_back");
    swipe_down();  // closes settings
    run(2);
    dump("14c_after_swipe_down_close");

    // Swipe down on a face opens Set time.
    swipe_down();
    dump("14d_set_time_from_swipe");
    tap("Cancel");
    run(2);

    // Settings closes itself after a minute untouched.
    swipe_up();
    run(210);
    dump("14e_settings_timed_out");

    // Alert banner: 10 minutes before School pickup (Saturday has none; use Lunch-free check)
    set_clock(15 * 60 + 5);
    run(3);
    dump("15_after_time_jump");

    // Night
    set_clock(23 * 60 + 40);
    run(3);
    dump("16_nightstand");
    swipe_left();  // shows the day faces for a while
    dump("16b_day_face_at_night");
    run(210);      // a minute untouched: back to the Nightstand
    dump("16c_back_to_nightstand");
    press(900, 450, 90);
    swipe_left();  // peeking when the alarm goes off
    set_clock(6 * 60 + 30);
    run(3);
    dump("17_alarm_morning");
    set_clock(7 * 60 + 5);
    run(3);
    dump("18_day_again");
    // Next day (Monday) at 3:05 PM: 10 minutes before School pickup.
    fake_uptime += 86400;
    set_clock(15 * 60 + 5);
    run(3);
    dump("19_alert_banner");
    // An afternoon alarm (outside the Nightstand's hours) shows as a banner.
    alarm_on = true;
    alarm_minute = 16 * 60;
    set_clock(16 * 60);
    run(3);
    dump("19b_alarm_daytime");
    // Focus timer: press and hold a face, pick 25 / 5, then the looks and states.
    run(210);  // the alarm banner goes
    ui_show_face(0);
    run(3);
    press(900, 300, 900);
    dump("20a_focus_start");
    tap("25 / 5");
    run(4);
    dump("20b_focus_line_start");
    focus_debug_set(0, focus_work, 2, 18 * 60 + 24, false);
    run(2);
    dump("20c_focus_line");
    tap("Tiles");
    dump("20d_focus_tiles");
    tap("Pause");
    dump("20e_focus_tiles_paused");
    tap("Resume");
    focus_debug_set(0, focus_short_break, 2, 3 * 60 + 40, false);
    run(2);
    dump("20f_break_tiles");
    tap("Line");
    dump("20g_break_line");
    focus_debug_set(1, focus_work, 1, 37 * 60 + 10, false);
    swipe_left();  // a sideways swipe switches the look
    dump("20h_tiles_50");
    swipe_down();
    // Back on the faces: the pill, and the round on today's timeline.
    focus_debug_set(0, focus_work, 3, 18 * 60 + 24, false);
    run(3);
    for (int f = 0; f < ui_face_count(); ++f) {
        ui_show_face(f);
        run(3);
        char n[32];
        snprintf(n, sizeof n, "20i_pill_%d", f);
        dump(n);
    }
    // Walnut's pin near the middle: the pill steps aside.
    set_clock(14 * 60 + 40);
    focus_debug_set(0, focus_work, 3, 18 * 60 + 24, false);
    ui_show_face(1);
    run(3);
    dump("20i_pill_walnut_dodge");
    set_clock(16 * 60);
    // The round ends: a banner says the break has begun.
    ui_show_face(0);
    focus_debug_set(0, focus_work, 1, 1, false);
    run(8);
    dump("20j_break_banner");
    swipe_up();
    dump("20k_settings_focus_button");
    tap("Open");
    dump("20l_focus_from_settings");
    tap("Stop");
    dump("20m_focus_stopped");
    tap("Done");
    run(3);
    dump("20n_faces_after_stop");
    // World clock: choose places from Settings, then the two world faces.
    swipe_up();
    tap("Time and night mode");
    dump("21a_time_page_world_card");
    tap("Choose places");
    dump("21b_world_places");
    tap("Eastern");  // remove New York
    tap("India");    // add Mumbai
    tap("Pacific");  // full: says so
    dump("21c_world_places_full");
    tap("Done");
    tap("Done");
    for (int f = 9; f < 11; ++f) {
        ui_show_face(f);
        run(3);
        dump(f == 9 ? "21d_world_bands" : "21e_world_board");
    }
    for (int f = 11; f < ui_face_count(); ++f) {  // private faces, when they're there
        char name[32];
        snprintf(name, sizeof name, "21g_private_%d_workday", f - 11);
        ui_show_face(f);
        run(3);
        dump(name);
    }
    set_clock(8 * 60 + 10);
    ui_show_face(9);
    run(3);
    dump("21f_world_bands_morning");
    // FACES_AT="345,1020": also draw the newer faces at those minutes of day.
    const char *at = getenv("FACES_AT");
    for (; at && *at; at = strchr(at, ',') ? strchr(at, ',') + 1 : "") {
        int m = atoi(at);
        set_clock(m);
        for (int f = 4; f < ui_face_count(); ++f) {
            ui_show_face(f);
            run(3);
            char n[48];
            snprintf(n, sizeof n, "at%04d_%d", m, f);
            dump(n);
        }
    }
    printf("done minute=%d weekday=%d\n", clock_minute(), clock_weekday());
    return 0;
}
