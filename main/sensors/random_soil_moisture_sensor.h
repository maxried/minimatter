#pragma once

#include "sensor_provider.h"

class RandomSoilMoistureSensor final : public SoilMoistureSensorProvider {
public:
    esp_err_t init() override;
    int read_percent() override;
    const char *name() const override;
    int min_percent() const override;
    int max_percent() const override;
};
