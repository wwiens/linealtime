#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The UI is drawn in landscape: 1920 x 480.
enum { ui_width = 1920, ui_height = 480 };

// ---- Clock (clock.c) --------------------------------------------------------
// ESP32: time and weekday are set by hand and advanced from a monotonic uptime
// counter. Linux (CLOCKLINE_SYSTEM_TIME): read from the system clock.
extern const bool clock_manual;
void clock_init(int64_t (*uptime_seconds)(void));
void clock_set(int minute_of_day, int weekday);   // seconds restart at :00
void clock_set_exact(int second_of_day, int weekday);  // e.g. from network time
bool clock_is_set(void);
int clock_minute(void);              // 0..1439
int clock_second(void);              // 0..59
int clock_weekday(void);             // 0 = Monday .. 6 = Sunday
extern const char *const weekday_short[7];
extern const char *const weekday_long[7];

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

enum { max_events = 40, max_day_events = 16 };

void events_init(void);
// Events on a weekday, sorted by start time. Returns the count.
int events_on(int weekday, const day_event_t **out, int max);
bool events_add(const day_event_t *e);
void events_remove(const day_event_t *e);
int events_user_count(void);         // saved reminders
// Drops "once" reminders that have ended.
void events_tick(int weekday, int minute);
// Bumps whenever events change, so faces know to rebuild.
extern int events_version;

// ---- Drawing helpers (ui_util.c) --------------------------------------------
lv_obj_t *ui_screen(uint32_t bg);
lv_obj_t *ui_box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius);
lv_obj_t *ui_layer(lv_obj_t *parent);  // transparent full-size holder
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int letter_space,
                   const char *text);
int ui_text_width(lv_obj_t *label, const char *text);
int ui_font_text_width(const lv_font_t *font, int letter_space, const char *text);
// Top of a label whose CSS box (line-height: 1) starts at css_top with font size px.
int ui_top_lh1(const lv_font_t *font, int css_top, int px);
// Top of a label so that its baseline lands on baseline_y.
int ui_top_for_baseline(const lv_font_t *font, int baseline_y);
int ui_baseline(const lv_font_t *font, int top);
lv_color_t ui_hsl(int hue, int sat, int light);
void ui_set_opa(lv_obj_t *obj, lv_opa_t opa);
// A flat button with rounded corners and pressed feedback.
lv_obj_t *ui_button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t fill, uint32_t border,
                    int radius);
// "Part of day" name for a minute.
const char *ui_part_of_day(int minute);

// ---- Screens ----------------------------------------------------------------
typedef struct {
    lv_obj_t *screen;
    // Called often; changed is true when the minute, day, events or settings changed.
    void (*update)(int minute, int second, bool changed);
} face_t;

face_t spectrum_create(void);
face_t walnut_create(void);
face_t glow_create(void);
face_t daylight_create(void);
face_t week_create(void);
face_t nightstand_create(void);

// Set Time doubles as the alarm editor.
lv_obj_t *set_time_create(void (*on_done)(bool saved));
void set_time_open(bool allow_cancel);
void alarm_open(void);

lv_obj_t *add_reminder_create(void (*on_done)(bool saved));
void add_reminder_open(void);

// Settings panel (settings_screen.c). It changes settings itself and asks the
// screen manager to open the other screens.
enum { settings_close, settings_set_time, settings_alarm, settings_reminders };
lv_obj_t *settings_screen_create(void (*on_action)(int action));
void settings_screen_open(void);
void settings_screen_update(void);   // refresh the readouts

void ui_start(int64_t (*uptime_seconds)(void), void (*set_brightness)(int percent));
