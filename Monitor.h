#pragma once

#include "CpuStats.h"
#include "MemStats.h"
#include "Scheduler.h"

// Summary view of CPU util, memory usage, running procwesses, and memory each of them is currently holding in physical frames
std::string formatProcessSmi(const CpuStats& cpu, const MemStats& mem, const std::vector<ProcessInfo>& running);

// Detailed view of total/used/free memory in bytes, idle/active/total CPU ticks
std::string formatVmstat(const CpuStats& cpu, const MemStats& mem);