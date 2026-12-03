// ScreenCommands.cpp  (Role B)
#include "ScreenCommands.h"

#include "InstructionParser.h"
#include "ProcessFactory.h"

#include <cctype>
#include <iostream>

namespace {

// Everything after the first `n` whitespace-separated words.
std::string afterWords(const std::string& line, int n) {
    std::size_t pos = 0;
    for (int w = 0; w < n; ++w) {
        while (pos < line.size() && std::isspace(static_cast<unsigned char>(line[pos]))) ++pos;
        while (pos < line.size() && !std::isspace(static_cast<unsigned char>(line[pos]))) ++pos;
    }
    return line.substr(pos);
}

// Text between the first and last double quote; \" becomes ".
bool extractQuoted(const std::string& s, std::string& out) {
    std::size_t a = s.find('"'), b = s.rfind('"');
    if (a == std::string::npos || b == a) return false;
    std::string raw = s.substr(a + 1, b - a - 1);
    out.clear();
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '"') { out += '"'; ++i; }
        else out += raw[i];
    }
    return true;
}

}  // namespace

std::shared_ptr<Process> ScreenCommands::handle(const std::vector<std::string>& args,
                                                const std::string& line) {
    if (args.size() == 4 && args[1] == "-s") return startRandom(args[2], args[3]);
    if (args.size() >= 4 && args[1] == "-c") return startCustom(args[2], args[3], line);
    if (args.size() == 3 && args[1] == "-r") return resume(args[2]);
    std::cout << kUsage;
    return nullptr;
}

std::shared_ptr<Process> ScreenCommands::submit(const std::shared_ptr<Process>& proc) {
    if (!hooks_.submitProcess || !hooks_.submitProcess(proc)) {
        std::cout << "Could not create process " << proc->getName() << ".\n\n";
        return nullptr;
    }
    return proc;
}

std::shared_ptr<Process> ScreenCommands::startRandom(const std::string& name, const std::string& size) {
    if (hooks_.findProcess(name)) {
        std::cout << "Process " << name << " already exists.\n\n";
        return nullptr;
    }
    std::uint32_t bytes;
    if (!parseMemSize(size, bytes)) {
        std::cout << "invalid memory allocation\n\n";
        return nullptr;
    }
    return submit(makeRandomProcess(name, hooks_.getConfig(), bytes));
}

std::shared_ptr<Process> ScreenCommands::startCustom(const std::string& name, const std::string& size,
                                                     const std::string& line) {
    if (hooks_.findProcess(name)) {
        std::cout << "Process " << name << " already exists.\n\n";
        return nullptr;
    }
    bool noSize = !size.empty() && size[0] == '"';
    std::uint32_t bytes;
    if (noSize) {
        bytes = 65536;   //largest size the spec allows; demand paging means unused pages cost nothing
    } else if (!parseMemSize(size, bytes)) {
        std::cout << "invalid memory allocation\n\n";
        return nullptr;
    }
    std::string text;
    if (!extractQuoted(afterWords(line, noSize ? 3 : 4), text)) {
        std::cout << "invalid command\n\n";
        return nullptr;
    }
    ParseResult parsed = parseInstructions(text);
    if (!parsed.ok) {
        std::cout << "invalid command\n  (" << parsed.error << ")\n\n";
        return nullptr;
    }
    return submit(makeCustomProcess(name, bytes, std::move(parsed.program)));
}

std::shared_ptr<Process> ScreenCommands::resume(const std::string& name) {
    std::shared_ptr<Process> proc = hooks_.findProcess(name);
    if (!proc) {
        std::cout << "Process " << name << " not found.\n\n";
        return nullptr;
    }
    if (proc->isViolated()) {   // killed by a bad address: tell the user why
        std::cout << proc->violationMessage() << "\n\n";
        return nullptr;
    }
    if (proc->isFinished()) {
        std::cout << "Process " << name << " not found.\n\n";
        return nullptr;
    }
    return proc;
}
