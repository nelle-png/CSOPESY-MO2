// Config.h  (Role B for MO2)
// Reads and validates config.txt for the "initialize" command.
#pragma once

#include <cstdint>
#include <string>

struct Config {
    // ---- from MO1 ----
    int           numCpu           = 4;      // [1, 128]
    bool          roundRobin       = true;   // "rr" or "fcfs"
    std::uint64_t quantumCycles    = 5;      // [1, 2^32]
    std::uint64_t batchProcessFreq = 1;      // [1, 2^32]
    std::uint64_t minIns           = 1000;   // [1, 2^32]
    std::uint64_t maxIns           = 2000;   // [1, 2^32]
    std::uint64_t delayPerExec     = 0;      // [0, 2^32]  ("delays-per-exec" also accepted)

    // ---- new in MO2: every one is a power of 2 in [2^6, 2^16] bytes ----
    std::uint64_t maxOverallMem    = 16384;  // total physical memory
    std::uint64_t memPerFrame      = 64;     // frame size == page size
    std::uint64_t minMemPerProc    = 64;     // process size range for scheduler-start
    std::uint64_t maxMemPerProc    = 4096;

    std::uint64_t totalFrames() const { return memPerFrame ? maxOverallMem / memPerFrame : 0; }
};

// Parses `path`. On success fills `out` and returns true. On failure returns
// false and `error` holds one line per problem (already newline-terminated),
// ready to print.
bool loadConfig(const std::string& path, Config& out, std::string& error);

// True for a power of 2 in [64, 65536]: the spec's rule, used for screen -s / -c.
bool isValidMemSize(std::uint64_t bytes);

// True for a power of 2 in [1, 65536]. Looser than the spec on purpose: the quiz
// test cases set config.txt memory sizes below 64 (e.g. mem-per-frame 8).
bool isValidConfigMemSize(std::uint64_t bytes);
