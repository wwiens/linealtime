# Wi-Fi chip firmware

The board's Wi-Fi comes from an ESP32-C6 running esp-hosted, linked to the
ESP32-P4 over SDIO. The C6 shipped with esp-hosted firmware that reports
version 0.0.0. With the clock's esp-hosted 3.1.0, that pair sometimes stops
delivering data for good partway through a large download.

This folder builds C6 firmware from esp-hosted's `ota/coprocessor_ota/cp`
example, against the same esp-hosted copy the clock uses, optimised for size
so it fits a 1 MB update slot.

    . ~/esp/esp-idf-5.5/export.sh
    cd cpfw
    idf.py set-target esp32c6 build
    cp build/eh_cp_ota_coprocessor_ota.bin coprocessor.bin

When `coprocessor.bin` exists, the clock's build includes it, and at startup
the clock installs it over the SDIO link if the C6 reports a different
major.minor version (`main/cp_update.c`). The image is git-ignored; once the
C6 is updated, delete it and run `idf.py reconfigure` to keep it out of later builds.
