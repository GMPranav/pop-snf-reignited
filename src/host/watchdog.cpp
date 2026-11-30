#include "watchdog.h"

#include <chrono>
#include <stdio.h>

void Watchdog::start(dynarmic_host_t *host) {
    running_.store(true, std::memory_order_relaxed);
    thread_ = std::make_unique<std::thread>([this, host]() {
        const int kSampleMs = 2000;
        const int kPollMs = 200;
        uint32_t last_pc = 0, last_frame = 0;
        int stuck_ticks = 0;
        while (running_.load(std::memory_order_relaxed)) {
            // Sleep in short slices so shutdown isn't delayed by a full sample interval
            for (int waited = 0; waited < kSampleMs; waited += kPollMs) {
                std::this_thread::sleep_for(std::chrono::milliseconds(kPollMs));
                if (!running_.load(std::memory_order_relaxed)) return;
            }
            uint32_t frame = frame_.load(std::memory_order_relaxed);
            uint32_t pc = 0, lr = 0;
            dynarmic_host_last_call(host, &pc, &lr);
            // Only report stuck if NO frames have advanced AND the last host call has not changed
            if (frame == last_frame && pc != 0 && pc == last_pc) {
                stuck_ticks++;
                fprintf(stderr, "[WATCHDOG] guest PC hasn't advanced in ~%ds (stuck at frame %u): pc=0x%08X lr=0x%08X\n",
                        stuck_ticks * (kSampleMs / 1000), frame, pc, lr);
            } else {
                stuck_ticks = 0;
            }
            last_pc = pc;
            last_frame = frame;
        }
    });
}

void Watchdog::stop() {
    running_.store(false, std::memory_order_relaxed);
    if (thread_ && thread_->joinable()) thread_->join();
    thread_.reset();
}
