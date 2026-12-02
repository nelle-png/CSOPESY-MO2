// Scheduler.cpp  (Role D)
#include "Scheduler.h"

#include <algorithm>
#include <chrono>

Scheduler::Scheduler(int numCPU, bool isRR, int quantum, int delayPerExec,
                     IMemoryManager* mem, std::uint64_t maxConcurrent)
    : numCPU(std::max(1, numCPU)),
      isRR(isRR),
      quantum(std::max(1, quantum)),
      delayPerExec(std::max(0, delayPerExec)),
      mem_(mem),
      maxConcurrent_(maxConcurrent) {
    cores.resize(static_cast<std::size_t>(this->numCPU));
}

Scheduler::~Scheduler() {
    stop();
}

void Scheduler::setMemoryManager(IMemoryManager* mem, std::uint64_t maxConcurrent) {
    std::lock_guard<std::mutex> lock(mtx);
    mem_ = mem;
    maxConcurrent_ = maxConcurrent;
}

void Scheduler::addProcess(std::shared_ptr<Process> process) {
    if (!process) return;
    std::lock_guard<std::mutex> lock(mtx);
    processByName_[process->getName()] = process;
    if (process->isDone()) {
        if (mem_) mem_->destroyAddressSpace(process->getId());
        finished.push_back(std::move(process));
    } else {
        readyQueue.push_back(std::move(process));
    }
}

void Scheduler::assignCores() {
    std::size_t busy = static_cast<std::size_t>(countBusyCores());
    std::size_t limit = cores.size();
    if (maxConcurrent_ > 0) {
        limit = std::min<std::size_t>(limit, static_cast<std::size_t>(maxConcurrent_));
    }

    for (std::size_t i = 0; i < cores.size() && busy < limit; ++i) {
        Core& core = cores[i];
        if (core.proc == nullptr && !readyQueue.empty()) {
            core.proc = std::move(readyQueue.front());
            readyQueue.pop_front();
            core.proc->assignCore(static_cast<int>(i));
            core.quantumUsed = 0;

            auto it = savedDelay.find(core.proc);
            if (it != savedDelay.end()) {
                core.delayLeft = it->second;
                savedDelay.erase(it);
            } else {
                core.delayLeft = 0;
            }
            ++busy;
        }
    }
}

void Scheduler::runOneTick(std::unique_lock<std::mutex>& lock) {
    const std::uint64_t currentTick = static_cast<std::uint64_t>(tick);

    for (std::size_t t = 0; t < sleeping.size();) {
        if (!sleeping[t]->isSleeping(currentTick)) {
            readyQueue.push_back(std::move(sleeping[t]));
            sleeping.erase(sleeping.begin() + static_cast<std::ptrdiff_t>(t));
        } else {
            ++t;
        }
    }

    assignCores();

    std::uint64_t activeNow = static_cast<std::uint64_t>(countBusyCores());
    std::uint64_t idleNow = static_cast<std::uint64_t>(numCPU) - activeNow;

    coresDone = 0;
    goTick = tick;
    cvGo.notify_all();
    cvDone.wait(lock, [&] { return coresDone == numCPU; });

    activeCpuTicks_ += activeNow;
    idleCpuTicks_ += idleNow;
    totalCpuTicks_ += static_cast<std::uint64_t>(numCPU);

    for (Core& core : cores) {
        if (core.proc != nullptr && core.proc->isDone()) {
            core.proc->releaseCore();
            if (mem_) mem_->destroyAddressSpace(core.proc->getId());
            finished.push_back(std::move(core.proc));
            core.proc = nullptr;
            core.quantumUsed = 0;
            core.delayLeft = 0;
        } else if (core.proc != nullptr && core.proc->isSleeping(currentTick)) {
            core.proc->releaseCore();
            sleeping.push_back(std::move(core.proc));
            core.proc = nullptr;
            core.quantumUsed = 0;
            core.delayLeft = 0;
        } else if (core.proc != nullptr && isRR && core.quantumUsed >= quantum && !readyQueue.empty()) {
            core.proc->releaseCore();
            if (core.delayLeft > 0) {
                savedDelay[core.proc] = core.delayLeft;
            }
            readyQueue.push_back(std::move(core.proc));
            core.proc = nullptr;
            core.quantumUsed = 0;
            core.delayLeft = 0;
        }
    }

    assignCores();
    ++tick;
}

void Scheduler::loop() {
    while (running) {
        {
            std::unique_lock<std::mutex> lock(mtx);
            if (!running) break;
            runOneTick(lock);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void Scheduler::start() {
    if (running.exchange(true)) return;
    for (int i = 0; i < numCPU; ++i) {
        coreThreads.emplace_back(&Scheduler::coreWorker, this, i);
    }
    schedulerThread = std::thread(&Scheduler::loop, this);
}

void Scheduler::stop() {
    {
        std::lock_guard<std::mutex> lock(mtx);
        running = false;
    }
    if (schedulerThread.joinable()) {
        schedulerThread.join();
    }
    cvGo.notify_all();
    for (std::thread& t : coreThreads) {
        if (t.joinable()) {
            t.join();
        }
    }
    coreThreads.clear();
}

void Scheduler::runCore(Core& core, std::int64_t currentTick) {
    if (core.proc != nullptr) {
        if (core.delayLeft > 0) {
            core.delayLeft--;
        } else {
            const std::uint64_t uTick = static_cast<std::uint64_t>(currentTick);
            if (mem_) {
                StepResult res = core.proc->step(mem_, uTick);
                if (res != StepResult::PageFault) {
                    core.delayLeft = delayPerExec;
                }
            } else {
                core.proc->executeStep(uTick);
                core.delayLeft = delayPerExec;
            }
        }
        core.quantumUsed++;
    }
}

void Scheduler::coreWorker(int id) {
    std::int64_t lastTick = -1;
    while (true) {
        std::unique_lock<std::mutex> lock(mtx);
        cvGo.wait(lock, [&] { return goTick != lastTick || !running; });

        if (goTick == lastTick) {
            return;
        }
        lastTick = goTick;
        std::int64_t currentTick = lastTick;

        lock.unlock();
        runCore(cores[static_cast<std::size_t>(id)], currentTick);
        lock.lock();

        coresDone++;
        if (coresDone == numCPU) {
            cvDone.notify_one();
        }
    }
}

int Scheduler::countBusyCores() const {
    int count = 0;
    for (const Core& core : cores) {
        if (core.proc != nullptr) {
            ++count;
        }
    }
    return count;
}

int Scheduler::getCoresUsed() {
    std::lock_guard<std::mutex> lock(mtx);
    return countBusyCores();
}

int Scheduler::getCoresAvailable() {
    std::lock_guard<std::mutex> lock(mtx);
    return numCPU - countBusyCores();
}

std::int64_t Scheduler::getTick() {
    std::lock_guard<std::mutex> lock(mtx);
    return tick;
}

int Scheduler::getCpuUsage() {
    std::lock_guard<std::mutex> lock(mtx);
    return countBusyCores() * 100 / numCPU;
}

CpuStats Scheduler::getCpuStats() {
    std::lock_guard<std::mutex> lock(mtx);
    CpuStats s;
    s.numCpu = numCPU;
    s.coresUsed = countBusyCores();
    s.coresAvailable = numCPU - s.coresUsed;
    s.cpuUtilization = s.coresUsed * 100 / numCPU;
    s.ticks = static_cast<std::uint64_t>(tick);
    s.idleCpuTicks = idleCpuTicks_;
    s.activeCpuTicks = activeCpuTicks_;
    s.totalCpuTicks = totalCpuTicks_;
    return s;
}

ProcessInfo Scheduler::makeProcessInfo(const std::shared_ptr<Process>& proc, int coreId) {
    ProcessInfo info;
    info.pid = proc->getId();
    info.name = proc->getName();
    info.coreId = coreId;
    info.done = proc->getInstructionsDone();
    info.total = proc->getTotalInstructions();
    info.memBytes = proc->getMemBytes();
    info.violated = proc->isViolated();
    info.createdAt = proc->getCreatedAt();
    return info;
}

std::vector<ProcessInfo> Scheduler::getRunningProcesses() {
    std::lock_guard<std::mutex> lock(mtx);
    std::vector<ProcessInfo> result;
    for (std::size_t i = 0; i < cores.size(); ++i) {
        if (cores[i].proc != nullptr) {
            result.push_back(makeProcessInfo(cores[i].proc, static_cast<int>(i)));
        }
    }
    return result;
}

std::vector<ProcessInfo> Scheduler::getFinishedProcesses() {
    std::lock_guard<std::mutex> lock(mtx);
    std::vector<ProcessInfo> result;
    result.reserve(finished.size());
    for (const auto& proc : finished) {
        result.push_back(makeProcessInfo(proc, -1));
    }
    return result;
}

SchedulerSnapshot Scheduler::getSnapshot() {
    std::lock_guard<std::mutex> lock(mtx);
    SchedulerSnapshot snapshot;
    snapshot.tick = tick;
    snapshot.coresUsed = countBusyCores();
    snapshot.coresAvailable = numCPU - snapshot.coresUsed;
    snapshot.cpuUsage = snapshot.coresUsed * 100 / numCPU;
    snapshot.idleCpuTicks = idleCpuTicks_;
    snapshot.activeCpuTicks = activeCpuTicks_;
    snapshot.totalCpuTicks = totalCpuTicks_;

    for (std::size_t i = 0; i < cores.size(); ++i) {
        if (cores[i].proc != nullptr) {
            snapshot.runningProcesses.push_back(makeProcessInfo(cores[i].proc, static_cast<int>(i)));
        }
    }
    snapshot.finishedProcesses.reserve(finished.size());
    for (const auto& proc : finished) {
        snapshot.finishedProcesses.push_back(makeProcessInfo(proc, -1));
    }
    snapshot.readyProcesses.reserve(readyQueue.size());
    for (const auto& proc : readyQueue) {
        snapshot.readyProcesses.push_back(makeProcessInfo(proc, -1));
    }
    snapshot.sleepingProcesses.reserve(sleeping.size());
    for (const auto& proc : sleeping) {
        snapshot.sleepingProcesses.push_back(makeProcessInfo(proc, -1));
    }

    return snapshot;
}

std::shared_ptr<Process> Scheduler::findProcess(const std::string& name) {
    std::lock_guard<std::mutex> lock(mtx);
    auto it = processByName_.find(name);
    return it == processByName_.end() ? nullptr : it->second;
}
