// Time zones offered on the display, as POSIX TZ strings so daylight saving
// follows the rules in the string. The choice is saved in flash.
#include "ui.h"
#include <stdlib.h>
#include <time.h>

const tz_zone_t tz_zones[tz_count] = {
    { "Hawaii", "Honolulu", "HST10" },
    { "Alaska", "Anchorage", "AKST9AKDT,M3.2.0,M11.1.0" },
    { "Pacific", "Los Angeles, Seattle", "PST8PDT,M3.2.0,M11.1.0" },
    { "Mountain", "Denver, Calgary", "MST7MDT,M3.2.0,M11.1.0" },
    { "Arizona", "Phoenix", "MST7" },
    { "Central", "Chicago, Dallas", "CST6CDT,M3.2.0,M11.1.0" },
    { "Eastern", "New York, Toronto", "EST5EDT,M3.2.0,M11.1.0" },
    { "Atlantic", "Halifax", "AST4ADT,M3.2.0,M11.1.0" },
    { "Brazil", "Sao Paulo", "<-03>3" },
    { "UK & Ireland", "London, Dublin", "GMT0BST,M3.5.0/1,M10.5.0" },
    { "Central Europe", "Paris, Berlin, Rome", "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Eastern Europe", "Athens, Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Moscow", "Moscow, Istanbul", "<+03>-3" },
    { "Gulf", "Dubai", "<+04>-4" },
    { "India", "Mumbai, Delhi", "IST-5:30" },
    { "China & Singapore", "Beijing, Singapore", "<+08>-8" },
    { "Japan & Korea", "Tokyo, Seoul", "JST-9" },
    { "Eastern Australia", "Sydney, Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3" },
    { "New Zealand", "Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3" },
    { "UTC", "Coordinated Universal Time", "UTC0" },
};

static int current = tz_count - 1;  // UTC until one is chosen
static bool chosen;

typedef struct {
    uint8_t version, index;
} saved_tz_t;

static void apply(void)
{
#ifndef CLOCKLINE_SYSTEM_TIME  // the Pi keeps the system's time zone
    setenv("TZ", tz_zones[current].posix, 1);
    tzset();
#endif
}

void tz_load(void)
{
    saved_tz_t s;
    if (storage_load("tz", &s, sizeof s) && s.version == 1 && s.index < tz_count) {
        current = s.index;
        chosen = true;
    }
    apply();
}

bool tz_chosen(void)
{
    return chosen;
}

int tz_current(void)
{
    return current;
}

void tz_choose(int index)
{
    if (index < 0 || index >= tz_count) return;
    current = index;
    chosen = true;
    saved_tz_t s = { 1, (uint8_t)index };
    storage_save("tz", &s, sizeof s);
    apply();
}
