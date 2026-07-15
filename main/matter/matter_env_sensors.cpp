#include "matter_env_sensors.h"

#include <cmath>
#include <inttypes.h>

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app/reporting/reporting.h>
#include <esp_check.h>
#include <esp_log.h>
#include <esp_matter_attribute.h>
#include <esp_matter_attribute_utils.h>
#include <esp_matter_core.h>
#include <esp_matter_endpoint.h>
#include <esp_matter_feature.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lib/support/CodeUtils.h>
#include <platform/CHIPDeviceLayer.h>

using namespace esp_matter;
using namespace esp_matter::cluster;
using namespace chip::app::Clusters;

static const char *TAG = "env_matter";
static constexpr uint32_t kSampleIntervalMs = 10000;
static constexpr uint32_t kInitialSampleDelayMs = 500;
// Re-publish unchanged sensor values periodically so controllers get a guaranteed liveness signal.
// Keep this conservative for SHT30/QMP6988; a future faster-changing sensor may need a shorter heartbeat.
static constexpr int64_t kSensorHeartbeatIntervalMs = 5 * 60 * 1000;
static constexpr uint32_t kEnvTaskStackWords = 4096;
static constexpr UBaseType_t kEnvTaskPriority = 5;

static constexpr int16_t kTemperatureMinCentiCelsius = -4000;
static constexpr int16_t kTemperatureMaxCentiCelsius = 12500;
static constexpr uint16_t kTemperatureToleranceCentiCelsius = 30;  // SHT30 typical accuracy: +/- 0.3 C.
static constexpr uint16_t kHumidityMinCentiPercent = 0;
static constexpr uint16_t kHumidityMaxCentiPercent = 10000;
static constexpr uint16_t kHumidityToleranceCentiPercent = 300;    // SHT30 typical accuracy: +/- 3 %RH.
static constexpr int16_t kPressureMinMeasuredValue = 300;  // Matter MeasuredValue = 10 * pressure[kPa].
static constexpr int16_t kPressureMaxMeasuredValue = 1100;
static constexpr int16_t kPressureMinScaledValue = 3000;   // Scale -1: ScaledValue = pressure[Pa] / 10.
static constexpr int16_t kPressureMaxScaledValue = 11000;
static constexpr uint16_t kPressureTolerance = 1;          // 0.1 kPa = 100 Pa.
static constexpr uint16_t kPressureScaledTolerance = 10;   // Scale -1: 10 * 10 Pa = 100 Pa.
static constexpr int8_t kPressureScale = -1;

static int16_t clamp_int16(int32_t value)
{
    if (value > INT16_MAX) {
        return INT16_MAX;
    }
    if (value < INT16_MIN) {
        return INT16_MIN;
    }
    return static_cast<int16_t>(value);
}

static int16_t pressure_measured_value_from_pascal(int32_t pascal)
{
    return clamp_int16(lroundf(static_cast<float>(pascal) / 100.0f));
}

static int16_t pressure_scaled_value_from_pascal(int32_t pascal)
{
    return clamp_int16(lroundf(static_cast<float>(pascal) / 10.0f));
}

static void force_attribute_report(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id)
{
    lock::ScopedChipStackLock lock(portMAX_DELAY);
    MatterReportingAttributeChangeCallback(endpoint_id, cluster_id, attribute_id);
}

esp_err_t MatterEnvSensors::create_endpoints(node_t *node, EnvSensorProvider *provider)
{
    VerifyOrReturnError(node != nullptr, ESP_ERR_INVALID_ARG);
    VerifyOrReturnError(provider != nullptr, ESP_ERR_INVALID_ARG);

    if (provider->has_temperature_sensor()) {
        endpoint::temperature_sensor::config_t config;
        config.temperature_measurement.measured_value = nullable<int16_t>();
        config.temperature_measurement.min_measured_value = nullable<int16_t>(kTemperatureMinCentiCelsius);
        config.temperature_measurement.max_measured_value = nullable<int16_t>(kTemperatureMaxCentiCelsius);
        endpoint_t *endpoint = endpoint::temperature_sensor::create(node, &config, ENDPOINT_FLAG_NONE, this);
        VerifyOrReturnError(endpoint != nullptr, ESP_FAIL);
        temperature_endpoint_id_ = endpoint::get_id(endpoint);
        cluster_t *temperature_cluster = cluster::get(endpoint, TemperatureMeasurement::Id);
        VerifyOrReturnError(temperature_cluster != nullptr, ESP_FAIL);
        VerifyOrReturnError(temperature_measurement::attribute::create_tolerance(
                                temperature_cluster, kTemperatureToleranceCentiCelsius) != nullptr,
                            ESP_FAIL);
        ESP_LOGI(TAG, "Temperature Sensor endpoint %u created: cluster 0x%04" PRIX32 ", tolerance=%u",
                 temperature_endpoint_id_, TemperatureMeasurement::Id,
                 static_cast<unsigned>(kTemperatureToleranceCentiCelsius));
    } else {
        ESP_LOGW(TAG, "Temperature Sensor endpoint not created because SHT30 is not detected");
    }

    if (provider->has_humidity_sensor()) {
        endpoint::humidity_sensor::config_t config;
        config.relative_humidity_measurement.measured_value = nullable<uint16_t>();
        config.relative_humidity_measurement.min_measured_value = nullable<uint16_t>(kHumidityMinCentiPercent);
        config.relative_humidity_measurement.max_measured_value = nullable<uint16_t>(kHumidityMaxCentiPercent);
        endpoint_t *endpoint = endpoint::humidity_sensor::create(node, &config, ENDPOINT_FLAG_NONE, this);
        VerifyOrReturnError(endpoint != nullptr, ESP_FAIL);
        humidity_endpoint_id_ = endpoint::get_id(endpoint);
        cluster_t *humidity_cluster = cluster::get(endpoint, RelativeHumidityMeasurement::Id);
        VerifyOrReturnError(humidity_cluster != nullptr, ESP_FAIL);
        VerifyOrReturnError(relative_humidity_measurement::attribute::create_tolerance(
                                humidity_cluster, nullable<uint16_t>(kHumidityToleranceCentiPercent)) != nullptr,
                            ESP_FAIL);
        ESP_LOGI(TAG, "Humidity Sensor endpoint %u created: cluster 0x%04" PRIX32 ", tolerance=%u",
                 humidity_endpoint_id_, RelativeHumidityMeasurement::Id,
                 static_cast<unsigned>(kHumidityToleranceCentiPercent));
    } else {
        ESP_LOGW(TAG, "Humidity Sensor endpoint not created because SHT30 is not detected");
    }

    if (provider->has_pressure_sensor()) {
        endpoint::pressure_sensor::config_t config;
        config.pressure_measurement.measured_value = nullable<int16_t>();
        config.pressure_measurement.min_measured_value = nullable<int16_t>(kPressureMinMeasuredValue);
        config.pressure_measurement.max_measured_value = nullable<int16_t>(kPressureMaxMeasuredValue);
        endpoint_t *endpoint = endpoint::pressure_sensor::create(node, &config, ENDPOINT_FLAG_NONE, this);
        VerifyOrReturnError(endpoint != nullptr, ESP_FAIL);
        pressure_endpoint_id_ = endpoint::get_id(endpoint);

        cluster_t *pressure_cluster = cluster::get(endpoint, PressureMeasurement::Id);
        VerifyOrReturnError(pressure_cluster != nullptr, ESP_FAIL);
        pressure_measurement::feature::extended::config_t feature_config;
        feature_config.scaled_value = nullable<int16_t>();
        feature_config.min_scaled_value = nullable<int16_t>(kPressureMinScaledValue);
        feature_config.max_scaled_value = nullable<int16_t>(kPressureMaxScaledValue);
        feature_config.scale = kPressureScale;
        ESP_RETURN_ON_ERROR(pressure_measurement::feature::extended::add(pressure_cluster, &feature_config), TAG,
                            "PressureMeasurement Extended feature creation failed");
        VerifyOrReturnError(pressure_measurement::attribute::create_tolerance(pressure_cluster, kPressureTolerance, 0,
                                                                              2048) != nullptr,
                            ESP_FAIL);
        VerifyOrReturnError(pressure_measurement::attribute::create_scaled_tolerance(
                                pressure_cluster, kPressureScaledTolerance, 0, 2048) != nullptr,
                            ESP_FAIL);

        ESP_LOGI(TAG,
                 "Pressure Sensor endpoint %u created: cluster 0x%04" PRIX32
                 ", Extended feature enabled with scale %d, tolerance=%u, scaled_tolerance=%u",
                 pressure_endpoint_id_, PressureMeasurement::Id, static_cast<int>(kPressureScale),
                 static_cast<unsigned>(kPressureTolerance), static_cast<unsigned>(kPressureScaledTolerance));
    } else {
        ESP_LOGW(TAG, "Pressure Sensor endpoint not created because QMP6988 is not detected");
    }

    return ESP_OK;
}

esp_err_t MatterEnvSensors::start(EnvSensorProvider *provider)
{
    VerifyOrReturnError(provider != nullptr, ESP_ERR_INVALID_ARG);
    provider_ = provider;

    if (!provider_->has_temperature_sensor() && !provider_->has_humidity_sensor() && !provider_->has_pressure_sensor()) {
        ESP_LOGW(TAG, "ENV-III sampler not started because no supported chip was detected");
        return ESP_OK;
    }

    BaseType_t result = xTaskCreate(&MatterEnvSensors::task_entry, "env_sample", kEnvTaskStackWords, this,
                                    kEnvTaskPriority, &task_);
    ESP_RETURN_ON_FALSE(result == pdPASS, ESP_ERR_NO_MEM, TAG, "ENV sampler task create failed");
    return ESP_OK;
}

void MatterEnvSensors::task_entry(void *arg)
{
    static_cast<MatterEnvSensors *>(arg)->sample_loop();
}

void MatterEnvSensors::sample_loop()
{
    vTaskDelay(pdMS_TO_TICKS(kInitialSampleDelayMs));

    while (true) {
        EnvSensorSnapshot snapshot;
        esp_err_t err = provider_->read_snapshot(&snapshot);
        if (err == ESP_OK) {
            publish_snapshot(snapshot);
        } else {
            ESP_LOGW(TAG, "ENV-III snapshot read failed: %s (%d)", esp_err_to_name(err), err);
        }
        vTaskDelay(pdMS_TO_TICKS(kSampleIntervalMs));
    }
}

void MatterEnvSensors::publish_snapshot(const EnvSensorSnapshot &snapshot)
{
    int64_t now_ms = esp_timer_get_time() / 1000;

    if (temperature_endpoint_id_ != 0) {
        bool heartbeat_due = (last_temperature_publish_ms_ == 0) ||
                             ((now_ms - last_temperature_publish_ms_) >= kSensorHeartbeatIntervalMs);
        if (snapshot.has_temperature) {
            if (!last_temperature_valid_ || snapshot.temperature_centi_celsius != last_temperature_ || heartbeat_due) {
                last_temperature_valid_ = true;
                last_temperature_ = snapshot.temperature_centi_celsius;
                last_temperature_publish_ms_ = now_ms;
                update_temperature(snapshot.temperature_centi_celsius, heartbeat_due);
            }
        } else if (last_temperature_valid_ || heartbeat_due) {
            last_temperature_valid_ = false;
            last_temperature_publish_ms_ = now_ms;
            update_temperature_null(heartbeat_due);
        }
    }

    if (humidity_endpoint_id_ != 0) {
        bool heartbeat_due = (last_humidity_publish_ms_ == 0) ||
                             ((now_ms - last_humidity_publish_ms_) >= kSensorHeartbeatIntervalMs);
        if (snapshot.has_humidity) {
            if (!last_humidity_valid_ || snapshot.humidity_centi_percent != last_humidity_ || heartbeat_due) {
                last_humidity_valid_ = true;
                last_humidity_ = snapshot.humidity_centi_percent;
                last_humidity_publish_ms_ = now_ms;
                update_humidity(snapshot.humidity_centi_percent, heartbeat_due);
            }
        } else if (last_humidity_valid_ || heartbeat_due) {
            last_humidity_valid_ = false;
            last_humidity_publish_ms_ = now_ms;
            update_humidity_null(heartbeat_due);
        }
    }

    if (pressure_endpoint_id_ != 0) {
        bool heartbeat_due = (last_pressure_publish_ms_ == 0) ||
                             ((now_ms - last_pressure_publish_ms_) >= kSensorHeartbeatIntervalMs);
        if (snapshot.has_pressure) {
            int16_t measured_value = pressure_measured_value_from_pascal(snapshot.pressure_pascal);
            int16_t scaled_value = pressure_scaled_value_from_pascal(snapshot.pressure_pascal);
            if (!last_pressure_valid_ || measured_value != last_pressure_measured_value_ ||
                scaled_value != last_pressure_scaled_value_ || heartbeat_due) {
                last_pressure_valid_ = true;
                last_pressure_measured_value_ = measured_value;
                last_pressure_scaled_value_ = scaled_value;
                last_pressure_publish_ms_ = now_ms;
                update_pressure(snapshot.pressure_pascal, heartbeat_due);
            }
        } else if (last_pressure_valid_ || heartbeat_due) {
            last_pressure_valid_ = false;
            last_pressure_publish_ms_ = now_ms;
            update_pressure_null(heartbeat_due);
        }
    }
}

void MatterEnvSensors::update_temperature(int16_t centi_celsius, bool force_report)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, centi_celsius, force_report]() {
        esp_matter_attr_val_t value = esp_matter_nullable_int16(nullable<int16_t>(centi_celsius));
        esp_err_t err = attribute::update(temperature_endpoint_id_, TemperatureMeasurement::Id,
                                          TemperatureMeasurement::Attributes::MeasuredValue::Id, &value);
        if (err == ESP_OK) {
            if (force_report) {
                force_attribute_report(temperature_endpoint_id_, TemperatureMeasurement::Id,
                                       TemperatureMeasurement::Attributes::MeasuredValue::Id);
            }
            ESP_LOGI(TAG, "TemperatureMeasurement updated to %.2f C on endpoint %u",
                     static_cast<double>(centi_celsius) / 100.0, temperature_endpoint_id_);
        } else {
            ESP_LOGE(TAG, "TemperatureMeasurement update failed: %s (%d)", esp_err_to_name(err), err);
        }
    });
}

void MatterEnvSensors::update_temperature_null(bool force_report)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, force_report]() {
        esp_matter_attr_val_t value = esp_matter_nullable_int16(nullable<int16_t>());
        esp_err_t err = attribute::update(temperature_endpoint_id_, TemperatureMeasurement::Id,
                                          TemperatureMeasurement::Attributes::MeasuredValue::Id, &value);
        if (err == ESP_OK) {
            if (force_report) {
                force_attribute_report(temperature_endpoint_id_, TemperatureMeasurement::Id,
                                       TemperatureMeasurement::Attributes::MeasuredValue::Id);
            }
            ESP_LOGW(TAG, "TemperatureMeasurement set to null on endpoint %u", temperature_endpoint_id_);
        } else {
            ESP_LOGE(TAG, "TemperatureMeasurement null update failed: %s (%d)", esp_err_to_name(err), err);
        }
    });
}

void MatterEnvSensors::update_humidity(uint16_t centi_percent, bool force_report)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, centi_percent, force_report]() {
        esp_matter_attr_val_t value = esp_matter_nullable_uint16(nullable<uint16_t>(centi_percent));
        esp_err_t err = attribute::update(humidity_endpoint_id_, RelativeHumidityMeasurement::Id,
                                          RelativeHumidityMeasurement::Attributes::MeasuredValue::Id, &value);
        if (err == ESP_OK) {
            if (force_report) {
                force_attribute_report(humidity_endpoint_id_, RelativeHumidityMeasurement::Id,
                                       RelativeHumidityMeasurement::Attributes::MeasuredValue::Id);
            }
            ESP_LOGI(TAG, "RelativeHumidityMeasurement updated to %.2f %% on endpoint %u",
                     static_cast<double>(centi_percent) / 100.0, humidity_endpoint_id_);
        } else {
            ESP_LOGE(TAG, "RelativeHumidityMeasurement update failed: %s (%d)", esp_err_to_name(err), err);
        }
    });
}

void MatterEnvSensors::update_humidity_null(bool force_report)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, force_report]() {
        esp_matter_attr_val_t value = esp_matter_nullable_uint16(nullable<uint16_t>());
        esp_err_t err = attribute::update(humidity_endpoint_id_, RelativeHumidityMeasurement::Id,
                                          RelativeHumidityMeasurement::Attributes::MeasuredValue::Id, &value);
        if (err == ESP_OK) {
            if (force_report) {
                force_attribute_report(humidity_endpoint_id_, RelativeHumidityMeasurement::Id,
                                       RelativeHumidityMeasurement::Attributes::MeasuredValue::Id);
            }
            ESP_LOGW(TAG, "RelativeHumidityMeasurement set to null on endpoint %u", humidity_endpoint_id_);
        } else {
            ESP_LOGE(TAG, "RelativeHumidityMeasurement null update failed: %s (%d)", esp_err_to_name(err), err);
        }
    });
}

void MatterEnvSensors::update_pressure(int32_t pascal, bool force_report)
{
    int16_t measured_value = pressure_measured_value_from_pascal(pascal);
    int16_t scaled_value = pressure_scaled_value_from_pascal(pascal);

    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, pascal, measured_value, scaled_value, force_report]() {
        esp_matter_attr_val_t measured = esp_matter_nullable_int16(nullable<int16_t>(measured_value));
        esp_err_t err = attribute::update(pressure_endpoint_id_, PressureMeasurement::Id,
                                          PressureMeasurement::Attributes::MeasuredValue::Id, &measured);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "PressureMeasurement MeasuredValue update failed: %s (%d)", esp_err_to_name(err), err);
            return;
        }

        esp_matter_attr_val_t scaled = esp_matter_nullable_int16(nullable<int16_t>(scaled_value));
        err = attribute::update(pressure_endpoint_id_, PressureMeasurement::Id,
                                PressureMeasurement::Attributes::ScaledValue::Id, &scaled);
        if (err == ESP_OK) {
            if (force_report) {
                force_attribute_report(pressure_endpoint_id_, PressureMeasurement::Id,
                                       PressureMeasurement::Attributes::MeasuredValue::Id);
                force_attribute_report(pressure_endpoint_id_, PressureMeasurement::Id,
                                       PressureMeasurement::Attributes::ScaledValue::Id);
            }
            ESP_LOGI(TAG, "PressureMeasurement updated to %" PRId32
                          " Pa (MeasuredValue=%d, ScaledValue=%d, Scale=%d) on endpoint %u",
                     pascal, measured_value, scaled_value, static_cast<int>(kPressureScale), pressure_endpoint_id_);
        } else {
            ESP_LOGE(TAG, "PressureMeasurement ScaledValue update failed: %s (%d)", esp_err_to_name(err), err);
        }
    });
}

void MatterEnvSensors::update_pressure_null(bool force_report)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, force_report]() {
        esp_matter_attr_val_t measured = esp_matter_nullable_int16(nullable<int16_t>());
        esp_err_t err = attribute::update(pressure_endpoint_id_, PressureMeasurement::Id,
                                          PressureMeasurement::Attributes::MeasuredValue::Id, &measured);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "PressureMeasurement MeasuredValue null update failed: %s (%d)", esp_err_to_name(err), err);
            return;
        }

        esp_matter_attr_val_t scaled = esp_matter_nullable_int16(nullable<int16_t>());
        err = attribute::update(pressure_endpoint_id_, PressureMeasurement::Id,
                                PressureMeasurement::Attributes::ScaledValue::Id, &scaled);
        if (err == ESP_OK) {
            if (force_report) {
                force_attribute_report(pressure_endpoint_id_, PressureMeasurement::Id,
                                       PressureMeasurement::Attributes::MeasuredValue::Id);
                force_attribute_report(pressure_endpoint_id_, PressureMeasurement::Id,
                                       PressureMeasurement::Attributes::ScaledValue::Id);
            }
            ESP_LOGW(TAG, "PressureMeasurement set to null on endpoint %u", pressure_endpoint_id_);
        } else {
            ESP_LOGE(TAG, "PressureMeasurement ScaledValue null update failed: %s (%d)", esp_err_to_name(err), err);
        }
    });
}
