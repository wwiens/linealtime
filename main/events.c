#include "ui.h"
#include <string.h>

#define T(h, m) ((h) * 60 + (m))

// Sample appointments, shown alongside saved reminders.
static const day_event_t samples[] = {
    { T(9, 0), T(9, 30), 0x7CC4FF, days_weekdays, alert_none, 0, 0, "Standup" },
    { T(12, 0), T(13, 0), 0xB8F28A, days_all, alert_none, 0, 0, "Lunch" },
    { T(15, 15), T(15, 45), 0xFFD36B, days_weekdays, alert_10_min, 0, 0, "School pickup" },
    { T(18, 30), T(19, 30), 0xFF8FA3, days_all, alert_none, 0, 0, "Dinner" },
    { T(21, 0), T(21, 15), 0xC9A7FF, 1 << 3, alert_at_start, 0, 0, "Trash out" },
};
enum { sample_count = sizeof(samples) / sizeof(samples[0]) };

static day_event_t all[max_events];
static int count;
int events_version;

// Saved reminders: a version byte, a count, then the records.
typedef struct {
    uint8_t version, count;
    day_event_t items[max_events - sample_count];
} saved_t;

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
    memcpy(all, samples, sizeof samples);
    count = sample_count;
    static saved_t s;
    if (storage_load("reminders", &s, sizeof s) && s.version == 1) {
        for (int i = 0; i < s.count && count < max_events; ++i) {
            s.items[i].title[sizeof s.items[i].title - 1] = 0;
            all[count++] = s.items[i];
        }
    }
    ++events_version;
}

int events_on(int weekday, const day_event_t **out, int max)
{
    int n = 0;
    for (int i = 0; i < count && n < max; ++i)
        if (all[i].days & (1 << weekday)) out[n++] = &all[i];
    // Sort by start (insertion sort; lists are short).
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && out[j - 1]->start > out[j]->start; --j) {
            const day_event_t *t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
    return n;
}

bool events_add(const day_event_t *e)
{
    if (count >= max_events) return false;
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

int events_user_count(void)
{
    int n = 0;
    for (int i = 0; i < count; ++i) n += all[i].user;
    return n;
}

void events_tick(int weekday, int minute)
{
    for (int i = 0; i < count; ++i) {
        if (all[i].once && all[i].days == (1 << weekday) && minute >= all[i].end) {
            events_remove(&all[i]);
            --i;
        }
    }
}
