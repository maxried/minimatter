#include "random_soil_moisture_sensor.h"

#include <esp_check.h>
#include <esp_log.h>
#include <esp_random.h>

static const char *TAG = "soil_rand";

esp_err_t RandomSoilMoistureSensor::init()
{
#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
    ESP_LOGW(TAG, "Demo random soil moisture sensor enabled; values are synthetic and not hardware-backed");
#else
    ESP_LOGI(TAG, "Demo random soil moisture sensor disabled");
#endif
    return ESP_OK;
}

const char *RandomSoilMoistureSensor::name() const
{
    return "Demo random soil moisture sensor";
}

esp_err_t RandomSoilMoistureSensor::read_percent(uint8_t *out_percent)
{
    ESP_RETURN_ON_FALSE(out_percent != nullptr, ESP_ERR_INVALID_ARG, TAG, "Soil moisture output is null");
    *out_percent = static_cast<uint8_t>(esp_random() % 101);
    return ESP_OK;
}
