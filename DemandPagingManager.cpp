// DemandPagingManager.cpp  (Role C)
#include "DemandPagingManager.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

namespace {
bool isPowerOf2InRange(std::uint64_t v) {
    return v >= 64 && v <= 65536 && (v & (v - 1)) == 0;
}
constexpr auto kFileWriteInterval = std::chrono::milliseconds(200);
}  // namespace

DemandPagingManager::DemandPagingManager(std::uint64_t maxOverallMem, std::uint64_t memPerFrame)
    : frameSize_(static_cast<std::uint32_t>(memPerFrame)),
      numFrames_(memPerFrame ? static_cast<std::uint32_t>(maxOverallMem / memPerFrame) : 0) {
    // TODO (Role C): Instead of silently falling back to 64B / 1 frame when
    // memPerFrame > maxOverallMem or values are out of range, consider asserting or
    // exposing an initialization error / status so invalid configs are caught early.
    if (!isPowerOf2InRange(memPerFrame) || !isPowerOf2InRange(maxOverallMem) || numFrames_ == 0) {
        frameSize_ = 64;
        numFrames_ = 1;
    }
    ram_.assign(static_cast<std::size_t>(numFrames_) * frameSize_, 0);
    frames_.assign(numFrames_, Frame{});
    for (int f = static_cast<int>(numFrames_) - 1; f >= 0; --f) freeFrames_.push_back(f);

    backingStoreDirty_ = true;   // clear last run's file
    writeBackingStoreFile(true);
}

DemandPagingManager::~DemandPagingManager() {
    std::lock_guard<std::mutex> lock(mutex_);
    writeBackingStoreFile(true);
}

bool DemandPagingManager::createAddressSpace(int pid, std::uint32_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!isPowerOf2InRange(bytes) || spaces_.count(pid)) return false;

    AddressSpace as;
    as.bytes = bytes;
    as.pages.resize((bytes + frameSize_ - 1) / frameSize_);   // round up; all non-resident
    spaces_.emplace(pid, std::move(as));
    return true;
}

void DemandPagingManager::destroyAddressSpace(int pid) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = spaces_.find(pid);
    if (it == spaces_.end()) return;

    // TODO (Role C): fifo_.erase(std::find(...)) is O(numFrames) per resident page.
    // For large frame counts, skip stale/unused frames lazily during eviction or track
    // FIFO positions directly for O(1) removal.
    for (PageEntry& pe : it->second.pages) {
        if (!pe.resident) continue;
        frames_[pe.frame] = Frame{};
        freeFrames_.push_back(pe.frame);
        fifo_.erase(std::find(fifo_.begin(), fifo_.end(), pe.frame));
    }
    // The map is sorted by (pid, page), so this pid's pages are contiguous.
    auto first = backingStore_.lower_bound(PageKey{pid, 0});
    auto last  = backingStore_.lower_bound(PageKey{pid + 1, 0});
    if (first != last) {
        backingStore_.erase(first, last);
        backingStoreDirty_ = true;
        writeBackingStoreFile(false);
    }
    spaces_.erase(it);
}

MemStats DemandPagingManager::stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    MemStats s;
    s.frameSize     = frameSize_;
    s.totalFrames   = numFrames_;
    s.usedFrames    = numFrames_ - freeFrames_.size();
    s.totalMemory   = std::uint64_t{numFrames_} * frameSize_;
    s.usedMemory    = s.usedFrames * frameSize_;
    s.freeMemory    = s.totalMemory - s.usedMemory;
    s.pagesPagedIn  = pagedIn_;
    s.pagesPagedOut = pagedOut_;
    for (const auto& [pid, as] : spaces_) {
        std::uint64_t resident = 0;
        for (const PageEntry& pe : as.pages) if (pe.resident) ++resident;
        s.residentBytes[pid]  = resident * frameSize_;
        s.allocatedBytes[pid] = as.bytes;
    }
    return s;
}

std::uint8_t& DemandPagingManager::byteAt(AddressSpace& as, std::uint32_t address) {
    const PageEntry& pe = as.pages[pageOf(address)];
    return frameData(pe.frame)[offsetOf(address)];
}

void DemandPagingManager::saveToBackingStore(int frame) {
    const Frame& fr = frames_[frame];
    const std::uint8_t* data = frameData(frame);
    backingStore_[PageKey{fr.pid, fr.page}].assign(data, data + frameSize_);
    ++pagedOut_;
    backingStoreDirty_ = true;
    writeBackingStoreFile(false);
}

void DemandPagingManager::loadFromBackingStore(int pid, std::uint32_t page, int frame) {
    std::uint8_t* dest = frameData(frame);
    auto it = backingStore_.find(PageKey{pid, page});
    if (it == backingStore_.end()) {
        std::fill(dest, dest + frameSize_, std::uint8_t{0});   // never written: reads 0
    } else {
        std::copy(it->second.begin(), it->second.end(), dest);
        backingStore_.erase(it);
        backingStoreDirty_ = true;
    }
    ++pagedIn_;
}

void DemandPagingManager::flushBackingStore() {
    std::lock_guard<std::mutex> lock(mutex_);
    writeBackingStoreFile(true);
}

// Rate-limited: rewriting on every eviction is slow under the global lock.
// The in-memory map is the truth; the file lags by at most 200 ms.
// TODO (Role C): Snapshot backingStore_ under mutex_ and write csopesy-backing-store.txt
// after releasing mutex_, so disk I/O does not stall all 32 CPU workers during stress tests.
void DemandPagingManager::writeBackingStoreFile(bool force) {
    if (!backingStoreDirty_) return;
    auto now = std::chrono::steady_clock::now();
    if (!force && now - lastFileWrite_ < kFileWriteInterval) return;

    std::ofstream out(kBackingStoreFile, std::ios::trunc);
    if (!out) return;   // stay dirty, retry next time
    out << "CSOPESY backing store\n"
        << "page size: " << frameSize_ << " bytes\n"
        << "pages stored: " << backingStore_.size() << "\n\n";
    char hex[4];
    for (const auto& [key, bytes] : backingStore_) {
        out << "pid " << key.first << " page " << key.second << '\n';
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            std::snprintf(hex, sizeof hex, "%02X", bytes[i]);
            out << hex << ((i % 32 == 31) ? '\n' : ' ');
        }
        out << '\n';
    }
    backingStoreDirty_ = false;
    lastFileWrite_ = now;
}

int DemandPagingManager::getFrame() {
    if (!freeFrames_.empty()) {
        int frame = freeFrames_.back();
        freeFrames_.pop_back();
        return frame;
    }
    else if (!fifo_.empty()) {
        int victimFrame = fifo_.front();
        fifo_.pop_front();
        evict(victimFrame);
        return victimFrame;
    }
    return -1;
}

void DemandPagingManager::evict(int frame) {
    saveToBackingStore(frame);
    PageEntry& pe = spaces_.at(frames_[frame].pid).pages[frames_[frame].page];
    frames_[frame] = Frame{};
    pe.resident = false;
    pe.frame = -1;
}

void DemandPagingManager::handlePageFault(int pid, std::uint32_t page) {
    int frame = getFrame();
    // TODO (Role C): Guard against frame < 0 (e.g., assert or return an error).
    loadFromBackingStore(pid, page, frame);
    AddressSpace& as = spaces_.at(pid);
    PageEntry& pe = as.pages[page];
    pe.resident = true;
    pe.frame = frame;
    frames_[frame] = Frame{true, pid, page};
    fifo_.push_back(frame);
}

MemResult DemandPagingManager::ensureResident(int pid, std::uint32_t address, std::uint32_t len) {
    if (spaces_.find(pid) == spaces_.end()) return MemResult::Invalid;
    AddressSpace& as = spaces_.at(pid);
    if (std::uint64_t(address) + len > as.bytes) return MemResult::Invalid;
    bool faulted = false;
    for (std::uint32_t p = pageOf(address); p <= pageOf(address + len - 1); ++p) {
        if (!as.pages[p].resident) {
            handlePageFault(pid, p);
            // Only the first miss per page counts as a fault (livelock fix).
            bool wasNew = as.ticket.insert(p).second;
            if (wasNew){
                faulted = true;
            }
        }
    }
    return faulted ? MemResult::PageFault : MemResult::Ok;
}

MemResult DemandPagingManager::touch(int pid, std::uint32_t address) {
    std::lock_guard<std::mutex> lock(mutex_);
    // TODO (Role C): BUG - as.ticket is only cleared in read() and write().
    // Instructions that only call touch(pid, 0) (DECLARE, ADD, SUBTRACT, PRINT)
    // never clear page 0 from as.ticket after succeeding, so any subsequent eviction
    // and reload of page 0 on a later instruction will not return MemResult::PageFault
    // (causing Process::pageFaults_ to undercount page-0 faults). Clear ticket on Ok
    // for standalone touch() or add an explicit endInstruction(pid) / clearTicket().
    return ensureResident(pid, address, 1);
}

MemResult DemandPagingManager::read(int pid, std::uint32_t address, std::uint16_t& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    MemResult result = ensureResident(pid, address, 2);
    if (result == MemResult::Ok) {
        AddressSpace& as = spaces_.at(pid);
        // Re-ensure each byte: with few frames, the two pages may not fit at once.
        ensureResident(pid, address, 1);
        std::uint8_t low = byteAt(as, address);
        ensureResident(pid, address + 1, 1);
        std::uint8_t high = byteAt(as, address + 1);
        out = static_cast<std::uint16_t>(low) | (static_cast<std::uint16_t>(high) << 8);
        as.ticket.clear();
    }
    return result;
}

MemResult DemandPagingManager::write(int pid, std::uint32_t address, std::uint16_t value) {
    std::lock_guard<std::mutex> lock(mutex_);
    MemResult result = ensureResident(pid, address, 2);
    if (result == MemResult::Ok) {
        AddressSpace& as = spaces_.at(pid);
        ensureResident(pid, address, 1);
        byteAt(as, address) = static_cast<std::uint8_t>(value & 0xFF);
        ensureResident(pid, address + 1, 1);
        byteAt(as, address + 1) = static_cast<std::uint8_t>((value >> 8) & 0xFF);
        as.ticket.clear();
    }
    return result;
}
