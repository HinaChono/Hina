// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "diag.hpp"
#include "source.hpp"
#include "token.hpp"

#include <vector>

// Tokenizes `source`. Never fails hard: lexical errors are appended to
// `diags`, scanning continues, and the returned stream always ends in Eof.
std::vector<Token> lex(const SourceFile& source, DiagBag& diags);
