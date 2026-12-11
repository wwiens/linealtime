#include "ui.h"
#include <stdio.h>
#include <time.h>

const char *const weekday_short[7] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
const char *const weekday_long[7] = { "Monday", "Tuesday", "Wednesday", "Thursday",
                                      "Friday", "Saturday", "Sunday" };
const char *const month_long[12] = { "January", "February", "March", "April", "May", "June", "July",
                                    "August", "September", "October", "November", "December" };

bool clock_date(int *year, int *month, int *day, int *yday)
{
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    if (tm.tm_year + 1900 < 2024) return false;  // no network time yet
    if (year) *year = tm.tm_year + 1900;
    if (month) *month = tm.tm_mon + 1;
    if (day) *day = tm.tm_mday;
    if (yday) *yday = tm.tm_yday;
    return true;
}

#ifdef LINEALTIME_SYSTEM_TIME
// Raspberry Pi / Linux: the system clock (kept right by network time) is the
// source of truth, so there is nothing to set by hand.
const bool clock_manual = false;

void clock_init(int64_t (*uptime_seconds)(void))
{
    (void)uptime_seconds;
}

void clock_set(int minute_of_day, int weekday)
{
    (void)minute_of_day;
    (void)weekday;
}

void clock_set_exact(int second_of_day, int weekday)
{
    (void)second_of_day;
    (void)weekday;
}

bool clock_is_set(void)
{
    return true;
}

static struct tm now_tm(void)
{
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    return tm;
}

int clock_minute(void)
{
    struct tm tm = now_tm();
    return tm.tm_hour * 60 + tm.tm_min;
}

int clock_second(void)
{
    return now_tm().tm_sec;
}

int clock_weekday(void)
{
    return (now_tm().tm_wday + 6) % 7;  // tm_wday: 0 = Sunday
}

void clock_now(int *minute, int *weekday)
{
    struct tm tm = now_tm();
    *minute = tm.tm_hour * 60 + tm.tm_min;
    *weekday = (tm.tm_wday + 6) % 7;
}

#else
// ESP32: time and weekday are set by hand or from network time, and advanced
// from a monotonic timer in between.
const bool clock_manual = true;

static int64_t (*uptime)(void);
static int64_t start_uptime;
static int start_second, start_weekday;
static bool is_set;

void clock_init(int64_t (*uptime_seconds)(void))
{
    uptime = uptime_seconds;
    start_uptime = uptime();
}

void clock_set_exact(int second_of_day, int weekday)
{
    start_second = ((second_of_day % 86400) + 86400) % 86400;
    start_weekday = ((weekday % 7) + 7) % 7;
    start_uptime = uptime();
    is_set = true;
}

void clock_set(int minute_of_day, int weekday)
{
    clock_set_exact((((minute_of_day % 1440) + 1440) % 1440) * 60, weekday);
}

bool clock_is_set(void)
{
    return is_set;
}

static int64_t seconds_since_set_midnight(void)
{
    return start_second + (uptime() - start_uptime);
}

int clock_minute(void)
{
    return (int)(seconds_since_set_midnight() % 86400 / 60);
}

int clock_second(void)
{
    return (int)(seconds_since_set_midnight() % 60);
}

int clock_weekday(void)
{
    return (int)((start_weekday + seconds_since_set_midnight() / 86400) % 7);
}

void clock_now(int *minute, int *weekday)
{
    int64_t s = seconds_since_set_midnight();
    *minute = (int)(s % 86400 / 60);
    *weekday = (int)((start_weekday + s / 86400) % 7);
}
#endif

const char *clock_format(int minute, char *buf, size_t size)
{
    minute = ((minute % 1440) + 1440) % 1440;
    int h = minute / 60, m = minute % 60;
    if (clock_24h) snprintf(buf, size, "%02d:%02d", h, m);
    else snprintf(buf, size, "%d:%02d", h % 12 ? h % 12 : 12, m);
    return buf;
}

const char *clock_ampm(int minute)
{
    if (clock_24h) return "";
    minute = ((minute % 1440) + 1440) % 1440;
    return minute < 720 ? "AM" : "PM";
}

const char *clock_format_full(int minute, char *buf, size_t size)
{
    char t[8];
    clock_format(minute, t, sizeof t);
    if (clock_24h) snprintf(buf, size, "%s", t);
    else snprintf(buf, size, "%s %s", t, clock_ampm(minute));
    return buf;
}

const char *clock_duration(int minutes, char *buf, size_t size)
{
    if (minutes >= 60) snprintf(buf, size, "%dh %dm", minutes / 60, minutes % 60);
    else snprintf(buf, size, "%dm", minutes);
    return buf;
}
