#pragma once

#include "sensor_provider.h"

#include <qmp6988.h>
#include <sht3x.h>

class EnvIIIProvider final : public EnvSensorProvider {
public:
    esp_err_t init() override;
    const char *name() const override;
    bool has_temperature_sensor() const override { return sht30_endpoint_enabled_; }
    bool has_humidity_sensor() const override { return sht30_endpoint_enabled_; }
    bool has_pressure_sensor() const override { return qmp6988_endpoint_enabled_; }
    esp_err_t read_snapshot(EnvSensorSnapshot *out_snapshot) override;

private:
    esp_err_t init_sht30();
    esp_err_t init_qmp6988();
    void clear_sht30();
    void clear_qmp6988();
    void note_sht30_failure();
    void note_qmp6988_failure();
    void reinit_sht30_after_failure();
    void reinit_qmp6988_after_failure();
    bool probe_i2c_address(uint8_t address) const;

    sht3x_t sht30_ = {};
    qmp6988_t qmp6988_ = {};
    uint8_t sht30_failure_count_ = 0;
    uint8_t qmp6988_failure_count_ = 0;
    bool i2cdev_initialized_ = false;
    bool sht30_desc_initialized_ = false;
    bool qmp6988_desc_initialized_ = false;
    bool sht30_present_ = false;
    bool qmp6988_present_ = false;
    bool sht30_endpoint_enabled_ = false;
    bool qmp6988_endpoint_enabled_ = false;
};
