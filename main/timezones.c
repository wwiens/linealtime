// Time zones offered on the display, as POSIX TZ strings so daylight saving
// follows the rules in the string. The choice is saved in flash. Each zone
// also has the latitude and longitude of its first city, for sunrise and sunset.
#include "ui.h"
#include <stdlib.h>
#include <time.h>

const tz_zone_t tz_zones[tz_count] = {
    { "Hawaii", "Honolulu", "HST10", 21.31f, -157.86f },
    { "Alaska", "Anchorage", "AKST9AKDT,M3.2.0,M11.1.0", 61.22f, -149.90f },
    { "Pacific", "Los Angeles, Seattle", "PST8PDT,M3.2.0,M11.1.0", 34.05f, -118.24f },
    { "Mountain", "Denver, Calgary", "MST7MDT,M3.2.0,M11.1.0", 39.74f, -104.99f },
    { "Arizona", "Phoenix", "MST7", 33.45f, -112.07f },
    { "Central", "Chicago, Dallas", "CST6CDT,M3.2.0,M11.1.0", 41.88f, -87.63f },
    { "Eastern", "New York, Toronto", "EST5EDT,M3.2.0,M11.1.0", 40.71f, -74.01f },
    { "Atlantic", "Halifax", "AST4ADT,M3.2.0,M11.1.0", 44.65f, -63.58f },
    { "Brazil", "Sao Paulo", "<-03>3", -23.55f, -46.63f },
    { "UK & Ireland", "London, Dublin", "GMT0BST,M3.5.0/1,M10.5.0", 51.51f, -0.13f },
    { "Central Europe", "Paris, Berlin, Rome", "CET-1CEST,M3.5.0,M10.5.0/3", 48.86f, 2.35f },
    { "Eastern Europe", "Athens, Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4", 37.98f, 23.73f },
    { "Moscow", "Moscow, Istanbul", "<+03>-3", 55.76f, 37.62f },
    { "Gulf", "Dubai", "<+04>-4", 25.20f, 55.27f },
    { "India", "Mumbai, Delhi", "IST-5:30", 19.08f, 72.88f },
    { "China & Singapore", "Beijing, Singapore", "<+08>-8", 39.90f, 116.40f },
    { "Japan & Korea", "Tokyo, Seoul", "JST-9", 35.68f, 139.69f },
    { "Eastern Australia", "Sydney, Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3", -33.87f, 151.21f },
    { "New Zealand", "Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3", -36.85f, 174.76f },
    { "UTC", "Coordinated Universal Time", "UTC0", 51.48f, 0.00f },
};

static int current = tz_count - 1;  // UTC until one is chosen
static bool chosen;

typedef struct {
    uint8_t version, index;
} saved_tz_t;

static void apply(void)
{
#ifndef LINEALTIME_SYSTEM_TIME  // the Pi keeps the system's time zone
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
