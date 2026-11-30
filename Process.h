#pragma once
// Process.h
// One emulated process: its identity, its program, its variables and its
// PRINT log, plus the interpreter that runs the program one instruction per
// CPU step.
//
// Threads
//   The core running the process is the only caller of executeStep(); the
//   scheduler never hands one process to two cores at once, so interpreter
//   state needs no lock. Progress, core, state and logs may be read from any
//   thread (console, screen -ls, report-util) while the process runs.

#include "IMemoryManager.h"
#include "Program.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <ctime>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class Process {
public:
    enum class State : std::uint8_t { Ready, Running, Sleeping, Finished };

    // One PRINT result. The message is rebuilt from the text id when shown,
    // so a log line costs 16 bytes no matter how long the message is.
    struct LogEntry {
        std::time_t time;
        std::uint32_t textId;
        std::uint16_t value;   // variable value at the time of the PRINT
        std::int8_t core;
        bool hasValue;
    };

    // IDs are handed out in creation order starting at 1.
    Process(std::string name, Program program);

    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    // ---- Scheduler interface -------------------------------------------
    // Called by the Scheduler's tick loop and core threads.

    // Runs the next instruction. `tick` is the current CPU tick.
    // [MO2] Uses the memory manager given to attachMemory(). The scheduler
    // can keep calling this unchanged; or call step() to see the result.
    void executeStep(std::uint64_t tick) { step(mem_, tick); }

    // [MO2] Runs ONE instruction against `mem` and reports what happened.
    //   PageFault: nothing was executed and ip did not move; the scheduler just
    //              steps this process again later and the same instruction restarts.
    //   Violation: a READ/WRITE address was outside the process's memory; the
    //              process is finished (killed) and isViolated() is true.
    // `mem` may be nullptr: memory then behaves as a flat private array.
    StepResult step(IMemoryManager* mem, std::uint64_t tick);
    void attachMemory(IMemoryManager* mem) { mem_ = mem; }   // call before scheduling
    bool isFinished() const { return state_.load(std::memory_order_acquire) == State::Finished; }
    bool isDone() const { return isFinished(); }   // Role D's name for it
    // True while a SLEEP is still running at `tick`. Flips the state back to
    // Ready once it has expired.
    bool isSleeping(std::uint64_t tick) const;

    // The scheduler calls assignCore(i) when core i picks the process up and
    // releaseCore() whenever it leaves that core (finished, sleeping or
    // preempted). PRINT logs and screen -ls read the core from here.
    void assignCore(int core);
    void releaseCore();

    std::string getName() const { return name_; }

    // ---- Read-only views ------------------------------------------------
    // getInstructionsDone / getTotalInstructions / getCreatedAt feed the
    // scheduler's getRunningProcesses() and getFinishedProcesses().
    int getId() const { return id_; }
    State getState() const { return state_.load(std::memory_order_acquire); }
    int getCore() const { return core_.load(std::memory_order_acquire); }  // -1 when off-core
    std::uint64_t getInstructionsDone() const { return executed_.load(std::memory_order_acquire); }
    std::uint64_t getTotalInstructions() const { return totalLines_; }
    std::string getCreatedAt() const { return formatTime(createdAt_); }    // MM/DD/YYYY HH:MM:SSAM
    std::time_t getCreatedTime() const { return createdAt_; }               // raw, for sorting

    // ---- [MO2] memory ----------------------------------------------------
    static constexpr int kMaxVariables = 32;   // 64-byte symbol table / 2 bytes each

    std::uint32_t getMemBytes() const { return memBytes_; }
    std::uint64_t getPageFaults() const { return pageFaults_.load(std::memory_order_relaxed); }
    int getDeclaredVariables() const { return declaredCount_; }

    // Killed by a bad READ/WRITE address?
    bool isViolated() const { return violated_.load(std::memory_order_acquire); }
    std::uint32_t getViolationAddress() const { return violationAddr_; }
    // "Process <name> shut down due to memory access violation error that
    //  occurred at HH:MM:SS. 0x<ADDR> invalid."   (empty if not violated)
    std::string violationMessage() const;
    // "HH:MM:SS" in local time.
    static std::string formatClock(std::time_t t);

    std::vector<LogEntry> getLogs() const;            // snapshot copy
    std::string formatLog(const LogEntry& e) const;   // (MM/DD/YYYY HH:MM:SSAM) Core:0 "msg"

    // Full process-smi block:
    //   Process name / ID / Logs, then either the current instruction line and
    //   lines of code, or "Finished!" once the program is done.
    //
    // CONNECT (screen): print this for "process-smi" inside a process screen.
    // Delete this note once the screen command calls it.
    std::string smiReport() const;

    // "MM/DD/YYYY HH:MM:SSAM" in local time. Shared with screen -ls / report-util.
    static std::string formatTime(std::time_t t);

private:
    struct Loop {
        std::uint32_t bodyStart;
        std::uint32_t remaining;
    };

    std::uint16_t read(const Operand& o) const { return o.isVar ? vars_[o.value] : o.value; }
    void skipLoopMarkers();  // moves ip_ to the next leaf instruction or the end
    void finish();

    // [MO2]
    static bool touchesVariables(const Instruction& in);
    bool declareSlot(std::uint16_t slot);   // false: symbol table full, instruction is ignored
    MemResult memTouch(IMemoryManager* mem, std::uint32_t addr);
    MemResult memRead(IMemoryManager* mem, std::uint32_t addr, std::uint16_t& out);
    MemResult memWrite(IMemoryManager* mem, std::uint32_t addr, std::uint16_t value);
    void violate(std::uint32_t addr);

    // Identity
    const int id_;
    const std::string name_;
    const std::time_t createdAt_;
    const std::uint64_t totalLines_;
    const std::uint32_t memBytes_;   // [MO2] address space size

    // Interpreter state (touched only by the running core)
    std::vector<Instruction> code_;
    std::vector<std::uint16_t> vars_;  // all variables start at 0
    std::vector<std::uint8_t> declared_;  // [MO2] slot has been declared (counts toward the 32 limit)
    int declaredCount_ = 0;
    IMemoryManager* mem_ = nullptr;
    std::unordered_map<std::uint32_t, std::uint16_t> localMem_;  // used only when mem is nullptr
    std::array<Loop, ProgramBuilder::kMaxLoopDepth> loops_{};
    int loopDepth_ = 0;
    std::size_t ip_ = 0;

    // Shared with readers
    const std::vector<std::string> texts_;  // immutable PRINT messages
    std::atomic<std::uint64_t> executed_{0};
    std::atomic<std::uint64_t> wakeTick_{0};
    std::atomic<int> core_{-1};
    mutable std::atomic<State> state_{State::Ready};

    // [MO2] violation + page fault bookkeeping
    std::atomic<bool> violated_{false};
    std::time_t violationTime_ = 0;       // written before violated_ is set
    std::uint32_t violationAddr_ = 0;
    std::atomic<std::uint64_t> pageFaults_{0};

    mutable std::mutex logMutex_;
    std::vector<LogEntry> logs_;
};
