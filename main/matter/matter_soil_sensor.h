#pragma once

#include "random_soil_moisture_sensor.h"

#include <esp_err.h>
#include <esp_matter.h>
#include <sdkconfig.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdint.h>

class MatterSoilSensor {
public:
    esp_err_t create_endpoint(esp_matter::node_t *node, SoilMoistureSensorProvider *provider);
    esp_err_t start(SoilMoistureSensorProvider *provider);
    uint16_t endpoint_id() const { return endpoint_id_; }

private:
#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
    static void task_entry(void *arg);
    void sample_loop();
    void update_soil_moisture(uint8_t percent);
    void update_soil_moisture_null();
#endif

    SoilMoistureSensorProvider *provider_ = nullptr;
    TaskHandle_t task_ = nullptr;
    uint16_t endpoint_id_ = 0;
    bool last_value_valid_ = false;
    uint8_t last_value_ = 0;
};
