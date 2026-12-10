// Calendars in the preview tool and on the Pi.
//
// The preview (built with CAL_FIXTURE) shows the sample calendar in
// preview/caltest/sample.ics as one linked calendar; set CAL_NONE=1 to see the
// clock with none. The Pi doesn't link calendars yet.
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef CAL_FIXTURE
const bool cal_supported = true;

static cal_feed_t *feed;
static cal_info_t one;
static int32_t shown_today = -1;
static int shown_weekday = -1;

void cal_start(void)
{
    const char *none = getenv("CAL_NONE");
    FILE *fp = none && *none == '1' ? NULL : fopen(CAL_FIXTURE, "rb");
    if (!fp) return;
    int32_t today = cal_today();
    feed = cal_feed_new(today - 1, today + 8);
    char buf[2048];
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, fp)) > 0) cal_feed_put(feed, buf, (int)got);
    fclose(fp);
    cal_feed_end(feed);
    snprintf(one.name, sizeof one.name, "%s", cal_feed_name(feed));
    one.color = 0x7CC4FF;
    one.status = cal_ok;
    one.synced = (int64_t)time(NULL);
}

int cal_count(void)
{
    return feed ? 1 : 0;
}

bool cal_info(int i, cal_info_t *out)
{
    if (!feed || i != 0) return false;
    *out = one;
    return true;
}

void cal_poll(void)
{
    int32_t today = cal_today();
    int weekday = clock_weekday();
    if (!feed || (today == shown_today && weekday == shown_weekday)) return;
    static cal_occ_t occ[200];
    int n = cal_feed_week(feed, today, one.color, occ, 200);
    one.events = 0;
    for (int i = 0; i < n; ++i) one.events += !occ[i].all_day;
    events_set_week(occ, n, weekday, true);
    shown_today = today;
    shown_weekday = weekday;
}

bool cal_server_start(char *address, int size)
{
    snprintf(address, size, "http://192.168.1.50");
    return true;
}
#else
const bool cal_supported = false;

void cal_start(void) {}
int cal_count(void) { return 0; }
bool cal_info(int i, cal_info_t *out) { return false; }
void cal_poll(void) {}
bool cal_server_start(char *address, int size) { return false; }
#endif

void cal_sync_now(void) {}
void cal_server_stop(void) {}
