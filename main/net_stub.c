// Wi-Fi stand-in for the preview tool and the Pi. On the Pi the system
// handles Wi-Fi and time, so net_supported is false and setup never shows.
// In the preview it pretends: a few networks, and the password "wrong"
// fails so the error page can be checked.
#include "ui.h"
#include <stdio.h>
#include <string.h>

#ifdef LINEALTIME_SYSTEM_TIME
const bool net_supported = false;
#else
const bool net_supported = true;
#endif

static char saved[33];
static int status = net_none;
static uint32_t busy_until;  // fake delay for scans and joins
static bool scanning, joining, bad;
static char trying[33];

static const net_ap_t fake[] = {
    { "Maple Street", -42, true },
    { "Maple Street Guest", -51, true },
    { "NETGEAR-5G-Living", -63, true },
    { "Coffee Shop Free", -70, false },
    { "xfinitywifi", -74, false },
    { "DIRECT-7B-HP OfficeJet", -79, true },
    { "Neighbor's Network", -85, true },
};

static bool done_waiting(void)
{
    return lv_tick_get() >= busy_until;
}

void net_start(void) {}

bool net_has_saved(void)
{
    return saved[0] != 0;
}

const char *net_saved_ssid(void)
{
    return saved;
}

int net_status(void)
{
    if (joining && done_waiting()) {
        joining = false;
        if (bad) status = net_bad_password;
        else {
            snprintf(saved, sizeof saved, "%s", trying);
            status = net_connected;
        }
    }
    return status;
}

void net_scan(void)
{
    scanning = true;
    busy_until = lv_tick_get() + 1500;
}

int net_scan_results(net_ap_t *out, int max)
{
    if (!net_supported) return 0;
    if (scanning && !done_waiting()) return -1;
    scanning = false;
    int n = (int)(sizeof fake / sizeof fake[0]);
    if (n > max) n = max;
    memcpy(out, fake, n * sizeof *out);
    return n;
}

void net_join(const char *ssid, const char *password)
{
    snprintf(trying, sizeof trying, "%s", ssid);
    bad = password && strcmp(password, "wrong") == 0;
    joining = true;
    status = net_connecting;
    busy_until = lv_tick_get() + 2000;
}

void net_forget(void)
{
    saved[0] = 0;
    status = net_none;
}

// The preview's clock is driven by the walkthrough, so this only tells the
// setup screens that time "arrived" once connected.
bool net_time_now(int *second_of_day, int *weekday)
{
    *second_of_day = clock_minute() * 60;
    *weekday = clock_weekday();
    return net_status() == net_connected;
}
