#pragma once

#include <esp_err.h>
#include <esp_timer.h>

class RgbLedManager {
public:
    enum class Mode {
        Off,
        Identify,
        IdentifyBlink,
        IdentifyBreathe,
        IdentifyOkay,
        IdentifyChannelChange,
        FactoryResetWarning,
        FactoryResetSolid,
    };

    esp_err_t init();
    esp_err_t set_mode(Mode mode);
    esp_err_t trigger_identify_effect(uint8_t effect_id);
    esp_err_t set_off();

private:
    esp_err_t apply();
    esp_err_t set_color(uint8_t r, uint8_t g, uint8_t b);
    bool factory_reset_active() const;
    uint32_t interval_us_for_mode(Mode mode) const;
    uint32_t max_ticks_for_mode(Mode mode) const;
    static void timer_cb(void *arg);

    void *strip_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    Mode mode_ = Mode::Off;
    bool phase_on_ = false;
    uint32_t tick_ = 0;
};
