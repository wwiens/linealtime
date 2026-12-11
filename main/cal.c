// Reads an iCalendar feed (such as a Google Calendar "secret address in iCal
// format") and works out the events in the coming week.
//
// The feed is read as it downloads (cal_feed_put), so a calendar with years
// of history never has to fit in memory: only events that can still happen
// soon are kept. Repeating events (RRULE) are expanded here, with EXDATE
// (skipped instances) and RECURRENCE-ID (moved or cancelled instances).
// Times with a TZID use the VTIMEZONE rules in the feed; times ending in Z are
// UTC; other times and all-day dates are in the clock's own time zone.
//
// Nothing here touches the network, the screen or FreeRTOS, so the preview
// tool and the Pi build use it too.
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// ---- Calendar arithmetic (days since 1970-01-01, proleptic Gregorian) ----------
static int32_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(int32_t z, int *y, int *m, int *d)
{
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : -9);
    *y = yoe + era * 400 + (*m <= 2);
}

static int weekday_of(int32_t days)  // 0 = Monday
{
    return (int)(((days % 7) + 7 + 3) % 7);
}

static int days_in_month(int y, int m)
{
    static const int8_t n[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 29 : n[m - 1];
}

// ---- Feed contents ------------------------------------------------------------------
enum { ct_none, ct_utc, ct_local, ct_zone, ct_date };
typedef struct {
    int32_t day, sec;
    uint8_t kind;
    int8_t zone;  // for ct_zone
} ct_t;

enum { freq_none, freq_daily, freq_weekly, freq_monthly, freq_yearly };
enum { max_byday = 14, max_bymd = 8, max_setpos = 4, max_ex = 8 };
enum { max_span = 400 * 86400 };  // longest event, in seconds
typedef struct {
    uint8_t freq, wkst, nbyday, nbymd, nsetpos;
    uint16_t bymonth;  // bit m-1
    int16_t interval;
    int32_t count;
    ct_t until;
    struct {
        int8_t nth, wd;
    } byday[max_byday];
    int8_t bymd[max_bymd];
    int16_t setpos[max_setpos];
} rrule_t;

typedef struct {
    ct_t start, end, rid;
    int32_t dur;  // seconds (days for all-day) from DURATION, or -1
    rrule_t rule;
    uint32_t uid;
    uint8_t cancelled, nex;
    ct_t ex[max_ex];
    char title[sizeof(((day_event_t *)0)->title)];
} vev_t;

typedef struct {
    uint8_t month;
    int8_t nth, wd;
    int32_t sec, since;  // wall time of the change; since = DTSTART day (the latest rule wins)
    bool ended;          // a yearly rule with an UNTIL: history
} change_t;

typedef struct {
    uint32_t name;
    int32_t std_off, dst_off;
    bool has_std, has_dst;
    change_t to_std, to_dst;
} zone_t;

enum { max_zones = 16, max_kept = 3000, line_max = 600 };

struct cal_feed {
    int32_t keep_from, keep_to;  // days; events outside are dropped while reading
    vev_t *ev;
    int n_ev, cap_ev, dropped;
    zone_t zones[max_zones];
    int n_zones;
    bool saw_calendar;
    char name[32];
    // Reader state
    char line[line_max];
    int len;
    bool have_line, at_line_start, cr;
    int depth;
    char comp[6][16];  // open components, innermost last
    vev_t cur;
    zone_t zcur;
    change_t ccur;
    int32_t coff;
};

static uint32_t hash(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u;
    return h ? h : 1;
}

// ---- Values -----------------------------------------------------------------------
static int digits(const char *s, int n)
{
    int v = 0;
    for (int i = 0; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9') return -1;
        v = v * 10 + s[i] - '0';
    }
    return v;
}

static int find_zone(cal_feed_t *f, const char *tzid)
{
    uint32_t h = hash(tzid);
    for (int i = 0; i < f->n_zones; ++i)
        if (f->zones[i].name == h) return i;
    return -1;
}

// "20261210", "20261210T090000" or "20261210T090000Z".
static ct_t parse_time(cal_feed_t *f, const char *v, const char *tzid, bool date_only)
{
    ct_t t = { 0 };
    int y = digits(v, 4), mo = digits(v + 4, 2), d = digits(v + 6, 2);
    if (y < 0 || mo < 1 || mo > 12 || d < 1 || d > 31) return t;
    t.day = days_from_civil(y, mo, d);
    if (date_only || v[8] != 'T') {
        t.kind = ct_date;
        return t;
    }
    int hh = digits(v + 9, 2), mm = digits(v + 11, 2), ss = digits(v + 13, 2);
    if (hh < 0 || mm < 0) return (ct_t){ 0 };
    t.sec = hh * 3600 + mm * 60 + (ss > 0 ? ss : 0);
    if (v[15] == 'Z') t.kind = ct_utc;
    else if (tzid && (!strcmp(tzid, "UTC") || !strcmp(tzid, "Etc/UTC") || !strcmp(tzid, "GMT"))) t.kind = ct_utc;
    else if (tzid && (t.zone = (int8_t)find_zone(f, tzid)) >= 0) t.kind = ct_zone;
    else t.kind = ct_local, t.zone = 0;  // an unknown zone: assume the clock's own
    return t;
}

// "P1D", "PT1H30M", "-PT15M", "P1W"
static int32_t parse_duration(const char *v)
{
    int sign = 1;
    if (*v == '-') sign = -1, ++v;
    else if (*v == '+') ++v;
    if (*v++ != 'P') return -1;
    int64_t total = 0, n = 0;
    for (; *v; ++v) {
        if (*v >= '0' && *v <= '9') n = n < 100000000 ? n * 10 + *v - '0' : n;
        else if (*v == 'W') total += n * 7 * 86400, n = 0;
        else if (*v == 'D') total += n * 86400, n = 0;
        else if (*v == 'H') total += n * 3600, n = 0;
        else if (*v == 'M') total += n * 60, n = 0;
        else if (*v == 'S') total += n, n = 0;
        if (total > max_span) total = max_span;
    }
    return (int32_t)(sign * total);
}

static int weekday_code(const char *s)
{
    static const char *const codes[] = { "MO", "TU", "WE", "TH", "FR", "SA", "SU" };
    for (int i = 0; i < 7; ++i)
        if (s[0] == codes[i][0] && s[1] == codes[i][1]) return i;
    return -1;
}

static void parse_rrule(cal_feed_t *f, rrule_t *r, char *v)
{
    memset(r, 0, sizeof *r);
    r->interval = 1;
    for (char *part = strtok(v, ";"); part; part = strtok(NULL, ";")) {
        char *eq = strchr(part, '=');
        if (!eq) continue;
        *eq = 0;
        char *val = eq + 1;
        if (!strcmp(part, "FREQ")) {
            r->freq = !strcmp(val, "DAILY") ? freq_daily : !strcmp(val, "WEEKLY") ? freq_weekly
                    : !strcmp(val, "MONTHLY") ? freq_monthly : !strcmp(val, "YEARLY") ? freq_yearly : freq_none;
        } else if (!strcmp(part, "INTERVAL")) {
            r->interval = (int16_t)atoi(val);
            if (r->interval < 1) r->interval = 1;
        } else if (!strcmp(part, "COUNT")) {
            r->count = atoi(val);
        } else if (!strcmp(part, "UNTIL")) {
            r->until = parse_time(f, val, NULL, false);
        } else if (!strcmp(part, "WKST")) {
            int w = weekday_code(val);
            r->wkst = (uint8_t)(w < 0 ? 0 : w);
        } else {
            // Comma lists, read by hand: strtok is already walking the ';' parts.
            char *p = val;
            while (*p) {
                char *end = strchr(p, ',');
                if (end) *end = 0;
                if (!strcmp(part, "BYDAY") && r->nbyday < max_byday) {
                    int nth = atoi(p);
                    char *c = p;
                    while (*c == '+' || *c == '-' || (*c >= '0' && *c <= '9')) ++c;
                    int w = weekday_code(c);
                    if (w >= 0) {
                        r->byday[r->nbyday].nth = (int8_t)nth;
                        r->byday[r->nbyday++].wd = (int8_t)w;
                    }
                } else if (!strcmp(part, "BYMONTHDAY") && r->nbymd < max_bymd) {
                    r->bymd[r->nbymd++] = (int8_t)atoi(p);
                } else if (!strcmp(part, "BYMONTH")) {
                    int m = atoi(p);
                    if (m >= 1 && m <= 12) r->bymonth |= (uint16_t)(1 << (m - 1));
                } else if (!strcmp(part, "BYSETPOS") && r->nsetpos < max_setpos) {
                    r->setpos[r->nsetpos++] = (int16_t)atoi(p);
                }
                if (!end) break;
                p = end + 1;
            }
        }
    }
}

// SUMMARY text: undo iCal escapes and fit the clock's fonts, which have
// ASCII plus a few dashes. Accented Latin letters lose their accents; other
// characters (emoji, other scripts) are left out.
static void clean_title(char *out, int size, const char *in)
{
    static const char latin1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    int n = 0;
    bool space = true;
    const uint8_t *s = (const uint8_t *)in;
    while (*s && n < size - 1) {
        uint32_t c = *s++;
        if (c == '\\' && *s) {
            c = *s++;
            if (c == 'n' || c == 'N') c = ' ';
        } else if (c >= 0xC0) {
            int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3F >> extra;
            for (int i = 0; i < extra && (*s & 0xC0) == 0x80; ++i) c = (c << 6) | (*s++ & 0x3F);
            if (c >= 0xC0 && c <= 0xFF) c = (uint8_t)latin1[c - 0xC0];
            else if (c == 0x2018 || c == 0x2019) c = '\'';
            else if (c == 0x201C || c == 0x201D) c = '"';
            else if (c == 0x2013 || c == 0x2014) {
                if (n + 3 >= size) break;
                out[n++] = (char)0xE2, out[n++] = (char)0x80, out[n++] = (char)(c == 0x2013 ? 0x93 : 0x94);
                space = false;
                continue;
            } else if (c == 0xA0 || c == 0x2009) c = ' ';
            else continue;
        } else if (c >= 0x80) {
            continue;
        }
        if (c < 0x20 || c == ' ') {
            if (!space) out[n++] = ' ';
            space = true;
            continue;
        }
        out[n++] = (char)c;
        space = false;
    }
    while (n > 0 && out[n - 1] == ' ') --n;
    out[n] = 0;
}

// ---- Reading lines -------------------------------------------------------------
static const char *param(const char *params, const char *key, char *buf, int size)
{
    int k = (int)strlen(key);
    for (const char *p = params; p && *p;) {
        if (!strncmp(p, key, k) && p[k] == '=') {
            p += k + 1;
            bool quoted = *p == '"';
            if (quoted) ++p;
            int n = 0;
            while (*p && n < size - 1 && (quoted ? *p != '"' : *p != ';' && *p != ':')) buf[n++] = *p++;
            buf[n] = 0;
            return buf;
        }
        p = strchr(p, ';');
        if (p) ++p;
    }
    return NULL;
}

static const char *inside(cal_feed_t *f)
{
    // Components nested deeper than we track are none we read.
    int n = (int)(sizeof f->comp / sizeof f->comp[0]);
    return f->depth > 0 && f->depth <= n ? f->comp[f->depth - 1] : "";
}

static void end_event(cal_feed_t *f)
{
    vev_t *e = &f->cur;
    if (e->start.kind == ct_none) return;
    if (e->cancelled && e->rid.kind == ct_none) return;
    if (!e->title[0]) snprintf(e->title, sizeof e->title, "Busy");
    int32_t from = f->keep_from - 2, to = f->keep_to + 2;
    bool keep;
    if (e->rid.kind != ct_none) {
        keep = (e->rid.day >= from && e->rid.day <= to) || (e->start.day >= from && e->start.day <= to);
    } else if (e->rule.freq) {
        keep = e->start.day <= to && (e->rule.until.kind == ct_none || e->rule.until.day >= from);
    } else {
        int32_t last = e->end.kind != ct_none ? e->end.day : e->start.day + (e->dur > 0 ? e->dur / 86400 + 1 : 0);
        keep = e->start.day <= to && last >= from;
    }
    if (!keep) return;
    if (f->n_ev == f->cap_ev) {
        if (f->cap_ev >= max_kept) {
            ++f->dropped;
            return;
        }
        int cap = f->cap_ev ? f->cap_ev * 2 : 64;
        if (cap > max_kept) cap = max_kept;
        vev_t *grown = realloc(f->ev, cap * sizeof *grown);
        if (!grown) {
            ++f->dropped;
            return;
        }
        f->ev = grown;
        f->cap_ev = cap;
    }
    f->ev[f->n_ev++] = *e;
}

static void property(cal_feed_t *f, char *line)
{
    // NAME;PARAM=..;PARAM=..:VALUE  (a ':' inside a quoted parameter doesn't count)
    char *colon = NULL;
    bool quoted = false;
    for (char *p = line; *p; ++p) {
        if (*p == '"') quoted = !quoted;
        else if (*p == ':' && !quoted) {
            colon = p;
            break;
        }
    }
    if (!colon) return;
    *colon = 0;
    char *value = colon + 1, *params = strchr(line, ';');
    if (params) *params++ = 0;
    const char *name = line;
    char tzid[64], vtype[16];
    const char *tz = params ? param(params, "TZID", tzid, sizeof tzid) : NULL;
    bool date_only = params && param(params, "VALUE", vtype, sizeof vtype) && !strcmp(vtype, "DATE");

    if (!strcmp(name, "BEGIN")) {
        if (f->depth < 6) snprintf(f->comp[f->depth], sizeof f->comp[0], "%s", value);
        ++f->depth;
        if (!strcmp(value, "VCALENDAR")) f->saw_calendar = true;
        else if (!strcmp(value, "VEVENT")) memset(&f->cur, 0, sizeof f->cur), f->cur.dur = -1;
        else if (!strcmp(value, "VTIMEZONE")) memset(&f->zcur, 0, sizeof f->zcur);
        else if (!strcmp(value, "STANDARD") || !strcmp(value, "DAYLIGHT"))
            memset(&f->ccur, 0, sizeof f->ccur), f->coff = 0;
        return;
    }
    if (!strcmp(name, "END")) {
        if (!strcmp(value, "VEVENT")) {
            if (!strcmp(inside(f), "VEVENT")) end_event(f);
            f->cur.start.kind = ct_none;  // a repeated END adds nothing
        }
        else if (!strcmp(value, "STANDARD") || !strcmp(value, "DAYLIGHT")) {
            bool std = value[0] == 'S';
            change_t *slot = std ? &f->zcur.to_std : &f->zcur.to_dst;
            bool *has = std ? &f->zcur.has_std : &f->zcur.has_dst;
            if (!*has || f->ccur.since >= slot->since) {
                *slot = f->ccur;
                *has = true;
                if (std) f->zcur.std_off = f->coff;
                else f->zcur.dst_off = f->coff;
            }
        } else if (!strcmp(value, "VTIMEZONE")) {
            if (f->zcur.name && f->n_zones < max_zones) {
                if (!f->zcur.has_std) f->zcur.std_off = f->zcur.dst_off, f->zcur.has_std = f->zcur.has_dst,
                                      f->zcur.has_dst = false;
                // A daylight rule with no yearly change is history, not a rule.
                if (f->zcur.has_dst && (!f->zcur.to_dst.month || f->zcur.to_dst.ended)) f->zcur.has_dst = false;
                f->zones[f->n_zones++] = f->zcur;
            }
        }
        if (f->depth > 0) --f->depth;
        return;
    }

    const char *in = inside(f);
    if (!strcmp(in, "VCALENDAR")) {
        if (!strcmp(name, "X-WR-CALNAME")) clean_title(f->name, sizeof f->name, value);
    } else if (!strcmp(in, "VTIMEZONE")) {
        if (!strcmp(name, "TZID")) f->zcur.name = hash(value);
    } else if (!strcmp(in, "STANDARD") || !strcmp(in, "DAYLIGHT")) {
        if (!strcmp(name, "TZOFFSETTO")) {
            int sign = value[0] == '-' ? -1 : 1;
            const char *d = value + (value[0] == '-' || value[0] == '+');
            int hh = digits(d, 2), mm = digits(d + 2, 2);
            if (hh >= 0 && mm >= 0) f->coff = sign * (hh * 3600 + mm * 60);
        } else if (!strcmp(name, "DTSTART")) {
            ct_t t = parse_time(f, value, NULL, false);
            f->ccur.since = t.day;
            f->ccur.sec = t.sec;
        } else if (!strcmp(name, "RRULE")) {
            rrule_t r;
            parse_rrule(f, &r, value);
            for (int m = 0; m < 12; ++m)
                if (r.bymonth & (1 << m)) f->ccur.month = (uint8_t)(m + 1);
            if (r.nbyday) {
                // "the second Sunday" is 2SU, or SU with BYMONTHDAY=8..14
                f->ccur.nth = r.byday[0].nth ? r.byday[0].nth : r.nbymd ? (int8_t)((r.bymd[0] + 6) / 7) : 1;
                f->ccur.wd = r.byday[0].wd;
            }
            // A rule that has ended isn't the current one.
            if (r.until.kind != ct_none) f->ccur.since = -100000, f->ccur.ended = true;
        }
    } else if (!strcmp(in, "VEVENT")) {
        vev_t *e = &f->cur;
        if (!strcmp(name, "DTSTART")) e->start = parse_time(f, value, tz, date_only);
        else if (!strcmp(name, "DTEND")) e->end = parse_time(f, value, tz, date_only);
        else if (!strcmp(name, "DURATION")) e->dur = parse_duration(value);
        else if (!strcmp(name, "SUMMARY")) clean_title(e->title, sizeof e->title, value);
        else if (!strcmp(name, "UID")) e->uid = hash(value);
        else if (!strcmp(name, "RRULE")) parse_rrule(f, &e->rule, value);
        else if (!strcmp(name, "RECURRENCE-ID")) e->rid = parse_time(f, value, tz, date_only);
        else if (!strcmp(name, "STATUS")) e->cancelled = !strcmp(value, "CANCELLED");
        else if (!strcmp(name, "EXDATE")) {
            for (char *p = value; p && *p;) {
                char *comma = strchr(p, ',');
                if (comma) *comma = 0;
                ct_t t = parse_time(f, p, tz, date_only);
                // Only skipped dates near the coming week matter.
                if (t.kind != ct_none && t.day >= f->keep_from - 2 && t.day <= f->keep_to + 2 && e->nex < max_ex)
                    e->ex[e->nex++] = t;
                p = comma ? comma + 1 : NULL;
            }
        }
    }
}

static void finish_line(cal_feed_t *f)
{
    if (!f->have_line) return;
    f->line[f->len] = 0;
    property(f, f->line);
    f->len = 0;
    f->have_line = false;
}

cal_feed_t *cal_feed_new(int32_t keep_from_day, int32_t keep_to_day)
{
    cal_feed_t *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    f->keep_from = keep_from_day;
    f->keep_to = keep_to_day;
    f->at_line_start = true;
    return f;
}

// Lines are "folded": a line that starts with a space or tab continues the
// one before, so a line is only finished once the next one starts.
void cal_feed_put(cal_feed_t *f, const char *data, int len)
{
    for (int i = 0; i < len; ++i) {
        char c = data[i];
        if (c == '\r') continue;
        if (f->at_line_start) {
            f->at_line_start = false;
            if (c == ' ' || c == '\t') continue;  // a continuation: drop the fold
            finish_line(f);
        }
        if (c == '\n') {
            f->at_line_start = true;
            f->have_line = true;
            continue;
        }
        f->have_line = true;
        if (f->len < line_max - 1) f->line[f->len++] = c;
    }
}

void cal_feed_end(cal_feed_t *f)
{
    finish_line(f);
}

bool cal_feed_ok(const cal_feed_t *f)
{
    return f->saw_calendar;
}

const char *cal_feed_name(const cal_feed_t *f)
{
    return f->name;
}

void cal_feed_free(cal_feed_t *f)
{
    if (!f) return;
    free(f->ev);
    free(f);
}

// ---- Times --------------------------------------------------------------------------
static int32_t nth_weekday(int y, int m, int nth, int wd)
{
    if (nth > 0) {
        int32_t first = days_from_civil(y, m, 1);
        return first + (wd - weekday_of(first) + 7) % 7 + 7 * (nth - 1);
    }
    int32_t last = days_from_civil(y, m, days_in_month(y, m));
    return last - (weekday_of(last) - wd + 7) % 7 + 7 * (nth + 1);
}

static int64_t local_to_utc(int32_t day, int32_t sec)
{
    int y, m, d;
    civil_from_days(day, &y, &m, &d);
    struct tm tm = { .tm_year = y - 1900, .tm_mon = m - 1, .tm_mday = d, .tm_hour = sec / 3600,
                     .tm_min = sec / 60 % 60, .tm_sec = sec % 60, .tm_isdst = -1 };
    return (int64_t)mktime(&tm);
}

static int64_t zone_to_utc(const zone_t *z, int32_t day, int32_t sec)
{
    int64_t wall = (int64_t)day * 86400 + sec;
    if (!z->has_dst || !z->to_dst.month || !z->to_std.month) return wall - z->std_off;
    int y, m, d;
    civil_from_days(day, &y, &m, &d);
    int64_t on = (int64_t)nth_weekday(y, z->to_dst.month, z->to_dst.nth, z->to_dst.wd) * 86400 + z->to_dst.sec
                 - z->std_off;
    int64_t off = (int64_t)nth_weekday(y, z->to_std.month, z->to_std.nth, z->to_std.wd) * 86400 + z->to_std.sec
                  - z->dst_off;
    int64_t as_dst = wall - z->dst_off;
    bool dst = on < off ? as_dst >= on && as_dst < off : !(as_dst >= off && as_dst < on);
    return dst ? as_dst : wall - z->std_off;
}

static int64_t to_utc(const cal_feed_t *f, ct_t t)
{
    switch (t.kind) {
    case ct_utc: return (int64_t)t.day * 86400 + t.sec;
    case ct_zone: return zone_to_utc(&f->zones[t.zone], t.day, t.sec);
    default: return local_to_utc(t.day, t.kind == ct_date ? 0 : t.sec);
    }
}

static int32_t local_day_of(int64_t utc, int *minute)
{
    time_t tt = (time_t)utc;
    struct tm tm;
    localtime_r(&tt, &tm);
    if (minute) *minute = tm.tm_hour * 60 + tm.tm_min;
    return days_from_civil(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

// ---- The coming week ------------------------------------------------------------
typedef struct {
    const cal_feed_t *f;
    uint32_t color;
    int32_t today;
    cal_occ_t *out;
    int n, max;
    long budget;  // recurrence periods left to walk, so no feed can stall the clock
} week_t;

static void add(week_t *w, int32_t day, int start, int end, bool all_day, const char *title)
{
    int i = (int)(day - w->today);
    if (i < 0 || i >= 7 || w->n >= w->max) return;
    cal_occ_t *o = &w->out[w->n++];
    o->day = (int8_t)i;
    o->start = (int16_t)start;
    o->end = (int16_t)end;
    o->all_day = all_day;
    o->color = w->color;
    snprintf(o->title, sizeof o->title, "%s", title);
}

// One occurrence: split across the days it touches, in the clock's time.
static void emit(week_t *w, const vev_t *e, ct_t start, int32_t dur)
{
    if (start.kind == ct_date) {
        int days = dur > 0 ? (dur + 86399) / 86400 : 1;
        for (int k = 0; k < days && k < 60; ++k) add(w, start.day + k, 0, 1440, true, e->title);
        return;
    }
    int64_t s = to_utc(w->f, start), end = s + (dur > 0 ? dur : 0);
    for (int guard = 0; guard < 60; ++guard) {
        int sm, em;
        int32_t day = local_day_of(s, &sm);
        int32_t end_day = local_day_of(end, &em);
        if (end_day > day || (end_day == day && end == s && dur > 0)) em = 1440;
        if (end_day == day && em == 0 && end > s) break;  // ends at midnight
        if (end == s) em = sm + 15 < 1440 ? sm + 15 : 1440;  // a moment: show a sliver
        if (sm == 0 && em == 1440) add(w, day, 0, 1440, true, e->title);  // a whole day of a long event
        else add(w, day, sm, em, false, e->title);
        if (end_day <= day) break;
        s = local_to_utc(day + 1, 0);
        if (s >= end) break;
    }
}

static int32_t duration_of(const cal_feed_t *f, const vev_t *e)
{
    if (e->dur >= 0) return e->dur;
    if (e->end.kind == ct_none) return e->start.kind == ct_date ? 86400 : 0;
    int64_t d = e->start.kind == ct_date ? (int64_t)(e->end.day - e->start.day) * 86400
                                         : to_utc(f, e->end) - to_utc(f, e->start);
    return (int32_t)(d < 0 ? 0 : d > max_span ? max_span : d);
}

static bool same_time(const cal_feed_t *f, ct_t a, ct_t b)
{
    if (a.kind == ct_date || b.kind == ct_date) return a.day == b.day;
    return to_utc(f, a) == to_utc(f, b);
}

static void instance(week_t *w, const vev_t *e, ct_t at, int32_t dur)
{
    for (int i = 0; i < e->nex; ++i)
        if (same_time(w->f, e->ex[i], at)) return;
    for (int i = 0; i < w->f->n_ev; ++i) {
        const vev_t *o = &w->f->ev[i];
        if (o->uid == e->uid && o->rid.kind != ct_none && same_time(w->f, o->rid, at)) return;  // moved
    }
    emit(w, e, at, dur);
}

static int add_unique(int32_t *list, int n, int max, int32_t day)
{
    for (int i = 0; i < n; ++i)
        if (list[i] == day) return n;
    if (n < max) list[n++] = day;
    return n;
}

static int cmp_days(const void *a, const void *b)
{
    int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
    return x < y ? -1 : x > y;
}

// The days in one month that a MONTHLY or YEARLY rule picks.
static int month_days(const rrule_t *r, int y, int m, int d0, int32_t *out, int n, int max)
{
    int dim = days_in_month(y, m);
    if (r->nbymd) {
        for (int i = 0; i < r->nbymd; ++i) {
            int d = r->bymd[i] > 0 ? r->bymd[i] : dim + 1 + r->bymd[i];
            if (d < 1 || d > dim) continue;
            int32_t day = days_from_civil(y, m, d);
            bool ok = !r->nbyday;
            for (int k = 0; k < r->nbyday && !ok; ++k) ok = r->byday[k].wd == weekday_of(day);
            if (ok) n = add_unique(out, n, max, day);
        }
    } else if (r->nbyday) {
        for (int k = 0; k < r->nbyday; ++k) {
            if (r->byday[k].nth == 0) {
                for (int32_t day = nth_weekday(y, m, 1, r->byday[k].wd); day <= days_from_civil(y, m, dim); day += 7)
                    n = add_unique(out, n, max, day);
            } else {
                int32_t day = nth_weekday(y, m, r->byday[k].nth, r->byday[k].wd);
                int yy, mm, dd;
                civil_from_days(day, &yy, &mm, &dd);
                if (mm == m) n = add_unique(out, n, max, day);
            }
        }
    } else if (d0 <= dim) {
        n = add_unique(out, n, max, days_from_civil(y, m, d0));
    }
    return n;
}

static void expand(week_t *w, const vev_t *e)
{
    const rrule_t *r = &e->rule;
    int32_t dur = duration_of(w->f, e);
    int32_t d0 = e->start.day;
    int y0, m0, dd0;
    civil_from_days(d0, &y0, &m0, &dd0);
    int64_t until = INT64_MAX;
    if (r->until.kind == ct_date) until = local_to_utc(r->until.day + 1, 0) - 1;
    else if (r->until.kind != ct_none) until = to_utc(w->f, r->until);
    int32_t from = w->today - 2, to = w->today + 8;
    int32_t week0 = d0 - (weekday_of(d0) - r->wkst + 7) % 7;

    // Without COUNT, skip straight to the periods near the coming week.
    long k = 0;
    if (!r->count) {
        long gap = 0;
        if (r->freq == freq_daily) gap = (from - d0) / r->interval;
        else if (r->freq == freq_weekly) gap = (from - week0) / (7L * r->interval);
        else if (r->freq == freq_monthly) gap = ((from - d0) / 31 - 1) / r->interval;
        else if (r->freq == freq_yearly) gap = ((from - d0) / 366 - 1) / r->interval;
        if (gap > 0) k = gap;
    }
    long seen = 0;
    int32_t until_day = until == INT64_MAX ? INT32_MAX : local_day_of(until, NULL) + 1;
    for (int guard = 0; guard < 20000 && w->budget > 0; ++guard, ++k, --w->budget) {
        int32_t days[64];
        int n = 0;
        switch (r->freq) {
        case freq_daily:
            if ((int64_t)k * r->interval > to - d0 + 1) return;
            days[n++] = d0 + (int32_t)(k * r->interval);
            break;
        case freq_weekly: {
            if ((int64_t)k * 7 * r->interval > to - week0 + 7) return;
            int32_t ws = week0 + (int32_t)(k * 7 * r->interval);
            if (!r->nbyday) days[n++] = ws + (weekday_of(d0) - r->wkst + 7) % 7;
            for (int i = 0; i < r->nbyday; ++i) n = add_unique(days, n, 64, ws + (r->byday[i].wd - r->wkst + 7) % 7);
            break;
        }
        case freq_monthly: {
            int64_t mi = (int64_t)y0 * 12 + (m0 - 1) + (int64_t)k * r->interval;
            if (mi / 12 > 9999) return;
            n = month_days(r, (int)(mi / 12), (int)(mi % 12) + 1, dd0, days, n, 64);
            break;
        }
        case freq_yearly: {
            int64_t yl = y0 + (int64_t)k * r->interval;
            if (yl > 9999) return;
            int y = (int)yl;
            for (int m = 1; m <= 12; ++m)
                if (r->bymonth ? r->bymonth & (1 << (m - 1)) : m == m0) n = month_days(r, y, m, dd0, days, n, 64);
            break;
        }
        default: return;
        }
        qsort(days, n, sizeof days[0], cmp_days);
        if (r->nsetpos) {  // e.g. "the last weekday of the month"
            int32_t picked[max_setpos];
            int np = 0;
            for (int i = 0; i < r->nsetpos; ++i) {
                int p = r->setpos[i] > 0 ? r->setpos[i] - 1 : n + r->setpos[i];
                if (p >= 0 && p < n) np = add_unique(picked, np, max_setpos, days[p]);
            }
            memcpy(days, picked, np * sizeof picked[0]);
            n = np;
            qsort(days, n, sizeof days[0], cmp_days);
        }
        for (int i = 0; i < n; ++i) {
            int32_t day = days[i];
            if (day < d0) continue;
            if (r->freq != freq_yearly || !r->bymonth) {
                int yy, mm, dd;
                civil_from_days(day, &yy, &mm, &dd);
                if (r->bymonth && !(r->bymonth & (1 << (mm - 1)))) continue;
            }
            if (r->freq == freq_daily && r->nbyday) {
                bool ok = false;
                for (int b = 0; b < r->nbyday && !ok; ++b) ok = r->byday[b].wd == weekday_of(day);
                if (!ok) continue;
            }
            if (r->count && ++seen > r->count) return;
            ct_t at = e->start;
            at.day = day;
            if (day > to || day > until_day) return;
            if (day < from) continue;  // the exact UNTIL check costs a time zone lookup
            if (until != INT64_MAX && to_utc(w->f, at) > until) return;
            instance(w, e, at, dur);
        }
    }
}

int cal_feed_week(const cal_feed_t *f, int32_t today, uint32_t color, cal_occ_t *out, int max)
{
    week_t w = { f, color, today, out, 0, max, 100000 };
    for (int i = 0; i < f->n_ev; ++i) {
        const vev_t *e = &f->ev[i];
        if (e->rid.kind != ct_none) {  // a moved instance stands on its own
            if (!e->cancelled) emit(&w, e, e->start, duration_of(f, e));
        } else if (e->rule.freq) {
            expand(&w, e);
        } else {
            emit(&w, e, e->start, duration_of(f, e));
        }
    }
    return w.n;
}

int32_t cal_today(void)
{
    time_t now = time(NULL);
    return local_day_of((int64_t)now, NULL);
}

int32_t cal_days(int year, int month, int day)
{
    return days_from_civil(year, month, day);
}
