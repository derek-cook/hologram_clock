# Hologram clock

A digital clock running on an ESP32 microcontroller, with a ST7789 1.3 inch display. The beam splitter cube adds a hologram effect, similar to how HUD (heads-up display) works, but is not required for the clock.

![Clock Demo](images/clock.jpg)

Note: This is probably not the most efficient way to run a clock. Ideally I'd have RTC functionality, power loss recovery, low-power sleep mode, a way to set time and brightness, etc.

## Features

- env variables for wifi credentials using platformio script to set macros dynamically and securely
- Dims the backlight between 10pm and 7am, just to demo the pwm on the BL pin.
- reversed display mode to handle HUD/mirroring
- WiFi-connected NTP time synchronization
- TFT LCD display with customizable clock interface
- Support for ESP32-S3 and other ESP32 variants (with few changes)

## Hardware Requirements

- ESP32-S3 (or other ESP32 variant)
- TFT LCD display compatible with Adafruit_STXX library
- WiFi connection for time synchronization

## Setup Instructions

### 1. Install Dependencies

This project uses PlatformIO. Make sure you have PlatformIO installed.

### 2. Configure WiFi Credentials

Create a `.env` file in the project root directory with your WiFi credentials:

```bash
# Create .env file
touch .env
```

Add the following content to your `.env` file:

```
WIFI_SSID=YourWiFiNetworkName
WIFI_PASSWORD=YourWiFiPassword
```

**Important:** 
- Do not use quotes around the values
- Replace with your actual WiFi network name and password
- The `.env` file is automatically ignored by git for security

### 3. Build and Upload

```bash
# Build the project
pio run

# Upload to ESP32
pio run --target upload

# Monitor serial output
pio device monitor
```

You may need to press the reset button on the device (the qt py esp32-s3 in my case requires this due to a known boot issue with espressif).


## Project Structure

```text
hologram_clock/
├── src/
│   ├── clock/main.cpp           # WiFi/NTP clock
│   ├── graphics_demo/main.cpp   # Continuous graphics demo
│   └── aquarium/main.cpp        # Animated fish and swaying grass
├── lib/
│   ├── ClockDisplay/            # Shared display initialization
│   └── TFT_eSPI/                # Existing display driver and pin configuration
├── platformio.ini              # Sketch environments and board settings
├── check_env.py                 # Clock WiFi credential loading
├── wifi_config.template
└── README.md
```

The `clock` environment is the default, so `pio run` and
`pio run --target upload` build and flash the clock. Each environment selects
only its own source folder. Both sketches use `lib/ClockDisplay` for display
initialization, preserving rotation 4, inversion, and full-brightness PWM.
Display pins remain configured in `lib/TFT_eSPI/User_Setup.h`.

| Sketch | Build | Flash |
| --- | --- | --- |
| Clock (requires `.env`) | `pio run -e clock` | `pio run -e clock --target upload` |
| Graphics demo (offline) | `pio run -e graphics-demo` | `pio run -e graphics-demo --target upload` |
| Aquarium (offline) | `pio run -e aquarium` | `pio run -e aquarium --target upload` |

Monitor any sketch with `pio device monitor -e <environment>` at 115200 baud. In PlatformIO's
Project Tasks UI, expand the desired environment and choose **Upload**.
The old `esp32-s3-devkitc-1` and `display-sample` environment names remain aliases.

To add a sketch, create `src/new_sketch/main.cpp` with `#include <Arduino.h>`,
`setup()`, and `loop()`, then add an environment:

```ini
[env:new-sketch]
extends = esp32-s3
build_src_filter = -<*> +<new_sketch/>
```

Include `<ClockDisplay.h>`, create a `TFT_eSPI` instance, and call
`initializeDisplay(tft)` from `setup()` to reuse the display setup. Add
`extra_scripts = pre:check_env.py` only if the sketch needs WiFi credentials.


## Troubleshooting

### Build Errors about Missing Environment Variables

If you get build errors about `WIFI_SSID` or `WIFI_PASSWORD` not being defined:

1. Make sure you created the `.env` file in the project root
2. Check that the `.env` file contains the correct variable names
3. Ensure there are no quotes around the values
4. Restart your PlatformIO environment

## License
This project is based on Adafruit's TFT examples and is provided under the MIT license. 

## Bundled display sample

`src/graphics_demo/main.cpp` is adapted from TFT_eSPI's bundled
`examples/320 x 240/TFT_graphicstest_one_lib/TFT_graphicstest_one_lib.ino`.
It uses the existing 240×240 ST7789 configuration and clock wiring, inversion,
rotation 4 for the prism, and full-brightness backlight PWM. It continuously cycles through all graphics
benchmarks in the prism orientation, pausing one second after each test, three
seconds after the text demo, and two seconds before restarting. Serial benchmark
results use 115200 baud. No WiFi credentials are needed for this sample.

```sh
# Build and flash the sample
pio run -e graphics-demo --target upload
pio device monitor -e graphics-demo

# Restore the clock (requires .env)
pio run -e clock --target upload
```

The default `pio run` builds the clock in `src/clock/main.cpp`.
