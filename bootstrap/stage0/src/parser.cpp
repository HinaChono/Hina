// SPDX-License-Identifier: GPL-3.0-or-later
#include "parser.hpp"

#include <utility>

namespace {

class Parser {
public:
    Parser(const std::vector<Token>& tokens, DiagBag& diags)
        : tokens_(tokens), diags_(diags) {}

private:
    static constexpr std::size_t kMaxNestingDepth = 256;

    // Bounds parser recursion (expressions and blocks) to kMaxNestingDepth.
    class DepthGuard {
    public:
        explicit DepthGuard(std::size_t& depth) : depth_(depth) {
            if (depth_ < kMaxNestingDepth) {
                ++depth_;
                entered_ = true;
            }
        }
        ~DepthGuard() {
            if (entered_) {
                --depth_;
            }
        }
        bool entered() const { return entered_; }

    private:
        std::size_t& depth_;
        bool entered_ = false;
    };

public:

    std::optional<Program> parse_program() {
        Program program;
        if (tokens_.empty()) {
            return program;
        }
        skip_newlines();
        while (peek().kind != TokenKind::Eof) {
            if (peek().kind != TokenKind::KwFn) {
                error(peek().span, "expected 'fn'");
                return std::nullopt;
            }
            auto fn = parse_fn_decl();
            if (!fn.has_value()) {
                return std::nullopt;
            }
            program.functions.push_back(std::move(*fn));
            skip_newlines();
        }
        return program;
    }

private:
    const std::vector<Token>& tokens_;
    DiagBag& diags_;
    size_t pos_ = 0;
    size_t depth_ = 0;

    const Token& peek() const {
        return pos_ < tokens_.size() ? tokens_[pos_] : tokens_.back();
    }

    const Token& peek_next() const {
        return pos_ + 1 < tokens_.size() ? tokens_[pos_ + 1] : tokens_.back();
    }

    const Token& advance() {
        const Token& tok = peek();
        if (pos_ < tokens_.size()) {
            ++pos_;
        }
        return tok;
    }

    bool check(TokenKind kind) const { return peek().kind == kind; }

    bool match(TokenKind kind) {
        if (!check(kind)) {
            return false;
        }
        advance();
        return true;
    }

    // Reports `message` at the current token and returns false for use in
    // `if (!expect(...)) return std::nullopt;` chains.
    bool expect(TokenKind kind, const char* message) {
        if (check(kind)) {
            advance();
            return true;
        }
        error(peek().span, message);
        return false;
    }

    void error(Span span, const char* message) {
        diags_.error(span, message);
    }

    void skip_newlines() {
        while (match(TokenKind::Newline)) {
        }
    }

    static Span join(Span begin, Span end) {
        begin.end = end.end;
        return begin;
    }

    bool parse_type(Type& out) {
        const Token& tok = peek();
        if (tok.kind == TokenKind::Ident) {
            if (tok.text == "Int") {
                advance();
                out = Type{TypeKind::Int};
                return true;
            }
            if (tok.text == "Bool") {
                advance();
                out = Type{TypeKind::Bool};
                return true;
            }
            if (tok.text == "Unit") {
                advance();
                out = Type{TypeKind::Unit};
                return true;
            }
        }
        error(tok.span, "expected type");
        return false;
    }

    std::optional<FnDecl> parse_fn_decl() {
        const Token& fn_tok = advance(); // "fn"
        if (!check(TokenKind::Ident)) {
            error(peek().span, "expected function name");
            return std::nullopt;
        }
        std::string name(advance().text);
        if (!expect(TokenKind::LParen, "expected '('")) {
            return std::nullopt;
        }
        std::vector<Param> params;
        if (!check(TokenKind::RParen)) {
            while (true) {
                if (!check(TokenKind::Ident)) {
                    error(peek().span, "expected parameter name");
                    return std::nullopt;
                }
                const Token& name_tok = advance();
                if (!expect(TokenKind::Colon, "expected ':'")) {
                    return std::nullopt;
                }
                Type type{TypeKind::Int};
                if (!parse_type(type)) {
                    return std::nullopt;
                }
                Span param_span = join(name_tok.span, tokens_[pos_ - 1].span);
                params.push_back(Param{std::string(name_tok.text), type, param_span});
                if (match(TokenKind::Comma)) {
                    if (check(TokenKind::RParen)) {
                        break; // trailing comma
                    }
                    continue;
                }
                break;
            }
        }
        if (!expect(TokenKind::RParen, "expected ')'")) {
            return std::nullopt;
        }
        if (!expect(TokenKind::Arrow, "expected '->'")) {
            return std::nullopt;
        }
        Type return_type{TypeKind::Int};
        if (!parse_type(return_type)) {
            return std::nullopt;
        }
        BlockPtr body = parse_block();
        if (!body) {
            return std::nullopt;
        }
        FnDecl decl;
        decl.name = std::move(name);
        decl.params = std::move(params);
        decl.return_type = return_type;
        decl.body = std::move(body);
        decl.span = join(fn_tok.span, decl.body->span);
        return decl;
    }

    BlockPtr parse_block() {
        DepthGuard guard(depth_);
        if (!guard.entered()) {
            error(peek().span, "expected block (nesting depth limit exceeded)");
            return nullptr;
        }
        if (!check(TokenKind::LBrace)) {
            error(peek().span, "expected '{'");
            return nullptr;
        }
        const Token& lbrace = advance();
        auto block = std::make_shared<Block>();
        block->span = lbrace.span;
        skip_newlines();
        while (!check(TokenKind::RBrace)) {
            if (check(TokenKind::Eof)) {
                error(peek().span, "expected '}'");
                return nullptr;
            }
            auto stmt = parse_stmt();
            if (!stmt.has_value()) {
                return nullptr;
            }
            block->stmts.push_back(std::move(*stmt));
            skip_newlines();
        }
        const Token& rbrace = advance();
        block->span.end = rbrace.span.end;
        return block;
    }

    // Consumes the statement terminator: a NEWLINE, or a closing '}' in place
    // of the final statement's NEWLINE (the '}' is left for parse_block).
    bool expect_stmt_end() {
        if (match(TokenKind::Newline)) {
            return true;
        }
        if (check(TokenKind::RBrace)) {
            return true;
        }
        error(peek().span, "expected newline after statement");
        return false;
    }

    std::optional<Stmt> parse_stmt() {
        switch (peek().kind) {
        case TokenKind::KwLet:
        case TokenKind::KwVar:
            return parse_let_stmt();
        case TokenKind::KwIf:
            return parse_if_stmt();
        case TokenKind::KwWhile:
            return parse_while_stmt();
        case TokenKind::KwReturn:
            return parse_return_stmt();
        case TokenKind::Ident:
            if (peek_next().kind == TokenKind::Assign) {
                return parse_assign_stmt();
            }
            return parse_expr_stmt();
        default:
            error(peek().span, "expected statement");
            return std::nullopt;
        }
    }

    std::optional<Stmt> parse_let_stmt() {
        const Token& kw = advance();
        bool is_var = kw.kind == TokenKind::KwVar;
        if (!check(TokenKind::Ident)) {
            error(peek().span, "expected identifier");
            return std::nullopt;
        }
        std::string name(advance().text);
        std::optional<Type> annotation;
        if (match(TokenKind::Colon)) {
            Type type{TypeKind::Int};
            if (!parse_type(type)) {
                return std::nullopt;
            }
            annotation = type;
        }
        if (!expect(TokenKind::Assign, "expected '='")) {
            return std::nullopt;
        }
        ExprPtr init = parse_expr();
        if (!init) {
            return std::nullopt;
        }
        Span span = join(kw.span, init->span);
        if (!expect_stmt_end()) {
            return std::nullopt;
        }
        Stmt stmt;
        stmt.node = LetStmt{std::move(name), annotation, std::move(init), is_var};
        stmt.span = span;
        return stmt;
    }

    std::optional<Stmt> parse_assign_stmt() {
        const Token& name_tok = advance();
        advance(); // '='
        ExprPtr value = parse_expr();
        if (!value) {
            return std::nullopt;
        }
        Span span = join(name_tok.span, value->span);
        if (!expect_stmt_end()) {
            return std::nullopt;
        }
        Stmt stmt;
        stmt.node = AssignStmt{std::string(name_tok.text), std::move(value)};
        stmt.span = span;
        return stmt;
    }

    std::optional<Stmt> parse_expr_stmt() {
        ExprPtr expr = parse_expr();
        if (!expr) {
            return std::nullopt;
        }
        Span span = expr->span;
        if (!expect_stmt_end()) {
            return std::nullopt;
        }
        Stmt stmt;
        stmt.node = ExprStmt{std::move(expr)};
        stmt.span = span;
        return stmt;
    }

    std::optional<Stmt> parse_if_stmt() {
        const Token& kw = advance();
        ExprPtr cond = parse_expr();
        if (!cond) {
            return std::nullopt;
        }
        BlockPtr then_block = parse_block();
        if (!then_block) {
            return std::nullopt;
        }
        BlockPtr else_block;
        if (match(TokenKind::KwElse)) {
            else_block = parse_block();
            if (!else_block) {
                return std::nullopt;
            }
        }
        // A trailing NEWLINE after a closed if/while block is optional.
        match(TokenKind::Newline);
        Span span = join(kw.span, else_block ? else_block->span : then_block->span);
        Stmt stmt;
        stmt.node = IfStmt{std::move(cond), std::move(then_block), std::move(else_block)};
        stmt.span = span;
        return stmt;
    }

    std::optional<Stmt> parse_while_stmt() {
        const Token& kw = advance();
        ExprPtr cond = parse_expr();
        if (!cond) {
            return std::nullopt;
        }
        BlockPtr body = parse_block();
        if (!body) {
            return std::nullopt;
        }
        match(TokenKind::Newline);
        Span span = join(kw.span, body->span);
        Stmt stmt;
        stmt.node = WhileStmt{std::move(cond), std::move(body)};
        stmt.span = span;
        return stmt;
    }

    std::optional<Stmt> parse_return_stmt() {
        const Token& kw = advance();
        ExprPtr value;
        if (!check(TokenKind::Newline) && !check(TokenKind::RBrace) &&
            !check(TokenKind::Eof)) {
            value = parse_expr();
            if (!value) {
                return std::nullopt;
            }
        }
        Span span = value ? join(kw.span, value->span) : kw.span;
        if (!expect_stmt_end()) {
            return std::nullopt;
        }
        Stmt stmt;
        stmt.node = ReturnStmt{std::move(value)};
        stmt.span = span;
        return stmt;
    }

    ExprPtr make_expr(ExprNode node, Span span) {
        auto expr = std::make_unique<Expr>();
        expr->node = std::move(node);
        expr->span = span;
        return expr;
    }

    ExprPtr parse_expr() { return parse_or(); }

    ExprPtr parse_or() {
        ExprPtr lhs = parse_and();
        if (!lhs) {
            return nullptr;
        }
        while (check(TokenKind::OrOr)) {
            advance();
            ExprPtr rhs = parse_and();
            if (!rhs) {
                return nullptr;
            }
            Span span = join(lhs->span, rhs->span);
            lhs = make_expr(BinaryExpr{BinaryOp::Or, std::move(lhs), std::move(rhs)}, span);
        }
        return lhs;
    }

    ExprPtr parse_and() {
        ExprPtr lhs = parse_eq();
        if (!lhs) {
            return nullptr;
        }
        while (check(TokenKind::AndAnd)) {
            advance();
            ExprPtr rhs = parse_eq();
            if (!rhs) {
                return nullptr;
            }
            Span span = join(lhs->span, rhs->span);
            lhs = make_expr(BinaryExpr{BinaryOp::And, std::move(lhs), std::move(rhs)}, span);
        }
        return lhs;
    }

    ExprPtr parse_eq() {
        ExprPtr lhs = parse_rel();
        if (!lhs) {
            return nullptr;
        }
        while (check(TokenKind::EqEq) || check(TokenKind::NotEq)) {
            BinaryOp op = check(TokenKind::EqEq) ? BinaryOp::Eq : BinaryOp::Ne;
            advance();
            ExprPtr rhs = parse_rel();
            if (!rhs) {
                return nullptr;
            }
            Span span = join(lhs->span, rhs->span);
            lhs = make_expr(BinaryExpr{op, std::move(lhs), std::move(rhs)}, span);
        }
        return lhs;
    }

    ExprPtr parse_rel() {
        ExprPtr lhs = parse_add();
        if (!lhs) {
            return nullptr;
        }
        while (check(TokenKind::Lt) || check(TokenKind::LtEq) ||
               check(TokenKind::Gt) || check(TokenKind::GtEq)) {
            BinaryOp op = BinaryOp::Lt;
            switch (peek().kind) {
            case TokenKind::Lt: op = BinaryOp::Lt; break;
            case TokenKind::LtEq: op = BinaryOp::Le; break;
            case TokenKind::Gt: op = BinaryOp::Gt; break;
            case TokenKind::GtEq: op = BinaryOp::Ge; break;
            default: break;
            }
            advance();
            ExprPtr rhs = parse_add();
            if (!rhs) {
                return nullptr;
            }
            Span span = join(lhs->span, rhs->span);
            lhs = make_expr(BinaryExpr{op, std::move(lhs), std::move(rhs)}, span);
        }
        return lhs;
    }

    ExprPtr parse_add() {
        ExprPtr lhs = parse_mul();
        if (!lhs) {
            return nullptr;
        }
        while (check(TokenKind::Plus) || check(TokenKind::Minus)) {
            BinaryOp op = check(TokenKind::Plus) ? BinaryOp::Add : BinaryOp::Sub;
            advance();
            ExprPtr rhs = parse_mul();
            if (!rhs) {
                return nullptr;
            }
            Span span = join(lhs->span, rhs->span);
            lhs = make_expr(BinaryExpr{op, std::move(lhs), std::move(rhs)}, span);
        }
        return lhs;
    }

    ExprPtr parse_mul() {
        ExprPtr lhs = parse_unary();
        if (!lhs) {
            return nullptr;
        }
        while (check(TokenKind::Star) || check(TokenKind::Slash) ||
               check(TokenKind::Percent)) {
            BinaryOp op = BinaryOp::Mul;
            switch (peek().kind) {
            case TokenKind::Star: op = BinaryOp::Mul; break;
            case TokenKind::Slash: op = BinaryOp::Div; break;
            case TokenKind::Percent: op = BinaryOp::Mod; break;
            default: break;
            }
            advance();
            ExprPtr rhs = parse_unary();
            if (!rhs) {
                return nullptr;
            }
            Span span = join(lhs->span, rhs->span);
            lhs = make_expr(BinaryExpr{op, std::move(lhs), std::move(rhs)}, span);
        }
        return lhs;
    }

    ExprPtr parse_unary() {
        DepthGuard guard(depth_);
        if (!guard.entered()) {
            error(peek().span, "expected expression (nesting depth limit exceeded)");
            return nullptr;
        }
        if (check(TokenKind::Minus) || check(TokenKind::Bang)) {
            const Token& op_tok = advance();
            UnaryOp op = op_tok.kind == TokenKind::Minus ? UnaryOp::Neg : UnaryOp::Not;
            ExprPtr operand = parse_unary();
            if (!operand) {
                return nullptr;
            }
            Span span = join(op_tok.span, operand->span);
            return make_expr(UnaryExpr{op, std::move(operand)}, span);
        }
        return parse_call_or_primary();
    }

    ExprPtr parse_call_or_primary() {
        if (check(TokenKind::Ident) && peek_next().kind == TokenKind::LParen) {
            const Token& callee_tok = advance();
            advance(); // '('
            std::vector<ExprPtr> args;
            if (!check(TokenKind::RParen)) {
                while (true) {
                    ExprPtr arg = parse_expr();
                    if (!arg) {
                        return nullptr;
                    }
                    args.push_back(std::move(arg));
                    if (match(TokenKind::Comma)) {
                        if (check(TokenKind::RParen)) {
                            break; // trailing comma
                        }
                        continue;
                    }
                    break;
                }
            }
            if (!check(TokenKind::RParen)) {
                error(peek().span, "expected ')'");
                return nullptr;
            }
            const Token& rparen = advance();
            Span span = join(callee_tok.span, rparen.span);
            return make_expr(CallExpr{std::string(callee_tok.text), std::move(args)}, span);
        }
        return parse_primary();
    }

    ExprPtr parse_primary() {
        const Token& tok = peek();
        switch (tok.kind) {
        case TokenKind::IntLit:
            advance();
            return make_expr(IntLit{tok.int_value}, tok.span);
        case TokenKind::KwTrue:
            advance();
            return make_expr(BoolLit{true}, tok.span);
        case TokenKind::KwFalse:
            advance();
            return make_expr(BoolLit{false}, tok.span);
        case TokenKind::Ident:
            advance();
            return make_expr(IdentExpr{std::string(tok.text)}, tok.span);
        case TokenKind::LParen: {
            const Token& lparen = advance();
            ExprPtr inner = parse_expr();
            if (!inner) {
                return nullptr;
            }
            if (!check(TokenKind::RParen)) {
                error(peek().span, "expected ')'");
                return nullptr;
            }
            const Token& rparen = advance();
            inner->span = join(lparen.span, rparen.span);
            return inner;
        }
        default:
            error(tok.span, "expected expression");
            return nullptr;
        }
    }
};

} // namespace

std::optional<Program> parse(const std::vector<Token>& tokens, DiagBag& diags) {
    Parser parser(tokens, diags);
    return parser.parse_program();
}
