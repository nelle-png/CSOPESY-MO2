#pragma once
// MemStats.h  (Role C) - memory snapshot for vmstat / process-smi. All sizes in bytes.

#include <cstdint>
#include <map>

struct MemStats {
    std::uint64_t totalMemory = 0;
    std::uint64_t usedMemory  = 0;   // bytes in occupied frames
    std::uint64_t freeMemory  = 0;

    std::uint64_t pagesPagedIn  = 0;
    std::uint64_t pagesPagedOut = 0;

    std::uint64_t frameSize   = 0;
    std::uint64_t totalFrames = 0;
    std::uint64_t usedFrames  = 0;

    // Live processes only (pid -> bytes).
    std::map<int, std::uint64_t> residentBytes;   // in physical memory now
    std::map<int, std::uint64_t> allocatedBytes;  // requested size
};
