idf_component_register(
    SRC_DIRS
        "."
        "matter"
        "sensors"
        "system"
    INCLUDE_DIRS
        "."
        "matter"
        "sensors"
        "system"
    PRIV_REQUIRES
        app_reset
        bt
        esp_driver_gpio
        esp_driver_tsens
        esp_timer
        led_strip
        nvs_flash
        openthread
)

target_compile_options(${COMPONENT_LIB} PRIVATE "-DCHIP_HAVE_CONFIG_H")
