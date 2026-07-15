#pragma once

class CommissioningStatusReporter {
public:
    void log_status(const char *reason);
    void log_status(const char *reason, bool setup_window_open);
};
