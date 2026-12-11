// World clock: the time zones chosen in Settings and their local times. The
// offsets come from each zone's POSIX TZ rule, read here rather than by
// swapping the process's TZ, so nothing else's idea of local time changes.
// Times are worked out from this clock's own time plus the difference in
// offsets, so they agree with the faces even when the time was set by hand.
#include "ui.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint8_t picked[world_max];
static int picked_n;

typedef struct {
    uint8_t version, n, zone[world_max];
} saved_world_t;

// ---- POSIX TZ rules --------------------------------------------------------------------
// Forms used in tz_zones: "PST8PDT,M3.2.0,M11.1.0", "<+03>-3", "IST-5:30",
// "GMT0BST,M3.5.0/1,M10.5.0", "AEST-10AEDT,M10.1.0,M4.1.0/3".
static const char *skip_name(const char *p)
{
    if (*p == '<') {
        while (*p && *p != '>') ++p;
        return *p ? p + 1 : p;
    }
    while (isalpha((unsigned char)*p)) ++p;
    return p;
}

// [+-]hh[:mm[:ss]] in seconds; POSIX counts west of Greenwich as positive.
static const char *parse_time(const char *p, int *sec)
{
    int sign = 1;
    if (*p == '+') ++p;
    else if (*p == '-') sign = -1, ++p;
    int h = (int)strtol(p, (char **)&p, 10), m = 0, s = 0;
    if (*p == ':') m = (int)strtol(p + 1, (char **)&p, 10);
    if (*p == ':') s = (int)strtol(p + 1, (char **)&p, 10);
    *sec = sign * (h * 3600 + m * 60 + s);
    return p;
}

typedef struct {
    int month, week, wday, at;  // Mm.w.d/at (at in seconds of local time)
} tz_when_t;

static const char *parse_when(const char *p, tz_when_t *w)
{
    w->month = w->week = 1;
    w->wday = 0;
    w->at = 2 * 3600;
    if (*p != 'M') return p;  // only the M form is used
    w->month = (int)strtol(p + 1, (char **)&p, 10);
    if (*p == '.') w->week = (int)strtol(p + 1, (char **)&p, 10);
    if (*p == '.') w->wday = (int)strtol(p + 1, (char **)&p, 10);
    if (*p == '/') p = parse_time(p + 1, &w->at);
    return p;
}

// Days since 1970 of the rule's day in a year (week 5 = the last one).
static int32_t rule_day(int year, const tz_when_t *w)
{
    int32_t first = cal_days(year, w->month, 1);
    int32_t next = w->month == 12 ? cal_days(year + 1, 1, 1) : cal_days(year, w->month + 1, 1);
    int wday_first = (int)(((first + 4) % 7 + 7) % 7);  // 1 Jan 1970 was a Thursday (0 = Sunday)
    int32_t d = first + (w->wday - wday_first + 7) % 7 + (w->week - 1) * 7;
    while (d >= next) d -= 7;
    return d;
}

int world_tz_offset(const char *posix, int64_t utc)
{
    const char *p = skip_name(posix);
    int west;
    p = parse_time(p, &west);
    int std = -west / 60;
    if (!*p) return std;
    p = skip_name(p);
    int dst = std + 60;
    if (*p && *p != ',') {
        p = parse_time(p, &west);
        dst = -west / 60;
    }
    if (*p != ',') return std;
    tz_when_t on, off;
    p = parse_when(p + 1, &on);
    if (*p != ',') return std;
    parse_when(p + 1, &off);
    // The year there, in standard time
    time_t local = (time_t)(utc + std * 60);
    struct tm tm;
    gmtime_r(&local, &tm);
    int year = tm.tm_year + 1900;
    // Daylight saving starts at a standard time and ends at a daylight time.
    int64_t start = (int64_t)rule_day(year, &on) * 86400 + on.at - std * 60;
    int64_t end = (int64_t)rule_day(year, &off) * 86400 + off.at - dst * 60;
    bool summer = start < end ? utc >= start && utc < end : utc >= start || utc < end;  // south: over new year
    return summer ? dst : std;
}

bool world_working(int minute, int weekday)
{
    return weekday < 5 && minute >= 9 * 60 && minute < 17 * 60;
}

// ---- Chosen zones ------------------------------------------------------------------------
static void save(void)
{
    saved_world_t s = { 1, (uint8_t)picked_n, { 0 } };
    memcpy(s.zone, picked, sizeof picked);
    storage_save("world", &s, sizeof s);
    ++events_version;  // faces redraw
}

void world_load(void)
{
    saved_world_t s;
    if (storage_load("world", &s, sizeof s) && s.version == 1 && s.n <= world_max) {
        picked_n = 0;
        for (int i = 0; i < s.n; ++i)
            if (s.zone[i] < tz_count) picked[picked_n++] = s.zone[i];
        return;
    }
    // Until some are chosen: London, Tokyo, New York, Los Angeles, Mumbai, leaving out this one.
    static const uint8_t defaults[] = { 9, 16, 6, 2, 14 };
    picked_n = 0;
    for (size_t i = 0; i < sizeof defaults && picked_n < world_max; ++i)
        if (!(tz_chosen() && defaults[i] == tz_current())) picked[picked_n++] = defaults[i];
}

bool world_chosen(int zone)
{
    for (int i = 0; i < picked_n; ++i)
        if (picked[i] == zone) return true;
    return false;
}

int world_choice_count(void)
{
    return picked_n;
}

bool world_toggle(int zone)
{
    for (int i = 0; i < picked_n; ++i)
        if (picked[i] == zone) {
            memmove(&picked[i], &picked[i + 1], (size_t)(picked_n - i - 1));
            --picked_n;
            save();
            return true;
        }
    if (picked_n >= world_max || zone < 0 || zone >= tz_count) return false;
    picked[picked_n++] = (uint8_t)zone;
    save();
    return true;
}

// ---- Local times ----------------------------------------------------------------------------
// "Los Angeles, Seattle" -> "Los Angeles"
static void city_name(int zone, char *out, size_t size)
{
    const char *places = tz_zones[zone].places, *comma = strchr(places, ',');
    size_t n = comma ? (size_t)(comma - places) : strlen(places);
    if (!strcmp(tz_zones[zone].name, "UTC")) places = "UTC", n = 3;
    if (n >= size) n = size - 1;
    memcpy(out, places, n);
    out[n] = 0;
}

static void fill(world_city_t *c, int zone, bool home, int here_offset, int now_minute, int now_weekday,
                 int64_t utc)
{
    memset(c, 0, sizeof *c);
    c->zone = zone;
    c->home = home;
    if (zone >= 0) city_name(zone, c->name, sizeof c->name);
    else strcpy(c->name, "Here");
    c->offset = zone >= 0 && !home ? world_tz_offset(tz_zones[zone].posix, utc) : here_offset;
    c->shift = c->offset - here_offset;
    int m = now_minute + c->shift;
    c->day = m < 0 ? -1 : m >= 1440 ? 1 : 0;
    c->minute = (m % 1440 + 1440) % 1440;
    c->weekday = (now_weekday + c->day + 7) % 7;
    float lat = zone >= 0 ? tz_zones[zone].lat : tz_zones[tz_current()].lat;
    float lon = zone >= 0 ? tz_zones[zone].lon : tz_zones[tz_current()].lon;
    sky_sun_times_at(lat, lon, c->offset, &c->rise, &c->set);
}

int world_cities(world_city_t *out, int max)
{
    if (max <= 0) return 0;
    int minute, weekday;
    clock_now(&minute, &weekday);
    int64_t utc = (int64_t)time(NULL);
    int here = sky_utc_offset();
    // This clock's zone is known when it was chosen here (the Pi uses the system's).
    int home_zone = clock_manual && tz_chosen() ? tz_current() : -1;
    int n = 0;
    fill(&out[n++], home_zone, true, here, minute, weekday, utc);
    for (int i = 0; i < picked_n && n < max; ++i)
        if (picked[i] != home_zone) fill(&out[n++], picked[i], false, here, minute, weekday, utc);
    return n;
}
