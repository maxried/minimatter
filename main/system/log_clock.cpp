#include "log_clock.h"

#include <esp_log.h>
#include <esp_timer.h>

#include <atomic>
#include <ctime>
#include <sys/time.h>

static const char *TAG = "time_log";
static constexpr uint64_t kPeriodicTimeLogIntervalUs = 10ULL * 60ULL * 1000000ULL;

static std::atomic<bool> s_has_seen_time_sync(false);
static esp_timer_handle_t s_periodic_timer = nullptr;

static void log_current_utc(const char *reason)
{
    timeval tv;
    gettimeofday(&tv, nullptr);

    tm utc;
    gmtime_r(&tv.tv_sec, &utc);

    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ", &utc);
    ESP_LOGI(TAG, "Current UTC time (%s): %s", reason, stamp);
}

static void periodic_time_log_callback(void *)
{
    log_current_utc("periodic heartbeat");
}

bool LogClock::mark_time_sync_received()
{
    const bool was_already_synced = s_has_seen_time_sync.exchange(true, std::memory_order_acq_rel);
    log_current_utc(was_already_synced ? "time sync refresh" : "first time sync");
    start_periodic_time_log();
    return !was_already_synced;
}

void LogClock::start_periodic_time_log()
{
    if (!s_periodic_timer) {
        const esp_timer_create_args_t timer_args = {
            .callback = periodic_time_log_callback,
            .arg = nullptr,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "utc_log",
            .skip_unhandled_events = true,
        };
        const esp_err_t err = esp_timer_create(&timer_args, &s_periodic_timer);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Failed to create periodic UTC log timer: %s (%d)", esp_err_to_name(err), err);
            return;
        }
    }

    if (!esp_timer_is_active(s_periodic_timer)) {
        const esp_err_t err = esp_timer_start_periodic(s_periodic_timer, kPeriodicTimeLogIntervalUs);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Failed to start periodic UTC log timer: %s (%d)", esp_err_to_name(err), err);
        }
    }
}
