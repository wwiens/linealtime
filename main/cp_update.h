#pragma once
// Installs the Wi-Fi chip firmware built into this image, if the chip runs a
// different esp-hosted version. Call after esp_wifi_init(); restarts on success.
void cp_update_check(void);
