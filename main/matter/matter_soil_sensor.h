#pragma once

#include "sensor_provider.h"

#include <esp_err.h>
#include <esp_matter.h>
#include <esp_timer.h>
#include <app/clusters/soil-measurement-server/soil-measurement-cluster.h>
#include <app/server-cluster/ServerClusterInterfaceRegistry.h>
#include <stdint.h>

class MatterSoilSensor {
public:
    esp_err_t create_endpoint(esp_matter::node_t *node);
    esp_err_t start(SoilMoistureSensorProvider *provider);
    uint16_t endpoint_id() const { return endpoint_id_; }

private:
    static void timer_cb(void *arg);
    void sample();
    esp_err_t register_server_cluster();
    void update_attribute(int value);

    SoilMoistureSensorProvider *provider_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    chip::app::LazyRegisteredServerCluster<chip::app::Clusters::SoilMeasurementCluster> soil_server_;
    uint16_t endpoint_id_ = 0;
    int last_value_ = -1;
};
