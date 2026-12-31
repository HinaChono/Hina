# Hina

**Hina** 是一门通用系统编程语言：高性能、高安全性、高扩展、易用；静态强类型、AOT 编译、无 tracing GC、能力安全、结构化并发、可自举。Hina 语言支持编译到 Windows、macOS、Linux、Android、iOS、Web 六个平台。

本仓库只包含 Hina 语言本身：

- 语言规范、设计文档、RFC、路线图
- `hinac` 编译器（最终用 Hina 编写并自举）
- `hina_std` 标准库
- `hina` CLI、`hinafmt`、`hina-lsp`、`hina-doc`、测试与包管理
- `bootstrap/`：临时 C++20 Stage 0 引导器（仅 x86_64 Linux，最终移除）

前端框架 **Hina-UI**（全部用 Hina 编写，原生 GPU 自绘，带稳定 C ABI 与 12 个语言 SDK）在独立仓库：[HinaChono/Hina-UI](https://github.com/HinaChono/Hina-UI)。

## 当前状态

**H0.1 已完成（Stage 0 垂直切片）**：临时 C++20 编译器 `hinac0` 0.1.0-stage0 能把规范定义的最小 Hina 子集（v0.1）编译为 x86_64 Linux 可执行文件，并通过单元测试与端到端 CLI 测试验证；语言规范 0.1 草案已落地（含 Stage 0 子集附录）。

- 设计文档（已批准，2026-12-31）：[`docs/design/hina-language-design.md`](docs/design/hina-language-design.md)
- 语言规范 0.1 草案：[`docs/specs/hina-language-0.1.md`](docs/specs/hina-language-0.1.md)
- Stage 0 引导器说明：[`bootstrap/stage0/README.md`](bootstrap/stage0/README.md)

### 构建与运行 Stage 0 演示

要求：g++ 12+（C++20）、CMake ≥ 3.25、GNU `as` / 系统 `cc`（x86_64 Linux）。

```bash
cmake -S bootstrap/stage0 -B bootstrap/stage0/build -G "Unix Makefiles"
cmake --build bootstrap/stage0/build -j
ctest --test-dir bootstrap/stage0/build --output-on-failure

./bootstrap/stage0/build/hinac0 --version
./bootstrap/stage0/build/hinac0 check bootstrap/stage0/tests/fixtures/valid/arith.hina
./bootstrap/stage0/build/hinac0 build bootstrap/stage0/tests/fixtures/valid/arith.hina -o /tmp/hina-demo
/tmp/hina-demo   # 打印 55，退出码 0
```

Stage 0 v0.1 的已知临时偏差（整数回绕、除零 `idiv` trap、`__builtin_print_i64`、无尾表达式返回、系统 `cc` 链接、C++20 引导器将在 H1 移除）详见 [`bootstrap/stage0/README.md`](bootstrap/stage0/README.md)。

## 路线图概览

- **H0**：语言规范 + C++20 Stage 0 引导器（仅 Linux）；先用最小可运行垂直切片（H0.1）验证编译管线，再扩展子集并编译 `compiler/` 的 Hina 源码（H0.2/H0.3）。
  - **H0.1（已完成）**：规范 0.1 草案 + Stage 0 垂直切片（`hinac0` 可编译算术、控制流、函数调用、内置输出，并给出规范诊断）。
  - **H0.2（下一步）**：扩展 Stage 0 子集以支持 structs、enums、`match`、数组/slices、方法、泛型等，开始编译 `compiler/` 的 Hina 源码，并扩展标准库最小接口；同时对语言语义对齐整数溢出 trap 与尾表达式返回（更新规范版本号）。
  - **H0.3**：继续完善 `compiler/` Hina 源码编译所需的子集与测试。
- **H1**：Hina 编写的完整编译器、自举固定点、工具链、C ABI 导出、着色器前端 + SPIR-V、x86_64 Linux 宿主。
- **H2**：六个目标平台（深度兼容档：Win7 SP1/8.1/10/11 x64、macOS 10.15+ x86_64 / 11+ arm64、glibc 2.17+ Linux、Android 7.0+ arm64+armv7、iOS 12+、最早 WebGL2 浏览器）、Windows/macOS 双架构宿主工具链、其余着色器后端、可复现种子。
- **H3**：语言 1.0。

## 许可证与贡献

- 许可证：[GPL-3.0-or-later](LICENSE)（强 copyleft，无链接例外）。
- 贡献规则见 [`CONTRIBUTING.md`](CONTRIBUTING.md)：DCO sign-off（`git commit -s`），入站=出站，不要求 CLA。
- 视觉基准与 Hina-UI 的 Hina Design Language 0.1 见 Hina-UI 仓库的 `design/visual-review/`；视觉调整须先改 HTML 评审稿并经所有者确认。
