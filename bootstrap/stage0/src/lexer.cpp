// SPDX-License-Identifier: GPL-3.0-or-later
#include "lexer.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isIdentStart(char c) { return isAlpha(c) || c == '_'; }
bool isIdentContinue(char c) { return isAlpha(c) || isDigit(c) || c == '_'; }

int digitValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool isDigitForBase(char c, int base) {
    int d = digitValue(c);
    return d >= 0 && d < base;
}

TokenKind keywordKind(std::string_view text, TokenKind fallback) {
    if (text == "fn") return TokenKind::KwFn;
    if (text == "let") return TokenKind::KwLet;
    if (text == "var") return TokenKind::KwVar;
    if (text == "if") return TokenKind::KwIf;
    if (text == "else") return TokenKind::KwElse;
    if (text == "while") return TokenKind::KwWhile;
    if (text == "return") return TokenKind::KwReturn;
    if (text == "true") return TokenKind::KwTrue;
    if (text == "false") return TokenKind::KwFalse;
    return fallback;
}

class Lexer {
public:
    Lexer(const SourceFile& source, DiagBag& diags)
        : text_(source.text), diags_(diags) {}

    std::vector<Token> run() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t') {
                advanceByte();
            } else if (c == '\r') {
                if (pos_ + 1 < text_.size() && text_[pos_ + 1] == '\n') {
                    emitNewline();
                } else {
                    advanceByte();
                }
            } else if (c == '\n') {
                emitNewline();
            } else if (c == '/' && peek(1) == '/') {
                skipLineComment();
            } else if (c == '/' && peek(1) == '*') {
                skipBlockComment();
            } else if (isDigit(c)) {
                lexNumber();
            } else if (isIdentStart(c)) {
                lexIdentOrKeyword();
            } else {
                lexPunctuation();
            }
        }
        Token eof;
        eof.kind = TokenKind::Eof;
        eof.text = std::string_view();
        eof.span = Span{pos_, pos_, line_, column_};
        tokens_.push_back(eof);
        return std::move(tokens_);
    }

private:
    char peek(size_t ahead) const {
        return (pos_ + ahead < text_.size()) ? text_[pos_ + ahead] : '\0';
    }

    void advanceByte() {
        ++pos_;
        ++column_;
    }

    void emitNewline() {
        Span span{pos_, pos_, line_, column_};
        if (text_[pos_] == '\r') {
            ++pos_;
            ++span.end;
        }
        ++pos_;
        ++span.end;
        tokens_.push_back(Token{TokenKind::Newline, text_.substr(span.start, span.end - span.start), span, 0});
        ++line_;
        column_ = 1;
    }

    void skipLineComment() {
        // Consumes "//" and everything up to the line break (exclusive).
        advanceByte();
        advanceByte();
        while (pos_ < text_.size() && text_[pos_] != '\n' && text_[pos_] != '\r') {
            advanceByte();
        }
    }

    void skipBlockComment() {
        Span open{pos_, pos_ + 2, line_, column_};
        advanceByte();
        advanceByte();
        size_t depth = 1;
        while (pos_ < text_.size() && depth > 0) {
            if (text_[pos_] == '/' && peek(1) == '*') {
                ++depth;
                advanceByte();
                advanceByte();
            } else if (text_[pos_] == '*' && peek(1) == '/') {
                --depth;
                advanceByte();
                advanceByte();
            } else if (text_[pos_] == '\r' && peek(1) == '\n') {
                ++pos_;
                ++pos_;
                ++line_;
                column_ = 1;
            } else if (text_[pos_] == '\n') {
                ++pos_;
                ++line_;
                column_ = 1;
            } else {
                advanceByte();
            }
        }
        if (depth > 0) {
            diags_.error(open, "unterminated block comment");
        }
    }

    void lexIdentOrKeyword() {
        size_t start = pos_;
        Span span{start, start, line_, column_};
        while (pos_ < text_.size() && isIdentContinue(text_[pos_])) {
            advanceByte();
        }
        span.end = pos_;
        std::string_view slice = text_.substr(start, pos_ - start);
        TokenKind kind = keywordKind(slice, TokenKind::Ident);
        tokens_.push_back(Token{kind, slice, span, 0});
    }

    void consumeWordTail() {
        while (pos_ < text_.size() && isIdentContinue(text_[pos_])) {
            advanceByte();
        }
    }

    void lexNumber() {
        size_t start = pos_;
        Span span{start, start, line_, column_};
        int base = 10;
        bool expectedDigits = false;
        bool badSeparator = false;
        bool badLiteral = false;
        bool outOfRange = false;

        if (text_[pos_] == '0' && pos_ + 1 < text_.size()) {
            char p = text_[pos_ + 1];
            if (p == 'x' || p == 'b' || p == 'o') {
                base = (p == 'x') ? 16 : (p == 'b' ? 2 : 8);
                advanceByte();
                advanceByte();
                if (pos_ >= text_.size() || !isIdentContinue(text_[pos_])) {
                    expectedDigits = true;
                }
            }
        }

        std::string diagMessage;
        if (expectedDigits) {
            consumeWordTail();
            diagMessage = std::string("expected digits after 0") + text_[start + 1];
        } else {
            uint64_t value = 0;
            bool sawDigit = false;
            bool lastSeparator = false;
            while (pos_ < text_.size()) {
                char c = text_[pos_];
                if (c == '_') {
                    if (!sawDigit || lastSeparator) {
                        badSeparator = true;
                    }
                    lastSeparator = true;
                    advanceByte();
                } else if (isDigitForBase(c, base)) {
                    int d = digitValue(c);
                    if (value > (static_cast<uint64_t>(INT64_MAX) - static_cast<uint64_t>(d)) /
                                    static_cast<uint64_t>(base)) {
                        outOfRange = true;
                    } else {
                        value = value * static_cast<uint64_t>(base) + static_cast<uint64_t>(d);
                    }
                    sawDigit = true;
                    lastSeparator = false;
                    advanceByte();
                } else {
                    break;
                }
            }
            if (lastSeparator) {
                badSeparator = true;
            }
            if (pos_ < text_.size() && isIdentContinue(text_[pos_])) {
                badLiteral = true;
                consumeWordTail();
            }
            span.end = pos_;
            if (badSeparator) {
                diagMessage = "invalid digit separator";
            } else if (badLiteral) {
                diagMessage = "invalid integer literal";
            } else if (outOfRange) {
                diagMessage = "integer literal out of range";
            } else {
                std::string_view slice = text_.substr(start, pos_ - start);
                tokens_.push_back(Token{TokenKind::IntLit, slice, span, static_cast<int64_t>(value)});
                return;
            }
        }

        span.end = pos_;
        diags_.error(span, diagMessage);
    }

    void emitSimple(TokenKind kind, uint32_t length) {
        Span span{pos_, pos_ + length, line_, column_};
        for (uint32_t i = 0; i < length; ++i) {
            advanceByte();
        }
        tokens_.push_back(Token{kind, text_.substr(span.start, length), span, 0});
    }

    void lexPunctuation() {
        char c = text_[pos_];
        char next = peek(1);
        switch (c) {
            case '(': emitSimple(TokenKind::LParen, 1); return;
            case ')': emitSimple(TokenKind::RParen, 1); return;
            case '{': emitSimple(TokenKind::LBrace, 1); return;
            case '}': emitSimple(TokenKind::RBrace, 1); return;
            case ',': emitSimple(TokenKind::Comma, 1); return;
            case ':': emitSimple(TokenKind::Colon, 1); return;
            case '+': emitSimple(TokenKind::Plus, 1); return;
            case '*': emitSimple(TokenKind::Star, 1); return;
            case '%': emitSimple(TokenKind::Percent, 1); return;
            case '/': emitSimple(TokenKind::Slash, 1); return;
            case '-':
                emitSimple(next == '>' ? TokenKind::Arrow : TokenKind::Minus, next == '>' ? 2 : 1);
                return;
            case '=':
                emitSimple(next == '=' ? TokenKind::EqEq : TokenKind::Assign, next == '=' ? 2 : 1);
                return;
            case '!':
                emitSimple(next == '=' ? TokenKind::NotEq : TokenKind::Bang, next == '=' ? 2 : 1);
                return;
            case '<':
                emitSimple(next == '=' ? TokenKind::LtEq : TokenKind::Lt, next == '=' ? 2 : 1);
                return;
            case '>':
                emitSimple(next == '=' ? TokenKind::GtEq : TokenKind::Gt, next == '=' ? 2 : 1);
                return;
            case '&':
                if (next == '&') {
                    emitSimple(TokenKind::AndAnd, 2);
                } else {
                    reportUnexpected(c);
                }
                return;
            case '|':
                if (next == '|') {
                    emitSimple(TokenKind::OrOr, 2);
                } else {
                    reportUnexpected(c);
                }
                return;
            default:
                reportUnexpected(c);
                return;
        }
    }

    void reportUnexpected(char c) {
        Span span{pos_, pos_ + 1, line_, column_};
        unsigned char uc = static_cast<unsigned char>(c);
        std::string message = "unexpected character";
        if (uc >= 0x20 && uc <= 0x7e) {
            message += " '";
            message += c;
            message += "'";
        }
        diags_.error(span, message);
        advanceByte();
    }

    std::string_view text_;
    DiagBag& diags_;
    std::vector<Token> tokens_;
    size_t pos_ = 0;
    uint32_t line_ = 1;
    uint32_t column_ = 1;
};

}  // namespace

std::vector<Token> lex(const SourceFile& source, DiagBag& diags) {
    Lexer lexer(source, diags);
    return lexer.run();
}
