// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

struct CliResult {
    int exit_code = -1;
    std::string out;
    std::string err;
};

// Quotes `s` for safe use as a single shell word (POSIX single-quote escaping).
inline std::string shell_quote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out += c;
        }
    }
    out += "'";
    return out;
}

// Runs `command` through the shell with stdout and stderr captured separately
// into temporary files, then returns the exit code and both streams.
// Signal termination is reported as 128 + signal number.
inline CliResult run_cli_capture(const std::string& command) {
    CliResult result;

    char out_tmpl[] = "/tmp/hinac0_capture_out_XXXXXX";
    char err_tmpl[] = "/tmp/hinac0_capture_err_XXXXXX";
    const int out_fd = ::mkstemp(out_tmpl);
    if (out_fd < 0) {
        return result;
    }
    const int err_fd = ::mkstemp(err_tmpl);
    if (err_fd < 0) {
        ::close(out_fd);
        ::unlink(out_tmpl);
        return result;
    }
    ::close(out_fd);
    ::close(err_fd);

    const std::string full_command = command + " >" + shell_quote(out_tmpl) +
                                     " 2>" + shell_quote(err_tmpl) + " </dev/null";
    const int status = std::system(full_command.c_str());
    if (status == -1) {
        result.exit_code = -1;
    } else if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exit_code = 128 + WTERMSIG(status);
    }

    auto slurp = [](const char* path) {
        std::ifstream in(path, std::ios::binary);
        std::ostringstream buffer;
        buffer << in.rdbuf();
        return buffer.str();
    };
    result.out = slurp(out_tmpl);
    result.err = slurp(err_tmpl);

    ::unlink(out_tmpl);
    ::unlink(err_tmpl);
    return result;
}
