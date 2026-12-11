#pragma once
// Reads the Wi-Fi chip's firmware version and installs the Wi-Fi chip firmware
// built into this image if the chip runs a different esp-hosted version. Call
// after esp_wifi_init(); restarts on success. While a new version of this
// firmware is on trial it waits, and cp_update_confirmed() installs it.
void cp_update_check(void);
void cp_update_confirmed(void);
// The Wi-Fi chip's firmware version, e.g. "3.1.0", or "" if unknown.
const char *cp_update_version(void);
