// ESP32: Wi-Fi through the ESP32-C6 over SDIO (esp_hosted + esp_wifi_remote),
// and network time. The network is chosen on the display (wifi_setup.c) and
// saved in NVS; this file scans, joins, reconnects and reports why a join
// failed. The UI polls net_status() and net_scan_results().
#include "ui.h"
#include "cp_update.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"

static const char *tag = "net";

typedef struct {
    uint8_t version;
    char ssid[33];
    char password[65];
} saved_wifi_t;

static saved_wifi_t saved;              // the network we keep joining
static saved_wifi_t trying;             // a network being tried from setup
static volatile int status = net_none;
static volatile bool synced, ready, joining, scanning;
static volatile int scan_count = -1;    // -1 while scanning
static net_ap_t scan_list[net_ap_max];
static int attempts;
static esp_timer_handle_t retry_timer;
// Keeps a retry of the saved network from landing in the middle of a join.
static SemaphoreHandle_t join_lock;
static bool loaded;

static void load_saved(void)
{
    if (loaded) return;
    loaded = true;
    if (!storage_load("wifi", &saved, sizeof saved) || saved.version != 1) memset(&saved, 0, sizeof saved);
    saved.ssid[sizeof saved.ssid - 1] = saved.password[sizeof saved.password - 1] = 0;
}

const bool net_supported = true;

// ---- Helpers --------------------------------------------------------------------
static void connect_to(const saved_wifi_t *w)
{
    wifi_config_t wc = { 0 };
    memcpy(wc.sta.ssid, w->ssid, strlen(w->ssid));
    memcpy(wc.sta.password, w->password, strlen(w->password));
    wc.sta.threshold.authmode = w->password[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
    wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_connect();
}

static void retry(void *arg)
{
    (void)arg;
    if (!join_lock) return;
    xSemaphoreTake(join_lock, portMAX_DELAY);
    if (!joining && !scanning && saved.ssid[0] && status != net_connected) connect_to(&saved);
    xSemaphoreGive(join_lock);
}

static bool password_problem(int reason)
{
    return reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_AUTH_FAIL ||
           reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_MIC_FAILURE ||
           reason == WIFI_REASON_802_1X_AUTH_FAILED;
}

static bool not_found(int reason)
{
    return reason == WIFI_REASON_NO_AP_FOUND || reason == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY ||
           reason == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD ||
           reason == WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD;
}

static void collect_scan(void)
{
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    wifi_ap_record_t *recs = n ? calloc(n, sizeof *recs) : NULL;
    if (recs) esp_wifi_scan_get_ap_records(&n, recs);
    else {
        esp_wifi_clear_ap_list();
        n = 0;
    }
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const char *ssid = (const char *)recs[i].ssid;
        if (!ssid[0]) continue;  // hidden network
        int k = 0;
        while (k < count && strcmp(scan_list[k].ssid, ssid)) ++k;
        if (k < count) {  // same name on another access point: keep the strongest
            if (recs[i].rssi > scan_list[k].rssi) scan_list[k].rssi = recs[i].rssi;
            continue;
        }
        if (count == net_ap_max) continue;
        snprintf(scan_list[count].ssid, sizeof scan_list[count].ssid, "%s", ssid);
        scan_list[count].rssi = recs[i].rssi;
        scan_list[count].secure = recs[i].authmode != WIFI_AUTH_OPEN;
        ++count;
    }
    free(recs);
    // Strongest first.
    for (int i = 1; i < count; ++i)
        for (int j = i; j > 0 && scan_list[j - 1].rssi < scan_list[j].rssi; --j) {
            net_ap_t t = scan_list[j];
            scan_list[j] = scan_list[j - 1];
            scan_list[j - 1] = t;
        }
    scanning = false;
    scan_count = count;
}

// ---- Events (Wi-Fi event task) --------------------------------------------------------
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (saved.ssid[0]) {
            status = net_connecting;
            connect_to(&saved);
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        collect_scan();
        retry(NULL);  // a saved network waits while we scan
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = data;
        if (joining) {
            if (d->reason == WIFI_REASON_ASSOC_LEAVE) return;  // we dropped the old network
            // A few tries before giving up: the first handshake sometimes fails.
            if (++attempts < 3 && !not_found(d->reason)) {
                ESP_LOGW(tag, "Join attempt %d failed (reason %d), retrying", attempts, d->reason);
                connect_to(&trying);
                return;
            }
            ESP_LOGW(tag, "Join failed (reason %d)", d->reason);
            joining = false;
            status = password_problem(d->reason) ? net_bad_password
                   : not_found(d->reason)        ? net_not_found
                                                  : net_failed;
            // Go back to the saved network, if there is one.
            if (saved.ssid[0]) esp_timer_start_once(retry_timer, 2 * 1000000);
            return;
        }
        if (status == net_connected) ESP_LOGW(tag, "Wi-Fi lost (reason %d)", d->reason);
        if (saved.ssid[0]) {
            status = net_offline;
            esp_timer_stop(retry_timer);
            esp_timer_start_once(retry_timer, 5 * 1000000);  // try again in 5 s
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ip = data;
        ESP_LOGI(tag, "Wi-Fi connected, IP " IPSTR, IP2STR(&ip->ip_info.ip));
        wifi_ap_record_t ap;
        if (joining && esp_wifi_sta_get_ap_info(&ap) == ESP_OK && strcmp((const char *)ap.ssid, trying.ssid)) {
            // Still on the old network: the new one hasn't been proven yet.
            ESP_LOGW(tag, "Connected to \"%s\" while joining \"%s\"; trying again", (const char *)ap.ssid, trying.ssid);
            esp_wifi_disconnect();
            connect_to(&trying);
            return;
        }
        if (joining) {  // the new network works: keep it
            saved = trying;
            saved.version = 1;
            storage_save("wifi", &saved, sizeof saved);
            joining = false;
        }
        status = net_connected;
        // Ask for the time now that the network is up. A request sent before
        // then fails, and the time library waits a long while to retry.
        static bool sntp_started;
        if (!sntp_started) sntp_started = esp_netif_sntp_start() == ESP_OK;
        else esp_sntp_restart();
    }
}

static void on_sync(struct timeval *tv)
{
    (void)tv;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    ESP_LOGI(tag, "Network time %04d-%02d-%02d %02d:%02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    synced = true;
}

// ---- API ------------------------------------------------------------------------
void net_start(void)
{
    load_saved();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(tag, "Wi-Fi init failed: %s (is the C6 answering?)", esp_err_to_name(err));
        return;
    }
    cp_update_check();  // restarts if it installs new Wi-Fi chip firmware
    esp_wifi_set_storage(WIFI_STORAGE_RAM);  // we keep the network ourselves
    join_lock = xSemaphoreCreateMutex();
    const esp_timer_create_args_t targs = { .callback = retry, .name = "wifi_retry" };
    esp_timer_create(&targs, &retry_timer);
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    // Network time is set up here and started when Wi-Fi has an address
    // (see on_event); after that it re-syncs every hour.
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_LINEALTIME_NTP_SERVER);
    sntp.start = false;
    sntp.sync_cb = on_sync;
    esp_netif_sntp_init(&sntp);

    if (saved.ssid[0]) ESP_LOGI(tag, "Joining saved network \"%s\"", saved.ssid);
    else ESP_LOGI(tag, "No saved network; set one up on the display");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ready = true;
}

bool net_has_saved(void)
{
    load_saved();
    return saved.ssid[0] != 0;
}

const char *net_saved_ssid(void)
{
    load_saved();
    return saved.ssid;
}

int net_status(void)
{
    return ready ? status : net_none;
}

void net_scan(void)
{
    if (!ready) {
        scan_count = 0;
        return;
    }
    scan_count = -1;
    scanning = true;
    if (joining) {  // the person went back to the list mid-join
        joining = false;
        status = saved.ssid[0] ? net_offline : net_none;
    }
    // A scan can't run alongside a connection attempt: pause reconnecting.
    esp_timer_stop(retry_timer);
    if (status != net_connected) esp_wifi_disconnect();
    wifi_scan_config_t sc = { .show_hidden = false };
    if (esp_wifi_scan_start(&sc, false) != ESP_OK) {
        ESP_LOGW(tag, "Scan did not start");
        scanning = false;
        scan_count = 0;
    }
}

int net_scan_results(net_ap_t *out, int max)
{
    int n = scan_count;
    if (n < 0) return -1;
    if (n > max) n = max;
    memcpy(out, scan_list, n * sizeof *out);
    return n;
}

void net_join(const char *ssid, const char *password)
{
    if (!ready) {
        status = net_failed;
        return;
    }
    memset(&trying, 0, sizeof trying);
    snprintf(trying.ssid, sizeof trying.ssid, "%s", ssid);
    snprintf(trying.password, sizeof trying.password, "%s", password ? password : "");
    xSemaphoreTake(join_lock, portMAX_DELAY);
    esp_timer_stop(retry_timer);
    attempts = 0;
    joining = true;
    status = net_connecting;
    ESP_LOGI(tag, "Joining \"%s\"", trying.ssid);
    esp_wifi_disconnect();
    connect_to(&trying);
    xSemaphoreGive(join_lock);
}

void net_forget(void)
{
    loaded = true;
    memset(&saved, 0, sizeof saved);
    storage_save("wifi", &saved, sizeof saved);
    if (ready) {
        esp_timer_stop(retry_timer);
        esp_wifi_disconnect();
    }
    joining = false;
    status = net_none;
}

bool net_time_now(int *second_of_day, int *weekday)
{
    if (!synced) return false;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    *second_of_day = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec;
    *weekday = (tm.tm_wday + 6) % 7;  // tm_wday: 0 = Sunday
    return true;
}
