# Clockline

A horizontal day clock for the Waveshare 8.8-DSI-TOUCH-A panel (1920 × 480 in landscape). It runs on a **Raspberry Pi** (`linux/`) or on the **Waveshare ESP32-P4-Module-DEV-KIT** (`main/`), from the same UI code.

## Faces

There are no buttons on the faces. Everything is a swipe:

- **Swipe left or right** for the next or previous face. A tap also goes to the next face.
- **Swipe down** to set the time. On the Pi, where the time comes from the system clock, it opens Settings instead.
- **Swipe up** for Settings.

1. **Spectrum Ruler.** 72 quarter-hour segments run from 6 AM to midnight on a hue ramp. The current segment glows and blinks, and the day's events show as strips under it.
2. **Walnut Day Bar.** A ruler on dark wood with Morning, Afternoon and Evening headers, and a medal-headed pin that walks along the day.
3. **Glow Columns.** 24 hour tiles. Events fill the tiles they cover with a glow, a white line marks now, and the alarm time shows top right.
4. **Daylight Band.** The day as a sky gradient through sunrise, noon and sunset. Past hours are shaded.
5. **Split-Flap.** A departure board: hours, minutes, seconds, day and date on flaps that fall over when they change.
6. **Sun Arc.** Hills under a sky whose colour follows the sun. The sun (or the moon, at night) crosses a real arc from today's sunrise to sunset, leaving a trail.
7. **Words.** The time as a sentence: "It's just gone quarter past nine on a Tuesday morning." Changed words fade in.
8. **Lunar Phase.** Tonight's moon with its real phase, how much is lit and the days to the next full and new moon.
9. **Typewriter Tape.** Each minute is typed onto a paper ribbon that advances, the last few drifting off to the left. Quarter hours are in red.

Sun Arc, Lunar Phase and the date on Split-Flap and Typewriter Tape need the date, so they use network time; sunrise, sunset and the moon's side are worked out for the time zone's main city.

**Nightstand** (red on black, 6 PM to 8 AM) takes over automatically from 10 PM until 30 minutes after the alarm, or until 7 AM when the alarm is off. Tapping it steps the backlight between 10, 25 and 50 %, and the level is saved. Swiping left or right shows the day faces at full brightness; after a minute without a touch, or at the alarm time, the Nightstand comes back. At the alarm time the backlight goes to 100 % and the screen says Good morning. The alarm is visual only.

## Screens

- **Settings.** Cards for **Time** (with Set time on the ESP32), **Wi-Fi** and **Calendar** (ESP32 only), **Clock format** (12- or 24-hour), **Night mode** (an on/off switch, and Edit for the time) and **Night brightness** (10, 25 or 50 %). Changes take effect at once. Swipe down or tap Done to close it; it also closes itself after a minute without a touch. Set time, Alarm and Edit reminders return to Settings when you finish.
- **Set time.** Drag the track (it snaps to 5 minutes) or use the Hour and Minute − / + buttons, then pick today's weekday. The 24-hour toggle applies everywhere. On boot this screen opens first.
- **Alarm.** The same screen with an Alarm on/off switch in place of the weekdays.
- **Calendar** (ESP32). Links up to three Google calendars. While this screen is open, the clock serves a setup page at the address it shows (http://, on your Wi-Fi), with a QR code beside it for a phone. On a computer, open it and paste the calendar's **Secret address in iCal format** (Google Calendar → Settings → the calendar → Integrate calendar). The screen lists each calendar with its state ("9 events this week · updated 3:05 PM", "Not allowed · link the secret iCal address" and so on) and has Sync now. It closes itself after five minutes without a touch, and the page stops with it.
- **Software** (ESP32, the button beside "Swipe down to close" in Settings). Shows the version, its build date and the Wi-Fi chip firmware, and while it is open serves a page for installing a new version at the address it shows, with a QR code beside it (see *Updates over Wi-Fi*). It notes when a new version has just been confirmed or was rolled back.
- **Add reminder.** Drag across the day to choose when, then pick a label (Custom… opens a keyboard), a colour, a repeat (Once, Weekdays or Daily) and an alert (At start, 10 min before or None). **Tap one of your own reminders on the track to delete it.** Alerts show as a banner for a minute, and you can tap the banner to dismiss it.

## Timekeeping and storage

On the Raspberry Pi, time, date and weekday come from the system clock. On the ESP32, time and weekday come from network time over Wi-Fi (see below), re-read every second so a new time zone, daylight-saving changes and drift are picked up at once. Without Wi-Fi they are set by hand and advanced from the ESP32's monotonic timer, so they are lost on restart. Reminders, the alarm, the 12/24-hour setting and the night brightness are saved in NVS and survive restarts. A "Once" reminder is for today (or tomorrow if that time has passed) and is removed after it ends.

Until a calendar is linked, sample appointments in `main/events.c` appear alongside your reminders: Standup and School pickup on weekdays, Lunch and Dinner daily, Trash out on Thursdays.

**Calendars.** Linked calendars are downloaded over HTTPS every 15 minutes (a failed download is retried at once, then every 2 minutes), and their events for the coming seven days appear on the faces in each calendar's colour. The reader (`main/cal.c`) handles repeating events (RRULE with COUNT, UNTIL, BYDAY, BYMONTHDAY, BYSETPOS and so on), exceptions, moved and cancelled occurrences, and time zones from the feed's VTIMEZONE rules. All-day events are read but not drawn yet, and titles lose accents and emoji (the fonts are ASCII). The secret addresses are kept only in NVS: they are never logged, shown on the clock or sent back by the setup page. Sunrise and sunset are fixed in `main/face_daylight.c` until the clock knows the date and location.

## Run on a Raspberry Pi

Tested setup: Raspberry Pi 3B+ (or 4) with Raspberry Pi OS Lite. (The Pi Zero 2 W has no DSI display connector.) On the Pi the time and date come from the system clock, which syncs over the network, so there's no Set Time screen.

1. **Connect the panel** with the Pi powered off: the DSI ribbon to the Pi's DSI port and 5 V and GND to the GPIO header, as shown on the [Waveshare 8.8-DSI-TOUCH-A page](https://www.waveshare.com/wiki/8.8-DSI-TOUCH-A).
2. **Copy the code to the Pi**, leaving out the large ESP-IDF build folders. From your Mac, in the folder above Clockline:
   ```sh
   rsync -av --exclude build --exclude managed_components --exclude preview Clockline pi@<pi-address>:~
   ```
3. **On the Pi**, set up the panel and install. The first build takes about 10–15 minutes on a 3B+:
   ```sh
   cd ~/Clockline/linux
   ./install.sh --setup-display
   sudo reboot
   ```
   `--setup-display` adds `dtoverlay=vc4-kms-dsi-waveshare-panel-v2,8_8_inch_a` to `/boot/firmware/config.txt` (and keeps a backup). After the reboot the clock starts on its own.
4. **Set the time zone** if `install.sh` shows the wrong one: `sudo timedatectl set-timezone America/Chicago`.

The app runs as the `clockline` systemd service and takes the screen from the console login (SSH still works). To manage it:

- `journalctl -u clockline -f` shows the logs.
- `sudo systemctl restart clockline` restarts it.
- `sudo systemctl stop clockline` stops it.
- After changing the code, run `./install.sh` again.

**If the picture or touch is the wrong way round,** reinstall with `ROTATE=270 ./install.sh` to turn the screen 180°. If touches land in the wrong place, add `--touch-flip-x`, `--touch-flip-y` or `--touch-swap` to the `ExecStart` line in `/etc/systemd/system/clockline.service`, then run `sudo systemctl daemon-reload && sudo systemctl restart clockline`.

Saved data (reminders, alarm, 12/24-hour, night brightness) lives in `/var/lib/clockline`. The backlight is dimmed through `/sys/class/backlight`.

## Run on the ESP32-P4 board

The board is the [ESP32-P4-Module-DEV-KIT](https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT) (16 MB flash, 32 MB PSRAM). Use an activated ESP-IDF 5.5.x environment. With power disconnected, connect the panel to the board's MIPI-DSI port, following the [Waveshare panel guide](https://www.waveshare.com/wiki/8.8-DSI-TOUCH-A). The panel alone draws at least 0.43 A at 5 V, so use a USB-C supply that can provide it.

Flash through the Type-C port labelled **UART programming**. If the board doesn't connect, hold **BOOT**, press **RESET**, then release BOOT and try again.

```sh
idf.py set-target esp32p4
idf.py build
idf.py -p PORT flash monitor
```

Replace PORT with the board's serial device.

**Wi-Fi and network time.** Wi-Fi runs on the board's ESP32-C6, which the ESP32-P4 reaches over SDIO (CLK 18, CMD 19, D0–D3 14–17, C6 reset 54) through the `esp_hosted` and `esp_wifi_remote` components. Setup happens on the display: on first boot the clock shows a welcome page, then nearby networks (strongest first), a password keyboard with Show, and a time zone picker. Failures say why ("That password didn't work", "Can't find …") and offer the next step, and "Set the time by hand" is always available. The network and time zone are saved in NVS; later boots rejoin on their own. Settings → Time → **Wi-Fi** changes the network, the time zone or forgets the network. Only the time server is in `idf.py menuconfig` → **Clockline**.

**Wi-Fi chip firmware.** The C6 on our board shipped with ESP-Hosted firmware that reports version 0.0.0. With the clock's ESP-Hosted 3.1.0 that pair sometimes stopped delivering data for good in the middle of a large download (the calendar), until a restart. `cpfw/` builds matching C6 firmware; with `cpfw/coprocessor.bin` in place, the clock's build includes it and installs it over SDIO at startup if the C6 reports a different version, then restarts. See `cpfw/README.md`. A fresh board needs this once; afterwards the boot log says "coprocessor=3.1.0 (match)".

**Updates over Wi-Fi.** `partitions.csv` has two 7 MB app slots (`ota_0`, `ota_1`) and `otadata`, and the bootloader has rollback on (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`). A board flashed before the two slots existed needs one USB flash (`idf.py -p PORT flash`) to get the new partition table; Wi-Fi, calendars and settings in NVS stay. After that, open Settings → **Software** on the clock and either open the address it shows in a browser and pick `build/clockline.bin`, or run:

```sh
tools/send_update.sh CLOCK-ADDRESS            # sends build/clockline.bin
tools/send_update.sh CLOCK-ADDRESS other.bin
```

The page only accepts uploads while the Software screen is open. The clock checks that the file is Clockline firmware for this chip before writing it to the other slot, verifies it, and restarts into it. The screen goes dark while the file arrives, because the panel flickers while the board downloads and writes it; it comes back on if the install fails. The new version runs on trial: it is confirmed once it has run for 30 seconds and rejoined Wi-Fi (or no network is saved). If it crashes or reboots before then, or can't rejoin Wi-Fi within 3 minutes, the clock goes back to the previous version and the Software screen says so. Opening the serial monitor resets the board, so don't attach it during that 30-second trial, or the reset counts as a failure.

**Chip revision.** `sdkconfig.defaults` builds for ESP32-P4 revision v1.x (`CONFIG_ESP32P4_SELECTS_REV_LESS_V3`). The flash tool prints the chip's revision when it connects. If it says v3.x, replace the two `CONFIG_ESP32P4_*REV*` lines with the v3 settings, delete `sdkconfig`, and build again.

The project selects the 8.8-inch panel in the [Waveshare board support package](https://components.espressif.com/components/waveshare/esp32_p4_platform/versions/2.0.1) and rotates the native portrait output 90 degrees. LVGL allocates from PSRAM (`main/lv_mem_psram.c`, `CONFIG_LV_USE_CUSTOM_MALLOC`), because the screens need far more than LVGL's default 64 KB pool.

## Code layout

| File | What it does |
| --- | --- |
| `linux/main_linux.c` | Pi: framebuffer, rotation, touch (evdev), backlight, then `ui_start()` |
| `linux/storage_file.c` | Pi: saves to `/var/lib/clockline` |
| `linux/install.sh`, `linux/clockline.service` | Pi: build, install and start at boot |
| `main/main.c` | ESP32: panel power-on (I2C 0x45), display, touch and backlight setup, then `ui_start()` |
| `main/ui.c` | Screen manager: swipes, alert banner, nightstand switching |
| `main/settings_screen.c` | Settings panel |
| `main/clock.c` | System time (Pi) or manual / network-set time and weekday (ESP32), time formatting |
| `main/net_time.c` | ESP32: Wi-Fi through the C6 (scan, join, save, reconnect), network time |
| `main/net_stub.c` | Preview and Pi: stand-in Wi-Fi (the preview's fake networks) |
| `main/wifi_setup.c` | Wi-Fi setup screens: welcome, networks, password, result, time zone |
| `main/timezones.c` | Time zone list (POSIX rules) and the saved choice |
| `main/Kconfig.projbuild` | ESP32: time server setting |
| `main/settings.c` | 12/24-hour, alarm, night brightness, the nightstand window |
| `main/events.c` | Sample appointments, saved reminders and calendar events |
| `main/cal.c` | iCalendar reader: streams a feed and expands the coming week's events |
| `main/cal_esp.c` | ESP32: calendar downloads and the setup page |
| `main/cal_stub.c` | Preview and Pi: stand-in calendar (`preview/caltest/sample.ics` in the preview) |
| `main/cal_screen.c` | Calendar screen |
| `main/cp_update.c` | ESP32: reads the Wi-Fi chip's firmware version and installs the one from `cpfw/`, if built in |
| `main/update_esp.c` | ESP32: updates over Wi-Fi (upload page, install, trial and rollback) |
| `main/update_stub.c` | Preview and Pi: stand-in update state |
| `main/update_screen.c` | Software screen |
| `tools/send_update.sh` | Sends a firmware file to the clock's update page |
| `main/storage_nvs.c` | ESP32: NVS load and save |
| `main/face_spectrum.c` … `face_daylight.c` | Spectrum Ruler, Walnut Day Bar, Glow Columns, Daylight Band |
| `main/face_flap.c` … `face_tape.c` | Split-Flap, Sun Arc, Words, Lunar Phase, Typewriter Tape |
| `main/sky.c` | Sunrise, sunset and the moon's age from the date and time zone |
| `main/nightstand.c` | Nightstand face |
| `main/set_time.c` | Set Time and Alarm |
| `main/add_reminder.c` | Add Reminder and its keyboard |
| `main/ui_util.c` | Boxes, labels, buttons, colours, text placement |
| `main/lv_mem_psram.c` | LVGL allocator in PSRAM |
| `main/fonts/` | Barlow Condensed, Jost, Inter, Fraunces and Special Elite as LVGL fonts (4 bpp) |

The fonts were made with [lv_font_conv](https://github.com/lvgl/lv_font_conv) from the Fontsource copies of the Google Fonts (SIL Open Font License). The settings are in each file's header comment.

## Preview without the board

`preview/` renders every screen on your computer with the same LVGL that the build downloads into `managed_components/`. Run `idf.py build` (or `idf.py reconfigure`) once first so that folder exists.

```sh
cd preview
make
./preview 885                # minute of day to set, e.g. 885 = 2:45 PM
python3 topng.py out_*.raw   # needs numpy and Pillow
```

It simulates touches through a whole session and writes a PNG for each step:

1. sets the time and picks Saturday
2. swipes through every face, then back one
3. swipes up to Settings and adds a reminder with a custom name
4. taps it on the track to show the Delete option
5. opens the alarm, changes settings on the panel, and swipes down to close it
6. swipes down to Set time, and lets Settings close itself
7. jumps to night (where a sideways swipe is ignored) and to the alarm time
8. ends on an alert banner

The preview links one sample calendar from `preview/caltest/sample.ics`; run with `CAL_NONE=1` to see the clock with none. `preview/caltest/run.sh` builds and runs the calendar reader's test. The Software screen is `out_08c_software`; set `UPDATE_DEMO` to `receiving`, `installed`, `failed` or `rollback` to see its other states.

To see the newer faces at other times of day, list minutes in `FACES_AT`, for example `FACES_AT="330,442,1240" ./preview 885`: it draws faces 5–9 at each one (`out_at0330_4.raw` and so on).
