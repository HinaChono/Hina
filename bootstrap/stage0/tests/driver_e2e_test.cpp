// SPDX-License-Identifier: GPL-3.0-or-later
#include "support/run_cli_capture.hpp"
#include "test_harness.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

namespace fs = std::filesystem;

// Creates a unique temporary directory and removes it (and its contents) on
// destruction.
struct TempDir {
    fs::path path;

    TempDir() {
        std::string tmpl = (fs::temp_directory_path() / "hinac0_e2e_XXXXXX").string();
        std::vector<char> buffer(tmpl.begin(), tmpl.end());
        buffer.push_back('\0');
        const char* made = ::mkdtemp(buffer.data());
        if (made != nullptr) {
            path = made;
        }
    }

    ~TempDir() {
        if (!path.empty()) {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

std::string fixture(const char* rel) {
    return std::string(STAGE0_SOURCE_DIR) + "/tests/fixtures/" + rel;
}

CliResult hinac0(const std::string& args) {
    return run_cli_capture(shell_quote(HINAC0_BIN) + " " + args);
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

bool path_exists(const fs::path& path) {
    std::error_code ec;
    return fs::exists(path, ec);
}

// Names of `hinac0-*.s` files currently present in the system temp directory.
std::vector<std::string> temp_asm_files() {
    std::vector<std::string> names;
    std::error_code ec;
    const fs::path temp = fs::temp_directory_path(ec);
    if (ec) {
        return names;
    }
    for (const auto& entry : fs::directory_iterator(temp, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("hinac0-", 0) == 0 && entry.path().extension() == ".s") {
            names.push_back(name);
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

}  // namespace

TEST(cli_version_and_help) {
    const CliResult version = hinac0("--version");
    CHECK_EQ(version.exit_code, 0);
    CHECK_EQ(version.out, std::string("hinac0 0.1.0-stage0\n"));
    CHECK(version.err.empty());

    const CliResult help = hinac0("--help");
    CHECK_EQ(help.exit_code, 0);
    CHECK_CONTAINS(help.out, "hinac0 build");
    CHECK_CONTAINS(help.out, "hinac0 check");
    CHECK(help.err.empty());
}

TEST(cli_check_valid_and_invalid) {
    const CliResult ok = hinac0("check " + shell_quote(fixture("valid/arith.hina")));
    CHECK_EQ(ok.exit_code, 0);
    CHECK(ok.out.empty());
    CHECK(ok.err.empty());

    const CliResult bad = hinac0("check " + shell_quote(fixture("invalid/immutable_assign.hina")));
    CHECK_EQ(bad.exit_code, 1);
    CHECK_CONTAINS(bad.err, "immutable_assign.hina:3:");
    CHECK_CONTAINS(bad.err, "cannot assign to immutable binding 'x'");

    TempDir tmp;
    const fs::path missing = tmp.path / "missing_file.hina";
    const CliResult miss = hinac0("check " + shell_quote(missing.string()));
    CHECK_EQ(miss.exit_code, 2);
    CHECK_CONTAINS(miss.err, "cannot read");

    const CliResult dir = hinac0("check " + shell_quote(tmp.path.string()));
    CHECK_EQ(dir.exit_code, 2);
    CHECK_CONTAINS(dir.err, "cannot read");
    CHECK(dir.out.empty());
}

TEST(cli_check_deep_nesting_fails_cleanly) {
    TempDir tmp;
    const fs::path src = tmp.path / "deep.hina";
    {
        std::ofstream out(src, std::ios::binary);
        out << "fn main() -> Int { return ";
        for (int i = 0; i < 20000; ++i) {
            out << '(';
        }
        out << '0';
        for (int i = 0; i < 20000; ++i) {
            out << ')';
        }
        out << " }\n";
    }
    const CliResult result = hinac0("check " + shell_quote(src.string()));
    CHECK_EQ(result.exit_code, 1);
    CHECK_CONTAINS(result.err, "nesting depth limit");
    CHECK_CONTAINS(result.err, "expected");
    CHECK(result.out.empty());
}

TEST(cli_build_runs_fixture) {
    TempDir tmp;
    const fs::path out = tmp.path / "arith";
    const CliResult build = hinac0("build " + shell_quote(fixture("valid/arith.hina")) +
                                   " -o " + shell_quote(out.string()));
    CHECK_EQ(build.exit_code, 0);
    CHECK(path_exists(out));
    CHECK_EQ(::access(out.c_str(), X_OK), 0);

    const CliResult run = run_cli_capture(shell_quote(out.string()));
    CHECK_EQ(run.exit_code, 0);
    CHECK_EQ(run.out, std::string("55\n"));
    CHECK(run.err.empty());
}

TEST(cli_build_failure_does_not_create_output) {
    TempDir tmp;
    const fs::path out = tmp.path / "bad";
    const fs::path asm_path = tmp.path / "bad.s";
    const std::string cmd = "build " + shell_quote(fixture("invalid/type_mismatch.hina")) +
                            " -o " + shell_quote(out.string()) + " --emit-asm " +
                            shell_quote(asm_path.string());

    const CliResult build = hinac0(cmd);
    CHECK_EQ(build.exit_code, 1);
    CHECK(!path_exists(out));
    CHECK(!path_exists(asm_path));
    CHECK_CONTAINS(build.err, "cannot initialize 'x' of type Int with Bool");

    // An existing output file must not be overwritten by a failed build.
    {
        std::ofstream sentinel(out, std::ios::binary);
        sentinel << "sentinel";
    }
    const CliResult second = hinac0(cmd);
    CHECK_EQ(second.exit_code, 1);
    CHECK_EQ(read_file(out), std::string("sentinel"));
    CHECK(!path_exists(asm_path));
}

TEST(cli_emit_asm_matches_contract) {
    TempDir tmp;
    const fs::path out = tmp.path / "r42";
    const fs::path asm_path = tmp.path / "r42.s";
    const std::vector<std::string> before = temp_asm_files();

    const CliResult build = hinac0("build " + shell_quote(fixture("valid/return_42.hina")) +
                                   " -o " + shell_quote(out.string()) + " --emit-asm " +
                                   shell_quote(asm_path.string()));
    CHECK_EQ(build.exit_code, 0);
    CHECK(path_exists(asm_path));
    CHECK_CONTAINS(read_file(asm_path), ".globl main");
    CHECK(temp_asm_files() == before);

    const CliResult run = run_cli_capture(shell_quote(out.string()));
    CHECK_EQ(run.exit_code, 42);
    CHECK(run.out.empty());

    // A subsequent build without --emit-asm must also succeed and clean up.
    const fs::path out2 = tmp.path / "r42b";
    const CliResult build2 = hinac0("build " + shell_quote(fixture("valid/return_42.hina")) +
                                    " -o " + shell_quote(out2.string()));
    CHECK_EQ(build2.exit_code, 0);
    CHECK(path_exists(out2));
    CHECK(temp_asm_files() == before);
}

TEST(cli_build_overwrites_output_only_on_success) {
    TempDir tmp;
    const fs::path out = tmp.path / "prog";
    {
        std::ofstream sentinel(out, std::ios::binary);
        sentinel << "sentinel";
    }
    const CliResult build = hinac0("build " + shell_quote(fixture("valid/return_42.hina")) +
                                   " -o " + shell_quote(out.string()));
    CHECK_EQ(build.exit_code, 0);
    CHECK(path_exists(out));
    const CliResult run = run_cli_capture(shell_quote(out.string()));
    CHECK_EQ(run.exit_code, 42);

    // A pre-existing output file is untouched when compilation fails.
    {
        std::ofstream sentinel(out, std::ios::binary);
        sentinel << "sentinel";
    }
    const CliResult failed = hinac0("build " + shell_quote(fixture("invalid/syntax.hina")) +
                                    " -o " + shell_quote(out.string()));
    CHECK_EQ(failed.exit_code, 1);
    CHECK_EQ(read_file(out), std::string("sentinel"));

    // Rename failure (output path is an existing directory) exits 2 and
    // leaves no temporary output behind.
    const fs::path dir_out = tmp.path / "dir_out";
    std::error_code ec;
    fs::create_directory(dir_out, ec);
    CHECK(!ec);
    const CliResult rename_failed = hinac0(
        "build " + shell_quote(fixture("valid/return_42.hina")) + " -o " +
        shell_quote(dir_out.string()));
    CHECK_EQ(rename_failed.exit_code, 2);
    CHECK(!rename_failed.err.empty());
    CHECK(fs::is_directory(dir_out));
    for (const auto& entry : fs::directory_iterator(tmp.path)) {
        CHECK(entry.path().filename().string().rfind(".hinac0-out-", 0) != 0);
    }
    for (const auto& name : temp_asm_files()) {
        CHECK(name.rfind("hinac0-asm-", 0) != 0);
    }
}

TEST(cli_usage_errors) {
    const CliResult no_args = hinac0("");
    CHECK_EQ(no_args.exit_code, 2);
    CHECK_CONTAINS(no_args.err, "usage:");
    CHECK(no_args.out.empty());

    const CliResult missing_output = hinac0("build " + shell_quote(fixture("valid/return_42.hina")));
    CHECK_EQ(missing_output.exit_code, 2);
    CHECK_CONTAINS(missing_output.err, "usage:");

    const CliResult missing_value =
        hinac0("build " + shell_quote(fixture("valid/return_42.hina")) + " -o");
    CHECK_EQ(missing_value.exit_code, 2);
    CHECK_CONTAINS(missing_value.err, "usage:");

    const CliResult unknown = hinac0("frobnicate");
    CHECK_EQ(unknown.exit_code, 2);
    CHECK_CONTAINS(unknown.err, "usage:");
}

TEST(cli_build_path_with_spaces) {
    TempDir tmp;
    const fs::path dir = tmp.path / "dir with spaces";
    std::error_code ec;
    fs::create_directories(dir, ec);
    CHECK(!ec);
    const fs::path out = dir / "out bin";
    const fs::path asm_path = dir / "asm file.s";

    const CliResult build = hinac0("build " + shell_quote(fixture("valid/return_42.hina")) +
                                   " -o " + shell_quote(out.string()) + " --emit-asm " +
                                   shell_quote(asm_path.string()));
    CHECK_EQ(build.exit_code, 0);
    CHECK(path_exists(out));
    CHECK(path_exists(asm_path));

    const CliResult run = run_cli_capture(shell_quote(out.string()));
    CHECK_EQ(run.exit_code, 42);
    CHECK(run.out.empty());
}

TEST(cli_lexer_error_syntax_fixture) {
    const CliResult result = hinac0("check " + shell_quote(fixture("invalid/syntax.hina")));
    CHECK_EQ(result.exit_code, 1);
    CHECK_CONTAINS(result.err, ": error:");
    CHECK_CONTAINS(result.err, "syntax.hina:");
    CHECK(result.out.empty());
}
