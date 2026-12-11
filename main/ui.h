#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The UI is drawn in landscape: 1920 x 480.
enum { ui_width = 1920, ui_height = 480 };

// ---- Clock (clock.c) --------------------------------------------------------
// ESP32: time and weekday are set by hand and advanced from a monotonic uptime
// counter. Linux (LINEALTIME_SYSTEM_TIME): read from the system clock.
extern const bool clock_manual;
void clock_init(int64_t (*uptime_seconds)(void));
void clock_set(int minute_of_day, int weekday);   // seconds restart at :00
void clock_set_exact(int second_of_day, int weekday);  // e.g. from network time
bool clock_is_set(void);
int clock_minute(void);              // 0..1439
int clock_second(void);              // 0..59
int clock_weekday(void);             // 0 = Monday .. 6 = Sunday
void clock_now(int *minute, int *weekday);  // both from one reading, so they agree at midnight
extern const char *const weekday_short[7];
extern const char *const weekday_long[7];

// The calendar date, once it is known (network time, or the Pi's clock).
// month 1..12, day 1..31, yday 0..365.
bool clock_date(int *year, int *month, int *day, int *yday);
extern const char *const month_long[12];

// ---- Sun and moon (sky.c) ------------------------------------------------------
// Today's sunrise and sunset, minutes of day, for the chosen time zone's city.
// False (and 6:30 / 18:30) when the date isn't known; both 0 or 1440 in
// polar night or midnight sun.
bool sky_sun_times(int *rise, int *set);
// The same for any place, given its local time's offset from UTC in minutes.
bool sky_sun_times_at(float lat, float lon, int utc_offset, int *rise, int *set);
int sky_utc_offset(void);            // this clock's local time minus UTC, in minutes
// The moon's age in days since new (0 .. 29.53); false when the date isn't known.
bool sky_moon_age(double *age);
// True south of the equator, where the moon's lit side is mirrored.
bool sky_southern(void);

// "3:05" (12-hour) or "15:05" (24-hour).
const char *clock_format(int minute_of_day, char *buf, size_t size);
// "AM"/"PM", or "" in 24-hour mode.
const char *clock_ampm(int minute_of_day);
// "3:05 PM" or "15:05".
const char *clock_format_full(int minute_of_day, char *buf, size_t size);
// "1h 5m" or "45m".
const char *clock_duration(int minutes, char *buf, size_t size);

// ---- Settings (settings.c), kept in flash -------------------------------------
extern bool clock_24h;
extern bool alarm_on;
extern int alarm_minute;
// Nightstand brightness: night_level picks one of night_level_count steps.
enum { night_level_count = 3 };
extern int night_level;
int night_percent(int level);        // 10, 25 or 50
enum { night_start = 22 * 60 };      // Nightstand mode starts at 10 PM
int night_end(void);                 // 30 min after the alarm, or 7 AM
bool is_night(int minute);
void settings_load(void);
void settings_save(void);

// Flash storage: storage_nvs.c on the board, stubs in the preview tool.
bool storage_load(const char *key, void *buf, size_t size);
void storage_save(const char *key, const void *buf, size_t size);

// ---- Wi-Fi (net_time.c on the board, net_stub.c in the preview and on the Pi) --
// net_supported is false on the Pi, which uses the system's own Wi-Fi and time.
enum { net_none, net_connecting, net_connected, net_offline,
       net_bad_password, net_not_found, net_failed };
typedef struct {
    char ssid[33];
    int8_t rssi;     // dBm
    bool secure;
} net_ap_t;
enum { net_ap_max = 24 };
extern const bool net_supported;
void net_start(void);

// ---- Sliding between faces (slide_esp.c on the board, slide_stub.c elsewhere) --
// The faces either side of the current one are drawn off screen ahead of
// time; a sideways drag then slides between them under the finger.
enum { slide_prev, slide_next };                       // sides
enum { slide_moving, slide_back, slide_to_prev, slide_to_next };  // results
bool slide_available(void);
void slide_forget(void);                       // the drawn neighbours are out of date
bool slide_has(int side);
void slide_prepare(int side, lv_obj_t *screen); // draw a neighbour (slow; do it when idle)
void slide_keep_current_as(int side);          // after a slide, the old screen is a neighbour
void slide_touch(void);
// A touch during landing: put the slide in place now (then slide_result says where).
void slide_finish_now(void);
// Up/down slides: dir +1 moves the picture down (the new screen comes from the
// top), -1 up. The new screen is loaded already; it is drawn off screen here.
bool slide_vertical_available(void);
bool slide_vstart(int dir, lv_obj_t *screen);
// A drag or slide took this touch: swipe and tap handlers leave it alone.
bool ui_swipe_taken(void);
void ui_show_face(int i);                     // used by the preview tool
int ui_face_count(void);                      // the day faces you swipe between
// Use the strip's copy of the face on one side as the copy of the screen.
void slide_adopt(int side);                        // finger down
bool slide_drag(int dx);                       // follow the finger; false if it can't slide
void slide_release(int dx, float speed);       // speed in pixels a second
int slide_result(void);
bool slide_busy(void);
void slide_end(void);                          // the real screen is drawn: show it again
void slide_log(const char *what, int ms);
bool net_has_saved(void);
const char *net_saved_ssid(void);
int net_status(void);
void net_scan(void);                              // starts a scan
int net_scan_results(net_ap_t *out, int max);     // -1 while scanning, strongest first
void net_join(const char *ssid, const char *password);  // saved once it works
void net_forget(void);
// Once network time has arrived: local time of day and weekday (0 = Monday).
bool net_time_now(int *second_of_day, int *weekday);

// ---- Time zones (timezones.c) ------------------------------------------------
typedef struct {
    const char *name, *places, *posix;
    float lat, lon;      // the first city's, in degrees (north and east positive)
} tz_zone_t;
enum { tz_count = 20 };
extern const tz_zone_t tz_zones[tz_count];
void tz_load(void);
bool tz_chosen(void);
int tz_current(void);                // index into tz_zones
void tz_choose(int index);           // saves and applies it

// ---- Events and reminders (events.c) ----------------------------------------
enum { alert_none, alert_at_start, alert_10_min };
enum { days_all = 0x7F, days_weekdays = 0x1F };

typedef struct {
    int16_t start, end;  // minutes of day
    uint32_t color;
    uint8_t days;        // bit 0 = Monday .. bit 6 = Sunday
    uint8_t alert;
    uint8_t once;        // removed after it ends
    uint8_t user;        // a saved reminder (can be deleted)
    char title[28];
} day_event_t;

enum { max_events = 40, max_day_events = 48 };  // reminders kept; events one day shows

void events_init(void);
// Events on a weekday, sorted by start time. Returns the count.
int events_on(int weekday, const day_event_t **out, int max);
bool events_add(const day_event_t *e);
// The linked calendars' week (day 0 is today); with none linked, the samples show.
struct cal_occ_s;
void events_set_week(const struct cal_occ_s *occ, int n, int today_weekday, bool any_linked);
void events_remove(const day_event_t *e);
// Drops "once" reminders that have ended.
void events_tick(int weekday, int minute);
// Bumps whenever events change, so faces know to rebuild.
extern int events_version;

// ---- World clock (world.c) ------------------------------------------------------
// Here, then up to world_max other time zones chosen in Settings.
enum { world_max = 3 };
typedef struct {
    char name[24];      // "London"; "Here" for this clock when its zone isn't known
    int zone;           // index into tz_zones, -1 for "Here"
    bool home;
    int offset;         // local time minus UTC, minutes, now (with daylight saving)
    int minute;         // local time of day
    int day;            // -1 yesterday, 0 today, 1 tomorrow, compared with here
    int weekday;        // 0 = Monday
    int rise, set;      // today's sunrise and sunset there, local minutes
    int shift;          // its time minus this clock's, minutes
} world_city_t;
void world_load(void);
int world_cities(world_city_t *out, int max);  // here first
bool world_chosen(int zone);
bool world_toggle(int zone);                     // false when already full
int world_choice_count(void);
// Local time minus UTC (minutes) for a POSIX TZ rule at a UTC time.
int world_tz_offset(const char *posix, int64_t utc);
// Whether a local minute on a local weekday is working time (9 to 5, Monday to Friday).
bool world_working(int minute, int weekday);

// ---- Focus timer (focus.c) ----------------------------------------------------
// Pomodoro rounds: focus, a short break, and after the last round a long break.
enum { focus_off, focus_running, focus_paused };                 // states
enum { focus_work, focus_short_break, focus_long_break };        // phases
enum { focus_no_change = -1, focus_done = -2 };                  // focus_tick results
enum { focus_rounds = 4, focus_preset_count = 2 };               // 25/5/15 and 50/10/30
enum { focus_line, focus_tiles };                                // the Focus screen's looks
enum { focus_color = 0xFF8A5C, focus_break_color = 0x5CD6A0 };
typedef struct {
    int state, phase, round, preset;
    int left_s, total_s;          // of this phase
    int next_phase, next_minutes; // next_phase -1 after the long break
} focus_status_t;
extern int focus_look;
void focus_start(int preset);
void focus_pause(bool pause);
void focus_skip(void);
void focus_stop(void);
void focus_get(focus_status_t *out);
// Main loop: the phase that just began, focus_done when the set ended, else focus_no_change.
int focus_tick(void);
int focus_phase_minutes(int preset, int phase);
const char *focus_phase_name(int phase);           // "Focus", "Break", "Long break"
const char *focus_left_text(int left_s, char *buf, size_t size);  // "18 min left"
// The focus round under way, as an event on today's timeline.
bool focus_today_block(day_event_t *out);
void focus_debug_set(int preset, int phase, int round, int left_s, bool paused);  // preview tool

// ---- Calendars ----------------------------------------------------------------
// cal.c reads an iCalendar feed as it downloads and works out the coming week.
typedef struct cal_feed cal_feed_t;
typedef struct cal_occ_s {
    int8_t day;          // 0 = today .. 6
    bool all_day;
    int16_t start, end;  // minutes of the day, in the clock's time
    uint32_t color;
    char title[sizeof(((day_event_t *)0)->title)];
} cal_occ_t;
// Events wholly outside [keep_from_day, keep_to_day] (days since 1970) are
// dropped while reading.
cal_feed_t *cal_feed_new(int32_t keep_from_day, int32_t keep_to_day);
void cal_feed_put(cal_feed_t *f, const char *data, int len);
void cal_feed_end(cal_feed_t *f);
bool cal_feed_ok(const cal_feed_t *f);           // it was an iCalendar file
const char *cal_feed_name(const cal_feed_t *f);  // X-WR-CALNAME, or ""
void cal_feed_free(cal_feed_t *f);
// Occurrences from today (days since 1970, in the clock's time) for 7 days.
int cal_feed_week(const cal_feed_t *f, int32_t today, uint32_t color, cal_occ_t *out, int max);
int32_t cal_today(void);
int32_t cal_days(int year, int month, int day);

// The linked calendars (cal_esp.c on the board, cal_stub.c elsewhere).
enum { cal_max = 3, cal_url_max = 400 };
enum { cal_never, cal_syncing, cal_ok, cal_no_network, cal_unreachable, cal_refused, cal_not_ical };
typedef struct {
    char name[32];        // from the calendar itself
    uint32_t color;
    int status;           // cal_*
    int http;             // the HTTP status when refused
    int64_t synced;       // time of the last good sync, 0 if never
    int events;           // timed events this week
} cal_info_t;
extern const bool cal_supported;
void cal_start(void);
int cal_count(void);
bool cal_info(int i, cal_info_t *out);
void cal_poll(void);                     // main loop: picks up new downloads
void cal_sync_now(void);
// The setup page the clock serves while its Calendar screen is open.
bool cal_server_start(char *address, int size);  // fills in "http://..."
void cal_server_stop(void);

// Software updates over Wi-Fi (update_esp.c on the board, update_stub.c elsewhere).
// The clock accepts a new version only while its Software screen is open.
enum { update_waiting, update_receiving, update_installed, update_failed };
typedef struct {
    int state;          // update_*
    int percent;        // while receiving
    const char *why;    // when failed
} update_status_t;
extern const bool update_supported;
void update_start(void);       // at boot: notes whether this version is new or a rollback
void update_tick(void);        // main loop: confirms a new version once it has proved itself
const char *update_version(void);       // this version, e.g. "e09d0af"
const char *update_built(void);         // "Dec 10 2026, 3:05 PM"
const char *update_note(void);          // "Updated from ...", "Went back to ...", or ""
bool update_note_is_problem(void);
const char *update_chip_version(void);  // the Wi-Fi chip's firmware, or ""
bool update_server_start(char *address, int size);
void update_server_stop(void);
void update_get_status(update_status_t *out);
// The panel flickers while a new version arrives, so the screen goes dark for it.
bool update_wants_dark(void);  // main loop: turn the backlight off (true) or back on
void update_is_dark(bool dark); // main loop: the backlight now matches

// ---- Drawing helpers (ui_util.c) --------------------------------------------
lv_obj_t *ui_screen(uint32_t bg);
lv_obj_t *ui_box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius);
// A QR code on a white tile (phones need the light margin to read it); hidden until set.
lv_obj_t *ui_qr(lv_obj_t *parent, int x, int y, int size);
void ui_qr_set(lv_obj_t *tile, const char *text);  // NULL hides it
lv_obj_t *ui_layer(lv_obj_t *parent);  // transparent full-size holder
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int letter_space,
                   const char *text);
int ui_text_width(lv_obj_t *label, const char *text);
// Lays event labels out along one row without overlaps: each starts at its
// anchor x (or after the one before), is cut short with "..." where the next
// begins, stays inside right_edge, and is hidden when there's no room at all.
// items[i] is what moves (NULL to skip); texts[i] its label, lead px into it.
void ui_spread_labels(lv_obj_t *const *items, lv_obj_t *const *texts, const int *anchor, int n, int lead,
                      int right_edge, int gap);
int ui_font_text_width(const lv_font_t *font, int letter_space, const char *text);
// Top of a label whose CSS box (line-height: 1) starts at css_top with font size px.
int ui_top_lh1(const lv_font_t *font, int css_top, int px);
// Top of a label so that its baseline lands on baseline_y.
int ui_top_for_baseline(const lv_font_t *font, int baseline_y);
int ui_baseline(const lv_font_t *font, int top);
lv_color_t ui_hsl(int hue, int sat, int light);
void ui_set_opa(lv_obj_t *obj, lv_opa_t opa);
// Tablet-style keyboard (ui_keyboard.c) filling the screen below y, typing
// into ta. Done sends LV_EVENT_READY to the keyboard.
lv_obj_t *ui_keyboard_create(lv_obj_t *parent, lv_obj_t *ta, int y);
void ui_keyboard_reset(lv_obj_t *kb);   // back to lower case letters
// A flat button with rounded corners and pressed feedback.
lv_obj_t *ui_button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t fill, uint32_t border,
                    int radius);
// "Part of day" name for a minute.
const char *ui_part_of_day(int minute);

// Split-flap tiles (flap_tiles.c): one character each, flipping when it changes.
typedef struct {
    lv_obj_t *box, *top_l, *bot_l, *flap, *flap_l;
    const lv_font_t *font;
    int w, h;
    char shown[4], target[4];
} flap_tile_t;
void flap_tile_make(flap_tile_t *t, lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font);
void flap_tile_show(flap_tile_t *t, const char *text, bool animate);
void flap_tile_color(flap_tile_t *t, uint32_t color);

// ---- Screens ----------------------------------------------------------------
typedef struct {
    lv_obj_t *screen;
    // Called often; changed is true when the minute, day, events or settings changed.
    void (*update)(int minute, int second, bool changed);
    // Optional: the x of something near the top centre that moves (Walnut's
    // pin), for the focus pill to step aside from; -1 when nothing is there.
    int (*top_busy_x)(void);
} face_t;

face_t spectrum_create(void);
face_t walnut_create(void);
face_t glow_create(void);
face_t daylight_create(void);
face_t flap_create(void);
face_t sun_create(void);
face_t words_create(void);
face_t moon_create(void);
face_t world_create(void);           // World bands
face_t board_create(void);           // World departures
// face_gift.c: private faces, only in builds that have the file. Makes up to
// max faces into out and returns how many.
int gift_faces(face_t *out, int max);
face_t tape_create(void);
face_t nightstand_create(void);

// Set Time doubles as the alarm editor.
lv_obj_t *set_time_create(void (*on_done)(bool saved));
void set_time_open(bool allow_cancel);
void alarm_open(void);

lv_obj_t *add_reminder_create(void (*on_done)(bool saved));
void add_reminder_open(void);

// Settings panel (settings_screen.c). It changes settings itself and asks the
// screen manager to open the other screens.
enum { settings_close, settings_set_time, settings_alarm, settings_reminders, settings_wifi,
       settings_time_zone, settings_calendar, settings_software, settings_focus, settings_world };
lv_obj_t *settings_screen_create(void (*on_action)(int action));
void settings_screen_open(bool fresh);  // fresh: the main page, else the page last shown
bool settings_screen_showing(void);     // either page
void settings_screen_update(void);   // refresh the readouts

// Calendar screen (cal_screen.c): the setup address and the linked calendars.
lv_obj_t *cal_screen_create(void (*on_done)(void));
void cal_screen_open(void);
void cal_screen_tick(void);
const char *cal_status_text(const cal_info_t *in, char *buf, int size);

// Software screen (update_screen.c): this version and the update page's address.
lv_obj_t *update_screen_create(void (*on_done)(void));
// World clock places (world_screen.c): pick the places the world faces show.
lv_obj_t *world_screen_create(void (*on_done)(void));
void world_screen_open(void);
void world_screen_tick(void);
// Focus screen (focus_screen.c): start, watch and stop the focus timer.
lv_obj_t *focus_screen_create(void (*on_done)(void));
void focus_screen_open(void);
void focus_screen_tick(void);
bool focus_screen_showing(void);
void update_screen_open(void);
void update_screen_tick(void);

// Wi-Fi setup (wifi_setup.c): welcome, network list, password, connecting,
// time zone. on_done(true) once the clock has network time and a time zone,
// on_done(false) when backed out; on_manual when "set the time by hand" is chosen.
enum { setup_welcome, setup_networks, setup_reconnect, setup_time_zone };
lv_obj_t *wifi_setup_create(void (*on_done)(bool online), void (*on_manual)(void));
void wifi_setup_open(int page);
void wifi_setup_tick(void);             // called from the main loop

void ui_start(int64_t (*uptime_seconds)(void), void (*set_brightness)(int percent));
