#include "matter_soil_sensor.h"

#include <app-common/zap-generated/ids/Clusters.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <clusters/shared/Enums.h>
#include <clusters/shared/Structs.h>
#include <data_model_provider/esp_matter_data_model_provider.h>
#include <esp_check.h>
#include <esp_log.h>
#include <lib/core/DataModelTypes.h>
#include <lib/support/CodeUtils.h>
#include <platform/CHIPDeviceLayer.h>

using namespace esp_matter;
using namespace esp_matter::cluster;
using namespace chip::app::Clusters;

static const char *TAG = "soil_matter";
static constexpr uint32_t kSoilSensorDeviceTypeId = 0x0045;
static constexpr uint8_t kSoilSensorDeviceTypeVersion = 1;
static const Globals::Structs::MeasurementAccuracyRangeStruct::Type kAccuracyRanges[] = {
    { .rangeMin = 0, .rangeMax = 100, .percentMax = chip::MakeOptional(static_cast<chip::Percent100ths>(10)) }
};

static const SoilMeasurement::Attributes::SoilMoistureMeasurementLimits::TypeInfo::Type kMeasurementLimits = {
    .measurementType = Globals::MeasurementTypeEnum::kSoilMoisture,
    .measured = true,
    .minMeasuredValue = 0,
    .maxMeasuredValue = 100,
    .accuracyRanges = chip::app::DataModel::List<const Globals::Structs::MeasurementAccuracyRangeStruct::Type>(
        kAccuracyRanges)
};

esp_err_t MatterSoilSensor::create_endpoint(node_t *node)
{
    endpoint_t *endpoint = endpoint::create(node, ENDPOINT_FLAG_NONE, this);
    VerifyOrReturnError(endpoint != nullptr, ESP_FAIL);
    endpoint_id_ = endpoint::get_id(endpoint);

    endpoint::add_device_type(endpoint, kSoilSensorDeviceTypeId, kSoilSensorDeviceTypeVersion);

    descriptor::config_t descriptor_config;
    descriptor::create(endpoint, &descriptor_config, CLUSTER_FLAG_SERVER);

    identify::config_t identify_config;
    identify::create(endpoint, &identify_config, CLUSTER_FLAG_SERVER);

    cluster_t *soil = cluster::create(endpoint, SoilMeasurement::Id, CLUSTER_FLAG_SERVER);
    VerifyOrReturnError(soil != nullptr, ESP_FAIL);
    ESP_RETURN_ON_ERROR(register_server_cluster(), TAG, "Soil server cluster registration failed");

    ESP_LOGI(TAG, "Soil Sensor endpoint %u created: device type 0x%04" PRIX32 ", cluster 0x%04" PRIX32,
             endpoint_id_, kSoilSensorDeviceTypeId, SoilMeasurement::Id);
    return ESP_OK;
}

esp_err_t MatterSoilSensor::register_server_cluster()
{
    if (soil_server_.IsConstructed()) {
        return ESP_OK;
    }

    soil_server_.Create(endpoint_id_, kMeasurementLimits);
    CHIP_ERROR err = esp_matter::data_model::provider::get_instance().registry().Register(soil_server_.Registration());
    if (err != CHIP_NO_ERROR) {
        ESP_LOGE(TAG, "Failed to register SoilMeasurement server cluster: %" CHIP_ERROR_FORMAT, err.Format());
        soil_server_.Destroy();
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t MatterSoilSensor::start(SoilMoistureSensorProvider *provider)
{
    VerifyOrReturnError(provider != nullptr, ESP_ERR_INVALID_ARG);
    provider_ = provider;
    esp_timer_create_args_t args = {};
    args.callback = &MatterSoilSensor::timer_cb;
    args.arg = this;
    args.name = "soil_sample";
    ESP_RETURN_ON_ERROR(esp_timer_create(&args, &timer_), TAG, "Soil timer create failed");
    ESP_RETURN_ON_ERROR(esp_timer_start_once(timer_, 500 * 1000), TAG, "Initial soil timer start failed");
    return ESP_OK;
}

void MatterSoilSensor::timer_cb(void *arg)
{
    static_cast<MatterSoilSensor *>(arg)->sample();
}

void MatterSoilSensor::sample()
{
    int value = provider_->read_percent();
    if (value < provider_->min_percent() || value > provider_->max_percent()) {
        ESP_LOGE(TAG, "Provider %s returned out-of-range value %d", provider_->name(), value);
    } else if (value != last_value_) {
        last_value_ = value;
        update_attribute(value);
    } else {
        ESP_LOGI(TAG, "Soil moisture unchanged at %d %%; attribute update skipped", value);
    }

    esp_err_t err = esp_timer_start_once(timer_, 10 * 1000 * 1000);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to restart soil timer: %s (%d)", esp_err_to_name(err), err);
    }
}

void MatterSoilSensor::update_attribute(int value)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, value]() {
        SoilMeasurement::Attributes::SoilMoistureMeasuredValue::TypeInfo::Type measured(
            static_cast<chip::Percent>(value));
        CHIP_ERROR err = soil_server_.Cluster().SetSoilMoistureMeasuredValue(measured);
        if (err == CHIP_NO_ERROR) {
            ESP_LOGI(TAG, "Soil moisture attribute updated to %d %% on endpoint %u", value, endpoint_id_);
        } else {
            ESP_LOGE(TAG, "Soil moisture attribute update failed: %" CHIP_ERROR_FORMAT, err.Format());
        }
    });
}
