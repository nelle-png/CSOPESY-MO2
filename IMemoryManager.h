#pragma once
// IMemoryManager.h  (Role B defines, Role C implements)
// The contract between processes (B) and the memory manager (C).
// Agree on this header with C before anything else.

#include <cstdint>

// What one memory access came back as.
enum class MemResult : std::uint8_t {
    Ok,         // page is resident, access done
    PageFault,  // page was not in a frame; C is handling it. Caller retries the SAME instruction later.
    Invalid     // address outside the process's address space
};

// What one call to Process::step() did.
enum class StepResult : std::uint8_t {
    Executed,   // one instruction finished, more to go
    PageFault,  // instruction NOT executed (ip unchanged); step again later
    Sleeping,   // executed a SLEEP; process leaves the CPU
    Finished,   // executed the last instruction (or was already done)
    Violation   // bad address: process was killed
};

class IMemoryManager {
public:
    virtual ~IMemoryManager() = default;

    // Reserve a virtual address space of `bytes` (a power of 2 in [64, 65536]).
    // Page 0 of every process holds its symbol table. false = could not create.
    virtual bool createAddressSpace(int pid, std::uint32_t bytes) = 0;
    // Free the frames and the backing-store pages of `pid` (D calls this when isDone()).
    virtual void destroyAddressSpace(int pid) = 0;

    // Make the page containing `address` resident without reading data.
    // B uses touch(pid, 0) to make sure the symbol table is in memory.
    virtual MemResult touch(int pid, std::uint32_t address) = 0;

    // 16-bit access. B has already bounds-checked `address + 2 <= bytes`,
    // so C only reports Ok / PageFault (Invalid is a safety net).
    // An address that was never written reads as 0.
    virtual MemResult read(int pid, std::uint32_t address, std::uint16_t& out) = 0;
    virtual MemResult write(int pid, std::uint32_t address, std::uint16_t value) = 0;

    // [MO2] The instruction that just ran is done. Until this is called,
    // a page that already faulted once reloads without faulting again, so a
    // restarted instruction always makes progress.
    virtual void endInstruction(int /*pid*/) {}
};
