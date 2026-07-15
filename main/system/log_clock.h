#pragma once

class LogClock {
public:
    bool mark_time_sync_received();

private:
    static void start_periodic_time_log();
};
