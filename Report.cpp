// Report.cpp  (Role D)
#include "Report.h"

#include <filesystem>
#include <fstream>
#include <sstream>

std::string buildReport(Scheduler& sched) {
    SchedulerSnapshot snap = sched.getSnapshot();

    std::ostringstream o;
    o << "CPU utilization: " << snap.cpuUsage << "%\n"
      << "Cores used: " << snap.coresUsed << "\n"
      << "Cores available: " << snap.coresAvailable << "\n\n"
      << "----------------------------------------\n"
      << "Running processes:\n";
    for (const ProcessInfo& p : snap.runningProcesses)
        o << p.name << "  (" << p.createdAt << ")  Core: " << p.coreId << "  "
          << p.done << " / " << p.total << "\n";
    o << "\nFinished processes:\n";
    for (const ProcessInfo& p : snap.finishedProcesses)
        o << p.name << "  (" << p.createdAt << ")  "
          << (p.violated ? "Terminated (memory violation)" : "Finished") << "  "
          << p.done << " / " << p.total << "\n";
    o << "\nReady processes:\n";
    for (const ProcessInfo& p : snap.readyProcesses)
        o << p.name << "  (" << p.createdAt << ")  Ready  "
          << p.done << " / " << p.total << "\n";
    o << "\nSleeping processes:\n";
    for (const ProcessInfo& p : snap.sleepingProcesses)
        o << p.name << "  (" << p.createdAt << ")  Sleeping  "
          << p.done << " / " << p.total << "\n";
    o << "----------------------------------------\n";
    return o.str();
}

std::string saveReport(Scheduler& sched, const std::string& file) {
    std::ofstream out(file, std::ios::trunc);
    if (!out) return "";
    out << buildReport(sched);
    out.close();
    std::error_code ec;
    auto abs = std::filesystem::absolute(file, ec);
    return ec ? file : abs.string();
}
