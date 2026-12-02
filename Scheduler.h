#pragma once
// Scheduler.h  (Role D) - CPU worker threads, FCFS / RR scheduling, tick counters.

#include "CpuStats.h"
#include "IMemoryManager.h"
#include "Process.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

struct Core {
    std::shared_ptr<Process> proc = nullptr;
    int quantumUsed = 0;
    int delayLeft = 0;
};

struct ProcessInfo {
    int pid = 0;
    std::string name;
    int coreId = -1;
    std::uint64_t done = 0;
    std::uint64_t total = 0;
    std::uint32_t memBytes = 0;
    bool violated = false;
    std::string createdAt;
};

struct SchedulerSnapshot {
    std::int64_t tick = 0;
    int coresUsed = 0;
    int coresAvailable = 0;
    int cpuUsage = 0;
    std::uint64_t idleCpuTicks = 0;
    std::uint64_t activeCpuTicks = 0;
    std::uint64_t totalCpuTicks = 0;
    std::vector<ProcessInfo> runningProcesses;
    std::vector<ProcessInfo> finishedProcesses;
    std::vector<ProcessInfo> readyProcesses;
    std::vector<ProcessInfo> sleepingProcesses;
};

class Scheduler {
public:
    Scheduler(int numCPU, bool isRR, int quantum, int delayPerExec,
              IMemoryManager* mem = nullptr, std::uint64_t maxConcurrent = 0);
    ~Scheduler();

    void setMemoryManager(IMemoryManager* mem, std::uint64_t maxConcurrent = 0);
    void addProcess(std::shared_ptr<Process> process);

    void start();
    void stop();

    int getCoresUsed();
    int getCoresAvailable();
    int getCpuUsage();
    std::int64_t getTick();
    CpuStats getCpuStats();

    std::vector<ProcessInfo> getRunningProcesses();
    std::vector<ProcessInfo> getFinishedProcesses();
    std::shared_ptr<Process> findProcess(const std::string& name);

    SchedulerSnapshot getSnapshot();

private:
    int numCPU = 1;
    bool isRR = false;
    int quantum = 1;
    int delayPerExec = 0;
    IMemoryManager* mem_ = nullptr;
    std::uint64_t maxConcurrent_ = 0;  // 0 = unlimited (up to numCPU)

    std::int64_t tick = 0;
    std::int64_t goTick = -1;
    int coresDone = 0;

    std::uint64_t idleCpuTicks_ = 0;
    std::uint64_t activeCpuTicks_ = 0;
    std::uint64_t totalCpuTicks_ = 0;

    std::vector<Core> cores;

    std::unordered_map<std::shared_ptr<Process>, int> savedDelay;
    std::unordered_map<std::string, std::shared_ptr<Process>> processByName_;
    std::deque<std::shared_ptr<Process>> readyQueue;
    std::vector<std::shared_ptr<Process>> finished;
    std::vector<std::shared_ptr<Process>> sleeping;
    std::vector<std::thread> coreThreads;

    std::atomic<bool> running{false};
    std::thread schedulerThread;
    std::mutex mtx;

    std::condition_variable cvGo;
    std::condition_variable cvDone;

    void runOneTick(std::unique_lock<std::mutex>& lock);
    void loop();
    void runCore(Core& core, std::int64_t currentTick);
    void coreWorker(int id);
    void assignCores();

    int countBusyCores() const;
    static ProcessInfo makeProcessInfo(const std::shared_ptr<Process>& proc, int coreId);
};
