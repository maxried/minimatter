#include "random_soil_moisture_sensor.h"

#include <esp_log.h>
#include <esp_random.h>

static const char *TAG = "soil_rand";

esp_err_t RandomSoilMoistureSensor::init()
{
    ESP_LOGI(TAG, "Initialized %s provider, range %d..%d %%", name(), min_percent(), max_percent());
    return ESP_OK;
}

int RandomSoilMoistureSensor::read_percent()
{
    int value = static_cast<int>(esp_random() % 101);
    ESP_LOGI(TAG, "Generated soil moisture value: %d %%", value);
    return value;
}

const char *RandomSoilMoistureSensor::name() const
{
    return "RandomSoilMoistureSensor";
}

int RandomSoilMoistureSensor::min_percent() const
{
    return 0;
}

int RandomSoilMoistureSensor::max_percent() const
{
    return 100;
}
