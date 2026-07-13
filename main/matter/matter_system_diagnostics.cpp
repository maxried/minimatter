#include "matter_system_diagnostics.h"

#include <esp_check.h>
#include <esp_log.h>
#include <esp_matter_attribute.h>
#include <esp_matter_attribute_utils.h>
#include <esp_matter_cluster.h>
#include <lib/support/CodeUtils.h>
#include <platform/CHIPDeviceLayer.h>

using namespace esp_matter;
using namespace esp_matter::cluster;

static const char *TAG = "sysdiag_matter";

static constexpr uint32_t kSystemDiagnosticsDeviceTypeId = 0xFFF10001;
static constexpr uint8_t kSystemDiagnosticsDeviceTypeVersion = 1;
static constexpr uint32_t kDiagnosticsClusterId = 0xFFF1FC01;
static constexpr uint32_t kInternalTemperatureCentiCelsiusAttributeId = 0x00000000;
static constexpr uint16_t kDiagnosticsClusterRevision = 1;

esp_err_t MatterSystemDiagnostics::create_endpoint(node_t *node)
{
    endpoint_t *endpoint = endpoint::create(node, ENDPOINT_FLAG_NONE, this);
    VerifyOrReturnError(endpoint != nullptr, ESP_FAIL);
    endpoint_id_ = endpoint::get_id(endpoint);

    endpoint::add_device_type(endpoint, kSystemDiagnosticsDeviceTypeId, kSystemDiagnosticsDeviceTypeVersion);

    descriptor::config_t descriptor_config;
    descriptor::create(endpoint, &descriptor_config, CLUSTER_FLAG_SERVER);

    cluster_t *cluster = cluster::create(endpoint, kDiagnosticsClusterId, CLUSTER_FLAG_SERVER);
    VerifyOrReturnError(cluster != nullptr, ESP_FAIL);

    global::attribute::create_feature_map(cluster, 0);
    global::attribute::create_cluster_revision(cluster, kDiagnosticsClusterRevision);
    esp_matter_attr_val_t initial = esp_matter_int16(0);
    attribute::create(cluster, kInternalTemperatureCentiCelsiusAttributeId, ATTRIBUTE_FLAG_NONE, initial);

    ESP_LOGI(TAG, "System Diagnostics endpoint %u created: device type 0x%08" PRIX32
                  ", cluster 0x%08" PRIX32 ", internal temperature attr 0x%08" PRIX32,
             endpoint_id_, kSystemDiagnosticsDeviceTypeId, kDiagnosticsClusterId,
             kInternalTemperatureCentiCelsiusAttributeId);
    return ESP_OK;
}

esp_err_t MatterSystemDiagnostics::start(InternalTemperatureSensorProvider *temperature_provider)
{
    VerifyOrReturnError(temperature_provider != nullptr, ESP_ERR_INVALID_ARG);
    temperature_provider_ = temperature_provider;

    esp_timer_create_args_t args = {};
    args.callback = &MatterSystemDiagnostics::timer_cb;
    args.arg = this;
    args.name = "sysdiag_sample";
    ESP_RETURN_ON_ERROR(esp_timer_create(&args, &timer_), TAG, "Diagnostics timer create failed");
    ESP_RETURN_ON_ERROR(esp_timer_start_once(timer_, 1000 * 1000), TAG, "Initial diagnostics timer start failed");
    return ESP_OK;
}

void MatterSystemDiagnostics::timer_cb(void *arg)
{
    static_cast<MatterSystemDiagnostics *>(arg)->sample();
}

void MatterSystemDiagnostics::sample()
{
    int16_t temperature = 0;
    esp_err_t err = temperature_provider_->read_centi_celsius(&temperature);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Internal temperature read failed: %s (%d)", esp_err_to_name(err), err);
    } else if (temperature != last_temperature_) {
        last_temperature_ = temperature;
        update_temperature_attribute(temperature);
    } else {
        ESP_LOGI(TAG, "Internal temperature unchanged at %.2f C; attribute update skipped",
                 static_cast<double>(temperature) / 100.0);
    }

    err = esp_timer_start_once(timer_, 10 * 1000 * 1000);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to restart diagnostics timer: %s (%d)", esp_err_to_name(err), err);
    }
}

void MatterSystemDiagnostics::update_temperature_attribute(int16_t centi_celsius)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([this, centi_celsius]() {
        esp_matter_attr_val_t value = esp_matter_int16(centi_celsius);
        esp_err_t err = attribute::update(endpoint_id_, kDiagnosticsClusterId, kInternalTemperatureCentiCelsiusAttributeId,
                                          &value);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Internal temperature updated to %.2f C on endpoint %u",
                     static_cast<double>(centi_celsius) / 100.0, endpoint_id_);
        } else {
            ESP_LOGE(TAG, "Internal temperature attribute update failed: %s (%d)", esp_err_to_name(err), err);
        }
    });
}
