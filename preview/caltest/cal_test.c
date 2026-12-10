// Checks cal.c against sample.ics: cc it with ../../main/cal.c (see run.sh).
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static cal_occ_t occ[64];
static int n, failures;

static void read_file(cal_feed_t *f, const char *path, int chunk)
{
    FILE *fp = fopen(path, "rb");
    char buf[4096];
    size_t got;
    while ((got = fread(buf, 1, chunk, fp)) > 0) cal_feed_put(f, buf, (int)got);
    fclose(fp);
    cal_feed_end(f);
}

static void expect(int day, const char *title, int start, int end, bool all_day)
{
    for (int i = 0; i < n; ++i)
        if (occ[i].day == day && !strcmp(occ[i].title, title) && occ[i].start == start && occ[i].end == end &&
            occ[i].all_day == all_day) {
            occ[i].day = -1;  // matched
            return;
        }
    printf("MISSING day %d %02d:%02d-%02d:%02d %s%s\n", day, start / 60, start % 60, end / 60, end % 60, title,
           all_day ? " (all day)" : "");
    ++failures;
}

static void run(int32_t today, int chunk)
{
    cal_feed_t *f = cal_feed_new(today - 1, today + 8);
    read_file(f, "sample.ics", chunk);
    n = cal_feed_week(f, today, 0x123456, occ, 64);
    if (!cal_feed_ok(f) || strcmp(cal_feed_name(f), "Sample Family")) printf("bad header\n"), ++failures;
    cal_feed_free(f);
}

static void leftovers(void)
{
    for (int i = 0; i < n; ++i)
        if (occ[i].day >= 0) {
            printf("EXTRA day %d %02d:%02d-%02d:%02d %s%s\n", occ[i].day, occ[i].start / 60, occ[i].start % 60,
                   occ[i].end / 60, occ[i].end % 60, occ[i].title, occ[i].all_day ? " (all day)" : "");
            ++failures;
        }
}

int main(void)
{
    setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
    tzset();
    // Thursday 10 December 2026, read in odd-sized pieces to test line folding
    // across reads.
    int chunks[] = { 4096, 7, 1 };
    for (int c = 0; c < 3; ++c) {
        run(cal_days(2026, 12, 10), chunks[c]);
        expect(0, "Physio", 7 * 60, 7 * 60 + 45, false);
        expect(1, "Physio", 7 * 60, 7 * 60 + 45, false);        // COUNT=3 ends on the 11th
        expect(0, "Night shift", 22 * 60, 1440, false);         // split at midnight
        expect(1, "Night shift", 0, 60, false);
        expect(1, "Dentist, checkup", 9 * 60, 10 * 60, false);  // 15:00 UTC is 9:00 in Chicago
        expect(2, "Cafe weekend", 0, 1440, true);               // two all-day days; the emoji dropped
        expect(3, "Cafe weekend", 0, 1440, true);
        expect(4, "Call with the London office", 8 * 60, 9 * 60, false);  // folded; London 14:00 is 8:00
        expect(6, "Team sync (moved)", 11 * 60, 11 * 60 + 30, false);      // Fri cancelled, Mon skipped
        expect(4, "UK standup", 8 * 60, 8 * 60 + 30, false);  // London 14:00 GMT is 8:00 CST
        expect(5, "Book club", 18 * 60 + 30, 19 * 60 + 30, false);  // every other Tuesday from 10 Sep 2024
        leftovers();
    }
    // Christmas week: the last Friday of December is the 25th.
    run(cal_days(2026, 12, 21), 4096);
    expect(4, "Last Friday drinks", 17 * 60, 18 * 60, false);
    expect(0, "Team sync", 9 * 60 + 30, 10 * 60, false);
    expect(2, "Team sync", 9 * 60 + 30, 10 * 60, false);
    expect(4, "Team sync", 9 * 60 + 30, 10 * 60, false);
    expect(0, "UK standup", 8 * 60, 8 * 60 + 30, false);
    leftovers();  // no Book club: the 22nd is an "off" Tuesday
    // 15 March 2027: Chicago is on daylight time, London isn't yet, so London's
    // 14:00 is 9:00 in Chicago for these two weeks.
    run(cal_days(2027, 3, 15), 4096);
    expect(0, "Team sync", 9 * 60 + 30, 10 * 60, false);
    expect(0, "UK standup", 9 * 60, 9 * 60 + 30, false);
    // 29 March 2027: both on summer time again.
    run(cal_days(2027, 3, 29), 4096);
    expect(0, "UK standup", 8 * 60, 8 * 60 + 30, false);
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}
