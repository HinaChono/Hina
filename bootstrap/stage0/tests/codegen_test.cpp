// SPDX-License-Identifier: GPL-3.0-or-later
#include "support/run_asm.hpp"
#include "test_harness.hpp"
#include "test_util.hpp"

#include "codegen.hpp"
#include "sema.hpp"

#include <fstream>
#include <optional>
#include <sstream>
#include <string>

namespace {

// Parses, checks, and generates assembly for a fixture. Records CHECK failures
// and returns an empty string when any stage fails.
std::string compile_fixture(const char* rel) {
    DiagBag diags;
    auto program = load_program(rel, diags);
    CHECK(!diags.has_errors());
    CHECK(program.has_value());
    if (!program.has_value()) {
        return {};
    }
    auto checked = check(*program, diags);
    CHECK(!diags.has_errors());
    CHECK(checked.has_value());
    if (!checked.has_value()) {
        return {};
    }
    CHECK(checked->program == &*program);
    return generate_x86_64(*program, *checked);
}

std::string compile_text(const std::string& text) {
    DiagBag diags;
    auto program = parse_text(text, diags);
    CHECK(!diags.has_errors());
    CHECK(program.has_value());
    if (!program.has_value()) {
        return {};
    }
    auto checked = check(*program, diags);
    CHECK(!diags.has_errors());
    CHECK(checked.has_value());
    if (!checked.has_value()) {
        return {};
    }
    return generate_x86_64(*program, *checked);
}

struct LinkCheck {
    bool built = false;
    std::string linker_stderr;
};

// Assembles and links `asm_text` while capturing linker stderr so tests can
// assert the assembler/linker accepted the output without warnings.
LinkCheck assemble_capture_linker_stderr(const std::string& asm_text) {
    LinkCheck result;
    char tmpl[] = "/tmp/hinac0_link_XXXXXX";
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
    const std::string err_path = asm_path + ".err";
    const std::string cmd = "cc -x assembler " +
                            run_asm_detail::shell_quote(asm_path) + " -o " +
                            run_asm_detail::shell_quote(exe_path) + " 2> " +
                            run_asm_detail::shell_quote(err_path);
    const int status = std::system(cmd.c_str());
    result.built = status != -1 && WIFEXITED(status) &&
                   WEXITSTATUS(status) == 0;
    std::ifstream in(err_path, std::ios::binary);
    if (in) {
        std::ostringstream captured;
        captured << in.rdbuf();
        result.linker_stderr = captured.str();
    }
    ::unlink(asm_path.c_str());
    ::unlink(exe_path.c_str());
    ::unlink(err_path.c_str());
    return result;
}

void expect_fixture_exit(const char* rel, int expected_code) {
    const std::string asm_text = compile_fixture(rel);
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build for " << rel << ":\n"
                  << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, expected_code);
}

} // namespace

TEST(codegen_return_42) {
    expect_fixture_exit("valid/return_42.hina", 42);
}

TEST(codegen_arith_fixture) {
    const std::string asm_text = compile_fixture("valid/arith.hina");
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build for arith:\n" << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, 0);
    CHECK_EQ(run.output, std::string("55\n"));
}

TEST(codegen_unary_and_precedence) {
    expect_fixture_exit("valid/unary.hina", 0);
    expect_fixture_exit("valid/precedence.hina", 0);
}

TEST(codegen_nested_calls_six_args) {
    expect_fixture_exit("valid/nested_calls.hina", 0);
}

TEST(codegen_bool_eq) {
    expect_fixture_exit("valid/bool_eq.hina", 0);
}

TEST(codegen_assembly_contract) {
    const std::string asm_text = compile_fixture("valid/return_42.hina");
    CHECK(!asm_text.empty());
    CHECK_CONTAINS(asm_text, ".globl main");
    CHECK_CONTAINS(asm_text, "ret");
    CHECK_CONTAINS(asm_text, ".type main, @function");
    if (!asm_text.empty()) {
        const RunResult run = assemble_and_run(asm_text);
        CHECK(run.built);
        CHECK_EQ(run.exit_code, 42);
    }
}

TEST(codegen_emits_no_calls_for_pure_arithmetic) {
    const std::string return_asm = compile_fixture("valid/return_42.hina");
    CHECK(!return_asm.empty());
    CHECK(return_asm.find("printf") == std::string::npos);

    const std::string arith_asm = compile_fixture("valid/arith.hina");
    CHECK(!arith_asm.empty());
    CHECK_CONTAINS(arith_asm, "printf@PLT");
}

TEST(codegen_marks_non_executable_stack) {
    const std::string asm_text = compile_fixture("valid/return_42.hina");
    CHECK(!asm_text.empty());
    CHECK_CONTAINS(asm_text, ".section .note.GNU-stack,\"\",@progbits");
    if (asm_text.empty()) {
        return;
    }
    const LinkCheck link = assemble_capture_linker_stderr(asm_text);
    CHECK(link.built);
    if (!link.linker_stderr.empty()) {
        std::cerr << "linker stderr:\n" << link.linker_stderr << "\n";
    }
    CHECK_EQ(link.linker_stderr, std::string(""));
}

TEST(codegen_arith_precedence_div_mod_values) {
    const std::string asm_text = compile_text(
        "fn main() -> Int {\n"
        "    if -2 * 3 + 10 / 2 == -1 && -7 % 3 == -1 && 7 / -2 == -3 "
        "&& 7 % -2 == 1 {\n"
        "        return 0\n"
        "    }\n"
        "    return 1\n"
        "}\n");
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build:\n" << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, 0);
}

TEST(codegen_zero_arg_function) {
    const std::string asm_text = compile_text(
        "fn seven() -> Int {\n"
        "    return 7\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return seven()\n"
        "}\n");
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    CHECK_CONTAINS(asm_text, "hina_fn_seven");
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build:\n" << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, 7);
}

TEST(codegen_unit_function_tail_epilogue) {
    const std::string asm_text = compile_text(
        "fn early(flag: Bool) -> Unit {\n"
        "    if flag {\n"
        "        return\n"
        "    }\n"
        "    let x = 2\n"
        "}\n"
        "fn main() -> Int {\n"
        "    early(false)\n"
        "    early(true)\n"
        "    return 0\n"
        "}\n");
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build:\n" << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, 0);
}

TEST(codegen_short_circuit_skips_rhs) {
    const std::string asm_text = compile_text(
        "fn say(x: Int) -> Bool {\n"
        "    __builtin_print_i64(x)\n"
        "    return true\n"
        "}\n"
        "fn main() -> Int {\n"
        "    let a = false && say(1)\n"
        "    let b = true || say(2)\n"
        "    let c = !(false && say(3)) && (true || say(4))\n"
        "    if a == false && b == true && c == true {\n"
        "        return 0\n"
        "    }\n"
        "    return 1\n"
        "}\n");
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build:\n" << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, 0);
    CHECK_EQ(run.output, std::string(""));
}

TEST(codegen_skips_unreachable_statements) {
    const std::string asm_text = compile_text(
        "fn main() -> Int {\n"
        "    return 0\n"
        "    __builtin_print_i64(123)\n"
        "}\n");
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    CHECK(asm_text.find("printf") == std::string::npos);
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build:\n" << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, 0);
    CHECK_EQ(run.output, std::string(""));
}

TEST(codegen_skips_unreachable_after_if_else_return) {
    const std::string asm_text = compile_text(
        "fn f(x: Int) -> Int {\n"
        "    if x > 0 {\n"
        "        return 1\n"
        "    } else {\n"
        "        return 2\n"
        "    }\n"
        "    __builtin_print_i64(99)\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return f(5) - 1\n"
        "}\n");
    CHECK(!asm_text.empty());
    if (asm_text.empty()) {
        return;
    }
    CHECK(asm_text.find("printf") == std::string::npos);
    const RunResult run = assemble_and_run(asm_text);
    if (!run.built) {
        std::cerr << "assembly failed to build:\n" << asm_text << "\n";
    }
    CHECK(run.built);
    CHECK_EQ(run.exit_code, 0);
}
