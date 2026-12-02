// BatchGenerator.cpp  (Role D)
#include "BatchGenerator.h"

#include "ProcessFactory.h"

#include <chrono>
#include <cstdio>

bool BatchGenerator::start() {
    if (running_) return false;
    if (thread_.joinable()) thread_.join();
    running_ = true;
    thread_ = std::thread(&BatchGenerator::loop, this);
    return true;
}

bool BatchGenerator::stop() {
    bool was = running_.exchange(false);
    if (thread_.joinable()) thread_.join();
    return was;
}

void BatchGenerator::loop() {
    std::int64_t lastSpawn = sched_.getTick();
    while (running_) {
        std::int64_t now = sched_.getTick();
        if (now - lastSpawn >= static_cast<std::int64_t>(cfg_.batchProcessFreq)) {
            lastSpawn = now;

            // Next free name; skip any a user already took with "screen -s" / "screen -c".
            std::string name;
            do {
                char buf[16];
                std::snprintf(buf, sizeof buf, "p%02d", nextNumber_++);
                name = buf;
            } while (sched_.findProcess(name));

            auto proc = makeRandomProcess(name, cfg_);
            if (mem_) {
                if (!mem_->createAddressSpace(proc->getId(), proc->getMemBytes())) {
                    continue;
                }
                proc->attachMemory(mem_);
            }
            sched_.addProcess(std::move(proc));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}
