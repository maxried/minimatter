#pragma once

class SwitchInputProvider {
public:
    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void on_press() = 0;
        virtual void on_release(unsigned held_ms) = 0;
        virtual void on_factory_reset_warning() = 0;
        virtual void on_factory_reset_requested() = 0;
    };

    virtual ~SwitchInputProvider() = default;
    virtual bool init(Listener *listener) = 0;
};
