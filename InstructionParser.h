#pragma once
// InstructionParser.h  (Role B)
// Turns the quoted string of `screen -c` into a Program.
//
//   "DECLARE varA 10; ADD varA varA varB; WRITE 0x500 varA; READ varC 0x500; PRINT(\"Result: \" + varC)"
//
// Instructions (case-insensitive, separated by ';', spaces / commas / parentheses all work as separators):
//   DECLARE var value        ADD var a b          SUBTRACT var a b      SLEEP n
//   READ var 0xADDR          WRITE 0xADDR value   (value = variable or number)
//   PRINT("text")            PRINT("text" + var)
//   FOR([instr; instr; ...], repeats)     body separated by ';', nests up to 3 levels
// Numbers are clamped to uint16 (SLEEP to uint8). Addresses are NOT range-checked here:
// a bad address is a runtime memory-access violation, which is what the process is for.

#include "Program.h"

#include <string>

constexpr int kMaxUserInstructions = 50;   // spec: 1 - 50 instructions

struct ParseResult {
    bool ok = false;
    Program program;       // valid only when ok
    std::string error;     // why it failed (the console still prints just "invalid command")
};

// Counts top-level instructions (a FOR counts as one) and rejects 0 or more than 50.
ParseResult parseInstructions(const std::string& text);
