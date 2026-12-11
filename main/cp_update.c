// Updates the firmware of the board's Wi-Fi chip (an ESP32-C6 running
// esp-hosted), if a matching image is built into this firmware.
//
// The C6 shipped with esp-hosted firmware so old it reports version 0.0.0,
// while the host side here is esp-hosted 3.1.0. With that pair the SDIO link
// sometimes stops delivering data for good partway through a large download.
// The image goes over the existing link with the OTA RPCs; nothing is fetched
// from the network. See cpfw/README.md for how the image is built.
#include "cp_update.h"

#include <inttypes.h>
#include <stdio.h>
#include "ui.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_hosted.h"
#include "eh_host_sys.h"
#include "eh_host_cp_ota.h"
#include "esp_hosted_host_fw_ver.h"

static const char *tag = "cp_update";
static char version[16];

const char *cp_update_version(void)
{
    return version;
}

#ifdef CP_UPDATE_IMAGE
extern const uint8_t cp_image_start[] asm("_binary_coprocessor_bin_start");
extern const uint8_t cp_image_end[] asm("_binary_coprocessor_bin_end");
static void install(eh_host_coprocessor_fwver_t v, esp_err_t err);
static bool deferred;  // waiting for this version to be confirmed
#endif

void cp_update_check(void)
{
    eh_host_coprocessor_fwver_t v = { 0 };
    esp_err_t err = eh_host_sys_get_cp_fw_version(&v);
    if (err == ESP_OK)
        snprintf(version, sizeof version, "%" PRIu32 ".%" PRIu32 ".%" PRIu32, v.major1, v.minor1, v.patch1);
    unsigned host_major = ESP_HOSTED_VERSION_MAJOR_1, host_minor = ESP_HOSTED_VERSION_MINOR_1;
    if (err == ESP_OK && v.major1 == host_major && v.minor1 == host_minor) {
        ESP_LOGI(tag, "Wi-Fi chip firmware %s matches", version);
#ifdef CP_UPDATE_IMAGE
        uint32_t none = 0, tried = 0;
        if (storage_load("cp_tried", &tried, sizeof tried) && tried) storage_save("cp_tried", &none, sizeof none);
#endif
        return;
    }
#ifdef CP_UPDATE_IMAGE
    // A version on trial must not restart (the bootloader would take that as a
    // failure and go back): install once it has been confirmed.
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGW(tag, "Wi-Fi chip firmware is %s; installing it once this version is confirmed",
                 version[0] ? version : "unknown");
        deferred = true;
        return;
    }
    // Try each image once: if the chip still doesn't match after installing
    // it, installing it again would only restart the clock over and over.
    uint32_t crc = esp_rom_crc32_le(0, cp_image_start, (uint32_t)(cp_image_end - cp_image_start)) | 1, tried = 0;
    if (storage_load("cp_tried", &tried, sizeof tried) && tried == crc) {
        ESP_LOGE(tag, "Wi-Fi chip firmware is %s after installing %u.%u; not trying again",
                 version[0] ? version : "unknown", host_major, host_minor);
        return;
    }
    storage_save("cp_tried", &crc, sizeof crc);
    install(v, err);
    // Back here only if the install failed without restarting: try again next start.
    uint32_t none = 0;
    storage_save("cp_tried", &none, sizeof none);
#else
    ESP_LOGW(tag, "Wi-Fi chip firmware is %s, not %u.%u: see cpfw/README.md", version[0] ? version : "unknown",
             host_major, host_minor);
#endif
}

#ifdef CP_UPDATE_IMAGE
static void install_later(void *arg)
{
    (void)arg;
    cp_update_check();  // restarts if it installs
    vTaskDelete(NULL);
}
#endif

void cp_update_confirmed(void)
{
#ifdef CP_UPDATE_IMAGE
    if (!deferred) return;
    deferred = false;
    xTaskCreate(install_later, "cp_update", 4096, NULL, 5, NULL);
#endif
}

#ifdef CP_UPDATE_IMAGE
static void install(eh_host_coprocessor_fwver_t v, esp_err_t err)
{
    unsigned host_major = ESP_HOSTED_VERSION_MAJOR_1, host_minor = ESP_HOSTED_VERSION_MINOR_1;
    int size = (int)(cp_image_end - cp_image_start);
    ESP_LOGW(tag, "Wi-Fi chip firmware is %" PRIu32 ".%" PRIu32 ".%" PRIu32 " (%s); installing %u.%u (%d KB)",
             v.major1, v.minor1, v.patch1, err == ESP_OK ? "read" : esp_err_to_name(err), host_major, host_minor,
             size / 1024);

    err = eh_host_cp_ota_begin();
    if (err != ESP_OK) {
        ESP_LOGE(tag, "Update refused at begin: %s. Keeping the old firmware.", esp_err_to_name(err));
        return;
    }
    enum { chunk = 1024 };
    _Static_assert(chunk <= EH_HOST_CP_OTA_CHUNK_MAX, "OTA chunk too big");
    int next_log = 10;
    for (int at = 0; at < size; at += chunk) {
        int n = size - at < chunk ? size - at : chunk;
        err = eh_host_cp_ota_write(cp_image_start + at, n);
        if (err != ESP_OK) {
            // Without a successful "end" the C6 keeps booting its old firmware.
            ESP_LOGE(tag, "Update failed at %d KB: %s. Keeping the old firmware.", at / 1024, esp_err_to_name(err));
            return;
        }
        if ((at + n) * 100 / size >= next_log) {
            ESP_LOGI(tag, "Sent %d%%", (at + n) * 100 / size);
            next_log += 10;
        }
    }
    err = eh_host_cp_ota_end();
    if (err != ESP_OK) {
        ESP_LOGE(tag, "Update failed at end (image check): %s. Keeping the old firmware.", esp_err_to_name(err));
        return;
    }
    // Firmware 2.6 and later wait for "activate"; older firmware switches at "end".
    err = eh_host_cp_ota_activate();
    ESP_LOGI(tag, "Image accepted; activate: %s. Restarting.", esp_err_to_name(err));
    // Give the C6 time to switch and boot before the host resets it.
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_restart();
}
#endif
