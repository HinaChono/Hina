# Hina Stage 0 引导编译器（`hinac0`）

`bootstrap/stage0/` 是 Hina 的**临时 C++20 Stage 0 引导器**，用于在 H1 自举之前验证语言的最小垂直切片（v0.1）。它只针对 **x86_64 Linux**，最终将由 Hina 编写的编译器（`compiler/`）取代，并在 H1 自举完成后删除；Hina-UI 或运行时产品不得依赖本目录。

当前版本：`hinac0 0.1.0-stage0`（H0.1 垂直切片）。

## 管线

```
SourceFile → Lexer → Tokens → Parser → AST → Sema（CheckedProgram 侧表）
  → x86_64 GNU 汇编 → 系统 cc 汇编/链接 → 可执行文件
```

- `src/lexer.*`、`src/parser.*`、`src/ast.hpp`：词法与递归下降语法分析。
- `src/sema.*`：名字、类型、可变性与全路径返回检查。
- `src/codegen.*`：System V AMD64 ABI 汇编生成（栈槽、16 字节对齐、PIC 兼容）。
- `src/diag.*`：统一诊断渲染（`<path>:<line>:<col>: error: <message>`）。
- `src/driver.*`：`check_file` / `build_file` / `run_cli`。
- `tests/`：自带极简测试框架与端到端 CLI 测试；`tests/fixtures/` 为规范固定的测试用例。

## 构建与测试

要求：g++ 12+（C++20）、CMake ≥ 3.25、GNU `as` / 系统 `cc`。无第三方依赖。

```bash
cmake -S bootstrap/stage0 -B bootstrap/stage0/build -G "Unix Makefiles"
cmake --build bootstrap/stage0/build -j
ctest --test-dir bootstrap/stage0/build --output-on-failure
```

在仓库根目录运行。`ctest` 包含单元测试（`stage0_unit`）与 CLI 版本测试（`cli_version`）；`stage0_unit` 内还通过 `HINAC0_BIN` 调用真实 `hinac0` 执行端到端测试（`tests/driver_e2e_test.cpp`）。

## CLI 用法

```bash
# 版本与帮助
./bootstrap/stage0/build/hinac0 --version   # 输出 hinac0 0.1.0-stage0
./bootstrap/stage0/build/hinac0 --help

# 只做语法/语义检查（成功时 stdout/stderr 均为空）
./bootstrap/stage0/build/hinac0 check bootstrap/stage0/tests/fixtures/valid/arith.hina

# 编译并链接，然后运行
./bootstrap/stage0/build/hinac0 build bootstrap/stage0/tests/fixtures/valid/arith.hina -o /tmp/hina-demo
/tmp/hina-demo   # 打印 55，退出码 0

# 保留生成的汇编
./bootstrap/stage0/build/hinac0 build bootstrap/stage0/tests/fixtures/valid/return_42.hina \
  -o /tmp/r42 --emit-asm /tmp/r42.s
```

CLI 契约：

- `--version` 输出精确 `hinac0 0.1.0-stage0\n` 并退出 0；`--help` 把用法写到 stdout 并退出 0。
- `check <file.hina>`：成功退出 0 且无输出；用户编译错误把诊断写到 stderr 并退出 1；文件不可读退出 2（stderr 含 `cannot read`）。
- `build <file.hina> -o <out> [--emit-asm <path>]`：先完成全部前端检查与代码生成，成功后才写汇编并调用系统 `cc` 链接；编译失败退出 1 且不创建/不覆盖 `<out>`，也不写 `--emit-asm`；IO/链接/用法错误退出 2（用法错误 stderr 含 `usage:`）。临时汇编文件（系统临时目录下 `hinac0-<pid>-<n>.s`）在成功或失败后都会清理，除非通过 `--emit-asm` 指定保留路径；链接失败会删除半成品输出。
- 所有传入 shell 的路径（输入/输出/汇编）都做单引号安全转义，因此路径可含空格；链接命令形如 `cc -x assembler '<asm>' -o '<out>'`。

## Stage 0 v0.1 语言子集

规范真源见 [`docs/specs/hina-language-0.1.md`](../../docs/specs/hina-language-0.1.md)（Appendix A）。概要：

- 单文件；仅标量 `Int`（`I64`）、`Bool`、`Unit`。
- 顶层 `fn` 函数，入口 `fn main() -> Int`；最多 6 个参数（System V AMD64 整型寄存器 `rdi,rsi,rdx,rcx,r8,r9`）；非 Unit 函数必须显式 `return`。
- 语句换行分隔、不写分号；`let`/`var`、`if`/`else`（`else` 后必须是 `{`）、`while`、`return`、赋值；`//`、`///`、可嵌套 `/* */` 注释。
- 表达式写在同一行；整数/布尔运算、比较、`&&`/`||`/`!` 短路；一元负号；`* / %` 高于 `+ -`。
- 不支持模块、字符串、结构体、枚举、数组、方法、泛型、所有权模式等（留待 H0.2/H1）。

## Stage 0 v0.1 明确偏差（临时）

以下行为仅为 Stage0 引导期方便，与最终语言设计不同，必须在 H0.2/H1 对齐或移除：

| 偏差 | Stage0 v0.1 行为 | 计划 |
|---|---|---|
| 整数溢出 | `+ - *` 按 64 位二补码回绕 | 最终语言默认溢出 trap；H0.2 对齐 |
| 除零/取模零 | 由 `idiv` 触发硬件 trap（SIGFPE），无运行时检查 | 保留硬件 trap 行为，H0.2 明确运行时语义 |
| 内建输出 | `__builtin_print_i64(x: Int) -> Unit` 为临时内建（`printf("%ld\n")`） | H1 移除，由 `hina_std` 替代 |
| 返回 | 不要求非 Unit 函数的尾表达式返回，必须写 `return`；`else if` 暂不支持 | H0.2 支持尾表达式返回与 `else if` |
| 汇编与链接 | 生成 GNU 汇编文本并调用系统 `cc -x assembler` 链接（依赖 libc `printf`） | 最终由 H1/H2 自研后端与链接，不写独立 ELF |
| 编译器实现 | 临时 C++20 引导代码（仅在 `bootstrap/` 允许） | H1 自举后用 Hina 编译器替换并删除本目录 |

## 范围之外

本目录不实现 armv7、Windows/macOS、着色器/SPIR-V、独立 ELF 写出、寄存器分配、模块系统、标准库、包管理等；`Hina-UI` 在独立仓库，不在本计划范围内。

## 测试 fixtures

`tests/fixtures/valid/` 与 `tests/fixtures/invalid/` 的内容由语言规范 0.1 Appendix A 固定，期望结果见该附录。H0.1 中 fixtures 暂不加 SPDX 头以保持行号断言稳定，后续由 `REUSE.toml` 统一覆盖。

## 许可证

GPL-3.0-or-later，见仓库根目录 [`LICENSE`](../../LICENSE)。
