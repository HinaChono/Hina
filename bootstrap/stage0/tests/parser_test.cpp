// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_harness.hpp"
#include "test_util.hpp"

#include <cstdint>
#include <string>
#include <variant>

TEST(parse_fixture_arith_ast) {
    DiagBag d;
    auto prog = load_program("valid/arith.hina", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    CHECK_EQ(prog->functions.size(), std::size_t{2});
    const auto& square = prog->functions[0];
    CHECK_EQ(square.name, std::string{"square"});
    CHECK_EQ(square.params.size(), std::size_t{1});
    CHECK_EQ(square.params[0].type.kind, TypeKind::Int);
    CHECK_EQ(square.return_type.kind, TypeKind::Int);
    const auto& body = prog->functions[1].body->stmts; // main: var acc, var i, while, if/else
    CHECK_EQ(body.size(), std::size_t{4});
    if (body.size() != 4) return;
    CHECK(std::holds_alternative<WhileStmt>(body[2].node));
    const auto& w = std::get<WhileStmt>(body[2].node);
    const auto& cond = std::get<BinaryExpr>(w.cond->node);
    CHECK(cond.op == BinaryOp::Le);
    CHECK_EQ(std::get<IdentExpr>(cond.lhs->node).name, std::string{"i"});
    CHECK_EQ(std::get<IntLit>(cond.rhs->node).value, 10);
    const auto& ifs = std::get<IfStmt>(body[3].node);
    CHECK(ifs.then_block != nullptr); CHECK(ifs.else_block != nullptr);
    if (!ifs.then_block || !ifs.else_block) return;
    const auto& print_stmt = ifs.then_block->stmts[0];
    CHECK_EQ(std::get<CallExpr>(std::get<ExprStmt>(print_stmt.node).expr->node).callee, std::string{"__builtin_print_i64"});
    const auto& then_ret = ifs.then_block->stmts[1];
    CHECK(std::get<ReturnStmt>(then_ret.node).value != nullptr);
    CHECK_EQ(std::get<IntLit>(std::get<ReturnStmt>(then_ret.node).value->node).value, 0);
    const auto& else_ret = ifs.else_block->stmts[0];
    CHECK(std::get<ReturnStmt>(else_ret.node).value != nullptr);
    CHECK_EQ(std::get<IntLit>(std::get<ReturnStmt>(else_ret.node).value->node).value, 1);
    const auto& acc_init = std::get<LetStmt>(body[0].node);
    CHECK_EQ(acc_init.name, std::string{"acc"});
    CHECK(acc_init.is_var);
    CHECK(!acc_init.annotation.has_value());
    CHECK_EQ(std::get<IntLit>(acc_init.init->node).value, 0);
    CHECK_EQ(std::get<LetStmt>(body[1].node).name, std::string{"i"});
}

TEST(parse_unary_and_precedence) {
    DiagBag d;
    auto prog = parse_text(
        "fn main() -> Int {\n"
        "    let v = 1 + 2 * 3 == 7 && !false\n"
        "    return 0\n"
        "}\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    const auto& stmt = std::get<LetStmt>(prog->functions[0].body->stmts[0].node);
    const auto& root = std::get<BinaryExpr>(stmt.init->node);
    CHECK(root.op == BinaryOp::And);
    const auto& eq = std::get<BinaryExpr>(root.lhs->node);
    CHECK(eq.op == BinaryOp::Eq);
    const auto& add = std::get<BinaryExpr>(eq.lhs->node);
    CHECK(add.op == BinaryOp::Add);
    CHECK(std::holds_alternative<IntLit>(add.lhs->node));
    const auto& mul = std::get<BinaryExpr>(add.rhs->node);
    CHECK(mul.op == BinaryOp::Mul);
    CHECK(std::get<UnaryExpr>(root.rhs->node).op == UnaryOp::Not);
}

TEST(parse_operator_levels_and_associativity) {
    DiagBag d;
    auto prog = parse_text(
        "fn main() -> Int {\n"
        "    let a = 10 - 3 - 2\n"
        "    let b = 1 < 2 == 3 > 2\n"
        "    let c = true || false && false\n"
        "    let d = - -1\n"
        "    return 0\n"
        "}\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    const auto& stmts = prog->functions[0].body->stmts;
    // 10 - 3 - 2 => (10 - 3) - 2 (left-associative).
    const auto& sub = std::get<BinaryExpr>(std::get<LetStmt>(stmts[0].node).init->node);
    CHECK(sub.op == BinaryOp::Sub);
    CHECK(std::holds_alternative<BinaryExpr>(sub.lhs->node));
    CHECK(std::holds_alternative<IntLit>(sub.rhs->node));
    // 1 < 2 == 3 > 2 => (1 < 2) == (3 > 2).
    const auto& eq = std::get<BinaryExpr>(std::get<LetStmt>(stmts[1].node).init->node);
    CHECK(eq.op == BinaryOp::Eq);
    CHECK(std::get<BinaryExpr>(eq.lhs->node).op == BinaryOp::Lt);
    CHECK(std::get<BinaryExpr>(eq.rhs->node).op == BinaryOp::Gt);
    // true || false && false => true || (false && false).
    const auto& or_e = std::get<BinaryExpr>(std::get<LetStmt>(stmts[2].node).init->node);
    CHECK(or_e.op == BinaryOp::Or);
    CHECK(std::get<BoolLit>(or_e.lhs->node).value);
    CHECK(std::get<BinaryExpr>(or_e.rhs->node).op == BinaryOp::And);
    // - -1 => Neg(Neg(1)).
    const auto& outer = std::get<UnaryExpr>(std::get<LetStmt>(stmts[3].node).init->node);
    CHECK(outer.op == UnaryOp::Neg);
    const auto& inner = std::get<UnaryExpr>(outer.operand->node);
    CHECK(inner.op == UnaryOp::Neg);
    CHECK_EQ(std::get<IntLit>(inner.operand->node).value, 1);
}

TEST(parse_syntax_errors) {
    { DiagBag d; auto p = parse_text("fn main( -> Int {\n    return 0\n}\n", d); CHECK(!p.has_value()); CHECK(d.has_errors()); CHECK_CONTAINS(d.diagnostics()[0].message, "expected"); }
    { DiagBag d; auto p = parse_text("fn main() -> Int {\n    let x = 1 +\n    return 0\n}\n", d); CHECK(!p.has_value()); CHECK(d.has_errors()); CHECK(d.diagnostics().size() == 1); CHECK_CONTAINS(d.diagnostics()[0].message, "expected expression"); }
    { DiagBag d; auto p = parse_text("fn main() -> Int {\n    if true {\n        return 1\n    }\n    return 0\n}\n", d); CHECK(!d.has_errors()); CHECK(p.has_value()); }
    { DiagBag d; auto p = parse_text("fn main() -> Int {\n    return 0\n", d); CHECK(!p.has_value()); CHECK(d.has_errors()); }
}

TEST(parse_empty_program) {
    DiagBag d; auto prog = parse_text("", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (prog.has_value()) CHECK(prog->functions.empty());
}

TEST(parse_comment_and_newline_only_program) {
    DiagBag d;
    auto prog = parse_text("// line\n/// doc\n\n/* block\ncomment */\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (prog.has_value()) CHECK(prog->functions.empty());
}

TEST(parse_closing_brace_terminates_statement) {
    {
        DiagBag d;
        auto prog = parse_text("fn main() -> Int { return 0 }", d);
        CHECK(!d.has_errors()); CHECK(prog.has_value());
        if (!prog.has_value()) return;
        const auto& stmts = prog->functions[0].body->stmts;
        CHECK_EQ(stmts.size(), std::size_t{1});
        CHECK(std::get<ReturnStmt>(stmts[0].node).value != nullptr);
        CHECK_EQ(std::get<IntLit>(std::get<ReturnStmt>(stmts[0].node).value->node).value, 0);
    }
    {
        DiagBag d;
        auto prog = parse_text("fn f() -> Int { let x = 1 }", d);
        CHECK(!d.has_errors()); CHECK(prog.has_value());
        if (!prog.has_value()) return;
        CHECK_EQ(prog->functions[0].body->stmts.size(), std::size_t{1});
        CHECK(std::holds_alternative<LetStmt>(prog->functions[0].body->stmts[0].node));
    }
    {
        DiagBag d;
        auto prog = parse_text("fn u() -> Unit { return }", d);
        CHECK(!d.has_errors()); CHECK(prog.has_value());
        if (!prog.has_value()) return;
        const auto& ret = std::get<ReturnStmt>(prog->functions[0].body->stmts[0].node);
        CHECK(ret.value == nullptr);
    }
}

TEST(parse_bare_return_and_unit_function) {
    DiagBag d;
    auto prog = parse_text(
        "fn u() -> Unit {\n"
        "    return\n"
        "}\n"
        "fn main() -> Int {\n"
        "    return 0\n"
        "}\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    CHECK_EQ(prog->functions.size(), std::size_t{2});
    CHECK_EQ(prog->functions[0].return_type.kind, TypeKind::Unit);
    CHECK(std::get<ReturnStmt>(prog->functions[0].body->stmts[0].node).value == nullptr);
}

TEST(parse_block_structure_and_blank_lines) {
    DiagBag d;
    auto prog = parse_text(
        "\n\n"
        "fn empty() -> Unit {}\n"
        "\n"
        "fn main() -> Int {\n"
        "\n"
        "    var x: Int = 1\n"
        "    x = x + 2\n"
        "\n"
        "    while x < 10 {\n"
        "\n"
        "        x = x + 1\n"
        "    }\n"
        "\n"
        "    if x == 10 {\n"
        "        return x\n"
        "    }\n"
        "    return 0\n"
        "}\n"
        "\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    CHECK_EQ(prog->functions.size(), std::size_t{2});
    CHECK(prog->functions[0].body->stmts.empty());
    const auto& stmts = prog->functions[1].body->stmts;
    CHECK_EQ(stmts.size(), std::size_t{5});
    if (stmts.size() != 5) return;
    const auto& let = std::get<LetStmt>(stmts[0].node);
    CHECK(let.is_var);
    CHECK(let.annotation.has_value());
    CHECK(let.annotation->kind == TypeKind::Int);
    CHECK(std::holds_alternative<AssignStmt>(stmts[1].node));
    CHECK_EQ(std::get<AssignStmt>(stmts[1].node).name, std::string{"x"});
    CHECK(std::holds_alternative<WhileStmt>(stmts[2].node));
    const auto& ifs = std::get<IfStmt>(stmts[3].node);
    CHECK(ifs.else_block == nullptr);
    CHECK_EQ(ifs.then_block->stmts.size(), std::size_t{1});
}

TEST(parse_let_with_and_without_annotation) {
    DiagBag d;
    auto prog = parse_text(
        "fn main() -> Int {\n"
        "    let a = 1\n"
        "    let b: Bool = true\n"
        "    return a\n"
        "}\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    const auto& a = std::get<LetStmt>(prog->functions[0].body->stmts[0].node);
    CHECK(!a.annotation.has_value());
    CHECK(!a.is_var);
    const auto& b = std::get<LetStmt>(prog->functions[0].body->stmts[1].node);
    CHECK(b.annotation.has_value());
    CHECK(b.annotation->kind == TypeKind::Bool);
}

TEST(parse_trailing_commas_in_params_and_calls) {
    DiagBag d;
    auto prog = parse_text(
        "fn add(a: Int, b: Int,) -> Int {\n"
        "    return a + b\n"
        "}\n"
        "fn main() -> Int {\n"
        "    let x = add(1, 2,)\n"
        "    return x\n"
        "}\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    CHECK_EQ(prog->functions[0].params.size(), std::size_t{2});
    const auto& call = std::get<CallExpr>(std::get<LetStmt>(prog->functions[1].body->stmts[0].node).init->node);
    CHECK_EQ(call.callee, std::string{"add"});
    CHECK_EQ(call.args.size(), std::size_t{2});
}

TEST(parse_call_with_no_args_and_parens) {
    DiagBag d;
    auto prog = parse_text(
        "fn zero() -> Int { return 0 }\n"
        "fn main() -> Int {\n"
        "    let x = (1 + 2) * 3\n"
        "    let y = zero()\n"
        "    return y\n"
        "}\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    const auto& x = std::get<LetStmt>(prog->functions[1].body->stmts[0].node);
    const auto& mul = std::get<BinaryExpr>(x.init->node);
    CHECK(mul.op == BinaryOp::Mul);
    CHECK(std::get<BinaryExpr>(mul.lhs->node).op == BinaryOp::Add);
    const auto& y = std::get<LetStmt>(prog->functions[1].body->stmts[1].node);
    const auto& call = std::get<CallExpr>(y.init->node);
    CHECK_EQ(call.callee, std::string{"zero"});
    CHECK(call.args.empty());
}

TEST(parse_expr_statement_call) {
    DiagBag d;
    auto prog = parse_text(
        "fn main() -> Int {\n"
        "    __builtin_print_i64(42)\n"
        "    return 0\n"
        "}\n", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    const auto& stmt = std::get<ExprStmt>(prog->functions[0].body->stmts[0].node);
    const auto& call = std::get<CallExpr>(stmt.expr->node);
    CHECK_EQ(call.callee, std::string{"__builtin_print_i64"});
    CHECK_EQ(call.args.size(), std::size_t{1});
}

TEST(parse_recovers_nothing_after_first_syntax_error) {
    {
        DiagBag d;
        auto p = parse_text("fn main() -> Int {\n    let x = 1 return 0\n}\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected newline after statement");
    }
    {
        DiagBag d;
        auto p = parse_text("fn f(x: I64) -> Int {\n    return x\n}\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected type");
    }
    {
        DiagBag d;
        auto p = parse_text("fn main() -> Int {\n    if true {\n        return 1\n    } else if false {\n        return 2\n    }\n    return 0\n}\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
    }
    {
        DiagBag d;
        auto p = parse_text("fn main() -> Int {\n    __builtin_print_i64(1,\n        2)\n    return 0\n}\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
    }
    {
        DiagBag d;
        auto p = parse_text("fn main() -> Int {\n    let x = 1\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
    }
    {
        DiagBag d;
        auto p = parse_text("fn main() -> Int {\n    f() = 1\n    return 0\n}\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected newline after statement");
    }
    {
        DiagBag d;
        auto p = parse_text("let x = 1\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
    }
    {
        DiagBag d;
        auto p = parse_text("fn main() -> Int {\n    return 1 + \n}\n", d);
        CHECK(!p.has_value()); CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected expression");
    }
}

TEST(parse_missing_return_fixture_parses) {
    DiagBag d;
    auto prog = load_program("invalid/missing_return.hina", d);
    CHECK(!d.has_errors()); CHECK(prog.has_value());
    if (!prog.has_value()) return;
    CHECK_EQ(prog->functions.size(), std::size_t{2});
    CHECK_EQ(prog->functions[0].name, std::string{"f"});
    const auto& stmts = prog->functions[0].body->stmts;
    CHECK_EQ(stmts.size(), std::size_t{1});
    CHECK(std::holds_alternative<LetStmt>(stmts[0].node));
    CHECK_EQ(std::get<LetStmt>(stmts[0].node).name, std::string{"x"});
}

TEST(parse_syntax_fixture_fails) {
    DiagBag d;
    auto prog = load_program("invalid/syntax.hina", d);
    CHECK(!prog.has_value()); CHECK(d.has_errors());
    CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
}

TEST(parse_nesting_depth_limit) {
    {
        std::string src = "fn main() -> Int { return ";
        for (int i = 0; i < 10000; ++i) src += '(';
        src += '0';
        for (int i = 0; i < 10000; ++i) src += ')';
        src += " }\n";
        DiagBag d;
        auto prog = parse_text(src, d);
        CHECK(!prog.has_value());
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
        CHECK_CONTAINS(d.diagnostics()[0].message, "nesting depth limit");
    }
    {
        std::string src = "fn main() -> Int {\n    let x = ";
        for (int i = 0; i < 10000; ++i) src += '!';
        src += "true\n    return 0\n}\n";
        DiagBag d;
        auto prog = parse_text(src, d);
        CHECK(!prog.has_value());
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
        CHECK_CONTAINS(d.diagnostics()[0].message, "nesting depth limit");
    }
    {
        std::string src = "fn main() -> Int {\n";
        for (int i = 0; i < 10000; ++i) src += "if true {\n";
        src += "return 0\n";
        for (int i = 0; i < 10000; ++i) src += "}\n";
        src += "}\n";
        DiagBag d;
        auto prog = parse_text(src, d);
        CHECK(!prog.has_value());
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected");
        CHECK_CONTAINS(d.diagnostics()[0].message, "nesting depth limit");
    }
    {
        // Valid inputs well below the limit still parse.
        std::string src = "fn main() -> Int {\n    let x = ";
        for (int i = 0; i < 100; ++i) src += '(';
        src += '1';
        for (int i = 0; i < 100; ++i) src += ')';
        src += "\n    let y = ";
        for (int i = 0; i < 100; ++i) src += '!';
        src += "true\n    return x\n}\n";
        DiagBag d;
        auto prog = parse_text(src, d);
        CHECK(!d.has_errors());
        CHECK(prog.has_value());
    }
    {
        std::string src = "fn main() -> Int {\n";
        for (int i = 0; i < 100; ++i) src += "if true {\n";
        src += "return 0\n";
        for (int i = 0; i < 100; ++i) src += "}\n";
        src += "}\n";
        DiagBag d;
        auto prog = parse_text(src, d);
        CHECK(!d.has_errors());
        CHECK(prog.has_value());
    }
}
