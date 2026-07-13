#include "internal_temperature_sensor_provider.h"

#include <esp_check.h>
#include <esp_log.h>
#include <math.h>

static const char *TAG = "internal_temp";

esp_err_t InternalTemperatureSensorProvider::init()
{
    if (handle_ != nullptr) {
        return ESP_OK;
    }

    temperature_sensor_config_t config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    ESP_RETURN_ON_ERROR(temperature_sensor_install(&config, &handle_), TAG, "Temperature sensor install failed");
    ESP_RETURN_ON_ERROR(temperature_sensor_enable(handle_), TAG, "Temperature sensor enable failed");
    ESP_LOGI(TAG, "Initialized internal temperature sensor provider");
    return ESP_OK;
}

esp_err_t InternalTemperatureSensorProvider::read_centi_celsius(int16_t *out_value)
{
    ESP_RETURN_ON_FALSE(out_value != nullptr, ESP_ERR_INVALID_ARG, TAG, "Temperature output is null");
    ESP_RETURN_ON_FALSE(handle_ != nullptr, ESP_ERR_INVALID_STATE, TAG, "Temperature sensor not initialized");

    float celsius = 0.0f;
    ESP_RETURN_ON_ERROR(temperature_sensor_get_celsius(handle_, &celsius), TAG, "Temperature read failed");
    *out_value = static_cast<int16_t>(lroundf(celsius * 100.0f));
    return ESP_OK;
}

const char *InternalTemperatureSensorProvider::name() const
{
    return "ESP32-H2 internal temperature sensor";
}
