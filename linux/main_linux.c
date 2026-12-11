// Lineal Time on Linux (Raspberry Pi OS Lite): LVGL draws straight to the
// framebuffer and reads the touchscreen through evdev, with no desktop.
//
//   linealtime [--fb /dev/fb0] [--touch /dev/input/eventN] [--rotate 90|270|0]
//             [--touch-swap] [--touch-flip-x] [--touch-flip-y]
#include "ui.h"
#include <dirent.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;
static int tty_fd = -1;
static char backlight_path[256];
static int backlight_max;

static void on_signal(int sig)
{
    (void)sig;
    running = 0;
}

static uint32_t tick_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000);
}

static int64_t uptime_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec;
}

// ---- Backlight (/sys/class/backlight/<panel>/brightness) ---------------------
static void find_backlight(void)
{
    glob_t g;
    if (glob("/sys/class/backlight/*", 0, NULL, &g) != 0 || g.gl_pathc == 0) {
        fprintf(stderr, "linealtime: no backlight in /sys/class/backlight; brightness is fixed\n");
        return;
    }
    char max_path[300];
    snprintf(max_path, sizeof max_path, "%s/max_brightness", g.gl_pathv[0]);
    FILE *f = fopen(max_path, "r");
    if (f && fscanf(f, "%d", &backlight_max) == 1 && backlight_max > 0)
        snprintf(backlight_path, sizeof backlight_path, "%s/brightness", g.gl_pathv[0]);
    if (f) fclose(f);
    globfree(&g);
}

static void set_brightness(int percent)
{
    if (!backlight_path[0]) return;
    FILE *f = fopen(backlight_path, "w");
    if (!f) return;
    int v = backlight_max * percent / 100;
    if (percent > 0 && v < 1) v = 1;
    fprintf(f, "%d\n", v);
    fclose(f);
}

// ---- Console: stop the text console drawing over us ---------------------------
static void console_graphics(bool on)
{
    if (on) {
        tty_fd = open("/dev/tty1", O_RDWR);
        if (tty_fd < 0) tty_fd = open("/dev/tty0", O_RDWR);
        if (tty_fd >= 0) ioctl(tty_fd, KDSETMODE, KD_GRAPHICS);
    } else if (tty_fd >= 0) {
        ioctl(tty_fd, KDSETMODE, KD_TEXT);
        close(tty_fd);
        tty_fd = -1;
    }
}

// ---- Touchscreen discovery ---------------------------------------------------
static bool has_abs_xy(int fd)
{
    unsigned long bits[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = { 0 };
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof bits), bits) < 0) return false;
    const int per = 8 * sizeof(long);
    bool x = bits[ABS_X / per] & (1UL << (ABS_X % per));
    bool y = bits[ABS_Y / per] & (1UL << (ABS_Y % per));
    return x && y;
}

static bool find_touch(char *out, size_t size)
{
    for (int i = 0; i < 32; ++i) {
        char path[64];
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        bool ok = has_abs_xy(fd);
        char name[128] = "";
        ioctl(fd, EVIOCGNAME(sizeof name), name);
        close(fd);
        if (ok) {
            snprintf(out, size, "%s", path);
            fprintf(stderr, "linealtime: touchscreen %s (%s)\n", path, name);
            return true;
        }
    }
    return false;
}

static bool abs_range(const char *path, int code, int *min, int *max)
{
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return false;
    struct input_absinfo a;
    bool ok = ioctl(fd, EVIOCGABS(code), &a) == 0;
    close(fd);
    if (ok) {
        *min = a.minimum;
        *max = a.maximum;
    }
    return ok;
}

static void usage(void)
{
    fprintf(stderr, "usage: linealtime [--fb /dev/fb0] [--touch /dev/input/eventN] [--rotate 90|270|0]\n"
                    "                 [--touch-swap] [--touch-flip-x] [--touch-flip-y]\n");
}

int main(int argc, char **argv)
{
    const char *fb = "/dev/fb0";
    char touch[64] = "";
    int rotate = 90;
    bool swap = false, flip_x = false, flip_y = false;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--fb") && i + 1 < argc) fb = argv[++i];
        else if (!strcmp(argv[i], "--touch") && i + 1 < argc) snprintf(touch, sizeof touch, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--rotate") && i + 1 < argc) rotate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--touch-swap")) swap = true;
        else if (!strcmp(argv[i], "--touch-flip-x")) flip_x = true;
        else if (!strcmp(argv[i], "--touch-flip-y")) flip_y = true;
        else {
            usage();
            return 2;
        }
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    lv_init();
    lv_tick_set_cb(tick_ms);

    if (access(fb, R_OK | W_OK) != 0) {
        fprintf(stderr, "linealtime: can't open %s (is the DSI panel set up in config.txt, "
                        "and is linealtime running as root?)\n", fb);
        return 1;
    }
    lv_display_t *disp = lv_linux_fbdev_create();
    if (!disp) {
        fprintf(stderr, "linealtime: can't create the display\n");
        return 1;
    }
    lv_linux_fbdev_set_file(disp, fb);
    lv_display_set_rotation(disp, rotate == 270 ? LV_DISPLAY_ROTATION_270
                                 : rotate == 0  ? LV_DISPLAY_ROTATION_0
                                                : LV_DISPLAY_ROTATION_90);
    fprintf(stderr, "linealtime: %s is %dx%d after rotation\n", fb,
            (int)lv_display_get_horizontal_resolution(disp), (int)lv_display_get_vertical_resolution(disp));

    if (touch[0] || find_touch(touch, sizeof touch)) {
        lv_indev_t *in = lv_evdev_create(LV_INDEV_TYPE_POINTER, touch);
        if (in) {
            lv_evdev_set_swap_axes(in, swap);
            if (swap || flip_x || flip_y) {  // LVGL reads the ranges unswapped
                int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
                abs_range(touch, swap ? ABS_Y : ABS_X, &x0, &x1);
                abs_range(touch, swap ? ABS_X : ABS_Y, &y0, &y1);
                lv_evdev_set_calibration(in, flip_x ? x1 : x0, flip_y ? y1 : y0,
                                         flip_x ? x0 : x1, flip_y ? y0 : y1);
            }
        } else {
            fprintf(stderr, "linealtime: can't open %s\n", touch);
        }
    } else {
        fprintf(stderr, "linealtime: no touchscreen found; running display-only\n");
    }

    find_backlight();
    console_graphics(true);

    ui_start(uptime_seconds, set_brightness);

    while (running) {
        uint32_t idle = lv_timer_handler();
        if (idle > 33) idle = 33;
        usleep(idle * 1000);
    }

    console_graphics(false);
    set_brightness(100);
    return 0;
}
