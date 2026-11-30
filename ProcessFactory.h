#pragma once
// ProcessFactory.h  (Role B)
// How processes get made. Role D calls makeRandomProcess() from scheduler-start;
// the screen command uses all three.

#include "Config.h"
#include "Process.h"

#include <memory>
#include <string>

// "256" -> 256. false unless digits only AND a power of 2 in [64, 65536].
bool parseMemSize(const std::string& text, std::uint32_t& out);

// Random process for scheduler-start / screen -s.
//   memBytes == 0: size is a random power of 2 in [min-mem-per-proc, max-mem-per-proc].
//   Instruction count is drawn from [min-ins, max-ins], and includes READ/WRITE
//   at valid addresses of that size.
// Role D: after this, call mem.createAddressSpace(p->getId(), p->getMemBytes()),
// p->attachMemory(&mem), and queue it.
std::shared_ptr<Process> makeRandomProcess(const std::string& name, const Config& cfg,
                                           std::uint32_t memBytes = 0);

// Process from a parsed `screen -c` program. memBytes must already be validated.
std::shared_ptr<Process> makeCustomProcess(const std::string& name, std::uint32_t memBytes,
                                           Program program);
