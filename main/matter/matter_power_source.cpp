#include "matter_power_source.h"

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app/PluginApplicationCallbacks.h>
#include <clusters/PowerSource/Enums.h>
#include <esp_check.h>
#include <esp_matter_attribute.h>
#include <esp_matter_attribute_utils.h>
#include <esp_log.h>
#include <esp_matter_cluster.h>
#include <esp_matter_data_model.h>
#include <esp_matter_feature.h>
#include <lib/support/CodeUtils.h>
#include <string.h>

using namespace esp_matter;
using namespace esp_matter::cluster;
using namespace chip::app::Clusters;

static const char *TAG = "power_matter";
static constexpr uint16_t kPowerSourceConfigurationClusterRevision = 1;

esp_err_t MatterPowerSource::create_root_configuration_cluster(node_t *node)
{
    endpoint_t *root_endpoint = endpoint::get(node, 0);
    VerifyOrReturnError(root_endpoint != nullptr, ESP_FAIL);

    cluster_t *cluster = cluster::create(root_endpoint, PowerSourceConfiguration::Id, CLUSTER_FLAG_SERVER);
    VerifyOrReturnError(cluster != nullptr, ESP_FAIL);

    esp_matter_attr_val_t sources = esp_matter_array(nullptr, 0, 0);
    attribute::create(cluster, PowerSourceConfiguration::Attributes::Sources::Id, ATTRIBUTE_FLAG_MANAGED_INTERNALLY,
                      sources);
    global::attribute::create_feature_map(cluster, 0);
    global::attribute::create_cluster_revision(cluster, kPowerSourceConfigurationClusterRevision);
    cluster::set_plugin_server_init_callback(cluster, MatterPowerSourceConfigurationPluginServerInitCallback);

    ESP_LOGI(TAG, "Power Source Configuration cluster 0x%04" PRIX32 " added to root endpoint 0",
             PowerSourceConfiguration::Id);
    return ESP_OK;
}

esp_err_t MatterPowerSource::create_root_power_source_cluster(node_t *node)
{
    endpoint_t *root_endpoint = endpoint::get(node, 0);
    VerifyOrReturnError(root_endpoint != nullptr, ESP_FAIL);
    endpoint_id_ = endpoint::get_id(root_endpoint);

    power_source::config_t config;
    config.status = static_cast<uint8_t>(PowerSource::PowerSourceStatusEnum::kActive);
    config.order = 0;
    strlcpy(config.description, "USB DC input", sizeof(config.description));
    config.feature_flags = power_source::feature::wired::get_id();
    config.features.wired.wired_current_type = static_cast<uint8_t>(PowerSource::WiredCurrentTypeEnum::kDc);

    cluster_t *cluster = power_source::create(root_endpoint, &config, CLUSTER_FLAG_SERVER);
    VerifyOrReturnError(cluster != nullptr, ESP_FAIL);

    power_source::attribute::create_wired_present(cluster, true);
    // USB voltage/current are intentionally not asserted without board-level measurement.
    power_source::attribute::create_wired_assessed_input_voltage(cluster, nullable<uint32_t>(), nullable<uint32_t>(),
                                                                nullable<uint32_t>());
    power_source::attribute::create_wired_assessed_current(cluster, nullable<uint32_t>(), nullable<uint32_t>(),
                                                          nullable<uint32_t>());

    ESP_LOGI(TAG, "Power Source cluster 0x%04" PRIX32 " added to root endpoint %u: wired USB DC present",
             PowerSource::Id, endpoint_id_);
    return ESP_OK;
}

esp_err_t MatterPowerSource::create_root_clusters(node_t *node)
{
    ESP_RETURN_ON_ERROR(create_root_configuration_cluster(node), TAG,
                        "Power Source Configuration cluster creation failed");
    ESP_RETURN_ON_ERROR(create_root_power_source_cluster(node), TAG, "Power Source cluster creation failed");
    return ESP_OK;
}
