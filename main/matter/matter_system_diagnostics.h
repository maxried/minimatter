#pragma once

#include "internal_temperature_sensor_provider.h"

#include <esp_err.h>
#include <esp_matter.h>
#include <esp_timer.h>

class MatterSystemDiagnostics {
public:
    esp_err_t create_endpoint(esp_matter::node_t *node);
    esp_err_t start(InternalTemperatureSensorProvider *temperature_provider);
    uint16_t endpoint_id() const { return endpoint_id_; }

private:
    static void timer_cb(void *arg);
    void sample();
    void update_temperature_attribute(int16_t centi_celsius);

    InternalTemperatureSensorProvider *temperature_provider_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    uint16_t endpoint_id_ = 0;
    int16_t last_temperature_ = INT16_MIN;
};
