// ProcessFactory.cpp  (Role B)
#include "ProcessFactory.h"

#include <chrono>
#include <random>

namespace {
std::mt19937& rng() {
    thread_local std::mt19937 engine(
        std::random_device{}() ^
        static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
    return engine;
}

int log2Of(std::uint64_t pow2) {
    int e = 0;
    while ((std::uint64_t{1} << e) < pow2) ++e;
    return e;
}
}  // namespace

bool parseMemSize(const std::string& text, std::uint32_t& out) {
    if (text.empty() || text.size() > 10) return false;
    std::uint64_t v = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<std::uint64_t>(c - '0');
    }
    if (!isValidMemSize(v)) return false;
    out = static_cast<std::uint32_t>(v);
    return true;
}

std::shared_ptr<Process> makeRandomProcess(const std::string& name, const Config& cfg,
                                           std::uint32_t memBytes) {
    if (memBytes == 0) {
        int lo = log2Of(cfg.minMemPerProc), hi = log2Of(cfg.maxMemPerProc);
        if (hi < lo) hi = lo;
        memBytes = 1u << std::uniform_int_distribution<int>(lo, hi)(rng());
    }
    GeneratorOptions opt;
    opt.memBytes = memBytes;
    Program p = generateProgram(name, cfg.minIns, cfg.maxIns, opt);
    return std::make_shared<Process>(name, std::move(p));
}

std::shared_ptr<Process> makeCustomProcess(const std::string& name, std::uint32_t memBytes,
                                           Program program) {
    program.memBytes = memBytes;
    return std::make_shared<Process>(name, std::move(program));
}
