#include "Monitor.h"

#include <iomanip>
#include <sstream>

namespace{

    const std::string kDouble(48, '=');
    const std::string kSingle(48, '-');
    
    unsigned percent(std::uint64_t part, std::uint64_t whole){
        return whole == 0 ? 0u : static_cast<unsigned>((part * 100) / whole);
    }
}

std::string formatProcessSmi(const CpuStats& cpu, const MemStats& mem, const std::vector<ProcessInfo>& running){
    std::ostringstream out;
    out << kDouble << "\n"
        << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n"
        << kDouble << "\n\n"
        << "CPU-Util: " << cpu.cpuUtilization << "%\n"
        << "Memory Usage: " << mem.usedMemory << "B / " << mem.totalMemory << "B\n"
        << "Memory Util: " << percent(mem.usedMemory, mem.totalMemory) << "%\n\n"
        << kDouble << "\n"
        << "Running processes and memory usage:\n"
        << kSingle << "\n";

    bool any = false;
    for(const ProcessInfo& p : running){
        auto it = mem.residentBytes.find(p.pid);
        std::uint64_t resident = (it == mem.residentBytes.end()) ? 0 : it->second;
        if(resident == 0) continue;   // no pages in physical memory
        out << std::left << std::setw(20) << p.name << resident << "B\n";
        any = true;
    }
    if(!any)
        out << "(none)\n";
    out << kSingle << "\n";
    return out.str();
}

std::string formatVmstat(const CpuStats& cpu, const MemStats& mem){
    std::ostringstream out;
    auto row = [&](std::uint64_t value, const char* label){
        out << std::right << std::setw(12) << value << " " << label << "\n";
    };
    row(mem.totalMemory,      "bytes total memory");
    row(mem.usedMemory,       "bytes used memory");
    row(mem.freeMemory,       "bytes free memory");
    row(cpu.idleCpuTicks,     "idle cpu ticks");
    row(cpu.activeCpuTicks,   "active cpu ticks");
    row(cpu.totalCpuTicks,    "total cpu ticks");
    row(mem.pagesPagedIn,     "pages paged in");
    row(mem.pagesPagedOut,    "pages paged out");
    return out.str();
}