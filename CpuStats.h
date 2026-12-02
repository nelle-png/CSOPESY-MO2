#pragma once
// CpuStats.h  (Role D) - CPU and tick snapshot for vmstat / process-smi.

#include <cstdint>

struct CpuStats {
    int numCpu = 0;
    int coresUsed = 0;
    int coresAvailable = 0;
    int cpuUtilization = 0;            // percentage [0, 100]

    std::uint64_t ticks = 0;           // scheduler loop ticks
    std::uint64_t idleCpuTicks = 0;    // total core-ticks spent idle
    std::uint64_t activeCpuTicks = 0;  // total core-ticks spent active
    std::uint64_t totalCpuTicks = 0;   // idleCpuTicks + activeCpuTicks
};
