// SPDX-License-Identifier: GPL-3.0-or-later
#include "codegen.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace {

// Returns whether a block always returns on every path, using exactly the same
// rule as semantic analysis. Statements after an always-returning statement
// are unreachable and are never checked by sema, so code generation must skip
// them too.
bool block_always_returns(const Block& block);

bool stmt_always_returns(const Stmt& stmt) {
    if (std::holds_alternative<ReturnStmt>(stmt.node)) {
        return true;
    }
    if (const auto* if_stmt = std::get_if<IfStmt>(&stmt.node)) {
        if (!if_stmt->else_block || !if_stmt->then_block) {
            return false;
        }
        return block_always_returns(*if_stmt->then_block) &&
               block_always_returns(*if_stmt->else_block);
    }
    // Let, Assign, Expr and While never guarantee a return.
    return false;
}

bool block_always_returns(const Block& block) {
    for (const auto& stmt : block.stmts) {
        if (stmt_always_returns(stmt)) {
            return true;
        }
    }
    return false;
}

const char* arg_register(std::size_t index) {
    static const char* const kRegs[] = {"%rdi", "%rsi", "%rdx",
                                        "%rcx", "%r8",  "%r9"};
    return index < 6 ? kRegs[index] : "%r9";
}

const char* call_target(const std::string& name, std::string& storage) {
    if (name == "main") {
        return "main";
    }
    storage = "hina_fn_" + name;
    return storage.c_str();
}

class Generator {
public:
    std::string generate(const Program& program) {
        out_ = "    .text\n";
        for (const auto& fn : program.functions) {
            generate_function(fn);
        }
        if (uses_printf_) {
            out_ += "\n    .section .rodata\n";
            out_ += ".LC_fmt_i64:\n";
            out_ += "    .string \"%ld\\n\"\n";
        }
        out_ += "\n    .section .note.GNU-stack,\"\",@progbits\n";
        return out_;
    }

private:
    std::string out_;
    std::string body_;
    std::vector<std::unordered_map<std::string, int>> scopes_;
    int current_slots_ = 0;
    int max_slots_ = 0;
    int next_label_ = 0;
    bool uses_printf_ = false;

    static std::string slot_offset(int slot) {
        return "-" + std::to_string(slot * 8) + "(%rbp)";
    }

    int alloc_slot() {
        const int slot = ++current_slots_;
        if (current_slots_ > max_slots_) {
            max_slots_ = current_slots_;
        }
        return slot;
    }

    int lookup(const std::string& name) const {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
            const auto found = it->find(name);
            if (found != it->end()) {
                return found->second;
            }
        }
        return -1;
    }

    void declare(const std::string& name, int slot) {
        if (!scopes_.empty()) {
            scopes_.back()[name] = slot;
        }
    }

    void emit(const std::string& line) {
        body_ += line;
        body_ += '\n';
    }

    void generate_function(const FnDecl& fn) {
        body_.clear();
        scopes_.clear();
        current_slots_ = 0;
        max_slots_ = 0;

        scopes_.emplace_back();
        for (std::size_t i = 0; i < fn.params.size(); ++i) {
            const int slot = alloc_slot();
            declare(fn.params[i].name, slot);
            emit("    movq " + std::string(arg_register(i)) + ", " +
                 slot_offset(slot));
        }

        if (fn.body) {
            generate_block(*fn.body);
        }
        emit("    leave");
        emit("    ret");

        const int frame_size = ((max_slots_ * 8 + 15) / 16) * 16;
        const std::string label =
            fn.name == "main" ? "main" : "hina_fn_" + fn.name;

        if (fn.name == "main") {
            out_ += "\n    .globl main\n";
        }
        out_ += "    .type " + label + ", @function\n";
        out_ += label + ":\n";
        out_ += "    pushq %rbp\n";
        out_ += "    movq %rsp, %rbp\n";
        out_ += "    subq $" + std::to_string(frame_size) + ", %rsp\n";
        out_ += body_;
        out_ += "    .size " + label + ", .-" + label + "\n";

        scopes_.clear();
    }

    void generate_block(const Block& block) {
        scopes_.emplace_back();
        for (const auto& stmt : block.stmts) {
            generate_stmt(stmt);
            if (stmt_always_returns(stmt)) {
                break; // Unreachable statements are not generated.
            }
        }
        scopes_.pop_back();
    }

    void generate_stmt(const Stmt& stmt) {
        if (const auto* let = std::get_if<LetStmt>(&stmt.node)) {
            if (let->init) {
                generate_expr(*let->init);
            } else {
                emit("    xorl %eax, %eax");
            }
            const int slot = alloc_slot();
            emit("    movq %rax, " + slot_offset(slot));
            declare(let->name, slot);
            return;
        }
        if (const auto* assign = std::get_if<AssignStmt>(&stmt.node)) {
            if (assign->value) {
                generate_expr(*assign->value);
            } else {
                emit("    xorl %eax, %eax");
            }
            const int slot = lookup(assign->name);
            if (slot >= 0) {
                emit("    movq %rax, " + slot_offset(slot));
            }
            return;
        }
        if (const auto* expr_stmt = std::get_if<ExprStmt>(&stmt.node)) {
            if (expr_stmt->expr) {
                generate_expr(*expr_stmt->expr);
            }
            return;
        }
        if (const auto* if_stmt = std::get_if<IfStmt>(&stmt.node)) {
            generate_if(*if_stmt);
            return;
        }
        if (const auto* while_stmt = std::get_if<WhileStmt>(&stmt.node)) {
            generate_while(*while_stmt);
            return;
        }
        if (const auto* ret = std::get_if<ReturnStmt>(&stmt.node)) {
            if (ret->value) {
                generate_expr(*ret->value);
            }
            emit("    leave");
            emit("    ret");
            return;
        }
    }

    void generate_if(const IfStmt& if_stmt) {
        const int id = next_label_++;
        if (if_stmt.cond) {
            generate_expr(*if_stmt.cond);
        }
        emit("    testq %rax, %rax");
        if (if_stmt.else_block) {
            emit("    je .L_else_" + std::to_string(id));
            if (if_stmt.then_block) {
                generate_block(*if_stmt.then_block);
            }
            emit("    jmp .L_endif_" + std::to_string(id));
            emit(".L_else_" + std::to_string(id) + ":");
            generate_block(*if_stmt.else_block);
            emit(".L_endif_" + std::to_string(id) + ":");
        } else {
            emit("    je .L_endif_" + std::to_string(id));
            if (if_stmt.then_block) {
                generate_block(*if_stmt.then_block);
            }
            emit(".L_endif_" + std::to_string(id) + ":");
        }
    }

    void generate_while(const WhileStmt& while_stmt) {
        const int id = next_label_++;
        emit(".L_while_start_" + std::to_string(id) + ":");
        if (while_stmt.cond) {
            generate_expr(*while_stmt.cond);
        }
        emit("    testq %rax, %rax");
        emit("    je .L_while_end_" + std::to_string(id));
        if (while_stmt.body) {
            generate_block(*while_stmt.body);
        }
        emit("    jmp .L_while_start_" + std::to_string(id));
        emit(".L_while_end_" + std::to_string(id) + ":");
    }

    void generate_expr(const Expr& expr) {
        if (const auto* lit = std::get_if<IntLit>(&expr.node)) {
            emit("    movabsq $" + std::to_string(lit->value) + ", %rax");
            return;
        }
        if (const auto* lit = std::get_if<BoolLit>(&expr.node)) {
            if (lit->value) {
                emit("    movl $1, %eax");
            } else {
                emit("    xorl %eax, %eax");
            }
            return;
        }
        if (const auto* ident = std::get_if<IdentExpr>(&expr.node)) {
            const int slot = lookup(ident->name);
            if (slot >= 0) {
                emit("    movq " + slot_offset(slot) + ", %rax");
            } else {
                emit("    xorl %eax, %eax");
            }
            return;
        }
        if (const auto* unary = std::get_if<UnaryExpr>(&expr.node)) {
            if (unary->operand) {
                generate_expr(*unary->operand);
            }
            if (unary->op == UnaryOp::Neg) {
                emit("    negq %rax");
            } else {
                emit("    testq %rax, %rax");
                emit("    sete %al");
                emit("    movzbq %al, %rax");
            }
            return;
        }
        if (const auto* binary = std::get_if<BinaryExpr>(&expr.node)) {
            generate_binary(*binary);
            return;
        }
        if (const auto* call = std::get_if<CallExpr>(&expr.node)) {
            generate_call(*call);
            return;
        }
    }

    void generate_binary(const BinaryExpr& binary) {
        if (binary.op == BinaryOp::And) {
            const int id = next_label_++;
            if (binary.lhs) {
                generate_expr(*binary.lhs);
            }
            emit("    testq %rax, %rax");
            emit("    je .L_and_false_" + std::to_string(id));
            if (binary.rhs) {
                generate_expr(*binary.rhs);
            }
            emit("    jmp .L_and_end_" + std::to_string(id));
            emit(".L_and_false_" + std::to_string(id) + ":");
            emit("    xorl %eax, %eax");
            emit(".L_and_end_" + std::to_string(id) + ":");
            return;
        }
        if (binary.op == BinaryOp::Or) {
            const int id = next_label_++;
            if (binary.lhs) {
                generate_expr(*binary.lhs);
            }
            emit("    testq %rax, %rax");
            emit("    jne .L_or_true_" + std::to_string(id));
            if (binary.rhs) {
                generate_expr(*binary.rhs);
            }
            emit("    jmp .L_or_end_" + std::to_string(id));
            emit(".L_or_true_" + std::to_string(id) + ":");
            emit("    movl $1, %eax");
            emit(".L_or_end_" + std::to_string(id) + ":");
            return;
        }

        if (binary.lhs) {
            generate_expr(*binary.lhs);
        }
        const int lhs_slot = alloc_slot();
        emit("    movq %rax, " + slot_offset(lhs_slot));
        if (binary.rhs) {
            generate_expr(*binary.rhs);
        }
        // Left operand in %rcx, right operand in %rax.
        emit("    movq " + slot_offset(lhs_slot) + ", %rcx");

        switch (binary.op) {
        case BinaryOp::Add:
            emit("    addq %rcx, %rax");
            break;
        case BinaryOp::Sub:
            emit("    subq %rax, %rcx");
            emit("    movq %rcx, %rax");
            break;
        case BinaryOp::Mul:
            emit("    imulq %rcx, %rax");
            break;
        case BinaryOp::Div:
        case BinaryOp::Mod:
            emit("    movq %rax, %r10");
            emit("    movq %rcx, %rax");
            emit("    cqto");
            emit("    idivq %r10");
            if (binary.op == BinaryOp::Mod) {
                emit("    movq %rdx, %rax");
            }
            break;
        case BinaryOp::Eq:
            emit("    cmpq %rax, %rcx");
            emit("    sete %al");
            emit("    movzbq %al, %rax");
            break;
        case BinaryOp::Ne:
            emit("    cmpq %rax, %rcx");
            emit("    setne %al");
            emit("    movzbq %al, %rax");
            break;
        case BinaryOp::Lt:
            emit("    cmpq %rax, %rcx");
            emit("    setl %al");
            emit("    movzbq %al, %rax");
            break;
        case BinaryOp::Le:
            emit("    cmpq %rax, %rcx");
            emit("    setle %al");
            emit("    movzbq %al, %rax");
            break;
        case BinaryOp::Gt:
            emit("    cmpq %rax, %rcx");
            emit("    setg %al");
            emit("    movzbq %al, %rax");
            break;
        case BinaryOp::Ge:
            emit("    cmpq %rax, %rcx");
            emit("    setge %al");
            emit("    movzbq %al, %rax");
            break;
        case BinaryOp::And:
        case BinaryOp::Or:
            break; // Handled above.
        }
    }

    void generate_call(const CallExpr& call) {
        std::vector<int> arg_slots;
        arg_slots.reserve(call.args.size());
        for (const auto& arg : call.args) {
            if (arg) {
                generate_expr(*arg);
            }
            const int slot = alloc_slot();
            emit("    movq %rax, " + slot_offset(slot));
            arg_slots.push_back(slot);
        }

        if (call.callee == "__builtin_print_i64") {
            uses_printf_ = true;
            emit("    leaq .LC_fmt_i64(%rip), %rdi");
            if (!arg_slots.empty()) {
                emit("    movq " + slot_offset(arg_slots[0]) + ", %rsi");
            } else {
                emit("    xorl %esi, %esi");
            }
            emit("    xorl %eax, %eax");
            emit("    call printf@PLT");
            return;
        }

        for (std::size_t i = 0; i < arg_slots.size() && i < 6; ++i) {
            emit("    movq " + slot_offset(arg_slots[i]) + ", " +
                 arg_register(i));
        }
        std::string target_storage;
        emit("    call " + std::string(call_target(call.callee, target_storage)));
    }
};

} // namespace

std::string generate_x86_64(const Program& program,
                            const CheckedProgram& checked) {
    (void)checked;
    Generator generator;
    return generator.generate(program);
}
