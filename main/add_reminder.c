// Screen 06 · Add Reminder: drag across the day to choose when, pick a label,
// colour, repeat and alert. Tap one of your saved reminders on the track to
// delete it.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum {
    left = 64, right = 1856, span_w = right - left, start_min = 6 * 60, end_min = 24 * 60,
    header_bottom = 98, track_y = 112, track_h = 120, labels_y = 246, chips_y = 282,
    row_y = 352,
};
enum { bg = 0x0B0B0D, muted = 0x8E929C, text = 0xF2F3F5, line = 0x2A2C33, panel = 0x141519,
       block = 0x23252B, danger = 0xFF6B6B };

static const struct { const char *name; uint32_t c; } colors[] = {
    { "Blue", 0x5AA9FF }, { "Green", 0x7EE08A }, { "Coral", 0xFF8F7A },
    { "Amber", 0xFFC24D }, { "Violet", 0xC39BFF },
};
static const char *const presets[] = { "Dinner", "Pickup", "Workout", "Call", "Take a break" };
enum { preset_count = 5, custom_chip = 5 };
static const char *const repeat_names[] = { "Once", "Weekdays", "Daily" };
static const char *const alert_names[] = { "At start", "10 min before", "None" };

static lv_obj_t *scr, *hint, *name_l, *range_l, *track, *existing, *sel, *handles[2];
static lv_obj_t *chips[6], *chip_lbl[6], *swatches[5], *repeat_btn[3], *alert_btn[3];
static lv_obj_t *add_btn, *add_lbl, *cancel_btn, *options;
static lv_obj_t *kb_panel, *kb_ta;
static int a, b, anchor, press_x, label_idx, color_idx, repeat_idx, alert_idx;
static bool deleting;
static day_event_t target;
static char custom[28];
static void (*done)(bool saved);

static int x_for(int minute)
{
    return (minute - start_min) * span_w / (end_min - start_min);
}

static int minute_at(int screen_x, bool snap)
{
    int rel = screen_x - left;
    if (rel < 0) rel = 0;
    if (rel > span_w) rel = span_w;
    int m = start_min + rel * (end_min - start_min) / span_w;
    return snap ? (m + 7) / 15 * 15 : m;
}

static const char *title_now(void)
{
    if (label_idx < preset_count) return presets[label_idx];
    return custom[0] ? custom : "Reminder";
}

static void show(void)
{
    uint32_t c = deleting ? danger : colors[color_idx].c;
    int sa = deleting ? target.start : a, sb = deleting ? target.end : b;

    char ta[16], tb[16], buf[48];
    snprintf(buf, sizeof buf, "%s \xE2\x80\x93 %s", clock_format_full(sa, ta, sizeof ta),
             clock_format_full(sb, tb, sizeof tb));
    lv_label_set_text(range_l, buf);
    int rw = ui_text_width(range_l, buf);
    lv_obj_set_x(range_l, right - rw);
    const char *nm = deleting ? target.title : title_now();
    lv_label_set_text(name_l, nm);
    lv_obj_set_style_text_color(name_l, lv_color_hex(c), 0);
    lv_obj_set_x(name_l, right - rw - 18 - ui_text_width(name_l, nm));

    lv_obj_set_x(sel, x_for(sa < start_min ? start_min : sa));
    lv_obj_set_width(sel, x_for(sb) - x_for(sa < start_min ? start_min : sa));
    lv_obj_set_style_bg_color(sel, lv_color_hex(c), 0);
    lv_obj_set_style_border_color(sel, lv_color_hex(c), 0);
    lv_obj_set_style_shadow_color(sel, lv_color_hex(c), 0);
    for (int k = 0; k < 2; ++k) lv_obj_set_style_bg_color(handles[k], lv_color_hex(c), 0);

    for (int i = 0; i < 6; ++i) {
        bool on = i == label_idx;
        lv_obj_set_style_bg_color(chips[i], on ? lv_color_hex(c) : lv_color_hex(panel), 0);
        lv_obj_set_style_bg_opa(chips[i], on ? 56 : LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(chips[i], lv_color_hex(on ? c : line), 0);
        lv_obj_set_style_text_color(chip_lbl[i], lv_color_hex(on ? 0xFFFFFF : 0xC9CCD3), 0);
    }
    for (int i = 0; i < 5; ++i)
        lv_obj_set_style_border_color(swatches[i], lv_color_hex(i == color_idx ? 0xFFFFFF : bg), 0);
    for (int i = 0; i < 3; ++i) {
        lv_obj_set_style_bg_opa(repeat_btn[i], i == repeat_idx ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(repeat_btn[i], 0),
                                    lv_color_hex(i == repeat_idx ? 0xFFFFFF : 0xA4A8B1), 0);
        lv_obj_set_style_bg_opa(alert_btn[i], i == alert_idx ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(alert_btn[i], 0),
                                    lv_color_hex(i == alert_idx ? 0xFFFFFF : 0xA4A8B1), 0);
    }
    ui_set_opa(options, deleting ? 77 : LV_OPA_COVER);

    lv_obj_set_style_bg_color(add_btn, lv_color_hex(c), 0);
    lv_label_set_text(add_lbl, deleting ? "Delete reminder" : "Add to day");
    int aw = ui_text_width(add_lbl, deleting ? "Delete reminder" : "Add to day") + 80;
    lv_obj_set_width(add_btn, aw);
    lv_obj_set_x(add_btn, right - aw);
    lv_obj_set_x(cancel_btn, right - aw - 12 - lv_obj_get_style_width(cancel_btn, 0));
    lv_label_set_text(hint, deleting ? "Tap Delete to remove this reminder, or drag to make a new one"
                                     : "Drag across the day to choose when \xC2\xB7 tap one of yours to delete it");
}

static void build_existing(void)
{
    lv_obj_clean(existing);
    const day_event_t *ev[max_day_events];
    int n = events_on(clock_weekday(), ev, max_day_events);
    for (int i = 0; i < n; ++i) {
        if (ev[i]->end <= start_min) continue;
        int s = ev[i]->start < start_min ? start_min : ev[i]->start;
        int x = x_for(s), w = x_for(ev[i]->end) - x;
        lv_obj_t *blk = ui_box(existing, x, 14, w > 4 ? w : 4, track_h - 28, block, 8);
        lv_obj_t *l = ui_label(blk, &font_inter_14, 0x9EA2AC, 0, ev[i]->title);
        lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(l, w - 20 > 0 ? w - 20 : 1);
        lv_obj_set_pos(l, 10, track_h - 28 - 8 - font_inter_14.line_height);
        if (ev[i]->user) {  // yours: outlined, and tappable to delete
            lv_obj_set_style_border_width(blk, 1, 0);
            lv_obj_set_style_border_color(blk, lv_color_hex(0x4A4D55), 0);
        }
    }
}

static bool find_user_event_at(int minute, day_event_t *out)
{
    const day_event_t *ev[max_day_events];
    int n = events_on(clock_weekday(), ev, max_day_events);
    for (int i = 0; i < n; ++i)
        if (ev[i]->user && minute >= ev[i]->start && minute < ev[i]->end) {
            *out = *ev[i];
            return true;
        }
    return false;
}

static void track_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    int m = minute_at(p.x, true);
    if (code == LV_EVENT_PRESSED) {
        press_x = p.x;
        anchor = m;
        deleting = false;
        a = m;
        b = m + 15 > end_min ? end_min : m + 15;
        if (a == end_min) a = end_min - 15;
    } else if (code == LV_EVENT_PRESSING) {
        int lo = anchor < m ? anchor : m, hi = anchor < m ? m : anchor;
        if (hi - lo < 15) hi = lo + 15 > end_min ? end_min : lo + 15;
        if (hi - lo < 15) lo = hi - 15;
        a = lo;
        b = hi;
    } else if (code == LV_EVENT_RELEASED) {
        int dx = p.x - press_x;
        if (dx < 12 && dx > -12 && find_user_event_at(minute_at(p.x, false), &target)) deleting = true;
    }
    show();
}

static void pick(lv_event_t *e)
{
    int *field = lv_event_get_user_data(e);
    lv_obj_t *t = lv_event_get_current_target(e);
    *field = (int)(intptr_t)lv_obj_get_user_data(t);
    deleting = false;
    show();
}

// ---- Custom label keyboard ---------------------------------------------------
static void kb_close(bool accept)
{
    if (accept) {
        const char *s = lv_textarea_get_text(kb_ta);
        while (*s == ' ') ++s;
        if (*s) {
            snprintf(custom, sizeof custom, "%s", s);
            label_idx = custom_chip;
        }
    }
    lv_label_set_text(chip_lbl[custom_chip], custom[0] ? custom : "Custom\xE2\x80\xA6");
    lv_obj_set_width(chips[custom_chip], ui_text_width(chip_lbl[custom_chip],
                     lv_label_get_text(chip_lbl[custom_chip])) + 44);
    lv_obj_add_flag(kb_panel, LV_OBJ_FLAG_HIDDEN);
    show();
}

static void kb_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) kb_close(true);
    else if (code == LV_EVENT_CANCEL) kb_close(false);
}

static void open_keyboard(lv_event_t *e)
{
    (void)e;
    lv_textarea_set_text(kb_ta, custom);
    lv_obj_remove_flag(kb_panel, LV_OBJ_FLAG_HIDDEN);
}

static void build_keyboard(void)
{
    // Keyboard keys use Inter; LVGL's symbol glyphs come from Montserrat.
    static lv_font_t kb_font;
    kb_font = font_inter_22;
    kb_font.fallback = &lv_font_montserrat_28;

    kb_panel = ui_box(scr, 0, 0, ui_width, ui_height, bg, 0);
    lv_obj_add_flag(kb_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(ui_label(kb_panel, &font_inter_18, muted, 4, "NAME THIS REMINDER"), left, 34);
    kb_ta = lv_textarea_create(kb_panel);
    lv_textarea_set_one_line(kb_ta, true);
    lv_textarea_set_max_length(kb_ta, sizeof custom - 1);
    lv_textarea_set_placeholder_text(kb_ta, "e.g. Water the plants");
    lv_obj_set_pos(kb_ta, left + 280, 22);
    lv_obj_set_size(kb_ta, 1000, 60);
    lv_obj_set_style_text_font(kb_ta, &font_inter_22, 0);
    lv_obj_set_style_text_color(kb_ta, lv_color_hex(text), 0);
    lv_obj_set_style_bg_color(kb_ta, lv_color_hex(panel), 0);
    lv_obj_set_style_bg_opa(kb_ta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(kb_ta, lv_color_hex(line), 0);
    lv_obj_set_style_border_width(kb_ta, 1, 0);
    lv_obj_set_style_radius(kb_ta, 12, 0);
    lv_obj_set_style_pad_left(kb_ta, 16, 0);
    lv_obj_set_style_pad_top(kb_ta, 14, 0);
    lv_obj_set_style_text_color(kb_ta, lv_color_hex(0x6E7380), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(kb_ta, lv_color_hex(text), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_add_state(kb_ta, LV_STATE_FOCUSED);

    lv_obj_t *kb = lv_keyboard_create(kb_panel);
    lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);  // LVGL bottom-aligns keyboards by default
    lv_obj_set_pos(kb, 0, 100);
    lv_obj_set_size(kb, ui_width, ui_height - 100);
    lv_keyboard_set_textarea(kb, kb_ta);
    lv_obj_set_style_bg_color(kb, lv_color_hex(bg), 0);
    lv_obj_set_style_border_width(kb, 0, 0);
    lv_obj_set_style_pad_all(kb, 12, 0);
    lv_obj_set_style_pad_gap(kb, 10, 0);
    lv_obj_set_style_text_font(kb, &kb_font, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(0x1D1F25), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(text), LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 10, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(0x2A2C33), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(kb, lv_color_hex(text), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(0x3A3D45), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_add_event_cb(kb, kb_event, LV_EVENT_ALL, NULL);
    lv_obj_add_flag(kb_panel, LV_OBJ_FLAG_HIDDEN);
}

// ---- Save / cancel --------------------------------------------------------------
static void finish(lv_event_t *e)
{
    bool save = (bool)(intptr_t)lv_event_get_user_data(e);
    if (save && deleting) {
        const day_event_t *ev[max_day_events];
        int n = events_on(clock_weekday(), ev, max_day_events);
        for (int i = 0; i < n; ++i)
            if (ev[i]->user && ev[i]->start == target.start && ev[i]->end == target.end &&
                !strcmp(ev[i]->title, target.title)) {
                events_remove(ev[i]);
                break;
            }
    } else if (save) {
        day_event_t ev = { 0 };
        ev.start = (int16_t)a;
        ev.end = (int16_t)b;
        ev.color = colors[color_idx].c;
        snprintf(ev.title, sizeof ev.title, "%s", title_now());
        int today = clock_weekday();
        if (repeat_idx == 0) {
            // Once: today, or tomorrow if that time has already passed.
            int day = b <= clock_minute() ? (today + 1) % 7 : today;
            ev.days = (uint8_t)(1 << day);
            ev.once = 1;
        } else {
            ev.days = repeat_idx == 1 ? days_weekdays : days_all;
        }
        ev.alert = alert_idx == 0 ? alert_at_start : alert_idx == 1 ? alert_10_min : alert_none;
        if (!events_add(&ev)) {
            lv_label_set_text(hint, "Your reminder list is full \xE2\x80\x94 delete one first");
            return;
        }
    }
    if (done) done(save);
}

static lv_obj_t *segment(lv_obj_t *parent, int x, const char *const *names, lv_obj_t **btns,
                         int *field)
{
    int w = 8;
    for (int i = 0; i < 3; ++i) w += ui_font_text_width(&font_inter_17, 0, names[i]) + 44;
    lv_obj_t *box = ui_box(parent, x, row_y, w, 60, panel, 14);
    int bx = 4;
    for (int i = 0; i < 3; ++i) {
        int bw = ui_font_text_width(&font_inter_17, 0, names[i]) + 44;
        lv_obj_t *btn = ui_button(box, bx, 4, bw, 52, 0x2C2E35, 0, 11);
        lv_obj_center(ui_label(btn, &font_inter_17, 0xA4A8B1, 0, names[i]));
        lv_obj_set_user_data(btn, (void *)(intptr_t)i);
        lv_obj_add_event_cb(btn, pick, LV_EVENT_CLICKED, field);
        btns[i] = btn;
        bx += bw;
    }
    return box;
}

lv_obj_t *add_reminder_create(void (*on_done)(bool saved))
{
    done = on_done;
    scr = ui_screen(bg);

    // Header
    hint = ui_label(scr, &font_inter_18, muted, 0, "");
    lv_obj_set_pos(hint, left, header_bottom - font_inter_18.line_height);
    lv_obj_set_pos(ui_label(scr, &font_inter_18, muted, 4, "NEW REMINDER"), left,
                   header_bottom - 2 * font_inter_18.line_height - 4);
    int top = ui_top_lh1(&font_bc_light_64, header_bottom - 64, 64);
    range_l = ui_label(scr, &font_bc_light_64, text, 0, "");
    lv_obj_set_y(range_l, top);
    name_l = ui_label(scr, &font_bc_30, text, 0, "");
    lv_obj_set_y(name_l, ui_top_for_baseline(&font_bc_30, ui_baseline(&font_bc_light_64, top)));

    // Track
    track = ui_box(scr, left, track_y, span_w, track_h, panel, 16);
    lv_obj_add_flag(track, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_flag(track, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(track, track_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(track, track_event, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(track, track_event, LV_EVENT_RELEASED, NULL);
    for (int h = 6; h <= 24; ++h) ui_box(track, x_for(h * 60) - (h == 24), 0, 1, track_h, block, 0);
    existing = ui_layer(track);
    sel = ui_box(track, 0, 6, 0, track_h - 12, 0xFFFFFF, 10);
    lv_obj_set_style_bg_opa(sel, 56, 0);
    lv_obj_set_style_border_width(sel, 2, 0);
    lv_obj_set_style_shadow_width(sel, 28, 0);
    lv_obj_set_style_shadow_opa(sel, 56, 0);
    lv_obj_add_flag(sel, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    for (int k = 0; k < 2; ++k) {
        handles[k] = ui_box(sel, 0, (track_h - 12) / 2 - 22 - 2, 16, 44, 0xFFFFFF, 8);
        lv_obj_set_align(handles[k], k ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID);
        lv_obj_set_pos(handles[k], k ? 9 : -9, 0);
    }

    static const int marks[] = { 6, 9, 12, 15, 18, 21, 24 };
    for (int i = 0; i < 7; ++i) {
        int h = marks[i];
        char lab[12];
        if (h == 12) snprintf(lab, sizeof lab, "Noon");
        else if (h == 24) snprintf(lab, sizeof lab, "Midnight");
        else snprintf(lab, sizeof lab, "%d %s", h % 12, h < 12 ? "am" : "pm");
        lv_obj_t *l = ui_label(scr, &font_inter_16, muted, 0, lab);
        int w = ui_text_width(l, lab), x = left + x_for(h * 60);
        lv_obj_set_pos(l, i == 0 ? x : i == 6 ? x - w : x - w / 2, labels_y);
    }

    // Options (dimmed while deleting)
    options = ui_layer(scr);
    int cx = left;
    for (int i = 0; i < 6; ++i) {
        const char *nm = i < preset_count ? presets[i] : "Custom\xE2\x80\xA6";
        int w = ui_font_text_width(&font_inter_18, 0, nm) + 44;
        chips[i] = ui_button(options, cx, chips_y, w, 56, panel, line, 28);
        chip_lbl[i] = ui_label(chips[i], &font_inter_18, 0xC9CCD3, 0, nm);
        lv_obj_center(chip_lbl[i]);
        lv_obj_set_user_data(chips[i], (void *)(intptr_t)i);
        if (i < preset_count) lv_obj_add_event_cb(chips[i], pick, LV_EVENT_CLICKED, &label_idx);
        else lv_obj_add_event_cb(chips[i], open_keyboard, LV_EVENT_CLICKED, NULL);
        cx += w + 12;
    }
    for (int i = 0; i < 5; ++i) {
        lv_obj_t *s = ui_button(options, right - (5 - i) * 56 - (4 - i) * 12, chips_y, 56, 56, bg, 0,
                                LV_RADIUS_CIRCLE);
        lv_obj_set_style_border_width(s, 3, 0);
        lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_STATE_PRESSED);
        ui_box(s, 6, 6, 38, 38, colors[i].c, LV_RADIUS_CIRCLE);
        lv_obj_set_user_data(s, (void *)(intptr_t)i);
        lv_obj_add_event_cb(s, pick, LV_EVENT_CLICKED, &color_idx);
        swatches[i] = s;
    }
    int rx = left;
    lv_obj_t *rl = ui_label(options, &font_inter_16, muted, 0, "Repeat");
    lv_obj_set_pos(rl, rx, row_y + (60 - font_inter_16.line_height) / 2);
    lv_obj_t *seg1 = segment(options, rx + 82, repeat_names, repeat_btn, &repeat_idx);
    int ax = rx + 82 + lv_obj_get_style_width(seg1, 0) + 36;
    lv_obj_t *al = ui_label(options, &font_inter_16, muted, 0, "Alert");
    lv_obj_set_pos(al, ax, row_y + (60 - font_inter_16.line_height) / 2);
    segment(options, ax + 64, alert_names, alert_btn, &alert_idx);

    // Cancel / Add
    add_btn = ui_button(scr, right - 200, row_y, 200, 60, 0xFFFFFF, 0, 14);
    lv_obj_set_style_bg_opa(add_btn, 200, LV_STATE_PRESSED);
    add_lbl = ui_label(add_btn, &font_inter_semibold_18, bg, 0, "");
    lv_obj_center(add_lbl);
    lv_obj_add_event_cb(add_btn, finish, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    int cw = ui_font_text_width(&font_inter_18, 0, "Cancel") + 60;
    cancel_btn = ui_button(scr, right - 12 - cw - 200, row_y, cw, 60, bg, line, 14);
    lv_obj_center(ui_label(cancel_btn, &font_inter_18, 0xC9CCD3, 0, "Cancel"));
    lv_obj_add_event_cb(cancel_btn, finish, LV_EVENT_CLICKED, (void *)(intptr_t)0);

    build_keyboard();
    return scr;
}

void add_reminder_open(void)
{
    // Start at the next quarter hour, 45 minutes long, inside 6 AM .. midnight.
    int now = clock_minute();
    a = (now + 14) / 15 * 15;
    if (a < start_min) a = start_min;
    if (a > end_min - 45) a = end_min - 45;
    b = a + 45;
    label_idx = 0;
    custom[0] = 0;
    lv_label_set_text(chip_lbl[custom_chip], "Custom\xE2\x80\xA6");
    lv_obj_set_width(chips[custom_chip],
                     ui_font_text_width(&font_inter_18, 0, "Custom\xE2\x80\xA6") + 44);
    color_idx = 2;
    repeat_idx = 0;
    alert_idx = 1;
    deleting = false;
    lv_obj_add_flag(kb_panel, LV_OBJ_FLAG_HIDDEN);
    build_existing();
    show();
    lv_screen_load(scr);
}
