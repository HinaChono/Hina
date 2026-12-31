// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "source.hpp"

#include <cstdint>
#include <string_view>

enum class TokenKind {
    Ident,
    IntLit,
    KwFn,
    KwLet,
    KwVar,
    KwIf,
    KwElse,
    KwWhile,
    KwReturn,
    KwTrue,
    KwFalse,
    Arrow,
    EqEq,
    NotEq,
    LtEq,
    GtEq,
    AndAnd,
    OrOr,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    Bang,
    Lt,
    Gt,
    Assign,
    LParen,
    RParen,
    LBrace,
    RBrace,
    Comma,
    Colon,
    Newline,
    Eof,
};

struct Token {
    TokenKind kind;
    std::string_view text;
    Span span;
    int64_t int_value = 0;
};
