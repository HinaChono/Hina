# Hina 语言设计文档

- 日期：2026-12-31
- 状态：**Approved（2026-12-31 所有者回复“按默认确认”，设计生效）**
- 仓库：`HinaChono/Hina`
- 许可证：`GPL-3.0-or-later`（已确认）
- 确认记录：所有者已按默认确认以下口径——许可证 `GPL-3.0-or-later`；自研边界允许 OS FFI 薄绑定、标准数据表、OFL 字体（Hina-UI）与 Hina-UI 以 Hina 编写的构建期生成器 + OS SDK 工具打包；Stage 0 临时 C++20 仅 x86_64 Linux、最终移除，接受可复现预编译种子；采用深度兼容平台底线（Win7 SP1/8.1/10 1809+/11 x64、macOS 10.15+ x86_64 / 11+ arm64、glibc 2.17+、Android 7.0+ arm64+armv7、iOS 12+、Chrome 57+/Edge 79+/Firefox 52+/Safari 15+；宿主 Win10 1809+、macOS 11+ 双架构、Linux glibc 2.17+）；C ABI 导出与编译器 `@shader` 子集纳入语言。
- 关联设计：`HinaChono/Hina-UI` 仓库的设计文档 `docs/design/hina-ui-design.md`
- 说明：本文件取代 2026-12-31 早先的单仓库合并草案；Hina 与 Hina-UI 分为两个仓库独立开发与发布。

## 0. 摘要

**Hina** 是一门通用系统编程语言：静态强类型、AOT 编译、无 tracing GC、内存安全默认、能力安全、结构化并发、可自举。它面向需要直接控制设备与性能的软件，同时通过卫生宏、`comptime`、属性、显式布局控制与能力系统，为 Hina-UI 这类框架提供良好的扩展底座。

Hina 语言本身**不包含** UI 框架、设计语言、GPU 渲染器、文本排版引擎、字体或平台控件；这些全部属于下游仓库 `Hina-UI`。Hina 只承诺：

1. 一套语言与编译器，可以编译到 Windows、macOS、Linux、Android、iOS、Web 六个目标平台运行。
2. 一个自举的编译器与工具链（`hinac`、`hinafmt`、`hina-lsp`、`hina` CLI、包管理、测试）。
3. 一套核心标准库 `hina_std`（通用系统能力，不含 UI）。
4. 稳定 C ABI 的导出能力（动态/静态库、Wasm 导出、回调），使 Hina-UI 与其它语言 SDK 能调用 Hina 编写的库。
5. 独立、可复现的版本发布与种子编译器；Hina-UI 只依赖已发布的 Hina 版本。

`HinaChono/Hina` 与 `HinaChono/Hina-UI` 的依赖方向严格单向：

```text
HinaChono/Hina-UI  ──依赖──▶  HinaChono/Hina
（Hina 编写的前端框架 + 各语言绑定）   （语言、编译器、std、工具链）
```

## 1. 定位与仓库边界

### 1.1 Hina 仓库负责

- 语言规范、设计文档、RFC。
- `hinac` 编译器（最终用 Hina 编写并自举）、后端代码生成（x86_64 / aarch64 / wasm32）。
- 运行时最小设施（启动、线程、栈/任务调度、分配器接口、panic/回溯、C ABI 兼容层）。
- `hina_std` 标准库。
- 工具链：`hina` CLI、`hinafmt`、`hina-lsp`、`hina-doc`、`hina test`、`hina pkg`、`hina bench`。
- Stage 0 C++20 引导编译器与可复现构建脚本（`bootstrap/`，最终移除出产品路径）。
- 语言一致性、所有权/借用/能力负例、解析器 fuzz、自举固定点测试。

### 1.2 Hina 仓库不负责

- 任何 UI、控件、主题、Hina Design Language、HIG、绑定 SDK。
- GPU 抽象与后端、2D 渲染器、文本整形/排版/字形、布局引擎、无障碍语义树实现。
- 字体资产与 `hina_i18n`（这些属于 Hina-UI）。
- 具体应用示例（除语言示例与测试程序）。

### 1.3 Hina-UI 如何使用 Hina

- Hina-UI 的全部核心源码（GPU、渲染、文本、布局、UI、平台壳）用 Hina 编写，放在 Hina-UI 仓库。
- Hina-UI 在包清单中锁定兼容的 Hina 版本范围（例如 `hina = ">=0.1, <0.2"`），在 CI 中同时测试 Hina 稳定版与 nightly。
- Hina-UI 所需的语言特性通过 Hina 仓库的 RFC 提出；Hina 仓库不直接接受“为了某个 UI 控件”的临时特判。
- Hina 的 `component / state / view` 等 UI 声明式写法**不是编译器内建关键字**；它们由 Hina-UI 通过卫生宏、`comptime`、声明式块构建语法与属性实现，属于库级 DSL。Hina 语言只提供足够的扩展机制与良好的调用语法。

## 2. 目标、非目标与成功标准

### 2.1 目标

- **L1 性能**：AOT 原生代码；无 GC 停顿；值语义零隐式拷贝；显式分配器/arena；无隐藏分配；泛型单态化零成本；无运行时反射热路径；可预测的析构与内存布局。
- **L2 安全**：安全默认；内存安全、类型安全、空值安全、数据竞争自由、资源安全、能力安全；`unsafe` 边界清晰且可禁用；构建可复现。
- **L3 扩展**：traits、泛型、值参数、`comptime`、卫生宏、属性、能力、C ABI 导出、FFI、包系统；足以支撑 Hina-UI 的 UI DSL 与着色器子集。
- **L4 易用**：少而一致的概念、局部类型推断、无生命周期标注、无分号、唯一格式化器、可读诊断、一体化工具链。
- **L5 全平台**：同一份 Hina 代码可编译到 Windows、macOS、Linux、Android、iOS、Web；编译器宿主先 Linux 后 Windows/macOS。
- **L6 自举**：编译器用 Hina 重写并自编译；引导宿主最终移除；种子可复现、可校验。

### 2.2 非目标

- 不做 UI 框架、设计系统、图形引擎或字体（属于 Hina-UI）。
- 不做 Web 浏览器或 DOM/CSS 引擎；不嵌入 JS 引擎。
- 不提供 tracing GC、异常抛出/捕获、类继承、空指针。
- 不把 UI 关键字硬编码进语言核心。
- 不承诺单一静态二进制在所有平台零系统依赖；各平台遵循系统 ABI 与平台库要求。
- 不采用 GPL 链接例外（除非所有者日后明确改变决定）。

### 2.3 成功标准

1. Hina 编译器能编译自身，Stage 1 与 Stage 2 固定点一致，可复现构建哈希一致。
2. 安全代码中的内存/所有权/借用/空值/溢出/并发/能力规则由编译器检查，并有正反例测试集与 fuzz 覆盖。
3. 同一个 Hina 系统程序能编译为六个目标平台的可运行产物。
4. Hina-UI 能仅依赖发布版 Hina（不复制编译器补丁）实现其 GPU/文本/UI 核心，并通过 C ABI 向 C/C++ 等语言导出稳定接口。
5. 新用户用 `hina new` 创建项目，用一条命令构建、测试、格式化并看到可读的错误诊断。

## 3. 约束、自研口径与引导宿主

### 3.1 所有者已确认的约束

1. 完全不考虑开发难度；核心底层算法全部自研。
2. 语言路线：自创 Hina 语言，允许引导期使用临时宿主，最终自举并移除宿主。
3. 语言宗旨：高性能、高安全性、高扩展、易用，融合并取舍现有先进语言的设计理念。
4. 许可证：GPL（默认 `GPL-3.0-or-later`，待最终确认版本）。
5. 两仓库拆分：Hina 语言与 Hina-UI 框架分别开发，避免混合。

### 3.2 自研边界（默认，待所有者确认）

- 允许 OS SDK、GPU 驱动接口的薄 FFI 绑定，以及平台链接/签名/打包工具作为系统设施。
- 允许 Unicode、OpenType、字体格式等公开标准与数据表作为数据资产；Hina 核心不引入其参考实现代码。
- 允许引导期临时使用 C++20（仅限 `bootstrap/`，不进入最终产品）。
- 平台最小粘合产物（Web JS 加载器/DOM 镜像、Android 清单与 Java 入口胶水、Apple bundle 元数据等）由 Hina-UI 仓库用 Hina 编写生成器并在构建期运行生成；Hina 语言仓库**不新增 JS/Java/DEX/Objective-C 源码生成后端**，只提供标准输出格式、构建期 Hina 程序运行能力与打包钩子；生成物由对应 OS SDK 工具（Android build-tools、Xcode、Windows SDK 等）编译/签名。

### 3.3 引导宿主与种子

- Stage 0 编译器以 C++20 编写，仅运行于 x86_64 Linux，以 GPL-3.0-or-later 发布，最终从产品路径移除。
- 第一阶段自举只要求 x86_64 Linux 宿主；Windows x64 与 macOS arm64 的 `hinac`/工具链在 H2 交付；此前从 Linux 交叉编译是受支持路径。
- 发布可复现构建的预编译种子编译器（按宿主与架构），附 SHA-256 与构建清单。从源码自举需要前一版种子或在 Linux 上回到 Stage 0。

## 4. Hina 语言设计

### 4.1 宗旨与冲突裁决

1. **安全优先于便利**：默认安全；越界、溢出、数据竞争、空值、资源泄漏在安全代码中必须被检查或证明；进入不安全边界必须显式 `unsafe`，且可被 `@strict` 禁止。
2. **性能可预测**：AOT、无 GC、无异常、无运行时反射热路径、无隐藏分配；安全与性能冲突时，先由编译器证明/检查消除解决，仍不行则要求显式 opt-in，而不是静默变慢或静默变危险。
3. **易用**：一个概念只做一件事；常见任务只有一种写法；唯一风格格式化器；诊断解释“为什么”和“怎么改”。
4. **高扩展**：扩展点有稳定边界（trait、宏、comptime、FFI、能力、C ABI）；不靠编译器临时特判。

### 4.2 语言概览

- 静态强类型、局部/闭包类型推断、名义类型为主；表达式导向 + 命令式核心 + 模式匹配。
- 模块化、AOT 编译；运行目标为原生与 wasm32；无 tracing GC、无异常、无 null、无类继承、无全局可变状态。
- `comptime` 编译期求值、卫生宏、属性；泛型默认单态化；动态分发必须显式 `dyn`。
- 结构化并发；能力安全；确定性析构；线性资源约束。
- 词法风格：UTF-8 源码；Unicode XID 标识符；关键字 ASCII；`//`、`///` 文档注释、可嵌套 `/* */` 块注释；语句换行分隔 **不写分号**；块用 `{}`；`if`/`match`/`loop`/`while`/`for ... in ...` 均为表达式；函数体最后一个表达式是返回值，也支持 `return`。

### 4.3 声明与命名约定

```hina
module app

use std.fs.{File, Fs}
use std.io.IoError

const MAX_RETRIES: U32 = 3

pub struct Config {
    pub name: String = "default"
    pub timeout_ms: U32 = 5_000
}

pub enum Shape {
    Rect(width: F32, height: F32),
    Circle(radius: F32),
    Group(children: List[Shape]),
}

pub trait Draw {
    fn draw(self, canvas: inout Canvas)
}

extend Shape : Draw {
    fn draw(self, canvas: inout Canvas) { /* ... */ }
}

fn parse(input: StringView) -> Result[Config, ParseError] {
    var config = Config {}
    for line in input.lines() {
        let trimmed = line.trim()
        if trimmed.is_empty() { continue }
        let (key, value) = trimmed.split_once('=')?
        config.apply(key.trim(), value.trim())?
    }
    return Ok(config)
}
```

- 类型命名 `PascalCase`；函数/变量/字段 `snake_case`；常量 `SCREAMING_SNAKE_CASE`；模块 `snake_case`；枚举变体 `PascalCase`，类型可推断时用 `.Variant` 简写。
- `let` 不可变绑定、`var` 可变绑定、`const` 编译期常量、`pub` 显式导出（模块内默认私有）。
- 泛型使用方括号：`List[Int]`、`Result[Config, Error]`、`Option[T]`；固定数组 `[T; N]`；借用视图 `StringView`、`Slice[T]`。
- 整数：`I8/I16/I32/I64/ISize`、`U8/U16/U32/U64/USize`，默认 `Int = I64`、`Uint = U64`；浮点 `F32/F64`，默认 `Float = F64`；无隐式数值转换。`Bool`、单元 `()`、底类型 `Never`；字符串 `String`（UTF-8 自有）与 `StringView`（借用）。
- 调用可带标签参数（供普通 API 与 DSL 使用）；语言不强制所有函数使用标签。
- 示例为方向性示意；最终 EBNF/关键字/优先级由语言规范与编译器确定。

### 4.4 类型系统

- `struct` 值类型；`enum` 和带负载 ADT；`trait`（默认方法、关联类型、关联常量、扩展方法）；无继承；组合优先。
- 泛型参数可带约束：`[T: Ordered + Clone]`、值参数 `[N: USize]`；默认单态化。`dyn Trait` 显式动态分发。
- 孤儿规则与实现一致性检查；无隐式转换；无运行时反射 API 进入热路径；`comptime` 反射可用。
- `Option[T]` 与 `Result[T, E]` 在 prelude；`?` 传播错误，要求函数返回兼容的 `Result`。
- 可恢复错误全部走 `Result`；panic 仅用于违反程序不变量，release 默认 `panic = abort`。
- 类型推断保守且局部：函数签名必须完整；`Copy` 只能显式 `@derive(Copy)` 用于小尺寸 POD；`Send`/`Share` 为自动 trait。

### 4.5 值语义、所有权与内存

**核心模型：值语义 + 仿射所有权 + 隐式借用检查 + `Shared[T]`/`Weak[T]` 引用计数 + 显式 arena + 线性资源。**

- **值语义**：赋值/传参默认无隐式深拷贝。小 `Copy` 类型复制；其余默认只读借用（`read`），需要转移所有权用 `take`，需要可变借用用 `inout`；需要副本显式 `.clone()`。
- **参数模式**：
  - `fn f(x: T)`：对非 `Copy` 的 `T` 只读借用；对 `Copy` 按值传入。
  - `fn f(inout x: T)`：独占可变借用；调用 `f(inout value)`。
  - `fn f(take x: T)`：所有权转移；调用 `f(take value)`，之后原变量不可用。
  - 返回值默认拥有所有权；`Shared[T]` 句柄可复制。
- **不写生命周期标注**：借用生命周期由编译器推断；不借用逃逸。
  - 返回借用时仅允许编译器可按“单一借用来源”规则无歧义确定的场景（`self` 或唯一借用参数）；无法无歧义推断时，要求返回自有值或把视图绑定到单一所有者；不引入生命周期语法。
  - 闭包捕获同样推断：非逃逸闭包可借用（含 `inout`）；逃逸闭包必须取得所有权或捕获 `Shared` 句柄。
- **共享所有权**：`Shared[T]` 引用计数、`Weak[T]` 破环；唯一引用时可通过 `inout` 取得独占访问；内部可变性用 `Cell[T]`/`Mutex[T]`。线程局部且非 `Send/Share` 的 `Shared` 使用非原子计数；可跨线程时自动使用原子计数（实现细节由编译器/标准库保证，源码接口一致）。
- **确定性析构**：实现 `Drop` 的类型在作用域结束、所有权转移/覆盖时按确定顺序析构；无 GC 终结器。
- **Arena/分配器**：标准库提供通用分配器接口、`Arena[T]`、`Scratch` 帧分配器；分配器显式传递或由能力对象提供。
- **线性资源**：GPU 句柄、文件、事务等可标记 `linear`/`must_consume`；编译器要求显式消费，不能只靠 `Drop` 的协议由线性约束保证。
- **未初始化**：安全代码必须初始化；`MaybeUninit[T]` 类操作只在 `unsafe`。
- **边界与溢出**：索引/切片边界默认检查；整数溢出默认触发 trap；编译器在能证明安全时消除检查；需要速度时使用显式 `wrapping_add` 等或 `unchecked { }`（受 `unsafe`/受控策略约束）。
- **`defer`**：`defer { ... }` 逆序在作用域退出时执行，用于恢复与清理；不替代 `Drop`。

### 4.6 空值、错误与资源

- 无 null；可空性用 `Option[T]`；`match`/`if let`/`?` 处理。
- 无异常；可恢复错误用 `Result[T, E]`；标准库定义 `Error` trait（显示消息、错误码、来源链，开发构建可选回溯）。
- 资源生命周期 = 所有权 + `Drop` + 线性约束；FFI 失败转换为 `Result`；`unsafe` 边界必须由安全封装给出不变量说明。

### 4.7 并发与数据竞争自由

- **结构化并发**：`scope { ... }` 内 `spawn` 的任务必须在作用域结束前完成或被取消；`Task[T]` 可 `.await`；协作式取消；异常路径不跨 FFI 展开。
- **async/await**：无内置绿色线程；`async fn` 编译为状态机；执行器与工作线程由运行时提供；I/O 经能力对象与平台异步机制集成。
- **数据竞争自由**：
  - `Send`（可安全跨线程转移所有权）与 `Share`（可安全被多线程共享只读/同步引用）自动推导。
  - 线程间通过通道、任务返回值或隔离所有权通信；普通 `Shared[T]` 只有 `Send + Share` 时可跨线程（引用计数原子化）；可变共享必须经 `Mutex`、原子类型或消息传递。
  - 无全局可变状态；模块级 `var` 仅允许线程局部或显式同步对象。
  - 调试运行时提供自有数据竞争检测，发布构建移除。
- **Web 并发基线**：单线程 wasm 与普通静态托管可运行（无 COOP/COEP 响应头依赖）；多线程仅在跨源隔离可用时作为可选增强；同一套结构化并发 API 在单线程/多线程下语义一致。
- **UI 框架衔接**：Hina 只提供并发原语；UI 主线程模型由 Hina-UI 定义在其能力对象与运行时之上。

### 4.8 能力安全与 `unsafe`

- **能力（capability）**：无隐式环境权限。核心能力（文件、网络、进程、环境变量、时钟、随机数等）是显式值，由宿主在入口传入 `pub fn main(caps: Caps)`，再显式传给需要的代码。
- **库级能力**：标准库提供核心能力类型；库（如 Hina-UI 的 `Gpu`、`Window`）可以定义自己的不透明能力值/句柄，只能由宿主或受信任运行时构造并传入；安全代码无法伪造。能力对象可携带资源释放与平台上下文。
- **应用清单/权限**：应用清单声明所需能力；平台壳（含 Hina-UI 的平台壳）决定授予；测试使用假能力（内存文件系统、确定性时钟）。
- **`unsafe`**：只在 `unsafe { ... }`、`unsafe fn`、`unsafe extern` 中出现；允许裸指针解引用/算术、FFI 调用、内联汇编、未初始化内存操作、`unchecked` 越界/溢出、布局重解释。每个安全封装必须写不变量；模块/包可用 `@strict` 禁止 `unsafe`。
- 内核中 FFI 与驱动交互集中在审计边界（Hina-UI 的 GPU/平台模块），语言 std 上层保持安全。

### 4.9 扩展机制

- **trait/扩展方法**：默认静态分发；`dyn Trait` 显式动态分发；扩展方法受一致性检查约束。
- **泛型**：单态化；值参数与关联类型；trait 约束；无高阶类型；不做图灵完备模板元编程。
- **`comptime`**：编译期执行的受限纯函数（无 I/O，除诊断与目标信息）；用于常量、类型构造、代码生成；结果哈希进入增量缓存。
- **卫生宏**：基于类型化语法树/Token 的 `macro`，卫生默认；只用于语法糖与声明式 DSL，鼓励优先普通函数/泛型/comptime。
- **属性**：有限的编译器属性：`@derive(...)`、`@test`、`@export(c)`、`@repr(C)`、`@shader(...)`（见 4.11）等；第三方不能定义任意改变语义的属性。
- **C ABI 导出（Hina-UI 与绑定的关键依赖）**：
  - `@export(c)`/`extern "C"` 导出 C 调用约定的函数；支持标量、`#[repr(C)]` 结构体按值/指针传递、函数指针、回调与 `userdata`；
  - 支持编译为静态库、动态库、Wasm 导出模块；
  - 输出不透明句柄的创建/保留/释放；错误码与出参；禁止跨 C ABI 展开（`panic` 必须 abort/catch）；
  - 线程亲和性与回调线程由导出库的契约规定；编译器提供 `thread_local`/线程局部错误槽等基础；
  - C 头文件由导出的 ABI 定义生成；具体生成器由工具链/Hina-UI 提供。
- **FFI**：稳定 C ABI；`extern "C"` 导入；布局可控；跨语言对象生命周期由安全封装表达；插件/热重载使用版本化 ABI。
- **包系统**：内置 `hina.pkg` 清单、语义版本、锁文件、可复现构建、SPDX 许可声明；默认从源码构建；支持 Git/本地/vendored 依赖；中心 registry 可后置。

### 4.10 与 Hina-UI 的边界：DSL 由库提供

- 语言核心不包含 `component`、`state`、`view`、`on click =>` 等 UI 语义。
- Hina 提供：卫生宏、`comptime`、声明式块构建语法（尾随块/label 参数/构建器调用）、属性、命名参数、结构化并发、能力、C ABI。
- Hina-UI 将在自己的仓库中定义 `component`、`state`、`view` 等 API，把 Hina 的声明式块写法映射为 UI 组件树；示例（属于 Hina-UI 包，不是语言关键字）：

```hina
use hina_ui.{App, Button, Column, Text, Type, run}

// Hina-UI 提供的宏/组件写法示意（定义在 Hina-UI 仓库）
component Counter {
    state count: Int = 0
    view {
        Column(padding: 24, gap: 12) {
            Text(f"点击 {count}") { role: Type.display }
            Button("加一") {
                on click => count += 1
            }
        }
    }
}
```

这种边界确保 Hina 语言可独立演进，Hina-UI 也能按自己的发布节奏定义 UI API，而无需修改编译器关键字。

### 4.11 着色器子集与 Hina Shader IR

- **归属**：Hina 编译器内置受限的着色器前沿语言（Hina 子集，`@shader(stage: vertex|fragment|compute, entry: "main")`），自带 Hina Shader IR 与后端代码生成；Hina-UI 不实现自己的着色器编译器/转译器。内建着色器与第三方自定义着色器都用 Hina 编写。
- **语言边界**：标量/向量/矩阵、纹理与采样器、顶点/实例/片元/工作组内建变量、uniform/push-constant/storage 资源绑定、受限循环/分支/函数、`@location`/`@builtin` 等属性、GLES 精度限定；无指针/堆分配/泛型/动态分发/闭包/异常/I/O。精确语法由语言规范与 `docs/specs/hina-shader-ir.md` 定义。
- **编译输出**：

| GPU 目标 | 编译器输出 |
|---|---|
| Vulkan | SPIR-V 二进制（自研 SPIR-V 生成器） |
| Metal | MSL 源码 |
| D3D12（Win10 1809+） | HLSL 源码；在构建/安装期调用 Windows 自带 D3DCompiler 生成 SM 5.1 DXBC（OS 工具）；自研 DXBC/DXIL 生成器列为 post-1.0 可选 |
| D3D11（Win7 SP1/8.1，以及 Win10/11 回退） | HLSL SM 4.0+ 源码 → 经 OS D3DCompiler_47 生成 DXBC；基础着色器集限制在 SM 4.0 能力内 |
| OpenGL 3.3（Linux 无 Vulkan 回退） | GLSL 3.30 源码；基础着色器集限制在 GLSL 3.30 / GLES 3.00 / SM 4.0 的公共能力内 |
| GLES 3.x / WebGL2 | GLSL ES 3.00 源码 |
| WebGPU | WGSL 源码 |

- **反射元数据**：每个入口输出阶段、入口名、资源绑定（组/绑定号/类型/访问）、push constant、工作组大小等，供 Hina-UI 创建并校验管线布局；入口签名、stage 级内建、资源限制在编译期检查；不合法着色器必须编译失败并给出诊断，而不是运行时崩溃。
- **与 Hina-UI 的分工**：编译器只负责着色器前端、IR、目标输出与反射。Hina-UI 负责 Hina Shader Library（图元/图层/模糊等内建着色器）、材质 API、绑定组/管线布局、管线缓存、后端能力降级与运行时管线创建错误处理。
- **第三方自定义着色器**：第三方以 Hina 包发布 `@shader` 模块或预编译管线缓存产物，经 Hina-UI 的 `Material`/扩展 API 注册；宿主语言 SDK 不接收 MSL/HLSL/WGSL 源码字符串，而是加载 Hina 写好的 Material/着色器包或预编译产物（Tier B）。
- **交付阶段**：H1 交付着色器前端 + IR + SPIR-V + 反射（Hina-UI U0 Vulkan 必需）；H2 交付 MSL、HLSL（SM5.1 / D3D11 SM4.0+）、GLSL 3.30、GLSL ES 3.00、WGSL 输出与跨后端着色器一致性测试（Hina-UI U1 必需）；compute 着色器可选。基础 Shader Library 必须使用各后端公共能力（SM4.0 / GLSL 3.30 / GLES 3.00 / WebGL2 / Metal / Vulkan 1.0 / SPIR-V 公共集），高级特性按后端能力探测。

### 4.12 执行模型与性能

- **AOT 编译**：原生目标直接生成机器码；Web 生成 wasm32。构建 profile：
  - `dev`：调试信息、边界/溢出检查、回溯、竞争检测、快速增量编译；
  - `release`：优化、LTO、`panic = abort`、无调试信息、检查只保留无法静态消除的部分；
  - `checked-release`（默认发布档）：release 优化 + 关键安全调试保留；
  - `fast`：显式选择更激进优化；仍需显式 `unsafe` 才能关闭安全边界。
- **无隐藏成本**：除语言明确构造外无隐式分配；无隐式装箱；泛型单态化零成本；`dyn` 单次虚表分发。
- **无 GC 停顿**：值语义 + 引用计数 + arena；热路径可预分配；避免全局锁。
- **编译期求值**：常量折叠、comptime；死代码消除、内联、标量替换、边界检查消除、去虚拟化、LTO。
- 性能预算通过基准测试确定（见第 8 节），不预先承诺未测量数字。

### 4.13 设计理念融合与取舍

| 来源 | 吸收 | 拒绝/改造 |
|---|---|---|
| Rust | 所有权/仿射资源、ADT、`Option`/`Result`、模式匹配、trait、泛型、`unsafe` 隔离、无 GC、C ABI | 显式生命周期标注、借用检查语法负担、宏系统复杂度、Cargo 生态碎片 |
| Swift | 值语义、`inout`、协议扩展、可读标签、确定性 ARC 思路 | 隐式 ARC 环问题；改为显式 `Shared`/`Weak` + arena；拒绝 ObjC 互操作模型作为核心 |
| Hylo / Val | mutable value semantics、无生命周期标注、非逃逸 `inout` 借用、`sink`/take 思想 | 不照搬语法；加入共享引用与库级扩展 |
| Zig | `comptime`、显式分配器/arena、无隐藏控制流、跨平台 AOT 与 C ABI | 减少过度显式与编译期反射的可用性负担；更友好诊断 |
| Kotlin / Java | 简洁语法、空值安全、DSL 友好、结构化并发、扩展方法 | 拒绝 JVM/GC/运行时反射；扩展受一致性规则约束 |
| Pony / Erlang | 引用能力/隔离思想、消息传递、无共享可变状态 | 简化为 `Send`/`Share` + 所有权隔离 + 结构化并发 |
| Go | 工具链一体化、快速构建、唯一格式、内置包管理、部署简单 | 拒绝 GC、隐式零值/空指针、有限泛型、缺乏 ADT |
| OCaml / Haskell | ADT、穷尽检查、类型推断 | 拒绝默认 GC 与 monadic I/O 风格；保持命令式核心可读 |
| C++ | RAII/确定性析构、零成本抽象、布局控制、C ABI 互操作 | 拒绝不安全默认、模板怪物、头文件/构建复杂度 |
| Python / TypeScript | 可读性、声明式 DSL 的直觉 | 拒绝动态类型、隐式转换、运行时依赖 |

### 4.14 标准库边界（`hina_std`，GPL-3.0-or-later）

- `core`：基础类型、`Option`/`Result`/`Error`、trait、`Never`、ops、边界/溢出辅助。
- `mem`：分配器接口、`Arena`、`Scratch`、`Shared`/`Weak`、`Cell`/`Mutex`、`MaybeUninit`（unsafe 接口）、布局。
- `collections`：`Vec[T]`、`String`、`Map`、`Set`、`Deque`、迭代器适配器；确定性默认哈希。
- `text`：UTF-8 字符串/视图、基本字素/规范化辅助。
- `io`/`fs`/`net`/`process`/`env`/`time`/`random`：全部经能力对象访问；异步与平台后端配合。
- `sync`/`task`：通道、原子、任务作用域、取消、执行器接口、定时器。
- `fmt`/`parse`/`json`（后置）：基础格式化与数据格式；核心保持小。
- `math`/`simd`：基础数学、向量类型与平台 intrinsic（安全封装）。
- `test`：`@test`、断言、属性测试、基准计时。
- **不在 std**：UI、控件、GPU、渲染、字体/文本整形、布局、`hina_i18n`、设计 token；这些属于 Hina-UI 或后续独立包。

## 5. 编译器、自举与工具链

### 5.1 编译管线

```text
源码 → 词法（无损 CST）→ 语法 → 模块/名称解析
→ 类型检查 + 所有权/借用 + 能力 + Send/Share + 线性资源
→ 类型化 HIR → comptime/宏展开 → 穷尽检查
→ MIR（SSA + 所有权/析构/借用信息）→ 优化
→ 代码生成：x86_64 / aarch64 / wasm32
→ 目标文件（ELF / Mach-O / PE-COFF / Wasm）→ 平台加载/链接/打包
```

- 无损 CST 同时服务 `hinafmt`、LSP、doc；错误恢复用于 IDE 体验。
- 诊断：错误码、源码跨度、解释、修复建议；内部编译器错误与用户错误严格区分。
- 增量编译：模块级依赖图、查询系统、缓存键含编译器版本/目标/comptime 结果。
- 语言规范、测试套件与编译器实现分离；规范是源头。

### 5.2 代码生成与目标

- 自研后端，不依赖 LLVM/Cranelift/GCC。
- 目标：`x86_64`（Linux、Windows、macOS）、`aarch64`（Linux、macOS、Windows、Android、iOS）、`armv7`（AArch32，仅 Android armeabi-v7a）、`wasm32`（Web）。
- `armv7` 后端在 H2 随 Android 深度兼容档交付：要求 ARMv7-A + NEON 可选基线、硬浮点 ABI、Android NDK 对应 ABI；核心/运行时/绑定需提供 `armeabi-v7a` 构建。
- 自带汇编器/对象文件写出；链接与加载：
  - 早期使用平台链接器/加载器（OS 工具）完成最终链接与签名；自研 `hinald` 链接器列为后续独立里程碑。
  - Web 直接写出 wasm 模块。
  - Hina 编译器**不**新增 JS/Java/DEX/Objective-C 源码生成后端。工具链提供构建/打包钩子，使构建期 Hina 程序（由 `hinac` 编译）可以运行 Hina-UI 的生成器并调用 OS SDK 打包工具；Web 加载器、Android 清单/Java 入口胶水、Apple bundle 元数据等由 Hina-UI 仓库里的 Hina 生成器产出。
  - 着色器输出（见 4.11）：SPIR-V、MSL、HLSL、GLSL ES、WGSL 源码/元数据由同一编译器按目标产出，不依赖 Hina-UI 另写着色器编译器。
- 调试信息：DWARF（原生）与 wasm 源映射；自研调试器 `hinadbg` 后置，早期用系统调试器消费 DWARF。
- ABI：稳定 C ABI、版本化 Hina 内部 ABI（热重载/插件）；`@repr(C)` 布局控制；`@export(c)` 导出。

### 5.3 自举阶段

| 阶段 | 内容 | 退出条件 |
|---|---|---|
| **Stage 0（引导）** | C++20 编写临时编译器，实现编译器源码所需 Hina 子集与最小 `std/core`；生成 x86_64 Linux 机器码，使用系统链接器 | 能编译 `compiler/` 的 Hina 源码并运行；不进入发布产物 |
| **Stage 1** | 用 Hina 重写编译器；由 Stage 0 编译；补齐语言特性 | 编译完整语言测试集；可编译 Hina-UI 所需的语言特性 |
| **Stage 2** | Stage 1 编译自身 | Stage 1 与 Stage 2 固定点一致；可复现构建校验通过 |
| **换血** | 内核与工具链全部用 Hina 重写；删除 Stage 0 | 产品路径无 C++/Rust；发布只含 Hina 源码 + 引导说明/种子 |

- 可信引导：固定点对比、可复现构建、多份独立构建种子、源码哈希清单，防范“信任的信任”问题。
- 最小汇编启动片段仅限平台 ABI 必需部分（`_start`、线程上下文切换等），用 Hina 内联汇编/`@naked` 表达。

### 5.4 工具链

- `hina` CLI：`new`、`build`、`run`、`dev`（增量 + 热重载开发服务）、`test`、`fmt`、`doc`、`pkg`、`inspect`、`bench`、`target`。
- `hinafmt`：唯一风格、无配置项；格式化前后 CST 语义等价。
- `hina-lsp`：补全、跳转、悬停、重命名、诊断、格式化、语义高亮；由 Hina 编写。
- `hina-doc`：从 `///` 与类型信息生成静态文档。
- 测试：`@test`、编译失败测试（所有权/借用/能力/Send-Share 负例）、属性测试、性能基准；均可 headless 运行。
- 热重载：`hina dev` 提供增量编译与可重载模块的编译器侧支持；具体 UI 热重载体验由 Hina-UI 检查器/工具实现。

### 5.5 宿主平台与种子分发

- **H1**：`hinac`、CLI、格式化器、LSP 原生运行于 x86_64 Linux（运行底线 glibc ≥ 2.17，CentOS 7 / Ubuntu 16.04 级；开发参考环境 Ubuntu 24.04+）。
- **H2**：新增 Windows 10 1809+ x64 与 macOS 11+（arm64 与 x86_64）原生**宿主工具链**；Android/iOS/Web 始终以 Linux/桌面交叉编译为目标。**目标产物**底线可更低（Windows 7 SP1 x64、macOS 10.15+ x86_64 / 11+ arm64、glibc 2.17+ Linux、Android 7.0+、iOS 12+），见 6.2。
- 交叉编译从 Linux 出发，覆盖全部目标（含 Android armv7）；H2 之后仍保留用于 CI 与发布。
- 宿主与目标不是同一件事：旧平台上的 Hina-UI 应用由新宿主交叉编译/打包，或在旧平台运行纯运行时产物；不要求旧平台运行 `hinac`（Linux 宿主最低 glibc 2.17 例外）。
- 种子：Stage 0（C++20，仅 x86_64 Linux）产出首个 Stage 1 种子；其他宿主/架构种子由可复现构建交叉产出，随发布提供并附 SHA-256 与构建清单。从源码自举需要前一版种子（或在 Linux 上回到 Stage 0）。

### 5.6 稳定化与治理

- 语言版本 0.x 不稳定；1.0 前允许破坏性变更但必须写迁移说明；1.0 后采用 edition/语言版本机制，旧 edition 永不破坏。
- RFC 流程、公开规范；稳定特性需有规范、实现、测试、文档。
- 贡献许可：GPL-3.0-or-later + DCO（入站=出站）；不要求 CLA。

## 6. 目标平台、宿主与平台底线

### 6.1 编译目标（Hina 程序可运行平台）

| 目标 | 架构 | 产物 | 备注 |
|---|---|---|---|
| Windows | x86_64（**目标** Windows 7 SP1 / 8.1 / 10 1809+ / 11；宿主工具链 H2 为 Windows 10 1809+ x64）；aarch64 后续 | PE/COFF 可执行文件与库 | 旧系统使用 Win7 兼容运行时/系统 API 子集；32 位 x86 不在 1.0 |
| macOS | **目标** x86_64 macOS 10.15+、arm64 macOS 11+；**宿主工具链 H2** macOS 11+（arm64 与 x86_64） | Mach-O 可执行文件与库；通用二进制在构建流程中合并 | 旧目标使用对应 deployment target 与可用 SDK 约束 |
| Linux | x86_64（**目标与 H1 宿主底线**均 glibc ≥ 2.17，CentOS 7 / Ubuntu 16.04 级；aarch64 后续） | ELF 可执行文件与库 | 避免高于 glibc 2.17 的符号依赖；旧系统动态库通过 FFI 探测 |
| Android | **arm64-v8a 与 armeabi-v7a（Android 7.0+ / API 24+）** | ELF `.so` + 平台入口/清单（由 Hina-UI 生成） | 交叉编译；需要 Android SDK/NDK 打包/签名；armv7 后端 H2 交付 |
| iOS | arm64（**iOS 12+**，Metal） | Mach-O 库/可执行 + bundle（由 Hina-UI 生成） | 交叉编译；需要支持 iOS 12 deployment target 的 Apple SDK/Xcode 签名/打包 |
| Web | wasm32（**Wasm 1.0 基线**，无 SIMD/线程强制要求） | `.wasm` + 生成的 JS 加载器（Hina-UI 提供） | 纯静态托管，单线程基线，无 COOP/COEP 要求 |

### 6.2 1.0 目标平台底线（深度兼容档，待最终确认）

| 平台 | 目标底线（应用可运行） | 宿主工具链底线（运行 `hinac`） |
|---|---|---|
| Windows | **Windows 7 SP1 / 8.1 / 10 1809+ / 11，x86_64** | Windows 10 1809+ x64（旧系统仅作为目标，由新宿主交叉编译） |
| macOS | **x86_64：macOS 10.15 Catalina+；arm64：macOS 11 Big Sur+** | macOS 11+（arm64 与 x86_64） |
| Linux | **glibc ≥ 2.17，x86_64**（CentOS 7 / Ubuntu 16.04 / Debian 8 级及以上）；aarch64 best-effort | glibc ≥ 2.17，x86_64 |
| Android | **Android 7.0+（API 24+），arm64-v8a + armeabi-v7a** | 不要求（Android 仅作为目标，宿主交叉编译） |
| iOS | **iOS 12+，arm64**（iPhone 5s / iPad Air 及之后；Metal） | 不要求（iOS 仅作为目标；需可用 Apple SDK/Xcode） |
| Web | **wasm32 单线程 + WebGL2 基线**；浏览器最低 **Chrome 57+、Edge 79+、Firefox 52+、Safari 15+**（桌面与移动端对应版本） | 不要求（浏览器仅作为目标） |

- **仍不在 1.0 的更早平台**：Windows XP/Vista、32 位 x86 Windows；macOS 10.14 及以下；glibc < 2.17 的发行版；Android 6.0 及以下、x86 Android、仅 GLES 2.0 的设备；iOS 11 及以下（含 32 位 iOS）；不支持 WebGL2 的浏览器（IE、旧 EdgeHTML、Safari 14 及以下、过旧 Chrome/Firefox）。这些需要额外图形后端（D3D9/GL2/GLES2/WebGL1/Canvas）或 32 位 x86 代码生成，作为独立 RFC，不在本档。
- 低于底线的平台/架构不承诺 1.0 支持；扩展由所有者按需求决定。
- Hina 语言本身的最低运行要求以目标平台系统 ABI 为准；UI 相关的 GPU/参考环境由 Hina-UI 设计文档规定。

## 7. 安全、许可与治理

### 7.1 许可证

- 仓库根 `LICENSE` 放 GPLv3 完整文本；源文件 SPDX 头或 `REUSE.toml`：`GPL-3.0-or-later`。
- 编译器、运行时、标准库、工具、示例、`bootstrap/` 全部为 GPL-3.0-or-later。
- 贡献：DCO sign-off，入站=出站；不要求 CLA。
- 不提供链接例外；应用分发者需自行确保 GPL 合规。
- 文档是否采用 CC BY-SA 4.0 可后续决定；在此之前与代码同为 GPL-3.0-or-later。

### 7.2 安全工程

- 语言安全由规范 + 编译器正反例测试 + 模糊测试保证；所有权、借用、能力、Send/Share、线性检查均有编译失败测试集。
- 所有解析器（Hina 源码、字体、数据格式等）按不可信输入设计：边界检查、资源上限、fuzz 目标。
- `unsafe` 审计清单与包级 `@strict`；FFI 层集中处理句柄校验、生命周期与错误转换。
- 供应链：可复现构建、锁文件、源码哈希、包签名（后置）、许可证扫描；自举固定点与多份种子校验。

## 8. 路线图与验收

日期长度不在本文档承诺；按阶段门禁推进。

### H0：语言规范与 Stage 0

- 交付：Hina 语言规范 0.1 草案（语法、类型、所有权、能力、并发、C ABI 导出、着色器子集边界、标准库接口）；C++20 Stage 0 编译器（`bootstrap/stage0`，仅 x86_64 Linux）；最小 `std/core`；`hinac` 驱动命令行；x86_64 Linux 代码生成与系统链接；最小编译器测试。
- 退出：Stage 0 能编译 Hina 源程序并运行；`compiler/` 的 Hina 源码可被 Stage 0 编译成可运行二进制；所有 `bootstrap/` 仅用于构建。

### H1：自举编译器与工具链基础

- 交付：Hina 编写的完整编译器（词法/语法/类型/所有权/借用/comptime/宏/能力/C ABI 导出、**着色器前端 + Hina Shader IR + SPIR-V 生成 + 反射元数据**）、Stage 1/Stage 2 固定点、`hinafmt`、基础 `hina-lsp`、`hina` CLI 的 `new/build/run/test`、包清单与锁文件；原生运行于 x86_64 Linux（glibc ≥ 2.17）；可复现种子构建脚本与交叉编译骨架。
- 退出：自编译固定点一致；语言测试集与负例全绿；**C ABI 动态库/wasm 导出示例可用**；**`@shader` 入口可编译为 SPIR-V 并通过反射/错误诊断测试**（Hina-UI U0 的前置）；无 Stage 0 依赖的构建校验通过；x86_64 Linux 宿主可由前一版种子或 Stage 0 从源码重建，种子 SHA-256 校验通过。

### H2：六目标与多宿主

- 交付：六个目标平台（按第 6.2 节深度兼容底线：Win7 SP1/8.1/10 1809+/11 x64；macOS 10.15+ x86_64 / 11+ arm64；glibc ≥ 2.17 x86_64；Android 7.0+ arm64-v8a **与 armeabi-v7a**；iOS 12+ arm64；Web wasm32）的代码生成、运行时、对象/Wasm 输出与跨平台 `std`；**Windows 10 1809+ x64 与 macOS 11+（arm64 与 x86_64）原生宿主工具链**（`hinac`/CLI/格式化器/LSP）；Linux x86_64 宿主运行底线 glibc ≥ 2.17；**armv7 后端（Android armeabi-v7a）**、Android 双 ABI 交叉编译与打包钩子；**着色器后端输出 MSL、HLSL（D3D12 SM5.1 / D3D11 SM4.0+）、GLSL 3.30（OpenGL 3.3 回退）、GLSL ES 3.00、WGSL 与跨后端着色器一致性测试**；正式发布 **Hina 0.1**；可复现种子发布（含 Windows x64、macOS arm64/x86_64、Linux x86_64）。
- 退出：同一组 Hina 测试程序在各目标最低底线环境与参考新环境编译并运行通过（Win7 SP1/8.1 交叉编译产物、Win10/11；macOS 10.15 Intel + 11+ arm64/x86_64；glibc 2.17 环境；Android API 24 arm64/armv7；iOS 12/15+ 模拟器或真机；最低版本浏览器）；Windows 10 1809+/11、macOS 11+ 双架构原生工具链可从发布种子重建并通过编译器测试子集；Linux 交叉编译矩阵全绿；着色器各后端输出测试通过；Hina-UI U1/U2 所需目标能力冻结。

### H3：语言 1.0

- 收集 Hina-UI 与外部用户反馈，补齐缺失特性与优化；稳定语言规范、edition 机制、LSP/调试器/文档完善；发布 Hina 1.0。
- 与 Hina-UI 1.0 并行推进；Hina-UI 按兼容范围依赖 Hina 稳定版本。

### 8.1 验收与测量

- **自举**：Stage 1/Stage 2 固定点一致；可复现构建哈希一致。
- **语言正确性**：语言测试集（正/负例）100% 通过；所有解析器 fuzz 无崩溃/越界。
- **C ABI**：导出库可被 C/C++ 调用，回调/句柄/错误码/线程契约符合规范；ABI 兼容性回归测试。
- **性能**：Phase H1/H2 采集编译速度、运行基准、二进制体积基线，再锁定预算；不预先承诺未测量数字。
- **安全**：能力越权/Send-Share 违例/悬垂借用/双重释放等负例全部编译失败；`@strict` 包禁止 `unsafe`。

## 9. 风险与缓解

| 风险 | 说明 | 缓解 |
|---|---|---|
| 范围极大 | 语言 + 自研编译器 + 六目标后端 + std，周期以年计 | H0-H3 阶段门禁；先 Linux x86_64 垂直切片；不锁日历；每阶段可运行产物 |
| 自举编译器正确性 | 引导期 bug 污染 Stage 1/2 | 固定点、正反例、fuzz、可复现构建、多构建种子；Stage 0 可审计且最终移除 |
| 语言设计过拟合/锁死 | 早期语法/语义在 Hina-UI 实际使用后暴露问题 | 先用真实 Hina-UI/系统程序 dogfooding；0.x 允许破坏；先最小完备核心，高级特性后置；RFC |
| 借用检查与易用性冲突 | 无生命周期标注的完整推断实现难度高 | 限定返回借用为单一来源规则；无法判定时要求自有值；提供清晰错误与迁移建议；测试集覆盖边界 |
| C ABI 导出复杂 | 回调、句柄、所有权、线程、动态库/Wasm 导出容易出错 | ABI 规范先行；句柄/错误码/线程契约固定；ABI 回归测试；由 Hina-UI 作为首个真实消费者 |
| 着色器多后端输出 | SPIR-V/MSL/GLSL ES/WGSL/HLSL 语义与反射必须一致，D3D12 需 DXBC | H1 先 SPIR-V + 反射；H2 补其余后端与跨后端一致性测试；D3D12 构建期调用 OS D3DCompiler 作为过渡；自研 DXBC/DXIL 后置 |
| 平台生成器边界 | Web/Android 粘合产物若由编译器直接发射会膨胀后端 | 编译器不发射 JS/DEX/Java；Hina-UI 以 Hina 写生成器、构建期运行，OS SDK 工具打包；边界写入规范 |
| Hina-UI 依赖倒逼语言 | UI 需求把编译器拖成专用工具 | 只通过 RFC 添加通用机制（宏/comptime/C ABI/能力/着色器子集）；UI 语义留在 Hina-UI |
| 宿主工具链与种子分发 | Windows/macOS 原生 `hinac` 与可信种子，需覆盖 macOS x86_64、旧系统目标与更多种子 | 宿主底线高于目标底线（Win7 只作为目标；macOS 宿主 11+ 双架构）；H1 只做 Linux；H2 补齐 Windows x64 / macOS 双架构；种子哈希与可复现构建 |
| 旧平台兼容成本 | 深度档新增 Win7 SP1/8.1 x64、macOS 10.15 Intel、glibc 2.17、Android 7 + armv7、iOS 12、Chrome 57/Firefox 52/Edge 79 等目标 | 新增 D3D11、OpenGL 3.3、armv7 后端与旧工具链/旧 SDK 测试环境（VM/容器/云真机）；基础着色器限制在公共能力集；Windows XP/Vista/32 位 x86、Android 6 及以下、iOS 11 及以下、无 WebGL2 浏览器不进 1.0，继续下探需 RFC |
| armv7 后端 | 32 位 Android 需要新的代码生成、运行时、线程切换与原子/浮点 ABI 适配 | H2 与 Android 深度目标一同交付；CI 用 API 24 armv7 模拟器/真机；核心库与绑定 AAR 同时提供 arm64-v8a/armeabi-v7a |
| GPL 与商业生态 | GPL 限制闭源采用，App Store 法律风险 | 所有者明确选择；文档提示；不提供链接例外；App Store 法律可行性由分发者评估 |
| 性能 vs 安全 | 边界/溢出/借用检查与性能冲突 | 检查证明与消除；显式 `unchecked` 仅受控；基准门禁；checked-release 默认 |
| 社区与贡献门槛 | 新语言学习成本高 | 优秀文档/诊断/格式化器/示例；GPL 是定位而非缺陷 |

## 10. 待确认项与留给构建者的空间

### 10.1 已由所有者确认的事项（2026-12-31 按默认确认）

以下默认口径已生效；后续如要变更，按 RFC/设计变更流程处理：

1. **许可证版本**：`GPL-3.0-or-later`（已确认）。
2. **自研边界**：已确认允许 OS FFI 薄绑定、Unicode/OpenType 等标准数据表、OFL 字体资产（归 Hina-UI）、Hina-UI 以 Hina 编写的平台生成器在构建期生成粘合产物并由 OS SDK 工具打包/签名。
3. **引导宿主与种子**：已确认 C++20 作为临时 Stage 0 宿主（仅 x86_64 Linux，GPL-3.0-or-later，最终移除），并发布可复现构建的预编译种子。
4. **平台底线**：已确认采用 6.2 的深度兼容档。测试设备/云真机方式按默认（不可用真机时允许云真机/CI 采集数据）；具体设备清单在 H0/H2 前登记。进一步下探到 Win XP/Vista/32 位 x86、Android 6 及以下/GLES2、iOS 11 及以下、无 WebGL2 浏览器等不在 1.0，需另行 RFC。
5. **C ABI 与着色器边界**：已确认 Hina 语言提供 `@export(c)`/C ABI 导出与原生 `@shader` 着色器子集（编译器负责编译到各 GPU 后端；Hina-UI 负责材质/管线/内建着色器库）。

### 10.2 本文档已决定、由构建者细化的事项

- 完整 EBNF、关键字全集、运算符优先级、模式匹配细节、属性列表。
- 类型推断、借用/所有权/线性/能力检查的形式化算法、HIR/MIR 定义、诊断码。
- `comptime`/宏的能力边界、卫生模型、包清单/锁文件格式。
- 代码生成、寄存器分配、优化 pass、对象格式、异常/回溯/线程切换实现。
- 具体性能预算数值（H1/H2 实测后锁定）。
- CI 服务、发布渠道与密钥管理。

### 10.3 待补的独立文档（Hina 仓库）

- `docs/specs/hina-language-0.1.md`：语言规范（语法、类型、所有权、能力、并发、C ABI、标准库接口）。
- `docs/specs/hina-abi.md`：C ABI 导出/导入、句柄、回调、线程与错误模型。
- `docs/specs/hina-shader-ir.md`：着色器子集语法、Hina Shader IR、反射元数据与各后端输出（SPIR-V/MSL/HLSL/GLSL ES/WGSL）。
- `docs/specs/hina-compiler.md`：编译器管线、HIR/MIR、后端与自举。
- `docs/specs/hina-std.md`：标准库接口。
- `docs/platform/floors.md`：记录确认后的平台底线（与 Hina-UI 一致）。
- `docs/process/rfc.md`、`CONTRIBUTING.md`、`LICENSE`、`REUSE.toml`。
