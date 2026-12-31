// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <optional>
#include <ostream>

struct BuildOptions {
    std::filesystem::path input;
    std::filesystem::path output;
    std::optional<std::filesystem::path> emit_asm;
};

// Type-checks `input` without producing any output. Returns 0 on success,
// 1 on user compile errors (diagnostics on `err`), 2 on IO/system failures.
int check_file(const std::filesystem::path& input, std::ostream& out, std::ostream& err);

// Compiles and links `options.input` to `options.output`. Returns 0 on
// success, 1 on user compile errors, 2 on IO/system/link failures.
int build_file(const BuildOptions& options, std::ostream& out, std::ostream& err);

// CLI entry point: dispatches --version, --help, check and build.
int run_cli(int argc, char** argv, std::ostream& out, std::ostream& err);
