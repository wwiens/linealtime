#include "ui.h"
#include <string.h>

static void plain(lv_obj_t *obj)
{
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE |
                                LV_OBJ_FLAG_CLICK_FOCUSABLE);
}

lv_obj_t *ui_screen(uint32_t bg)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    return scr;
}

lv_obj_t *ui_box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    plain(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    return obj;
}

lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int letter_space,
                   const char *text)
{
    lv_obj_t *obj = lv_label_create(parent);
    plain(obj);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_letter_space(obj, letter_space, 0);
    lv_label_set_text(obj, text);
    return obj;
}

int ui_text_width(lv_obj_t *label, const char *text)
{
    const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
    int space = lv_obj_get_style_text_letter_space(label, 0);
    return lv_text_get_width(text, strlen(text), font, space);
}

int ui_top_lh1(const lv_font_t *font, int css_top, int px)
{
    return css_top - (font->line_height - px) / 2;
}

int ui_top_for_baseline(const lv_font_t *font, int baseline_y)
{
    return baseline_y - (font->line_height - font->base_line);
}

int ui_baseline(const lv_font_t *font, int top)
{
    return top + font->line_height - font->base_line;
}

lv_color_t ui_hsl(int hue, int sat, int light)
{
    // CSS hsl() -> RGB.
    float s = sat / 100.0f, l = light / 100.0f;
    float c = (1 - (2 * l - 1 < 0 ? -(2 * l - 1) : 2 * l - 1)) * s;
    float hp = (hue % 360) / 60.0f;
    float m2 = hp - 2 * (int)(hp / 2);
    float x = c * (1 - (m2 - 1 < 0 ? -(m2 - 1) : m2 - 1));
    float r = 0, g = 0, b = 0;
    switch ((int)hp) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    float m = l - c / 2;
    return lv_color_make((uint8_t)((r + m) * 255 + 0.5f), (uint8_t)((g + m) * 255 + 0.5f),
                         (uint8_t)((b + m) * 255 + 0.5f));
}

void ui_set_opa(lv_obj_t *obj, lv_opa_t opa)
{
    if (lv_obj_get_style_opa(obj, 0) != opa) lv_obj_set_style_opa(obj, opa, 0);
}

lv_obj_t *ui_layer(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    plain(obj);
    lv_obj_set_size(obj, lv_pct(100), lv_pct(100));
    return obj;
}

int ui_font_text_width(const lv_font_t *font, int letter_space, const char *text)
{
    return lv_text_get_width(text, strlen(text), font, letter_space);
}

lv_obj_t *ui_button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t fill, uint32_t border,
                    int radius)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, radius, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(b, fill == 0x0B0B0D ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    if (border) {
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(border), 0);
    }
    lv_obj_set_style_bg_color(b, lv_color_hex(0x2A2C33), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
    return b;
}

const char *ui_part_of_day(int minute)
{
    return minute < 5 * 60 ? "Night" : minute < 720 ? "Morning" : minute < 1080 ? "Afternoon"
                                                                                : "Evening";
}

lv_obj_t *ui_qr(lv_obj_t *parent, int x, int y, int size)
{
    lv_obj_t *tile = ui_box(parent, x, y, size, size, 0xFFFFFF, 16);
    lv_obj_t *qr = lv_qrcode_create(tile);
    lv_qrcode_set_size(qr, size - 2 * 20);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x000000));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xFFFFFF));
    lv_obj_center(qr);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_HIDDEN);
    return tile;
}

void ui_qr_set(lv_obj_t *tile, const char *text)
{
    lv_obj_update_flag(tile, LV_OBJ_FLAG_HIDDEN, !text);
    if (text) lv_qrcode_update(lv_obj_get_child(tile, 0), text, strlen(text));
}

void ui_spread_labels(lv_obj_t *const *items, lv_obj_t *const *texts, const int *anchor, int n, int lead,
                      int right_edge, int gap)
{
    int prev_end = -100000;  // where the last label shown ends
    for (int i = 0; i < n; ++i) {
        if (!items[i]) continue;
        lv_obj_t *t = texts[i];
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_size(t, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        int w = lead + ui_text_width(t, lv_label_get_text(t));
        int x = anchor[i] > prev_end + gap ? anchor[i] : prev_end + gap;
        // The room runs to the next label's own place, or to the screen's edge.
        int limit = right_edge;
        for (int j = i + 1; j < n; ++j)
            if (items[j]) {
                if (anchor[j] - gap < limit) limit = anchor[j] - gap;
                break;
            }
        if (limit <= x) limit = right_edge;  // the next one starts under this one: it moves along
        bool last = limit == right_edge;
        if (last && x + w > right_edge) {  // a late label slides left to stay on screen
            x = right_edge - w;
            if (x < prev_end + gap) x = prev_end + gap;
        }
        int room = limit - x;
        if (room < lead + 40) {  // no room to say anything: leave it out
            lv_obj_add_flag(items[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(items[i], LV_OBJ_FLAG_HIDDEN);
        if (w > room) {
            // One line high, so the label ends in "..." rather than wrapping.
            lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
            lv_obj_set_size(t, room - lead, lv_font_get_line_height(lv_obj_get_style_text_font(t, 0)));
            w = room;
        }
        lv_obj_set_x(items[i], x);
        prev_end = x + w;
    }
}
