#include "env_iii_provider.h"

#include "nanoh2_board.h"

#include <cmath>
#include <cstring>

#include <esp_check.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <i2cdev.h>

static const char *TAG = "env_iii";
static constexpr uint8_t kSht30Address = SHT3X_I2C_ADDR_GND;
static constexpr uint8_t kQmp6988Address = QMP6988_I2C_ADDR_GND;
static constexpr uint32_t kEnvIIIClockSpeedHz = 1000000;
static constexpr uint8_t kReinitFailureThreshold = 2;
static constexpr float kPressureMinPascal = 30000.0f;
static constexpr float kPressureMaxPascal = 110000.0f;

static int16_t clamp_int16(int32_t value)
{
    if (value > INT16_MAX) {
        return INT16_MAX;
    }
    if (value < INT16_MIN) {
        return INT16_MIN;
    }
    return static_cast<int16_t>(value);
}

static uint16_t clamp_uint16(int32_t value)
{
    if (value > UINT16_MAX) {
        return UINT16_MAX;
    }
    if (value < 0) {
        return 0;
    }
    return static_cast<uint16_t>(value);
}

bool EnvIIIProvider::probe_i2c_address(uint8_t address) const
{
    i2c_dev_t probe = {};
    probe.port = nanoh2::kBoardConfig.env_i2c_port;
    probe.addr = address;
    probe.addr_bit_len = I2C_ADDR_BIT_LEN_7;
    probe.cfg.sda_io_num = nanoh2::kBoardConfig.env_i2c_sda_gpio;
    probe.cfg.scl_io_num = nanoh2::kBoardConfig.env_i2c_scl_gpio;
    probe.cfg.sda_pullup_en = true;
    probe.cfg.scl_pullup_en = true;
    probe.cfg.master.clk_speed = kEnvIIIClockSpeedHz;

    return i2c_dev_check_present(&probe) == ESP_OK;
}

esp_err_t EnvIIIProvider::init_sht30()
{
    clear_sht30();

    if (!probe_i2c_address(kSht30Address)) {
        ESP_LOGW(TAG, "SHT30 not detected at I2C address 0x%02x; temperature/humidity endpoints disabled",
                 kSht30Address);
        return ESP_OK;
    }

    std::memset(&sht30_, 0, sizeof(sht30_));
    ESP_RETURN_ON_ERROR(sht3x_init_desc(&sht30_, kSht30Address, nanoh2::kBoardConfig.env_i2c_port,
                                        nanoh2::kBoardConfig.env_i2c_sda_gpio,
                                        nanoh2::kBoardConfig.env_i2c_scl_gpio),
                        TAG, "SHT30 descriptor init failed");
    sht30_desc_initialized_ = true;
    sht30_.i2c_dev.cfg.sda_pullup_en = true;
    sht30_.i2c_dev.cfg.scl_pullup_en = true;
    // ENV-III is known to work with this module-specific speed. Other I2C sensors should choose their own rate explicitly.
    sht30_.i2c_dev.cfg.master.clk_speed = kEnvIIIClockSpeedHz;

    ESP_RETURN_ON_ERROR(sht3x_init(&sht30_), TAG, "SHT30 init failed");
    sht30_present_ = true;
    sht30_endpoint_enabled_ = true;
    sht30_failure_count_ = 0;
    ESP_LOGI(TAG, "SHT30 detected at 0x%02x on I2C port %d", kSht30Address,
             static_cast<int>(nanoh2::kBoardConfig.env_i2c_port));
    return ESP_OK;
}

esp_err_t EnvIIIProvider::init_qmp6988()
{
    clear_qmp6988();

    if (!probe_i2c_address(kQmp6988Address)) {
        ESP_LOGW(TAG, "QMP6988 not detected at I2C address 0x%02x; pressure endpoint disabled", kQmp6988Address);
        return ESP_OK;
    }

    std::memset(&qmp6988_, 0, sizeof(qmp6988_));
    ESP_RETURN_ON_ERROR(qmp6988_init_desc(&qmp6988_, kQmp6988Address, nanoh2::kBoardConfig.env_i2c_port,
                                          nanoh2::kBoardConfig.env_i2c_sda_gpio,
                                          nanoh2::kBoardConfig.env_i2c_scl_gpio),
                        TAG, "QMP6988 descriptor init failed");
    qmp6988_desc_initialized_ = true;
    qmp6988_.i2c_dev.cfg.sda_pullup_en = true;
    qmp6988_.i2c_dev.cfg.scl_pullup_en = true;
    // ENV-III is known to work with this module-specific speed. Other I2C sensors should choose their own rate explicitly.
    qmp6988_.i2c_dev.cfg.master.clk_speed = kEnvIIIClockSpeedHz;

    ESP_RETURN_ON_ERROR(qmp6988_init(&qmp6988_), TAG, "QMP6988 init failed");
    ESP_RETURN_ON_ERROR(qmp6988_set_filter(&qmp6988_, QMP6988_FILTERCOEFF_4), TAG, "QMP6988 filter setup failed");
    ESP_RETURN_ON_ERROR(qmp6988_set_p_oversampling(&qmp6988_, QMP6988_OVERSAMPLING_8X), TAG,
                        "QMP6988 pressure oversampling setup failed");
    ESP_RETURN_ON_ERROR(qmp6988_set_t_oversampling(&qmp6988_, QMP6988_OVERSAMPLING_1X), TAG,
                        "QMP6988 compensation temperature oversampling setup failed");
    ESP_RETURN_ON_ERROR(qmp6988_setup_powermode(&qmp6988_, QMP6988_NORMAL_MODE), TAG,
                        "QMP6988 normal mode setup failed");

    qmp6988_present_ = true;
    qmp6988_endpoint_enabled_ = true;
    qmp6988_failure_count_ = 0;
    ESP_LOGI(TAG, "QMP6988 detected at 0x%02x on I2C port %d", kQmp6988Address,
             static_cast<int>(nanoh2::kBoardConfig.env_i2c_port));
    return ESP_OK;
}

void EnvIIIProvider::clear_sht30()
{
    if (sht30_desc_initialized_) {
        esp_err_t err = sht3x_free_desc(&sht30_);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "SHT30 descriptor cleanup failed: %s (%d)", esp_err_to_name(err), err);
        }
    }

    std::memset(&sht30_, 0, sizeof(sht30_));
    sht30_desc_initialized_ = false;
    sht30_present_ = false;
}

void EnvIIIProvider::clear_qmp6988()
{
    if (qmp6988_desc_initialized_) {
        esp_err_t err = qmp6988_free_desc(&qmp6988_);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "QMP6988 descriptor cleanup failed: %s (%d)", esp_err_to_name(err), err);
        }
    }

    std::memset(&qmp6988_, 0, sizeof(qmp6988_));
    qmp6988_desc_initialized_ = false;
    qmp6988_present_ = false;
}

void EnvIIIProvider::note_sht30_failure()
{
    if (sht30_failure_count_ < UINT8_MAX) {
        sht30_failure_count_++;
    }
    if (sht30_failure_count_ >= kReinitFailureThreshold) {
        reinit_sht30_after_failure();
    }
}

void EnvIIIProvider::note_qmp6988_failure()
{
    if (qmp6988_failure_count_ < UINT8_MAX) {
        qmp6988_failure_count_++;
    }
    if (qmp6988_failure_count_ >= kReinitFailureThreshold) {
        reinit_qmp6988_after_failure();
    }
}

void EnvIIIProvider::reinit_sht30_after_failure()
{
    ESP_LOGW(TAG, "Reinitializing SHT30 after %u consecutive failed measurement(s)",
             static_cast<unsigned>(sht30_failure_count_));
    esp_err_t err = init_sht30();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "SHT30 reinit failed: %s (%d)", esp_err_to_name(err), err);
    }
}

void EnvIIIProvider::reinit_qmp6988_after_failure()
{
    ESP_LOGW(TAG, "Reinitializing QMP6988 after %u consecutive failed pressure read(s)",
             static_cast<unsigned>(qmp6988_failure_count_));
    esp_err_t err = init_qmp6988();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "QMP6988 reinit failed: %s (%d)", esp_err_to_name(err), err);
    }
}

esp_err_t EnvIIIProvider::init()
{
    ESP_RETURN_ON_ERROR(i2cdev_init(), TAG, "i2cdev init failed");
    i2cdev_initialized_ = true;

    esp_err_t sht_err = init_sht30();
    esp_err_t qmp_err = init_qmp6988();
    if (sht_err != ESP_OK || qmp_err != ESP_OK) {
        clear_sht30();
        clear_qmp6988();
        return sht_err != ESP_OK ? sht_err : qmp_err;
    }

    if (!sht30_endpoint_enabled_ && !qmp6988_endpoint_enabled_) {
        ESP_LOGW(TAG, "No ENV-III chips detected on I2C SDA=%d SCL=%d; no ENV Matter endpoints will be created",
                 static_cast<int>(nanoh2::kBoardConfig.env_i2c_sda_gpio),
                 static_cast<int>(nanoh2::kBoardConfig.env_i2c_scl_gpio));
    }

    return ESP_OK;
}

const char *EnvIIIProvider::name() const
{
    return "M5Stack ENV-III";
}

esp_err_t EnvIIIProvider::read_snapshot(EnvSensorSnapshot *out_snapshot)
{
    ESP_RETURN_ON_FALSE(out_snapshot != nullptr, ESP_ERR_INVALID_ARG, TAG, "Snapshot output is null");
    ESP_RETURN_ON_FALSE(i2cdev_initialized_, ESP_ERR_INVALID_STATE, TAG, "ENV-III provider not initialized");

    EnvSensorSnapshot snapshot = {};

    if (sht30_endpoint_enabled_ && !sht30_present_) {
        esp_err_t err = init_sht30();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "SHT30 reconnect reinit failed: %s (%d)", esp_err_to_name(err), err);
        }
    }

    if (sht30_endpoint_enabled_ && sht30_present_) {
        float temperature = NAN;
        float humidity = NAN;
        esp_err_t err = sht3x_measure(&sht30_, &temperature, &humidity);
        if (err == ESP_OK && std::isfinite(temperature) && std::isfinite(humidity)) {
            sht30_failure_count_ = 0;
            snapshot.has_temperature = true;
            snapshot.has_humidity = true;
            snapshot.temperature_centi_celsius = clamp_int16(lroundf(temperature * 100.0f));
            snapshot.humidity_centi_percent = clamp_uint16(lroundf(humidity * 100.0f));
        } else {
            ESP_LOGW(TAG, "SHT30 measurement failed: %s (%d)", esp_err_to_name(err), err);
            note_sht30_failure();
        }
    }

    if (qmp6988_endpoint_enabled_ && !qmp6988_present_) {
        esp_err_t err = init_qmp6988();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "QMP6988 reconnect reinit failed: %s (%d)", esp_err_to_name(err), err);
        }
    }

    if (qmp6988_endpoint_enabled_ && qmp6988_present_) {
        float pressure = NAN;
        esp_err_t err = qmp6988_calc_pressure(&qmp6988_, &pressure);
        if (err == ESP_OK && std::isfinite(pressure) &&
            pressure >= kPressureMinPascal && pressure <= kPressureMaxPascal) {
            qmp6988_failure_count_ = 0;
            snapshot.has_pressure = true;
            snapshot.pressure_pascal = static_cast<int32_t>(lroundf(pressure));
        } else {
            if (err == ESP_OK) {
                ESP_LOGW(TAG, "QMP6988 pressure value out of plausible range: %.2f Pa", static_cast<double>(pressure));
            } else {
                ESP_LOGW(TAG, "QMP6988 pressure measurement failed: %s (%d)", esp_err_to_name(err), err);
            }
            note_qmp6988_failure();
        }
    }

    *out_snapshot = snapshot;
    return ESP_OK;
}
