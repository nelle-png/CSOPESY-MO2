// main.cpp - the real entry point; wires every role together.
//
// Build:  see README.txt
#include "BatchGenerator.h"
#include "Config.h"
#include "Console.h"
#include "DemandPagingManager.h"
#include "ProcessFactory.h"
#include "Report.h"
#include "Scheduler.h"

#include <algorithm>
#include <climits>
#include <iomanip>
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

    // [MO2, Role A] Main-menu process-smi and vmstat using CpuStats (D) and MemStats (C).
    h.processSmi = [&] {
        CpuStats cpu = sched->getCpuStats();
        MemStats ms = mem->stats();
        std::vector<ProcessInfo> running = sched->getRunningProcesses();
        std::uint64_t memUtil = ms.totalMemory ? (ms.usedMemory * 100 / ms.totalMemory) : 0;

        std::cout << "--------------------------------------------\n"
                  << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n"
                  << "--------------------------------------------\n"
                  << "CPU-Util: " << cpu.cpuUtilization << "%\n"
                  << "Memory Usage: " << ms.usedMemory << "B / " << ms.totalMemory << "B\n"
                  << "Memory Util: " << memUtil << "%\n\n"
                  << "============================================\n"
                  << "Running processes and memory usage:\n"
                  << "--------------------------------------------\n";
        for (const ProcessInfo& p : running) {
            auto it = ms.residentBytes.find(p.pid);
            std::uint64_t procMem = (it != ms.residentBytes.end()) ? it->second : 0;
            std::cout << p.name << " " << procMem << "B\n";
        }
        std::cout << "--------------------------------------------\n\n";
    };

    h.vmstat = [&] {
        CpuStats cpu = sched->getCpuStats();
        MemStats ms = mem->stats();

        std::cout << std::setw(12) << ms.totalMemory << " B total memory\n"
                  << std::setw(12) << ms.usedMemory << " B used memory\n"
                  << std::setw(12) << ms.freeMemory << " B free memory\n"
                  << std::setw(12) << cpu.idleCpuTicks << " idle cpu ticks\n"
                  << std::setw(12) << cpu.activeCpuTicks << " active cpu ticks\n"
                  << std::setw(12) << cpu.totalCpuTicks << " total cpu ticks\n"
                  << std::setw(12) << ms.pagesPagedIn << " num paged in\n"
                  << std::setw(12) << ms.pagesPagedOut << " num paged out\n\n";
    };

    Console(std::move(h)).run();
}
