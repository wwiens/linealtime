#include "ui.h"
#include <string.h>

#define T(h, m) ((h) * 60 + (m))

// Sample appointments, shown alongside saved reminders until a calendar is linked.
static const day_event_t samples[] = {
    { T(9, 0), T(9, 30), 0x7CC4FF, days_weekdays, alert_none, 0, 0, "Standup" },
    { T(12, 0), T(13, 0), 0xB8F28A, days_all, alert_none, 0, 0, "Lunch" },
    { T(15, 15), T(15, 45), 0xFFD36B, days_weekdays, alert_10_min, 0, 0, "School pickup" },
    { T(18, 30), T(19, 30), 0xFF8FA3, days_all, alert_none, 0, 0, "Dinner" },
    { T(21, 0), T(21, 15), 0xC9A7FF, 1 << 3, alert_at_start, 0, 0, "Trash out" },
};
enum { sample_count = sizeof(samples) / sizeof(samples[0]) };

static day_event_t all[max_events];  // saved reminders
static int count;
int events_version;

// The linked calendars' coming week: each event is on one weekday. All-day
// events aren't shown, so they aren't kept.
enum { week_max = 160 };
static day_event_t week[week_max];
static int week_n;
static bool linked;

// Saved reminders: a version byte, a count, then the records. (The size is
// fixed: changing it would lose the reminders already saved.)
typedef struct {
    uint8_t version, count;
    day_event_t items[max_events - 5];
} saved_t;
enum { reminder_max = sizeof(((saved_t *)0)->items) / sizeof(day_event_t) };

static void save(void)
{
    static saved_t s;
    memset(&s, 0, sizeof s);
    s.version = 1;
    for (int i = 0; i < count; ++i)
        if (all[i].user) s.items[s.count++] = all[i];
    storage_save("reminders", &s, sizeof s);
}

void events_init(void)
{
    count = 0;
    static saved_t s;
    if (storage_load("reminders", &s, sizeof s) && s.version == 1) {
        for (int i = 0; i < s.count && count < reminder_max; ++i) {
            s.items[i].title[sizeof s.items[i].title - 1] = 0;
            all[count++] = s.items[i];
        }
    }
    ++events_version;
}

int events_on(int weekday, const day_event_t **out, int max)
{
    static const day_event_t *found[sample_count + max_events + week_max + 1];
    int n = 0;
    uint8_t bit = (uint8_t)(1 << weekday);
    if (!linked)
        for (int i = 0; i < sample_count; ++i)
            if (samples[i].days & bit) found[n++] = &samples[i];
    for (int i = 0; i < count; ++i)
        if (all[i].days & bit) found[n++] = &all[i];
    for (int i = 0; i < week_n; ++i)
        if (week[i].days & bit) found[n++] = &week[i];
    static day_event_t focus_block;  // the focus round under way, today
    if (focus_today_block(&focus_block) && (focus_block.days & bit)) found[n++] = &focus_block;
    // Sort by start (insertion sort; lists are short).
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && found[j - 1]->start > found[j]->start; --j) {
            const day_event_t *t = found[j];
            found[j] = found[j - 1];
            found[j - 1] = t;
        }
    // Too many: today, let go of the ones that ended first; after that (or on
    // another day), of the latest.
    int now = clock_is_set() && weekday == clock_weekday() ? clock_minute() : -1;
    while (n > max) {
        int drop = n - 1;
        for (int i = 0; i < n; ++i)
            if (found[i]->end <= now && (drop == n - 1 || found[i]->end < found[drop]->end)) drop = i;
        memmove(&found[drop], &found[drop + 1], (n - drop - 1) * sizeof found[0]);
        --n;
    }
    memcpy(out, found, n * sizeof *out);
    return n;
}

void events_set_week(const cal_occ_t *occ, int n, int today_weekday, bool any_linked)
{
    week_n = 0;
    for (int i = 0; i < n; ++i) {
        uint8_t days = (uint8_t)(1 << ((today_weekday + occ[i].day) % 7));
        if (!occ[i].all_day && week_n < week_max) {
            day_event_t *e = &week[week_n++];
            memset(e, 0, sizeof *e);
            e->start = occ[i].start;
            e->end = occ[i].end;
            e->color = occ[i].color;
            e->days = days;
            memcpy(e->title, occ[i].title, sizeof e->title);
        }
    }
    linked = any_linked;
    ++events_version;
}

bool events_add(const day_event_t *e)
{
    if (count >= reminder_max) return false;
    all[count] = *e;
    all[count].user = 1;
    ++count;
    ++events_version;
    save();
    return true;
}

void events_remove(const day_event_t *e)
{
    int i = (int)(e - all);
    if (i < 0 || i >= count || !all[i].user) return;
    memmove(&all[i], &all[i + 1], (count - i - 1) * sizeof all[0]);
    --count;
    ++events_version;
    save();
}

void events_tick(int weekday, int minute)
{
    for (int i = 0; i < count; ++i) {
        // The minute never reaches 1440, so one that ends at midnight goes at 23:59.
        int end = all[i].end < 1440 ? all[i].end : 1439;
        if (all[i].once && all[i].days == (1 << weekday) && minute >= end) {
            events_remove(&all[i]);
            --i;
        }
    }
}
