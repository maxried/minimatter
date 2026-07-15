#pragma once

#include "sensor_provider.h"

#include <esp_err.h>
#include <esp_matter.h>
#include <esp_timer.h>
#include <stdint.h>

class MatterEnvSensors {
public:
    esp_err_t create_endpoints(esp_matter::node_t *node, EnvSensorProvider *provider);
    esp_err_t start(EnvSensorProvider *provider);

    uint16_t temperature_endpoint_id() const { return temperature_endpoint_id_; }
    uint16_t humidity_endpoint_id() const { return humidity_endpoint_id_; }
    uint16_t pressure_endpoint_id() const { return pressure_endpoint_id_; }

private:
    static void task_entry(void *arg);
    void sample_loop();
    void publish_snapshot(const EnvSensorSnapshot &snapshot);
    void update_temperature(int16_t centi_celsius, bool force_report);
    void update_temperature_null(bool force_report);
    void update_humidity(uint16_t centi_percent, bool force_report);
    void update_humidity_null(bool force_report);
    void update_pressure(int32_t pascal, bool force_report);
    void update_pressure_null(bool force_report);

    EnvSensorProvider *provider_ = nullptr;
    TaskHandle_t task_ = nullptr;
    uint16_t temperature_endpoint_id_ = 0;
    uint16_t humidity_endpoint_id_ = 0;
    uint16_t pressure_endpoint_id_ = 0;
    bool last_temperature_valid_ = false;
    bool last_humidity_valid_ = false;
    bool last_pressure_valid_ = false;
    int16_t last_temperature_ = 0;
    uint16_t last_humidity_ = 0;
    int16_t last_pressure_measured_value_ = 0;
    int16_t last_pressure_scaled_value_ = 0;
    int64_t last_temperature_publish_ms_ = 0;
    int64_t last_humidity_publish_ms_ = 0;
    int64_t last_pressure_publish_ms_ = 0;
};
