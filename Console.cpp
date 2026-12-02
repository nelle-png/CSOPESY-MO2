// Console.cpp for console and screen
#include "Console.h"

#include <cstdlib>
#include <iostream>
#include <sstream>

std::vector<std::string> Console::tokenize(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> out;
    std::string tok;
    while (in >> tok) out.push_back(tok);
    return out;
}
 
void Console::clearScreen(){
#ifdef _WIN32
    std::system("cls");
#else
    std::cout << "\033[2J\033[3J\033[H" << std::flush;
#endif
}
 
void Console::printBanner(){
    std::cout << R"BANNER(
  ____ ____   ___  ____  _____ ______   __
 / ___/ ___| / _ \|  _ \| ____/ ___\ \ / /
| |   \___ \| | | | |_) |  _| \___ \\ V /
| |___ ___) | |_| |  __/| |___ ___) || |
 \____|____/ \___/|_|   |_____|____/ |_|
)BANNER";
    std::cout << "----------------------------------------\n"
                 "Welcome to CSOPESY Emulator!\n"
                 "\nDevelopers:\n"
                 "  Espineli, Nyan\n"
                 "  Guarin, Raine\n"
                 "  Montano, Rovin\n"
                 "  Tolentino, Winelle\n"
                 "\nLast updated: 11-03-2026\n"
                 "----------------------------------------\n\n";
}
 
// main loop
void Console::run(){
    clearScreen();
    printBanner();
 
    std::string line;
    while(true){
        std::cout << kPrompt << std::flush;
        if(!std::getline(std::cin, line)) break;
 
        std::vector<std::string> args = tokenize(line);
        if(args.empty()) continue;
        if(!mainCommand(args, line)) break;
    }
}
 
bool Console::mainCommand(const std::vector<std::string>& args, const std::string& line){
    const std::string& cmd = args[0];
 
    // exit works even before initialize
    if(cmd == "exit"){
        if(args.size() != 1) {
            std::cout << "Usage: exit\n";
            return true;
        }
        return false;
    }
 
    // until successfully initialized, everything else is locked
    if(!initialized_){
        if(cmd == "initialize"){
            if (args.size() != 1) std::cout << "Usage: initialize\n\n";
            else handleInitialize();
        } else{
            std::cout << "Please run 'initialize' first.\n\n";
        }
        return true;
    }
 
    if(cmd == "initialize"){
        std::cout << "Already initialized.\n\n";
    } else if(cmd == "screen"){
        screen(args, line);
    } else if(cmd == "screen-ls" && args.size() == 1){
        hooks_.screenLs();   // spec writes it "screen-ls"
    } else if((cmd == "scheduler-start" || cmd == "scheduler-test") && args.size() == 1){
        hooks_.schedulerStart();
    } else if(cmd == "scheduler-stop" && args.size() == 1){
        hooks_.schedulerStop();
    } else if(cmd == "report-util" && args.size() == 1){
        hooks_.reportUtil();
    } else if(cmd == "process-smi" && args.size() == 1){
        if(hooks_.processSmi) hooks_.processSmi();
        else std::cout << "process-smi is not configured.\n\n";
    } else if(cmd == "vmstat" && args.size() == 1){
        if(hooks_.vmstat) hooks_.vmstat();
        else std::cout << "vmstat is not configured.\n\n";
    } else if(cmd == "scheduler-start" || cmd == "scheduler-test" || cmd == "scheduler-stop" ||
              cmd == "report-util" || cmd == "screen-ls" || cmd == "process-smi" || cmd == "vmstat") {
        std::cout << "Usage: " << cmd << "\n";
    } else{
        std::cout << "Unknown command: " << cmd << "\n";
    }
    return true;
}
 
void Console::handleInitialize(){
    if(hooks_.initialize()) {
        initialized_ = true;
        std::cout << "Initialized.\n\n";
    }
}
 
// screen command: -ls is handled here; -s / -c / -r live in ScreenCommands (Role B)
void Console::screen(const std::vector<std::string>& args, const std::string& line) {
    if(args.size() == 2 && args[1] == "-ls") {
        hooks_.screenLs();
        return;
    }
    std::shared_ptr<Process> proc = screens_.handle(args, line);
    if(proc) enterScreen(proc);
}
 
// process screen
void Console::enterScreen(const std::shared_ptr<Process>& proc){
    clearScreen();
    std::cout << proc->smiReport() << "\n";
 
    std::string line;
    while (true) {
        std::cout << kPrompt << std::flush;
        if (!std::getline(std::cin, line)) break;
 
        std::vector<std::string> args = tokenize(line);
        if (args.empty()) continue;
 
        if (args.size() == 1 && args[0] == "exit") {
            break;
        } else if (args.size() == 1 && args[0] == "process-smi") {
            std::cout << "\n" << proc->smiReport() << "\n";
        } else {
            std::cout << "Unknown command. Available: process-smi, exit\n\n";
        }
    }
 
    clearScreen();
    printBanner();
}