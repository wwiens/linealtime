#pragma once
// Turns away requests a web page in the user's browser sends to the clock on
// someone else's behalf: ones from another site (the Origin header) and ones
// that reach the clock under another name (DNS rebinding: the Host header).
// Tools such as curl send no Origin and pass.
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "esp_http_server.h"
#include "esp_netif.h"

static inline bool http_from_this_clock(httpd_req_t *r)
{
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip;
    if (!netif || esp_netif_get_ip_info(netif, &ip) != ESP_OK) return false;
    char me[24], host[64] = "", origin[80] = "";
    snprintf(me, sizeof me, IPSTR, IP2STR(&ip.ip));
    size_t host_len = httpd_req_get_hdr_value_len(r, "Host");
    if (host_len) {
        if (host_len >= sizeof host || httpd_req_get_hdr_value_str(r, "Host", host, sizeof host) != ESP_OK)
            return false;
        size_t n = strlen(me);
        if (strncmp(host, me, n) || (host[n] && strcmp(host + n, ":80"))) return false;
    }
    if (httpd_req_get_hdr_value_str(r, "Origin", origin, sizeof origin) == ESP_OK) {
        char want[80];
        snprintf(want, sizeof want, "http://%s", host[0] ? host : me);
        if (strcmp(origin, want)) return false;
    } else if (httpd_req_get_hdr_value_len(r, "Origin")) {
        return false;  // too long to be ours
    }
    return true;
}
