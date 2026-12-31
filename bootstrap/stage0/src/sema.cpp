// SPDX-License-Identifier: GPL-3.0-or-later
#include "sema.hpp"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

const char* type_name(TypeKind kind) {
    switch (kind) {
    case TypeKind::Int: return "Int";
    case TypeKind::Bool: return "Bool";
    case TypeKind::Unit: return "Unit";
    }
    return "Unit";
}

const char* op_name(BinaryOp op) {
    switch (op) {
    case BinaryOp::Add: return "+";
    case BinaryOp::Sub: return "-";
    case BinaryOp::Mul: return "*";
    case BinaryOp::Div: return "/";
    case BinaryOp::Mod: return "%";
    case BinaryOp::Eq: return "==";
    case BinaryOp::Ne: return "!=";
    case BinaryOp::Lt: return "<";
    case BinaryOp::Le: return "<=";
    case BinaryOp::Gt: return ">";
    case BinaryOp::Ge: return ">=";
    case BinaryOp::And: return "&&";
    case BinaryOp::Or: return "||";
    }
    return "?";
}

class Checker {
public:
    Checker(const Program& program, DiagBag& diags, CheckedProgram& out)
        : program_(program), diags_(diags), out_(out) {}

    void run() {
        collect_functions();
        check_main();
        for (const auto& fn : program_.functions) {
            check_function(fn);
        }
    }

private:
    struct FnSig {
        std::vector<TypeKind> params;
        TypeKind return_type = TypeKind::Unit;
    };

    struct VarInfo {
        TypeKind type = TypeKind::Unit;
        bool mutable_ = false;
    };

    const Program& program_;
    DiagBag& diags_;
    CheckedProgram& out_;
    std::unordered_map<std::string, FnSig> functions_;
    std::vector<std::unordered_map<std::string, VarInfo>> scopes_;
    FnSig builtin_sig_{std::vector<TypeKind>{TypeKind::Int}, TypeKind::Unit};

    void error(Span span, const std::string& message) {
        diags_.error(span, message);
    }

    bool had_new_errors(std::size_t before) const {
        return diags_.diagnostics().size() != before;
    }

    void collect_functions() {
        for (const auto& fn : program_.functions) {
            bool register_fn = true;
            if (fn.name == "__builtin_print_i64") {
                error(fn.span,
                      "cannot declare function '__builtin_print_i64': reserved builtin name");
                register_fn = false;
            } else if (functions_.find(fn.name) != functions_.end()) {
                error(fn.span, "duplicate name '" + fn.name + "'");
                register_fn = false;
            }

            if (fn.params.size() > 6) {
                error(fn.span, "function '" + fn.name +
                                   "' has more than 6 parameters (Stage0 limit)");
            }

            std::unordered_set<std::string> seen_params;
            FnSig sig;
            sig.return_type = fn.return_type.kind;
            for (const auto& param : fn.params) {
                if (!seen_params.insert(param.name).second) {
                    error(param.span, "duplicate name '" + param.name + "'");
                }
                sig.params.push_back(param.type.kind);
            }
            if (register_fn) {
                functions_.emplace(fn.name, std::move(sig));
            }
        }
    }

    void check_main() {
        const FnDecl* main_fn = nullptr;
        for (const auto& fn : program_.functions) {
            if (fn.name == "main") {
                main_fn = &fn;
                break;
            }
        }
        if (!main_fn) {
            error(Span{}, "program must define 'fn main() -> Int'");
            return;
        }
        if (!main_fn->params.empty() ||
            main_fn->return_type.kind != TypeKind::Int) {
            error(main_fn->span, "program must define 'fn main() -> Int'");
        }
    }

    void check_function(const FnDecl& fn) {
        scopes_.clear();
        scopes_.emplace_back();
        for (const auto& param : fn.params) {
            if (scopes_.back().find(param.name) == scopes_.back().end()) {
                scopes_.back().emplace(
                    param.name, VarInfo{param.type.kind, false});
            }
        }
        bool always = fn.body ? check_block(*fn.body, fn.return_type.kind)
                              : false;
        if (fn.return_type.kind != TypeKind::Unit && !always) {
            error(fn.span, "function '" + fn.name +
                               "' must return a value on all paths");
        }
        scopes_.clear();
    }

    const VarInfo* lookup(const std::string& name) const {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
            auto found = it->find(name);
            if (found != it->end()) {
                return &found->second;
            }
        }
        return nullptr;
    }

    bool check_block(const Block& block, TypeKind expected_return) {
        scopes_.emplace_back();
        bool always_returns = false;
        for (const auto& stmt : block.stmts) {
            if (always_returns) {
                break; // Unreachable statements are not semantically checked.
            }
            if (check_stmt(stmt, expected_return)) {
                always_returns = true;
            }
        }
        scopes_.pop_back();
        return always_returns;
    }

    bool check_stmt(const Stmt& stmt, TypeKind expected_return) {
        if (const auto* let = std::get_if<LetStmt>(&stmt.node)) {
            return check_let(stmt, *let);
        }
        if (const auto* assign = std::get_if<AssignStmt>(&stmt.node)) {
            return check_assign(stmt, *assign);
        }
        if (const auto* expr_stmt = std::get_if<ExprStmt>(&stmt.node)) {
            return check_expr_stmt(stmt, *expr_stmt);
        }
        if (const auto* if_stmt = std::get_if<IfStmt>(&stmt.node)) {
            return check_if(stmt, *if_stmt, expected_return);
        }
        if (const auto* while_stmt = std::get_if<WhileStmt>(&stmt.node)) {
            return check_while(stmt, *while_stmt, expected_return);
        }
        if (const auto* ret = std::get_if<ReturnStmt>(&stmt.node)) {
            return check_return(stmt, *ret, expected_return);
        }
        return false;
    }

    bool check_let(const Stmt& stmt, const LetStmt& let) {
        const std::size_t before = diags_.diagnostics().size();
        TypeKind init_type =
            let.init ? check_expr(*let.init) : TypeKind::Unit;
        const bool init_ok = !had_new_errors(before);

        TypeKind declared = init_type;
        if (let.annotation.has_value()) {
            const TypeKind annotated = let.annotation->kind;
            declared = annotated;
            if (init_ok && (init_type != annotated || init_type == TypeKind::Unit)) {
                error(stmt.span, "cannot initialize '" + let.name +
                                     "' of type " + type_name(annotated) +
                                     " with " + type_name(init_type));
            }
        } else if (init_ok && init_type == TypeKind::Unit) {
            error(stmt.span,
                  "cannot initialize '" + let.name + "' with Unit");
        }
        if (declared == TypeKind::Unit && !let.annotation.has_value()) {
            // Keep a non-Unit fallback so one bad binding does not cascade.
            declared = TypeKind::Int;
        }

        auto& scope = scopes_.back();
        if (scope.find(let.name) != scope.end()) {
            error(stmt.span, "duplicate name '" + let.name + "'");
        } else {
            scope.emplace(let.name, VarInfo{declared, let.is_var});
        }
        return false;
    }

    bool check_assign(const Stmt& stmt, const AssignStmt& assign) {
        const std::size_t before = diags_.diagnostics().size();
        TypeKind value_type =
            assign.value ? check_expr(*assign.value) : TypeKind::Unit;
        const bool value_ok = !had_new_errors(before);

        const VarInfo* info = lookup(assign.name);
        if (!info) {
            error(stmt.span, "undefined name '" + assign.name + "'");
            return false;
        }
        if (!info->mutable_) {
            error(stmt.span,
                  "cannot assign to immutable binding '" + assign.name + "'");
        }
        if (value_ok && value_type != info->type) {
            error(stmt.span, "cannot assign value of type " +
                                 std::string(type_name(value_type)) + " to '" +
                                 assign.name + "' of type " +
                                 type_name(info->type));
        }
        return false;
    }

    bool check_expr_stmt(const Stmt& stmt, const ExprStmt& expr_stmt) {
        const std::size_t before = diags_.diagnostics().size();
        TypeKind type =
            expr_stmt.expr ? check_expr(*expr_stmt.expr) : TypeKind::Unit;
        if (!had_new_errors(before) && type != TypeKind::Unit) {
            error(stmt.span, "expression statement must have type Unit");
        }
        return false;
    }

    bool check_if(const Stmt& stmt, const IfStmt& if_stmt,
                  TypeKind expected_return) {
        {
            const std::size_t before = diags_.diagnostics().size();
            TypeKind cond_type =
                if_stmt.cond ? check_expr(*if_stmt.cond) : TypeKind::Unit;
            if (!had_new_errors(before) && cond_type != TypeKind::Bool) {
                error(if_stmt.cond ? if_stmt.cond->span : stmt.span,
                      "condition must be Bool");
            }
        }
        bool then_always = if_stmt.then_block
                               ? check_block(*if_stmt.then_block, expected_return)
                               : false;
        if (!if_stmt.else_block) {
            return false;
        }
        bool else_always = check_block(*if_stmt.else_block, expected_return);
        return then_always && else_always;
    }

    bool check_while(const Stmt& stmt, const WhileStmt& while_stmt,
                     TypeKind expected_return) {
        {
            const std::size_t before = diags_.diagnostics().size();
            TypeKind cond_type =
                while_stmt.cond ? check_expr(*while_stmt.cond) : TypeKind::Unit;
            if (!had_new_errors(before) && cond_type != TypeKind::Bool) {
                error(while_stmt.cond ? while_stmt.cond->span : stmt.span,
                      "condition must be Bool");
            }
        }
        if (while_stmt.body) {
            check_block(*while_stmt.body, expected_return);
        }
        return false;
    }

    bool check_return(const Stmt& stmt, const ReturnStmt& ret,
                      TypeKind expected_return) {
        const std::size_t before = diags_.diagnostics().size();
        TypeKind value_type =
            ret.value ? check_expr(*ret.value) : TypeKind::Unit;
        if (!had_new_errors(before) && value_type != expected_return) {
            error(stmt.span, "return type mismatch: expected " +
                                 std::string(type_name(expected_return)) +
                                 ", got " + type_name(value_type));
        }
        return true;
    }

    TypeKind check_expr(const Expr& expr) {
        TypeKind result = TypeKind::Unit;

        if (std::holds_alternative<IntLit>(expr.node)) {
            result = TypeKind::Int;
        } else if (std::holds_alternative<BoolLit>(expr.node)) {
            result = TypeKind::Bool;
        } else if (const auto* ident = std::get_if<IdentExpr>(&expr.node)) {
            const VarInfo* info = lookup(ident->name);
            if (!info) {
                error(expr.span, "undefined name '" + ident->name + "'");
                result = TypeKind::Unit;
            } else {
                result = info->type;
            }
        } else if (const auto* unary = std::get_if<UnaryExpr>(&expr.node)) {
            const std::size_t before = diags_.diagnostics().size();
            TypeKind operand_type =
                unary->operand ? check_expr(*unary->operand) : TypeKind::Unit;
            const bool operand_ok = !had_new_errors(before);
            if (unary->op == UnaryOp::Neg) {
                if (operand_ok && operand_type != TypeKind::Int) {
                    error(expr.span, "unary '-' expects Int");
                }
                result = TypeKind::Int;
            } else {
                if (operand_ok && operand_type != TypeKind::Bool) {
                    error(expr.span, "unary '!' expects Bool");
                }
                result = TypeKind::Bool;
            }
        } else if (const auto* binary = std::get_if<BinaryExpr>(&expr.node)) {
            const std::size_t before = diags_.diagnostics().size();
            TypeKind lhs_type =
                binary->lhs ? check_expr(*binary->lhs) : TypeKind::Unit;
            TypeKind rhs_type =
                binary->rhs ? check_expr(*binary->rhs) : TypeKind::Unit;
            const bool operands_ok = !had_new_errors(before);
            const std::string op = op_name(binary->op);
            switch (binary->op) {
            case BinaryOp::Add:
            case BinaryOp::Sub:
            case BinaryOp::Mul:
            case BinaryOp::Div:
            case BinaryOp::Mod:
                if (operands_ok && (lhs_type != TypeKind::Int ||
                                    rhs_type != TypeKind::Int)) {
                    error(expr.span,
                          "operator '" + op + "' expects Int operands");
                }
                result = TypeKind::Int;
                break;
            case BinaryOp::Lt:
            case BinaryOp::Le:
            case BinaryOp::Gt:
            case BinaryOp::Ge:
                if (operands_ok && (lhs_type != TypeKind::Int ||
                                    rhs_type != TypeKind::Int)) {
                    error(expr.span,
                          "operator '" + op + "' expects Int operands");
                }
                result = TypeKind::Bool;
                break;
            case BinaryOp::Eq:
            case BinaryOp::Ne:
                if (operands_ok &&
                    (lhs_type != rhs_type ||
                     (lhs_type != TypeKind::Int && lhs_type != TypeKind::Bool))) {
                    error(expr.span, "operator '" + op +
                                         "' expects operands of the same type");
                }
                result = TypeKind::Bool;
                break;
            case BinaryOp::And:
            case BinaryOp::Or:
                if (operands_ok && (lhs_type != TypeKind::Bool ||
                                    rhs_type != TypeKind::Bool)) {
                    error(expr.span,
                          "operator '" + op + "' expects Bool operands");
                }
                result = TypeKind::Bool;
                break;
            }
        } else if (const auto* call = std::get_if<CallExpr>(&expr.node)) {
            result = check_call(expr, *call);
        }

        out_.expr_types[&expr] = result;
        return result;
    }

    TypeKind check_call(const Expr& expr, const CallExpr& call) {
        out_.callees[&expr] = call.callee;

        const FnSig* sig = nullptr;
        auto found = functions_.find(call.callee);
        if (found != functions_.end()) {
            sig = &found->second;
        } else if (call.callee == "__builtin_print_i64") {
            sig = &builtin_sig_;
        } else {
            error(expr.span, "undefined function '" + call.callee + "'");
        }

        if (!sig) {
            for (const auto& arg : call.args) {
                if (arg) {
                    check_expr(*arg);
                }
            }
            return TypeKind::Unit;
        }

        if (call.args.size() != sig->params.size()) {
            error(expr.span, "function '" + call.callee + "' expects " +
                                 std::to_string(sig->params.size()) +
                                 " arguments, got " +
                                 std::to_string(call.args.size()));
        }

        for (std::size_t i = 0; i < call.args.size(); ++i) {
            const auto& arg = call.args[i];
            const std::size_t before = diags_.diagnostics().size();
            TypeKind arg_type = arg ? check_expr(*arg) : TypeKind::Unit;
            const bool arg_ok = !had_new_errors(before);
            if (arg_ok && i < sig->params.size() &&
                arg_type != sig->params[i]) {
                error(arg ? arg->span : expr.span,
                      "argument " + std::to_string(i + 1) + " of '" +
                          call.callee + "' expects " +
                          type_name(sig->params[i]) + ", got " +
                          type_name(arg_type));
            }
        }
        return sig->return_type;
    }
};

} // namespace

std::optional<CheckedProgram> check(const Program& program, DiagBag& diags) {
    CheckedProgram checked;
    checked.program = &program;
    Checker checker(program, diags, checked);
    checker.run();
    if (diags.has_errors()) {
        return std::nullopt;
    }
    return checked;
}
