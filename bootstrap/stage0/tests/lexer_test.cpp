// SPDX-License-Identifier: GPL-3.0-or-later
#include "lexer.hpp"
#include "test_harness.hpp"

#include <cstdint>
#include <string>

TEST(lex_keywords_and_punctuation) {
    SourceFile s{"t.hina", "fn let var if else while return true false -> == != <= >= && || + - * / % ! < > = ( ) { } , :\n"};
    DiagBag d; auto t = lex(s, d);
    CHECK(!d.has_errors());
    CHECK_EQ(t.size(), std::size_t{33});
    CHECK(t[0].kind == TokenKind::KwFn); CHECK(t[t.size()-2].kind == TokenKind::Newline); CHECK(t.back().kind == TokenKind::Eof);
}
TEST(lex_integers_and_underscores) {
    SourceFile s{"t.hina", "0 42 1_000 0x2A 0b1010 0o17\n"};
    DiagBag d; auto t = lex(s, d);
    CHECK(!d.has_errors());
    CHECK_EQ(t[0].int_value, 0); CHECK_EQ(t[1].int_value, 42); CHECK_EQ(t[2].int_value, 1000);
    CHECK_EQ(t[3].int_value, 42); CHECK_EQ(t[4].int_value, 10); CHECK_EQ(t[5].int_value, 15);
}
TEST(lex_comments_and_positions) {
    // A line comment produces no tokens, but its physical line break still
    // emits NEWLINE; block comments emit no NEWLINE for internal line breaks.
    // Per spec §2.2 this source yields 13 tokens:
    // NEWLINE, fn, main, (, ), ->, Int, {, NEWLINE, return, 0, NEWLINE, EOF.
    SourceFile s{"t.hina", "/// doc\nfn /* outer /* inner */ still */ main() -> Int {\r\n  return 0\n"};
    DiagBag d; auto t = lex(s, d);
    CHECK(!d.has_errors());
    CHECK_EQ(t.size(), std::size_t{13});
    CHECK(t[0].kind == TokenKind::Newline);
    CHECK(t[1].kind == TokenKind::KwFn); CHECK(t[1].span.line == 2); CHECK(t[1].span.column == 1);
    CHECK(t[2].kind == TokenKind::Ident); CHECK(t[2].text == "main"); CHECK(t[2].span.line == 2);
    CHECK(t[3].kind == TokenKind::LParen); CHECK(t[4].kind == TokenKind::RParen);
    CHECK(t[5].kind == TokenKind::Arrow);
    CHECK(t[6].kind == TokenKind::Ident); CHECK(t[6].text == "Int");
    CHECK(t[7].kind == TokenKind::LBrace); CHECK(t[8].kind == TokenKind::Newline);
    CHECK(t[9].kind == TokenKind::KwReturn); CHECK(t[9].span.line == 3); CHECK(t[9].span.column == 3);
    CHECK(t[10].kind == TokenKind::IntLit); CHECK(t[11].kind == TokenKind::Newline);
    CHECK(t.back().kind == TokenKind::Eof);
}
TEST(lex_errors) {
    { SourceFile s{"a.hina", "/* unterminated\n"}; DiagBag d; auto t = lex(s, d); CHECK(d.has_errors()); CHECK_CONTAINS(d.diagnostics()[0].message, "unterminated block comment"); CHECK(t.back().kind == TokenKind::Eof); }
    { SourceFile s{"b.hina", "0x\n"}; DiagBag d; lex(s, d); CHECK(d.has_errors()); CHECK_CONTAINS(d.diagnostics()[0].message, "expected digits after 0x"); }
    { SourceFile s{"c.hina", "@\n"}; DiagBag d; lex(s, d); CHECK(d.has_errors()); CHECK_CONTAINS(d.diagnostics()[0].message, "unexpected character '@'"); }
    { SourceFile s{"d.hina", "9223372036854775808\n"}; DiagBag d; lex(s, d); CHECK(d.has_errors()); CHECK_CONTAINS(d.diagnostics()[0].message, "integer literal out of range"); }
}
TEST(lex_empty_and_comments_only) {
    SourceFile s{"e.hina", "// only\n/* x */"};
    DiagBag d; auto t = lex(s, d);
    CHECK(!d.has_errors()); CHECK(t.back().kind == TokenKind::Eof);
}

TEST(lex_invalid_integer_forms) {
    {
        SourceFile s{"t.hina", "1_\n"}; DiagBag d; auto t = lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid digit separator");
        CHECK_EQ(t.size(), std::size_t{2});
        CHECK(t[0].kind == TokenKind::Newline); CHECK(t[1].kind == TokenKind::Eof);
    }
    {
        SourceFile s{"t.hina", "0x_1\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid digit separator");
    }
    {
        SourceFile s{"t.hina", "1__0\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid digit separator");
    }
    {
        SourceFile s{"t.hina", "123abc\n"}; DiagBag d; auto t = lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid integer literal");
        CHECK_EQ(t.size(), std::size_t{2});
    }
    {
        SourceFile s{"t.hina", "0b2\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid integer literal");
    }
    {
        SourceFile s{"t.hina", "0o8\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid integer literal");
    }
    {
        SourceFile s{"t.hina", "0o9\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid integer literal");
    }
    {
        SourceFile s{"t.hina", "0b102\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid integer literal");
    }
    {
        SourceFile s{"t.hina", "0o18\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "invalid integer literal");
    }
    {
        SourceFile s{"t.hina", "0b\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected digits after 0b");
    }
    {
        SourceFile s{"t.hina", "0o\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "expected digits after 0o");
    }
    {
        SourceFile s{"t.hina", "0xFFFFFFFFFFFFFFFF\n"}; DiagBag d; lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "integer literal out of range");
    }
    {
        SourceFile s{"t.hina", "9223372036854775807\n"}; DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t[0].int_value, INT64_MAX);
    }
}

TEST(lex_identifiers_and_non_ascii) {
    {
        SourceFile s{"t.hina", "_foo __builtin_print_i64 Bool Unit Int\n"};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t[0].kind, TokenKind::Ident); CHECK(t[0].text == "_foo");
        CHECK_EQ(t[1].kind, TokenKind::Ident); CHECK(t[1].text == "__builtin_print_i64");
        CHECK_EQ(t[2].kind, TokenKind::Ident); CHECK(t[2].text == "Bool");
        CHECK_EQ(t[3].kind, TokenKind::Ident); CHECK(t[3].text == "Unit");
        CHECK_EQ(t[4].kind, TokenKind::Ident); CHECK(t[4].text == "Int");
    }
    {
        SourceFile s{"t.hina", "// 注释 ok\n/* 多行\n注释 */\nfn\n"};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t.size(), std::size_t{5});
        CHECK_EQ(t[0].kind, TokenKind::Newline);
        CHECK_EQ(t[1].kind, TokenKind::Newline);
        CHECK_EQ(t[2].kind, TokenKind::KwFn); CHECK_EQ(t[2].span.line, uint32_t{4});
        CHECK_EQ(t[3].kind, TokenKind::Newline);
        CHECK_EQ(t[4].kind, TokenKind::Eof);
    }
    {
        SourceFile s{"t.hina", "fn \xC3\xA9\n"}; DiagBag d; auto t = lex(s, d);
        CHECK(d.has_errors());
        CHECK_CONTAINS(d.diagnostics()[0].message, "unexpected character");
        CHECK_EQ(t.back().kind, TokenKind::Eof);
    }
}

TEST(lex_line_breaks_and_spans) {
    {
        SourceFile s{"t.hina", "a\r\nb\rc\n"};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t.size(), std::size_t{6});
        CHECK_EQ(t[0].span.start, std::size_t{0}); CHECK_EQ(t[0].span.end, std::size_t{1});
        CHECK_EQ(t[1].kind, TokenKind::Newline);
        CHECK_EQ(t[1].span.start, std::size_t{1}); CHECK_EQ(t[1].span.end, std::size_t{3});
        CHECK_EQ(t[1].span.line, uint32_t{1}); CHECK_EQ(t[1].span.column, uint32_t{2});
        CHECK_EQ(t[2].kind, TokenKind::Ident); CHECK_EQ(t[2].span.line, uint32_t{2});
        CHECK_EQ(t[2].span.column, uint32_t{1});
        // A lone CR is skipped and is not a line break, so `c` stays on line 2.
        CHECK_EQ(t[3].kind, TokenKind::Ident); CHECK_EQ(t[3].span.line, uint32_t{2});
        CHECK_EQ(t[3].span.start, std::size_t{5}); CHECK_EQ(t[3].span.column, uint32_t{3});
        CHECK_EQ(t[4].kind, TokenKind::Newline);
        CHECK_EQ(t[4].span.start, std::size_t{6}); CHECK_EQ(t[4].span.end, std::size_t{7});
        CHECK_EQ(t[5].kind, TokenKind::Eof);
        CHECK_EQ(t[5].span.start, std::size_t{7});
        CHECK(t.back().kind == TokenKind::Eof);
    }
    {
        SourceFile s{"t.hina", ""};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t.size(), std::size_t{1});
        CHECK_EQ(t[0].kind, TokenKind::Eof);
        CHECK_EQ(t[0].span.start, std::size_t{0}); CHECK_EQ(t[0].span.end, std::size_t{0});
        CHECK_EQ(t[0].span.line, uint32_t{1}); CHECK_EQ(t[0].span.column, uint32_t{1});
    }
    {
        SourceFile s{"t.hina", "fn\n"};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t[0].span.start, std::size_t{0}); CHECK_EQ(t[0].span.end, std::size_t{2});
        CHECK_EQ(t[1].kind, TokenKind::Newline);
        CHECK_EQ(t[2].kind, TokenKind::Eof);
        CHECK_EQ(t[2].span.start, std::size_t{3}); CHECK_EQ(t[2].span.end, std::size_t{3});
        CHECK_EQ(t[2].span.line, uint32_t{2}); CHECK_EQ(t[2].span.column, uint32_t{1});
    }
}

TEST(lex_comment_diagnostics_and_nesting) {
    {
        SourceFile s{"t.hina", "fn\n  /* open\n"};
        DiagBag d; auto t = lex(s, d);
        CHECK_EQ(d.diagnostics().size(), std::size_t{1});
        CHECK_CONTAINS(d.diagnostics()[0].message, "unterminated block comment");
        CHECK_EQ(d.diagnostics()[0].span.line, uint32_t{2});
        CHECK_EQ(d.diagnostics()[0].span.column, uint32_t{3});
        CHECK_EQ(d.diagnostics()[0].span.start, std::size_t{5});
        CHECK_EQ(d.diagnostics()[0].span.end, std::size_t{7});
        CHECK_EQ(t.back().kind, TokenKind::Eof);
    }
    {
        std::string deep;
        for (int i = 0; i < 10000; ++i) deep += "/*";
        deep += "x";
        for (int i = 0; i < 10000; ++i) deep += "*/";
        deep += "\nfn\n";
        SourceFile s{"t.hina", deep};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t.size(), std::size_t{4});
        CHECK_EQ(t[0].kind, TokenKind::Newline);
        CHECK_EQ(t[1].kind, TokenKind::KwFn);
        CHECK_EQ(t[2].kind, TokenKind::Newline);
        CHECK_EQ(t[3].kind, TokenKind::Eof);
    }
    {
        SourceFile s{"t.hina", "/// trailing comment without newline"};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t.size(), std::size_t{1});
        CHECK_EQ(t[0].kind, TokenKind::Eof);
    }
    {
        SourceFile s{"t.hina", "//\r\n"};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t.size(), std::size_t{2});
        CHECK_EQ(t[0].kind, TokenKind::Newline);
        CHECK_EQ(t[0].span.start, std::size_t{2});
        CHECK_EQ(t[0].span.end, std::size_t{4});
        CHECK_EQ(t[0].span.column, uint32_t{3});
        CHECK_EQ(t[0].span.line, uint32_t{1});
    }
    {
        SourceFile s{"t.hina", "/* a\r\nb */\nfn\n"};
        DiagBag d; auto t = lex(s, d);
        CHECK(!d.has_errors());
        CHECK_EQ(t.size(), std::size_t{4});
        CHECK_EQ(t[0].kind, TokenKind::Newline);
        CHECK_EQ(t[0].span.line, uint32_t{2});
        CHECK_EQ(t[1].kind, TokenKind::KwFn);
        CHECK_EQ(t[1].span.line, uint32_t{3});
    }
}

TEST(lex_lone_operators_and_recovery) {
    {
        SourceFile s{"t.hina", "& | ; \" '\n"}; DiagBag d; auto t = lex(s, d);
        CHECK_EQ(d.diagnostics().size(), std::size_t{5});
        CHECK_CONTAINS(d.diagnostics()[0].message, "unexpected character '&'");
        CHECK_CONTAINS(d.diagnostics()[1].message, "unexpected character '|'");
        CHECK_CONTAINS(d.diagnostics()[2].message, "unexpected character ';'");
        CHECK_CONTAINS(d.diagnostics()[3].message, "unexpected character '\"'");
        CHECK_CONTAINS(d.diagnostics()[4].message, "unexpected character '''");
        CHECK_EQ(t.size(), std::size_t{2});
        CHECK_EQ(t[0].kind, TokenKind::Newline);
        CHECK_EQ(t[1].kind, TokenKind::Eof);
    }
    {
        SourceFile s{"t.hina", "@ fn 0x 0x1g 42\n"}; DiagBag d; auto t = lex(s, d);
        CHECK_EQ(d.diagnostics().size(), std::size_t{3});
        CHECK_CONTAINS(d.diagnostics()[0].message, "unexpected character '@'");
        CHECK_CONTAINS(d.diagnostics()[1].message, "expected digits after 0x");
        CHECK_CONTAINS(d.diagnostics()[2].message, "invalid integer literal");
        CHECK_EQ(t.size(), std::size_t{4});
        CHECK_EQ(t[0].kind, TokenKind::KwFn);
        CHECK_EQ(t[1].kind, TokenKind::IntLit);
        CHECK_EQ(t[1].int_value, 42);
        CHECK_EQ(t[2].kind, TokenKind::Newline);
        CHECK_EQ(t[3].kind, TokenKind::Eof);
    }
}
