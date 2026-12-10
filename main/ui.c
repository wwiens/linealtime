// Screen manager. Swipe left/right (or tap) to switch faces, swipe up for the
// settings panel, swipe down for Set time. At night the Nightstand face takes
// over; tapping it steps the brightness, and swiping sideways shows the day
// faces until they go a minute untouched.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum { face_count = 5 };
static face_t faces[face_count], night;
static int active;
static int last_minute = -1, last_version = -1;
static bool force;
static lv_obj_t *settings_scr;
static bool manual_from_setup;  // Set Time was opened from Wi-Fi setup
static bool back_to_settings;  // a screen opened from settings returns there
// At night a sideways swipe on the Nightstand shows the day faces ("peeking")
// until the screen goes untouched for idle_ms or the alarm goes off.
static bool night_peek;
enum { idle_ms = 60000 };  // settings, and day faces at night, give up after this
static lv_obj_t *banner, *banner_dot, *banner_text;
static lv_timer_t *banner_timer;
static void (*brightness)(int percent);
static bool boot_picker;  // the untouched first-boot time picker is showing
static int current_brightness = -1, alerted_stamp = -1, alarm_stamp = -1;

static void set_brightness(int percent)
{
    if (percent == current_brightness) return;
    current_brightness = percent;
    if (brightness) brightness(percent);
}

static bool showing_face(void)
{
    lv_obj_t *s = lv_screen_active();
    if (s == night.screen) return true;
    for (int i = 0; i < face_count; ++i)
        if (s == faces[i].screen) return true;
    return false;
}

// Whether the Nightstand should be showing at this minute.
static bool nightstand_due(int minute)
{
    return is_night(minute) && !night_peek;
}

static void go_home(void)
{
    bool at_night = clock_is_set() && nightstand_due(clock_minute());
    lv_screen_load(at_night ? night.screen : faces[active].screen);
    set_brightness(at_night ? night_percent(night_level) : 100);
    force = true;
}

// ---- Alerts ---------------------------------------------------------------------
static void hide_banner(lv_timer_t *t)
{
    (void)t;
    lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
}

static void banner_tapped(lv_event_t *e)
{
    (void)e;
    hide_banner(NULL);
}

static void check_alerts(int day, int minute)
{
    int stamp = day * 1440 + minute;
    if (stamp == alerted_stamp) return;
    const day_event_t *ev[max_day_events];
    int n = events_on(day, ev, max_day_events);
    for (int i = 0; i < n; ++i) {
        int at = ev[i]->start - (ev[i]->alert == alert_10_min ? 10 : 0);
        if (ev[i]->alert == alert_none || at != minute) continue;
        char buf[64];
        snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", ev[i]->title,
                 ev[i]->alert == alert_10_min ? "in 10 minutes" : "now");
        lv_label_set_text(banner_text, buf);
        lv_obj_set_style_bg_color(banner_dot, lv_color_hex(ev[i]->color), 0);
        lv_obj_set_style_border_color(banner, lv_color_hex(ev[i]->color), 0);
        int w = 76 + ui_text_width(banner_text, buf);
        lv_obj_set_width(banner, w);
        lv_obj_set_x(banner, (ui_width - w) / 2);
        lv_obj_remove_flag(banner, LV_OBJ_FLAG_HIDDEN);
        lv_timer_reset(banner_timer);
        lv_timer_resume(banner_timer);
        if (lv_screen_active() == night.screen) set_brightness(100);
        break;
    }
    alerted_stamp = stamp;
}

// ---- Main loop ------------------------------------------------------------------
static void tick(lv_timer_t *timer)
{
    (void)timer;
    wifi_setup_tick();
    if (!clock_is_set()) return;
    if (boot_picker) {  // network time arrived while the boot picker was up
        boot_picker = false;
        go_home();
    }
    int minute = clock_minute(), day = clock_weekday();
    events_tick(day, minute);
    check_alerts(day, minute);

    if (lv_screen_active() == settings_scr) {
        if (lv_display_get_inactive_time(NULL) > idle_ms) {
            back_to_settings = false;
            go_home();
        } else {
            settings_screen_update();
        }
    }

    if (night_peek && (!is_night(minute) || (showing_face() &&
                                            lv_display_get_inactive_time(NULL) > idle_ms)))
        night_peek = false;  // morning came, or nobody is looking

    bool at_night = is_night(minute);
    if (showing_face()) {
        // Visual alarm: back to the Nightstand at full brightness.
        int stamp = day * 1440 + minute;
        bool alarm_now = at_night && alarm_on && minute == alarm_minute && alarm_stamp != stamp;
        if (alarm_now) night_peek = false;
        lv_obj_t *want = nightstand_due(minute) ? night.screen : faces[active].screen;
        if (lv_screen_active() != want) go_home();
        if (alarm_now) {
            alarm_stamp = stamp;
            set_brightness(100);
        }
    }

    face_t *f = nightstand_due(minute) ? &night : &faces[active];
    if (lv_screen_active() != f->screen) return;
    bool changed = force || minute != last_minute || events_version != last_version;
    force = false;
    last_minute = minute;
    last_version = events_version;
    f->update(minute, clock_second(), changed);
}

static void tapped(lv_event_t *e)
{
    (void)e;
    active = (active + 1) % face_count;
    go_home();
    tick(NULL);
}

static void night_tapped(lv_event_t *e)
{
    (void)e;
    night_level = (night_level + 1) % night_level_count;
    settings_save();
    set_brightness(night_percent(night_level));
}

// ---- Swipes and the settings panel ------------------------------------------------
// Left/right: next/previous face. Up: settings. Down: Set time (the Pi has no
// manual time, so down opens settings there too).

static void open_settings(void)
{
    back_to_settings = false;
    settings_screen_open();
}

static void swiped(lv_event_t *e)
{
    lv_indev_t *in = lv_indev_active();
    lv_dir_t dir = lv_indev_get_gesture_dir(in);
    lv_indev_wait_release(in);  // the swipe is not also a tap
    if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
        // On the Nightstand this shows the day faces for a while.
        if (lv_event_get_current_target_obj(e) == night.screen) night_peek = true;
        active = (active + (dir == LV_DIR_LEFT ? 1 : face_count - 1)) % face_count;
        go_home();
        tick(NULL);
    } else if (dir == LV_DIR_BOTTOM && clock_manual) {
        back_to_settings = false;
        int sec, day;
        // With network time, setting it by hand would be undone at once.
        if (net_time_now(&sec, &day)) wifi_setup_open(setup_networks);
        else set_time_open(true);
    } else {
        open_settings();
    }
}

static void settings_action(int action)
{
    back_to_settings = action != settings_close;
    if (action == settings_set_time) set_time_open(true);
    else if (action == settings_alarm) alarm_open();
    else if (action == settings_reminders) add_reminder_open();
    else if (action == settings_wifi) wifi_setup_open(setup_networks);
    else {
        go_home();
        tick(NULL);
    }
}

static void build_banner(void)
{
    banner = ui_box(lv_layer_top(), 0, 24, 400, 64, 0x1D1F25, 32);
    lv_obj_set_style_border_width(banner, 2, 0);
    lv_obj_add_flag(banner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(banner, banner_tapped, LV_EVENT_CLICKED, NULL);
    banner_dot = ui_box(banner, 26, (60 - 14) / 2, 14, 14, 0xFFFFFF, LV_RADIUS_CIRCLE);
    banner_text = ui_label(banner, &font_inter_22, 0xF2F3F5, 0, "");
    lv_obj_set_pos(banner_text, 52, (60 - font_inter_22.line_height) / 2);
    lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
    banner_timer = lv_timer_create(hide_banner, 60000, NULL);
    lv_timer_pause(banner_timer);
}

static void screen_done(bool saved)
{
    (void)saved;
    if (manual_from_setup) {
        manual_from_setup = false;
        if (!clock_is_set()) {  // backed out of Set Time: back to Wi-Fi setup
            wifi_setup_open(net_has_saved() ? setup_reconnect : setup_welcome);
            return;
        }
    }
    boot_picker = false;
    if (back_to_settings) {
        open_settings();
        return;
    }
    go_home();
    tick(NULL);
}

// Wi-Fi setup finished (online) or was backed out of.
static void wifi_done(bool online)
{
    (void)online;
    int sec, day;  // copy network time now rather than wait for the next tick
    if (!clock_is_set() && net_time_now(&sec, &day)) clock_set_exact(sec, day);
    if (!clock_is_set()) {  // nothing to show without a time
        wifi_setup_open(setup_welcome);
        return;
    }
    boot_picker = false;
    if (back_to_settings) {
        open_settings();
        return;
    }
    go_home();
    tick(NULL);
}

// "Set the time by hand" from Wi-Fi setup.
static void wifi_manual(void)
{
    manual_from_setup = true;
    boot_picker = !clock_is_set();  // network time may still arrive and close it
    set_time_open(true);
}

void ui_start(int64_t (*uptime_seconds)(void), void (*set_brightness_fn)(int percent))
{
    brightness = set_brightness_fn;
    clock_init(uptime_seconds);
    settings_load();
    tz_load();
    events_init();

    faces[0] = spectrum_create();
    faces[1] = walnut_create();
    faces[2] = glow_create();
    faces[3] = daylight_create();
    faces[4] = week_create();
    night = nightstand_create();
    for (int i = 0; i < face_count; ++i) {
        lv_obj_add_flag(faces[i].screen, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(faces[i].screen, tapped, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_add_event_cb(faces[i].screen, swiped, LV_EVENT_GESTURE, NULL);
    }
    lv_obj_add_flag(night.screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(night.screen, night_tapped, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(night.screen, swiped, LV_EVENT_GESTURE, NULL);

    set_time_create(screen_done);
    wifi_setup_create(wifi_done, wifi_manual);
    add_reminder_create(screen_done);
    settings_scr = settings_screen_create(settings_action);
    build_banner();

    active = 0;
    // A fresh boot on the ESP32 has no time yet: start in the picker.
    if (clock_manual && !clock_is_set()) {
        if (net_supported) {
            // First boot: walk through Wi-Fi. Later boots: wait for the saved network.
            wifi_setup_open(net_has_saved() ? setup_reconnect : setup_welcome);
        } else {
            set_time_open(false);
            boot_picker = true;
        }
    }
    else go_home();
    lv_timer_create(tick, 250, NULL);
    tick(NULL);
}
