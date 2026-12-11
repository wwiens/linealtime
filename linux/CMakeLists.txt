# Lineal Time for Raspberry Pi OS (Linux framebuffer + evdev touch).
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j4
cmake_minimum_required(VERSION 3.18)
project(linealtime_linux C)

include(FetchContent)
FetchContent_Declare(lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.3.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR do-not-build)  # sources only; compiled below with our lv_conf.h
FetchContent_MakeAvailable(lvgl)

set(MAIN ${CMAKE_CURRENT_SOURCE_DIR}/../main)
file(GLOB_RECURSE LVGL_SRCS ${lvgl_SOURCE_DIR}/src/*.c)
file(GLOB UI_SRCS ${MAIN}/*.c ${MAIN}/fonts/*.c)
# ESP32-only files
list(REMOVE_ITEM UI_SRCS ${MAIN}/main.c ${MAIN}/storage_nvs.c ${MAIN}/lv_mem_psram.c ${MAIN}/net_time.c ${MAIN}/slide_esp.c ${MAIN}/cal_esp.c ${MAIN}/cp_update.c ${MAIN}/update_esp.c)

add_executable(linealtime main_linux.c storage_file.c ${UI_SRCS} ${LVGL_SRCS})
target_include_directories(linealtime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${lvgl_SOURCE_DIR} ${MAIN})
target_compile_definitions(linealtime PRIVATE LV_CONF_INCLUDE_SIMPLE LINEALTIME_SYSTEM_TIME)
# A private face kept out of the repository (see .gitignore): built only when present.
if(EXISTS ${MAIN}/face_gift.c)
    target_compile_definitions(linealtime PRIVATE LINEALTIME_GIFT_FACE)
endif()
target_compile_options(linealtime PRIVATE -Wall -Wno-unused-parameter)
target_link_libraries(linealtime PRIVATE m)
install(TARGETS linealtime DESTINATION bin)
