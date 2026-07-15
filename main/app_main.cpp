#include "app_openthread_config.h"
#include "commissioning_status_reporter.h"
#include "device_identity_provider.h"
#include "env_iii_provider.h"
#include "log_clock.h"
#include "matter_env_sensors.h"
#include "matter_generic_switch.h"
#include "matter_power_source.h"
#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
#include "matter_soil_sensor.h"
#include "random_soil_moisture_sensor.h"
#endif
#include "nanoh2_button_switch_input.h"
#include "rgb_led_manager.h"

#include <app/clusters/time-synchronization-server/DefaultTimeSyncDelegate.h>
#include <app/server/CommissioningWindowManager.h>
#include <app/server/Server.h>
#include <app_reset.h>
#include <esp_chip_info.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_matter.h>
#include <esp_matter_cluster.h>
#include <esp_matter_providers.h>
#include <esp_system.h>
#include <nvs_flash.h>
#include <sdkconfig.h>
#include <stdlib.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#if CHIP_DEVICE_CONFIG_ENABLE_THREAD
#include <platform/ESP32/OpenthreadLauncher.h>
#endif

using namespace esp_matter;

static const char *TAG = "app";

#define ABORT_APP_ON_FAILURE(x, ...) do {          \
        if (!(unlikely(x))) {                      \
            __VA_ARGS__;                           \
            vTaskDelay(5000 / portTICK_PERIOD_MS); \
            abort();                               \
        }                                          \
    } while (0)

static RgbLedManager s_rgb;
static LogClock s_log_clock;
static MinimatterDeviceIdentityProvider s_device_identity_provider;
static EnvIIIProvider s_env_provider;
static MatterEnvSensors s_env_endpoints;
#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
static RandomSoilMoistureSensor s_soil_provider;
static MatterSoilSensor s_soil_endpoint;
#endif
static MatterGenericSwitch s_switch_endpoint;
static MatterPowerSource s_power_source_endpoint;
static NanoH2ButtonSwitchInput s_button;
static CommissioningStatusReporter s_commissioning;

class AppTimeSyncDelegate final : public chip::app::Clusters::TimeSynchronization::DefaultTimeSyncDelegate {
public:
    void UTCTimeAvailabilityChanged(uint64_t matter_epoch_us) override
    {
        (void)matter_epoch_us;
        if (s_log_clock.mark_time_sync_received()) {
            ESP_LOGI(TAG, "Matter Time Synchronization accepted UTC time for the first time; periodic UTC log heartbeat enabled");
        } else {
            ESP_LOGI(TAG, "Matter Time Synchronization refreshed UTC time; periodic UTC log heartbeat remains enabled");
        }
    }
};

static AppTimeSyncDelegate s_time_sync_delegate;

class AppSwitchListener final : public SwitchInputProvider::Listener {
public:
    void on_press() override { s_switch_endpoint.initial_press(); }
    void on_release(unsigned held_ms) override
    {
        ESP_LOGI(TAG, "Button release accepted as Generic Switch ShortRelease after %u ms", held_ms);
        s_switch_endpoint.short_release();
        s_rgb.set_off();
    }
    void on_factory_reset_warning() override { s_rgb.set_mode(RgbLedManager::Mode::FactoryResetWarning); }
    void on_factory_reset_requested() override
    {
        s_rgb.set_mode(RgbLedManager::Mode::FactoryResetSolid);
        ESP_LOGE(TAG, "Scheduling official Matter factory reset");
        chip::Server::GetInstance().ScheduleFactoryReset();
    }
};

static AppSwitchListener s_switch_listener;

static esp_err_t app_identification_cb(identification::callback_type_t type, uint16_t endpoint_id, uint8_t effect_id,
                                       uint8_t effect_variant, void *priv_data)
{
    ESP_LOGI(TAG, "Identify callback: type=%u endpoint=%u effect=%u variant=%u", type, endpoint_id, effect_id,
             effect_variant);
    if (type == identification::START) {
        return s_rgb.set_mode(RgbLedManager::Mode::Identify);
    }
    if (type == identification::STOP) {
        return s_rgb.set_off();
    }
    if (type == identification::EFFECT) {
        return s_rgb.trigger_identify_effect(effect_id);
    }
    return ESP_OK;
}

static esp_err_t app_attribute_update_cb(attribute::callback_type_t type, uint16_t endpoint_id, uint32_t cluster_id,
                                         uint32_t attribute_id, esp_matter_attr_val_t *val, void *priv_data)
{
    return ESP_OK;
}

static void open_basic_commissioning_window_if_needed()
{
    auto &server = chip::Server::GetInstance();
    if (server.GetFabricTable().FabricCount() != 0) {
        return;
    }

    chip::CommissioningWindowManager &commissioning = server.GetCommissioningWindowManager();
    if (commissioning.IsCommissioningWindowOpen()) {
        return;
    }

    CHIP_ERROR err = commissioning.OpenBasicCommissioningWindow(chip::System::Clock::Seconds16(300),
                                                               chip::CommissioningWindowAdvertisement::kAllSupported);
    if (err != CHIP_NO_ERROR) {
        ESP_LOGE(TAG, "Failed to open basic commissioning window: %" CHIP_ERROR_FORMAT, err.Format());
    }
}

static esp_err_t add_optional_root_diagnostics(node_t *node)
{
#if CONFIG_SUPPORT_SOFTWARE_DIAGNOSTICS_CLUSTER
    endpoint_t *root = endpoint::get(node, 0);
    if (!root) {
        return ESP_ERR_NOT_FOUND;
    }

    cluster::software_diagnostics::config_t software_config;
    cluster_t *software = cluster::software_diagnostics::create(root, &software_config, CLUSTER_FLAG_SERVER);
    if (!software) {
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Software Diagnostics cluster added to root endpoint 0");
#endif
    return ESP_OK;
}

static esp_err_t add_time_synchronization(node_t *node)
{
#if CONFIG_SUPPORT_TIME_SYNCHRONIZATION_CLUSTER
    endpoint_t *root = endpoint::get(node, 0);
    if (!root) {
        return ESP_ERR_NOT_FOUND;
    }

    cluster::time_synchronization::config_t time_config;
    time_config.delegate = &s_time_sync_delegate;
    cluster_t *time_cluster = cluster::time_synchronization::create(root, &time_config, CLUSTER_FLAG_SERVER);
    if (!time_cluster) {
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Time Synchronization cluster added to root endpoint 0");
#endif
    return ESP_OK;
}

static void app_event_cb(const ChipDeviceEvent *event, intptr_t arg)
{
    switch (event->Type) {
    case chip::DeviceLayer::DeviceEventType::kCommissioningComplete:
        ESP_LOGI(TAG, "Commissioning complete");
        s_commissioning.log_status("commissioning complete");
        break;
    case chip::DeviceLayer::DeviceEventType::kCommissioningSessionStarted:
        ESP_LOGI(TAG, "Commissioning session started");
        s_commissioning.log_status("session started");
        break;
    case chip::DeviceLayer::DeviceEventType::kCommissioningSessionStopped:
        ESP_LOGI(TAG, "Commissioning session stopped");
        s_commissioning.log_status("session stopped");
        break;
    case chip::DeviceLayer::DeviceEventType::kCommissioningWindowOpened:
        ESP_LOGI(TAG, "Commissioning window opened");
        s_commissioning.log_status("window opened", true);
        break;
    case chip::DeviceLayer::DeviceEventType::kCommissioningWindowClosed:
        ESP_LOGI(TAG, "Commissioning window closed");
        s_commissioning.log_status("window closed", false);
        break;
    case chip::DeviceLayer::DeviceEventType::kFabricRemoved:
        ESP_LOGI(TAG, "Fabric removed");
        open_basic_commissioning_window_if_needed();
        s_commissioning.log_status("fabric removed");
        break;
    case chip::DeviceLayer::DeviceEventType::kFailSafeTimerExpired:
        ESP_LOGW(TAG, "Commissioning failed, fail-safe timer expired");
        s_commissioning.log_status("fail-safe expired");
        break;
    case chip::DeviceLayer::DeviceEventType::kThreadConnectivityChange:
        ESP_LOGI(TAG, "Thread connectivity changed");
        break;
    default:
        break;
    }
}

static const char *reset_reason_name(esp_reset_reason_t reason)
{
    switch (reason) {
    case ESP_RST_UNKNOWN:
        return "unknown";
    case ESP_RST_POWERON:
        return "power-on";
    case ESP_RST_EXT:
        return "external reset";
    case ESP_RST_SW:
        return "software reset";
    case ESP_RST_PANIC:
        return "panic";
    case ESP_RST_INT_WDT:
        return "interrupt watchdog";
    case ESP_RST_TASK_WDT:
        return "task watchdog";
    case ESP_RST_WDT:
        return "other watchdog";
    case ESP_RST_DEEPSLEEP:
        return "deep-sleep wake";
    case ESP_RST_BROWNOUT:
        return "brownout";
    case ESP_RST_SDIO:
        return "SDIO";
    case ESP_RST_USB:
        return "USB";
    case ESP_RST_JTAG:
        return "JTAG";
    case ESP_RST_EFUSE:
        return "eFuse error";
    case ESP_RST_PWR_GLITCH:
        return "power glitch";
    case ESP_RST_CPU_LOCKUP:
        return "CPU lockup";
    }
    return "unmapped";
}

static void log_startup()
{
    const esp_reset_reason_t reset_reason = esp_reset_reason();

    ESP_LOGI(TAG, "M5NanoH2 Modular Matter Sensor");
    ESP_LOGI(TAG, "Firmware version: 1.0.0");
    ESP_LOGI(TAG, "ESP-IDF version: %s", esp_get_idf_version());
    ESP_LOGI(TAG, "Reset reason: %s (%d); Matter GeneralDiagnostics maps brownout/power-on/software/watchdog where supported",
             reset_reason_name(reset_reason), static_cast<int>(reset_reason));
    ESP_LOGI(TAG, "Free heap: %u bytes", static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DEFAULT)));
#if CONFIG_USE_MINIMAL_MDNS
    ESP_LOGI(TAG, "Matter DNS-SD backend: minimal mDNS");
#else
    ESP_LOGI(TAG, "Matter DNS-SD backend: platform/OpenThread SRP");
#endif
}

extern "C" void app_main()
{
    log_startup();

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGE(TAG, "NVS init failed because storage needs erase: %s (%d)", esp_err_to_name(err), err);
    }
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "NVS init failed: %s (%d)", esp_err_to_name(err), err));

    err = s_rgb.init();
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "RGB LED init failed: %s (%d)", esp_err_to_name(err), err));

#if CONFIG_CUSTOM_DEVICE_INSTANCE_INFO_PROVIDER
    esp_matter::set_custom_device_instance_info_provider(&s_device_identity_provider);
#endif

    err = s_env_provider.init();
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "ENV-III provider init failed: %s (%d)", esp_err_to_name(err),
                                                 err));

#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
    err = s_soil_provider.init();
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Demo soil provider init failed: %s (%d)", esp_err_to_name(err),
                                                 err));
#endif

    node::config_t node_config;
    node_t *node = node::create(&node_config, app_attribute_update_cb, app_identification_cb);
    ABORT_APP_ON_FAILURE(node != nullptr, ESP_LOGE(TAG, "Matter node creation failed"));

    err = s_env_endpoints.create_endpoints(node, &s_env_provider);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "ENV-III endpoint creation failed"));

#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
    err = s_soil_endpoint.create_endpoint(node, &s_soil_provider);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Demo soil endpoint creation failed"));
#endif

    err = s_switch_endpoint.create_endpoint(node);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Switch endpoint creation failed"));

    err = s_power_source_endpoint.create_root_clusters(node);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Power source root cluster creation failed"));

    err = add_time_synchronization(node);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Time synchronization root cluster creation failed"));

    err = add_optional_root_diagnostics(node);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Root diagnostics cluster creation failed"));

    ABORT_APP_ON_FAILURE(s_button.init(&s_switch_listener), ESP_LOGE(TAG, "Button input init failed"));

#if CHIP_DEVICE_CONFIG_ENABLE_THREAD
    esp_openthread_platform_config_t config = {
        .radio_config = ESP_OPENTHREAD_DEFAULT_RADIO_CONFIG(),
        .host_config = ESP_OPENTHREAD_DEFAULT_HOST_CONFIG(),
        .port_config = ESP_OPENTHREAD_DEFAULT_PORT_CONFIG(),
    };
    set_openthread_platform_config(&config);
#endif

    err = esp_matter::start(app_event_cb);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Matter start failed: %s (%d)", esp_err_to_name(err), err));

    s_commissioning.log_status("startup");

    err = s_env_endpoints.start(&s_env_provider);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "ENV-III sampler start failed: %s (%d)", esp_err_to_name(err),
                                                 err));

#if CONFIG_MINIMATTER_ENABLE_DEMO_SOIL_SENSOR
    err = s_soil_endpoint.start(&s_soil_provider);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Demo soil sampler start failed: %s (%d)", esp_err_to_name(err),
                                                 err));
#endif
}
