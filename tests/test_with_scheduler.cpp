// Runs Part B processes on the UNCHANGED MO1 Scheduler (it still calls executeStep(tick)).
// Build: g++ -std=c++17 -pthread -I. -I<dir with Scheduler.h/.cpp> tests/test_with_scheduler.cpp Scheduler.cpp Process.cpp Program.cpp Config.cpp ProcessFactory.cpp InstructionParser.cpp -o test_sched
#include "Scheduler.h"
#include "InstructionParser.h"
#include "ProcessFactory.h"
#include "StubMemoryManager.h"
#include <iostream>
#include <thread>

int main() {
    StubMemoryManager mem(64, true);
    Config cfg; cfg.minIns = 300; cfg.maxIns = 600; cfg.maxMemPerProc = 1024;
    Scheduler s(4, true, 5, 0);
    std::vector<std::shared_ptr<Process>> all;
    for (int i = 0; i < 12; ++i) all.push_back(makeRandomProcess("p" + std::to_string(i), cfg));
    all.push_back(makeCustomProcess("boom", 256, parseInstructions("DECLARE a 1; WRITE 0x900 a").program));
    for (auto& p : all) { mem.createAddressSpace(p->getId(), p->getMemBytes()); p->attachMemory(&mem); s.addProcess(p); }
    s.start();
    for (int i = 0; i < 500; ++i) {
        bool done = true; for (auto& p : all) done = done && p->isFinished();
        if (done) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    s.stop();
    int finished = 0; for (auto& p : all) finished += p->isFinished();
    std::cout << finished << "/" << all.size() << " finished; boom violated=" << all.back()->isViolated() << "\n"
              << all.back()->violationMessage() << "\n";
    return (finished == (int)all.size() && all.back()->isViolated()) ? 0 : 1;
}
