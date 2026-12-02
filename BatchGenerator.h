// BatchGenerator.h  (Role D)
// scheduler-start / scheduler-stop: every batch-process-freq CPU ticks, one new
// process (p01, p02, ...) is created via makeRandomProcess(), registered with the
// memory manager, and queued into the scheduler.
#pragma once

#include "Config.h"
#include "IMemoryManager.h"
#include "Scheduler.h"

#include <atomic>
#include <thread>

class BatchGenerator {
public:
    BatchGenerator(Scheduler& sched, const Config& cfg, IMemoryManager* mem = nullptr)
        : sched_(sched), cfg_(cfg), mem_(mem) {}
    ~BatchGenerator() { stop(); }

    bool start();                  // false if already running
    bool stop();                   // false if not running
    bool isRunning() const { return running_; }

private:
    void loop();

    Scheduler& sched_;
    Config cfg_;
    IMemoryManager* mem_ = nullptr;
    std::atomic<bool> running_{false};
    std::thread thread_;
    int nextNumber_ = 1;           // names continue across stop/start: p01, p02, ...
};
