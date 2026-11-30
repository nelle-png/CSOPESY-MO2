#pragma once
// StubMemoryManager.h  -- TEST AID ONLY, not the real memory manager (that is Role C).
// Flat memory so Part B can be run and tested alone. With simulateFaults on, the first
// touch of every page returns PageFault once, to exercise the "restart the instruction" path.

#include "IMemoryManager.h"

#include <mutex>
#include <unordered_map>
#include <unordered_set>

class StubMemoryManager : public IMemoryManager {
public:
    explicit StubMemoryManager(std::uint32_t pageSize = 64, bool simulateFaults = false)
        : pageSize_(pageSize), simulateFaults_(simulateFaults) {}

    bool createAddressSpace(int pid, std::uint32_t bytes) override {
        std::lock_guard<std::mutex> l(m_);
        spaces_[pid].bytes = bytes;
        return true;
    }
    void destroyAddressSpace(int pid) override {
        std::lock_guard<std::mutex> l(m_);
        spaces_.erase(pid);
    }
    MemResult touch(int pid, std::uint32_t address) override {
        std::lock_guard<std::mutex> l(m_);
        return access(pid, address);
    }
    MemResult read(int pid, std::uint32_t address, std::uint16_t& out) override {
        std::lock_guard<std::mutex> l(m_);
        MemResult r = access(pid, address);
        if (r != MemResult::Ok) return r;
        auto& cells = spaces_[pid].cells;
        auto it = cells.find(address);
        out = (it == cells.end()) ? 0 : it->second;
        return r;
    }
    MemResult write(int pid, std::uint32_t address, std::uint16_t value) override {
        std::lock_guard<std::mutex> l(m_);
        MemResult r = access(pid, address);
        if (r == MemResult::Ok) spaces_[pid].cells[address] = value;
        return r;
    }

private:
    struct Space {
        std::uint32_t bytes = 0;
        std::unordered_map<std::uint32_t, std::uint16_t> cells;
        std::unordered_set<std::uint32_t> residentPages;
    };
    MemResult access(int pid, std::uint32_t address) {
        auto it = spaces_.find(pid);
        if (it == spaces_.end() || address >= it->second.bytes) return MemResult::Invalid;
        if (simulateFaults_ && it->second.residentPages.insert(address / pageSize_).second)
            return MemResult::PageFault;
        return MemResult::Ok;
    }
    std::mutex m_;
    std::unordered_map<int, Space> spaces_;
    std::uint32_t pageSize_;
    bool simulateFaults_;
};
