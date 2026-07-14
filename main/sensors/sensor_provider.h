#pragma once

#include <esp_err.h>
#include <stdint.h>

struct EnvSensorSnapshot {
    bool has_temperature = false;
    bool has_humidity = false;
    bool has_pressure = false;
    int16_t temperature_centi_celsius = 0;
    uint16_t humidity_centi_percent = 0;
    int32_t pressure_pascal = 0;
};

class EnvSensorProvider {
public:
    virtual ~EnvSensorProvider() = default;
    virtual esp_err_t init() = 0;
    virtual const char *name() const = 0;
    virtual bool has_temperature_sensor() const = 0;
    virtual bool has_humidity_sensor() const = 0;
    virtual bool has_pressure_sensor() const = 0;
    virtual esp_err_t read_snapshot(EnvSensorSnapshot *out_snapshot) = 0;
};
