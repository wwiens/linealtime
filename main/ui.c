// Screen manager. Tap a face to switch faces, hold any face for the menu
// (Set time / Add reminder / Alarm). At night the Nightstand face takes over;
// tapping it steps the brightness.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum { face_count = 5 };
static face_t faces[face_count], night;
static int active;
static int last_minute = -1, last_version = -1;
static bool force;
static lv_obj_t *menu, *alarm_caption, *banner, *banner_dot, *banner_text;
static lv_timer_t *banner_timer;
static void (*brightness)(int percent);
static const int night_levels[] = { 10, 25, 50 };
static int night_level = 1, current_brightness = -1, alerted_stamp = -1, alarm_stamp = -1;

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

static void go_home(void)
{
    lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
    bool at_night = clock_is_set() && is_night(clock_minute());
    lv_screen_load(at_night ? night.screen : faces[active].screen);
    set_brightness(at_night ? night_levels[night_level] : 100);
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
    if (!clock_is_set()) return;
    int minute = clock_minute(), day = clock_weekday();
    events_tick(day, minute);
    check_alerts(day, minute);

    bool at_night = is_night(minute);
    if (showing_face()) {
        lv_obj_t *want = at_night ? night.screen : faces[active].screen;
        if (lv_screen_active() != want) go_home();
        // Visual alarm: full brightness at the alarm time.
        int stamp = day * 1440 + minute;
        if (at_night && alarm_on && minute == alarm_minute && alarm_stamp != stamp) {
            alarm_stamp = stamp;
            set_brightness(100);
        }
    }

    face_t *f = at_night ? &night : &faces[active];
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
    night_level = (night_level + 1) % 3;
    set_brightness(night_levels[night_level]);
}

// ---- Hold menu -------------------------------------------------------------------
static lv_obj_t *format_caption;

static void show_format_caption(void)
{
    if (format_caption) lv_label_set_text(format_caption, clock_24h ? "24-hour \xC2\xB7 tap for 12-hour"
                                                                    : "12-hour \xC2\xB7 tap for 24-hour");
}

static void open_menu(lv_event_t *e)
{
    (void)e;
    char t[16];
    lv_label_set_text(alarm_caption, alarm_on ? clock_format_full(alarm_minute, t, sizeof t) : "Off");
    show_format_caption();
    lv_obj_remove_flag(menu, LV_OBJ_FLAG_HIDDEN);
}

static void menu_choice(lv_event_t *e)
{
    int choice = (int)(intptr_t)lv_event_get_user_data(e);
    if (choice == 0 && !clock_manual) {
        // System time: the first button just flips 12/24-hour.
        clock_24h = !clock_24h;
        settings_save();
        show_format_caption();
        force = true;
        return;
    }
    lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
    if (choice == 0) set_time_open(true);
    else if (choice == 1) add_reminder_open();
    else if (choice == 2) alarm_open();
}

static void menu_backdrop(lv_event_t *e)
{
    if (lv_event_get_target(e) == menu) lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
}

static void build_menu(void)
{
    menu = ui_box(lv_layer_top(), 0, 0, ui_width, ui_height, 0x000000, 0);
    lv_obj_set_style_bg_opa(menu, 190, 0);
    lv_obj_add_flag(menu, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(menu, menu_backdrop, LV_EVENT_CLICKED, NULL);
    const char *names[] = { clock_manual ? "Set time" : "Clock format", "Add reminder", "Alarm" };
    static const char *const notes[] = { "Time, weekday, 12/24-hour", "Drag a time across the day", "" };
    int w = 380, h = 150, g = 40, x0 = (ui_width - 3 * w - 2 * g) / 2;
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *b = ui_button(menu, x0 + i * (w + g), (ui_height - h) / 2, w, h, 0x16171B, 0x2A2C33, 20);
        lv_obj_t *l = ui_label(b, &font_inter_semibold_26, 0xF2F3F5, 0, names[i]);
        lv_obj_set_pos(l, 32, 38);
        lv_obj_t *c = ui_label(b, &font_inter_18, 0x8E929C, 0, notes[i]);
        lv_obj_set_pos(c, 32, 84);
        if (i == 2) alarm_caption = c;
        if (i == 0 && !clock_manual) format_caption = c;
        lv_obj_add_event_cb(b, menu_choice, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    lv_obj_t *hint = ui_label(menu, &font_inter_18, 0x8E929C, 0, "Tap outside to close");
    lv_obj_set_pos(hint, (ui_width - ui_text_width(hint, "Tap outside to close")) / 2, 400);
    lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);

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
    go_home();
    tick(NULL);
}

void ui_start(int64_t (*uptime_seconds)(void), void (*set_brightness_fn)(int percent))
{
    brightness = set_brightness_fn;
    clock_init(uptime_seconds);
    settings_load();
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
        lv_obj_add_event_cb(faces[i].screen, open_menu, LV_EVENT_LONG_PRESSED, NULL);
    }
    lv_obj_add_flag(night.screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(night.screen, night_tapped, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(night.screen, open_menu, LV_EVENT_LONG_PRESSED, NULL);

    set_time_create(screen_done);
    add_reminder_create(screen_done);
    build_menu();

    for (lv_indev_t *in = lv_indev_get_next(NULL); in; in = lv_indev_get_next(in))
        if (lv_indev_get_type(in) == LV_INDEV_TYPE_POINTER) lv_indev_set_long_press_time(in, 700);

    active = 0;
    // A fresh boot on the ESP32 has no time yet: start in the picker.
    if (clock_manual) set_time_open(false);
    else go_home();
    lv_timer_create(tick, 250, NULL);
    tick(NULL);
}
