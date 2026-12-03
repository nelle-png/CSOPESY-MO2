// main.cpp - the real entry point; wires every role together.
//
// Build:  see README.md
#include "BatchGenerator.h"
#include "Config.h"
#include "Console.h"
#include "ProcessFactory.h"
#include "Report.h"
#include "Scheduler.h"
#include "DemandPagingManager.h"
#include "Monitor.h"

#include <algorithm>
#include <climits>
#include <iostream>
#include <memory>

int main() {
    // Declaration order matters: gen is destroyed before sched, and sched before mem,
    // so no core thread can touch memory after it is gone.
    Config cfg;
    
    std::unique_ptr<DemandPagingManager> mem;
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

    h.processSmi = [&] {
        // Every live process, not just the ones on a core: ready and sleeping
        // processes can still hold frames.
        SchedulerSnapshot snap = sched->getSnapshot();
        std::vector<ProcessInfo> live = snap.runningProcesses;
        live.insert(live.end(), snap.readyProcesses.begin(), snap.readyProcesses.end());
        live.insert(live.end(), snap.sleepingProcesses.begin(), snap.sleepingProcesses.end());
        std::cout << formatProcessSmi(sched->getCpuStats(), mem->stats(), live) << "\n";
    };
    
    h.vmstat = [&] {
        std::cout << formatVmstat(sched->getCpuStats(), mem->stats()) << "\n";
    };

    Console(std::move(h)).run();
}
