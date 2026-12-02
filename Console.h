// Console.h for console and screen
#pragma once

#include "Config.h"
#include "Process.h"
#include "ScreenCommands.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

// Console owns no scheduler and no config; everything needed from other roles come in through ConsoleHooks
struct ConsoleHooks{
    // read config.txt, build, and start Scheduler
    // if config is bad, return false and print why (console stays uninitialized)
    std::function<bool()> initialize;

    // start or stop batch generator thread
    std::function<void()> schedulerStart;
    std::function<void()> schedulerStop;

    // print CPU utilization and running/finished summary
    // save it to csopesy-log.txt
    std::function<void()> screenLs;
    std::function<void()> reportUtil;

    // TODO (Role A): Add main-menu hooks for `process-smi` and `vmstat`:
    //   std::function<void()> processSmi;
    //   std::function<void()> vmstat;

    // finds process by name in any state, returns nullptr if it does not exist
    std::function<std::shared_ptr<Process>(const std::string&)> findProcess;

    // [MO2, Role D] takes a process made by Role B (screen -s / -c), gives it an
    // address space (IMemoryManager::createAddressSpace + Process::attachMemory)
    // and puts it in the ready queue. Returns false if that failed.
    std::function<bool(std::shared_ptr<Process>)> submitProcess;

    // [MO2, Role D] the Config that initialize loaded.
    std::function<Config()> getConfig;
};

class Console{
    public:
    explicit Console(ConsoleHooks hooks)
        : hooks_(std::move(hooks)),
          screens_(ScreenHooks{hooks_.findProcess, hooks_.submitProcess, hooks_.getConfig}) {}

    void run();

    private:
    static constexpr const char* kPrompt = "root:\\>";

    bool mainCommand(const std::vector<std::string>& args, const std::string& line);
    void screen(const std::vector<std::string>& args, const std::string& line);
    void handleInitialize();

    void enterScreen(const std::shared_ptr<Process>& proc);

    static std::vector<std::string> tokenize(const std::string& line);
    static void clearScreen();
    static void printBanner();
 
    ConsoleHooks hooks_;
    ScreenCommands screens_;   // [MO2] screen -s / -c / -r
    bool initialized_ = false;
};