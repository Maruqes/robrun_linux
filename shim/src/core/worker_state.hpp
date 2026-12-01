#pragma once

#include <cstddef>

namespace shim_workers {

// The registry lock lives in the Windows wrapper. Keeping the state machine
// platform-free lets the host suite prove that shutdown rejects new work and
// waits for every worker that had already started.
class State {
public:
    bool try_begin() {
        if (shutting_down_) return false;
        ++active_;
        return true;
    }

    void end() {
        if (active_ != 0) --active_;
    }

    bool begin_shutdown() {
        if (shutting_down_) return false;
        shutting_down_ = true;
        return active_ == 0;
    }

    bool idle() const { return active_ == 0; }
    bool shutting_down() const { return shutting_down_; }

private:
    std::size_t active_ = 0;
    bool shutting_down_ = false;
};

}  // namespace shim_workers
