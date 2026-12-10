// On-screen keyboard laid out like a tablet keyboard: a number row, QWERTY
// with Shift (tap once for one capital, twice for caps lock), and a "#+="
// page with every symbol on a US keyboard. Done sends LV_EVENT_READY.
#include "ui.h"
#include "fonts/fonts.h"
#include <string.h>

enum { kb_width = 1440 };
enum { bg = 0x0B0B0D, key = 0x1D1F25, fn_key = 0x2A2C33, pressed = 0x3A3D45, text = 0xF2F3F5 };
enum { mode_lower = LV_KEYBOARD_MODE_TEXT_LOWER, mode_upper = LV_KEYBOARD_MODE_TEXT_UPPER,
       mode_symbols = LV_KEYBOARD_MODE_SPECIAL, mode_caps = LV_KEYBOARD_MODE_USER_1 };

#define SHIFT LV_SYMBOL_UP
#define CAPS "CAPS"
#define BKSP LV_SYMBOL_BACKSPACE

// Rows are 22 units wide so keys line up from row to row; " " keys are hidden spacers.
static const char *const lower_map[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", BKSP, "\n",
    " ", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", " ", "\n",
    " ", "a", "s", "d", "f", "g", "h", "j", "k", "l", " ", "\n",
    SHIFT, "z", "x", "c", "v", "b", "n", "m", ",", ".", "\n",
    "#+=", "@", "space", "-", "Done", ""
};
static const char *const upper_map[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", BKSP, "\n",
    " ", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", " ", "\n",
    " ", "A", "S", "D", "F", "G", "H", "J", "K", "L", " ", "\n",
    SHIFT, "Z", "X", "C", "V", "B", "N", "M", ",", ".", "\n",
    "#+=", "@", "space", "-", "Done", ""
};
static const char *const caps_map[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", BKSP, "\n",
    " ", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", " ", "\n",
    " ", "A", "S", "D", "F", "G", "H", "J", "K", "L", " ", "\n",
    CAPS, "Z", "X", "C", "V", "B", "N", "M", ",", ".", "\n",
    "#+=", "@", "space", "-", "Done", ""
};
static const char *const symbol_map[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", BKSP, "\n",
    " ", "!", "@", "#", "$", "%", "^", "&", "*", "(", ")", " ", "\n",
    " ", "-", "_", "=", "+", "[", "]", "{", "}", "\\", "|", " ", "\n",
    " ", ";", ":", "'", "\"", ",", ".", "<", ">", "/", "?", " ", "\n",
    "abc", "~", "`", "space", "Done", ""
};

#define K (2 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT)
#define FN(w) ((w) | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT | \
               LV_BUTTONMATRIX_CTRL_CHECKED)
#define GAP(w) ((w) | LV_BUTTONMATRIX_CTRL_HIDDEN)
#define DEL (2 | LV_BUTTONMATRIX_CTRL_CHECKED)  // repeats while held

static const lv_buttonmatrix_ctrl_t letters_ctrl[] = {
    K, K, K, K, K, K, K, K, K, K, DEL,
    GAP(1), K, K, K, K, K, K, K, K, K, K, GAP(1),
    GAP(2), K, K, K, K, K, K, K, K, K, GAP(2),
    FN(4), K, K, K, K, K, K, K, K, K,
    FN(4), K, 10 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG, K, FN(4),
};
static const lv_buttonmatrix_ctrl_t symbols_ctrl[] = {
    K, K, K, K, K, K, K, K, K, K, DEL,
    GAP(1), K, K, K, K, K, K, K, K, K, K, GAP(1),
    GAP(1), K, K, K, K, K, K, K, K, K, K, GAP(1),
    GAP(1), K, K, K, K, K, K, K, K, K, K, GAP(1),
    FN(4), K, K, 10 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG, FN(4),
};

static int shift_state;          // 0 off, 1 next letter only, 2 caps lock
static uint32_t shift_tapped_at;

static void set_mode(lv_obj_t *kb, int mode)
{
    lv_keyboard_set_mode(kb, (lv_keyboard_mode_t)mode);
}

static void key_event(lv_event_t *e)
{
    lv_obj_t *kb = lv_event_get_target_obj(e);
    uint32_t id = lv_buttonmatrix_get_selected_button(kb);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
    const char *t = lv_buttonmatrix_get_button_text(kb, id);
    lv_obj_t *ta = lv_keyboard_get_textarea(kb);
    if (!t || !ta || !strcmp(t, " ")) return;  // spacers

    if (!strcmp(t, SHIFT) || !strcmp(t, CAPS)) {
        uint32_t now = lv_tick_get();
        if (shift_state == 0) shift_state = 1;
        else if (shift_state == 1 && now - shift_tapped_at < 400) shift_state = 2;  // double tap
        else shift_state = 0;
        shift_tapped_at = now;
        set_mode(kb, shift_state == 0 ? mode_lower : shift_state == 1 ? mode_upper : mode_caps);
    } else if (!strcmp(t, "#+=")) {
        set_mode(kb, mode_symbols);
    } else if (!strcmp(t, "abc")) {
        shift_state = 0;
        set_mode(kb, mode_lower);
    } else if (!strcmp(t, BKSP)) {
        lv_textarea_delete_char(ta);
    } else if (!strcmp(t, "Done")) {
        lv_obj_send_event(kb, LV_EVENT_READY, NULL);
    } else if (!strcmp(t, "space")) {
        lv_textarea_add_char(ta, ' ');
    } else {
        lv_textarea_add_text(ta, t);
        if (shift_state == 1) {  // one capital, then back to lower case
            shift_state = 0;
            set_mode(kb, mode_lower);
        }
    }
}

lv_obj_t *ui_keyboard_create(lv_obj_t *parent, lv_obj_t *ta, int y)
{
    // The largest Inter with every character that fits a key; the arrow and
    // backspace glyphs come from Montserrat.
    static lv_font_t kb_font;
    kb_font = font_inter_light_44;
    kb_font.fallback = &lv_font_montserrat_28;

    lv_obj_t *kb = lv_keyboard_create(parent);
    lv_obj_remove_event_cb(kb, lv_keyboard_def_event_cb);
    lv_obj_add_event_cb(kb, key_event, LV_EVENT_VALUE_CHANGED, NULL);
    lv_keyboard_set_map(kb, (lv_keyboard_mode_t)mode_lower, lower_map, letters_ctrl);
    lv_keyboard_set_map(kb, (lv_keyboard_mode_t)mode_upper, upper_map, letters_ctrl);
    lv_keyboard_set_map(kb, (lv_keyboard_mode_t)mode_caps, caps_map, letters_ctrl);
    lv_keyboard_set_map(kb, (lv_keyboard_mode_t)mode_symbols, symbol_map, symbols_ctrl);
    lv_keyboard_set_popovers(kb, false);
    set_mode(kb, mode_lower);
    lv_keyboard_set_textarea(kb, ta);

    // About the width of a tablet keyboard, centred: keys stay within easy
    // reach instead of spreading across the whole 1920-pixel screen.
    lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);  // LVGL bottom-aligns keyboards by default
    lv_obj_set_pos(kb, (ui_width - kb_width) / 2, y);
    lv_obj_set_size(kb, kb_width, ui_height - y);
    lv_obj_set_style_bg_color(kb, lv_color_hex(bg), 0);
    lv_obj_set_style_border_width(kb, 0, 0);
    lv_obj_set_style_pad_all(kb, 12, 0);
    lv_obj_set_style_pad_gap(kb, 10, 0);
    lv_obj_set_style_text_font(kb, &kb_font, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(key), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(text), LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 10, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(fn_key), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(kb, lv_color_hex(text), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(pressed), LV_PART_ITEMS | LV_STATE_PRESSED);
    return kb;
}

void ui_keyboard_reset(lv_obj_t *kb)
{
    shift_state = 0;
    set_mode(kb, mode_lower);
}
