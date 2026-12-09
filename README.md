# adsb-radar

> **Fork notice.** This is a fork of **[adsb-radar by Mark Williams](https://github.com/MWP/adsb-radar)**, who created the original project: the SDL3 renderer, map layers, GPS support, readsb integration and the retro radar look. All credit for that foundation goes to him. This fork ([peterDijk/adsb-radar](https://github.com/peterDijk/adsb-radar)) builds on it with ATC-style labels, a coverage plot, aircraft type lookup and a headless server setup. See [Changes in this fork](#changes-in-this-fork).

A lightweight, retro-themed ADS-B radar display written in C with SDL3. It runs on Raspberry Pi 4/5 using KMS/DRM or a desktop session, and can also run in a window on macOS and Linux.

The software reads live aircraft data from a [readsb](https://github.com/wiedehopf/readsb) instance (bundled in Linux builds by default), [dump1090-fa](https://github.com/flightaware/dump1090), or a compatible feed. It can poll `/data/aircraft.json` over HTTP or read a local JSON file. An attached serial GPS can optionally keep the map centred on the device's current position.

![adsb-radar overview: ATC-style labels with leader lines, trails, range rings and airport runways around Amsterdam Schiphol](docs/screenshot-overview.webp)

![adsb-radar during a 7700 emergency: red label, banner and pulsing border](docs/screenshot-emergency.webp)

*Both screenshots show this fork running on macOS with the synthetic aircraft feed, centred on Amsterdam Schiphol. The desktop demo uses an 800×480 window. To try the interface without a radio, follow [Trying it on a desktop](#trying-it-on-a-desktop-macos-or-linux-no-radio).*

---

## Project

This fork extends Mark Williams' SDL3 radar display with configurable ATC-style labels, map points and names, aircraft lookup, coverage tracking, and a collapsible aircraft list. It supports both an all-in-one Raspberry Pi receiver/display and a split setup with a headless receiver serving data to one or more displays. See [Using a separate server Pi](#using-a-separate-server-pi) for the split setup.

## Raspberry Pi quick start

This software setup is for Raspberry Pi OS 64-bit booting to a console, with the display driven directly through KMS/DRM. For the original project's hardware, display wiring and OS-specific screen setup, see the [Instructables how-to](https://www.instructables.com/Offline-Retro-ADS-B-Radar-a-Standalone-Aircraft-Tr/).

1. Flash Raspberry Pi OS Lite (64-bit), enable SSH/network access in Raspberry Pi Imager, boot the Pi, and connect over SSH as a normal user with `sudo` access.
2. Clone and build the radar client on the Pi:

   ```bash
   sudo apt update
   sudo apt install -y git
   git clone https://github.com/peterDijk/adsb-radar.git
   cd adsb-radar
   ./scripts/prepare.sh
   ./build.sh -DBUILD_READSB=OFF
   ```

3. Choose the data source:
   - **RTL-SDR plugged into this Pi:** run `./scripts/install-server.sh`. It builds readsb and enables `readsb` and `adsb-web` system services on port 8080.
   - **Another receiver/server:** use its address and port in the local config below; see [docs/SERVER.md](docs/SERVER.md) to set up a separate Pi with this repo's server installer.

4. Put your location, feed and display-card settings in `~/.config/adsb-radar/adsb-radar.local.ini` (the shipped config has `local_json` set, so clear it to use HTTP):

   ```ini
   [network]
   host = 127.0.0.1
   port = 8080
   poll_interval_ms = 500
   local_json =

   [view]
   center_lat = 51.5
   center_lon = -0.1

   [display]
   video_driver = kmsdrm
   kmsdrm_device = 0
   ```

   For a separate receiver, replace `127.0.0.1` with its IP. If the display does not appear, check `/dev/dri/card*` and set `kmsdrm_device` to the display's card index.

5. Enable the display service:

   ```bash
   bash scripts/install-display.sh
   sudo reboot
   ```

   The installer adds the login user to available `video`, `render`, `input` and `plugdev` groups and enables `adsb-radar.service` on tty1. Check it with `sudo systemctl status adsb-radar` and `sudo journalctl -u adsb-radar -f`. The display service takes over tty1, so boot Raspberry Pi OS Lite to the console rather than starting a desktop session.

To update the client later, run `git pull`, rebuild with `./build.sh -DBUILD_READSB=OFF`, then restart it with `sudo systemctl restart adsb-radar`.

---

## Software Features

- **Live aircraft tracking** — polls `aircraft.json` over HTTP or reads a local file directly
- **Altitude colouring** — dots use an HSV hue ramp (red → green → blue → purple) across 0–15 000 m
- **Heading lines** — proportional to ground speed, suppressed when speed is unknown
- **Position trails** — altitude-coloured, fading with age, up to 300 points per aircraft
- **Configurable map layers** — up to 16 GeoJSON or ESRI Shapefile layers with per-layer colour
- **Max-range circle** — tracks and draws the radius of the farthest aircraft seen
- **Coverage plot** — farthest aircraft seen in each 5° bearing sector, drawn as dim sector arcs; dips show where the antenna is blocked (off by default; set `coverage_polygon = true`, or enable the `COV` button with `coverage_buttons = true`)
- **ATC-style labels** — data blocks with leader lines, automatic declutter placement, tap-to-pin and emergency squawk alerts
- **Aircraft type lookup** — type, registration, model and year of manufacture from an offline database
- **Night mode** — red-tinted dimming for dark rooms
- **Aircraft list panel** — collapsible panel listing aircraft currently in the viewport, with callsign, altitude and speed; RSSI is optional
- **Separate server Pi** — run the antenna and decoder on one Pi and the display on another
- **Serial GPS** — NMEA reader thread; re-centres the map on your own position when locked
- **Airport weather** — optional top-right METAR panel for a configurable ICAO airport, refreshed in the background
- **Touch and mouse input** — zoom, pan, and button controls; safe on touch-only displays
- **Imperial and metric units** — nm/kt/ft or km/km/h/m, switchable in config
- **KMS/DRM framebuffer** — runs on a bare Raspberry Pi TTY with no desktop compositor

---

## Changes in this fork

Everything below was added on top of Mark Williams' original version:

- **Configurable labels** — `[labels]` section with selectable fields, monospace font, text halo and an opaque or transparent box.
- **ATC data-block labels** — callsign and type/wake, flight level with climb/descent arrow and cleared level, speed and squawk. Leader lines, automatic placement (`declutter`), `full_label_count` to limit full labels to the nearest N aircraft, and tap/click to pin a label (pinned aircraft get corner brackets).
- **Emergency alerts** — squawks 7500/7600/7700 turn the label red and blink, with a pulsing border and banner.
- **Altitude legend** — colour key bottom-left, labelled with flight levels in imperial mode.
- **Scope-style symbols and trails** — `dot_style = square|circle`, `altitude_color` on/off, and `trail_style = radar` for discrete history dots like a real scope.
- **Aircraft database** — `assets/aircraft.db` (built from tar1090-db, regenerate with `tools/build_aircraft_db.py`) adds type, registration, model description and year for feeds that lack them, such as plain dump1090-fa.
- **Coverage plot** — per-bearing range arcs; optional `COV` and `RST` buttons (`coverage_buttons = true`).
- **METAR panel** — fetches and displays the latest report for a configurable ICAO airport in the top-right corner.
- **Clock and status HUD** — switch the top-left clock between analog, digital with seconds, and digital without seconds; optional aircraft, range and GPS details appear below it. `COV`/`RST` are hidden unless enabled.
- **Night mode** — `NGT`/`DAY` button with a red tint.
- **Raspberry Pi display service** — `scripts/install-display.sh` adds device-group access and enables the KMS/DRM display at boot.
- **Server Pi install** — `scripts/install-server.sh` and [docs/SERVER.md](docs/SERVER.md) for a headless readsb server serving `aircraft.json` over HTTP.
- **Bug fixes** — NaN heading lines, positions and trails under `-ffast-math` (positionless aircraft no longer poison max range or trails), and a `strtok_r` feature-macro fix in `config.c`.
- **Tuned defaults** — `adsb-radar.ini` retuned for an 800×480 display.
- **macOS / desktop build** — `-DBUILD_READSB=OFF` option, CMake 4 compatibility, a macOS fix for the GPS serial code, and `scripts/run-desktop.sh` with a synthetic aircraft feed (`tools/fake_aircraft.py`).

---

## Requirements

### Build host

```
sudo apt install build-essential cmake git pkg-config curl libdrm-dev libgbm-dev libzstd-dev \
    zlib1g-dev librtlsdr-dev libusb-1.0-0-dev libncurses-dev \
	libsoapysdr-dev libhackrf-dev libbladerf-dev libad9361-dev libiio-dev \
	libudev-dev libinput-dev libudev1
```

On Debian/Ubuntu, Fedora and Arch (or macOS with Homebrew), `./scripts/prepare.sh` installs these for you, then `./build.sh` builds everything (pass extra CMake flags through, e.g. `./build.sh -DBUILD_READSB=OFF`).

All other dependencies (SDL3, SDL3\_ttf, FreeType, cJSON) are fetched and built automatically by CMake. No system SDL or TTF packages are needed or used.

### Runtime (Raspberry Pi)

- User must have permission to access the DRM device (on Raspberry Pi OS, typically via the `video` group) for KMS/DRM framebuffer access
- Tested on Raspberry Pi 4 (Cortex-A72) and Raspberry Pi 5 (Cortex-A76)

---

## Building

```bash
# Desktop / debug build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DSDL_UNIX_CONSOLE_BUILD=ON
cmake --build build -j$(nproc)

# Release build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSDL_UNIX_CONSOLE_BUILD=ON
cmake --build build -j$(nproc)
```

The build produces `build/adsb-radar` and, when `BUILD_READSB` is enabled, `build/readsb`. `BUILD_READSB` defaults to ON except on macOS, where it defaults to OFF; pass `-DBUILD_READSB=OFF` to skip the decoder. Assets and the default config file are copied into the build directory automatically.

> After adding a new `.c` source file, re-run `cmake -S . -B build` to refresh the file glob before building.

### Cross-compiling for Raspberry Pi

```bash
sudo apt install gcc-aarch64-linux-gnu

# RPi 4 (Cortex-A72)
cmake -S . -B build-rpi \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-toolchain.cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_READSB=OFF
cmake --build build-rpi -j$(nproc)

# RPi 5 (Cortex-A76)
cmake -S . -B build-rpi5 \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-toolchain.cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -DRPI_CPU=cortex-a76 \
    -DBUILD_READSB=OFF
cmake --build build-rpi5 -j$(nproc)
```

These cross-compilation commands build the radar client only. Build `readsb` natively on the Pi or use the [separate server setup](#using-a-separate-server-pi).

---

## Running

```bash
./build/adsb-radar
```

### Trying it on a desktop (macOS or Linux, no radio)

You can run the radar in a window on a laptop, fed by synthetic aircraft, which is handy for development and for taking screenshots. Tested on an Apple Silicon Mac.

```bash
# one-off: macOS needs cmake (Linux: your distro's cmake package)
brew install cmake

# readsb is Linux-only and is skipped automatically on macOS
# (on Linux add -DBUILD_READSB=OFF to skip it too)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8

# start the fake aircraft feed and open an 800x480 window
scripts/run-desktop.sh
```

`scripts/run-desktop.sh` writes `build/adsb-radar-desktop.ini` (a copy of `adsb-radar.ini` set to windowed 800x480, no KMS driver, reading a fake feed), starts `tools/fake_aircraft.py`, and runs the radar from the repo root. The fake feed has 9 aircraft flying straight lines around the configured map centre, at real speed (a 450 kt aircraft crosses the default view in about 10 minutes; use `--speedup 4` to build trails faster). Aircraft leave the view and re-enter on the other side, so about 8 are on screen at any time. Add `--emergency` for a blinking `7700` aircraft; see `python3 tools/fake_aircraft.py --help` for more options.

To take a screenshot on macOS, press `Cmd+Shift+4`, then `Space`, then click the window. Press `Q` or `Esc` to quit.

Notes:
- The first configure downloads SDL3, SDL3_ttf and cJSON from GitHub, so it needs internet access.
- The fake aircraft are generated, so their callsigns, routes and positions are not real.
- Aircraft shown with `t`/`r`/`desc` come from the fake feed itself, not from `assets/aircraft.db`.

### Using the bundled readsb

When `BUILD_READSB` is enabled (the default on Linux), the build includes a `readsb` binary. Run it alongside adsb-radar to decode from a connected RTL-SDR dongle:

```bash
./build/readsb --no-interactive --metric --write-json=/tmp --write-json-every=1 \
         --device-type rtlsdr --ppm=0
```

Then point adsb-radar at the output file:

```ini
[network]
local_json = /tmp/aircraft.json
```

Key options:

| Option | Purpose |
| --- | --- |
| `--no-interactive` | disable the ncurses UI |
| `--metric` | use metric units in readsb output |
| `--write-json=/tmp` | write `aircraft.json` to this directory every `--write-json-every` seconds |
| `--write-json-every=1` | update interval in seconds |
| `--device-type rtlsdr` | select RTL-SDR as the input device |
| `--ppm=0` | RTL-SDR frequency correction in parts per million |

### Using a separate server Pi

The antenna and decoder can run on a second Raspberry Pi placed where reception is best, while the display Pi pulls the data over your network. `scripts/install-server.sh` sets up the server Pi: it builds the pinned readsb version and serves `/data/aircraft.json` over HTTP on port 8080. See [docs/SERVER.md](docs/SERVER.md) for the full walkthrough.

On the display Pi, point adsb-radar at the server and set `local_json` to empty, otherwise the local file is read and the network settings are ignored. (Commenting it out only works when editing the main ini; in a `*.local.ini` override a missing key keeps the base value, so use an empty value there.)

```ini
[network]
host             = 192.168.1.50
port             = 8080
poll_interval_ms = 500
local_json       =
```

The server has no authentication, so keep it on your home network.

## Configuration

The app starts with built-in defaults, then loads the first available main config file: a path passed as the first command-line argument, `./adsb-radar.ini`, or `~/.config/adsb-radar/adsb-radar.ini`. It then applies local overrides in this order: a sibling `<config-name>.local.ini`, followed by `~/.config/adsb-radar/adsb-radar.local.ini` (the latter wins if both set the same key). Missing keys keep their existing value. Run with a custom main config like this:

```bash
./build/adsb-radar /path/to/my-radar.ini
```

The bundled `adsb-radar.ini` is fully commented and documents every available key. Relative map and font paths are resolved from the process working directory.

### Private overrides (e.g. your real location)

Keep personal settings out of the repo with a small override file that contains only the keys you want to change. It is applied on top of the main ini, and every key you leave out keeps its value from the main ini. The app looks for, in this order (later wins):

1. `adsb-radar.local.ini` next to the main ini (for `my.ini` this is `my.local.ini`)
2. `~/.config/adsb-radar/adsb-radar.local.ini`

For example, `~/.config/adsb-radar/adsb-radar.local.ini`:

```ini
[view]
center_lat = 51.5
center_lon = 4.5
```

`*.local.ini` is gitignored, and the file in `~/.config` lives outside the repo and survives rebuilds and `git pull`.

Key sections:

| Section | Purpose |
| --- | --- |
| `[network]` | dump1090/readsb host, port, poll interval, or local file path |
| `[metar]` | optional four-character airport code and METAR refresh interval |
| `[display]` | window size, fullscreen, video driver, max-range circle, `show_buttons`, `aircraft_list_button` (AC list toggle, default off), `coverage_buttons` (COV/RST, default off), `stats_details` (active/total/max range/GPS lines under the clock, default off) |
| `[map]` | up to 16 GeoJSON/SHP layers with optional per-layer colour |
| `[view]` | map centre (lat/lon) and initial zoom level |
| `[aircraft]` | age/fade timeouts, trail length, dot size, heading line length |
| `[units]` | `imperial` (nm/kt/ft) or `metric` (km/km/h/m) |
| `[font]` | TTF font path and sizes for labels and the aircraft list |
| `[gps]` | serial port, baud rate, lock-on-start |
| `[colours]` | RGBA colours for every display element |

The top-left clock has a large living-room display. Click or tap its panel to cycle between a radar-style analog clock face, digital time with seconds, and digital time without seconds. The default is digital time without seconds; the date and map coordinates are not shown in the clock panel.

To show a METAR in the top-right corner, set a four-character ICAO code in the `[metar]` section of your main or local config:

```ini
[metar]
airport = EHAM
refresh_interval_minutes = 10
```

The latest raw report is fetched from the Aviation Weather Center API in a separate background thread, so a slow request does not interrupt aircraft updates. The panel shows the report's fetch time in UTC; on a failed refresh the last successful report remains visible and is marked `STALE`. This requires `curl` and an internet connection. Leave `airport` empty to hide the panel.

---

## Aircraft labels and display options

- `[labels] lines` chooses the fields on each label (callsign, type, reg, squawk, alt, vs, gs, track, dist, bearing, ...). `full_label_count` gives the nearest N aircraft the configured full label; other aircraft use a compact callsign and flight-level label when those values are available. Tapping or clicking an aircraft pins its richer `detail_lines` label (type description, registration, vertical rate, distance, bearing and RSSI by default), even when it is outside that nearest-N group.
- Squawks 7500/7600/7700 turn the label red and trigger a pulsing border and banner (`emergency_alert`).
- A colour key for the altitude gradient is drawn bottom-left (`altitude_legend`).
- The `NGT`/`DAY` button (or `night_mode` and `night_filter`) dims the whole screen with a red tint.
- `trail_style = line` draws solid fading trails instead of dotted ones; `trail_style = radar` draws discrete history dots like a real scope (one every `trail_interval_seconds`, newest brightest).
- `dot_style = square` draws a scope-style square symbol; `altitude_color = false` colours symbols and trails like the labels instead of by altitude (the altitude legend is hidden then). A pinned aircraft gets corner brackets.
- Labels follow the ATC data-block layout: callsign and type/wake, flight level with a climb/descent arrow plus the cleared level, then speed and squawk (`level`, `cleared`, `wake`, `typewake` fields). With `declutter = true` each label gets a leader line and is placed automatically around its aircraft; tap or click an aircraft to pin its full label.

### Aircraft type and registration lookup

Plain dump1090-fa does not send `t` (type), `r` (registration) or `desc` (model). `assets/aircraft.db` fills them in, together with the year of manufacture (`year`), from the ICAO address. It is built from the [tar1090-db](https://github.com/wiedehopf/tar1090-db) project and can be regenerated with:

```bash
python3 tools/build_aircraft_db.py
```

Set `[aircraft] database` to an empty value to disable the lookup.

---

## Map data

Three GeoJSON files are included:

- `world_coastlines.geojson` — world coastline polygons
- `world_airports.geojson` — world airport locations
- `world_cities_500kplus.geojson` - world city locations (500k+ population)
  
Additional layers can be added in `[map]` using GeoJSON FeatureCollections with LineString, MultiLineString, Polygon, MultiPolygon, Point or MultiPoint geometry, or an ESRI Shapefile. GeoJSON point features can be drawn as dots or rings and named from their `properties.name`; line names can also be shown. Shapefiles support polylines and polygons only. Polygon layers are drawn as outlines.

The `world_coastlines.geojson` file was sourced from [geojson-maps.kyd.au](https://geojson-maps.kyd.au).
These maps are derived from Natural Earth data and are in the public domain.

The `world_airports.geojson` file was generated using [overpass-turbo.eu](https://overpass-turbo.eu) with the query:
```
[out:json][timeout:9000];
(
  way["aeroway"="runway"];
  way["aeroway"="aerodrome"]["iata"];
  relation["aeroway"="aerodrome"]["iata"];
);
out geom;
```

The `world_cities_500kplus.geojson` file was generated using [overpass-turbo.eu](https://overpass-turbo.eu) with the query:
```
[out:json][timeout:900];
node["place"~"city|town"]["population"~"^[5-9][0-9]{4,}|^[0-9]{6,}$"];
out body;
```

---

## Controls

Mouse and touchscreen are the primary input methods. Keyboard controls are limited to map reset and quit.

### Mouse and touchscreen

| Input | Action |
| --- | --- |
| Drag | Pan the map |
| Scroll wheel | Zoom in/out |
| Two-finger pinch | Zoom in/out |
| Click / tap an aircraft or its label | Pin/unpin that aircraft's detailed label; its symbol gets corner brackets |

There are no pan arrows. On-screen buttons respond to both click and tap:

| Button | Action |
| --- | --- |
| `+` / `−` | Zoom in / zoom out |
| `CTR` | Reset view to configured centre |
| `GPS` | Toggle GPS re-centring (shown only when GPS is enabled) |
| `COV` (bottom-left, next to `NGT`; needs `coverage_buttons = true`) | Show/hide the coverage plot (outlined when on) |
| `RST` (bottom-left; needs `coverage_buttons = true`) | Reset accumulated maximum-range and bearing-sector coverage |
| `AC` / `X` (top-right; needs `aircraft_list_button = true`) | Expand/collapse the aircraft list panel |
| Clock (top-left) | Cycle analog clock, digital HH:MM:SS, and digital HH:MM |
| `EXIT` (bottom-left) | Quit (shown only when `exit_button = true` in config) |

### Keyboard

| Key | Action |
| --- | --- |
| `R` | Reset map to the configured centre and initial zoom |
| `Q` / `Escape` | Quit |

Keyboard input is limited to reset and quit; use drag, the mouse wheel, touch gestures, and on-screen controls for map navigation.

---

## AI assistance

This project was developed with the assistance of [Claude Code](https://claude.ai/code) (Anthropic). Claude contributed to code architecture, build system configuration, documentation, and licence compliance review. All code was authored, reviewed, and directed by the project maintainer.

---

## License

[GNU General Public License v3.0 or later](LICENSE)

Copyright (C) 2026 Mark Williams (original work)
Modifications Copyright (C) 2026 Peter van Dijk
