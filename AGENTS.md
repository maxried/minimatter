# Coding Agent Guide for minimatter

This file describes how coding agents should work in this repository. Treat it as project-specific operating context for automated changes.

## Project Purpose

`minimatter` is a small, inspectable Matter-over-Thread firmware for the M5Stack NanoH2 / ESP32-H2. It is intended to become a solid base for real sensors and, where appropriate, actuators without turning into a grab bag of experimental Matter examples.

Current core behavior:

* ESP32-H2 target.
* ESP-IDF 5.5.x.
* ESP-Matter `release/v1.5`.
* Matter-over-Thread with BLE rendezvous.
* Root Node power-source information for USB DC supply.
* M5Stack ENV-III over Grove I2C.
* Standard Temperature Sensor, Humidity Sensor, and Pressure Sensor endpoints when the corresponding ENV-III chips are detected.
* Generic Switch endpoint backed by the NanoH2 user button.
* Disabled random soil-moisture demo provider for future Soil Measurement work.
* RGB LED feedback for Identify and Factory Reset.

## General Rules

* Read the existing code and local ESP-Matter APIs before changing behavior. Do not invent Matter, CHIP, or ESP-Matter APIs.
* Prefer existing, compatible drivers and components over implementing hardware protocols or sensor algorithms from scratch.
* Do not switch branches, update submodules, or change ESP-IDF versions unless explicitly requested.
* Do not run flash, erase, or monitor commands unless explicitly requested.
* Build verification is expected for structural or Matter data-model changes.
* Do not hide warnings with custom log filters. Explain their cause instead.
* Do not add secrets, fabric keys, production credentials, private network data, or machine-local paths to logs, docs, or sample code.

Use the caller's configured ESP-IDF and ESP-Matter environment. A typical build flow is:

```sh
. "$IDF_PATH/export.sh"
export ESP_MATTER_PATH=/path/to/esp-matter
. "$ESP_MATTER_PATH/export.sh"
idf.py build
```

If `IDF_PATH` or `ESP_MATTER_PATH` is not configured, inspect the local environment and ask only when the path cannot be discovered safely.

## Driver and Dependency Reuse

Before implementing a hardware driver or sensor protocol, check for a suitable implementation in this order:

1. Existing repository modules and shared hardware helpers.
2. ESP-IDF and the configured ESP-Matter checkout.
3. A vendor-maintained or established ESP-IDF component compatible with the configured ESP-IDF version, target, build system, and project license.

Reuse a suitable implementation rather than duplicating:

* Device register definitions and bus transactions.
* CRC calculations.
* Calibration-data decoding.
* Compensation formulas.
* Measurement sequencing and timing requirements.

A local driver implementation is appropriate only when no suitable compatible implementation exists, or when introducing the available dependency would be less maintainable than a small, well-scoped local implementation. In that case, document which alternatives were checked and why they were rejected.

When adding an external component:

* Keep the dependency limited to the required functionality.
* Pin its version or revision.
* Record its source and license.
* Do not download unpinned source code during the build.
* Do not introduce Arduino or another application framework solely to obtain a sensor driver.

Wrap reused drivers behind the project's provider interfaces. Matter adapters must not depend directly on third-party driver APIs.

## Source Layout

* `main/app_main.cpp`: Startup orchestration only. Do not grow hardware drivers or data-model details here.
* `main/system`: Board and system integration, NanoH2 GPIOs, button input, RGB LED, commissioning status, OpenThread config, shared low-level hardware helpers.
* `main/matter`: Matter data model and thin adapters around ESP-Matter/CHIP APIs.
* `main/sensors`: Replaceable application sensor providers. Concrete sensor implementations belong here.
* `main/actuators`: Optional future home for concrete actuator providers if the project gains actuators beyond the current button and LED system behavior.

Keep these boundaries intact. If `app_main.cpp` needs more than object construction, initialization, and wiring, the change probably belongs in a smaller module.

## Matter Data-Model Rules

* Model each capability with the most specific standard Matter device type and cluster available in the local ESP-Matter checkout.
* Prefer standard clusters over manufacturer-specific clusters. Use a manufacturer-specific cluster only when the value is genuinely device-internal, diagnostic, experimental, or not representable by a standard Matter model.
* Do not expose a value as a semantically wrong standard type just because a controller UI renders it nicely.
* Adding multiple sensors or actuators is allowed. Each new capability should have its own provider module and its own thin Matter adapter unless it naturally belongs to an existing endpoint.
* A new endpoint is appropriate when Matter represents the capability as a distinct device instance, for example an illuminance sensor, humidity sensor, contact sensor, switch, or actuator.
* A cluster on an existing endpoint is appropriate when Matter defines the data as part of that endpoint's function or node-level state, for example Root Node power-source information.
* Do not create fake physical device instances. If the hardware is not itself a power source, bridge, battery, or actuator, do not model it as one.
* Keep endpoint composition close to real-world Matter devices. When in doubt, inspect local ESP-Matter examples and compare with real commissioned devices before implementing.
* M5Stack ENV-III SHT30 ambient temperature must use the standard Temperature Sensor device type and `TemperatureMeasurement`.
* M5Stack ENV-III SHT30 relative humidity must use the standard Humidity Sensor device type and `RelativeHumidityMeasurement`.
* M5Stack ENV-III QMP6988 absolute pressure must use the standard Pressure Sensor device type and `PressureMeasurement`; enable the Extended pressure feature when available locally.
* The QMP6988 compensation temperature is internal to pressure compensation. Do not expose it as another Matter temperature sensor.
* An illuminance sensor should use the standard illuminance sensor model and `IlluminanceMeasurement` if the local ESP-Matter checkout supports it.
* The ESP32-H2 internal temperature is not room temperature and is currently not exposed.
* The random soil-moisture provider is a disabled demo. If a real soil sensor is implemented, replace it with a hardware-backed provider and use the standard `SoilMeasurement` cluster, including the required `SoilMoistureMeasurementLimits` accuracy struct.
* USB supply is not a separate physical Power Source device instance. Describe it on endpoint 0 with `PowerSourceConfiguration` and `PowerSource`.
* Do not add battery attributes unless the hardware actually has and monitors a battery.
* Do not claim USB voltage, current, or power values unless the hardware measures them.
* A button release after a Factory Reset hold must not emit a delayed `ShortRelease`.
* GPIO 4, the NanoH2 blue LED, must remain untouched.

## Adding Sensors or Actuators

Use a two-layer shape:

* A provider in `main/sensors` or `main/actuators` owns the concrete hardware behavior.
* A Matter adapter in `main/matter` owns endpoint/cluster creation, Matter attribute updates, commands, events, and reporting.

Recommended flow:

1. Identify the physical capability and its real units.
2. Check the local ESP-Matter APIs, generated cluster IDs, and examples for the matching standard Matter device type and cluster.
3. Search for an existing compatible hardware driver according to the Driver and Dependency Reuse rules.
4. Decide whether this is a new endpoint or an additional cluster on an existing endpoint.
5. Create a small provider interface if no existing interface fits.
6. Implement one concrete provider that wraps the selected driver or, only when justified, a small local hardware implementation.
7. Implement a thin Matter adapter that depends on the provider interface, not directly on GPIO, I2C, SPI, ADC, or third-party driver details.
8. Wire the provider and adapter in `app_main.cpp`.
9. Document the endpoint, device type, clusters, units, calibration, driver source, and known limitations.
10. Build.

Ask the user before implementing when any of these are unclear:

* Whether the new capability should replace an existing demo capability or be added alongside it.
* Which physical sensor or actuator chip/module is installed.
* Which pins, bus, address, power-enable line, or interrupt line are used.
* Calibration constants or expected physical units.
* Whether a controller-facing standard device type is desired when several valid Matter representations exist.

## ENV-III Sensor Provider

The current concrete application sensor is `EnvIIIProvider` in `main/sensors/env_iii_provider.*`. It implements `EnvSensorProvider` from `main/sensors/sensor_provider.h` and returns a single consistent snapshot:

```cpp
struct EnvSensorSnapshot {
    bool has_temperature;
    bool has_humidity;
    bool has_pressure;
    int16_t temperature_centi_celsius;
    uint16_t humidity_centi_percent;
    int32_t pressure_pascal;
};
```

ENV-III implementation rules:

1. Keep Grove I2C pins in `main/system/nanoh2_board.h`.
2. Use the existing `esp-idf-lib/sht3x`, `esp-idf-lib/qmp6988`, and `esp-idf-lib/i2cdev` components instead of copying sensor formulas into the app.
3. Probe the expected I2C addresses before creating controller-facing Matter endpoints.
4. Create the Temperature and Humidity endpoints only when SHT30 is detected.
5. Create the Pressure endpoint only when QMP6988 is detected.
6. Leave nullable measured Matter attributes null until the first valid measurement.
7. Do not expose the QMP6988 compensation temperature as a Matter value.
8. Do not perform blocking I2C measurements from Matter callbacks or ESP timer callbacks; use a task or provider-owned sampling context.

`main/CMakeLists.txt` uses `SRC_DIRS` for `main/sensors`, so new `.cpp` files in that directory usually do not need to be listed manually.

## Sensor and Actuator Quality

A concrete sensor implementation should document at least:

* Measurement principle and bus/pins.
* Raw value range.
* Mapping to percent.
* Meaning of `0%` and `100%`.
* Outlier handling.
* Initial value after boot.
* Behavior when the sensor is missing or persistently failing.

A concrete actuator implementation should document at least:

* Physical output type and pins/bus.
* Safe boot state.
* Allowed command range.
* Failure handling.
* Whether state is measured, inferred, or only commanded.
* Behavior during commissioning, Identify, factory reset, and reboot.

If calibration data must be stored in NVS, design a small dedicated storage module first. Do not scatter ad-hoc NVS keys across sensor and Matter code.

## Completion Criteria for Agent Changes

Before finishing, report:

* Files changed.
* Matter endpoints or clusters affected.
* Whether `idf.py build` passed.
* Remaining limitations, especially around hardware validation, sensor behavior, and controller presentation.
