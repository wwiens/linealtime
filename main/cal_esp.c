// ESP32: linked calendars. Each is a calendar's private iCal address (in
// Google Calendar, "Secret address in iCal format"), pasted into a page the
// clock serves on the local network while its Calendar screen is open.
//
// A task downloads every calendar when the clock is online, then every 15
// minutes, reading each feed as it arrives (cal.c). The main loop picks up
// new downloads in cal_poll and works out the coming week for the faces.
//
// Anyone with a calendar's address can read that calendar, so the address is
// kept only in NVS: it is never logged, shown on the clock or sent back by the
// setup page.
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "http_guard.h"
#include "esp_crt_bundle.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *tag = "cal";

enum { sync_every_ms = 15 * 60 * 1000, retry_ms = 2 * 60 * 1000, max_download = 8 << 20, occ_max = 240 };

typedef struct {
    char url[cal_url_max];
    uint32_t color;
} link_t;

typedef struct {
    uint8_t version, count;
    link_t items[cal_max];
} saved_t;

static saved_t saved;
static cal_info_t info[cal_max];
static cal_feed_t *feeds[cal_max];
static SemaphoreHandle_t lock;
static TaskHandle_t task;
static volatile bool fresh = true;  // cal_poll should work out the week again
static int32_t shown_today = -1;
static int shown_weekday = -1;
static cal_occ_t *occ;
static httpd_handle_t server;

const bool cal_supported = true;

// The colours on offer, as on the faces' sample events.
static const uint32_t palette[] = { 0x7CC4FF, 0xB8F28A, 0xFFD36B, 0xFF8FA3, 0xC9A7FF, 0x6EE7D8 };
enum { palette_n = sizeof palette / sizeof palette[0] };

static void take(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
}

static void give(void)
{
    xSemaphoreGive(lock);
}

static void save(void)
{
    saved.version = 1;
    storage_save("calendars", &saved, sizeof saved);
}

// ---- Downloading ------------------------------------------------------------------
typedef struct {
    cal_feed_t *feed;
    int bytes;
} download_t;

static esp_err_t on_http(esp_http_client_event_t *e)
{
    download_t *d = e->user_data;
    // Only the final page's body: not a redirect's.
    if (e->event_id == HTTP_EVENT_ON_DATA && esp_http_client_get_status_code(e->client) == 200 &&
        d->bytes < max_download) {
        cal_feed_put(d->feed, e->data, e->data_len);
        d->bytes += e->data_len;
    }
    return ESP_OK;
}

static const char *status_word(int s)
{
    static const char *const w[] = { "never", "syncing", "ok", "no network", "unreachable", "refused",
                                     "not a calendar" };
    return s >= 0 && s <= cal_not_ical ? w[s] : "?";
}

// Returns false if it should be tried again soon.
static bool sync_one(int i)
{
    char *url = malloc(cal_url_max);
    if (!url) return false;
    take();
    if (i >= saved.count) {
        give();
        free(url);
        return true;
    }
    memcpy(url, saved.items[i].url, cal_url_max);
    if (info[i].status == cal_never) info[i].status = cal_syncing;
    give();

    int32_t today = cal_today();
    download_t d = { cal_feed_new(today - 1, today + 8), 0 };
    int64_t t0 = esp_timer_get_time();
    int status = cal_unreachable, code = 0;
    if (d.feed) {
        esp_http_client_config_t cfg = {
            .url = url,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .timeout_ms = 20000,
            .buffer_size = 4096,
            .buffer_size_tx = 2048,  // the request line holds the long address
            .event_handler = on_http,
            .user_data = &d,
            .max_redirection_count = 5,
        };
        esp_http_client_handle_t c = esp_http_client_init(&cfg);
        esp_err_t err = c ? esp_http_client_perform(c) : ESP_FAIL;
        if (c) {
            code = esp_http_client_get_status_code(c);
            esp_http_client_cleanup(c);
        }
        cal_feed_end(d.feed);
        // Google answers a wrong or non-public address with 401/403/404: that's a refusal, not a
        // network problem (perform() reports an error for a 401 too).
        if (code >= 400) status = cal_refused;
        else if (err != ESP_OK) status = cal_unreachable;
        else if (code != 200) status = cal_refused;
        else if (!cal_feed_ok(d.feed)) status = cal_not_ical;
        else status = cal_ok;
    }
    ESP_LOGI(tag, "Calendar %d: %s (HTTP %d, %d KB, %d ms)", i + 1, status_word(status), code, d.bytes / 1024,
             (int)((esp_timer_get_time() - t0) / 1000));
    if (status == cal_refused) {
        // The address's shape only, never the address: which kind of Google link it is.
        bool google = strstr(url, "calendar.google.com/") != NULL;
        ESP_LOGI(tag, "Calendar %d address: %s, %s, %d chars", i + 1, google ? "Google" : "not Google",
                 strstr(url, "/private-") ? "secret" : strstr(url, "/public/") ? "public" : "other kind",
                 (int)strlen(url));
    }

    take();
    // Still the same calendar? (It may have been removed meanwhile.)
    if (i < saved.count && !strcmp(saved.items[i].url, url)) {
        info[i].status = status;
        info[i].http = code;
        if (status == cal_ok) {
            cal_feed_free(feeds[i]);
            feeds[i] = d.feed;
            d.feed = NULL;
            info[i].synced = (int64_t)time(NULL);
            const char *name = cal_feed_name(feeds[i]);
            // A Google account's main calendar is named after its email address.
            snprintf(info[i].name, sizeof info[i].name, "%s",
                     !name[0] ? "Calendar" : strchr(name, '@') ? "My calendar" : name);
            fresh = true;
        }
    }
    give();
    cal_feed_free(d.feed);
    free(url);
    return status == cal_ok || status == cal_refused || status == cal_not_ical;
}

static void sync_task(void *arg)
{
    (void)arg;
    for (;;) {
        int sec, weekday, n;
        take();
        n = saved.count;
        give();
        uint32_t wait = sync_every_ms;
        if (n && (net_status() != net_connected || !net_time_now(&sec, &weekday))) {
            take();
            for (int i = 0; i < saved.count; ++i)
                if (info[i].status == cal_never || info[i].status == cal_syncing) info[i].status = cal_no_network;
            give();
            wait = 5000;  // until the network is up
        } else {
            // A download that breaks off (a stalled connection) usually works on the next try.
            for (int i = 0; i < n; ++i) {
                bool done = false;
                for (int attempt = 0; attempt < 3 && !done; ++attempt) {
                    if (attempt) vTaskDelay(pdMS_TO_TICKS(2000));
                    done = sync_one(i);
                }
                if (!done) wait = retry_ms;
            }
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
    }
}

// ---- API ------------------------------------------------------------------------------
void cal_start(void)
{
    if (!storage_load("calendars", &saved, sizeof saved) || saved.version != 1 || saved.count > cal_max)
        memset(&saved, 0, sizeof saved);
    for (int i = 0; i < saved.count; ++i) {
        saved.items[i].url[cal_url_max - 1] = 0;
        info[i] = (cal_info_t){ .color = saved.items[i].color, .status = cal_never };
        snprintf(info[i].name, sizeof info[i].name, "Calendar");
    }
    lock = xSemaphoreCreateMutex();
    occ = heap_caps_malloc(occ_max * sizeof *occ, MALLOC_CAP_SPIRAM);
    xTaskCreate(sync_task, "calendar", 10240, NULL, 2, &task);
    ESP_LOGI(tag, "%d calendar%s linked", saved.count, saved.count == 1 ? "" : "s");
}

int cal_count(void)
{
    return saved.count;
}

bool cal_info(int i, cal_info_t *out)
{
    if (!lock) return false;
    take();
    bool ok = i >= 0 && i < saved.count;
    if (ok) *out = info[i];
    give();
    return ok;
}

void cal_sync_now(void)
{
    if (task) xTaskNotifyGive(task);
}

void cal_poll(void)
{
    if (!lock || !occ) return;
    int32_t today = cal_today();
    int weekday = clock_weekday();
    if (!fresh && today == shown_today && weekday == shown_weekday) return;
    if (!clock_date(NULL, NULL, NULL, NULL)) return;  // no date yet
    int n = 0;
    take();
    fresh = false;
    bool any = saved.count > 0;
    for (int i = 0; i < saved.count; ++i) {
        info[i].events = 0;
        if (!feeds[i]) continue;
        int k = cal_feed_week(feeds[i], today, saved.items[i].color, occ + n, occ_max - n);
        for (int j = n; j < n + k; ++j) info[i].events += !occ[j].all_day;
        n += k;
    }
    give();
    // Counts only: titles stay off the log.
    if (any) {
        int timed = 0;
        for (int j = 0; j < n; ++j) timed += !occ[j].all_day;
        ESP_LOGI(tag, "This week: %d timed, %d all-day", timed, n - timed);
    }
    events_set_week(occ, n, weekday, any);
    shown_today = today;
    shown_weekday = weekday;
}

// ---- The setup page ------------------------------------------------------------------
static void put(httpd_req_t *r, const char *s)
{
    httpd_resp_send_chunk(r, s, HTTPD_RESP_USE_STRLEN);
}

static void send_escaped(httpd_req_t *r, const char *s)
{
    char buf[160];
    int n = 0;
    for (; *s; ++s) {
        const char *rep = *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : *s == '&' ? "&amp;" : *s == '"' ? "&quot;" : NULL;
        if (n > (int)sizeof buf - 8) buf[n] = 0, put(r, buf), n = 0;
        if (rep) n += sprintf(buf + n, "%s", rep);
        else buf[n++] = *s;
    }
    buf[n] = 0;
    put(r, buf);
}

static const char page_head[] =
    "<!DOCTYPE html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Lineal Time calendars</title><style>"
    "body{font:16px/1.5 system-ui,sans-serif;background:#0b0b0d;color:#f2f3f5;margin:0;padding:24px}"
    "main{max-width:640px;margin:auto}h1{font-weight:500;font-size:26px;margin:0 0 4px}"
    "p,li{color:#b5b9c2}.card{background:#141519;border:1px solid #2a2c33;border-radius:14px;padding:18px;margin:16px 0}"
    ".row{display:flex;gap:12px;align-items:center}.dot{width:14px;height:14px;border-radius:50%;flex:none}"
    ".name{flex:1}.state{color:#8e929c;font-size:14px}"
    "textarea{width:100%;box-sizing:border-box;background:#0b0b0d;color:#f2f3f5;border:1px solid #2a2c33;"
    "border-radius:10px;padding:10px;font:14px ui-monospace,monospace;height:84px}"
    "button{background:#ffb15c;color:#2a1a08;border:0;border-radius:10px;padding:10px 18px;font:600 15px system-ui}"
    "button.quiet{background:#16171b;color:#f2f3f5;border:1px solid #2a2c33}"
    ".colors{display:flex;gap:10px;margin:12px 0}.colors input{display:none}"
    ".colors span{display:block;width:30px;height:30px;border-radius:50%;border:3px solid transparent}"
    ".colors input:checked+span{border-color:#f2f3f5}.note{color:#ffb15c}"
    "</style>";

// Turns away other sites and other host names (see http_guard.h).
static bool refused(httpd_req_t *r)
{
    if (http_from_this_clock(r)) return false;
    httpd_resp_set_status(r, "403 Forbidden");
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_sendstr(r, "Open this page from the address the clock shows.");
    return true;
}

static esp_err_t page(httpd_req_t *r)
{
    if (refused(r)) return ESP_OK;
    char buf[256];
    cal_info_t in[cal_max];
    int n = 0;
    take();
    n = saved.count;
    memcpy(in, info, sizeof in);
    give();
    bool busy = false;
    for (int i = 0; i < n; ++i) busy |= in[i].status == cal_never || in[i].status == cal_syncing;

    httpd_resp_set_type(r, "text/html");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    put(r, page_head);
    if (busy) put(r, "<meta http-equiv=refresh content=4>");
    put(r, "</head><body><main><h1>Lineal Time calendars</h1>"
            "<p>The clock shows the coming week from up to three calendars. "
            "It downloads them every 15 minutes.</p>");
    char q[16] = "";
    if (httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK) {
        if (!strcmp(q, "added")) put(r, "<p class=note>Linked. The clock is downloading it now.</p>");
        else if (!strcmp(q, "bad"))
            put(r, "<p class=note>That doesn't look like a calendar address. It should start with "
                    "https:// and end in .ics.</p>");
        else if (!strcmp(q, "full")) put(r, "<p class=note>Three calendars are linked already.</p>");
        else if (!strcmp(q, "google"))
            put(r, "<p class=note>That's a link for opening the calendar in a browser, which the clock can't "
                    "download. In Google Calendar's settings, under <i>Integrate calendar</i>, copy "
                    "<i>Secret address in iCal format</i> instead. It contains <i>/ical/</i> and "
                    "<i>/private-</i> and ends in <i>basic.ics</i>.</p>");
    }
    for (int i = 0; i < n; ++i) {
        const char *state = in[i].status == cal_ok ? "Up to date" : in[i].status == cal_refused ? "Refused"
                          : in[i].status == cal_not_ical ? "Not a calendar feed"
                          : in[i].status == cal_unreachable ? "Couldn't reach it"
                          : in[i].status == cal_no_network ? "Waiting for Wi-Fi" : "Downloading...";
        snprintf(buf, sizeof buf, "<div class='card row'><span class=dot style='background:#%06X'></span>"
                                  "<div class=name>", (unsigned)in[i].color);
        put(r, buf);
        send_escaped(r, in[i].name);
        snprintf(buf, sizeof buf, "<div class=state>%s", state);
        put(r, buf);
        if (in[i].status == cal_ok) {
            snprintf(buf, sizeof buf, " &middot; %d event%s this week", in[i].events, in[i].events == 1 ? "" : "s");
            put(r, buf);
        } else if (in[i].status == cal_refused) {
            snprintf(buf, sizeof buf, in[i].http == 401 || in[i].http == 403
                                          ? " (HTTP %d). Google only shares a private calendar through its "
                                            "<b>Secret address in iCal format</b>, not the public one. Remove this "
                                            "one and link that address."
                                          : " (HTTP %d). If you reset the secret address, link the new one.",
                     in[i].http);
            put(r, buf);
        }
        snprintf(buf, sizeof buf, "</div></div><form method=post action=/remove><input type=hidden name=i value=%d>"
                                  "<button class=quiet>Remove</button></form></div>", i);
        put(r, buf);
    }
    if (n < cal_max) {
        put(r, "<form class=card method=post action=/add><b>Link a calendar</b>"
                "<ol><li>On a computer, open Google Calendar and click Settings (the gear).</li>"
                "<li>Under <i>Settings for my calendars</i>, pick the calendar, then <i>Integrate calendar</i>.</li>"
                "<li>Copy <i>Secret address in iCal format</i> and paste it here.</li></ol>"
                "<p>Google's phone app doesn't show this address. Anyone with it can read the calendar, "
                "so the clock keeps it to itself.</p>"
                "<textarea name=url placeholder='https://calendar.google.com/calendar/ical/.../basic.ics' "
                "autocomplete=off spellcheck=false required></textarea><div class=colors>");
        for (int c = 0; c < palette_n; ++c) {
            snprintf(buf, sizeof buf, "<label><input type=radio name=color value=%d%s><span style='background:#%06X'>"
                                      "</span></label>", c, c == n ? " checked" : "", (unsigned)palette[c]);
            put(r, buf);
        }
        put(r, "</div><button>Link calendar</button></form>");
    }
    put(r, "<p>This page works only while the Calendar screen is open on the clock.</p></main></body></html>");
    httpd_resp_send_chunk(r, NULL, 0);
    return ESP_OK;
}

static void redirect(httpd_req_t *r, const char *to)
{
    httpd_resp_set_status(r, "303 See Other");
    httpd_resp_set_hdr(r, "Location", to);
    httpd_resp_send(r, NULL, 0);
}

static int hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// A form field from an application/x-www-form-urlencoded body, decoded.
static bool field(const char *body, const char *key, char *out, int size)
{
    int k = (int)strlen(key);
    for (const char *p = body; p && *p;) {
        if (!strncmp(p, key, k) && p[k] == '=') {
            p += k + 1;
            int n = 0;
            while (*p && *p != '&' && n < size - 1) {
                if (*p == '+') out[n++] = ' ', ++p;
                else if (*p == '%' && hex(p[1]) >= 0 && hex(p[2]) >= 0) out[n++] = (char)(hex(p[1]) * 16 + hex(p[2])), p += 3;
                else out[n++] = *p++;
            }
            out[n] = 0;
            return true;
        }
        p = strchr(p, '&');
        if (p) ++p;
    }
    return false;
}

static char *read_body(httpd_req_t *r)
{
    int len = r->content_len;
    if (len <= 0 || len > 4096) return NULL;
    char *body = malloc(len + 1);
    if (!body) return NULL;
    int got = 0;
    while (got < len) {
        int k = httpd_req_recv(r, body + got, len - got);
        if (k <= 0) {
            free(body);
            return NULL;
        }
        got += k;
    }
    body[got] = 0;
    return body;
}

static esp_err_t add(httpd_req_t *r)
{
    if (refused(r)) return ESP_OK;
    char *body = read_body(r), *url = malloc(cal_url_max + 8), c[4] = "0";
    bool ok = body && url && field(body, "url", url, cal_url_max + 8);
    if (body) field(body, "color", c, sizeof c);
    free(body);
    if (ok) {
        // Trim, and accept webcal:// (what some calendar apps hand out).
        char *s = url, *e;
        while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') ++s;
        for (e = s + strlen(s); e > s && (e[-1] == ' ' || e[-1] == '\n' || e[-1] == '\r' || e[-1] == '\t'); --e) {}
        *e = 0;
        if (!strncmp(s, "webcal://", 9)) {
            memmove(s + 8, s + 9, strlen(s + 9) + 1);  // "webcal://" -> "https://"
            memcpy(s, "https://", 8);
        }
        ok = !strncmp(s, "https://", 8) && strlen(s) < cal_url_max && !strpbrk(s, " \"<>");
        if (ok) memmove(url, s, strlen(s) + 1);
    }
    // A Google Calendar link that isn't an iCal feed (the "?cid=" sharing link, an embed link) answers
    // the clock with 401. Say which address to use instead.
    bool google_page = ok && strstr(url, "calendar.google.com/") && !strstr(url, "/ical/");
    if (!ok || google_page) {
        free(url);
        redirect(r, google_page ? "/?google" : "/?bad");
        return ESP_OK;
    }
    int color = atoi(c);
    take();
    bool full = saved.count >= cal_max;
    if (!full) {
        int i = saved.count++;
        snprintf(saved.items[i].url, cal_url_max, "%s", url);
        saved.items[i].color = palette[color >= 0 && color < palette_n ? color : 0];
        info[i] = (cal_info_t){ .color = saved.items[i].color, .status = cal_syncing };
        snprintf(info[i].name, sizeof info[i].name, "Calendar");
        feeds[i] = NULL;
        save();
        fresh = true;
    }
    give();
    free(url);
    if (!full) {
        ESP_LOGI(tag, "Calendar linked");
        cal_sync_now();
    }
    redirect(r, full ? "/?full" : "/?added");
    return ESP_OK;
}

static esp_err_t remove_one(httpd_req_t *r)
{
    if (refused(r)) return ESP_OK;
    char *body = read_body(r), v[4] = "";
    int i = body && field(body, "i", v, sizeof v) ? atoi(v) : -1;
    free(body);
    take();
    if (i >= 0 && i < saved.count) {
        cal_feed_free(feeds[i]);
        for (int k = i; k < saved.count - 1; ++k) {
            saved.items[k] = saved.items[k + 1];
            info[k] = info[k + 1];
            feeds[k] = feeds[k + 1];
        }
        --saved.count;
        memset(&saved.items[saved.count], 0, sizeof saved.items[0]);
        feeds[saved.count] = NULL;
        save();
        fresh = true;
        ESP_LOGI(tag, "Calendar removed");
    }
    give();
    redirect(r, "/");
    return ESP_OK;
}

bool cal_server_start(char *address, int size)
{
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip;
    if (!netif || esp_netif_get_ip_info(netif, &ip) != ESP_OK || !ip.ip.addr) return false;
    snprintf(address, size, "http://" IPSTR, IP2STR(&ip.ip));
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
        { .uri = "/add", .method = HTTP_POST, .handler = add },
        { .uri = "/remove", .method = HTTP_POST, .handler = remove_one },
    };
    for (int i = 0; i < 3; ++i) httpd_register_uri_handler(server, &uris[i]);
    ESP_LOGI(tag, "Setup page is up");
    return true;
}

void cal_server_stop(void)
{
    if (!server) return;
    httpd_stop(server);
    server = NULL;
    ESP_LOGI(tag, "Setup page is down");
}
