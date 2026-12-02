CSOPESY Major Output 2: Multitasking OS
Section: S01
Members: Espineli, Nyan | Guarin, Raine | Montano, Rovin | Tolentino, Winelle

ENTRY POINT: main.cpp  (main function)

REQUIREMENTS
    A C++17 compiler (g++ 9+ or MinGW-w64 on Windows) with pthread support.

BUILD
    Windows (MinGW-w64):
        g++ -std=c++17 -O2 -static -pthread main.cpp Console.cpp Scheduler.cpp Process.cpp Program.cpp Config.cpp BatchGenerator.cpp Report.cpp DemandPagingManager.cpp InstructionParser.cpp ProcessFactory.cpp ScreenCommands.cpp -o csopesy
    Mac / Linux:
        g++ -std=c++17 -O2 -pthread main.cpp Console.cpp Scheduler.cpp Process.cpp Program.cpp Config.cpp BatchGenerator.cpp Report.cpp DemandPagingManager.cpp InstructionParser.cpp ProcessFactory.cpp ScreenCommands.cpp -o csopesy

RUN
    Put config.txt in the folder you run from, then:
        ./csopesy            (Mac / Linux / WSL)
        .\csopesy.exe        (Windows; use .\csopesy if built with -o csopesy)
    Edit config.txt only; no recompiling is needed to change parameters.

COMMANDS
    initialize                                        read config.txt and start the scheduler & memory manager (must be first)
    scheduler-start / scheduler-test                  generate a dummy process every batch-process-freq CPU ticks
    scheduler-stop                                    stop generating dummy processes
    screen -s <name> <memory_size>                    create a process with random instructions and open its screen
    screen -c <name> <memory_size> "<instructions>"   create a process with custom instructions and open its screen
    screen -r <name>                                  reopen a running process's screen (or report violation / not found)
    screen -ls / screen-ls                            CPU utilization + running/ready/sleeping/finished processes
    report-util                                       same as screen -ls, saved to csopesy-log.txt
    process-smi                                       summarized CPU utilization, memory usage, and running processes
    vmstat                                            detailed memory, CPU ticks, and paging statistics
    exit                                              exit the emulator

  Inside a process screen: process-smi, exit.

OUTPUT FILES
    csopesy-log.txt            written by report-util in the folder you run from
    csopesy-backing-store.txt  written/updated by DemandPagingManager on page eviction/flush
