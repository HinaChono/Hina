// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ast.hpp"
#include "diag.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "source.hpp"

#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

// Reads tests/fixtures/<rel> relative to the stage0 source tree. Throws
// std::runtime_error when the fixture cannot be opened.
inline std::string read_fixture(const char* rel) {
    std::string path = std::string(STAGE0_SOURCE_DIR) + "/tests/fixtures/" + rel;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot read fixture: " + path);
    }
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

// Lexes and parses `text` in one step, recording diagnostics in `diags`.
inline std::optional<Program> parse_text(const std::string& text, DiagBag& diags,
                                         const char* path = "<test>") {
    SourceFile source{path, text};
    auto tokens = lex(source, diags);
    return parse(tokens, diags);
}

// Loads and parses a fixture, using the fixture relative path for diagnostics.
inline std::optional<Program> load_program(const char* rel, DiagBag& diags) {
    return parse_text(read_fixture(rel), diags, rel);
}
