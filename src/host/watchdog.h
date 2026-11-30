#pragma once
/*
 * Debug runs: a background thread that reports when the main thread is stuck inside a single guest call (a retry
 * loop after a failed allocation, or a busy-wait on a flag a disabled worker thread would have set).
 */
#include <atomic>
#include <memory>
#include <stdint.h>
#include <thread>
#include "runtime/dynarmic_host.h"

class Watchdog {
public:
    ~Watchdog() { stop(); }
    void start(dynarmic_host_t *host);
    void frame_started(uint32_t frame) { frame_.store(frame, std::memory_order_relaxed); }
    void stop();

private:
    std::atomic<bool> running_{false};
    std::atomic<uint32_t> frame_{0};
    std::unique_ptr<std::thread> thread_;
};
