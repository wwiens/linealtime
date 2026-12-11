// Face 11 · Lunar Phase: tonight's moon, drawn with its real phase, beside
// the time, how much of it is lit and the days to the next full and new moon.
#include "ui.h"
#include "fonts/fonts.h"
#include <math.h>
#include <stdio.h>

enum { bg = 0x07090D, ink = 0xEEF0F4, soft = 0x9AA3B2, dim = 0x5E6675 };
enum { moon_d = 380, moon_x = 110, moon_y = (480 - 380) / 2 };
static const double month = 29.530588853, pi = 3.14159265358979;

static lv_obj_t *scr, *moon_img, *name_l, *lit_l, *next_l, *time_l, *ampm_l, *day_l;
static lv_draw_buf_t *buf;
static int drawn_step = -1;

// Dark seas on the near side, roughly where they are (x, y, radius, depth),
// in units of the moon's radius.
static const float maria[][4] = {
    { -0.30f, -0.38f, 0.30f, 0.20f }, { -0.05f, -0.30f, 0.22f, 0.18f }, { 0.22f, -0.10f, 0.25f, 0.20f },
    { -0.45f, 0.05f, 0.35f, 0.16f },  { 0.35f, 0.22f, 0.18f, 0.14f },   { -0.12f, 0.22f, 0.20f, 0.12f },
    { 0.05f, 0.05f, 0.16f, 0.10f },   { -0.62f, -0.10f, 0.20f, 0.12f },
};

static float hash(int x, int y)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

// Draw the moon at an age (days since new). The sun lights it from the right
// while waxing and from the left while waning (mirrored south of the equator).
static void draw_moon(double age, bool south)
{
    double ph = 2 * pi * age / month;
    float lx = (float)sin(ph), lz = (float)-cos(ph);
    if (south) lx = -lx;
    uint8_t *px = buf->data;
    int stride = buf->header.stride;
    float r = moon_d / 2.0f - 1;
    for (int y = 0; y < moon_d; ++y) {
        uint32_t *row = (uint32_t *)(px + y * stride);
        for (int x = 0; x < moon_d; ++x) {
            float nx = (x + 0.5f - moon_d / 2.0f) / r, ny = (y + 0.5f - moon_d / 2.0f) / r;
            float d2 = nx * nx + ny * ny;
            if (d2 > 1.02f) {
                row[x] = 0;
                continue;
            }
            float dist = sqrtf(d2) * r;
            float alpha = r - dist + 0.5f;
            alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
            float nz = d2 < 1 ? sqrtf(1 - d2) : 0;
            float sx = south ? -nx : nx;  // the seas are where they are, whichever way up
            float albedo = 0.86f;
            for (unsigned m = 0; m < sizeof maria / sizeof maria[0]; ++m) {
                float dx = sx - maria[m][0], dy = ny - maria[m][1];
                float k = 1 - (dx * dx + dy * dy) / (maria[m][2] * maria[m][2]);
                if (k > 0) albedo -= maria[m][3] * k * k * (3 - 2 * k);  // soft-edged
            }
            albedo += 0.06f * (hash(x / 3, y / 3) - 0.5f);
            float light = nx * lx + nz * lz;  // the sun's angle on this point
            float lit = (light + 0.04f) / 0.10f;  // a soft edge to the shadow
            lit = lit < 0 ? 0 : lit > 1 ? 1 : lit;
            float limb = 0.72f + 0.28f * nz;
            float br = albedo * limb;
            float rr = 9 + (236 - 9) * br * lit, gg = 11 + (231 - 11) * br * lit, bb = 16 + (218 - 16) * br * lit;
            // The dark side keeps a faint earthshine.
            rr += (1 - lit) * 6 * albedo;
            gg += (1 - lit) * 8 * albedo;
            bb += (1 - lit) * 12 * albedo;
            row[x] = (uint32_t)(alpha * 255) << 24 | (uint32_t)rr << 16 | (uint32_t)gg << 8 | (uint32_t)bb;
        }
    }
    lv_image_cache_drop(buf);
    lv_obj_invalidate(moon_img);
}

static const char *phase_name(double age)
{
    if (age < 1.0 || age > 28.5) return "New moon";
    if (age < 6.4) return "Waxing crescent";
    if (age < 8.4) return "First quarter";
    if (age < 13.8) return "Waxing gibbous";
    if (age < 15.8) return "Full moon";
    if (age < 21.1) return "Waning gibbous";
    if (age < 23.1) return "Last quarter";
    return "Waning crescent";
}

static void days_text(char *out, size_t n, const char *what, double days)
{
    int d = (int)lround(days);
    if (d <= 0) snprintf(out, n, "%s tonight", what);
    else if (d == 1) snprintf(out, n, "%s tomorrow", what);
    else snprintf(out, n, "%s in %d days", what, d);
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;
    double age = 14.8;  // a full moon until the date is known
    bool known = sky_moon_age(&age);
    int step = (int)(age / month * 400) + (sky_southern() ? 1000 : 0);
    if (step != drawn_step) {
        draw_moon(age, sky_southern());
        drawn_step = step;
    }
    char buf1[64], buf2[64], t[16];
    if (known) {
        lv_label_set_text(name_l, phase_name(age));
        int lit = (int)lround(50 * (1 - cos(2 * pi * age / month)));
        snprintf(buf1, sizeof buf1, "%d%% lit \xC2\xB7 day %d of 29.5", lit, (int)age + 1);
        lv_label_set_text(lit_l, buf1);
        double to_full = fmod(month / 2 - age + month, month), to_new = month - age;
        if (to_full < to_new) {
            days_text(buf1, sizeof buf1, "Full moon", to_full);
            days_text(buf2, sizeof buf2, "new moon", to_new);
        } else {
            days_text(buf1, sizeof buf1, "New moon", to_new);
            days_text(buf2, sizeof buf2, "full moon", to_full);
        }
        char all[140];
        snprintf(all, sizeof all, "%s, then %s", buf1, buf2);
        lv_label_set_text(next_l, all);
    } else {
        lv_label_set_text(name_l, "The moon");
        lv_label_set_text(lit_l, "Its phase needs the date from network time");
        lv_label_set_text(next_l, "");
    }
    lv_label_set_text(time_l, clock_format(minute, t, sizeof t));
    const char *ap = clock_ampm(minute);
    lv_label_set_text(ampm_l, ap);
    int aw = *ap ? ui_text_width(ampm_l, ap) + 12 : 0;
    lv_obj_set_x(time_l, ui_width - 80 - aw - ui_text_width(time_l, t));
    lv_obj_set_x(ampm_l, ui_width - 80 - aw + 12);
    lv_label_set_text(day_l, weekday_long[clock_weekday()]);
    lv_obj_set_x(day_l, ui_width - 80 - ui_text_width(day_l, weekday_long[clock_weekday()]));
}

face_t moon_create(void)
{
    scr = ui_screen(bg);
    buf = lv_draw_buf_create(moon_d, moon_d, LV_COLOR_FORMAT_ARGB8888, 0);
    moon_img = lv_image_create(scr);
    lv_obj_remove_flag(moon_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(moon_img, moon_x, moon_y);
    lv_obj_set_size(moon_img, moon_d, moon_d);
    lv_obj_set_style_shadow_width(moon_img, 0, 0);
    lv_image_set_src(moon_img, buf);
    // A faint halo.
    lv_obj_t *halo = ui_box(scr, moon_x + 20, moon_y + 20, moon_d - 40, moon_d - 40, bg, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(halo, 0, 0);
    lv_obj_set_style_shadow_width(halo, 120, 0);
    lv_obj_set_style_shadow_color(halo, lv_color_hex(0x8C9BB8), 0);
    lv_obj_set_style_shadow_opa(halo, 40, 0);
    lv_obj_move_to_index(halo, 0);

    int tx = moon_x + moon_d + 90;
    name_l = ui_label(scr, &font_fraunces_light_84, ink, 0, "");
    lv_obj_set_pos(name_l, tx, 118);
    lit_l = ui_label(scr, &font_inter_22, soft, 0, "");
    lv_obj_set_pos(lit_l, tx + 4, 252);
    next_l = ui_label(scr, &font_inter_22, dim, 0, "");
    lv_obj_set_pos(next_l, tx + 4, 292);

    int base = 272;
    time_l = ui_label(scr, &font_bc_light_150, ink, 0, "");
    lv_obj_set_y(time_l, ui_top_for_baseline(&font_bc_light_150, base));
    ampm_l = ui_label(scr, &font_inter_semibold_26, soft, 2, "");
    lv_obj_set_y(ampm_l, ui_top_for_baseline(&font_inter_semibold_26, base - 6));
    day_l = ui_label(scr, &font_inter_semibold_18, dim, 3, "");
    lv_obj_set_y(day_l, base + 36);
    drawn_step = -1;
    return (face_t){ scr, update, NULL };
}
