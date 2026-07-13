#pragma once

#include <esp_err.h>
#include <esp_matter.h>
#include <stdint.h>

class MatterGenericSwitch {
public:
    esp_err_t create_endpoint(esp_matter::node_t *node);
    void initial_press();
    void short_release();
    uint16_t endpoint_id() const { return endpoint_id_; }

private:
    uint16_t endpoint_id_ = 0;
};
