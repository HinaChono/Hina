// SPDX-License-Identifier: GPL-3.0-or-later
#include "driver.hpp"

#include "codegen.hpp"
#include "diag.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "sema.hpp"
#include "source.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <exception>
#include <fcntl.h>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

constexpr const char* kVersion = "hinac0 0.1.0-stage0";

const char* kUsage =
    "usage: hinac0 --version\n"
    "       hinac0 --help\n"
    "       hinac0 check <file.hina>\n"
    "       hinac0 build <file.hina> -o <output> [--emit-asm <path>]\n";

enum class CompileStatus {
    Ok,
    UserError,
    IoError,
};

bool read_source(const std::filesystem::path& input, std::string& text, std::ostream& err) {
    const std::string path = input.string();
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        err << "hinac0: cannot read '" << path << "': " << std::strerror(errno) << "\n";
        return false;
    }
    struct stat st;
    if (::fstat(fd, &st) != 0) {
        const int saved = errno;
        ::close(fd);
        err << "hinac0: cannot read '" << path << "': " << std::strerror(saved) << "\n";
        return false;
    }
    if (S_ISDIR(st.st_mode)) {
        ::close(fd);
        err << "hinac0: cannot read '" << path << "': Is a directory\n";
        return false;
    }
    std::string content;
    if (S_ISREG(st.st_mode) && st.st_size > 0) {
        content.reserve(static_cast<std::size_t>(st.st_size));
    }
    char buffer[65536];
    for (;;) {
        const ssize_t n = ::read(fd, buffer, sizeof(buffer));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            const int saved = errno;
            ::close(fd);
            err << "hinac0: cannot read '" << path << "': " << std::strerror(saved) << "\n";
            return false;
        }
        if (n == 0) {
            break;
        }
        content.append(buffer, static_cast<std::size_t>(n));
    }
    if (::close(fd) != 0) {
        err << "hinac0: cannot read '" << path << "': " << std::strerror(errno) << "\n";
        return false;
    }
    text = std::move(content);
    return true;
}

// Runs lex -> parse -> check -> codegen, rendering user diagnostics to `err`.
CompileStatus compile_to_asm(const std::filesystem::path& input, std::string& asm_text,
                             std::ostream& err) {
    std::string text;
    if (!read_source(input, text, err)) {
        return CompileStatus::IoError;
    }

    SourceFile source{input.string(), std::move(text)};
    DiagBag diags;
    const auto tokens = lex(source, diags);
    if (diags.has_errors()) {
        err << diags.render(source);
        return CompileStatus::UserError;
    }
    const auto program = parse(tokens, diags);
    if (!program.has_value() || diags.has_errors()) {
        err << diags.render(source);
        return CompileStatus::UserError;
    }
    const auto checked = check(*program, diags);
    if (!checked.has_value() || diags.has_errors()) {
        err << diags.render(source);
        return CompileStatus::UserError;
    }
    asm_text = generate_x86_64(*program, *checked);
    return CompileStatus::Ok;
}

bool write_text_file(const std::filesystem::path& path, const std::string& text,
                     std::ostream& err, const char* what) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        err << "hinac0: cannot write " << what << " '" << path.string() << "'\n";
        return false;
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    const bool wrote_ok = static_cast<bool>(out);
    out.close();
    if (!wrote_ok || out.fail()) {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        err << "hinac0: cannot write " << what << " '" << path.string() << "'\n";
        return false;
    }
    return true;
}

bool write_all_fd(int fd, const std::string& text) {
    std::size_t offset = 0;
    while (offset < text.size()) {
        const ssize_t n = ::write(fd, text.data() + offset, text.size() - offset);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        offset += static_cast<std::size_t>(n);
    }
    return true;
}

// Quotes `s` as a single shell word using POSIX single-quote escaping.
std::string shell_quote(const std::string& s) {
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

// Removes a temporary assembly file on scope exit unless released.
struct TempFileCleanup {
    std::filesystem::path path;
    bool active = false;

    ~TempFileCleanup() {
        if (active && !path.empty()) {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        }
    }
};

// Creates a unique temporary assembly file with mkstemps (mode 0600), writes
// `text` completely, and closes it before returning its path.
bool create_temp_asm_file(const std::string& text, std::filesystem::path& path,
                          std::ostream& err) {
    std::error_code ec;
    const std::filesystem::path temp_dir = std::filesystem::temp_directory_path(ec);
    if (ec) {
        err << "hinac0: cannot determine temporary directory: " << ec.message() << "\n";
        return false;
    }
    std::string tmpl = (temp_dir / "hinac0-asm-XXXXXX.s").string();
    std::vector<char> buffer(tmpl.begin(), tmpl.end());
    buffer.push_back('\0');
    const int fd = ::mkstemps(buffer.data(), 2);
    if (fd < 0) {
        err << "hinac0: cannot create temporary assembly file in '"
            << temp_dir.string() << "': " << std::strerror(errno) << "\n";
        return false;
    }
    path = std::filesystem::path(buffer.data());
    if (!write_all_fd(fd, text)) {
        const int saved = errno;
        ::close(fd);
        std::error_code remove_ec;
        std::filesystem::remove(path, remove_ec);
        err << "hinac0: cannot write temporary assembly file '" << path.string()
            << "': " << std::strerror(saved) << "\n";
        return false;
    }
    if (::close(fd) != 0) {
        const int saved = errno;
        std::error_code remove_ec;
        std::filesystem::remove(path, remove_ec);
        err << "hinac0: cannot write temporary assembly file '" << path.string()
            << "': " << std::strerror(saved) << "\n";
        return false;
    }
    return true;
}

bool link_asm(const std::filesystem::path& asm_path, const std::filesystem::path& output,
              std::ostream& err) {
    std::filesystem::path parent = output.parent_path();
    if (parent.empty()) {
        parent = ".";
    }
    std::string tmpl = (parent / ".hinac0-out-XXXXXX").string();
    std::vector<char> buffer(tmpl.begin(), tmpl.end());
    buffer.push_back('\0');
    const int fd = ::mkstemp(buffer.data());
    if (fd < 0) {
        err << "hinac0: cannot create temporary output in '" << parent.string()
            << "': " << std::strerror(errno) << "\n";
        return false;
    }
    std::filesystem::path temp_output(buffer.data());
    if (::close(fd) != 0) {
        const int saved = errno;
        std::error_code remove_ec;
        std::filesystem::remove(temp_output, remove_ec);
        err << "hinac0: cannot create temporary output in '" << parent.string()
            << "': " << std::strerror(saved) << "\n";
        return false;
    }
    // Let cc create the output fresh (with normal executable permissions).
    {
        std::error_code remove_ec;
        std::filesystem::remove(temp_output, remove_ec);
        if (remove_ec) {
            err << "hinac0: cannot create temporary output in '" << parent.string()
                << "': " << remove_ec.message() << "\n";
            return false;
        }
    }
    TempFileCleanup cleanup;
    cleanup.path = temp_output;
    cleanup.active = true;

    const std::string command = "cc -x assembler " + shell_quote(asm_path.string()) +
                                " -o " + shell_quote(temp_output.string());
    const int status = std::system(command.c_str());
    if (status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        // Only the temporary output is removed; any pre-existing `output`
        // file is left untouched.
        err << "hinac0: link failed for '" << output.string() << "'\n";
        return false;
    }
    std::error_code rename_ec;
    std::filesystem::rename(temp_output, output, rename_ec);
    if (rename_ec) {
        err << "hinac0: cannot replace '" << output.string()
            << "': " << rename_ec.message() << "\n";
        return false;
    }
    cleanup.active = false;
    return true;
}

bool parse_build_args(int argc, char** argv, BuildOptions& options) {
    int i = 2;
    while (i < argc) {
        const std::string arg = argv[i];
        if (arg == "-o") {
            if (!options.output.empty() || i + 1 >= argc) {
                return false;
            }
            options.output = argv[++i];
        } else if (arg == "--emit-asm") {
            if (options.emit_asm.has_value() || i + 1 >= argc) {
                return false;
            }
            options.emit_asm = std::filesystem::path(argv[++i]);
        } else if (arg == "--version" || arg == "--help" || arg.rfind("-", 0) == 0) {
            return false;
        } else {
            if (!options.input.empty()) {
                return false;
            }
            options.input = arg;
        }
        ++i;
    }
    return !options.input.empty() && !options.output.empty();
}

int run_cli_impl(int argc, char** argv, std::ostream& out, std::ostream& err) {
    if (argc < 2) {
        err << kUsage;
        return 2;
    }
    const std::string command = argv[1];
    if (command == "--version") {
        if (argc != 2) {
            err << kUsage;
            return 2;
        }
        out << kVersion << "\n";
        return 0;
    }
    if (command == "--help") {
        if (argc != 2) {
            err << kUsage;
            return 2;
        }
        out << kUsage;
        return 0;
    }
    if (command == "check") {
        if (argc != 3) {
            err << kUsage;
            return 2;
        }
        return check_file(argv[2], out, err);
    }
    if (command == "build") {
        BuildOptions options;
        if (!parse_build_args(argc, argv, options)) {
            err << kUsage;
            return 2;
        }
        return build_file(options, out, err);
    }
    err << kUsage;
    return 2;
}

}  // namespace

int check_file(const std::filesystem::path& input, std::ostream& out, std::ostream& err) {
    (void)out;
    std::string asm_text;
    switch (compile_to_asm(input, asm_text, err)) {
        case CompileStatus::Ok:
            return 0;
        case CompileStatus::UserError:
            return 1;
        case CompileStatus::IoError:
            return 2;
    }
    return 2;
}

int build_file(const BuildOptions& options, std::ostream& out, std::ostream& err) {
    (void)out;
    std::string asm_text;
    const CompileStatus status = compile_to_asm(options.input, asm_text, err);
    if (status == CompileStatus::UserError) {
        return 1;
    }
    if (status == CompileStatus::IoError) {
        return 2;
    }

    std::filesystem::path asm_path;
    TempFileCleanup cleanup;
    if (options.emit_asm.has_value()) {
        asm_path = *options.emit_asm;
        if (!write_text_file(asm_path, asm_text, err, "assembly")) {
            return 2;
        }
    } else {
        if (!create_temp_asm_file(asm_text, asm_path, err)) {
            return 2;
        }
        cleanup.path = asm_path;
        cleanup.active = true;
    }

    if (!link_asm(asm_path, options.output, err)) {
        return 2;
    }
    return 0;
}

int run_cli(int argc, char** argv, std::ostream& out, std::ostream& err) {
    try {
        return run_cli_impl(argc, argv, out, err);
    } catch (const std::exception& e) {
        err << "hinac0: internal error: " << e.what() << "\n";
        return 2;
    } catch (...) {
        err << "hinac0: internal error\n";
        return 2;
    }
}
