# minimatter

Matter-over-Thread example firmware for the M5Stack NanoH2. It exposes a standard Soil Sensor endpoint backed by a random soil-moisture provider, a Generic Switch endpoint backed by the NanoH2 user button, Root Node power-source information for USB DC supply, and a manufacturer diagnostics endpoint for internal device temperature.

## Hardware

- Target: ESP32-H2 / M5Stack NanoH2
- Button: GPIO 9, active low
- Blue LED: GPIO 4, intentionally not controlled by this firmware
- RGB LED: WS2812, data GPIO 11, enable GPIO 10, one LED, GRB order

## Architecture

`app_main` only coordinates startup. Code is split by ownership:

- `main/system`: board definitions, NanoH2 button input, RGB LED, commissioning status, OpenThread config, ESP32-H2 internal temperature provider.
- `main/matter`: Matter endpoint adapters and data-model glue.
- `main/sensors`: replaceable application sensor providers, currently the random soil-moisture provider.

## Prerequisites

- ESP-IDF 5.5.4
- ESP-Matter `release/v1.5`
- `ESP_MATTER_PATH` set to the ESP-Matter checkout

## Build

```sh
. /home/ried/.espressif/v5.5.4/esp-idf/export.sh
export ESP_MATTER_PATH=/home/ried/repositories/esp-matter
. /home/ried/repositories/esp-matter/export.sh
idf.py set-target esp32h2
idf.py fullclean
idf.py build
```

## Development Commissioning Identity

- VID/PID: `0xFFF1` / `0x8001`
- Test passcode: `20202021`
- Test discriminator: `3840`
- Commissioning flow: Standard Flow, BLE rendezvous, Thread networking

## Matter Endpoints

- Endpoint 0: Root Node, Power Source Configuration, Power Source wired USB DC present
- Soil Sensor endpoint: Descriptor, Identify, Soil Measurement
- Generic Switch endpoint: Descriptor, Identify, Switch
- System Diagnostics endpoint: Descriptor, manufacturer-specific diagnostics cluster
  - `0xFFF1FC01/0x00000000`: internal temperature in centi-degrees Celsius

The USB console logs the current commissioning state and prints a manual setup code only when the local stack state makes it usable.

## Known Limitations

- Soil moisture is a random test provider, not a physical sensor.
- Internal temperature is the ESP32-H2 die temperature and is intentionally not exposed as a standard Temperature Sensor device.
- USB input voltage/current are not reported because the NanoH2 board power path is not measured by this firmware.
- Hardware behavior is build-verified only; commissioning and physical LED/button behavior must be tested on a NanoH2.
