#pragma once

#include <esp_err.h>
#include <esp_matter.h>

class MatterPowerSource {
public:
    esp_err_t create_root_clusters(esp_matter::node_t *node);
    uint16_t endpoint_id() const { return endpoint_id_; }

private:
    esp_err_t create_root_configuration_cluster(esp_matter::node_t *node);
    esp_err_t create_root_power_source_cluster(esp_matter::node_t *node);

    uint16_t endpoint_id_ = 0;
};
