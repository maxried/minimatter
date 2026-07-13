#pragma once

#include <esp_err.h>
#include <stdint.h>

class SoilMoistureSensorProvider {
public:
    virtual ~SoilMoistureSensorProvider() = default;
    virtual esp_err_t init() = 0;
    virtual int read_percent() = 0;
    virtual const char *name() const = 0;
    virtual int min_percent() const = 0;
    virtual int max_percent() const = 0;
};
