// Settings and reminders are kept in the NVS partition as blobs.
#include "ui.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_log.h"

static const char *tag = "storage";

static bool open_nvs(nvs_handle_t *h, nvs_open_mode_t mode)
{
    static bool ready;
    if (!ready) {
        esp_err_t err = nvs_flash_init();
        if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            nvs_flash_erase();
            err = nvs_flash_init();
        }
        if (err != ESP_OK) {
            ESP_LOGE(tag, "nvs_flash_init: %s", esp_err_to_name(err));
            return false;
        }
        ready = true;
    }
    // The namespace keeps the project's old name so saved settings survive updates.
    return nvs_open("clockline", mode, h) == ESP_OK;
}

bool storage_load(const char *key, void *buf, size_t size)
{
    nvs_handle_t h;
    if (!open_nvs(&h, NVS_READONLY)) return false;
    size_t len = size;
    esp_err_t err = nvs_get_blob(h, key, buf, &len);
    nvs_close(h);
    return err == ESP_OK && len == size;
}

void storage_save(const char *key, const void *buf, size_t size)
{
    nvs_handle_t h;
    if (!open_nvs(&h, NVS_READWRITE)) return;
    esp_err_t err = nvs_set_blob(h, key, buf, size);
    if (err == ESP_OK) err = nvs_commit(h);
    if (err != ESP_OK) ESP_LOGW(tag, "save %s: %s", key, esp_err_to_name(err));
    nvs_close(h);
}
