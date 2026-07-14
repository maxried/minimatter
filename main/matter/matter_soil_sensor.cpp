#include "matter_soil_sensor.h"

#include <esp_check.h>
#include <esp_log.h>
#include <sdkconfig.h>

static const char *TAG = "soil_matter";

esp_err_t MatterSoilSensor::create_endpoint(esp_matter::node_t *node, SoilMoistureSensorProvider *provider)
{
    ESP_RETURN_ON_FALSE(node != nullptr, ESP_ERR_INVALID_ARG, TAG, "Matter node is null");
    ESP_RETURN_ON_FALSE(provider != nullptr, ESP_ERR_INVALID_ARG, TAG, "Soil provider is null");
    provider_ = provider;

#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
    ESP_LOGW(TAG, "Demo soil moisture endpoint requested, but endpoint creation is intentionally disabled until the "
                  "Matter SoilMeasurement server is wired with its required MeasurementAccuracyStruct");
#else
    ESP_LOGI(TAG, "Demo soil moisture endpoint disabled by CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR");
#endif
    return ESP_OK;
}

esp_err_t MatterSoilSensor::start(SoilMoistureSensorProvider *provider)
{
    ESP_RETURN_ON_FALSE(provider != nullptr, ESP_ERR_INVALID_ARG, TAG, "Soil provider is null");
    provider_ = provider;

#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
    ESP_LOGW(TAG, "Demo soil sampler not started because no SoilMeasurement endpoint is active");
#endif
    return ESP_OK;
}
