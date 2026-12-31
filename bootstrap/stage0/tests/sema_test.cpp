// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_harness.hpp"
#include "test_util.hpp"

#include "sema.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {

std::string messages(const DiagBag& diags) {
    std::string out;
    for (const auto& diag : diags.diagnostics()) {
        out += diag.message;
        out += '\n';
    }
    return out;
}

void expect_sema_error(const std::string& text, const std::string& needle) {
    DiagBag diags;
    auto program = parse_text(text, diags);
    CHECK(!diags.has_errors());
    CHECK(program.has_value());
    if (!program.has_value()) {
        return;
    }
    auto checked = check(*program, diags);
    CHECK(diags.has_errors());
    CHECK(!checked.has_value());
    CHECK_CONTAINS(messages(diags), needle);
}

bool expect_sema_ok(const std::string& text) {
    DiagBag diags;
    auto program = parse_text(text, diags);
    if (diags.has_errors() || !program.has_value()) {
        return false;
    }
    auto checked = check(*program, diags);
    return !diags.has_errors() && checked.has_value();
}

void collect_expr(const Expr& expr, std::vector<const Expr*>& exprs,
                  std::vector<std::pair<const Expr*, std::string>>& calls) {
    exprs.push_back(&expr);
    if (const auto* unary = std::get_if<UnaryExpr>(&expr.node)) {
        if (unary->operand) {
            collect_expr(*unary->operand, exprs, calls);
        }
    } else if (const auto* binary = std::get_if<BinaryExpr>(&expr.node)) {
        if (binary->lhs) {
            collect_expr(*binary->lhs, exprs, calls);
        }
        if (binary->rhs) {
            collect_expr(*binary->rhs, exprs, calls);
        }
    } else if (const auto* call = std::get_if<CallExpr>(&expr.node)) {
        calls.emplace_back(&expr, call->callee);
        for (const auto& arg : call->args) {
            if (arg) {
                collect_expr(*arg, exprs, calls);
            }
        }
    }
}

void collect_block(const Block* block, std::vector<const Expr*>& exprs,
                   std::vector<std::pair<const Expr*, std::string>>& calls);

void collect_stmt(const Stmt& stmt, std::vector<const Expr*>& exprs,
                  std::vector<std::pair<const Expr*, std::string>>& calls) {
    if (const auto* let = std::get_if<LetStmt>(&stmt.node)) {
        if (let->init) {
            collect_expr(*let->init, exprs, calls);
        }
    } else if (const auto* assign = std::get_if<AssignStmt>(&stmt.node)) {
        if (assign->value) {
            collect_expr(*assign->value, exprs, calls);
        }
    } else if (const auto* expr_stmt = std::get_if<ExprStmt>(&stmt.node)) {
        if (expr_stmt->expr) {
            collect_expr(*expr_stmt->expr, exprs, calls);
        }
    } else if (const auto* if_stmt = std::get_if<IfStmt>(&stmt.node)) {
        if (if_stmt->cond) {
            collect_expr(*if_stmt->cond, exprs, calls);
        }
        collect_block(if_stmt->then_block.get(), exprs, calls);
        collect_block(if_stmt->else_block.get(), exprs, calls);
    } else if (const auto* while_stmt = std::get_if<WhileStmt>(&stmt.node)) {
        if (while_stmt->cond) {
            collect_expr(*while_stmt->cond, exprs, calls);
        }
        collect_block(while_stmt->body.get(), exprs, calls);
    } else if (const auto* ret = std::get_if<ReturnStmt>(&stmt.node)) {
        if (ret->value) {
            collect_expr(*ret->value, exprs, calls);
        }
    }
}

void collect_block(const Block* block, std::vector<const Expr*>& exprs,
                   std::vector<std::pair<const Expr*, std::string>>& calls) {
    if (!block) {
        return;
    }
    for (const auto& stmt : block->stmts) {
        collect_stmt(stmt, exprs, calls);
    }
}

} // namespace

TEST(sema_all_valid_fixtures) {
    const std::vector<std::string> fixtures = {
        "valid/arith.hina",
        "valid/bool_eq.hina",
        "valid/nested_calls.hina",
        "valid/precedence.hina",
        "valid/return_42.hina",
        "valid/unary.hina",
    };
    for (const auto& fixture : fixtures) {
        DiagBag diags;
        auto program = load_program(fixture.c_str(), diags);
        CHECK(!diags.has_errors());
        CHECK(program.has_value());
        if (!program.has_value()) {
            continue;
        }
        auto checked = check(*program, diags);
        CHECK(!diags.has_errors());
        CHECK(checked.has_value());
        if (!checked.has_value()) {
            continue;
        }
        CHECK(checked->program == &*program);

        std::vector<const Expr*> exprs;
        std::vector<std::pair<const Expr*, std::string>> calls;
        for (const auto& fn : program->functions) {
            collect_block(fn.body.get(), exprs, calls);
        }
        for (const Expr* expr : exprs) {
            CHECK(checked->expr_types.find(expr) != checked->expr_types.end());
        }
        CHECK_EQ(checked->callees.size(), calls.size());
        for (const auto& [expr, callee] : calls) {
            auto it = checked->callees.find(expr);
            CHECK(it != checked->callees.end());
            if (it != checked->callees.end()) {
                CHECK_EQ(it->second, callee);
            }
        }

        if (fixture == "valid/arith.hina") {
            bool found_print = false;
            for (const auto& [expr, callee] : calls) {
                if (callee != "__builtin_print_i64") {
                    continue;
                }
                found_print = true;
                auto it = checked->callees.find(expr);
                CHECK(it != checked->callees.end());
                if (it != checked->callees.end()) {
                    CHECK_EQ(it->second, std::string{"__builtin_print_i64"});
                }
                auto type_it = checked->expr_types.find(expr);
                CHECK(type_it != checked->expr_types.end());
                if (type_it != checked->expr_types.end()) {
                    CHECK(type_it->second == TypeKind::Unit);
                }
            }
            CHECK(found_print);
        }
    }
}

TEST(sema_main_signature) {
    const std::string needle = "program must define 'fn main() -> Int'";
    expect_sema_error("", needle);
    expect_sema_error("fn main(x: Int) -> Int {\n    return 0\n}\n", needle);
    expect_sema_error("fn main() -> Bool {\n    return true\n}\n", needle);
    expect_sema_error("fn main() -> Unit {\n    return\n}\n", needle);
}

TEST(sema_let_vs_var) {
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = 1\n"
        "    x = 2\n"
        "    return 0\n"
        "}\n",
        "cannot assign to immutable binding 'x'");
    CHECK(expect_sema_ok(
        "fn main() -> Int {\n"
        "    var x = 1\n"
        "    x = 2\n"
        "    return x\n"
        "}\n"));
}

TEST(sema_parameters_are_immutable) {
    expect_sema_error(
        "fn f(x: Int) -> Int {\n"
        "    x = 2\n"
        "    return x\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return f(1)\n"
        "}\n",
        "cannot assign to immutable binding 'x'");
}

TEST(sema_scopes_and_duplicates) {
    expect_sema_error(
        "fn f(x: Int, x: Int) -> Int {\n"
        "    return x\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "duplicate name 'x'");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = 1\n"
        "    let x = 2\n"
        "    return 0\n"
        "}\n",
        "duplicate name 'x'");
    expect_sema_error(
        "fn f() -> Int {\n"
        "    return 0\n"
        "}\n"
        "fn f() -> Int {\n"
        "    return 1\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "duplicate name 'f'");

    // A nested block may shadow an outer name.
    CHECK(expect_sema_ok(
        "fn main() -> Int {\n"
        "    let x = 1\n"
        "    if true {\n"
        "        let x = 2\n"
        "        return x\n"
        "    }\n"
        "    return x\n"
        "}\n"));
    // The function body block is nested inside the parameter scope, so a body
    // local may shadow a parameter.
    CHECK(expect_sema_ok(
        "fn f(x: Int) -> Int {\n"
        "    let x = 2\n"
        "    return x\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return f(1)\n"
        "}\n"));
    // A declaration inside an if block is not visible after the block.
    expect_sema_error(
        "fn main() -> Int {\n"
        "    if true {\n"
        "        let y = 1\n"
        "    }\n"
        "    return y\n"
        "}\n",
        "undefined name 'y'");
}

TEST(sema_type_rules) {
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x: Int = true\n"
        "    return 0\n"
        "}\n",
        "cannot initialize 'x' of type Int with Bool");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    if 1 {\n"
        "    }\n"
        "    return 0\n"
        "}\n",
        "condition must be Bool");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    while 1 {\n"
        "    }\n"
        "    return 0\n"
        "}\n",
        "condition must be Bool");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = 1 + true\n"
        "    return 0\n"
        "}\n",
        "operator '+' expects Int operands");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = true && 1\n"
        "    return 0\n"
        "}\n",
        "operator '&&' expects Bool operands");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = 1 == true\n"
        "    return 0\n"
        "}\n",
        "operator '==' expects operands of the same type");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = 1\n"
        "    x\n"
        "    return 0\n"
        "}\n",
        "expression statement must have type Unit");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    __builtin_print_i64(true)\n"
        "    return 0\n"
        "}\n",
        "argument 1 of '__builtin_print_i64' expects Int, got Bool");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = missing\n"
        "    return 0\n"
        "}\n",
        "undefined name 'missing'");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = missing(1)\n"
        "    return 0\n"
        "}\n",
        "undefined function 'missing'");
    expect_sema_error(
        "fn f(a: Int) -> Int {\n"
        "    return a\n"
        "}\n"
        "fn main() -> Int {\n"
        "    let x = f(1, 2)\n"
        "    return 0\n"
        "}\n",
        "function 'f' expects 1 arguments, got 2");
    expect_sema_error(
        "fn f(a: Int, b: Int, c: Int, d: Int, e: Int, f: Int, g: Int) -> Int {\n"
        "    return a\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "has more than 6 parameters");
    expect_sema_error(
        "fn __builtin_print_i64(x: Int) -> Unit {\n"
        "    return\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "reserved builtin");
    expect_sema_error(
        "fn g() -> Unit {\n"
        "    return\n"
        "}\n"
        "fn main() -> Int {\n"
        "    let x = g()\n"
        "    return 0\n"
        "}\n",
        "cannot initialize 'x' with Unit");
    expect_sema_error(
        "fn g() -> Unit {\n"
        "    return\n"
        "}\n"
        "fn main() -> Int {\n"
        "    let x: Int = g()\n"
        "    return 0\n"
        "}\n",
        "cannot initialize 'x' of type Int with Unit");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    var x = 1\n"
        "    x = true\n"
        "    return 0\n"
        "}\n",
        "cannot assign value of type Bool to 'x' of type Int");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    missing = 1\n"
        "    return 0\n"
        "}\n",
        "undefined name 'missing'");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    __builtin_print_i64(1, 2)\n"
        "    return 0\n"
        "}\n",
        "function '__builtin_print_i64' expects 1 arguments, got 2");
}

TEST(sema_return_paths) {
    CHECK(expect_sema_ok(
        "fn f() -> Int {\n"
        "    if true {\n"
        "        return 1\n"
        "    } else {\n"
        "        return 2\n"
        "    }\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n"));
    expect_sema_error(
        "fn f() -> Int {\n"
        "    if true {\n"
        "        return 1\n"
        "    }\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "function 'f' must return a value on all paths");
    expect_sema_error(
        "fn f() -> Int {\n"
        "    while true {\n"
        "        return 1\n"
        "    }\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "function 'f' must return a value on all paths");
    expect_sema_error(
        "fn f() -> Int {\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "function 'f' must return a value on all paths");
    CHECK(expect_sema_ok(
        "fn f() -> Int {\n"
        "    return 1\n"
        "    let x = 2\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n"));
    // Unreachable statements are not semantically checked.
    CHECK(expect_sema_ok(
        "fn main() -> Int {\n"
        "    return 0\n"
        "    let x: Int = true\n"
        "    missing = 1\n"
        "}\n"));
    CHECK(expect_sema_ok(
        "fn f() -> Unit {\n"
        "    return\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n"));
    CHECK(expect_sema_ok(
        "fn f() -> Unit {\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n"));
    expect_sema_error(
        "fn f() -> Int {\n"
        "    return\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "return type mismatch: expected Int, got Unit");
    expect_sema_error(
        "fn f() -> Unit {\n"
        "    return 1\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n",
        "return type mismatch: expected Unit, got Int");
}

TEST(sema_unary_binary) {
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = -true\n"
        "    return 0\n"
        "}\n",
        "unary '-' expects Int");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = !1\n"
        "    return 0\n"
        "}\n",
        "unary '!' expects Bool");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = true < false\n"
        "    return 0\n"
        "}\n",
        "operator '<' expects Int operands");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = true || 1\n"
        "    return 0\n"
        "}\n",
        "operator '||' expects Bool operands");
    expect_sema_error(
        "fn main() -> Int {\n"
        "    let x = true != 1\n"
        "    return 0\n"
        "}\n",
        "operator '!=' expects operands of the same type");

    DiagBag diags;
    auto program = parse_text(
        "fn g() -> Unit {\n"
        "    return\n"
        "}\n"
        "fn main() -> Int {\n"
        "    let a = -1\n"
        "    let b = 1 + 2 * 3\n"
        "    let c = 1 < 2\n"
        "    let d = 1 == 2\n"
        "    let e = true && false\n"
        "    let f = true || false\n"
        "    let h = !true\n"
        "    g()\n"
        "    __builtin_print_i64(a)\n"
        "    return 0\n"
        "}\n",
        diags);
    CHECK(!diags.has_errors());
    CHECK(program.has_value());
    if (!program.has_value()) {
        return;
    }
    auto checked = check(*program, diags);
    CHECK(!diags.has_errors());
    CHECK(checked.has_value());
    if (!checked.has_value()) {
        return;
    }

    const auto& body = program->functions[1].body->stmts;
    CHECK_EQ(body.size(), std::size_t{10});
    if (body.size() != 10) {
        return;
    }
    auto init_type = [&](std::size_t index) -> TypeKind {
        const auto& let = std::get<LetStmt>(body[index].node);
        return checked->expr_types.at(let.init.get());
    };
    CHECK(init_type(0) == TypeKind::Int);
    CHECK(init_type(1) == TypeKind::Int);
    CHECK(init_type(2) == TypeKind::Bool);
    CHECK(init_type(3) == TypeKind::Bool);
    CHECK(init_type(4) == TypeKind::Bool);
    CHECK(init_type(5) == TypeKind::Bool);
    CHECK(init_type(6) == TypeKind::Bool);
    const auto& unit_call = std::get<ExprStmt>(body[7].node).expr;
    CHECK(checked->expr_types.at(unit_call.get()) == TypeKind::Unit);
    CHECK_EQ(checked->callees.at(unit_call.get()), std::string{"g"});
    const auto& print_call = std::get<ExprStmt>(body[8].node).expr;
    CHECK(checked->expr_types.at(print_call.get()) == TypeKind::Unit);
    CHECK_EQ(checked->callees.at(print_call.get()), std::string{"__builtin_print_i64"});
}
