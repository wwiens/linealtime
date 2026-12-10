// Wi-Fi (through the ESP32-C6 over SDIO, via esp_hosted + esp_wifi_remote)
// and network time. Network name, password and time zone come from
// menuconfig (Clockline menu); with no network name the clock stays manual.
#include "net_time.h"
#include <string.h>
#include <time.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

static const char *tag = "net";
static volatile bool synced, connected;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = data;
        if (connected) ESP_LOGW(tag, "Wi-Fi lost (reason %d), reconnecting", d->reason);
        else ESP_LOGW(tag, "Wi-Fi connect failed (reason %d), retrying", d->reason);
        connected = false;
        esp_wifi_connect();  // the driver paces retries
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ip = data;
        ESP_LOGI(tag, "Wi-Fi connected, IP " IPSTR, IP2STR(&ip->ip_info.ip));
        connected = true;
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

void net_time_start(void)
{
    setenv("TZ", CONFIG_CLOCKLINE_TZ, 1);
    tzset();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(tag, "Wi-Fi init failed: %s (is the C6 answering?)", esp_err_to_name(err));
        return;
    }
    if (!CONFIG_CLOCKLINE_WIFI_SSID[0]) {
        // No network set: scan once so the log shows whether the C6 link works.
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_start());
        uint16_t n = 0;
        err = esp_wifi_scan_start(NULL, true);
        if (err == ESP_OK) esp_wifi_scan_get_ap_num(&n);
        ESP_LOGI(tag, "No Wi-Fi network set in menuconfig; time stays manual. Scan: %s, %u networks",
                 esp_err_to_name(err), n);
        esp_wifi_clear_ap_list();
        return;
    }
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    wifi_config_t wc = { 0 };
    strncpy((char *)wc.sta.ssid, CONFIG_CLOCKLINE_WIFI_SSID, sizeof wc.sta.ssid);
    strncpy((char *)wc.sta.password, CONFIG_CLOCKLINE_WIFI_PASSWORD, sizeof wc.sta.password);
    wc.sta.threshold.authmode = CONFIG_CLOCKLINE_WIFI_PASSWORD[0] ? WIFI_AUTH_WPA2_PSK
                                                                  : WIFI_AUTH_OPEN;
    wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(tag, "Joining \"%s\"", CONFIG_CLOCKLINE_WIFI_SSID);

    // Network time is set up here and started when Wi-Fi has an address
    // (see on_event); after that it re-syncs every hour.
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_CLOCKLINE_NTP_SERVER);
    sntp.start = false;
    sntp.sync_cb = on_sync;
    esp_netif_sntp_init(&sntp);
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

bool net_wifi_connected(void)
{
    return connected;
}
