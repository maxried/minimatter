#pragma once

#include <esp_err.h>
#include <stdint.h>

class SoilMoistureSensorProvider {
public:
    virtual ~SoilMoistureSensorProvider() = default;
    virtual esp_err_t init() = 0;
    virtual const char *name() const = 0;
    virtual uint8_t min_percent() const = 0;
    virtual uint8_t max_percent() const = 0;
    virtual esp_err_t read_percent(uint8_t *out_percent) = 0;
};

class RandomSoilMoistureSensor final : public SoilMoistureSensorProvider {
public:
    esp_err_t init() override;
    const char *name() const override;
    uint8_t min_percent() const override { return 0; }
    uint8_t max_percent() const override { return 100; }
    esp_err_t read_percent(uint8_t *out_percent) override;
};
