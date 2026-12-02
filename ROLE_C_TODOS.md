# Role C (Memory Manager) — TODOs

1. **Fix `as.ticket` not clearing on standalone `touch()` (`DemandPagingManager.cpp` lines 199–206)**:
   - `Process::step()` calls `mem->touch(pid, 0)` before `DECLARE`, `ADD`, `SUBTRACT`, `PRINT`, `READ`, and `WRITE`.
   - Currently `as.ticket.clear()` is only called inside `read()` and `write()`. If a non-memory instruction (`DECLARE`/`ADD`/`SUBTRACT`/`PRINT`) faults on page `0`, `0` stays in `as.ticket` after the instruction succeeds.
   - Any later eviction and reload of page `0` during another `DECLARE`/`ADD`/`PRINT` will find `0` already in `as.ticket` and return `MemResult::Ok` instead of `MemResult::PageFault`, undercounting `Process::pageFaults_` relative to `MemStats::pagesPagedIn`.
   - Note: `read()` and `write()` also call `touch(pid, 0)` first during `Process::step()`, so clearing `ticket` must distinguish "touch-only instruction succeeded" vs "touch before read/write" (or add a post-instruction hook / clear only on `touch` when `as.ticket` already contains `page`? Careful not to break `1-frame` livelock prevention in `tests/test_memory.cpp`).

2. **Snapshot & write `csopesy-backing-store.txt` outside `mutex_` (`DemandPagingManager.cpp` lines 123–149)**:
   - `writeBackingStoreFile()` currently opens and rewrites `csopesy-backing-store.txt` while holding `mutex_`, blocking all 32 CPU worker threads on disk I/O during stress tests (e.g., Q6).
   - Copy/serialize `backingStore_` while holding `mutex_` (or under a separate file-write mutex) and perform `std::ofstream` I/O after releasing `mutex_`.

3. **Optimize `fifo_` removal in `destroyAddressSpace()` (`DemandPagingManager.cpp` lines 52–60)**:
   - `fifo_.erase(std::find(fifo_.begin(), fifo_.end(), pe.frame))` is $O(\text{numFrames})$ per resident page.
   - Use lazy skipping of free frames in `getFrame()` or track FIFO iterator/position per frame for $O(1)$ removal.

4. **Check `getFrame()` and constructor validation (`DemandPagingManager.cpp` lines 19–25, 175–183)**:
   - Guard against `frame < 0` in `handlePageFault()`.
   - Decide whether invalid constructor arguments (`memPerFrame > maxOverallMem`, non-power-of-2) should fail explicitly rather than silently falling back to `64B / 1 frame`.

5. **Verify Page 0 (symbol table) vs `READ`/`WRITE` address space (`DemandPagingManager.h` / `Process.cpp`)**:
   - Confirm with Role B whether keeping the symbol table logically guarded by `touch(pid, 0)` (while `Process::vars_` stores the 32 `uint16` variables separately from `0x0000..0x003F` RAM bytes) is sufficient for the technical report, or if variable reads/writes should share/reserve page 0 offsets.
