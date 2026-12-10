#pragma once
#include <stdbool.h>

// ESP32 only: join Wi-Fi and start network time (see net_time.c).
void net_time_start(void);
// Once network time has arrived: the local time of day and weekday (0 = Monday).
bool net_time_now(int *second_of_day, int *weekday);
bool net_wifi_connected(void);
