// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

struct RunResult {
    int exit_code = -1;
    std::string output;
    bool built = false;
};

namespace run_asm_detail {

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

inline bool write_all(int fd, const std::string& text) {
    const char* data = text.data();
    std::size_t remaining = text.size();
    while (remaining > 0) {
        const ssize_t written = ::write(fd, data, remaining);
        if (written <= 0) {
            return false;
        }
        data += written;
        remaining -= static_cast<std::size_t>(written);
    }
    return true;
}

} // namespace run_asm_detail

// Writes `asm_text` to a unique temporary `.s` file, assembles and links it
// with `cc -x assembler`, runs the resulting executable capturing stdout, then
// removes the temporary files.
inline RunResult assemble_and_run(const std::string& asm_text) {
    RunResult result;

    char tmpl[] = "/tmp/hinac0_asm_XXXXXX";
    const int fd = ::mkstemp(tmpl);
    if (fd < 0) {
        return result;
    }
    const std::string asm_path = tmpl;
    const bool wrote = run_asm_detail::write_all(fd, asm_text);
    ::close(fd);
    if (!wrote) {
        ::unlink(asm_path.c_str());
        return result;
    }

    const std::string exe_path = asm_path + ".out";
    const std::string cc_cmd = "cc -x assembler " +
                               run_asm_detail::shell_quote(asm_path) + " -o " +
                               run_asm_detail::shell_quote(exe_path) +
                               " >/dev/null 2>&1";
    const int cc_status = std::system(cc_cmd.c_str());
    if (cc_status == -1 || !WIFEXITED(cc_status) ||
        WEXITSTATUS(cc_status) != 0) {
        ::unlink(asm_path.c_str());
        ::unlink(exe_path.c_str());
        return result;
    }
    result.built = true;

    const std::string run_cmd = run_asm_detail::shell_quote(exe_path);
    FILE* pipe = ::popen(run_cmd.c_str(), "r");
    if (!pipe) {
        ::unlink(asm_path.c_str());
        ::unlink(exe_path.c_str());
        return result;
    }
    char buffer[4096];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
        result.output.append(buffer, n);
    }
    const int run_status = ::pclose(pipe);
    if (run_status != -1 && WIFEXITED(run_status)) {
        result.exit_code = WEXITSTATUS(run_status);
    }

    ::unlink(asm_path.c_str());
    ::unlink(exe_path.c_str());
    return result;
}
