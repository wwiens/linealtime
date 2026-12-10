#include "ui.h"

bool clock_24h = false;
bool alarm_on = true;
int alarm_minute = 6 * 60 + 30;
int night_level = 1;

static const int night_levels[night_level_count] = { 10, 25, 50 };

typedef struct {
    uint8_t version, h24, alarm_on, night;  // night: level + 1, 0 = default
    int16_t alarm_minute;
} saved_settings_t;

int night_end(void)
{
    // Nightstand ends half an hour after a morning alarm, else at 7 AM.
    if (alarm_on && alarm_minute < 12 * 60) return alarm_minute + 30;
    return 7 * 60;
}

int night_percent(int level)
{
    return night_levels[level];
}

bool is_night(int minute)
{
    return minute >= night_start || minute < night_end();
}

void settings_load(void)
{
    saved_settings_t s;
    if (!storage_load("settings", &s, sizeof s) || s.version != 1) return;
    clock_24h = s.h24;
    alarm_on = s.alarm_on;
    if (s.alarm_minute >= 0 && s.alarm_minute < 1440) alarm_minute = s.alarm_minute;
    if (s.night >= 1 && s.night <= night_level_count) night_level = s.night - 1;
}

void settings_save(void)
{
    saved_settings_t s = { 1, clock_24h, alarm_on, (uint8_t)(night_level + 1), (int16_t)alarm_minute };
    storage_save("settings", &s, sizeof s);
    ++events_version;  // faces rebuild labels that show times
}
