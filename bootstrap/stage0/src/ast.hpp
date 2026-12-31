// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "source.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

enum class TypeKind { Int, Bool, Unit };

struct Type { TypeKind kind; };

enum class UnaryOp { Neg, Not };
enum class BinaryOp { Add, Sub, Mul, Div, Mod, Eq, Ne, Lt, Le, Gt, Ge, And, Or };

struct Expr;
using ExprPtr = std::unique_ptr<Expr>;

struct IntLit { int64_t value; };
struct BoolLit { bool value; };
struct IdentExpr { std::string name; };
struct UnaryExpr { UnaryOp op; ExprPtr operand; };
struct BinaryExpr { BinaryOp op; ExprPtr lhs; ExprPtr rhs; };
struct CallExpr { std::string callee; std::vector<ExprPtr> args; };
using ExprNode = std::variant<IntLit, BoolLit, IdentExpr, UnaryExpr, BinaryExpr, CallExpr>;

struct Expr {
    ExprNode node;
    Span span;
};

struct Block;
using BlockPtr = std::shared_ptr<Block>;

struct LetStmt {
    std::string name;
    std::optional<Type> annotation;
    ExprPtr init;
    bool is_var;
};
struct AssignStmt { std::string name; ExprPtr value; };
struct ExprStmt { ExprPtr expr; };
struct IfStmt {
    ExprPtr cond;
    BlockPtr then_block;
    BlockPtr else_block; // null if none
};
struct WhileStmt { ExprPtr cond; BlockPtr body; };
struct ReturnStmt { ExprPtr value; /* null = bare return */ };

using StmtNode = std::variant<LetStmt, AssignStmt, ExprStmt, IfStmt, WhileStmt, ReturnStmt>;

struct Stmt {
    StmtNode node;
    Span span;
};

struct Block {
    std::vector<Stmt> stmts;
    Span span;
};

struct Param {
    std::string name;
    Type type;
    Span span;
};

struct FnDecl {
    std::string name;
    std::vector<Param> params;
    Type return_type;
    BlockPtr body;
    Span span;
};

struct Program {
    std::vector<FnDecl> functions;
};
