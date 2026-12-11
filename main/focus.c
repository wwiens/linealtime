// Focus timer (Pomodoro): rounds of focus with short breaks between them and a
// long break after the last round. Times are kept against the uptime tick, so
// changing the clock's time doesn't stretch or cut a round.
#include "ui.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    int work, short_break, long_break;  // minutes
} preset_t;
static const preset_t presets[focus_preset_count] = { { 25, 5, 15 }, { 50, 10, 30 } };

int focus_look;  // focus_line or focus_tiles

static int state = focus_off, phase, round_no, preset;
static uint32_t ends_at;  // lv tick (ms) when running
static int32_t left_ms;   // when paused
static int pending = focus_no_change;
static int block_start;   // minute of day the focus round began, for the timeline

static int phase_minutes(int p)
{
    const preset_t *s = &presets[preset];
    return p == focus_work ? s->work : p == focus_short_break ? s->short_break : s->long_break;
}

static void begin(int p)
{
    phase = p;
    left_ms = phase_minutes(p) * 60000;
    ends_at = lv_tick_get() + (uint32_t)left_ms;
    block_start = clock_is_set() ? clock_minute() : 0;
    ++events_version;  // the timeline block moves
}

void focus_start(int which)
{
    preset = which >= 0 && which < focus_preset_count ? which : 0;
    state = focus_running;
    round_no = 1;
    begin(focus_work);
    pending = focus_no_change;
}

void focus_pause(bool pause)
{
    if (state == focus_off) return;
    if (pause && state == focus_running) {
        int32_t left = (int32_t)(ends_at - lv_tick_get());
        left_ms = left > 0 ? left : 0;
        state = focus_paused;
    } else if (!pause && state == focus_paused) {
        ends_at = lv_tick_get() + (uint32_t)left_ms;
        state = focus_running;
    }
    ++events_version;
}

void focus_stop(void)
{
    if (state == focus_off) return;
    state = focus_off;
    ++events_version;
}

// The phase is over (or skipped): on to the next one, or the set is done.
static int advance(void)
{
    if (phase == focus_work) {
        begin(round_no >= focus_rounds ? focus_long_break : focus_short_break);
        return phase;
    }
    if (phase == focus_long_break) {
        state = focus_off;
        ++events_version;
        return focus_done;
    }
    ++round_no;
    begin(focus_work);
    return focus_work;
}

void focus_skip(void)
{
    if (state == focus_off) return;
    bool paused = state == focus_paused;
    advance();
    if (paused && state != focus_off) state = focus_paused;  // stays paused, at the start of the next
}

int focus_tick(void)
{
    if (state == focus_running && (int32_t)(ends_at - lv_tick_get()) <= 0) pending = advance();
    int r = pending;
    pending = focus_no_change;
    return r;
}

void focus_get(focus_status_t *out)
{
    memset(out, 0, sizeof *out);
    out->state = state;
    if (state == focus_off) return;
    out->phase = phase;
    out->round = round_no;
    out->preset = preset;
    int32_t left = state == focus_running ? (int32_t)(ends_at - lv_tick_get()) : left_ms;
    if (left < 0) left = 0;
    out->left_s = (left + 999) / 1000;
    out->total_s = phase_minutes(phase) * 60;
    out->next_phase = phase == focus_work ? (round_no >= focus_rounds ? focus_long_break : focus_short_break)
                    : phase == focus_long_break ? -1 : focus_work;
    out->next_minutes = out->next_phase >= 0 ? phase_minutes(out->next_phase) : 0;
}

int focus_phase_minutes(int which, int p)
{
    int keep = preset;
    preset = which >= 0 && which < focus_preset_count ? which : 0;
    int m = phase_minutes(p);
    preset = keep;
    return m;
}

const char *focus_phase_name(int p)
{
    return p == focus_work ? "Focus" : p == focus_short_break ? "Break" : "Long break";
}

const char *focus_left_text(int left_s, char *buf, size_t size)
{
    int m = (left_s + 59) / 60;
    if (left_s < 60) snprintf(buf, size, "%d sec left", left_s);
    else snprintf(buf, size, "%d min left", m);
    return buf;
}

bool focus_today_block(day_event_t *out)
{
    if (state == focus_off || phase != focus_work || !clock_is_set()) return false;
    focus_status_t s;
    focus_get(&s);
    int now = clock_minute();
    // From when the round began to when it will end (later, while paused).
    int start = block_start <= now ? block_start : 0;  // began before midnight
    int end = now + (s.left_s + 59) / 60;
    if (end > 1439) end = 1439;
    if (end <= start) end = start + 1;
    memset(out, 0, sizeof *out);
    out->start = (int16_t)start;
    out->end = (int16_t)end;
    out->color = focus_color;
    out->days = (uint8_t)(1 << clock_weekday());
    snprintf(out->title, sizeof out->title, "Focus");
    return true;
}

void focus_debug_set(int which, int p, int round, int left_s, bool paused)
{
    focus_start(which);
    round_no = round;
    begin(p);
    left_ms = left_s * 1000;
    ends_at = lv_tick_get() + (uint32_t)left_ms;
    block_start = clock_minute() - (focus_phase_minutes(which, p) * 60 - left_s) / 60;
    if (block_start < 0) block_start = 0;
    if (paused) state = focus_paused;
}
