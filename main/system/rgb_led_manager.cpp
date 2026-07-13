#include "rgb_led_manager.h"

#include "nanoh2_board.h"

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_log.h>
#include <led_strip.h>
#include <led_strip_rmt.h>

static const char *TAG = "rgb";

esp_err_t RgbLedManager::init()
{
    gpio_config_t enable_cfg = {};
    enable_cfg.pin_bit_mask = 1ULL << nanoh2::kBoardConfig.rgb_enable_gpio;
    enable_cfg.mode = GPIO_MODE_OUTPUT;
    ESP_RETURN_ON_ERROR(gpio_config(&enable_cfg), TAG, "RGB enable GPIO config failed");
    ESP_RETURN_ON_ERROR(gpio_set_level(nanoh2::kBoardConfig.rgb_enable_gpio, 1), TAG, "RGB enable failed");

    led_strip_config_t strip_config = {};
    strip_config.strip_gpio_num = nanoh2::kBoardConfig.rgb_data_gpio;
    strip_config.max_leds = nanoh2::kBoardConfig.rgb_led_count;
    strip_config.led_pixel_format = LED_PIXEL_FORMAT_GRB;
    strip_config.led_model = LED_MODEL_WS2812;
    strip_config.flags.invert_out = false;

    led_strip_rmt_config_t rmt_config = {};
    rmt_config.resolution_hz = nanoh2::kBoardConfig.rgb_resolution_hz;
    rmt_config.flags.with_dma = false;

    led_strip_handle_t handle = nullptr;
    ESP_RETURN_ON_ERROR(led_strip_new_rmt_device(&strip_config, &rmt_config, &handle), TAG, "LED strip init failed");
    strip_ = handle;

    esp_timer_create_args_t args = {};
    args.callback = &RgbLedManager::timer_cb;
    args.arg = this;
    args.name = "rgb_led";
    ESP_RETURN_ON_ERROR(esp_timer_create(&args, &timer_), TAG, "RGB timer create failed");

    return set_off();
}

esp_err_t RgbLedManager::set_mode(Mode mode)
{
    if (!strip_) {
        return ESP_ERR_INVALID_STATE;
    }

    if (timer_) {
        esp_timer_stop(timer_);
    }

    mode_ = mode;
    phase_on_ = true;
    ESP_RETURN_ON_ERROR(apply(true), TAG, "RGB apply failed");

    if (mode == Mode::Identify) {
        ESP_LOGI(TAG, "Identify LED feedback started");
        return esp_timer_start_periodic(timer_, 500 * 1000);
    }
    if (mode == Mode::FactoryResetWarning) {
        ESP_LOGW(TAG, "Factory reset LED warning started");
        return esp_timer_start_periodic(timer_, 150 * 1000);
    }
    return ESP_OK;
}

esp_err_t RgbLedManager::set_off()
{
    if (!strip_) {
        return ESP_ERR_INVALID_STATE;
    }
    if (timer_) {
        esp_timer_stop(timer_);
    }
    mode_ = Mode::Off;
    return apply(false);
}

esp_err_t RgbLedManager::apply(bool phase_on)
{
    auto handle = static_cast<led_strip_handle_t>(strip_);
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    if (phase_on) {
        switch (mode_) {
        case Mode::Identify:
            g = nanoh2::kBoardConfig.rgb_max_channel;
            b = nanoh2::kBoardConfig.rgb_max_channel / 2;
            break;
        case Mode::FactoryResetWarning:
        case Mode::FactoryResetSolid:
            r = nanoh2::kBoardConfig.rgb_max_channel;
            break;
        case Mode::Off:
            break;
        }
    }

    ESP_RETURN_ON_ERROR(led_strip_set_pixel(handle, 0, r, g, b), TAG, "LED pixel set failed");
    return led_strip_refresh(handle);
}

void RgbLedManager::timer_cb(void *arg)
{
    auto *self = static_cast<RgbLedManager *>(arg);
    self->phase_on_ = !self->phase_on_;
    esp_err_t err = self->apply(self->phase_on_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "RGB timer update failed: %s (%d)", esp_err_to_name(err), err);
    }
}
