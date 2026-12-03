CSOPESY MO2: Multitasking OS
============================

Section:  S01
Members:  Espineli, Nyan
          Guarin, Raine
          Montano, Rovin
          Tolentino, Winelle

Entry point: main.cpp (the main function)


REQUIREMENTS
------------
A C++17 compiler (g++ 9+ or MinGW-w64 on Windows) with pthread support.


BUILD
-----
From the project folder, run (one line):

  g++ -std=c++17 -O2 -static -pthread main.cpp Console.cpp Monitor.cpp Scheduler.cpp Process.cpp Program.cpp Config.cpp BatchGenerator.cpp Report.cpp DemandPagingManager.cpp InstructionParser.cpp ProcessFactory.cpp ScreenCommands.cpp -o csopesy


RUN
---
1. Put config.txt in the same folder as csopesy.exe.
2. Run:  csopesy        (Command Prompt)
         .\csopesy      (PowerShell)
3. Type "initialize" first. No other command works until then.


MAIN MENU COMMANDS
------------------
  initialize                      Read config.txt and start the scheduler
  screen -s <name> <size>         Create a process with random instructions
  screen -c <name> [size] "<instructions>"
                                  Create a process with 1-50 semicolon-separated
                                  instructions. Without a size, the process gets
                                  65536 bytes of address space.
  screen -r <name>                Re-attach to a running process
  screen -ls                      CPU utilization and process lists
  scheduler-start                 Start generating processes (scheduler-test also works)
  scheduler-stop                  Stop generating processes
  report-util                     Save the screen -ls report to csopesy-log.txt
  process-smi                     Memory usage summary and memory held per process
  vmstat                          Memory, CPU tick and paging counters
  exit                            Quit

Memory sizes must be a power of 2 between 64 and 65536 bytes.

Inside a process screen: "process-smi" shows the process's logs, "exit" returns
to the main menu.


OUTPUT FILES
------------
  csopesy-backing-store.txt       Pages currently swapped out to the backing store
  csopesy-log.txt                 Written by report-util
