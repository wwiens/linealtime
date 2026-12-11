// Screen manager. Swipe left/right (or tap) to switch faces, swipe up for the
// settings panel, swipe down for Set time, press and hold for the focus timer. At night the Nightstand face takes
// over; tapping it steps the brightness, and swiping sideways shows the day
// faces until they go a minute untouched.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { max_faces = 14 };
static int face_count = 11;  // and any private faces, when they're built in
static face_t faces[max_faces], night;
static int active;
static int last_minute = -1, last_version = -1;
static bool force;
static lv_obj_t *settings_scr;
static bool manual_from_setup;  // Set Time was opened from Wi-Fi setup
static bool back_to_settings;  // a screen opened from settings returns there
// At night a sideways swipe on the Nightstand shows the day faces ("peeking")
// until the screen goes untouched for idle_ms or the alarm goes off.
static bool night_peek;
enum { idle_ms = 60000 };  // settings, and day faces at night, give up after this
static lv_obj_t *banner, *banner_dot, *banner_text;
static lv_timer_t *banner_timer;
// While the focus timer runs, a pill at the top of the faces says how long is left.
static lv_obj_t *pill, *pill_dot, *pill_text;
static void (*brightness)(int percent);
static bool boot_picker;  // the untouched first-boot time picker is showing
static int current_brightness = -1, alerted_stamp = -1, alarm_stamp = -1;
// Sliding between faces: see slide_esp.c.
static bool dragging, swallow_click, slide_from_night, sliding_in;
static lv_point_t press_at;
static int drag_x;
static int cached_active = -1, cached_minute = -1, cached_version = -1;
static lv_timer_t *settle_timer;
// Why the last drag didn't become a slide, for the log: 1 diagonal, 2 couldn't start.
static int last_decline;

static void set_brightness(int percent)
{
    if (percent == current_brightness) return;
    current_brightness = percent;
    if (brightness) brightness(percent);
}

static bool showing_face(void)
{
    lv_obj_t *s = lv_screen_active();
    if (s == night.screen) return true;
    for (int i = 0; i < face_count; ++i)
        if (s == faces[i].screen) return true;
    return false;
}

// Whether the Nightstand should be showing at this minute.
static bool nightstand_due(int minute)
{
    return is_night(minute) && !night_peek;
}

static void go_home(void)
{
    if (!sliding_in) slide_forget();  // settings or the face may have changed
    bool at_night = clock_is_set() && nightstand_due(clock_minute());
    lv_screen_load(at_night ? night.screen : faces[active].screen);
    set_brightness(at_night ? night_percent(night_level) : 100);
    force = true;
}

// ---- Alerts ---------------------------------------------------------------------
static void hide_banner(lv_timer_t *t)
{
    (void)t;
    lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
}

static void banner_tapped(lv_event_t *e)
{
    (void)e;
    hide_banner(NULL);
}

static void show_banner(const char *text, uint32_t color)
{
    lv_label_set_text(banner_text, text);
    lv_obj_set_style_bg_color(banner_dot, lv_color_hex(color), 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(color), 0);
    int w = 76 + ui_text_width(banner_text, text);
    lv_obj_set_width(banner, w);
    lv_obj_set_x(banner, (ui_width - w) / 2);
    lv_obj_remove_flag(banner, LV_OBJ_FLAG_HIDDEN);
    lv_timer_reset(banner_timer);
    lv_timer_resume(banner_timer);
}

static void check_alerts(int day, int minute)
{
    int stamp = day * 1440 + minute;
    if (stamp == alerted_stamp) return;
    const day_event_t *ev[max_day_events];
    // Tomorrow too: an event just after midnight alerts before it.
    for (int d = 0; d < 2; ++d) {
        int n = events_on((day + d) % 7, ev, max_day_events);
        for (int i = 0; i < n; ++i) {
            int at = ev[i]->start - (ev[i]->alert == alert_10_min ? 10 : 0) + d * 1440;
            if (ev[i]->alert == alert_none || at != minute) continue;
            char buf[64];
            snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", ev[i]->title,
                     ev[i]->alert == alert_10_min ? "in 10 minutes" : "now");
            show_banner(buf, ev[i]->color);
            if (lv_screen_active() == night.screen) set_brightness(100);
            alerted_stamp = stamp;
            return;
        }
    }
    alerted_stamp = stamp;
}

// ---- Focus timer -------------------------------------------------------------------
static void open_focus(void)
{
    back_to_settings = false;
    focus_screen_open();
}

static void pill_tapped(lv_event_t *e)
{
    (void)e;
    if (!ui_swipe_taken()) open_focus();
}

// A round or break just began, or the set is done: say so, and wake the Nightstand.
static void focus_changed(int what)
{
    focus_status_t s;
    focus_get(&s);
    char buf[64];
    if (what == focus_done) snprintf(buf, sizeof buf, "Focus set done");
    else if (what == focus_work) snprintf(buf, sizeof buf, "Focus \xC2\xB7 round %d of %d", s.round, focus_rounds);
    else snprintf(buf, sizeof buf, "%s \xC2\xB7 %d min", focus_phase_name(what), s.total_s / 60);
    show_banner(buf, what == focus_work ? focus_color : focus_break_color);
    if (lv_screen_active() == night.screen) set_brightness(100);
}

static void update_pill(void)
{
    focus_status_t s;
    focus_get(&s);
    bool show = s.state != focus_off && showing_face() && lv_obj_has_flag(banner, LV_OBJ_FLAG_HIDDEN);
    if (!show) {
        lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    char buf[48], left[24];
    snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", s.state == focus_paused ? "Paused" : focus_phase_name(s.phase),
             focus_left_text(s.left_s, left, sizeof left));
    if (strcmp(buf, lv_label_get_text(pill_text))) {
        lv_label_set_text(pill_text, buf);
        lv_obj_set_width(pill, 62 + ui_text_width(pill_text, buf));
    }
    // Centred, unless the face has something there (Walnut's pin): then beside it.
    int w = lv_obj_get_width(pill), x = (ui_width - w) / 2;
    face_t *f = lv_screen_active() == night.screen ? &night : &faces[active];
    int busy = f->top_busy_x ? f->top_busy_x() : -1;
    if (busy >= 0 && busy > x - 60 && busy < x + w + 60) x = busy < ui_width / 2 ? busy + 60 : busy - 60 - w;
    lv_obj_set_x(pill, x);
    uint32_t c = s.state == focus_paused ? 0x8E929C : s.phase == focus_work ? focus_color : focus_break_color;
    lv_obj_set_style_border_color(pill, lv_color_hex(c), 0);
    lv_obj_set_style_bg_color(pill_dot, lv_color_hex(c), 0);
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_HIDDEN);
}

static void build_pill(void)
{
    pill = ui_box(lv_layer_top(), 0, 14, 300, 44, 0x1D1F25, 22);
    lv_obj_set_style_border_width(pill, 2, 0);
    lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pill, pill_tapped, LV_EVENT_CLICKED, NULL);
    pill_dot = ui_box(pill, 20, (40 - 10) / 2, 10, 10, focus_color, LV_RADIUS_CIRCLE);
    pill_text = ui_label(pill, &font_inter_18, 0xF2F3F5, 0, "");
    lv_obj_set_pos(pill_text, 40, (40 - font_inter_18.line_height) / 2);
    lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
}

// ---- Main loop ------------------------------------------------------------------
static void keep_neighbours_ready(void);

static void tick(lv_timer_t *timer)
{
    (void)timer;
    // A new version is arriving: screen off until it fails (on success the clock restarts).
    static int lit = -1;  // brightness to go back to while dark
    if (update_wants_dark() != (lit >= 0)) {
        if (lit < 0) {
            lit = current_brightness < 0 ? 100 : current_brightness;
            set_brightness(0);
        } else {
            set_brightness(lit);
            lit = -1;
        }
        update_is_dark(lit >= 0);
    }
    // Nothing may redraw mid-slide: the panel is showing the slide, not the screen.
    if (dragging || slide_busy()) return;
    wifi_setup_tick();
    if (!clock_is_set()) return;
    if (boot_picker) {  // network time arrived while the boot picker was up
        boot_picker = false;
        go_home();
    }
    int minute, day;
    clock_now(&minute, &day);
    events_tick(day, minute);
    cal_poll();
    cal_screen_tick();
    update_tick();
    update_screen_tick();
    check_alerts(day, minute);
    int focus_now = focus_tick();
    if (focus_now != focus_no_change) focus_changed(focus_now);
    focus_screen_tick();
    world_screen_tick();

    if (settings_screen_showing()) {
        if (lv_display_get_inactive_time(NULL) > idle_ms) {
            back_to_settings = false;
            go_home();
        } else {
            settings_screen_update();
        }
    }

    if (night_peek && (!is_night(minute) || (showing_face() &&
                                            lv_display_get_inactive_time(NULL) > idle_ms)))
        night_peek = false;  // morning came, or nobody is looking

    bool at_night = is_night(minute);
    if (showing_face()) {
        // Visual alarm: back to the Nightstand at full brightness.
        int stamp = day * 1440 + minute;
        bool alarm_now = at_night && alarm_on && minute == alarm_minute && alarm_stamp != stamp;
        if (alarm_now) night_peek = false;
        lv_obj_t *want = nightstand_due(minute) ? night.screen : faces[active].screen;
        if (lv_screen_active() != want) go_home();
        if (alarm_now) {
            alarm_stamp = stamp;
            set_brightness(100);
        }
    }
    // An alarm that isn't waking the Nightstand (daytime, or another screen is
    // open) shows as a banner instead.
    if (alarm_on && minute == alarm_minute && alarm_stamp != day * 1440 + minute) {
        alarm_stamp = day * 1440 + minute;
        char t[16], buf[48];
        snprintf(buf, sizeof buf, "Alarm \xC2\xB7 %s", clock_format_full(minute, t, sizeof t));
        show_banner(buf, 0xFFB15C);
        if (at_night) set_brightness(100);
    }

    face_t *f = nightstand_due(minute) ? &night : &faces[active];
    if (lv_screen_active() != f->screen) return;
    bool changed = force || minute != last_minute || events_version != last_version;
    force = false;
    last_minute = minute;
    last_version = events_version;
    f->update(minute, clock_second(), changed);
    keep_neighbours_ready();
}

// The pill follows the faces even when tick() returns early (mid-slide it stays put).
static void tick_all(lv_timer_t *timer)
{
    tick(timer);
    update_pill();
}

static void tapped(lv_event_t *e)
{
    (void)e;
    if (swallow_click) return;
    active = (active + 1) % face_count;
    go_home();
    tick(NULL);
}

static void held(lv_event_t *e)
{
    (void)e;
    if (swallow_click || dragging) return;
    open_focus();
}

static void night_tapped(lv_event_t *e)
{
    (void)e;
    if (swallow_click) return;
    night_level = (night_level + 1) % night_level_count;
    settings_save();
    set_brightness(night_percent(night_level));
}

// ---- Swipes and the settings panel ------------------------------------------------
// Left/right: next/previous face. Up: settings. Down: Set time (the Pi has no
// manual time, so down opens settings there too).

// fresh: from a face, so the main page; else back to the page that was open.
static void open_settings(bool fresh)
{
    back_to_settings = false;
    settings_screen_open(fresh);
}

static void open_from_face(bool down);

static void swiped(lv_event_t *e)
{
    if (dragging || swallow_click) return;  // already sliding under the finger
    lv_indev_t *in = lv_indev_active();
    lv_dir_t dir = lv_indev_get_gesture_dir(in);
    if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
        // A slide is still landing: let it finish rather than jump.
        if (slide_busy()) {
            slide_log("swipe ignored: the last slide is still landing", 0);
            lv_indev_wait_release(in);
            return;
        }
        if (slide_available()) slide_log("swipe switched instantly: no slide started", last_decline);
    }
    lv_indev_wait_release(in);  // the swipe is not also a tap
    if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
        // On the Nightstand this shows the day faces for a while.
        if (lv_event_get_current_target_obj(e) == night.screen) night_peek = true;
        active = (active + (dir == LV_DIR_LEFT ? 1 : face_count - 1)) % face_count;
        go_home();
        tick(NULL);
    } else {
        open_from_face(dir == LV_DIR_BOTTOM);
    }
}

static void open_from_face(bool down)
{
    if (down && clock_manual) {
        back_to_settings = false;
        int sec, day;
        // With network time, setting it by hand would be undone at once.
        if (net_time_now(&sec, &day)) wifi_setup_open(setup_networks);
        else set_time_open(true);
    } else {
        open_settings(true);
    }
}

// ---- Sliding between faces ---------------------------------------------------------
// A sideways drag on a face slides the next or previous face in under the
// finger, and on release it carries on or springs back. The board draws the
// neighbouring faces ahead of time while nobody is touching the screen.
enum { slop = 14, idle_before_drawing_ms = 600 };
static struct { uint32_t t; int x; } samples[6];
static int sample_count;

int ui_face_count(void) { return face_count; }

static int wrap(int i) { return (i + face_count) % face_count; }

void ui_show_face(int i)
{
    night_peek = true;  // a day face, even at night
    active = wrap(i);
    go_home();
    tick(NULL);
}

static face_t *neighbour(int side)
{
    return &faces[wrap(active + (side == slide_next ? 1 : -1))];
}

static void draw_neighbour(int side)
{
    face_t *f = neighbour(side);
    uint32_t t0 = lv_tick_get();
    f->update(clock_minute(), clock_second(), true);
    slide_prepare(side, f->screen);
    static const char *names[] = { "Spectrum", "Walnut", "Glow", "Daylight", "Split-flap", "Sun arc", "Words",
                                   "Moon", "Tape", "World bands", "World departures" };
    char what[48];
    int i = (int)(f - faces);
    snprintf(what, sizeof what, "%s drawn off screen in", i < (int)(sizeof names / sizeof *names) ? names[i] : "Private face");
    slide_log(what, (int)lv_tick_elaps(t0));
}

static void keep_neighbours_ready(void)
{
    if (!slide_available() || !showing_face()) return;
    int minute = clock_minute();
    if (cached_active != active || cached_version != events_version || cached_minute != minute) {
        slide_forget();
        cached_active = active;
        cached_version = events_version;
        cached_minute = minute;
    }
    if (lv_display_get_inactive_time(NULL) < idle_before_drawing_ms) return;
    // One a tick, so the clock never stops answering for long.
    if (!slide_has(slide_next)) draw_neighbour(slide_next);
    else if (!slide_has(slide_prev)) draw_neighbour(slide_prev);
}

static int redraws_mid_slide;

static void count_redraws(lv_event_t *e)
{
    (void)e;
    if (dragging || slide_busy()) redraws_mid_slide++;
}

// The finger's speed over roughly its last 100 ms, in pixels a second.
static float release_speed(void)
{
    uint32_t now = lv_tick_get();
    if (sample_count < 2 || now - samples[(sample_count - 1) % 6].t > 80) return 0;  // it had stopped
    int last = (sample_count - 1) % 6, first = -1;
    for (int k = 1; k < 6 && k < sample_count; ++k) {
        int i = (sample_count - 1 - k) % 6;
        if (now - samples[i].t > 150) break;
        first = i;
    }
    // Readings bunched together (the clock was busy) say nothing about speed.
    if (first < 0 || samples[last].t - samples[first].t < 30) return 0;
    float v = (samples[last].x - samples[first].x) * 1000.0f / (samples[last].t - samples[first].t);
    return v > 6000 ? 6000 : v < -6000 ? -6000 : v;
}

static void land(int r, bool draw_ahead);
static void open_from_face(bool down);
static void settings_action(int action);

static lv_indev_t *touch;
static lv_timer_t *follow_timer;
static bool vertical;            // the slide under way goes up or down
static lv_obj_t *slide_origin;   // the screen an up/down slide started from
static bool no_slide_this_press;

bool ui_swipe_taken(void) { return dragging || swallow_click; }

static bool slidable(void) { return showing_face() || lv_screen_active() == settings_scr; }

static void pause_redraws(bool pause)
{
    lv_timer_t *t = lv_display_get_refr_timer(lv_display_get_default());
    if (!t) return;
    if (pause) lv_timer_pause(t);
    else lv_timer_resume(t);
}

static void touch_pressed(lv_event_t *e)
{
    (void)e;
    if (dragging) return;  // the screen changed under the finger mid-slide
    swallow_click = no_slide_this_press = false;
    last_decline = 0;
    lv_indev_get_point(touch, &press_at);
    if (!slide_available()) return;
    if (slide_busy()) {
        // Caught while still landing: put it in place and carry on from there,
        // like flicking through pages. The face beyond is drawn only if the
        // finger heads that way.
        slide_log("caught a slide while it was landing", 0);
        bool was_vertical = vertical;
        slide_finish_now();
        int r = slide_result();
        if (r != slide_moving) {
            land(r, false);
            if (was_vertical) no_slide_this_press = true;
            else if (r != slide_back) slide_adopt(r == slide_to_next ? slide_next : slide_prev);
            else slide_touch();
        }
        lv_indev_get_point(touch, &press_at);  // the finger may have moved meanwhile
    } else if (slidable()) {
        slide_touch();
    } else {
        return;
    }
    lv_timer_set_period(lv_indev_get_read_timer(touch), 10);  // follow closely
    lv_timer_resume(follow_timer);
}

static bool start_sideways(int dx)
{
    if (!showing_face()) return false;
    int side = dx < 0 ? slide_next : slide_prev;
    if (!slide_has(side)) {
        draw_neighbour(side);
        // The finger moved on while that was drawn: start from where it is now.
        lv_point_t p;
        lv_indev_get_point(touch, &p);
        press_at.x = p.x - (dx > 0 ? slop : -slop);
    }
    if (!slide_drag(0)) {
        last_decline = 2;
        return false;
    }
    vertical = false;
    slide_from_night = lv_screen_active() == night.screen;
    pause_redraws(true);
    return true;
}

// Up on a face opens Settings, down Set time (or Wi-Fi); down on Settings
// closes it. The screen is opened as a swipe would, then slid in.
static bool start_vertical(int dy)
{
    if (!slide_vertical_available()) return false;
    lv_obj_t *from = lv_screen_active();
    bool down = dy > 0;
    if (from == settings_scr && !down) return false;
    pause_redraws(true);
    swallow_click = true;  // the screen changes now even if the slide can't start
    if (from == settings_scr) settings_action(settings_close);
    else open_from_face(down);
    lv_obj_t *to = lv_screen_active();
    if (to == from || !slide_vstart(down ? 1 : -1, to)) {
        last_decline = 2;
        pause_redraws(false);
        return false;
    }
    vertical = true;
    slide_origin = from;
    // Drawing the new screen took a moment: start from where the finger is now.
    lv_point_t p;
    lv_indev_get_point(touch, &p);
    press_at.y = p.y - (down ? slop : -slop);
    return true;
}

static void let_go(void)
{
    lv_timer_pause(follow_timer);
    lv_timer_set_period(lv_indev_get_read_timer(touch), LV_DEF_REFR_PERIOD);
    if (!dragging) return;
    dragging = false;
    float speed = release_speed();
    slide_log("let go at speed (px/s)", (int)speed);
    slide_release(drag_x, speed);
    lv_timer_resume(settle_timer);
}

static void follow(lv_timer_t *t)
{
    (void)t;
    if (lv_indev_get_state(touch) != LV_INDEV_STATE_PRESSED) {
        let_go();
        return;
    }
    if (no_slide_this_press || (slide_busy() && !dragging)) return;
    lv_point_t p;
    lv_indev_get_point(touch, &p);
    int dx = p.x - press_at.x, dy = p.y - press_at.y;
    if (!dragging) {
        if (abs(dx) < slop && abs(dy) < slop) return;
        bool started = slidable() && (abs(dx) > abs(dy) ? start_sideways(dx) : start_vertical(dy));
        if (!started) {
            no_slide_this_press = true;  // a swipe now switches instantly
            return;
        }
        dragging = swallow_click = true;
        sample_count = 0;
        lv_indev_get_point(touch, &p);
        dx = p.x - press_at.x;
        dy = p.y - press_at.y;
    }
    int d = vertical ? dy : dx;
    drag_x = d - (d > 0 ? slop : d < 0 ? -slop : 0);
    slide_drag(drag_x);
    samples[sample_count % 6].t = lv_tick_get();
    samples[sample_count % 6].x = drag_x;
    ++sample_count;
}

static void touch_released(lv_event_t *e)
{
    (void)e;
    let_go();
}

// A drag is not also a tap on whatever it started on.
static void touch_click(lv_event_t *e)
{
    (void)e;
    if (swallow_click) lv_indev_stop_processing(touch);
}

// Bring the screen showing up to date, ready to draw it for real.
static void update_showing(void)
{
    if (!showing_face()) return;
    face_t *f = lv_screen_active() == night.screen ? &night : &faces[active];
    f->update(clock_minute(), clock_second(), true);
}

// Draw the screen the slide landed on for real and hand the panel back to it.
// draw_ahead: also draw the face beyond, ready for another swipe the same way.
static void land(int r, bool draw_ahead)
{
    lv_timer_pause(settle_timer);
    if (redraws_mid_slide) slide_log("screen redraws during the slide:", redraws_mid_slide);
    redraws_mid_slide = 0;
    if (vertical) {
        vertical = false;
        if (r == slide_back) {  // put back the screen it started from
            if (slide_origin == settings_scr) open_settings(false);
            else go_home();
        }
        update_showing();
        lv_obj_invalidate(lv_screen_active());
        pause_redraws(false);
        uint32_t t0 = lv_tick_get();
        lv_refr_now(NULL);
        slide_log("drew the new screen under the slide in", (int)lv_tick_elaps(t0));
        slide_end();
        cached_active = -1;  // the faces either side are drawn again when idle
        return;
    }
    pause_redraws(false);
    if (r == slide_back) {
        slide_end();
        return;
    }
    bool next = r == slide_to_next;
    if (slide_from_night) night_peek = true;
    active = wrap(active + (next ? 1 : -1));
    sliding_in = true;
    go_home();
    sliding_in = false;
    faces[active].update(clock_minute(), clock_second(), true);
    lv_obj_invalidate(lv_screen_active());
    uint32_t t0 = lv_tick_get();
    lv_refr_now(NULL);
    slide_log("drew the new face under the slide in", (int)lv_tick_elaps(t0));
    slide_end();
    // The face that was showing is now the neighbour behind; the one ahead is drawn later.
    slide_forget();
    slide_keep_current_as(next ? slide_prev : slide_next);
    cached_active = active;
    cached_minute = clock_minute();
    cached_version = events_version;
    if (draw_ahead) draw_neighbour(next ? slide_next : slide_prev);
}

// Once the slide comes to rest, land it. The finger has only just lifted,
// so the face beyond is drawn now too.
static void settle_check(lv_timer_t *t)
{
    (void)t;
    int r = slide_result();
    if (r != slide_moving) land(r, true);
}

static void settings_action(int action)
{
    back_to_settings = action != settings_close;
    if (action == settings_set_time) set_time_open(true);
    else if (action == settings_alarm) alarm_open();
    else if (action == settings_reminders) add_reminder_open();
    else if (action == settings_wifi) wifi_setup_open(setup_networks);
    else if (action == settings_time_zone) wifi_setup_open(setup_time_zone);
    else if (action == settings_calendar) cal_screen_open();
    else if (action == settings_software) update_screen_open();
    else if (action == settings_focus) open_focus();
    else if (action == settings_world) world_screen_open();
    else {
        go_home();
        tick(NULL);
    }
}

static void build_banner(void)
{
    banner = ui_box(lv_layer_top(), 0, 24, 400, 64, 0x1D1F25, 32);
    lv_obj_set_style_border_width(banner, 2, 0);
    lv_obj_add_flag(banner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(banner, banner_tapped, LV_EVENT_CLICKED, NULL);
    banner_dot = ui_box(banner, 26, (60 - 14) / 2, 14, 14, 0xFFFFFF, LV_RADIUS_CIRCLE);
    banner_text = ui_label(banner, &font_inter_22, 0xF2F3F5, 0, "");
    lv_obj_set_pos(banner_text, 52, (60 - font_inter_22.line_height) / 2);
    lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
    banner_timer = lv_timer_create(hide_banner, 60000, NULL);
    lv_timer_pause(banner_timer);
}

static void screen_done(bool saved)
{
    (void)saved;
    if (manual_from_setup) {
        manual_from_setup = false;
        if (!clock_is_set()) {  // backed out of Set Time: back to Wi-Fi setup
            wifi_setup_open(net_has_saved() ? setup_reconnect : setup_welcome);
            return;
        }
    }
    boot_picker = false;
    if (back_to_settings) {
        open_settings(false);
        return;
    }
    go_home();
    tick(NULL);
}

// Wi-Fi setup finished (online) or was backed out of.
static void wifi_done(bool online)
{
    (void)online;
    int sec, day;  // copy network time now rather than wait for the next tick
    if (!clock_is_set() && net_time_now(&sec, &day)) clock_set_exact(sec, day);
    if (!clock_is_set()) {  // nothing to show without a time
        wifi_setup_open(setup_welcome);
        return;
    }
    boot_picker = false;
    if (back_to_settings) {
        open_settings(false);
        return;
    }
    go_home();
    tick(NULL);
}

static void calendar_done(void)
{
    screen_done(true);
}

// The Focus screen closes to the faces, wherever it was opened from.
static void focus_done_cb(void)
{
    back_to_settings = false;
    go_home();
    tick(NULL);
}

// "Set the time by hand" from Wi-Fi setup.
static void wifi_manual(void)
{
    manual_from_setup = true;
    boot_picker = !clock_is_set();  // network time may still arrive and close it
    set_time_open(true);
}

void ui_start(int64_t (*uptime_seconds)(void), void (*set_brightness_fn)(int percent))
{
    brightness = set_brightness_fn;
    clock_init(uptime_seconds);
    settings_load();
    tz_load();
    world_load();
    events_init();

    faces[0] = spectrum_create();
    faces[1] = walnut_create();
    faces[2] = glow_create();
    faces[3] = daylight_create();
    faces[4] = flap_create();
    faces[5] = sun_create();
    faces[6] = words_create();
    faces[7] = moon_create();
    faces[8] = tape_create();
    faces[9] = world_create();
    faces[10] = board_create();
#ifdef LINEALTIME_GIFT_FACE
    face_count += gift_faces(faces + face_count, max_faces - face_count);
#endif
    night = nightstand_create();
    for (int i = 0; i < face_count; ++i) {
        lv_obj_add_flag(faces[i].screen, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(faces[i].screen, tapped, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_add_event_cb(faces[i].screen, swiped, LV_EVENT_GESTURE, NULL);
        lv_obj_add_event_cb(faces[i].screen, held, LV_EVENT_LONG_PRESSED, NULL);
    }
    // Slides follow the touch itself, whatever it lands on.
    for (touch = lv_indev_get_next(NULL); touch && lv_indev_get_type(touch) != LV_INDEV_TYPE_POINTER;)
        touch = lv_indev_get_next(touch);
    if (touch) {
        lv_indev_add_event_cb(touch, touch_pressed, LV_EVENT_PRESSED, NULL);
        lv_indev_add_event_cb(touch, touch_released, LV_EVENT_RELEASED, NULL);
        lv_indev_add_event_cb(touch, touch_click, LV_EVENT_SHORT_CLICKED, NULL);
        lv_indev_add_event_cb(touch, touch_click, LV_EVENT_CLICKED, NULL);
        lv_indev_add_event_cb(touch, touch_click, LV_EVENT_LONG_PRESSED, NULL);
    }
    follow_timer = lv_timer_create(follow, 10, NULL);
    lv_timer_pause(follow_timer);
    settle_timer = lv_timer_create(settle_check, 16, NULL);
    lv_display_add_event_cb(lv_display_get_default(), count_redraws, LV_EVENT_REFR_START, NULL);
    lv_timer_pause(settle_timer);
    lv_obj_add_flag(night.screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(night.screen, night_tapped, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(night.screen, swiped, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(night.screen, held, LV_EVENT_LONG_PRESSED, NULL);

    set_time_create(screen_done);
    wifi_setup_create(wifi_done, wifi_manual);
    add_reminder_create(screen_done);
    cal_screen_create(calendar_done);
    update_screen_create(calendar_done);
    focus_screen_create(focus_done_cb);
    world_screen_create(calendar_done);
    settings_scr = settings_screen_create(settings_action);
    build_banner();
    build_pill();
    cal_start();
    update_start();

    active = 0;
    // A fresh boot on the ESP32 has no time yet: start in the picker.
    if (clock_manual && !clock_is_set()) {
        if (net_supported) {
            // First boot: walk through Wi-Fi. Later boots: wait for the saved network.
            wifi_setup_open(net_has_saved() ? setup_reconnect : setup_welcome);
        } else {
            set_time_open(false);
            boot_picker = true;
        }
    }
    else go_home();
    lv_timer_create(tick_all, 250, NULL);
    tick_all(NULL);
}
