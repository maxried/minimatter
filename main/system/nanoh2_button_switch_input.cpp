#include "nanoh2_button_switch_input.h"

#include "nanoh2_board.h"

#include <esp_log.h>
#include <esp_timer.h>

static const char *TAG = "button";

bool NanoH2ButtonSwitchInput::init(Listener *listener)
{
    listener_ = listener;

    button_config_t btn_cfg = {};
    button_gpio_config_t gpio_cfg = {};
    gpio_cfg.gpio_num = nanoh2::kBoardConfig.button_gpio;
    gpio_cfg.active_level = nanoh2::kBoardConfig.button_active_level;

    esp_err_t err = iot_button_new_gpio_device(&btn_cfg, &gpio_cfg, &handle_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create button on GPIO %d: %s (%d)", nanoh2::kBoardConfig.button_gpio,
                 esp_err_to_name(err), err);
        return false;
    }

    esp_timer_create_args_t warning_args = {};
    warning_args.callback = &NanoH2ButtonSwitchInput::warning_timer_cb;
    warning_args.arg = this;
    warning_args.name = "reset_warn";
    err = esp_timer_create(&warning_args, &warning_timer_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Warning timer create failed: %s (%d)", esp_err_to_name(err), err);
        return false;
    }

    esp_timer_create_args_t reset_args = {};
    reset_args.callback = &NanoH2ButtonSwitchInput::reset_timer_cb;
    reset_args.arg = this;
    reset_args.name = "reset_hold";
    err = esp_timer_create(&reset_args, &reset_timer_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Reset timer create failed: %s (%d)", esp_err_to_name(err), err);
        return false;
    }

    iot_button_register_cb(handle_, BUTTON_PRESS_DOWN, nullptr, &NanoH2ButtonSwitchInput::press_cb, this);
    iot_button_register_cb(handle_, BUTTON_PRESS_UP, nullptr, &NanoH2ButtonSwitchInput::release_cb, this);
    ESP_LOGI(TAG, "NanoH2 button initialized on GPIO %d", nanoh2::kBoardConfig.button_gpio);
    return true;
}

void NanoH2ButtonSwitchInput::press_cb(void *arg, void *data)
{
    auto *self = static_cast<NanoH2ButtonSwitchInput *>(data);
    self->press_time_us_ = esp_timer_get_time();
    self->reset_requested_ = false;
    esp_timer_stop(self->warning_timer_);
    esp_timer_stop(self->reset_timer_);
    esp_timer_start_once(self->warning_timer_, 5 * 1000 * 1000);
    esp_timer_start_once(self->reset_timer_, 6 * 1000 * 1000);
    ESP_LOGI(TAG, "Button pressed");
    self->listener_->on_press();
}

void NanoH2ButtonSwitchInput::release_cb(void *arg, void *data)
{
    auto *self = static_cast<NanoH2ButtonSwitchInput *>(data);
    int64_t held_us = esp_timer_get_time() - self->press_time_us_;
    esp_timer_stop(self->warning_timer_);
    esp_timer_stop(self->reset_timer_);
    unsigned held_ms = static_cast<unsigned>(held_us / 1000);
    ESP_LOGI(TAG, "Button released after %u ms", held_ms);
    if (!self->reset_requested_) {
        self->listener_->on_release(held_ms);
    } else {
        ESP_LOGW(TAG, "ShortRelease suppressed because factory reset was requested");
    }
}

void NanoH2ButtonSwitchInput::warning_timer_cb(void *arg)
{
    auto *self = static_cast<NanoH2ButtonSwitchInput *>(arg);
    ESP_LOGW(TAG, "Button held for 5 seconds; factory reset will trigger after 6 seconds");
    self->listener_->on_factory_reset_warning();
}

void NanoH2ButtonSwitchInput::reset_timer_cb(void *arg)
{
    auto *self = static_cast<NanoH2ButtonSwitchInput *>(arg);
    self->reset_requested_ = true;
    ESP_LOGE(TAG, "Button held for 6 seconds; requesting Matter factory reset");
    self->listener_->on_factory_reset_requested();
}
