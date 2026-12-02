# Role A (Console, `process-smi`, `vmstat`) — TODOs

Role C (Memory Manager) and Role D (Scheduler, BatchGenerator, Report, `CpuStats`) are ready. Role A needs to complete the main-menu `process-smi` and `vmstat` commands using `MemStats` (from Role C's `DemandPagingManager::stats()`) and `CpuStats` (from Role D's `Scheduler::getCpuStats()`).

1. **Add `processSmi` and `vmstat` hooks to `ConsoleHooks` (`Console.h`)**:
   - Add `std::function<void()> processSmi;` and `std::function<void()> vmstat;` to `ConsoleHooks`.

2. **Dispatch `process-smi` and `vmstat` in `Console::mainCommand` (`Console.cpp`)**:
   - After `initialized_` is true, recognize:
     - `process-smi` (with `args.size() == 1`) -> call `hooks_.processSmi();`
     - `vmstat` (with `args.size() == 1`) -> call `hooks_.vmstat();`
   - Also include `screen-ls`, `scheduler-test`, `process-smi`, and `vmstat` in the `Usage: <cmd>` check when extra arguments are passed.
   - Note: `process-smi` inside a process screen (`Console::enterScreen`) is already implemented and calls `proc->smiReport()`.

3. **Wire `h.processSmi` and `h.vmstat` in `main.cpp`**:
   - Change `std::unique_ptr<IMemoryManager> mem;` to `std::unique_ptr<DemandPagingManager> mem;` so `main.cpp` can call `mem->stats()` (Role C).
   - **`process-smi` format** (per `opesy-mo2.pdf` page 4):
     - Read `CpuStats cpu = sched->getCpuStats();`, `MemStats ms = mem->stats();`, and `auto running = sched->getRunningProcesses();`.
     - Print header (`| PROCESS-SMI V01.00 Driver Version: 01.00 |`), `CPU-Util: <cpu.cpuUtilization>%`, `Memory Usage: <ms.usedMemory>B / <ms.totalMemory>B`, `Memory Util: <usedMemory * 100 / totalMemory>%`.
     - Under `Running processes and memory usage:`, list each running process with its memory (`ms.residentBytes[p.pid]` or `ms.allocatedBytes[p.pid]`).
   - **`vmstat` format** (per `opesy-mo2.pdf` pages 4–5):
     - Read `CpuStats cpu = sched->getCpuStats();` and `MemStats ms = mem->stats();`.
     - Print all 8 counters:
       - `ms.totalMemory` (`total memory` in bytes)
       - `ms.usedMemory` (`used memory` in bytes)
       - `ms.freeMemory` (`free memory` in bytes)
       - `cpu.idleCpuTicks` (`idle cpu ticks`)
       - `cpu.activeCpuTicks` (`active cpu ticks`)
       - `cpu.totalCpuTicks` (`total cpu ticks`)
       - `ms.pagesPagedIn` (`num paged in`)
       - `ms.pagesPagedOut` (`num paged out`)

4. **Check `README.txt`**:
   - Review [`README.txt`](README.txt) (created for Quiz Q1) and update any `process-smi`/`vmstat` output details or developer/course metadata if needed.
