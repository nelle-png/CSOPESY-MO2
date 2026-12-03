// Role C self-test: DemandPagingManager alone, single thread.
// Build and run:
//   g++ -std=c++17 -pthread -Wall -I. tests/test_memory.cpp DemandPagingManager.cpp -o test_memory && ./test_memory
#include "DemandPagingManager.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; std::cout << "  FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

// More tries than this = livelock.
constexpr int kMaxTries = 10;

template <class Access>
static MemResult retry(Access access) {
    MemResult r = MemResult::PageFault;
    for (int i = 0; i < kMaxTries && r == MemResult::PageFault; ++i) r = access();
    return r;
}

// Mirrors Process::step: touch page 0, then access; restart on any fault.
static MemResult readLikeProcess(IMemoryManager& m, int pid, std::uint32_t addr, std::uint16_t& out) {
    for (int i = 0; i < kMaxTries; ++i) {
        if (m.touch(pid, 0) == MemResult::PageFault) continue;
        MemResult r = m.read(pid, addr, out);
        if (r != MemResult::PageFault) return r;
    }
    return MemResult::PageFault;
}
static MemResult writeLikeProcess(IMemoryManager& m, int pid, std::uint32_t addr, std::uint16_t v) {
    for (int i = 0; i < kMaxTries; ++i) {
        if (m.touch(pid, 0) == MemResult::PageFault) continue;
        MemResult r = m.write(pid, addr, v);
        if (r != MemResult::PageFault) return r;
    }
    return MemResult::PageFault;
}

static std::string backingStoreText() {
    std::ifstream in(DemandPagingManager::kBackingStoreFile);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

int main() {
    // ---- 0. basics ----
    std::cout << "test 0: basics\n";
    {
        DemandPagingManager m(128, 64);
        CHECK(m.createAddressSpace(1, 256));
        CHECK(!m.createAddressSpace(1, 256));   // same pid twice
        CHECK(!m.createAddressSpace(2, 100));   // not a power of 2
        CHECK(m.touch(1, 0) == MemResult::PageFault);   // pure demand paging
        CHECK(m.touch(1, 0) == MemResult::Ok);          // now resident
        std::uint16_t v = 7;
        CHECK(m.read(99, 0, v) == MemResult::Invalid);  // unknown pid
        CHECK(m.touch(1, 256) == MemResult::Invalid);   // past the end
        CHECK(m.read(1, 255, v) == MemResult::Invalid); // 2nd byte past the end
        CHECK(retry([&] { return m.read(1, 0x80, v); }) == MemResult::Ok);
        CHECK(v == 0);                                  // never written reads 0
    }

    // ---- 1. value survives eviction (2 frames) ----
    std::cout << "test 1: eviction keeps data\n";
    {
        DemandPagingManager m(128, 64);                 // 2 frames
        CHECK(m.createAddressSpace(1, 256));            // 4 pages
        CHECK(retry([&] { return m.write(1, 0x44, 0xBEEF); }) == MemResult::Ok);   // page 1
        CHECK(retry([&] { return m.write(1, 0x84, 0x1111); }) == MemResult::Ok);   // page 2
        CHECK(retry([&] { return m.write(1, 0xC4, 0x2222); }) == MemResult::Ok);   // page 3 -> evicts page 1 (FIFO)

        MemStats s = m.stats();
        CHECK(s.pagesPagedOut == 1);
        CHECK(s.pagesPagedIn == 3);
        CHECK(s.usedFrames == 2);
        m.flushBackingStore();
        CHECK(backingStoreText().find("pid 1 page 1") != std::string::npos);
        CHECK(backingStoreText().find("EF BE") != std::string::npos);   // 0xBEEF, low byte first

        m.endInstruction(1);
        std::uint16_t v = 0;
        CHECK(m.read(1, 0x44, v) == MemResult::PageFault);
        CHECK(retry([&] { return m.read(1, 0x44, v); }) == MemResult::Ok);
        CHECK(v == 0xBEEF);
        CHECK(m.stats().pagesPagedOut == 2);
    }

    // ---- 2. no livelock with 1 frame ----
    std::cout << "test 2: 1 frame, no livelock\n";
    {
        DemandPagingManager m(64, 64);                  // 1 frame
        CHECK(m.createAddressSpace(1, 256));
        std::uint16_t v = 1;
        CHECK(readLikeProcess(m, 1, 0x80, v) == MemResult::Ok);
        CHECK(v == 0);
        CHECK(writeLikeProcess(m, 1, 0x80, 42) == MemResult::Ok);
        CHECK(readLikeProcess(m, 1, 0x80, v) == MemResult::Ok);
        CHECK(v == 42);
        // Crosses the page 0/1 boundary.
        CHECK(writeLikeProcess(m, 1, 0x3F, 0xABCD) == MemResult::Ok);
        CHECK(readLikeProcess(m, 1, 0x3F, v) == MemResult::Ok);
        CHECK(v == 0xABCD);
    }

    // ---- 3. destroy frees frames ----
    std::cout << "test 3: destroy frees frames\n";
    {
        DemandPagingManager m(128, 64);                 // 2 frames
        CHECK(m.createAddressSpace(1, 256));
        CHECK(retry([&] { return m.write(1, 0x00, 1); }) == MemResult::Ok);
        CHECK(retry([&] { return m.write(1, 0x40, 2); }) == MemResult::Ok);
        CHECK(retry([&] { return m.write(1, 0x80, 3); }) == MemResult::Ok);   // page 0 -> backing store
        CHECK(m.stats().usedFrames == 2);
        CHECK(m.stats().residentBytes.at(1) == 128);

        m.destroyAddressSpace(1);
        MemStats s = m.stats();
        CHECK(s.usedFrames == 0);
        CHECK(s.freeMemory == s.totalMemory);
        CHECK(s.residentBytes.count(1) == 0);
        m.flushBackingStore();
        CHECK(backingStoreText().find("pid 1 ") == std::string::npos);
        std::uint16_t v = 9;
        CHECK(m.touch(1, 0) == MemResult::Invalid);     // gone

        // Frames reusable without evictions.
        CHECK(m.createAddressSpace(2, 128));
        CHECK(retry([&] { return m.touch(2, 0x00); }) == MemResult::Ok);
        CHECK(retry([&] { return m.touch(2, 0x40); }) == MemResult::Ok);
        CHECK(m.stats().usedFrames == 2);
        CHECK(m.stats().pagesPagedOut == 1);
        CHECK(retry([&] { return m.read(2, 0x00, v); }) == MemResult::Ok && v == 0);   // no leftovers from pid 1
    }

    if (failures) std::cout << "\n" << failures << " check(s) FAILED\n";
    else std::cout << "\nALL PASSED\n";
    return failures ? 1 : 0;
}
