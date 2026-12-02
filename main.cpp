// main.cpp - the real entry point; wires every role together.
//
// Build:  see README.txt  (add InstructionParser.cpp, ProcessFactory.cpp, ScreenCommands.cpp)
#include "BatchGenerator.h"
#include "Config.h"
#include "Console.h"
#include "ProcessFactory.h"
#include "Report.h"
#include "Scheduler.h"
#include "DemandPagingManager.h"

#include <algorithm>
#include <climits>
#include <iostream>
#include <memory>

int main() {
    // Declaration order matters: gen is destroyed before sched, and sched before mem,
    // so no core thread can touch memory after it is gone.
    Config cfg;
    // TODO (Role A): Change to std::unique_ptr<DemandPagingManager> mem so hooks
    // can call mem->stats() to read MemStats for `process-smi` and `vmstat`.
    std::unique_ptr<IMemoryManager> mem;
    std::unique_ptr<Scheduler> sched;
    std::unique_ptr<BatchGenerator> gen;

    ConsoleHooks h;

    h.initialize = [&]() -> bool {
        std::string err;
        if (!loadConfig("config.txt", cfg, err)) {
            std::cout << err << "\n";
            return false;
        }
        mem = std::make_unique<DemandPagingManager>(cfg.maxOverallMem, cfg.memPerFrame);

        auto cap = [](std::uint64_t v) { return static_cast<int>(std::min<std::uint64_t>(v, INT_MAX)); };
        sched = std::make_unique<Scheduler>(cfg.numCpu, cfg.roundRobin,
                                            cap(cfg.quantumCycles), cap(cfg.delayPerExec),
                                            mem.get(), cfg.totalFrames());
        sched->start();
        gen = std::make_unique<BatchGenerator>(*sched, cfg, mem.get());
        return true;
    };

    // Used by screen -s and screen -c (Role B makes the process, this hands it to C and D).
    h.submitProcess = [&](std::shared_ptr<Process> p) {
        if (!mem->createAddressSpace(p->getId(), p->getMemBytes())) return false;
        p->attachMemory(mem.get());
        sched->addProcess(p);
        return true;
    };

    h.getConfig = [&] { return cfg; };

    h.findProcess = [&](const std::string& name) { return sched->findProcess(name); };

    h.schedulerStart = [&] {
        if (gen->start()) std::cout << "Scheduler started: generating a process every "
                                    << cfg.batchProcessFreq << " CPU tick(s).\n\n";
        else std::cout << "Scheduler is already generating processes.\n\n";
    };
    h.schedulerStop = [&] {
        if (gen->stop()) std::cout << "Scheduler stopped generating processes.\n\n";
        else std::cout << "Scheduler is not running.\n\n";
    };

    h.screenLs = [&] { std::cout << buildReport(*sched) << "\n"; };

    h.reportUtil = [&] {
        std::string path = saveReport(*sched);
        if (path.empty()) std::cout << "Could not write csopesy-log.txt.\n\n";
        else std::cout << "Report generated at " << path << "!\n\n";
    };

    // TODO (Role A): Wire h.processSmi and h.vmstat here using:
    //   - sched->getCpuStats() (CpuStats: cpuUtilization, idleCpuTicks, activeCpuTicks, totalCpuTicks)
    //   - sched->getRunningProcesses() (ProcessInfo: pid, name, memBytes)
    //   - mem->stats() (MemStats: totalMemory, usedMemory, freeMemory, pagesPagedIn, pagesPagedOut, residentBytes)

    Console(std::move(h)).run();
}
