// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ast.hpp"
#include "sema.hpp"

#include <string>

// Preconditions: check(program, ...) succeeded and checked.program == &program.
// Returns GNU assembler (AT&T syntax) text for x86_64 Linux System V ABI.
std::string generate_x86_64(const Program& program, const CheckedProgram& checked);
