// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ast.hpp"
#include "diag.hpp"

#include <optional>
#include <string>
#include <unordered_map>

struct CheckedProgram {
    const Program* program = nullptr;
    std::unordered_map<const Expr*, TypeKind> expr_types;
    std::unordered_map<const Expr*, std::string> callees; // CallExpr -> callee name
};

// Semantically checks `program`, recording diagnostics in `diags`. Returns the
// checked side tables on success, or std::nullopt if any error was recorded.
std::optional<CheckedProgram> check(const Program& program, DiagBag& diags);
