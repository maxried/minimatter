#include "rgb_led_manager.h"

#include "nanoh2_board.h"

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_log.h>
#include <led_strip.h>
#include <led_strip_rmt.h>
#include <app-common/zap-generated/cluster-enums.h>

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
    if (factory_reset_active() && mode != Mode::FactoryResetSolid && mode != Mode::FactoryResetWarning) {
        return ESP_OK;
    }

    if (timer_) {
        esp_timer_stop(timer_);
    }

    mode_ = mode;
    phase_on_ = true;
    tick_ = 0;
    ESP_RETURN_ON_ERROR(apply(), TAG, "RGB apply failed");

    if (mode == Mode::Identify || mode == Mode::IdentifyBlink || mode == Mode::IdentifyBreathe ||
        mode == Mode::IdentifyOkay || mode == Mode::IdentifyChannelChange || mode == Mode::FactoryResetWarning) {
        if (mode == Mode::FactoryResetWarning) {
            ESP_LOGW(TAG, "Factory reset LED warning started");
        } else {
            ESP_LOGI(TAG, "Identify LED feedback started");
        }
        return esp_timer_start_periodic(timer_, interval_us_for_mode(mode));
    }
    return ESP_OK;
}

esp_err_t RgbLedManager::trigger_identify_effect(uint8_t effect_id)
{
    using chip::app::Clusters::Identify::EffectIdentifierEnum;

    if (factory_reset_active()) {
        return ESP_OK;
    }

    switch (static_cast<EffectIdentifierEnum>(effect_id)) {
    case EffectIdentifierEnum::kBlink:
        return set_mode(Mode::IdentifyBlink);
    case EffectIdentifierEnum::kBreathe:
        return set_mode(Mode::IdentifyBreathe);
    case EffectIdentifierEnum::kOkay:
        return set_mode(Mode::IdentifyOkay);
    case EffectIdentifierEnum::kChannelChange:
        return set_mode(Mode::IdentifyChannelChange);
    case EffectIdentifierEnum::kFinishEffect:
    case EffectIdentifierEnum::kStopEffect:
        return set_off();
    default:
        ESP_LOGW(TAG, "Unsupported Identify effect %u; using blink feedback", effect_id);
        return set_mode(Mode::IdentifyBlink);
    }
}

bool RgbLedManager::factory_reset_active() const
{
    return mode_ == Mode::FactoryResetWarning || mode_ == Mode::FactoryResetSolid;
}

uint32_t RgbLedManager::interval_us_for_mode(Mode mode) const
{
    switch (mode) {
    case Mode::IdentifyBreathe:
        return 100 * 1000;
    case Mode::IdentifyBlink:
    case Mode::IdentifyChannelChange:
    case Mode::FactoryResetWarning:
        return 150 * 1000;
    case Mode::IdentifyOkay:
        return 250 * 1000;
    case Mode::Identify:
    case Mode::Off:
    case Mode::FactoryResetSolid:
        return 500 * 1000;
    }
    return 500 * 1000;
}

uint32_t RgbLedManager::max_ticks_for_mode(Mode mode) const
{
    switch (mode) {
    case Mode::IdentifyBlink:
        return 8;
    case Mode::IdentifyBreathe:
        return 24;
    case Mode::IdentifyOkay:
        return 4;
    case Mode::IdentifyChannelChange:
        return 12;
    case Mode::Identify:
    case Mode::Off:
    case Mode::FactoryResetWarning:
    case Mode::FactoryResetSolid:
        return 0;
    }
    return 0;
}

esp_err_t RgbLedManager::set_off()
{
    if (!strip_) {
        return ESP_ERR_INVALID_STATE;
    }
    if (factory_reset_active()) {
        return ESP_OK;
    }
    if (timer_) {
        esp_timer_stop(timer_);
    }
    mode_ = Mode::Off;
    phase_on_ = false;
    tick_ = 0;
    return apply();
}

esp_err_t RgbLedManager::set_color(uint8_t r, uint8_t g, uint8_t b)
{
    auto handle = static_cast<led_strip_handle_t>(strip_);
    ESP_RETURN_ON_ERROR(led_strip_set_pixel(handle, 0, r, g, b), TAG, "LED pixel set failed");
    return led_strip_refresh(handle);
}

esp_err_t RgbLedManager::apply()
{
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    const uint8_t max = nanoh2::kBoardConfig.rgb_max_channel;

    switch (mode_) {
    case Mode::Identify:
        if (phase_on_) {
            g = max;
            b = max / 2;
        }
        break;
    case Mode::IdentifyBlink:
        if (phase_on_) {
            b = max;
        }
        break;
    case Mode::IdentifyBreathe: {
        uint8_t step = tick_ % 12;
        if (step > 6) {
            step = 12 - step;
        }
        g = static_cast<uint8_t>((max * step) / 6);
        b = static_cast<uint8_t>((max * step) / 12);
        break;
    }
    case Mode::IdentifyOkay:
        if (tick_ < 3) {
            g = max;
        }
        break;
    case Mode::IdentifyChannelChange:
        if ((tick_ % 3) != 2) {
            g = max;
            b = max;
        }
        break;
    case Mode::FactoryResetWarning:
    case Mode::FactoryResetSolid:
        if (phase_on_ || mode_ == Mode::FactoryResetSolid) {
            r = max;
        }
        break;
    case Mode::Off:
        break;
    }

    return set_color(r, g, b);
}

void RgbLedManager::timer_cb(void *arg)
{
    auto *self = static_cast<RgbLedManager *>(arg);
    self->tick_++;

    uint32_t max_ticks = self->max_ticks_for_mode(self->mode_);
    if (max_ticks != 0 && self->tick_ >= max_ticks) {
        esp_err_t err = self->set_off();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "RGB timer stop failed: %s (%d)", esp_err_to_name(err), err);
        }
        return;
    }

    self->phase_on_ = !self->phase_on_;
    esp_err_t err = self->apply();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "RGB timer update failed: %s (%d)", esp_err_to_name(err), err);
    }
}
