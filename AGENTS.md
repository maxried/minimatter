# Coding Agent Guide for minimatter

This file describes how coding agents should work in this repository. Treat it as project-specific operating context for automated changes.

## Project Purpose

`minimatter` is a small, inspectable Matter-over-Thread firmware for the M5Stack NanoH2 / ESP32-H2. It is intended to become a solid base for real sensors and, where appropriate, actuators without turning into a grab bag of experimental Matter examples.

Current core behavior:

- ESP32-H2 target.
- ESP-IDF 5.5.x.
- ESP-Matter `release/v1.5`.
- Matter-over-Thread with BLE rendezvous.
- Root Node power-source information for USB DC supply.
- Standard Soil Sensor endpoint, currently backed by a demo provider.
- Generic Switch endpoint backed by the NanoH2 user button.
- Manufacturer-specific diagnostics endpoint for internal ESP32-H2 die temperature.
- RGB LED feedback for Identify and Factory Reset.

## General Rules

- Read the existing code and local ESP-Matter APIs before changing behavior. Do not invent Matter, CHIP, or ESP-Matter APIs.
- Do not switch branches, update submodules, or change ESP-IDF versions unless explicitly requested.
- Do not run flash, erase, or monitor commands unless explicitly requested.
- Build verification is expected for structural or Matter data-model changes.
- Do not hide warnings with custom log filters. Explain their cause instead.
- Do not add secrets, fabric keys, production credentials, private network data, or machine-local paths to logs, docs, or sample code.

Use the caller's configured ESP-IDF and ESP-Matter environment. A typical build flow is:

```sh
. "$IDF_PATH/export.sh"
export ESP_MATTER_PATH=/path/to/esp-matter
. "$ESP_MATTER_PATH/export.sh"
idf.py build
```

If `IDF_PATH` or `ESP_MATTER_PATH` is not configured, inspect the local environment and ask only when the path cannot be discovered safely.

## Source Layout

- `main/app_main.cpp`: Startup orchestration only. Do not grow hardware drivers or data-model details here.
- `main/system`: Board and system integration, NanoH2 GPIOs, button input, RGB LED, commissioning status, OpenThread config, ESP32-H2 internal temperature provider, shared low-level hardware helpers.
- `main/matter`: Matter data model and thin adapters around ESP-Matter/CHIP APIs.
- `main/sensors`: Replaceable application sensor providers. Concrete sensor implementations belong here.
- `main/actuators`: Optional future home for concrete actuator providers if the project gains actuators beyond the current button and LED system behavior.

Keep these boundaries intact. If `app_main.cpp` needs more than object construction, initialization, and wiring, the change probably belongs in a smaller module.

## Matter Data-Model Rules

- Model each capability with the most specific standard Matter device type and cluster available in the local ESP-Matter checkout.
- Prefer standard clusters over manufacturer-specific clusters. Use a manufacturer-specific cluster only when the value is genuinely device-internal, diagnostic, experimental, or not representable by a standard Matter model.
- Do not expose a value as a semantically wrong standard type just because a controller UI renders it nicely.
- Adding multiple sensors or actuators is allowed. Each new capability should have its own provider module and its own thin Matter adapter unless it naturally belongs to an existing endpoint.
- A new endpoint is appropriate when Matter represents the capability as a distinct device instance, for example an illuminance sensor, humidity sensor, contact sensor, switch, or actuator.
- A cluster on an existing endpoint is appropriate when Matter defines the data as part of that endpoint's function or node-level state, for example Root Node power-source information.
- Do not create fake physical device instances. If the hardware is not itself a power source, bridge, battery, or actuator, do not model it as one.
- Keep endpoint composition close to real-world Matter devices. When in doubt, inspect local ESP-Matter examples and compare with real commissioned devices before implementing.
- Soil moisture must use the standard Soil Sensor device type and `SoilMeasurement`; do not replace it with a manufacturer cluster.
- An illuminance sensor should use the standard illuminance sensor model and `IlluminanceMeasurement` if the local ESP-Matter checkout supports it.
- The ESP32-H2 internal temperature is not room temperature. Keep it manufacturer-specific and numeric.
- USB supply is not a separate physical Power Source device instance. Describe it on endpoint 0 with `PowerSourceConfiguration` and `PowerSource`.
- Do not add battery attributes unless the hardware actually has and monitors a battery.
- Do not claim USB voltage, current, or power values unless the hardware measures them.
- A button release after a Factory Reset hold must not emit a delayed `ShortRelease`.
- GPIO 4, the NanoH2 blue LED, must remain untouched.

## Adding Sensors or Actuators

Use a two-layer shape:

- A provider in `main/sensors` or `main/actuators` owns the concrete hardware behavior.
- A Matter adapter in `main/matter` owns endpoint/cluster creation, Matter attribute updates, commands, events, and reporting.

Recommended flow:

1. Identify the physical capability and its real units.
2. Check the local ESP-Matter APIs, generated cluster IDs, and examples for the matching standard Matter device type and cluster.
3. Decide whether this is a new endpoint or an additional cluster on an existing endpoint.
4. Create a small provider interface if no existing interface fits.
5. Implement one concrete provider for the hardware.
6. Implement a thin Matter adapter that depends on the provider interface, not directly on GPIO/I2C/SPI/ADC details.
7. Wire the provider and adapter in `app_main.cpp`.
8. Document the endpoint, device type, clusters, units, calibration, and known limitations.
9. Build.

Ask the user before implementing when any of these are unclear:

- Whether the new capability should replace an existing demo capability or be added alongside it.
- Which physical sensor or actuator chip/module is installed.
- Which pins, bus, address, power-enable line, or interrupt line are used.
- Calibration constants or expected physical units.
- Whether a controller-facing standard device type is desired when several valid Matter representations exist.

## Implementing a Real Soil-Moisture Sensor

The soil-moisture demo sensor lives in `main/sensors/random_soil_moisture_sensor.*` and implements `SoilMoistureSensorProvider` from `main/sensors/sensor_provider.h`.

A real sensor should implement the same provider interface:

```cpp
class MySoilMoistureSensor final : public SoilMoistureSensorProvider {
public:
    esp_err_t init() override;
    int read_percent() override;
    const char *name() const override;
    int min_percent() const override;
    int max_percent() const override;
};
```

Recommended replacement flow for replacing the soil demo provider:

1. Add new files under `main/sensors/`, for example `my_soil_moisture_sensor.h/.cpp`.
2. Keep hardware access inside that provider or a small helper next to it. ADC, I2C, SPI, or GPIO details do not belong in `app_main.cpp` or `main/matter`.
3. `init()` should initialize and validate the sensor hardware. It must not write Matter attributes directly.
4. `read_percent()` must return an integer in the range `0..100`.
5. Do not disguise invalid measurements as plausible values. Prefer holding the last valid value with clear logging; add explicit Matter fault modeling later if needed.
6. Make calibration explicit. Raw ranges, dry/wet thresholds, inversion, and filtering should be visible in the sensor module and documented.
7. Do not perform long blocking measurements from Matter callbacks. If sampling is slow, perform it from a timer/task in the sensor module and let `read_percent()` return the latest completed value.

Then remove the demo sensor:

1. Replace the include in `main/app_main.cpp`:

```cpp
#include "random_soil_moisture_sensor.h"
```

with:

```cpp
#include "my_soil_moisture_sensor.h"
```

2. Replace the static provider instance:

```cpp
static RandomSoilMoistureSensor s_soil_provider;
```

with:

```cpp
static MySoilMoistureSensor s_soil_provider;
```

3. Delete `random_soil_moisture_sensor.cpp/.h` once no code references them.
4. Update the README: remove random/demo wording and document the real sensor hardware, measurement principle, pins/bus, and calibration.
5. Run a build.

`main/CMakeLists.txt` uses `SRC_DIRS` for `main/sensors`, so new `.cpp` files in that directory usually do not need to be listed manually.

## Sensor and Actuator Quality

A concrete sensor implementation should document at least:

- Measurement principle and bus/pins.
- Raw value range.
- Mapping to percent.
- Meaning of `0%` and `100%`.
- Outlier handling.
- Initial value after boot.
- Behavior when the sensor is missing or persistently failing.

A concrete actuator implementation should document at least:

- Physical output type and pins/bus.
- Safe boot state.
- Allowed command range.
- Failure handling.
- Whether state is measured, inferred, or only commanded.
- Behavior during commissioning, Identify, factory reset, and reboot.

If calibration data must be stored in NVS, design a small dedicated storage module first. Do not scatter ad-hoc NVS keys across sensor and Matter code.

## Completion Criteria for Agent Changes

Before finishing, report:

- Files changed.
- Matter endpoints or clusters affected.
- Whether `idf.py build` passed.
- Remaining limitations, especially around hardware validation, sensor behavior, and controller presentation.
