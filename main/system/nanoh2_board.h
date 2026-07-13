#pragma once

#include <driver/gpio.h>

namespace nanoh2 {

struct BoardConfig {
    gpio_num_t button_gpio;
    int button_active_level;
    gpio_pullup_t button_pullup;
    gpio_pulldown_t button_pulldown;
    gpio_num_t blue_led_gpio;
    gpio_num_t rgb_data_gpio;
    gpio_num_t rgb_enable_gpio;
    uint32_t rgb_resolution_hz;
    uint8_t rgb_led_count;
    uint8_t rgb_max_channel;
};

constexpr BoardConfig kBoardConfig = {
    .button_gpio = GPIO_NUM_9,
    .button_active_level = 0,
    .button_pullup = GPIO_PULLUP_ENABLE,
    .button_pulldown = GPIO_PULLDOWN_DISABLE,
    .blue_led_gpio = GPIO_NUM_4,
    .rgb_data_gpio = GPIO_NUM_11,
    .rgb_enable_gpio = GPIO_NUM_10,
    .rgb_resolution_hz = 8 * 1000 * 1000,
    .rgb_led_count = 1,
    .rgb_max_channel = 48,
};

} // namespace nanoh2
