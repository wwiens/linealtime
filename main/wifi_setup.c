// Wi-Fi setup on the display. One screen with four pages:
//   message     a large icon, a title, a line of help and up to three actions;
//               used for welcome, connecting, results, network details and the
//               "Forget?" question
//   networks    nearby networks, strongest first, plus "Other network..."
//   keyboard    the password (or a hidden network's name), with Show
//   time zone   pick where the clock is; daylight saving follows from it
// Every page keeps the same frame: Back at top left, the title beside it, the
// steps at top right during first setup, and actions at the right.
// The Wi-Fi work itself is in net_time.c (board) or net_stub.c (preview).
#include "ui.h"
#include "fonts/fonts.h"
#include <stdio.h>
#include <string.h>

enum { left = 64, right = 1856, bar_y = 28, bar_h = 64, grid_y = 120, grid_h = 332, tile_gap = 16 };
enum { disc_d = 208, act_w = 400, act_x = right - act_w, text_x = left + disc_d + 80 };
enum { bg = 0x0B0B0D, tile_bg = 0x141519, amber = 0xFFB15C, amber_pressed = 0xE89A45,
       ink = 0x2A1A08, muted = 0x8E929C, faint = 0x5C606A, text = 0xF2F3F5, line = 0x2A2C33,
       btn_bg = 0x16171B, bar_off = 0x34363D, danger = 0xFF8A7A, danger_pressed = 0xE8705F,
       amber_tint = 0x2A2015, danger_tint = 0x2E1A19 };
enum { pg_message, pg_networks, pg_keyboard, pg_zone, pg_count };
enum { st_welcome, st_joining, st_failed, st_reconnect, st_waiting_time, st_no_time, st_detail,
       st_confirm_forget };
enum { ic_wifi, ic_alert, ic_lock, ic_check };
enum { b_primary, b_secondary, b_link, b_danger };
enum { join_timeout_ms = 45000, time_timeout_ms = 30000, reconnect_grace_ms = 20000 };

static lv_obj_t *scr, *pages[pg_count];
static void (*done_cb)(bool online), (*manual_cb)(void);
static int page, opened_as, status_kind, last_failure;
static bool reconnect_warned, zone_from_networks;
static uint32_t status_since;

// Message page
static lv_obj_t *msg_disc, *msg_icon, *msg_ring, *msg_eyebrow, *msg_title, *msg_sub, *msg_steps;
static lv_obj_t *msg_btn[3], *msg_lbl[3];

// Networks page
static lv_obj_t *grid, *grid_note, *spinner_net, *net_back, *net_title, *net_hint, *net_steps,
                *again_btn, *zone_btn;
static net_ap_t aps[net_ap_max];
static int ap_count = -1;
static bool scanning;

// Keyboard page
static lv_obj_t *kb_title, *kb_name, *kb_ta, *kb_show_btn, *kb_show_lbl, *kb_go_lbl, *kb;
static bool kb_for_name, kb_show;

// Time zone page
static lv_obj_t *zone_tile[tz_count], *zone_back, *zone_title, *zone_hint, *zone_steps;

static char ssid[33], password[65];

static bool first_run(void) { return opened_as == setup_welcome || opened_as == setup_reconnect; }

// ---- Building blocks ------------------------------------------------------------
static void style_button(lv_obj_t *b, lv_obj_t *l, int kind)
{
    uint32_t fill = kind == b_primary ? amber : kind == b_danger ? danger : btn_bg;
    lv_obj_set_style_bg_color(b, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(b, kind == b_link ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, kind == b_secondary ? 1 : 0, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(line), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(kind == b_primary ? amber_pressed
                                              : kind == b_danger ? danger_pressed : line),
                              LV_STATE_PRESSED);
    bool filled = kind == b_primary || kind == b_danger;
    lv_obj_set_style_text_font(l, filled ? &font_inter_semibold_18 : &font_inter_20, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(filled ? ink : kind == b_link ? muted : text), 0);
}

static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, int kind, const char *label,
                        lv_event_cb_t cb, lv_obj_t **lbl_out)
{
    lv_obj_t *b = ui_button(parent, x, y, w, h, btn_bg, line, 16);
    lv_obj_t *l = ui_label(b, &font_inter_20, text, 0, label);
    lv_obj_center(l);
    style_button(b, l, kind);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    if (lbl_out) *lbl_out = l;
    return b;
}

static int button_w(const char *label)
{
    return ui_font_text_width(&font_inter_20, 0, label) + 56;
}

static void chevron(lv_obj_t *parent, int x, int y, uint32_t color)
{
    static const lv_point_precise_t pts[] = { { 10, 0 }, { 0, 10 }, { 10, 20 } };
    lv_obj_t *c = lv_line_create(parent);
    lv_line_set_points(c, pts, 3);
    lv_obj_set_style_line_width(c, 3, 0);
    lv_obj_set_style_line_rounded(c, true, 0);
    lv_obj_set_style_line_color(c, lv_color_hex(color), 0);
    lv_obj_set_pos(c, x, y);
}

// "< Back" at the top left of a page.
static lv_obj_t *back_button(lv_obj_t *p, int y, lv_event_cb_t cb)
{
    lv_obj_t *b = ui_button(p, left, y, 128, bar_h, btn_bg, line, 16);
    chevron(b, 26, (bar_h - 20) / 2 - 1, text);
    lv_obj_t *l = ui_label(b, &font_inter_20, text, 0, "Back");
    lv_obj_set_pos(l, 50, (bar_h - font_inter_20.line_height) / 2);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    return b;
}

// A sentence-case title with a quieter line under it.
static void title_block(lv_obj_t *p, const char *title, const char *hint, lv_obj_t **t_out,
                        lv_obj_t **h_out)
{
    lv_obj_t *t = ui_label(p, &font_inter_semibold_26, text, 0, title);
    lv_obj_set_pos(t, left, bar_y - 2);
    lv_obj_t *h = ui_label(p, &font_inter_18, muted, 0, hint ? hint : "");
    lv_obj_set_pos(h, left, bar_y + 36);
    if (t_out) *t_out = t;
    if (h_out) *h_out = h;
}

static void place_title(lv_obj_t *t, lv_obj_t *h, bool after_back)
{
    int x = after_back ? left + 128 + 24 : left;
    lv_obj_set_x(t, x);
    lv_obj_set_x(h, x);
}

static void show_if(lv_obj_t *o, bool on)
{
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// "(1) Wi-Fi --- (2) Time zone" at the top right during first setup. current
// is 1 or 2; 0 hides it.
static int draw_steps(lv_obj_t *box, int current)
{
    lv_obj_clean(box);
    bool on = current > 0 && first_run();
    show_if(box, on);
    if (!on) return 0;
    static const char *names[] = { "Wi-Fi", "Time zone" };
    int d = 30, cy = bar_h / 2, w = 0;
    for (int i = 0; i < 2; ++i) w += d + 10 + ui_font_text_width(&font_inter_18, 0, names[i]);
    w += 2 * 16 + 28;
    int x = right - w;
    lv_obj_set_pos(box, 0, bar_y);
    for (int i = 0; i < 2; ++i) {
        int n = i + 1;
        bool done = n < current, now = n == current;
        lv_obj_t *c = ui_box(box, x, cy - d / 2, d, d, now ? amber : done ? amber_tint : bg, LV_RADIUS_CIRCLE);
        if (!now && !done) {
            lv_obj_set_style_border_width(c, 2, 0);
            lv_obj_set_style_border_color(c, lv_color_hex(bar_off), 0);
        }
        if (done) {
            static const lv_point_precise_t tick[] = { { 0, 6 }, { 5, 11 }, { 13, 1 } };
            lv_obj_t *t = lv_line_create(c);
            lv_line_set_points(t, tick, 3);
            lv_obj_set_style_line_width(t, 3, 0);
            lv_obj_set_style_line_rounded(t, true, 0);
            lv_obj_set_style_line_color(t, lv_color_hex(amber), 0);
            lv_obj_set_pos(t, 8, 9);
        } else {
            char num[2] = { (char)('0' + n), 0 };
            lv_obj_t *l = ui_label(c, &font_inter_semibold_14, now ? ink : muted, 0, num);
            lv_obj_center(l);
        }
        x += d + 10;
        lv_obj_t *l = ui_label(box, &font_inter_18, now ? text : muted, 0, names[i]);
        lv_obj_set_pos(l, x, cy - font_inter_18.line_height / 2);
        x += ui_font_text_width(&font_inter_18, 0, names[i]) + 16;
        if (i == 0) {
            ui_box(box, x, cy - 1, 28, 2, bar_off, 1);
            x += 28 + 16;
        }
    }
    return w;
}

static lv_obj_t *steps_box(lv_obj_t *p)
{
    lv_obj_t *b = lv_obj_create(p);
    lv_obj_remove_style_all(b);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(b, ui_width, bar_h);
    return b;
}

static lv_obj_t *spinner(lv_obj_t *parent, int size, int width, bool track)
{
    lv_obj_t *s = lv_spinner_create(parent);
    lv_spinner_set_anim_params(s, 1100, 200);
    lv_obj_set_size(s, size, size);
    lv_obj_set_style_arc_width(s, width, 0);
    lv_obj_set_style_arc_color(s, lv_color_hex(line), 0);
    lv_obj_set_style_arc_opa(s, track ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_arc_width(s, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s, lv_color_hex(amber), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s, true, LV_PART_INDICATOR);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_CLICKABLE);
    return s;
}

static void show_page(int p)
{
    page = p;
    for (int i = 0; i < pg_count; ++i) show_if(pages[i], i == p);
}

// ---- Icons ----------------------------------------------------------------------
// The Wi-Fi fan: three arcs and a dot, centred on (cx, cy) at the dot.
static void wifi_glyph(lv_obj_t *p, int cx, int cy, uint32_t color)
{
    static const int radii[] = { 36, 64, 92 };
    for (int i = 0; i < 3; ++i) {
        int r = radii[i];
        lv_obj_t *a = lv_arc_create(p);
        lv_obj_remove_style_all(a);
        lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(a, 2 * r, 2 * r);
        lv_obj_set_pos(a, cx - r, cy - r);
        lv_arc_set_bg_angles(a, 222, 318);
        lv_obj_set_style_arc_width(a, 14, LV_PART_MAIN);
        lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_MAIN);
        lv_obj_set_style_arc_opa(a, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
        lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
    }
    ui_box(p, cx - 10, cy - 10, 20, 20, color, LV_RADIUS_CIRCLE);
}

static void draw_icon(int icon, bool bad)
{
    uint32_t color = bad ? danger : amber, tint = bad ? danger_tint : amber_tint;
    lv_obj_set_style_bg_color(msg_disc, lv_color_hex(tint), 0);
    lv_obj_clean(msg_icon);
    int c = disc_d / 2;
    if (icon == ic_wifi) {
        wifi_glyph(msg_icon, c, c + 40, color);
    } else if (icon == ic_alert) {
        ui_box(msg_icon, c - 8, c - 50, 16, 66, color, 8);
        ui_box(msg_icon, c - 9, c + 30, 18, 18, color, LV_RADIUS_CIRCLE);
    } else if (icon == ic_check) {
        static const lv_point_precise_t pts[] = { { 0, 34 }, { 30, 64 }, { 86, 6 } };
        lv_obj_t *l = lv_line_create(msg_icon);
        lv_line_set_points(l, pts, 3);
        lv_obj_set_style_line_width(l, 16, 0);
        lv_obj_set_style_line_rounded(l, true, 0);
        lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
        lv_obj_set_pos(l, c - 43, c - 36);
    } else {  // ic_lock
        lv_obj_t *shackle = ui_box(msg_icon, c - 26, c - 54, 52, 64, tint, 26);
        lv_obj_set_style_bg_opa(shackle, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(shackle, 12, 0);
        lv_obj_set_style_border_color(shackle, lv_color_hex(color), 0);
        ui_box(msg_icon, c - 42, c - 12, 84, 64, color, 14);
        ui_box(msg_icon, c - 6, c + 6, 12, 26, tint, 6);
    }
}

// ---- Message page -----------------------------------------------------------------
typedef struct {
    int icon;
    bool bad, spin;
    const char *eyebrow, *title, *sub;
    const char *action[3];  // filled, outlined, plain text
    bool danger_action;     // the filled action is destructive
    int step;
} message_t;

static void set_message(int kind, const message_t *m)
{
    status_kind = kind;
    status_since = lv_tick_get();
    draw_icon(m->icon, m->bad);
    show_if(msg_ring, m->spin);
    lv_label_set_text(msg_eyebrow, m->eyebrow ? m->eyebrow : "");
    show_if(msg_eyebrow, m->eyebrow != NULL);
    lv_label_set_text(msg_title, m->title);
    lv_label_set_text(msg_sub, m->sub ? m->sub : "");
    show_if(msg_sub, m->sub != NULL);
    for (int i = 0; i < 3; ++i) {
        const char *a = m->action[i];
        show_if(msg_btn[i], a != NULL);
        if (a) lv_label_set_text(msg_lbl[i], a);
    }
    style_button(msg_btn[0], msg_lbl[0], m->danger_action ? b_danger : b_primary);
    draw_steps(msg_steps, m->step);
    show_page(pg_message);
}

// ---- Networks page ------------------------------------------------------------------
static void open_keyboard(bool for_name, bool keep_text);
static void join(void);
static void open_zone(void);
static void open_networks(void);
static void show_welcome(void);

static void signal_bars(lv_obj_t *tile, int rssi, int th)
{
    int level = rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : 1;
    int base = th / 2 + 16;
    for (int i = 0; i < 4; ++i) {
        int h = 9 + i * 8;
        ui_box(tile, 26 + i * 10, base - h, 6, h, i < level ? text : bar_off, 3);
    }
}

static void padlock(lv_obj_t *tile, int x, int y)
{
    lv_obj_t *shackle = ui_box(tile, x + 4, y, 12, 16, tile_bg, 6);
    lv_obj_set_style_bg_opa(shackle, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(shackle, 2, 0);
    lv_obj_set_style_border_color(shackle, lv_color_hex(faint), 0);
    ui_box(tile, x, y + 8, 20, 15, faint, 4);
}

static bool is_saved(const char *name)
{
    return net_has_saved() && strcmp(name, net_saved_ssid()) == 0;
}

static void show_detail(void)
{
    char sub[160];
    bool on = net_status() == net_connected;
    snprintf(sub, sizeof sub, on ? "Connected. The clock sets its time from this network."
                                 : "Saved, but not connected right now. The clock keeps trying.");
    message_t m = { .icon = ic_wifi, .title = ssid, .sub = sub,
                    .action = { on ? "Done" : "Enter password again", "Forget this network", NULL } };
    set_message(st_detail, &m);
}

static void pick_network(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    password[0] = 0;
    if (i < 0) {  // Other network...
        ssid[0] = 0;
        open_keyboard(true, false);
        return;
    }
    snprintf(ssid, sizeof ssid, "%s", aps[i].ssid);
    if (is_saved(ssid) && opened_as == setup_networks) show_detail();
    else if (aps[i].secure) open_keyboard(false, false);
    else join();
}

static lv_obj_t *tile(int w, int h)
{
    lv_obj_t *t = ui_button(grid, 0, 0, w, h, tile_bg, line, 16);
    lv_obj_set_style_border_width(t, 1, 0);
    return t;
}

static void tile_text(lv_obj_t *t, int x, int w, int th, const char *name, const char *sub, uint32_t sub_color)
{
    lv_obj_t *n = ui_label(t, &font_inter_22, text, 0, name);
    lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(n, w);
    lv_obj_set_pos(n, x, th / 2 - font_inter_22.line_height + 1);
    lv_obj_t *s = ui_label(t, &font_inter_16, sub_color, 0, sub);
    lv_obj_set_pos(s, x, th / 2 + 5);
}

static void fill_grid(void)
{
    lv_obj_clean(grid);
    int cols = 4, rows = 3;
    int tw = (right - left - (cols - 1) * tile_gap) / cols, th = (grid_h - (rows - 1) * tile_gap) / rows;
    for (int i = 0; i < ap_count; ++i) {
        lv_obj_t *t = tile(tw, th);
        lv_obj_add_event_cb(t, pick_network, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        signal_bars(t, aps[i].rssi, th);
        bool current = is_saved(aps[i].ssid);
        const char *sub = current ? (net_status() == net_connected ? "Connected" : "Saved")
                        : aps[i].secure ? "Secured" : "Open network";
        tile_text(t, 88, tw - 88 - 60, th, aps[i].ssid, sub, current ? amber : muted);
        if (current) lv_obj_set_style_border_color(t, lv_color_hex(amber), 0);
        if (aps[i].secure) padlock(t, tw - 46, th / 2 - 12);
    }
    lv_obj_t *o = tile(tw, th);
    lv_obj_add_event_cb(o, pick_network, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    lv_obj_t *ring = ui_box(o, 22, th / 2 - 20, 40, 40, tile_bg, LV_RADIUS_CIRCLE);
    lv_obj_set_style_border_width(ring, 2, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(bar_off), 0);
    ui_box(ring, 18 - 2, 9 - 2, 2, 18, muted, 1);
    ui_box(ring, 9 - 2, 18 - 2, 18, 2, muted, 1);
    tile_text(o, 88, tw - 88 - 24, th, "Other network\xE2\x80\xA6", "Hidden or not listed", muted);
    lv_obj_scroll_to_x(grid, 0, LV_ANIM_OFF);

    if (ap_count == 0) {
        lv_label_set_text(grid_note, "No networks found nearby. Move the clock closer to your router, then tap Look again.");
        lv_obj_set_pos(grid_note, left, grid_y + grid_h / 3 + 16 + (grid_h / 3 - 16 - font_inter_20.line_height) / 2);
        show_if(grid_note, true);
    } else {
        show_if(grid_note, false);
    }
}

static void start_scan(void)
{
    lv_obj_clean(grid);
    ap_count = -1;
    scanning = true;
    show_if(spinner_net, true);
    lv_label_set_text(grid_note, "Looking for networks\xE2\x80\xA6");
    lv_obj_align(grid_note, LV_ALIGN_TOP_MID, 0, grid_y + 150);
    show_if(grid_note, true);
    net_scan();
}

static void open_networks(void)
{
    zone_from_networks = false;
    bool from_settings = opened_as == setup_networks;
    place_title(net_title, net_hint, true);
    int x = right;
    int sw = draw_steps(net_steps, 1);
    if (sw) x -= sw + 40;
    int aw = lv_obj_get_width(again_btn);
    lv_obj_set_x(again_btn, x - aw);
    x -= aw + 16;
    show_if(zone_btn, from_settings);
    lv_obj_set_x(zone_btn, x - lv_obj_get_width(zone_btn));
    show_page(pg_networks);
    start_scan();
}

static void rescan(lv_event_t *e)
{
    (void)e;
    start_scan();
}

static void networks_back(lv_event_t *e)
{
    (void)e;
    if (opened_as == setup_networks) done_cb(false);
    else show_welcome();
}

// ---- Keyboard page ----------------------------------------------------------------
static void update_show(void)
{
    lv_textarea_set_password_mode(kb_ta, !kb_for_name && !kb_show);
    lv_label_set_text(kb_show_lbl, kb_show ? "Hide" : "Show");
}

static void open_keyboard(bool for_name, bool keep_text)
{
    kb_for_name = for_name;
    kb_show = false;
    lv_label_set_text(kb_title, for_name ? "Network name" : "Password for");
    lv_label_set_text(kb_name, for_name ? "Type it exactly" : ssid);
    lv_label_set_text(kb_go_lbl, for_name ? "Next" : "Join");
    lv_textarea_set_max_length(kb_ta, for_name ? sizeof ssid - 1 : sizeof password - 1);
    lv_textarea_set_placeholder_text(kb_ta, for_name ? "Network name" : "Password");
    lv_textarea_set_text(kb_ta, for_name ? ssid : keep_text ? password : "");
    show_if(kb_show_btn, !for_name);
    update_show();
    ui_keyboard_reset(kb);
    show_page(pg_keyboard);
}

static void kb_accept(void)
{
    const char *s = lv_textarea_get_text(kb_ta);
    if (kb_for_name) {
        if (!*s) return;
        snprintf(ssid, sizeof ssid, "%s", s);
        open_keyboard(false, false);
        return;
    }
    snprintf(password, sizeof password, "%s", s);
    join();
}

static void kb_event(lv_event_t *e)
{
    (void)e;
    kb_accept();
}

static void kb_back_btn(lv_event_t *e)
{
    (void)e;
    show_page(pg_networks);
}

static void kb_toggle_show(lv_event_t *e)
{
    (void)e;
    kb_show = !kb_show;
    update_show();
}

// ---- Connecting and results -------------------------------------------------------
static void join(void)
{
    char t[96];
    snprintf(t, sizeof t, "Connecting to %s\xE2\x80\xA6", ssid);
    message_t m = { .icon = ic_wifi, .spin = true, .title = t, .sub = "This usually takes a few seconds.",
                    .action = { NULL, "Choose another network", "Set the time by hand" }, .step = 1 };
    set_message(st_joining, &m);
    net_join(ssid, password);
}

static void show_failure(int why)
{
    char t[96];
    last_failure = why;
    message_t m = { .icon = ic_alert, .bad = true, .title = t, .step = 1,
                    .action = { "Try again", "Choose another network", "Set the time by hand" } };
    if (why == net_bad_password) {
        m.icon = ic_lock;
        snprintf(t, sizeof t, "That password didn't work");
        m.sub = "Check it and try again. Passwords are case-sensitive.";
    } else if (why == net_not_found) {
        snprintf(t, sizeof t, "Can't find %s", ssid);
        m.sub = "Make sure the clock is in range. It needs a 2.4 GHz network; it can't use 5 GHz.";
    } else {
        snprintf(t, sizeof t, "Couldn't connect to %s", ssid);
        m.sub = "Try again, or choose another network.";
    }
    set_message(st_failed, &m);
}

static void wait_for_time(void)
{
    message_t m = { .icon = ic_check, .spin = true, .title = "Getting the time\xE2\x80\xA6",
                    .sub = "Connected. Asking a time server for the exact time.",
                    .action = { NULL, NULL, "Set the time by hand" }, .step = 2 };
    set_message(st_waiting_time, &m);
}

static void show_welcome(void)
{
    message_t m = { .icon = ic_wifi, .eyebrow = "WELCOME TO LINEAL TIME", .title = "Let's get your clock online",
                    .sub = "It sets its own time over Wi-Fi and keeps it right, even after a power cut. "
                           "It takes about a minute.",
                    .action = { "Choose Wi-Fi network", NULL, "Set the time by hand instead" } };
    set_message(st_welcome, &m);
}

static void confirm_forget(void)
{
    char t[96];
    snprintf(t, sizeof t, "Forget %s?", ssid);
    message_t m = { .icon = ic_wifi, .bad = true, .title = t,
                    .sub = "The clock will stop getting the time over Wi-Fi until you join a network again.",
                    .action = { "Forget", "Cancel", NULL }, .danger_action = true };
    set_message(st_confirm_forget, &m);
}

static void action_clicked(lv_event_t *e)
{
    int which = (int)(intptr_t)lv_event_get_user_data(e);
    if (which == 2) {  // the plain-text action is always the way out to manual time
        manual_cb();
        return;
    }
    switch (status_kind) {
    case st_welcome:
        open_networks();
        break;
    case st_failed:
        if (which == 1) open_networks();
        else if (last_failure == net_bad_password) open_keyboard(false, true);
        else join();
        break;
    case st_joining:
    case st_reconnect:
        open_networks();
        break;
    case st_no_time:
        if (which == 0) wait_for_time();
        else manual_cb();
        break;
    case st_detail:
        if (which == 1) confirm_forget();
        else if (net_status() == net_connected) open_networks();
        else open_keyboard(false, false);
        break;
    case st_confirm_forget:
        if (which == 0) net_forget();
        open_networks();
        break;
    }
}

// ---- Time zone page -----------------------------------------------------------------
static void mark_zones(void)
{
    for (int i = 0; i < tz_count; ++i) {
        bool on = tz_chosen() && i == tz_current();
        lv_obj_set_style_bg_color(zone_tile[i], lv_color_hex(on ? amber : tile_bg), 0);
        lv_obj_set_style_border_color(zone_tile[i], lv_color_hex(on ? amber : line), 0);
        lv_obj_t *n = lv_obj_get_child(zone_tile[i], 0), *p = lv_obj_get_child(zone_tile[i], 1);
        lv_obj_set_style_text_color(n, lv_color_hex(on ? ink : text), 0);
        lv_obj_set_style_text_color(p, lv_color_hex(on ? ink : muted), 0);
    }
}

static void finish_online(void)
{
    int s, d;
    if (net_time_now(&s, &d)) done_cb(true);
    else wait_for_time();
}

static void pick_zone(lv_event_t *e)
{
    tz_choose((int)(intptr_t)lv_event_get_user_data(e));
    mark_zones();
    // From Settings, a new zone is all that was asked for.
    if (zone_from_networks || opened_as == setup_time_zone) done_cb(true);
    else finish_online();
}

static void zone_back_clicked(lv_event_t *e)
{
    (void)e;
    if (zone_from_networks) {
        zone_from_networks = false;
        show_page(pg_networks);
    } else {
        done_cb(false);
    }
}

static void open_zone(void)
{
    mark_zones();
    bool back = opened_as == setup_time_zone || zone_from_networks;
    show_if(zone_back, back);
    place_title(zone_title, zone_hint, back);
    draw_steps(zone_steps, 2);
    show_page(pg_zone);
}

static void zone_from_settings(lv_event_t *e)
{
    (void)e;
    zone_from_networks = true;
    open_zone();
}

// ---- Build ------------------------------------------------------------------------
static lv_obj_t *column(lv_obj_t *p, int x, int w, int gap)
{
    lv_obj_t *c = lv_obj_create(p);
    lv_obj_remove_style_all(c);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(c, x, 0);
    lv_obj_set_size(c, w, ui_height);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(c, gap, 0);
    return c;
}

static void build_message(lv_obj_t *p)
{
    int cy = ui_height / 2;
    msg_disc = ui_box(p, left, cy - disc_d / 2, disc_d, disc_d, amber_tint, LV_RADIUS_CIRCLE);
    msg_icon = lv_obj_create(msg_disc);
    lv_obj_remove_style_all(msg_icon);
    lv_obj_set_size(msg_icon, disc_d, disc_d);
    int ring = disc_d + 32;
    msg_ring = spinner(p, ring, 5, false);
    lv_obj_set_pos(msg_ring, left + disc_d / 2 - ring / 2, cy - ring / 2);

    lv_obj_t *col = column(p, text_x, act_x - 80 - text_x, 0);
    msg_eyebrow = ui_label(col, &font_inter_16, muted, 4, "");
    lv_obj_set_style_pad_bottom(msg_eyebrow, 14, 0);
    msg_title = ui_label(col, &font_inter_light_44, text, 0, "");
    lv_label_set_long_mode(msg_title, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(msg_title, LV_PCT(100));
    msg_sub = ui_label(col, &font_inter_22, muted, 0, "");
    lv_label_set_long_mode(msg_sub, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(msg_sub, 860);
    lv_obj_set_style_text_line_space(msg_sub, 6, 0);
    lv_obj_set_style_pad_top(msg_sub, 16, 0);

    lv_obj_t *acts = column(p, act_x, act_w, 14);
    for (int i = 0; i < 3; ++i) {
        msg_btn[i] = button(acts, 0, 0, act_w, i == 2 ? 52 : 72, i == 0 ? b_primary : i == 1 ? b_secondary : b_link,
                            "", action_clicked, &msg_lbl[i]);
        lv_obj_remove_event_cb(msg_btn[i], action_clicked);
        lv_obj_add_event_cb(msg_btn[i], action_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    msg_steps = steps_box(p);
}

static void build_networks(lv_obj_t *p)
{
    net_back = back_button(p, bar_y, networks_back);
    title_block(p, "Choose your Wi-Fi network", "Strongest first \xC2\xB7 the clock uses 2.4 GHz Wi-Fi",
                &net_title, &net_hint);
    net_steps = steps_box(p);
    const char *again = "Look again";
    again_btn = button(p, 0, bar_y, button_w(again), bar_h, b_secondary, again, rescan, NULL);
    const char *zn = "Time zone";
    zone_btn = button(p, 0, bar_y, button_w(zn), bar_h, b_secondary, zn, zone_from_settings, NULL);

    grid = lv_obj_create(p);
    lv_obj_remove_style_all(grid);
    lv_obj_set_pos(grid, left, grid_y);
    lv_obj_set_size(grid, right - left, grid_h);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_COLUMN_WRAP);
    lv_obj_set_style_pad_row(grid, tile_gap, 0);
    lv_obj_set_style_pad_column(grid, tile_gap, 0);
    lv_obj_set_scroll_dir(grid, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);

    spinner_net = spinner(p, 56, 5, true);
    lv_obj_align(spinner_net, LV_ALIGN_TOP_MID, 0, grid_y + 72);
    grid_note = ui_label(p, &font_inter_20, muted, 0, "");
}

static void build_keyboard(lv_obj_t *p)
{
    enum { row_y = 18, row_h = 68, ta_x = 600, ta_w = 1080 };  // the field lines up with the keys
    back_button(p, row_y + (row_h - bar_h) / 2, kb_back_btn);

    int tx = left + 128 + 24;
    kb_title = ui_label(p, &font_inter_16, muted, 0, "Password for");
    lv_obj_set_pos(kb_title, tx, row_y + 8);
    kb_name = ui_label(p, &font_inter_22, text, 0, "");
    lv_label_set_long_mode(kb_name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(kb_name, ta_x - 24 - tx);
    lv_obj_set_pos(kb_name, tx, row_y + 32);

    kb_ta = lv_textarea_create(p);
    lv_textarea_set_one_line(kb_ta, true);
    lv_obj_set_pos(kb_ta, ta_x, row_y);
    lv_obj_set_size(kb_ta, ta_w, row_h);
    lv_obj_set_style_text_font(kb_ta, &font_inter_light_44, 0);
    lv_obj_set_style_text_color(kb_ta, lv_color_hex(text), 0);
    lv_obj_set_style_bg_color(kb_ta, lv_color_hex(tile_bg), 0);
    lv_obj_set_style_bg_opa(kb_ta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(kb_ta, lv_color_hex(amber), 0);
    lv_obj_set_style_border_width(kb_ta, 2, 0);
    lv_obj_set_style_radius(kb_ta, 16, 0);
    lv_obj_set_style_pad_left(kb_ta, 22, 0);
    lv_obj_set_style_pad_right(kb_ta, 120, 0);
    lv_obj_set_style_pad_top(kb_ta, (row_h - font_inter_light_44.line_height) / 2 - 2, 0);
    lv_obj_set_style_text_color(kb_ta, lv_color_hex(faint), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(kb_ta, lv_color_hex(amber), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(kb_ta, 0, LV_PART_CURSOR);
    lv_obj_set_scrollbar_mode(kb_ta, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_width(kb_ta, 3, LV_PART_CURSOR);
    lv_obj_add_state(kb_ta, LV_STATE_FOCUSED);

    // Show sits inside the field, at its right end.
    kb_show_btn = button(p, ta_x + ta_w - 104, row_y + 10, 94, row_h - 20, b_secondary, "Show", kb_toggle_show,
                         &kb_show_lbl);

    button(p, right - 160, row_y, 160, row_h, b_primary, "Join", kb_event, &kb_go_lbl);

    kb = ui_keyboard_create(p, kb_ta, 104);
    lv_obj_add_event_cb(kb, kb_event, LV_EVENT_READY, NULL);
}

static void build_zone(lv_obj_t *p)
{
    zone_back = back_button(p, bar_y, zone_back_clicked);
    title_block(p, "Where is this clock?", "Pick your time zone \xC2\xB7 daylight saving changes are automatic",
                &zone_title, &zone_hint);
    zone_steps = steps_box(p);
    int cols = 5, rows = 4;
    int tw = (right - left - (cols - 1) * tile_gap) / cols;
    int th = (grid_h - (rows - 1) * tile_gap) / rows;
    for (int i = 0; i < tz_count; ++i) {
        int x = left + (i % cols) * (tw + tile_gap), y = grid_y + (i / cols) * (th + tile_gap);
        lv_obj_t *t = ui_button(p, x, y, tw, th, tile_bg, line, 16);
        lv_obj_t *n = ui_label(t, &font_inter_22, text, 0, tz_zones[i].name);
        lv_obj_set_pos(n, 24, th / 2 - font_inter_22.line_height + 2);
        lv_obj_t *pl = ui_label(t, &font_inter_16, muted, 0, tz_zones[i].places);
        lv_obj_set_pos(pl, 24, th / 2 + 3);
        lv_obj_add_event_cb(t, pick_zone, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        zone_tile[i] = t;
    }
}

lv_obj_t *wifi_setup_create(void (*on_done)(bool online), void (*on_manual)(void))
{
    done_cb = on_done;
    manual_cb = on_manual;
    scr = ui_screen(bg);
    for (int i = 0; i < pg_count; ++i) pages[i] = ui_layer(scr);
    build_message(pages[pg_message]);
    build_networks(pages[pg_networks]);
    build_keyboard(pages[pg_keyboard]);
    build_zone(pages[pg_zone]);
    show_page(pg_message);
    return scr;
}

void wifi_setup_open(int how)
{
    opened_as = how;
    if (how == setup_welcome) {
        show_welcome();
    } else if (how == setup_networks) {
        open_networks();
    } else if (how == setup_time_zone) {
        open_zone();
    } else {  // setup_reconnect: a saved network, waiting for it at boot
        snprintf(ssid, sizeof ssid, "%s", net_saved_ssid());
        char t[96];
        snprintf(t, sizeof t, "Connecting to %s\xE2\x80\xA6", ssid);
        reconnect_warned = false;
        message_t m = { .icon = ic_wifi, .spin = true, .title = t, .sub = "Getting the time over Wi-Fi.",
                        .action = { NULL, NULL, "Set the time by hand" }, .step = 1 };
        set_message(st_reconnect, &m);
    }
    lv_screen_load(scr);
}

void wifi_setup_tick(void)
{
    if (lv_screen_active() != scr) return;
    uint32_t waited = lv_tick_elaps(status_since);
    if (page == pg_networks && scanning) {
        int n = net_scan_results(aps, net_ap_max);
        if (n >= 0) {
            scanning = false;
            ap_count = n;
            show_if(spinner_net, false);
            fill_grid();
        }
    } else if (page == pg_message && status_kind == st_joining) {
        int s = net_status();
        if (s == net_connected) open_zone();
        else if (s == net_bad_password || s == net_not_found || s == net_failed) show_failure(s);
        else if (waited > join_timeout_ms) show_failure(net_failed);
    } else if (page == pg_message && status_kind == st_reconnect) {
        int sec, day;
        if (net_time_now(&sec, &day)) {
            if (tz_chosen()) done_cb(true);
            else open_zone();
        } else if (!reconnect_warned && waited > reconnect_grace_ms && net_status() != net_connected) {
            reconnect_warned = true;
            char t[96];
            snprintf(t, sizeof t, "Can't reach %s", ssid);
            message_t m = { .icon = ic_alert, .bad = true, .title = t,
                            .sub = "Still trying in the background. You can choose another network.",
                            .action = { "Choose another network", NULL, "Set the time by hand" }, .step = 1 };
            set_message(st_reconnect, &m);
        }
    } else if (page == pg_message && status_kind == st_waiting_time) {
        int sec, day;
        if (net_time_now(&sec, &day)) done_cb(true);
        else if (waited > time_timeout_ms) {
            message_t m = { .icon = ic_alert, .bad = true, .title = "Couldn't get the time",
                            .sub = "The clock is online but no time server answered.",
                            .action = { "Keep waiting", "Set the time by hand", NULL }, .step = 2 };
            set_message(st_no_time, &m);
        }
    }
}
