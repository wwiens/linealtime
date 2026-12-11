// Face 02 · Walnut Day Bar: a ruler from 6 AM to midnight on dark wood,
// with a medal-headed pin that walks along the day.
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>

enum {
    left = 120, span_w = 1680, start_min = 6 * 60, end_min = 24 * 60,
    section_top = 112, dot_y = 221, num_bottom = 330, event_top = 350, pin_top = 28,
    // Reminder labels: two rows, so labels for nearby times stagger instead of overlapping.
    label_top = event_top + 18, row_h = 24, row_count = 2, label_gap = 20,
    right_edge = ui_width - 24,
};
enum { wood = 0x3A2618, cream = 0xEFE3CC, pin_c = 0xEADBC0, brass = 0xC9A46A,
       tan = 0xD9BF8F, medal = 0x1F4E79, glow = 0xFFF6E6 };

static lv_obj_t *dots[73], *nums[19], *pin, *readout;
static lv_obj_t *sec_name[3], *sec_line[3][3];
static lv_obj_t *ev_layer, *ev_mark[max_day_events], *ev_label[max_day_events];
static int last_part = -1, built_version = -1, built_day = -1;

static int x_for(int minute)
{
    if (minute < start_min) minute = start_min;
    if (minute > end_min) minute = end_min;
    return left + (int)((int64_t)(minute - start_min) * span_w / (end_min - start_min));
}

static int pin_x(void)
{
    return lv_obj_get_x(pin) + 36;
}

static void draw_pin_stem(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = lv_color_hex(pin_c);
    dsc.opa = LV_OPA_COVER;
    // Trapezoid (16,32)-(56,32)-(40,198)-(32,198) as two triangles, plus a
    // third across the shared diagonal so no anti-aliased seam shows.
    static const int tri[3][6] = {
        { 16, 32, 56, 32, 40, 198 },
        { 16, 32, 40, 198, 32, 198 },
        { 16, 32, 56, 32, 32, 198 },
    };
    for (int t = 0; t < 3; ++t) {
        for (int k = 0; k < 3; ++k)
            dsc.p[k] = (lv_point_precise_t){ a.x1 + tri[t][2 * k], a.y1 + tri[t][2 * k + 1] };
        lv_draw_triangle(layer, &dsc);
    }
}

// Faint stripes tilted about 4 degrees, every 26 px, like the design's gradient.
// The pattern repeats every 384 px across and 26 px down, so it is worked out
// once as a small tile and repeated: far cheaper to draw than 24 long
// anti-aliased lines, which cost about a quarter of a second each redraw.
enum { grain_w = 384, grain_h = 26 };

static void wood_grain(lv_obj_t *scr)
{
    static uint16_t px[grain_w * grain_h];
    static lv_image_dsc_t tile;
    if (!tile.data) {
        float wr = (wood >> 16) & 0xFF, wg = (wood >> 8) & 0xFF, wb = wood & 0xFF;
        for (int y = 0; y < grain_h; ++y)
            for (int x = 0; x < grain_w; ++x) {
                // Vertical distance from this pixel's centre to the nearest stripe,
                // which falls grain_h px over grain_w px.
                float d = y + 0.5f + (float)x * grain_h / grain_w;
                d -= (int)(d / grain_h) * grain_h;
                if (d > grain_h / 2.0f) d -= grain_h;
                float cover = 1.5f - (d < 0 ? -d : d);  // a 2 px line, softened at the edges
                cover = cover < 0 ? 0 : cover > 1 ? 1 : cover;
                float k = 1.0f - cover * 12 / 255.0f;  // black at opacity 12
                int r = (int)(wr * k + 0.5f), g = (int)(wg * k + 0.5f), b = (int)(wb * k + 0.5f);
                px[y * grain_w + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            }
        tile.header.magic = LV_IMAGE_HEADER_MAGIC;
        tile.header.cf = LV_COLOR_FORMAT_RGB565;
        tile.header.w = grain_w;
        tile.header.h = grain_h;
        tile.header.stride = grain_w * 2;
        tile.data_size = sizeof px;
        tile.data = (const uint8_t *)px;
    }
    lv_obj_t *img = lv_image_create(scr);
    lv_image_set_src(img, &tile);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_TILE);
    lv_obj_set_size(img, ui_width, ui_height);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
}

static void update(int minute, int second, bool changed)
{
    (void)second;
    if (!changed) return;

    for (int i = 0; i <= 72; ++i)
        ui_set_opa(dots[i], start_min + i * 15 <= minute ? LV_OPA_COVER : 77);
    for (int h = 6; h <= 24; ++h)
        ui_set_opa(nums[h - 6], h * 60 <= minute ? LV_OPA_COVER : 140);
    const day_event_t *ev[max_day_events];
    int day = clock_weekday();
    int n = events_on(day, ev, max_day_events);
    if (built_version != events_version || built_day != day) {
        lv_obj_clean(ev_layer);
        for (int i = 0; i < n; ++i) {
            ev_mark[i] = ev_label[i] = NULL;
            if (ev[i]->start < start_min) continue;
            int x = x_for(ev[i]->start);
            ev_mark[i] = ui_box(ev_layer, x, event_top, 2, 14, brass, 0);
            ev_label[i] = ui_label(ev_layer, &font_jost_19, tan, 1, "");
        }
        built_version = events_version;
        built_day = day;
    }
    // Each label takes the first row where it clears the label before it.
    // If neither row has room, the earlier label is cut short with dots.
    int row_end[row_count], row_x[row_count];
    lv_obj_t *row_last[row_count];
    for (int k = 0; k < row_count; ++k) { row_end[k] = row_x[k] = 0; row_last[k] = NULL; }
    for (int i = 0; i < n; ++i) {
        if (!ev_mark[i]) continue;
        lv_opa_t o = ev[i]->start < minute ? 102 : LV_OPA_COVER;
        ui_set_opa(ev_mark[i], o);
        ui_set_opa(ev_label[i], o);
        char t[8], text[48];  // re-label in case 12/24-hour changed
        snprintf(text, sizeof text, "%s %s", clock_format(ev[i]->start, t, sizeof t), ev[i]->title);
        lv_label_set_long_mode(ev_label[i], LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_width(ev_label[i], LV_SIZE_CONTENT);
        lv_label_set_text(ev_label[i], text);

        int w = ui_text_width(ev_label[i], text);
        int x = x_for(ev[i]->start);
        if (x + w > right_edge) x = right_edge - w;  // keep late labels on screen
        int row = -1;
        for (int k = 0; k < row_count && row < 0; ++k)
            if (!row_last[k] || x >= row_end[k] + label_gap) row = k;
        if (row < 0) {
            row = row_end[1] < row_end[0];
            int room = x - label_gap - row_x[row];
            lv_label_set_long_mode(row_last[row], LV_LABEL_LONG_MODE_DOTS);
            lv_obj_set_width(row_last[row], room > 0 ? room : 0);
        }
        lv_obj_set_pos(ev_label[i], x, label_top + row * row_h);
        row_end[row] = x + w;
        row_x[row] = x;
        row_last[row] = ev_label[i];
    }

    int part = minute < 720 ? 0 : minute < 1080 ? 1 : 2;
    if (part != last_part) {
        for (int k = 0; k < 3; ++k) {
            bool on = k == part;
            lv_obj_set_style_text_color(sec_name[k], lv_color_hex(on ? glow : cream), 0);
            lv_obj_set_style_text_opa(sec_name[k], on ? LV_OPA_COVER : 153, 0);
            for (int j = 0; j < 3; ++j) ui_set_opa(sec_line[k][j], on ? LV_OPA_COVER : 89);
        }
        last_part = part;
    }

    lv_obj_set_x(pin, x_for(minute) - 36);

    static const char *parts[] = { "MORNING", "AFTERNOON", "EVENING" };
    char t[16], buf[48];
    snprintf(buf, sizeof buf, "%s \xC2\xB7 %s", clock_format_full(minute, t, sizeof t), parts[part]);
    lv_label_set_text(readout, buf);
    lv_obj_set_x(readout, left + span_w - ui_text_width(readout, buf));
}

face_t walnut_create(void)
{
    lv_obj_t *scr = ui_screen(wood);
    wood_grain(scr);

    // Morning / Afternoon / Evening headers
    static const char *names[] = { "MORNING", "AFTERNOON", "EVENING" };
    int col_w = (span_w - 2 * 28) / 3;
    int name_y = section_top;
    int line_y = name_y + font_jost_medium_24.line_height / 2;
    int border_y = name_y + font_jost_medium_24.line_height + 12;
    for (int k = 0; k < 3; ++k) {
        int x0 = left + k * (col_w + 28);
        lv_obj_t *l = ui_label(scr, &font_jost_medium_24, cream, 8, names[k]);
        int tw = ui_text_width(l, names[k]) - 8;  // no trailing letter space
        int tx = x0 + (col_w - tw) / 2;
        lv_obj_set_pos(l, tx, name_y);
        sec_name[k] = l;
        sec_line[k][0] = ui_box(scr, x0, line_y, tx - 18 - x0, 2, cream, 0);
        sec_line[k][1] = ui_box(scr, tx + tw + 18, line_y, x0 + col_w - (tx + tw + 18), 2, cream, 0);
        sec_line[k][2] = ui_box(scr, x0, border_y, col_w, 2, cream, 0);
    }

    // Quarter-hour dots
    for (int i = 0; i <= 72; ++i) {
        int size = i % 4 == 0 ? 10 : 6;
        dots[i] = ui_box(scr, x_for(start_min + i * 15) - size / 2, dot_y - size / 2, size, size,
                         cream, LV_RADIUS_CIRCLE);
    }

    // Hour numerals
    for (int h = 6; h <= 24; ++h) {
        bool anchor = h % 6 == 0;
        const lv_font_t *font = anchor ? &font_jost_64 : &font_jost_36;
        int px = anchor ? 64 : 36;
        char buf[4];
        snprintf(buf, sizeof buf, "%d", h % 12 ? h % 12 : 12);
        lv_obj_t *l = ui_label(scr, font, cream, 0, buf);
        lv_obj_set_pos(l, x_for(h * 60) - ui_text_width(l, buf) / 2,
                       ui_top_lh1(font, num_bottom - px, px));
        nums[h - 6] = l;
    }

    ev_layer = ui_layer(scr);

    // The pin
    pin = lv_obj_create(scr);
    lv_obj_remove_style_all(pin);
    lv_obj_remove_flag(pin, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(pin, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_size(pin, 72, 200);
    lv_obj_set_pos(pin, left - 36, pin_top);
    lv_obj_add_event_cb(pin, draw_pin_stem, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_t *head = ui_box(pin, 10, 4, 52, 52, pin_c, LV_RADIUS_CIRCLE);
    lv_obj_set_style_shadow_width(head, 20, 0);
    lv_obj_set_style_shadow_offset_y(head, 6, 0);
    lv_obj_set_style_shadow_color(head, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(head, 115, 0);
    lv_obj_t *disc = ui_box(pin, 17, 11, 38, 38, medal, LV_RADIUS_CIRCLE);
    lv_obj_set_style_border_width(disc, 2, 0);
    lv_obj_set_style_border_color(disc, lv_color_hex(brass), 0);

    readout = ui_label(scr, &font_jost_22, tan, 4, "");
    lv_obj_set_y(readout, ui_height - 36 - font_jost_22.line_height);

    last_part = built_version = built_day = -1;
    return (face_t){ scr, update, pin_x };
}
