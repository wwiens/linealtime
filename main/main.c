#include "ui.h"
#include "bsp/esp32_p4_platform.h"
#include "esp_check.h"
#include "esp_lv_adapter.h"
#include "esp_timer.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static int64_t uptime_seconds(void)
{
    return esp_timer_get_time() / 1000000;
}

// Copy network time into the clock every second once it has arrived. That
// picks up a new time zone, daylight-saving changes and timer drift at once.
static void apply_net_time(lv_timer_t *t)
{
    (void)t;
    int second, weekday;
    if (net_time_now(&second, &weekday)) clock_set_exact(second, weekday);
}

static void set_brightness(int percent)
{
    bsp_display_brightness_set(percent);
}

// The panel's controller at I2C 0x45 switches the display chip's power and
// reset (register 0x95). The BSP sends this for the 7-inch C panel but not for
// the 8.8-inch, whose display chip then doesn't answer over DSI.
static void panel_power_on(void)
{
    ESP_ERROR_CHECK(bsp_i2c_init());
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x45,
        .scl_speed_hz = 100 * 1000,
    };
    i2c_master_dev_handle_t dev;
    if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &dev_cfg, &dev) != ESP_OK) {
        ESP_LOGW("linealtime", "Panel controller not added");
        return;
    }
    const uint8_t cmds[2][2] = { { 0x95, 0x11 }, { 0x95, 0x17 } };
    for (int i = 0; i < 2; i++) {
        esp_err_t err = i2c_master_transmit(dev, cmds[i], 2, 50);
        ESP_LOGI("linealtime", "Panel power step %d: %s", i + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    i2c_master_bus_rm_device(dev);
    vTaskDelay(pdMS_TO_TICKS(150)); // let the display chip come out of reset
}

void app_main(void)
{
    panel_power_on();
    bsp_display_cfg_t config = {
        .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(),
        .rotation = ESP_LV_ADAPTER_ROTATE_90,
        // Map the touch controller's portrait coordinates into the rotated UI.
        .touch_flags = { .mirror_x = 1, .swap_xy = 1 },
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL,
    };
    if (!bsp_display_start_with_config(&config)) {
        ESP_LOGE("linealtime", "Display initialization failed");
        return;
    }
    ESP_ERROR_CHECK(esp_lv_adapter_lock(-1));
    ui_start(uptime_seconds, set_brightness);
    lv_timer_create(apply_net_time, 1000, NULL);
    esp_lv_adapter_unlock();
    ESP_ERROR_CHECK(bsp_display_backlight_on());
    net_start();
}
