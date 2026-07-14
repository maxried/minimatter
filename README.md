# minimatter

Matter-over-Thread example firmware for the M5Stack NanoH2. It exposes M5Stack ENV-III temperature, humidity, and pressure sensors as standard Matter endpoints, a Generic Switch endpoint backed by the NanoH2 user button, and Root Node power-source information for USB DC supply.

## Hardware

- Target: ESP32-H2 / M5Stack NanoH2
- Button: GPIO 9, active low
- Blue LED: GPIO 4, intentionally not controlled by this firmware
- RGB LED: WS2812, data GPIO 11, enable GPIO 10, one LED, GRB order
- Grove I2C: SDA GPIO 2, SCL GPIO 1
- ENV-III SHT30: I2C `0x44`, ambient temperature and relative humidity
- ENV-III QMP6988: I2C `0x70`, absolute air pressure

## Architecture

`app_main` only coordinates startup. Code is split by ownership:

- `main/system`: board definitions, NanoH2 button input, RGB LED, commissioning status, and OpenThread config.
- `main/matter`: Matter endpoint adapters and data-model glue, including ENV-III sensor endpoints.
- `main/sensors`: replaceable application sensor providers, currently the M5Stack ENV-III provider and a disabled random soil-moisture demo provider.

## Prerequisites

- ESP-IDF 5.5.4
- ESP-Matter `release/v1.5`
- `ESP_MATTER_PATH` set to the ESP-Matter checkout

## Build

```sh
. "$IDF_PATH/export.sh"
export ESP_MATTER_PATH=/path/to/esp-matter
. "$ESP_MATTER_PATH/export.sh"
idf.py set-target esp32h2
idf.py fullclean
idf.py build
```

## Development Commissioning Identity

- VID/PID: `0xFFF1` / `0x8001`
- Basic Information: vendor `minimatter`, product `M5NanoH2 ENV-III`
- Test passcode: `20202021`
- Test discriminator: `3840`
- Commissioning flow: Standard Flow, BLE rendezvous, Thread networking

## Matter Endpoints

- Endpoint 0: Root Node, Power Source Configuration, Power Source wired USB DC present
- Temperature Sensor endpoint when SHT30 is detected: Descriptor, Identify, Temperature Measurement
- Humidity Sensor endpoint when SHT30 is detected: Descriptor, Identify, Relative Humidity Measurement
- SHT30 tolerance attributes use typical datasheet accuracy: `30` for temperature (`0.30 C`) and `300` for humidity (`3.00 %RH`).
- Pressure Sensor endpoint when QMP6988 is detected: Descriptor, Identify, Pressure Measurement with Extended scaled value
  - `MeasuredValue` follows Matter: `10 * pressure[kPa]`; normal sea-level pressure is reported around `1013`.
  - Extended `ScaledValue` uses `Scale = -1`, so the reported value is `pressure[Pa] / 10`.
  - Range is QMP6988 `30..110 kPa`; tolerance is set to `100 Pa` from the selected QMP6988 standard oversampling mode.
- Generic Switch endpoint: Descriptor, Identify, Switch
- Demo Soil Sensor endpoint: disabled by default via `CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR=n`. The current demo provider is synthetic and must not be enabled for real hardware builds until the standard Soil Measurement endpoint is fully wired with its required measurement-limits struct.

The USB console logs the current commissioning state and prints a manual setup code only when the local stack state makes it usable.

## Known Limitations

- ENV-III hardware behavior is build-verified only until tested on a NanoH2 with the Grove unit attached.
- The QMP6988 compensation temperature is used only inside the pressure driver and is not exposed as a Matter temperature sensor.
- The ESP32-H2 die temperature is not exposed.
- USB input voltage/current are not reported because the NanoH2 board power path is not measured by this firmware.

## Sensor Drivers

- `esp-idf-lib/sht3x` `1.0.8`, BSD-3-Clause, for SHT30 temperature and humidity.
- `esp-idf-lib/qmp6988` `0.0.8`, BSD-3-Clause, for QMP6988 pressure compensation and pressure reads.
- `esp-idf-lib/i2cdev` `2.1.2`, MIT, pulled transitively for shared I2C access.
