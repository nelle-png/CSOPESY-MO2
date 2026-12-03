#pragma once
// ScreenCommands.h  (Role B)
// The three screen flags that create/open processes:
//   screen -s <name> <memory_size>
//   screen -c <name> <memory_size> "<instructions>"
//   screen -r <name>
// (screen -ls is Role A/D's and stays in Console.)

#include "Config.h"
#include "Process.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

struct ScreenHooks {
    std::function<std::shared_ptr<Process>(const std::string&)> findProcess;  // any state, nullptr if none
    // Role D: createAddressSpace + attachMemory + queue the process. false = could not.
    std::function<bool(std::shared_ptr<Process>)> submitProcess;
    std::function<Config()> getConfig;                                        // the loaded config
};

class ScreenCommands {
public:
    explicit ScreenCommands(ScreenHooks hooks) : hooks_(std::move(hooks)) {}

    // `args` is the tokenized line, `line` the raw text (-c needs it for the quoted string).
    // Prints any error itself. Returns the process whose screen should open, or nullptr.
    std::shared_ptr<Process> handle(const std::vector<std::string>& args, const std::string& line);

    static constexpr const char* kUsage =
        "Usage:\n"
        "  screen -s <process name> <memory size>\n"
        "  screen -c <process name> [memory size] \"<instructions>\"\n"
        "  screen -r <process name>\n"
        "  screen -ls\n\n";

private:
    std::shared_ptr<Process> startRandom(const std::string& name, const std::string& size);
    std::shared_ptr<Process> startCustom(const std::string& name, const std::string& size,
                                         const std::string& line);
    std::shared_ptr<Process> resume(const std::string& name);
    std::shared_ptr<Process> submit(const std::shared_ptr<Process>& proc);

    ScreenHooks hooks_;
};
