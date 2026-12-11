// Software updates over Wi-Fi.
//
// The flash has two app slots (partitions.csv). While the Software screen is
// open, the clock serves a page where a new firmware file can be uploaded (or
// sent with tools/send_update.sh). The file goes into the slot the clock isn't
// running from, is checked, and becomes the one to boot; then the clock
// restarts.
//
// A new version has to prove itself: it counts as good once it has run for
// 30 seconds and rejoined Wi-Fi (so a broken version can never cut off the
// next update). If it crashes first, the bootloader goes back to the previous
// version on the next start; if it can't rejoin Wi-Fi within three minutes, it
// goes back itself.
#include "ui.h"
#include "cp_update.h"
#include "http_guard.h"
#include <stdio.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *tag = "update";
const bool update_supported = true;

enum { prove_after_us = 30 * 1000000LL, give_up_after_us = 3 * 60 * 1000000LL };

static bool pending;  // this version is new and not yet confirmed
static char note[112];
static bool note_problem;
static char built[40];
static httpd_handle_t server;
static volatile int state = update_waiting, percent;
static const char *volatile why = "";
static bool stop_wanted;  // the screen closed while a file was arriving
// The panel flickers while a file arrives and is written, so the screen goes
// dark for the install: the upload asks, the main loop does it and answers.
static volatile bool dark_wanted, dark;
bool update_wants_dark(void) { return dark_wanted; }
void update_is_dark(bool d) { dark = d; }

// ---- This version ----------------------------------------------------------------
void update_start(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        pending = true;
        snprintf(note, sizeof note, "New version \xC2\xB7 checking that it works");
    }
    const esp_partition_t *bad = esp_ota_get_last_invalid_partition();
    esp_app_desc_t d;
    if (!pending && bad && esp_ota_get_partition_description(bad, &d) == ESP_OK) {
        snprintf(note, sizeof note, "Version %.16s didn't work, so the clock went back to this one.", d.version);
        note_problem = true;
        ESP_LOGW(tag, "Version %.32s in %s didn't work; went back to this one", d.version, bad->label);
    }
    ESP_LOGI(tag, "Running %s from %s%s", esp_app_get_description()->version, running->label,
             pending ? " (new, not yet confirmed)" : "");
}

void update_tick(void)
{
    if (stop_wanted && state != update_receiving) update_server_stop();
    if (!pending) return;
    int64_t up = esp_timer_get_time();
    bool online = net_status() == net_connected;
    if (up > prove_after_us && (online || !net_has_saved())) {
        esp_ota_mark_app_valid_cancel_rollback();
        pending = false;
        snprintf(note, sizeof note, "Updated over Wi-Fi \xC2\xB7 working");
        ESP_LOGI(tag, "New version confirmed");
        cp_update_confirmed();  // Wi-Fi chip firmware that waited for this
    } else if (up > give_up_after_us) {
        ESP_LOGW(tag, "New version can't rejoin Wi-Fi; going back to the previous one");
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}

const char *update_version(void)
{
    return esp_app_get_description()->version;
}

const char *update_built(void)
{
    if (!built[0]) {
        const esp_app_desc_t *d = esp_app_get_description();  // "Dec 10 2026", "15:05:01"
        int h = 0, m = 0;
        sscanf(d->time, "%d:%d", &h, &m);
        char t[16];
        snprintf(built, sizeof built, "%.12s, %s", d->date, clock_format_full(h * 60 + m, t, sizeof t));
    }
    return built;
}

const char *update_note(void)
{
    return note;
}

bool update_note_is_problem(void)
{
    return note_problem;
}

const char *update_chip_version(void)
{
    return cp_update_version();
}

void update_get_status(update_status_t *out)
{
    out->state = state;
    out->percent = percent;
    out->why = why;
}

// ---- The page --------------------------------------------------------------------
static esp_err_t page(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    char buf[160];
    httpd_resp_send_chunk(r,
        "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>Lineal Time software</title><style>"
        "body{font:16px/1.5 -apple-system,system-ui,sans-serif;background:#0b0b0d;color:#f2f3f5;margin:0;padding:32px}"
        "main{max-width:560px;margin:auto}h1{font-size:15px;letter-spacing:4px;color:#8e929c;font-weight:500}"
        ".card{background:#141519;border:1px solid #2a2c33;border-radius:16px;padding:24px;margin:16px 0}"
        "button{font:inherit;font-weight:600;background:#ffb15c;color:#2a1a08;border:0;border-radius:12px;"
        "padding:12px 24px;margin-top:16px}button:disabled{opacity:.4}"
        ".muted{color:#8e929c}#msg{margin-top:16px;min-height:1.5em}progress{width:100%;margin-top:16px}"
        "code{background:#1d1f25;padding:2px 6px;border-radius:6px}</style><main><h1>LINEAL TIME SOFTWARE</h1>"
        "<div class=card>", HTTPD_RESP_USE_STRLEN);
    snprintf(buf, sizeof buf, "<b>This clock runs %.32s</b><div class=muted>Built %s</div></div>", update_version(),
             update_built());
    httpd_resp_send_chunk(r, buf, HTTPD_RESP_USE_STRLEN);
    httpd_resp_send_chunk(r,
        "<div class=card><b>Install a new version</b>"
        "<p class=muted>Choose the firmware file, <code>build/linealtime.bin</code>. The clock checks it, "
        "installs it and restarts. If the new version doesn't work, it goes back to this one.</p>"
        "<input type=file id=f accept='.bin'><br><button id=go disabled>Install</button>"
        "<progress id=p max=100 value=0 hidden></progress><div id=msg></div></div></main><script>"
        "const f=document.getElementById('f'),go=document.getElementById('go'),"
        "p=document.getElementById('p'),msg=document.getElementById('msg');"
        "f.onchange=()=>{go.disabled=!f.files.length};"
        "go.onclick=()=>{const x=new XMLHttpRequest();go.disabled=f.disabled=true;p.hidden=false;"
        "msg.textContent='Sending\\u2026';x.upload.onprogress=e=>{if(e.lengthComputable)p.value=e.loaded*100/e.total};"
        "x.onload=()=>{msg.textContent=x.responseText;if(x.status!=200){go.disabled=f.disabled=false;p.hidden=true}};"
        "x.onerror=()=>{msg.textContent='The clock stopped answering. Is the Software screen still open?';"
        "go.disabled=f.disabled=false};x.open('POST','/update');"
        "x.setRequestHeader('Content-Type','application/octet-stream');x.send(f.files[0])};"
        "</script>", HTTPD_RESP_USE_STRLEN);
    return httpd_resp_send_chunk(r, NULL, 0);
}

static void restart(void *arg)
{
    (void)arg;
    esp_restart();
}

static esp_err_t fail(httpd_req_t *r, esp_ota_handle_t h, const char *reason)
{
    if (h) esp_ota_abort(h);
    dark_wanted = false;  // the screen comes back to say why
    why = reason;
    state = update_failed;
    ESP_LOGW(tag, "Update refused: %s", reason);
    httpd_resp_set_status(r, "400 Bad Request");
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(r, reason);
}

// Reads exactly n bytes of the body (fewer only at its end).
static int read_body(httpd_req_t *r, char *buf, int n)
{
    int got = 0, timeouts = 0;
    while (got < n) {
        int k = httpd_req_recv(r, buf + got, n - got);
        if (k == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 4) continue;
        if (k <= 0) return got ? got : -1;
        got += k;
        timeouts = 0;
    }
    return got;
}

static esp_err_t upload(httpd_req_t *r)
{
    if (state == update_installed) {
        httpd_resp_set_type(r, "text/plain; charset=utf-8");
        return httpd_resp_sendstr(r, "Already installed. The clock is restarting.");
    }
    // The page sends the file as application/octet-stream, which a browser
    // won't send to another site without asking it first.
    char type[32] = "";
    httpd_req_get_hdr_value_str(r, "Content-Type", type, sizeof type);
    if (!http_from_this_clock(r) || strcmp(type, "application/octet-stream")) {
        httpd_resp_set_status(r, "403 Forbidden");
        httpd_resp_set_type(r, "text/plain; charset=utf-8");
        return httpd_resp_sendstr(r, "Send the file from the clock's own page or tools/send_update.sh.");
    }
    const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
    int len = (int)r->content_len;
    if (!slot) return fail(r, 0, "This clock has no room for updates. Flash it over USB once.");
    if (len <= 0) return fail(r, 0, "Send the firmware file as the body of the request.");
    if (len > (int)slot->size) return fail(r, 0, "That file is too big to be Lineal Time firmware.");

    enum { chunk = 4096 };
    char *buf = malloc(chunk);
    if (!buf) return fail(r, 0, "The clock is out of memory. Restart it and try again.");
    state = update_receiving;
    percent = 0;
    ESP_LOGI(tag, "Receiving %d KB into %s", len / 1024, slot->label);

    // The first block holds the image header and the app description: check
    // it's firmware for this chip and this project before writing anything.
    int n = read_body(r, buf, len < chunk ? len : chunk);
    const esp_image_header_t *ih = (const esp_image_header_t *)buf;
    const esp_app_desc_t *ad =
        (const esp_app_desc_t *)(buf + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t));
    bool ours = n >= (int)(sizeof *ih + sizeof(esp_image_segment_header_t) + sizeof *ad) &&
                ih->magic == ESP_IMAGE_HEADER_MAGIC && ih->chip_id == CONFIG_IDF_FIRMWARE_CHIP_ID &&
                ad->magic_word == ESP_APP_DESC_MAGIC_WORD &&
                (!strncmp(ad->project_name, esp_app_get_description()->project_name, sizeof ad->project_name) ||
                 !strncmp(ad->project_name, "clockline", sizeof ad->project_name));  // the project's old name
    if (!ours) {
        free(buf);
        return fail(r, 0, "That file isn't Lineal Time firmware for this board.");
    }
    char version[33];
    snprintf(version, sizeof version, "%.32s", ad->version);
    // Screen off before the rest arrives; the main loop answers within a tick.
    dark_wanted = true;
    for (int i = 0; i < 40 && !dark; i++) vTaskDelay(pdMS_TO_TICKS(25));

    esp_ota_handle_t h = 0;
    esp_err_t err = esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &h);
    if (err != ESP_OK) {
        free(buf);
        return fail(r, 0, "Couldn't start the install. Try again.");
    }
    int done = 0;
    while (n > 0) {
        if (esp_ota_write(h, buf, n) != ESP_OK) {
            free(buf);
            return fail(r, h, "Writing the new version failed. Try again.");
        }
        done += n;
        percent = (int)((int64_t)done * 100 / len);
        if (done >= len) break;
        n = read_body(r, buf, len - done < chunk ? len - done : chunk);
    }
    free(buf);
    if (done < len) return fail(r, h, "The file stopped arriving partway. Try again.");
    err = esp_ota_end(h);
    if (err != ESP_OK)
        return fail(r, 0, err == ESP_ERR_OTA_VALIDATE_FAILED ? "The file is damaged. Build it again and retry."
                                                             : "Finishing the install failed. Try again.");
    if (esp_ota_set_boot_partition(slot) != ESP_OK) return fail(r, 0, "Couldn't switch to the new version.");

    state = update_installed;
    percent = 100;
    ESP_LOGI(tag, "Installed %s; restarting", version);
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_sendstr(r, "Installed. The clock is restarting with the new version.");
    // Restart once the answer is on its way.
    static esp_timer_handle_t t;
    const esp_timer_create_args_t a = { .callback = restart, .name = "update_restart" };
    if (!t) esp_timer_create(&a, &t);
    esp_timer_start_once(t, 1500 * 1000);
    return ESP_OK;
}

bool update_server_start(char *address, int size)
{
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip;
    if (!netif || esp_netif_get_ip_info(netif, &ip) != ESP_OK || !ip.ip.addr) return false;
    snprintf(address, size, "http://" IPSTR, IP2STR(&ip.ip));
    stop_wanted = false;  // open again: keep serving
    if (state != update_installed && state != update_receiving) state = update_waiting;
    if (server) return true;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 6144;
    cfg.lru_purge_enable = true;
    if (httpd_start(&server, &cfg) != ESP_OK) {
        server = NULL;
        return false;
    }
    const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = page },
        { .uri = "/update", .method = HTTP_POST, .handler = upload },
    };
    for (int i = 0; i < 2; ++i) httpd_register_uri_handler(server, &uris[i]);
    ESP_LOGI(tag, "Update page is up");
    return true;
}

void update_server_stop(void)
{
    stop_wanted = server && state == update_receiving;
    if (!server || stop_wanted) return;  // never cut off an install: update_tick stops it after
    httpd_stop(server);
    server = NULL;
    ESP_LOGI(tag, "Update page is down");
}
