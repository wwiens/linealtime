file(GLOB FONT_SRCS "fonts/*.c")
idf_component_register(
    SRCS "main.c" "slide_esp.c" "ui.c" "clock.c" "settings.c" "events.c" "storage_nvs.c" "ui_util.c"
         "face_spectrum.c" "face_walnut.c" "face_glow.c" "face_daylight.c" "face_week.c" "face_tide.c" "face_flap.c" "face_sun.c" "face_words.c" "face_orrery.c" "face_moon.c" "face_tape.c" "sky.c"
         "nightstand.c" "set_time.c" "add_reminder.c" "settings_screen.c" "lv_mem_psram.c" "ui_keyboard.c"
         "net_time.c" "wifi_setup.c" "timezones.c"
         ${FONT_SRCS}
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_timer heap nvs_flash esp_wifi esp_netif esp_event lwip esp_lcd esp_hw_support esp_mm)

# LVGL calls these from its own library, which links after main, so force the
# linker to keep the PSRAM allocator from lv_mem_psram.c.
foreach(sym lv_mem_init lv_mem_deinit lv_mem_add_pool lv_mem_remove_pool
            lv_malloc_core lv_realloc_core lv_free_core lv_mem_monitor_core lv_mem_test_core)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-u ${sym}")
endforeach()
