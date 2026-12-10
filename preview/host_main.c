// Preview harness: runs the Clockline UI against LVGL on a desktop computer,
// simulates touches and writes each screen as a raw RGB565 frame.
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- Fakes for the board ----------------------------------------------------
static int64_t fake_uptime;
static int64_t up(void) { return fake_uptime; }
static void brightness(int percent) { printf("  brightness -> %d%%\n", percent); }
bool storage_load(const char *key, void *buf, size_t size) { (void)key; (void)buf; (void)size; return false; }
void storage_save(const char *key, const void *buf, size_t size) { (void)buf; printf("  saved %s (%zu bytes)\n", key, size); }

// ---- Display and touch --------------------------------------------------------
static uint32_t ms;
static uint32_t tick_cb(void) { return ms; }
static uint16_t fb[1920 * 480];
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; ++y)
        memcpy(&fb[y * 1920 + a->x1], px + (y - a->y1) * w * 2, w * 2);
    lv_display_flush_ready(d);
}
static int touch_x, touch_y, touching;
static void read_cb(lv_indev_t *i, lv_indev_data_t *d)
{ (void)i; d->point.x = touch_x; d->point.y = touch_y; d->state = touching ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED; }
static void run(int n) { for (int i = 0; i < n; ++i) { ms += 300; lv_timer_handler(); } }
static void step_ms(int t) { for (int k = 0; k < t; k += 30) { ms += 30; lv_timer_handler(); } }
static void press(int x, int y, int hold_ms) { touch_x = x; touch_y = y; touching = 1; step_ms(hold_ms); touching = 0; run(2); }
static void drag(int x0, int x1, int y) { touch_x = x0; touch_y = y; touching = 1; step_ms(60);
    for (int k = 1; k <= 10; ++k) { touch_x = x0 + (x1 - x0) * k / 10; step_ms(30); } touching = 0; run(2); }
static void dump(const char *name)
{
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(NULL);
    char path[64]; snprintf(path, sizeof path, "out_%s.raw", name);
    FILE *f = fopen(path, "wb"); fwrite(fb, 2, 1920 * 480, f); fclose(f);
    printf("wrote %s\n", path);
}

// Find a label by its text (on the active screen or the top layer) and tap it.
static lv_obj_t *find(lv_obj_t *o, const char *text)
{
    if (lv_obj_check_type(o, &lv_label_class) && !strcmp(lv_label_get_text(o), text) &&
        !lv_obj_has_flag_any(o, LV_OBJ_FLAG_HIDDEN)) return o;
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return NULL;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) {
        lv_obj_t *r = find(lv_obj_get_child(o, i), text);
        if (r) return r;
    }
    return NULL;
}
static void tap(const char *text)
{
    lv_obj_t *o = find(lv_layer_top(), text);
    if (!o) o = find(lv_screen_active(), text);
    if (!o) { printf("!! no '%s' on screen\n", text); return; }
    lv_area_t a; lv_obj_get_coords(o, &a);
    press((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, 90);
}
static void set_clock(int minute) { fake_uptime += ((minute - clock_minute()) % 1440 + 1440) % 1440 * 60 - clock_second(); run(3); }

int main(int argc, char **argv)
{
    int minute = argc > 1 ? atoi(argv[1]) : 14 * 60 + 45;
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(1920, 480);
    static uint8_t buf[1920 * 480 * 2];
    lv_display_set_buffers(d, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(d, flush);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, read_cb);

    ui_start(up, brightness);
    run(3);
    dump("01_set_time_boot");

    // Set the time by dragging the track, pick Saturday, save.
    int area_x = 64 + 470 + 72, area_w = 1856 - area_x;
    press(area_x + minute * area_w / 1440, 176, 90);
    tap("Sat");
    dump("02_set_time");
    tap("Save");
    run(3);
    const char *names[] = { "03_spectrum", "04_walnut", "05_glow", "06_daylight", "07_week" };
    for (int i = 0; i < 5; ++i) { dump(names[i]); press(900, 450, 90); run(2); }

    // Hold for the menu, then add a reminder from 5:00 to 6:00 PM.
    press(900, 450, 1000);
    dump("08_menu");
    tap("Add reminder");
    dump("09_add_reminder");
    drag(64 + (17 * 60 - 360) * 1792 / 1080, 64 + (18 * 60 - 360) * 1792 / 1080, 172);
    tap("Workout");
    tap("Daily");
    dump("10_add_reminder_edit");
    tap("Custom\xE2\x80\xA6");
    dump("11_keyboard");
    // Type a name and press the keyboard's OK key.
    {
        lv_obj_t *scr = lv_screen_active(), *ta = NULL, *kb = NULL;
        for (uint32_t i = 0; i < lv_obj_get_child_count(scr); ++i) {
            lv_obj_t *p = lv_obj_get_child(scr, i);
            for (uint32_t j = 0; j < lv_obj_get_child_count(p); ++j) {
                lv_obj_t *c = lv_obj_get_child(p, j);
                if (lv_obj_check_type(c, &lv_textarea_class)) ta = c;
                if (lv_obj_check_type(c, &lv_keyboard_class)) kb = c;
            }
        }
        lv_textarea_set_text(ta, "Water the plants");
        run(1);
        dump("11b_keyboard_typed");
        lv_obj_send_event(kb, LV_EVENT_READY, NULL);
        run(2);
    }
    tap("Add to day");
    run(3);
    dump("12_spectrum_with_reminder");

    // Re-open Add reminder and tap the saved one to delete it.
    press(900, 450, 1000);
    tap("Add reminder");
    press(64 + (17 * 60 + 30 - 360) * 1792 / 1080, 172, 90);
    dump("13_delete_reminder");
    tap("Cancel");

    // Alarm editor
    press(900, 450, 1000);
    tap("Alarm");
    dump("14_alarm");
    tap("Cancel");

    // Alert banner: 10 minutes before School pickup (Saturday has none; use Lunch-free check)
    set_clock(15 * 60 + 5);
    run(3);
    dump("15_after_time_jump");

    // Night
    set_clock(23 * 60 + 40);
    run(3);
    dump("16_nightstand");
    press(900, 450, 90);
    set_clock(6 * 60 + 30);
    run(3);
    dump("17_alarm_morning");
    set_clock(7 * 60 + 5);
    run(3);
    dump("18_day_again");
    // Next day (Monday) at 3:05 PM: 10 minutes before School pickup.
    fake_uptime += 86400;
    set_clock(15 * 60 + 5);
    run(3);
    dump("19_alert_banner");
    printf("done minute=%d weekday=%d\n", clock_minute(), clock_weekday());
    return 0;
}
