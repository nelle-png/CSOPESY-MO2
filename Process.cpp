// Process.cpp
// The instruction interpreter and the process's text output.

#include "Process.h"

#include <cstdio>
#include <utility>

namespace {
std::atomic<int> nextId{1};
constexpr std::uint32_t kMaxU16 = 65535;
}  // namespace

Process::Process(std::string name, Program program)
    : id_(nextId.fetch_add(1, std::memory_order_relaxed)),
      name_(std::move(name)),
      createdAt_(std::time(nullptr)),
      totalLines_(program.totalLines),
      memBytes_(program.memBytes),
      code_(std::move(program.code)),
      symIndex_(program.varNames.size(), -1),
      texts_(std::move(program.texts)) {
    skipLoopMarkers();
    if (ip_ >= code_.size()) finish();  // empty program
}

MemResult Process::memRead(IMemoryManager* mem, std::uint32_t addr, std::uint16_t& out) {
    if (mem) return mem->read(id_, addr, out);
    auto it = localMem_.find(addr);
    out = (it == localMem_.end()) ? 0 : it->second;
    return MemResult::Ok;
}

MemResult Process::memWrite(IMemoryManager* mem, std::uint32_t addr, std::uint16_t value) {
    if (mem) return mem->write(id_, addr, value);
    localMem_[addr] = value;
    return MemResult::Ok;
}

// A variable's value, read from the symbol table. Never declared: reads 0.
MemResult Process::loadOperand(IMemoryManager* mem, const Operand& o, std::uint16_t& out) {
    if (!o.isVar) { out = o.value; return MemResult::Ok; }
    int idx = symIndex_[o.value];
    if (idx < 0) { out = 0; return MemResult::Ok; }
    return memRead(mem, static_cast<std::uint32_t>(idx) * 2, out);
}

// Writes a variable into the symbol table. A new variable gets the next free
// entry only once the write succeeds, so a page fault leaves no trace.
MemResult Process::storeVar(IMemoryManager* mem, std::uint16_t slot, std::uint16_t value) {
    int idx = symIndex_[slot];
    bool isNew = idx < 0;
    if (isNew) {
        if (declaredCount_ >= kMaxVariables) return MemResult::Ok;  // table full: ignored
        idx = declaredCount_;
    }
    MemResult r = memWrite(mem, static_cast<std::uint32_t>(idx) * 2, value);
    if (r == MemResult::Ok && isNew) {
        symIndex_[slot] = static_cast<std::int8_t>(idx);
        ++declaredCount_;
    }
    return r;
}

void Process::violate(std::uint32_t addr) {
    violationAddr_ = addr;
    violationTime_ = std::time(nullptr);
    violated_.store(true, std::memory_order_release);  // set before Finished so readers never see one without the other
    finish();
}

StepResult Process::step(IMemoryManager* mem, std::uint64_t tick) {
    if (isFinished()) return StepResult::Finished;
    if (ip_ >= code_.size()) { finish(); return StepResult::Finished; }
    const Instruction& in = code_[ip_];

    // 1. Address check. A 16-bit access needs addr and addr+1 inside the process's memory.
    if ((in.op == Op::Read || in.op == Op::Write) &&
        std::uint64_t{in.arg} + 2 > memBytes_) {
        violate(in.arg);
        return StepResult::Violation;
    }

    using MR = MemResult;
    auto pageFault = [this] {
        pageFaults_.fetch_add(1, std::memory_order_relaxed);
        return StepResult::PageFault;
    };

    StepResult result = StepResult::Executed;
    std::uint16_t a = 0, b = 0;
    switch (in.op) {
        case Op::Print: {
            if (in.lhs.isVar && loadOperand(mem, in.lhs, a) == MR::PageFault) return pageFault();
            LogEntry e{std::time(nullptr), in.arg, a,
                       static_cast<std::int8_t>(core_.load(std::memory_order_relaxed)), in.lhs.isVar};
            std::lock_guard<std::mutex> lock(logMutex_);
            logs_.push_back(e);
            break;
        }
        case Op::Declare:
            if (storeVar(mem, in.dst, in.lhs.value) == MR::PageFault) return pageFault();
            break;
        case Op::Add:
        case Op::Subtract: {
            if (loadOperand(mem, in.lhs, a) == MR::PageFault) return pageFault();
            if (loadOperand(mem, in.rhs, b) == MR::PageFault) return pageFault();
            std::uint32_t sum = std::uint32_t{a} + b;
            std::uint16_t v = (in.op == Op::Add)
                ? static_cast<std::uint16_t>(sum > kMaxU16 ? kMaxU16 : sum)
                : static_cast<std::uint16_t>(a > b ? a - b : 0);
            if (storeVar(mem, in.dst, v) == MR::PageFault) return pageFault();
            break;
        }
        case Op::Read: {
            MR r = memRead(mem, in.arg, a);
            if (r == MR::PageFault) return pageFault();
            if (r == MR::Invalid) { violate(in.arg); return StepResult::Violation; }
            if (storeVar(mem, in.dst, a) == MR::PageFault) return pageFault();
            break;
        }
        case Op::Write: {
            if (loadOperand(mem, in.lhs, a) == MR::PageFault) return pageFault();
            MR r = memWrite(mem, in.arg, a);
            if (r == MR::PageFault) return pageFault();
            if (r == MR::Invalid) { violate(in.arg); return StepResult::Violation; }
            break;
        }

        case Op::Sleep:
            // Off the CPU for ticks tick+1 .. tick+X; ready again at tick+X+1.
            if (in.arg > 0) {
                wakeTick_.store(tick + in.arg + 1, std::memory_order_release);
                state_.store(State::Sleeping, std::memory_order_release);
                result = StepResult::Sleeping;
            }
            break;
        case Op::ForBegin:
        case Op::ForEnd:
            break;  // never reached: skipLoopMarkers() steps over these
    }

    if (mem) mem->endInstruction(id_);
    ++ip_;
    skipLoopMarkers();
    executed_.fetch_add(1, std::memory_order_release);
    if (ip_ >= code_.size()) {
        finish();
        return StepResult::Finished;
    }
    return result;
}

void Process::skipLoopMarkers() {
    while (ip_ < code_.size()) {
        const Instruction& in = code_[ip_];
        if (in.op == Op::ForBegin) {
            loops_[loopDepth_++] = Loop{static_cast<std::uint32_t>(ip_ + 1), in.arg};
            ++ip_;
        } else if (in.op == Op::ForEnd) {
            Loop& loop = loops_[loopDepth_ - 1];
            if (--loop.remaining > 0) {
                ip_ = loop.bodyStart;
            } else {
                --loopDepth_;
                ++ip_;
            }
        } else {
            return;
        }
    }
}

void Process::finish() {
    // Variables and code live until the process ends; texts stay for the logs.
    std::vector<Instruction>().swap(code_);
    std::vector<std::int8_t>().swap(symIndex_);
    std::unordered_map<std::uint32_t, std::uint16_t>().swap(localMem_);
    ip_ = 0;
    state_.store(State::Finished, std::memory_order_release);
}

bool Process::isSleeping(std::uint64_t tick) const {
    State s = state_.load(std::memory_order_acquire);
    if (s != State::Sleeping) return false;
    if (wakeTick_.load(std::memory_order_acquire) > tick) return true;
    state_.compare_exchange_strong(s, State::Ready, std::memory_order_acq_rel);
    return false;
}

void Process::assignCore(int core) {
    core_.store(core, std::memory_order_release);
    State s = State::Ready;
    state_.compare_exchange_strong(s, State::Running, std::memory_order_acq_rel);
}

void Process::releaseCore() {
    core_.store(-1, std::memory_order_release);
    State s = State::Running;
    state_.compare_exchange_strong(s, State::Ready, std::memory_order_acq_rel);
}

std::vector<Process::LogEntry> Process::getLogs() const {
    std::lock_guard<std::mutex> lock(logMutex_);
    return logs_;
}

std::string Process::formatTime(std::time_t t) {
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%m/%d/%Y %I:%M:%S%p", &tm);
    return buf;
}

std::string Process::formatClock(std::time_t t) {
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%H:%M:%S", &tm);
    return buf;
}

std::string Process::violationMessage() const {
    if (!isViolated()) return "";
    char addr[16];
    std::snprintf(addr, sizeof addr, "0x%X", static_cast<unsigned>(violationAddr_));
    return "Process " + name_ + " shut down due to memory access violation error that occurred at " +
           formatClock(violationTime_) + ". " + addr + " invalid.";
}

std::string Process::formatLog(const LogEntry& e) const {
    std::string line;
    line.reserve(64);
    line += '(';
    line += formatTime(e.time);
    line += ") Core:";
    line += std::to_string(e.core);
    line += " \"";
    line += texts_[e.textId];
    if (e.hasValue) line += std::to_string(e.value);
    line += '"';
    return line;
}

std::string Process::smiReport() const {
    // Read progress before the logs so the line count never runs ahead of them.
    bool finished = isFinished();
    std::uint64_t line = getInstructionsDone();
    std::vector<LogEntry> logs = getLogs();

    std::string out;
    out.reserve(64 + logs.size() * 64);
    out += "Process name: " + name_ + "\n";
    out += "ID: " + std::to_string(id_) + "\n";
    out += "Logs:\n";
    for (const LogEntry& e : logs) {
        out += formatLog(e);
        out += '\n';
    }
    out += '\n';
    if (finished && isViolated()) {
        out += violationMessage() + "\n";
    } else if (finished) {
        out += "Finished!\n";
    } else {
        out += "Current instruction line: " + std::to_string(line) + "\n";
        out += "Lines of code: " + std::to_string(totalLines_) + "\n";
    }
    return out;
}
