// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ast.hpp"
#include "diag.hpp"
#include "token.hpp"

#include <optional>
#include <vector>

// Parses the Stage0 v0.1 subset from a token stream produced by lex().
// Stops at the first syntax error, recording one diagnostic in `diags`, and
// returns std::nullopt. On success returns the parsed program.
std::optional<Program> parse(const std::vector<Token>& tokens, DiagBag& diags);
