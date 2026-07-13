#pragma once

#include <driver/temperature_sensor.h>
#include <esp_err.h>
#include <stdint.h>

class InternalTemperatureSensorProvider {
public:
    esp_err_t init();
    esp_err_t read_centi_celsius(int16_t *out_value);
    const char *name() const;

private:
    temperature_sensor_handle_t handle_ = nullptr;
};
