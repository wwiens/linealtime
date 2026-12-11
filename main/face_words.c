// Face 09 · Words: the time as a sentence, "It's just gone quarter past nine
// on a Tuesday evening." The words that change fade in.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum { bg = 0x14110F, accent = 0xF3E9DA, filler = 0x7D7266, small = 0x6A6158 };
enum { left = 96, right = 1824, max_words = 16, fade_ms = 700 };

typedef struct {
    char text[24];
    bool key;  // part of the time itself
} word_t;

static lv_obj_t *scr, *labels[max_words], *foot;
static word_t shown[max_words];
static int shown_n;

static const char *const hours[] = { "twelve", "one", "two", "three", "four", "five", "six",
                                     "seven", "eight", "nine", "ten", "eleven" };
static const char *const past[] = { "", "five past", "ten past", "quarter past", "twenty past",
                                    "twenty-five past", "half past", "twenty-five to", "twenty to",
                                    "quarter to", "ten to", "five to" };

static int add(word_t *w, int n, const char *phrase, bool key)
{
    char buf[64];
    snprintf(buf, sizeof buf, "%s", phrase);
    for (char *t = strtok(buf, " "); t && n < max_words; t = strtok(NULL, " ")) {
        snprintf(w[n].text, sizeof w[n].text, "%s", t);
        w[n++].key = key;
    }
    return n;
}

static int sentence(int minute, word_t *w)
{
    int r = minute % 5, m = minute - r;
    const char *lead = "It\xE2\x80\x99s exactly";
    if (r == 1 || r == 2) lead = "It\xE2\x80\x99s just gone";
    if (r >= 3) {
        lead = "It\xE2\x80\x99s nearly";
        m += 5;
    }
    m %= 1440;
    int n = add(w, 0, lead, false);
    int five = (m % 60) / 5, hour = m / 60;
    if (five >= 7) hour = (hour + 1) % 24;  // "to" the next hour
    if (five == 0 && (hour == 0 || hour == 12)) {
        n = add(w, n, hour ? "noon" : "midnight", true);
    } else {
        if (five) n = add(w, n, past[five], true);
        n = add(w, n, hours[hour % 12], true);
        if (!five) n = add(w, n, "o\xE2\x80\x99""clock", true);
    }
    n = add(w, n, "on a", false);
    n = add(w, n, weekday_long[clock_weekday()], true);
    bool midday = five == 0 && (hour == 0 || hour == 12);
    if (!midday) {
        int h = m / 60;
        n = add(w, n, h >= 5 && h < 12 ? "morning" : h >= 12 && h < 17 ? "afternoon" : h >= 17 && h < 21
                                                                                      ? "evening"
                                                                                      : "night",
                false);
    }
    // A full stop on the last word.
    strncat(w[n - 1].text, ".", sizeof w[n - 1].text - strlen(w[n - 1].text) - 1);
    return n;
}

static void fade_in(void *var, int32_t v)
{
    lv_obj_set_style_opa(var, (lv_opa_t)v, 0);
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    word_t w[max_words];
    int n = sentence(minute, w);
    bool animate = shown_n && lv_screen_active() == scr;
    // Lay the words out in lines, then centre the block vertically.
    const lv_font_t *f = &font_fraunces_light_84;
    int space = ui_font_text_width(f, 0, " "), line_h = f->line_height + 6;
    int ww[max_words], total = -space;
    for (int i = 0; i < n; ++i) total += (ww[i] = ui_font_text_width(f, 0, w[i].text)) + space;
    // One line if it fits; otherwise two, broken where they come out most even.
    int brk = n;
    if (total > right - left) {
        int best = 1 << 30, first = -space;
        for (int i = 1; i < n; ++i) {
            first += ww[i - 1] + space;
            int second = total - first - space;
            int worst = LV_MAX(first, second);
            if (first <= right - left && second <= right - left && worst < best) {
                best = worst;
                brk = i;
            }
        }
    }
    int xs[max_words], line[max_words], lines = brk < n ? 2 : 1, x = left;
    for (int i = 0; i < n; ++i) {
        if (i == brk) x = left;
        xs[i] = x;
        line[i] = i >= brk;
        x += ww[i] + space;
    }
    int top = (ui_height - lines * line_h) / 2 - 18;
    for (int i = 0; i < max_words; ++i) {
        lv_obj_t *l = labels[i];
        if (i >= n) {
            lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        bool same = i < shown_n && !strcmp(shown[i].text, w[i].text);
        lv_label_set_text(l, w[i].text);
        lv_obj_set_style_text_color(l, lv_color_hex(w[i].key ? accent : filler), 0);
        lv_obj_set_pos(l, xs[i], top + line[i] * line_h);
        lv_obj_remove_flag(l, LV_OBJ_FLAG_HIDDEN);
        lv_anim_delete(l, fade_in);
        if (animate && !same) {
            lv_obj_set_style_opa(l, 0, 0);
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, l);
            lv_anim_set_exec_cb(&a, fade_in);
            lv_anim_set_values(&a, 0, 255);
            lv_anim_set_duration(&a, fade_ms);
            lv_anim_set_delay(&a, 80 * i % 400);
            lv_anim_start(&a);
        } else {
            lv_obj_set_style_opa(l, LV_OPA_COVER, 0);
        }
        shown[i] = w[i];
    }
    shown_n = n;

    char t[16], buf[48];
    snprintf(buf, sizeof buf, "%s  \xC2\xB7  %s", clock_format_full(minute, t, sizeof t), weekday_long[clock_weekday()]);
    lv_label_set_text(foot, buf);
}

face_t words_create(void)
{
    scr = ui_screen(bg);
    for (int i = 0; i < max_words; ++i) labels[i] = ui_label(scr, &font_fraunces_light_84, accent, 0, "");
    foot = ui_label(scr, &font_inter_semibold_14, small, 3, "");
    lv_obj_set_pos(foot, left, ui_height - 52);
    shown_n = 0;
    return (face_t){ scr, update, NULL };
}
