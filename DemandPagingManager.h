#pragma once
// DemandPagingManager.h  (Role C)
// Pure demand paging with FIFO replacement. Page size == frame size.
// Every public method locks mutex_; private helpers assume it is already held.

#include "IMemoryManager.h"
#include "MemStats.h"

#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class DemandPagingManager : public IMemoryManager {
public:
    static constexpr const char* kBackingStoreFile = "csopesy-backing-store.txt";

    DemandPagingManager(std::uint64_t maxOverallMem, std::uint64_t memPerFrame);
    ~DemandPagingManager() override;

    bool createAddressSpace(int pid, std::uint32_t bytes) override;
    void destroyAddressSpace(int pid) override;
    MemResult touch(int pid, std::uint32_t address) override;
    MemResult read(int pid, std::uint32_t address, std::uint16_t& out) override;
    MemResult write(int pid, std::uint32_t address, std::uint16_t value) override;
    void endInstruction(int pid) override;

    MemStats stats() const;      // for vmstat / process-smi
    void flushBackingStore();    // write the backing-store file now

private:
    struct PageEntry {
        bool resident = false;
        int  frame    = -1;
    };

    struct AddressSpace {
        std::uint32_t bytes = 0;
        std::vector<PageEntry> pages;   // page table
        // Livelock fix: pages already faulted on since the last successful read/write.
        // If one is evicted before the retry, it is reloaded without another fault.
        std::unordered_set<std::uint32_t> ticket;
    };

    struct Frame {
        bool used = false;
        int pid = -1;
        std::uint32_t page = 0;
    };

    using PageKey = std::pair<int, std::uint32_t>;   // (pid, page)

    std::uint32_t frameSize_;
    std::uint32_t numFrames_;
    std::vector<std::uint8_t> ram_;
    std::vector<Frame> frames_;
    std::vector<int> freeFrames_;
    std::deque<int> fifo_;                           // oldest load at front
    std::unordered_map<int, AddressSpace> spaces_;
    std::map<PageKey, std::vector<std::uint8_t>> backingStore_;

    std::uint64_t pagedIn_ = 0;
    std::uint64_t pagedOut_ = 0;

    bool backingStoreDirty_ = false;
    std::chrono::steady_clock::time_point lastFileWrite_{};

    mutable std::mutex mutex_;

    std::uint32_t pageOf(std::uint32_t address) const { return address / frameSize_; }
    std::uint32_t offsetOf(std::uint32_t address) const { return address % frameSize_; }
    std::uint8_t* frameData(int frame) { return &ram_[static_cast<std::size_t>(frame) * frameSize_]; }
    std::uint8_t& byteAt(AddressSpace& as, std::uint32_t address);   // page must be resident

    void saveToBackingStore(int frame);
    void loadFromBackingStore(int pid, std::uint32_t page, int frame);
    void writeBackingStoreFile(bool force);

    int getFrame();                                   // free frame, or evicts the FIFO victim
    void evict(int frame);
    void handlePageFault(int pid, std::uint32_t page);
    MemResult ensureResident(int pid, std::uint32_t address, std::uint32_t len);
};
