#pragma once

#include "switch_input.h"

#include <button_gpio.h>
#include <esp_timer.h>
#include <iot_button.h>

class NanoH2ButtonSwitchInput final : public SwitchInputProvider {
public:
    bool init(Listener *listener) override;

private:
    static void press_cb(void *arg, void *data);
    static void release_cb(void *arg, void *data);
    static void warning_timer_cb(void *arg);
    static void reset_timer_cb(void *arg);

    Listener *listener_ = nullptr;
    button_handle_t handle_ = nullptr;
    esp_timer_handle_t warning_timer_ = nullptr;
    esp_timer_handle_t reset_timer_ = nullptr;
    int64_t press_time_us_ = 0;
    bool reset_requested_ = false;
};
