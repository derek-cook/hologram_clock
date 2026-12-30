# AGENTS.md

## Project

ESP32-S3 firmware for a WiFi/NTP-synchronized clock displayed on a 240×240
ST7789 TFT through `TFT_eSPI`. The clock is in `src/clock/main.cpp`; the graphics demo is in
`src/graphics_demo/main.cpp`. Shared display initialization is in
`lib/ClockDisplay/`, and PlatformIO configuration is in `platformio.ini`.

## Working Guidelines

- Keep changes focused and preserve existing hardware behavior unless requested.
- Do not commit or print `.env` contents. WiFi credentials must remain in
  `WIFI_SSID` and `WIFI_PASSWORD`, supplied by `check_env.py`.
- Treat display pins, rotation, inversion, backlight PWM, and TFT configuration
  as hardware-specific. Explain any changes to them.
- Preserve automatic DST handling through the POSIX `TZ` string and NTP setup.
- Avoid editing vendored code under `lib/TFT_eSPI/` unless explicitly required.
- Follow the existing Arduino/C++ style and prefer small, readable functions.

## Validation

From the repository root:

```sh
pio run
```

Hardware-dependent changes should also be uploaded and checked on the device:

```sh
pio run --target upload
pio device monitor
```

The default PlatformIO environment is `clock`. Building the clock requires a
local `.env` containing `WIFI_SSID` and `WIFI_PASSWORD`. Also validate the offline
graphics demo with `pio run -e graphics-demo`; it does not load WiFi credentials.
