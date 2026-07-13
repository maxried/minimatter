#include "matter_generic_switch.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <esp_log.h>
#include <platform/CHIPDeviceLayer.h>

using namespace esp_matter;
using namespace chip::app::Clusters;

static const char *TAG = "switch_matter";
static constexpr uint8_t kIdlePosition = 0;
static constexpr uint8_t kPressedPosition = 1;

esp_err_t MatterGenericSwitch::create_endpoint(node_t *node)
{
    endpoint::generic_switch::config_t config;
    config.switch_cluster.number_of_positions = 2;
    config.switch_cluster.current_position = kIdlePosition;
    config.switch_cluster.feature_flags =
        cluster::switch_cluster::feature::momentary_switch::get_id() |
        cluster::switch_cluster::feature::momentary_switch_release::get_id();

    endpoint_t *endpoint = endpoint::generic_switch::create(node, &config, ENDPOINT_FLAG_NONE, this);
    if (!endpoint) {
        ESP_LOGE(TAG, "Failed to create Generic Switch endpoint");
        return ESP_FAIL;
    }
    endpoint_id_ = endpoint::get_id(endpoint);
    ESP_LOGI(TAG, "Generic Switch endpoint %u created", endpoint_id_);
    return ESP_OK;
}

void MatterGenericSwitch::initial_press()
{
    uint16_t endpoint_id = endpoint_id_;
    chip::DeviceLayer::SystemLayer().ScheduleLambda([endpoint_id]() {
        chip::Protocols::InteractionModel::Status status =
            Switch::Attributes::CurrentPosition::Set(endpoint_id, kPressedPosition);
        esp_err_t err = cluster::switch_cluster::event::send_initial_press(endpoint_id, kPressedPosition);
        ESP_LOGI(TAG, "InitialPress endpoint %u, position=%u, attr_status=%u, event=%s (%d)",
                 endpoint_id, kPressedPosition, static_cast<unsigned>(status), esp_err_to_name(err), err);
    });
}

void MatterGenericSwitch::short_release()
{
    uint16_t endpoint_id = endpoint_id_;
    chip::DeviceLayer::SystemLayer().ScheduleLambda([endpoint_id]() {
        chip::Protocols::InteractionModel::Status status =
            Switch::Attributes::CurrentPosition::Set(endpoint_id, kIdlePosition);
        esp_err_t err = cluster::switch_cluster::event::send_short_release(endpoint_id, kPressedPosition);
        ESP_LOGI(TAG, "ShortRelease endpoint %u, previous_position=%u, attr_status=%u, event=%s (%d)",
                 endpoint_id, kPressedPosition, static_cast<unsigned>(status), esp_err_to_name(err), err);
    });
}
