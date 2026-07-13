#pragma once

#include <esp_err.h>
#include <esp_timer.h>

class RgbLedManager {
public:
    enum class Mode {
        Off,
        Identify,
        FactoryResetWarning,
        FactoryResetSolid,
    };

    esp_err_t init();
    esp_err_t set_mode(Mode mode);
    esp_err_t set_off();

private:
    esp_err_t apply(bool phase_on);
    static void timer_cb(void *arg);

    void *strip_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    Mode mode_ = Mode::Off;
    bool phase_on_ = false;
};
