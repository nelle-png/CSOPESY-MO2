# CSOPESY MO2: Multitasking OS

- **Section:** S01
- **Members:** Espineli, Nyan | Guarin, Raine | Montaño, Rovin | Tolentino, Winelle
- **Entry Point:** `main.cpp` (`main` function)

---

## Requirements

- A **C++17** compiler (`g++` 9+ or MinGW-w64 on Windows) with `pthread` support.

---

## Build

### Windows (MinGW-w64)
```bash
g++ -std=c++17 -O2 -static -pthread main.cpp Console.cpp Monitor.cpp Scheduler.cpp Process.cpp Program.cpp Config.cpp BatchGenerator.cpp Report.cpp DemandPagingManager.cpp InstructionParser.cpp ProcessFactory.cpp ScreenCommands.cpp -o csopesy
```

## Run

1. Put `config.txt` in the same folder as `csopesy.exe`.
2. Run `csopesy` (cmd) or `.\csopesy` (PowerShell).
3. Type `initialize` first; no other command works until then.

The backing store is written to `csopesy-backing-store.txt` in the same folder.
