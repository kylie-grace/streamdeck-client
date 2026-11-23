# Freenove display and touch UI

This is a native 480 × 320 display client for the Freenove FNK0104S. It uses
the existing MIT DisplayDrivers, Arduino_GFX and SensorLib implementations.
There is no browser, LVGL, SD dependency or custom bootloader in this module.

The implementation is prepared for integration. It has not been compiled or
physically tested as a Stream Deck application at this revision. Launcher's
earlier basic display/touch qualification establishes a hardware reference, not
proof that this client or either Elgato layout works on the device.

## Hardware initialization

The parent build must select DisplayDrivers' Arduino_GFX backend and define the
same proven panel configuration as Launcher:

| Setting | Value |
| --- | --- |
| `USE_ARDUINO_GFX` | `1` |
| `TFT_DATABUS_N` / `TFT_DISPLAY_DRIVER_N` | `0` / `2` (SPI / ST7796) |
| `TFT_WIDTH` / `TFT_HEIGHT` | `320` / `480`, unrotated |
| MOSI / MISO / SCK / CS / DC | `11` / `13` / `12` / `10` / `46` |
| Display reset / backlight / IPS | `-1` / `45` / `1` |
| Column/row offsets | All zero |
| Display runtime rotation | `1`, resulting in 480 × 320 |
| Touch SDA / SCL / reset / interrupt | `16` / `15` / `18` / `17` |
| Touch address / threshold | `0x38` / `40` |
| Audio enable | GPIO `1` high: audio off |

`begin()` releases retained GPIO holds on backlight 45 and touch reset 18 before
initializing them. It keeps TFT CS high during startup, initially blanks the
backlight, initializes the existing panel driver and then enables the backlight.
Version 0.1.1 controls active-high GPIO 45 with Arduino 3.3.9's pin-based
`ledcAttach`/`ledcWrite` APIs at 5 kHz and 8-bit resolution, matching the proven
Launcher HAL configuration. `deckui::brightness(0..100)` retains the bridge's
requested grid level in RAM; status/setup/error screens temporarily use 100%.
Returning to the deck reapplies the requested level, including zero. A failed
PWM attachment falls back to full backlight so recovery controls stay legible.
Physical PWM range and intermediate-level appearance remain untested.
Touch initialization uses SensorLib's polling mode. No application data, NVS,
SD contents or partition table is modified by this module.

Pins and orientation were checked against MIT Launcher
`boards/ES3C28P/interface.cpp` and `src/hal/inputs/touch.cpp` at `697f8f3`.
The zero-based rotation-1 transform is `x = rawY`, `y = 319 - rawX`.
Out-of-range points are rejected. No FM1 Buddy source or GPL driver code was
copied. Launcher and each dependency retain their own upstream license notices.

## Pinned dependency APIs

| Component | Reference commit | APIs used |
| --- | --- | --- |
| DisplayDrivers | `79d2dc757d0684a3f63ab027920edd152972f93f` | `tft_display`, `begin`, `setRotation`, text/shapes, `native`, `display` |
| Arduino_GFX | `2ef1b8f958818b4cba66728df4c2f78bb77f0321` | Mutable-buffer `Arduino_GFX::draw16bitRGBBitmap` bulk transfer |
| SensorLib | `19a338eb271ef0ab6ad271a934cbfb2cd20086c6` | `touch/TouchDrvFT6X36.hpp`, `setPins`, `begin`, `interruptPolling`, `setThreshold`, `getTouchPoints` |
| ESP32 Arduino / ESP-IDF | Parent build pin | `Wire`, GPIO, `gpio_hold_dis`, PSRAM-capable `heap_caps_malloc` |
| ESP32 Arduino 3.3.9 LEDC | Pinned core `esp32-hal-ledc.h` | `ledcAttach(pin, frequency, resolution)`, `ledcWrite(pin, duty)`, `ledcDetach(pin)` |

The application must enable and initialize the board's 8 MB OPI PSRAM through
its existing ESP32-S3 build configuration. `begin()` reserves one 192,000-byte
PSRAM block for fifteen 80 × 80 RGB565 icons. Allocation failure is reported;
it does not silently consume 192 KB of internal Wi-Fi memory instead. There
is also a fixed 256-byte internal-RAM scanline and small fixed metadata arrays.
No per-frame image allocation occurs in this UI.

DisplayDrivers' generic `pushImage` currently emits pixels individually, so icon
rows use the already selected Arduino_GFX backend's bulk bitmap API. Each row
is copied or nearest-neighbor scaled into the mutable scanline, preserving RGB565
host endianness. The source icon cache remains upright and unchanged. Scaling
preserves the square aspect ratio; images are centered inside their key targets.

## Application contract

Include `board_ui.h`; all functions are in `deckui`. Call every UI function
from the same application loop task. Network callbacks must queue work into
that task rather than draw concurrently. The bitmap row buffer and touch bus
are deliberately single-owner resources.

- `begin()` initializes the board and returns false on unavailable display,
  touch or icon-cache initialization. The graphics wrapper has no electrical
  panel probe; true is software initialization, not hardware qualification.
- `readTouch(x, y)` reads current SensorLib reports directly. It returns true
  for down/contact and repeats while held. It returns false on lift, no valid
  report or I2C read failure, setting both coordinates to `-1`. It never uses
  Launcher's transient input flags, heat maps, or its 250 ms debounce. It does
  **not** call SensorLib `reset()` per sample: that API pulses the physical reset
  line in the pinned version. The parent owns press/release and brief-error
  filtering, so it can preserve held actions and release on disconnect.
- `deck(cols, rows, target, paired)` supports exactly 3 × 2 and 5 × 3. Keys are
  row-major, indexed from zero. Header text identifies the active Work/Personal
  target and Elgato pairing state. Same target/layout retains icons; changing
  target or layout clears them. A pairing-state change only repaints the header;
  an unchanged call while the deck is visible does nothing. Invalid layouts
  show a helpful status screen. Establish the deck before sending its icons.
- `icon(key, pixels, side)` synchronously copies a square, upright, host-endian
  RGB565 image of side 1–80 into the fixed per-key cache. Native 72/80-pixel
  images are supported. The caller can reuse its decode buffer after return.
  Null pixels or zero side clears a key; oversized images/invalid keys are
  ignored. Only the changed visible key is redrawn.
- `pressed(key, down)` changes the key outline without erasing its icon. It
  does not send events or impose a hold timeout.
- `status(title, detail, target, address)` shows bounded user-facing text and
  an optional setup address. This hides the key grid; `hitKey()` then returns
  `-1`. Setup AP information belongs in the supplied detail/address strings.
- `hitControl(x, y)` maps only the three footer rectangles to `SwitchTarget`,
  `Setup` and `Launcher`. Controls remain visible on status screens. The parent
  performs the target switch, configuration flow and safe return to Launcher.

Both grids leave room for a concise header and clearly outlined 44-pixel-high
**Target**, **Setup** and **Launcher** buttons. The dark UI uses electric-pink
RGB565 `0xF8B2`, derived from `#FF1493`. Missing images show key numbers until
Elgato supplies their images. The UI does not invent actions for blank keys.

## Validation still required

Version0.1.2 opens Setup on the existing LAN when connected and shows that IP
URL instead of instructing the Mac to join the hotspot. The page requires user
`deck` and the device setup key for GET and POST. The same key secures initial
`Deck Setup` Wi-Fi; failed LAN reconfiguration falls back to the hotspot after15s.
The server is stopped outside Setup. Real LAN access/recovery remains to test.

Compile with the pinned parent configuration, then validate orientation, all
touch edges and both grids on the actual board. Verify recognizable button images
and colors, held/released outlines, dynamic icon changes, target switching,
setup/status readability and return to Launcher. Pairing, profile/page changes,
disconnect/reconnect and work/personal Mac compatibility require the integrated
bridge and official Elgato software; this UI alone does not establish them.
