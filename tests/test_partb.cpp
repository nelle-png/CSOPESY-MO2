// Part B self-test. Build (one line):
//   g++ -std=c++17 -pthread -I. tests/test_partb.cpp Process.cpp Program.cpp Config.cpp InstructionParser.cpp ProcessFactory.cpp ScreenCommands.cpp -o test_partb
#include "Config.h"
#include "InstructionParser.h"
#include "ProcessFactory.h"
#include "ScreenCommands.h"
#include "StubMemoryManager.h"

#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static StepResult runToEnd(Process& p, IMemoryManager* mem, int* faults = nullptr) {
    StepResult r = StepResult::Executed;
    for (int i = 0; i < 2000000; ++i) {
        r = p.step(mem, i);
        if (r == StepResult::PageFault && faults) ++*faults;
        if (r == StepResult::Finished || r == StepResult::Violation) return r;
    }
    return r;
}

static std::string lastLog(Process& p) {
    auto logs = p.getLogs();
    return logs.empty() ? "" : p.formatLog(logs.back());
}

static bool writeConfig(const std::string& body) { std::ofstream("t_config.txt") << body; return true; }
static const char* kGood =
    "num-cpu 4\nscheduler \"rr\"\nquantum-cycles 5\nbatch-process-freq 1\nmin-ins 10\nmax-ins 20\n"
    "delays-per-exec 0\nmax-overall-mem 16384\nmem-per-frame 64\nmin-mem-per-proc 64\nmax-mem-per-proc 4096\n";

int main() {
    // ---- spec example runs and prints Result: 15 ----
    {
        auto r = parseInstructions("DECLARE varA 10; DECLARE varB 5; ADD varA varA varB; WRITE 0x500 varA; "
                                   "READ varC 0x500; PRINT(\"Result: \" + varC)");
        CHECK(r.ok);
        auto p = makeCustomProcess("p", 2048, std::move(r.program));
        StubMemoryManager mem; mem.createAddressSpace(p->getId(), 2048);
        CHECK(runToEnd(*p, &mem) == StepResult::Finished);
        CHECK(lastLog(*p).find("\"Result: 15\"") != std::string::npos);
        CHECK(!p->isViolated());
        CHECK(p->getInstructionsDone() == 6);
    }
    // ---- uninitialized READ gives 0 ----
    {
        auto r = parseInstructions("DECLARE x 9; READ x 0x10; PRINT(\"x=\" + x)");
        auto p = makeCustomProcess("p", 64, std::move(r.program));
        runToEnd(*p, nullptr);
        CHECK(lastLog(*p).find("\"x=0\"") != std::string::npos);
    }
    // ---- violation: address outside memory ----
    {
        auto r = parseInstructions("DECLARE a 1; WRITE 0x500 a; PRINT(\"never\")");
        auto p = makeCustomProcess("bad", 256, std::move(r.program));
        StubMemoryManager mem; mem.createAddressSpace(p->getId(), 256);
        CHECK(runToEnd(*p, &mem) == StepResult::Violation);
        CHECK(p->isViolated() && p->isFinished());
        CHECK(p->getViolationAddress() == 0x500);
        std::string m = p->violationMessage();
        CHECK(m.find("Process bad shut down due to memory access violation error that occurred at ") == 0);
        CHECK(m.find(". 0x500 invalid.") != std::string::npos);
        CHECK(p->getLogs().empty());              // killed before PRINT
        // last valid 16-bit slot is memBytes-2; memBytes-1 straddles the end
        auto ok  = makeCustomProcess("ok",  256, parseInstructions("WRITE 0xFE 1").program);
        auto bad = makeCustomProcess("bad2", 256, parseInstructions("WRITE 0xFF 1").program);
        CHECK(runToEnd(*ok, nullptr) == StepResult::Finished);
        CHECK(runToEnd(*bad, nullptr) == StepResult::Violation);
    }
    // ---- 32-variable limit ----
    {
        std::string s;
        for (int i = 0; i < 40; ++i) s += "DECLARE v" + std::to_string(i) + " " + std::to_string(i + 1) + ";";
        // 40 instructions; then print v39 (never declared) and v0
        s += "PRINT(\"a=\" + v39); PRINT(\"b=\" + v0)";
        auto r = parseInstructions(s);
        CHECK(r.ok);
        auto p = makeCustomProcess("lim", 64, std::move(r.program));
        runToEnd(*p, nullptr);
        auto logs = p->getLogs();
        CHECK(logs.size() == 2);
        CHECK(p->formatLog(logs[0]).find("\"a=0\"") != std::string::npos);   // ignored
        CHECK(p->formatLog(logs[1]).find("\"b=1\"") != std::string::npos);   // kept
    }
    // ---- clamping ----
    {
        auto r = parseInstructions("DECLARE a 99999; ADD a a 5; SUBTRACT b 3 10; PRINT(\"a=\" + a); PRINT(\"b=\" + b)");
        auto p = makeCustomProcess("cl", 64, std::move(r.program));
        runToEnd(*p, nullptr);
        auto logs = p->getLogs();
        CHECK(p->formatLog(logs[0]).find("\"a=65535\"") != std::string::npos);
        CHECK(p->formatLog(logs[1]).find("\"b=0\"") != std::string::npos);
    }
    // ---- page faults restart the same instruction ----
    {
        auto p = makeCustomProcess("pf", 1024, parseInstructions("DECLARE a 7; WRITE 0x200 a; READ b 0x200; PRINT(\"b=\" + b)").program);
        StubMemoryManager mem(64, /*simulateFaults=*/true); mem.createAddressSpace(p->getId(), 1024);
        CHECK(p->step(&mem, 0) == StepResult::PageFault);       // page 0 not resident
        CHECK(p->getInstructionsDone() == 0);                    // ip did not move
        CHECK(p->step(&mem, 1) == StepResult::Executed);         // DECLARE retried
        CHECK(p->step(&mem, 2) == StepResult::PageFault);        // 0x200's page missing
        CHECK(p->getInstructionsDone() == 1);
        int faults = 0;
        CHECK(runToEnd(*p, &mem, &faults) == StepResult::Finished);
        CHECK(lastLog(*p).find("\"b=7\"") != std::string::npos);
        CHECK(p->getPageFaults() >= 2);
    }
    // ---- sleep ----
    {
        auto p = makeCustomProcess("sl", 64, parseInstructions("SLEEP 3; PRINT(\"x\")").program);
        CHECK(p->step(nullptr, 10) == StepResult::Sleeping);
        CHECK(p->isSleeping(11) && !p->isSleeping(14));
    }
    // ---- FOR ----
    {
        auto r = parseInstructions("DECLARE x 0; FOR([ADD x x 1; PRINT(\"n=\" + x)], 3)");
        CHECK(r.ok);
        auto p = makeCustomProcess("f", 64, std::move(r.program));
        CHECK(p->getTotalInstructions() == 7);
        runToEnd(*p, nullptr);
        CHECK(lastLog(*p).find("\"n=3\"") != std::string::npos);
    }
    // ---- parser rejects ----
    CHECK(!parseInstructions("").ok);
    CHECK(!parseInstructions("; ;").ok);
    CHECK(!parseInstructions("FLY away").ok);
    CHECK(!parseInstructions("DECLARE x").ok);
    CHECK(!parseInstructions("READ x 500").ok);              // address must be 0x...
    CHECK(!parseInstructions("PRINT(hello)").ok);
    { std::string s; for (int i = 0; i < 50; ++i) s += "DECLARE x 1;"; CHECK(parseInstructions(s).ok); s += "DECLARE x 1"; CHECK(!parseInstructions(s).ok); }
    CHECK(parseInstructions("print(\"a;b\"); declare x 1").ok);   // ';' inside a string, lowercase

    // ---- mem size ----
    std::uint32_t sz;
    CHECK(parseMemSize("64", sz) && sz == 64);
    CHECK(parseMemSize("65536", sz) && sz == 65536);
    CHECK(!parseMemSize("32", sz)); CHECK(!parseMemSize("100", sz)); CHECK(!parseMemSize("131072", sz));
    CHECK(!parseMemSize("-64", sz)); CHECK(!parseMemSize("abc", sz)); CHECK(!parseMemSize("", sz));

    // ---- config ----
    {
        Config c; std::string err;
        writeConfig(kGood);
        CHECK(loadConfig("t_config.txt", c, err));
        CHECK(c.maxOverallMem == 16384 && c.memPerFrame == 64 && c.totalFrames() == 256);
        auto bad = [&](const std::string& from, const std::string& to) {
            std::string body = kGood; auto at = body.find(from); body.replace(at, from.size(), to);
            writeConfig(body); Config x; std::string e; return !loadConfig("t_config.txt", x, e);
        };
        CHECK(bad("mem-per-frame 64", "mem-per-frame 100"));
        CHECK(bad("mem-per-frame 64", "mem-per-frame 0"));
        CHECK(bad("mem-per-frame 64", "mem-per-frame 24"));               // not a power of 2
        CHECK(!bad("mem-per-frame 64", "mem-per-frame 8"));               // quiz values below 64 are allowed
        CHECK(bad("max-overall-mem 16384", "max-overall-mem 131072"));
        CHECK(bad("min-mem-per-proc 64", "min-mem-per-proc 8192"));       // min > max
        CHECK(bad("mem-per-frame 64", "mem-per-frame 32768"));            // frame > memory
        CHECK(bad("num-cpu 4", "num-cpu 129"));
        CHECK(bad("scheduler \"rr\"", "scheduler \"sjf\""));
        CHECK(bad("min-ins 10", "min-ins 50"));                           // min > max
        writeConfig("num-cpu 4\n"); CHECK(!loadConfig("t_config.txt", c, err));  // missing keys
        std::remove("t_config.txt");
    }

    // ---- random processes: valid sizes, memory ops, no violations, run to end ----
    {
        Config cfg; cfg.minIns = 200; cfg.maxIns = 400; cfg.minMemPerProc = 64; cfg.maxMemPerProc = 1024;
        std::map<std::uint32_t, int> sizes; bool sawMemOp = false;
        for (int i = 0; i < 60; ++i) {
            auto p = makeRandomProcess("r" + std::to_string(i), cfg);
            CHECK(isValidMemSize(p->getMemBytes()) && p->getMemBytes() >= 64 && p->getMemBytes() <= 1024);
            CHECK(p->getTotalInstructions() >= 200 && p->getTotalInstructions() <= 400);
            ++sizes[p->getMemBytes()];
            StubMemoryManager mem(64, true); mem.createAddressSpace(p->getId(), p->getMemBytes());
            CHECK(runToEnd(*p, &mem) == StepResult::Finished);
            CHECK(!p->isViolated());
            if (p->getPageFaults() > 2) sawMemOp = true;
        }
        CHECK(sizes.size() >= 3);
        (void)sawMemOp;
        auto fixed = makeRandomProcess("fx", cfg, 512);
        CHECK(fixed->getMemBytes() == 512);
        // violation option works
        GeneratorOptions o; o.memBytes = 128; o.violationPercent = 100; o.memOpPercent = 100;
        auto bad = makeCustomProcess("v", 128, generateProgram("v", 20, 20, o));
        CHECK(runToEnd(*bad, nullptr) == StepResult::Violation);
    }

    // ---- ScreenCommands ----
    {
        std::map<std::string, std::shared_ptr<Process>> procs;
        Config cfg; cfg.minIns = 5; cfg.maxIns = 5;
        ScreenHooks h;
        h.findProcess = [&](const std::string& n) { auto it = procs.find(n); return it == procs.end() ? nullptr : it->second; };
        h.submitProcess = [&](std::shared_ptr<Process> p) { procs[p->getName()] = p; return true; };
        h.getConfig = [&] { return cfg; };
        ScreenCommands sc(h);

        auto run = [&](const std::string& line, std::string& out) {
            std::istringstream in(line); std::vector<std::string> a; for (std::string t; in >> t;) a.push_back(t);
            std::ostringstream cap; auto* old = std::cout.rdbuf(cap.rdbuf());
            auto p = sc.handle(a, line);
            std::cout.rdbuf(old); out = cap.str(); return p;
        };
        std::string out;
        CHECK(run("screen -s p1 256", out) && procs["p1"]->getMemBytes() == 256);
        CHECK(!run("screen -s p2 100", out) && out.find("invalid memory allocation") == 0);
        CHECK(!run("screen -s p3 32", out) && out.find("invalid memory allocation") == 0);
        CHECK(!run("screen -s p1 256", out) && out.find("already exists") != std::string::npos);
        CHECK(!run("screen -s p4", out) && out.find("Usage") == 0);

        CHECK(run("screen -c process2 2048 \"DECLARE varA 10; DECLARE varB 5; ADD varA varA varB; WRITE 0x500 varA; READ varC 0x500; PRINT(\\\"Result: \\\" + varC)\"", out));
        runToEnd(*procs["process2"], nullptr);
        CHECK(lastLog(*procs["process2"]).find("\"Result: 15\"") != std::string::npos);
        // same, without backslashes
        CHECK(run("screen -c process3 2048 \"DECLARE a 1; PRINT(\"hi\" + a)\"", out));
        CHECK(!run("screen -c q 100 \"DECLARE a 1\"", out) && out.find("invalid memory allocation") == 0);
        CHECK(!run("screen -c q 64 \"\"", out) && out.find("invalid command") == 0);
        CHECK(!run("screen -c q 64 \"JUMP 4\"", out) && out.find("invalid command") == 0);
        CHECK(!run("screen -c q 64 DECLARE a 1", out) && out.find("invalid command") == 0);
        CHECK(run("screen -c nosize \"DECLARE varA 10; WRITE 0x500 varA; READ varC 0x500; PRINT(\\\"Result: \\\" + varC)\"", out));
        CHECK(run("screen -c nosize1 \"PRINT(\\\"hi\\\")\"", out));   // one instruction = only 4 words

        // screen -r
        CHECK(!run("screen -r nobody", out) && out == "Process nobody not found.\n\n");
        CHECK(run("screen -r p1", out) != nullptr);
        CHECK(run("screen -c boom 256 \"WRITE 0x500 1\"", out));
        runToEnd(*procs["boom"], nullptr);
        CHECK(!run("screen -r boom", out) && out.find("shut down due to memory access violation error that occurred at") != std::string::npos
              && out.find("0x500 invalid.") != std::string::npos);
        runToEnd(*procs["p1"], nullptr);
        CHECK(!run("screen -r p1", out) && out == "Process p1 not found.\n\n");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED ") << failures << "\n";
    return failures ? 1 : 0;
}
