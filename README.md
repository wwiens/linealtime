# Lineal Time

**A clock that shows the whole day as a line.** Lineal Time runs on a long, thin 8.8-inch touch panel (1920 × 480) and draws the day from left to right, so you can see at a glance how much of it has gone, what's coming up and how long until it starts. It has eleven faces to swipe between, including two world clocks, a dim red Nightstand mode for the bedroom, reminders, a focus timer, and Google Calendar sync.

![The Spectrum face: 72 quarter-hour segments from 6 AM to midnight, with today's events underneath](docs/screens/spectrum.png)

It runs from the same UI code on two kinds of hardware:

- **Raspberry Pi** (3B+ or 4) with Raspberry Pi OS Lite. The Pi keeps the time itself, so this is the simplest setup.
- **Waveshare ESP32-P4-Module-DEV-KIT**: a small, low-power board. It sets itself up over Wi-Fi from the touchscreen, syncs Google calendars, and installs new versions over Wi-Fi with automatic rollback.

The UI is written in C with [LVGL 9.3](https://lvgl.io). You can also render every screen on a Mac or Linux computer without any hardware (see [Preview without hardware](#preview-without-hardware)).

## Contents

- [The faces](#the-faces)
- [Using the clock](#using-the-clock)
- [Focus timer](#focus-timer)
- [Hardware](#hardware)
- [Set up on a Raspberry Pi](#set-up-on-a-raspberry-pi)
- [Set up on the ESP32-P4 board](#set-up-on-the-esp32-p4-board)
- [Calendars](#calendars)
- [Updates over Wi-Fi](#updates-over-wi-fi)
- [Security](#security)
- [Preview without hardware](#preview-without-hardware)
- [How the code is organised](#how-the-code-is-organised)
- [Credits](#credits)
- [License](#license)

## The faces

Swipe left or right to change face (a tap also goes to the next one). Every face shows today's events and reminders.

| | |
| --- | --- |
| ![Spectrum](docs/screens/spectrum.png) | **Spectrum Ruler.** 72 quarter-hour segments from 6 AM to midnight on a hue ramp. The current segment glows and blinks; events show as strips underneath. |
| ![Walnut](docs/screens/walnut.png) | **Walnut Day Bar.** A ruler on dark wood with Morning, Afternoon and Evening headers, and a pin that walks along the day. |
| ![Glow](docs/screens/glow.png) | **Glow Columns.** 24 hour tiles. Each event fills the part of the tiles it covers with a glow, and a white line marks now. |
| ![Daylight](docs/screens/daylight.png) | **Daylight Band.** The day as a sky gradient through today's real sunrise, noon and sunset. Past hours are shaded. |
| ![Split-Flap](docs/screens/split-flap.png) | **Split-Flap.** A departure board: hours, minutes, seconds, day and date on flaps that fall when they change. |
| ![Sun Arc](docs/screens/sun-arc.png) | **Sun Arc.** Hills under a sky that follows the sun. The sun (or the moon at night) crosses an arc from today's sunrise to sunset. |
| ![Words](docs/screens/words.png) | **Words.** The time as a sentence, like "It's just gone quarter past nine on a Tuesday morning". |
| ![Lunar Phase](docs/screens/lunar-phase.png) | **Lunar Phase.** Tonight's moon with its real phase, how much of it is lit, and the days to the next full and new moon. |
| ![Typewriter Tape](docs/screens/typewriter-tape.png) | **Typewriter Tape.** Each minute is typed onto a paper ribbon that advances; quarter hours are in red. |
| ![World Bands](docs/screens/world-bands.png) | **World Bands.** A 24-hour line for here and up to three other places, lined up so one line marks now through them all. Each hour is shaded night, daylight or working hours (9 to 5, Monday to Friday) for that place. A green underline shows the hours you're both working. |
| ![World Departures](docs/screens/world-departures.png) | **World Departures.** An airport board with each place's local time and whether it's today, tomorrow or yesterday there, on flaps that fall as the minutes change. |

Sun, moon and date details need to know the date, so they use network time (always available on the Pi). Sunrise, sunset and the moon are worked out for the chosen time zone's main city.

The two world clocks show the places chosen under Settings → Time and night mode → **World clock** (London, Tokyo and New York until you choose). Pick up to three of the 20 time zones; each follows its own daylight saving rules.

### Nightstand

![Nightstand: dim red on black, with the alarm marked](docs/screens/nightstand.png)

From 10 PM until 30 minutes after a morning alarm (or 7 AM if the alarm is off or later in the day), the clock switches to the **Nightstand**: dim red on black, with a line from 6 PM to 8 AM. Tap it to step the backlight between 10, 25 and 50 %. Swiping sideways shows the day faces at full brightness until a minute passes without a touch. At the alarm time the backlight goes to 100 % and it says Good morning. The alarm is visual only: there is no sound.

An alarm set outside the night (say 4:00 PM) shows as a banner over whatever is on screen instead:

![An alarm banner over the Glow face](docs/screens/alarm-banner.png)

## Using the clock

There are no buttons on the faces. Everything is a swipe:

- **Left / right:** the next or previous face.
- **Up:** Settings.
- **Down:** Set time (on the Pi, where the system keeps the time, this opens Settings).
- **Press and hold:** the [focus timer](#focus-timer).

![Settings: cards for Time, Wi-Fi, Calendar, Focus timer and Software](docs/screens/settings.png)

**Settings** has a card each for Time, Wi-Fi, Calendar, the [focus timer](#focus-timer) and Software, with a status on each (Connected, Synced, Running). Wi-Fi, Calendar and Software are ESP32 only. Start a focus set straight from its card, or open the one running. **Software** shows the version and handles [updates](#updates-over-wi-fi). Swipe down or tap Done to close Settings; it also closes itself after a minute without a touch.

![Time and night mode: cards for Time, Clock format, Night mode, Night brightness and Reminders](docs/screens/settings-time.png)

**Time and night mode** (from the Time card) has the time (Set time, or the time zone once Wi-Fi keeps the time), Clock format (12 or 24 hour), Night mode (the alarm: on/off and Edit), Night brightness, Reminders and World clock (the places the world faces show). Changes apply at once. Swipe down or tap Settings to go back.

**Set time and Alarm.** Drag along the day (it snaps to 5 minutes) or use the Hour and Minute − / + buttons. Set time also asks for today's weekday; Alarm has an on/off switch instead.

**Reminders.** In Settings → Time and night mode, add a reminder: drag across the day to choose when, then pick a label (Custom… opens a keyboard), a colour, a repeat (Once, Weekdays or Daily) and an alert (at the start, 10 minutes before, or none). Tap one of your reminders on the track to delete it. Alerts show as a banner for a minute; tap it to dismiss it. A "Once" reminder is removed after it ends.

Until a calendar is linked, a few sample appointments (Standup, Lunch, School pickup, Dinner, Trash out) appear alongside your reminders so the faces aren't empty. A day shows up to 48 events; on a very busy day, event names are shortened with "…" so they don't overlap.

**What's saved.** Reminders, the alarm, 12/24-hour, night brightness, the time zone, Wi-Fi and calendars are saved and survive restarts (in NVS on the ESP32, in `/var/lib/linealtime` on the Pi).

## Focus timer

A Pomodoro timer: rounds of focus with short breaks between them, and a long break after the fourth round. Press and hold any face (or tap **Focus timer** in Settings) and pick a set:

- **25 / 5:** 25 minute rounds, 5 minute breaks, then a 15 minute break.
- **50 / 10:** 50 minute rounds, 10 minute breaks, then a 30 minute break.

The Focus screen has two looks. Swipe sideways or tap Line / Tiles to switch.

![Focus timer, Line look: an 18:24 countdown over a bar for this round, with the whole set of four rounds and their breaks as a line underneath](docs/screens/focus-line.png)

**Line** shows the time left over a bar for this round, with the whole set underneath as a line of rounds and breaks, each as long as its minutes.

![Focus timer, Tiles look: one tile per minute, the minutes gone dark from the left](docs/screens/focus-tiles.png)

**Tiles** has a tile for each minute of the round. The minutes that have passed go dark from the left, and the minute under way drains from the top. Breaks are green.

Pause, Skip and Stop are at the top right. Swipe down or tap Done to go back to the faces; the timer keeps running. While it runs, a pill at the top of every face says how long is left (tap it to open the Focus screen), and the round shows on today's timeline as a "Focus" event:

![The Glow face during a focus round: a Focus pill at the top, and the round drawn in the 3 PM and 4 PM tiles](docs/screens/focus-on-glow.png)

When a round or break ends, a banner says what's next (for example "Break · 5 min"), and at night the Nightstand brightens. There's no sound. The timer counts from the clock's uptime, so changing the time doesn't stretch or cut a round. It isn't saved: a restart stops it.

## Hardware

| Part | Notes |
| --- | --- |
| [Waveshare 8.8-DSI-TOUCH-A](https://www.waveshare.com/wiki/8.8-DSI-TOUCH-A) | The 8.8-inch 480 × 1920 MIPI-DSI touch panel, used sideways. It draws at least 0.43 A at 5 V. |
| **Either** a Raspberry Pi 3B+ or 4 | With Raspberry Pi OS Lite. (The Pi Zero 2 W has no DSI connector.) |
| **Or** the [ESP32-P4-Module-DEV-KIT](https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT) | 16 MB flash, 32 MB PSRAM. Wi-Fi comes from its ESP32-C6. Power it from a USB-C supply that can run the panel too. |

## Set up on a Raspberry Pi

On the Pi the time comes from the system clock (kept right over the network), so there's no Set Time screen. Wi-Fi is the Pi's own; calendars and updates over Wi-Fi are ESP32 features.

1. **Connect the panel** with the Pi powered off: the DSI ribbon to the DSI port, and 5 V and GND to the GPIO header, as on the [Waveshare page](https://www.waveshare.com/wiki/8.8-DSI-TOUCH-A).
2. **Copy the code to the Pi**, leaving out the large build folders. From the folder that contains `linealtime`:
   ```sh
   rsync -av --exclude build --exclude managed_components --exclude preview linealtime pi@<pi-address>:~
   ```
3. **Set up the panel and install** on the Pi. The first build takes 10–15 minutes on a 3B+:
   ```sh
   cd ~/linealtime/linux
   ./install.sh --setup-display
   sudo reboot
   ```
   `--setup-display` adds the panel to `/boot/firmware/config.txt` (keeping a backup). After the reboot the clock starts on its own.
4. **Check the time zone** that `install.sh` prints, and change it if needed: `sudo timedatectl set-timezone America/Chicago`.

The clock runs as the `linealtime` systemd service and takes over the screen from the console login (SSH still works):

```sh
journalctl -u linealtime -f          # logs
sudo systemctl restart linealtime    # restart
sudo systemctl stop linealtime       # stop
```

After changing the code, run `./install.sh` again.

**Picture or touch the wrong way round?** Reinstall with `ROTATE=270 ./install.sh` to turn the screen 180° (0, 90 and 270 are allowed). If touches land in the wrong place, add `--touch-flip-x`, `--touch-flip-y` or `--touch-swap` to the `ExecStart` line in `/etc/systemd/system/linealtime.service`, then `sudo systemctl daemon-reload && sudo systemctl restart linealtime`.

**Coming from Clockline?** This project used to be called Clockline. `install.sh` retires the old `clockline` service and moves its saved data to `/var/lib/linealtime`.

## Set up on the ESP32-P4 board

You need [ESP-IDF 5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32p4/get-started/) installed and activated.

1. **Connect the panel** to the board's MIPI-DSI port with the power off, following the [Waveshare panel guide](https://www.waveshare.com/wiki/8.8-DSI-TOUCH-A).
2. **Build and flash** through the USB-C port labelled **UART programming** (replace `PORT` with the board's serial device):
   ```sh
   idf.py set-target esp32p4
   idf.py build
   idf.py -p PORT flash monitor
   ```
   If the board doesn't connect, hold **BOOT**, press **RESET**, release BOOT, and try again.
3. **Set it up on the screen.** On first start the clock shows a welcome page, then nearby networks, a password keyboard and a time zone picker. If something fails it says why ("That password didn't work", "Can't find …") and offers the next step. You can also set the time by hand and skip Wi-Fi; without Wi-Fi the time is lost on restart.

**Chip revision.** `sdkconfig.defaults` builds for ESP32-P4 revision v1.x. The flash tool prints the revision when it connects; if it says v3.x, replace the two `CONFIG_ESP32P4_*REV*` lines with the v3 settings, delete `sdkconfig`, and build again.

**Time server.** Network time comes from `pool.ntp.org`; change it in `idf.py menuconfig` → **Lineal Time**.

**Wi-Fi chip firmware.** The board's ESP32-C6 shipped with old ESP-Hosted firmware that sometimes stalls during large downloads. [`cpfw/`](cpfw/README.md) builds matching firmware for it. With `cpfw/coprocessor.bin` in place, the clock's build includes it and installs it over the board's internal link on the next start. A fresh board needs this once. If a new version of the clock is still on trial, the chip install waits until it's confirmed, and each image is only tried once, so a bad image can't leave the clock restarting.

## Calendars

*ESP32 only.* Lineal Time can show up to three Google calendars, each in its own colour.

1. On the clock, open Settings → **Calendar**. While that screen is open, the clock serves a setup page at the address it shows, with a QR code for a phone.
2. In Google Calendar, go to Settings → the calendar → *Integrate calendar* and copy the **Secret address in iCal format**.
3. Open the clock's page, paste the address and pick a colour.

The clock downloads each calendar over HTTPS every 15 minutes (and retries a failed download after 2 minutes). Events for the coming week appear on every face. The screen shows each calendar's state, such as "9 events this week · updated 3:05 PM" or "Not allowed · link the secret iCal address", and has Sync now.

The calendar reader (`main/cal.c`) handles repeating events (RRULE with COUNT, UNTIL, BYDAY, BYMONTHDAY, BYSETPOS and so on), exceptions, moved and cancelled occurrences, and the feed's own time zones. It's built to cope with hostile feeds: deep nesting, huge numbers and rules designed to take forever are all cut short.

Limitations: all-day events aren't shown, and titles lose accents and emoji (the fonts are ASCII). Secret addresses are kept only on the clock; they're never logged, shown on screen or sent back by the setup page.

## Updates over Wi-Fi

*ESP32 only.* The flash holds two copies of the app (`partitions.csv`), so a new version installs into the copy that isn't running.

1. Build: `idf.py build` makes `build/linealtime.bin`.
2. On the clock, open Settings → **Software**. It shows the address of its update page.
3. Either open that address in a browser and pick the file, or run:
   ```sh
   tools/send_update.sh CLOCK-ADDRESS              # sends build/linealtime.bin
   tools/send_update.sh CLOCK-ADDRESS other.bin
   ```

The clock checks that the file is Lineal Time firmware for this chip, writes it, verifies it and restarts into it. The screen goes dark while the file arrives (the panel flickers during the download) and comes back if the install fails.

**Automatic rollback.** A new version runs on trial. It's confirmed once it has run for 30 seconds and rejoined Wi-Fi (or if no network is saved). If it crashes or restarts first, or can't rejoin Wi-Fi within 3 minutes, the clock goes back to the previous version and the Software screen says so. Opening the serial monitor resets the board, so don't attach it during the 30-second trial, or the reset counts as a failure.

**First update after the rename.** A clock still running firmware from when this project was called Clockline only accepts files with that name, so flash it once over USB (`idf.py -p PORT flash`). Wi-Fi, calendars and settings are kept. From then on, Wi-Fi updates work as above.

## Security

The ESP32 clock serves web pages on your local network only while the Calendar or Software screen is open, and both screens close themselves when left alone.

- **Requests from other websites are refused.** A page you visit can't use your browser to send firmware to the clock or change its calendars: requests must come from the clock's own address (Origin and Host checks), and uploads must be sent as `application/octet-stream`.
- **Calendar downloads check certificates**, including their dates.
- **No passwords.** While the Software screen is open, anyone on your network can install firmware, and the firmware isn't signed. Only open it on a network you trust. Wi-Fi passwords and calendar addresses aren't encrypted in the board's flash, so anyone with the board and a USB cable can read them.
- **On the Pi** the service has no network access, can't gain privileges, and can't write anywhere but its data folder, the screen and the backlight.

## Preview without hardware

`preview/` renders every screen on your computer with the same LVGL as the firmware. It needs the `managed_components/` folder, so run `idf.py build` (or `idf.py reconfigure`) once first.

```sh
cd preview
make
./preview 885                 # the minute of day to start at: 885 = 2:45 PM
python3 topng.py out_*.raw    # needs numpy and Pillow
```

It acts out a whole session with simulated touches and saves a picture at each step: setting the time, swiping through every face, Settings, adding and deleting a reminder, the alarm, night, the Nightstand, an alert banner and an afternoon alarm.

- `CAL_NONE=1 ./preview 885` runs without the sample calendar (`preview/caltest/sample.ics`).
- `UPDATE_DEMO=receiving` (or `installed`, `failed`, `rollback`) shows the Software screen's other states.
- `FACES_AT="330,442,1240" ./preview 885` also draws faces 5–9 at those minutes of the day.
- `preview/caltest/run.sh` builds and runs the calendar reader's tests.

## How the code is organised

Everything under `main/` is shared by the ESP32 build, the Pi build and the preview, except the files marked ESP32. The Pi and the preview use the `*_stub.c` files in their place.

| File | What it does |
| --- | --- |
| `main/ui.c` | Screen manager: swipes, faces, alert and alarm banners, Nightstand switching |
| `main/face_*.c`, `main/nightstand.c` | The eleven faces and the Nightstand |
| `main/world.c`, `world_screen.c`, `flap_tiles.c` | World clock places and times; picking places; split-flap tiles |
| `main/sky.c` | Sunrise, sunset and the moon's age from the date and time zone |
| `main/settings_screen.c`, `set_time.c`, `add_reminder.c` | Settings, Set time / Alarm, Add reminder |
| `main/focus.c`, `focus_screen.c` | The focus timer and its screen |
| `main/settings.c`, `events.c` | Settings and the Nightstand window; reminders, samples and calendar events |
| `main/clock.c`, `timezones.c` | The time and its formatting; the time zone list |
| `main/cal.c` | iCalendar reader: streams a feed and expands the coming week |
| `main/ui_util.c`, `ui_keyboard.c`, `fonts/` | Drawing helpers, the on-screen keyboard, fonts |
| `main/wifi_setup.c`, `cal_screen.c`, `update_screen.c` | The Wi-Fi setup, Calendar and Software screens |
| `main/main.c`, `slide_esp.c`, `lv_mem_psram.c` | ESP32: panel power-on, display and touch, screen slides, LVGL memory in PSRAM |
| `main/net_time.c` | ESP32: Wi-Fi and network time |
| `main/cal_esp.c` | ESP32: calendar downloads and the setup page |
| `main/update_esp.c`, `cp_update.c` | ESP32: updates over Wi-Fi and rollback; Wi-Fi chip firmware |
| `main/http_guard.h`, `storage_nvs.c` | ESP32: refusing requests from other sites; saved data in NVS |
| `linux/` | Pi: framebuffer, touch and backlight (`main_linux.c`), saved files, installer and service |
| `preview/` | Desktop preview and the calendar tests |
| `cpfw/` | Firmware for the board's Wi-Fi chip |
| `tools/send_update.sh` | Sends a firmware file to the clock |

## Credits

- [LVGL](https://lvgl.io) draws everything. The ESP32 build uses [ESP-IDF](https://github.com/espressif/esp-idf), Waveshare's [board support package](https://components.espressif.com/components/waveshare/esp32_p4_platform) and Espressif's [ESP-Hosted](https://github.com/espressif/esp-hosted-mcu) for Wi-Fi.
- Fonts: Barlow Condensed, Jost, Inter, Fraunces and Special Elite from Google Fonts (SIL Open Font License), converted with [lv_font_conv](https://github.com/lvgl/lv_font_conv). Each font file's header has the settings used.

## License

Lineal Time is released under the [MIT License](LICENSE). The fonts in `main/fonts/` keep their own SIL Open Font License, and the libraries it builds on keep theirs.
