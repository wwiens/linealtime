file(GLOB FONT_SRCS "fonts/*.c")
# A private face kept out of the repository (see .gitignore): built only when present.
set(GIFT_SRCS "")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/face_gift.c")
    set(GIFT_SRCS "face_gift.c")
endif()
idf_component_register(
    SRCS "main.c" "slide_esp.c" "ui.c" "clock.c" "settings.c" "events.c" "storage_nvs.c" "ui_util.c"
         "face_spectrum.c" "face_walnut.c" "face_glow.c" "face_daylight.c" "face_flap.c" "face_sun.c" "face_words.c" "face_moon.c" "face_tape.c" "face_world.c" "face_board.c" "flap_tiles.c" "world.c" "world_screen.c" "sky.c"
         "cal.c" "cal_esp.c" "cal_screen.c" "update_esp.c" "update_screen.c" "focus.c" "focus_screen.c"
         "nightstand.c" "set_time.c" "add_reminder.c" "settings_screen.c" "lv_mem_psram.c" "ui_keyboard.c"
         "net_time.c" "wifi_setup.c" "timezones.c" "cp_update.c"
         ${FONT_SRCS} ${GIFT_SRCS}
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_timer heap nvs_flash esp_wifi esp_netif esp_event lwip esp_lcd esp_hw_support esp_mm
                  esp_http_client esp_http_server esp-tls mbedtls app_update bootloader_support)

# A Wi-Fi chip firmware image to install (see cpfw/README.md). Git-ignored: only
# a build that has it carries the update.
set(cp_image "${CMAKE_CURRENT_LIST_DIR}/../cpfw/coprocessor.bin")
if(EXISTS "${cp_image}")
    target_add_binary_data(${COMPONENT_LIB} "${cp_image}" BINARY)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE CP_UPDATE_IMAGE=1)
    message(STATUS "Including Wi-Fi chip firmware update")
endif()

# LVGL calls these from its own library, which links after main, so force the
# linker to keep the PSRAM allocator from lv_mem_psram.c.
foreach(sym lv_mem_init lv_mem_deinit lv_mem_add_pool lv_mem_remove_pool
            lv_malloc_core lv_realloc_core lv_free_core lv_mem_monitor_core lv_mem_test_core)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-u ${sym}")
endforeach()

if(GIFT_SRCS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LINEALTIME_GIFT_FACE=1)
    message(STATUS "Including the gift face")
endif()
