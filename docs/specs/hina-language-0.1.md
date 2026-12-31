# Hina Language Specification 0.1 (Draft)

**Version:** 0.1 (H0 draft)
**Date:** 2026-12-31
**Status:** Draft for H0; Stage0 v0.1 is the only conforming implementation target
**Normative source for the bootstrap compiler:** Appendix A — Stage0 v0.1 Subset

This document specifies version 0.1 of the Hina language: a draft for the H0
milestone. It refines the approved design document
(`docs/design/hina-language-design.md`, especially
sections 4.2–4.3) into concrete lexical rules, grammar, types, static
semantics, diagnostics, and the temporary Stage 0 compiler subset.

Version 0.1 is an H0 draft. It is not a stable language version. Whenever the
language is extended (notably in H0.2 and H1), this document, its version
number, and Appendix A MUST be updated together. Breaking changes are allowed
before 1.0; after 1.0, compatibility follows the edition rules to be specified
in a later revision.

## 1. Scope and Normative Language

This specification covers:

- lexical structure (comments, tokens, literals, newlines, spans);
- the concrete grammar of the v0.1 subset (EBNF);
- scalar types and values (`Int`, `Bool`, `Unit`) and arithmetic semantics;
- declarations, statements, expressions, and operator precedence;
- semantic rules for H0.1 Stage0 (names, types, mutability, calls, return
  paths, main entry point);
- diagnostics and compiler exit behavior;
- non-normative drafts for later milestones: ownership, capabilities and
  concurrency (H0.2+), C ABI and shaders (H1/H2), and the standard library
  interface (H0.2+);
- Appendix A, which fixes the exact Stage 0 v0.1 accepted subset, its
  deviations from the approved design, its fixture expectations, and its
  ABI/CLI contract.

The key words **MUST**, **MUST NOT**, **REQUIRED**, **SHOULD**, **SHOULD
NOT**, **MAY** and **OPTIONAL** are to be interpreted as described in
RFC 2119.

Normative hierarchy for H0.1:

1. Appendix A of this document is normative for the Stage 0 bootstrap compiler
   (`bootstrap/stage0`, `hinac0`), including the EBNF, types, entry-point
   requirement, parameter limit, explicit-return rule, error-message
   categories, and the Stage 0 deviations listed in Appendix A.1.
2. Sections 2–7 describe the 0.1 draft language. Where a rule is marked
   "Stage0 v0.1", it is normative for the bootstrap compiler. Forward-looking
   notes describe planned work and are not accepted syntax or semantics in
   0.1.
3. Sections 8–10 are explicit drafts for later milestones. They are
   informative for H0.1 and MUST NOT be used to require features in the
   Stage 0 compiler.
4. The approved design document supplies motivation and long-term direction;
   where concrete 0.1 syntax or semantics differ, this specification governs.

Conformance for H0.1 means: on `x86_64` Linux, the Stage0 compiler accepts
exactly the programs of Appendix A, produces the diagnostics of
Appendix A.6 for invalid programs, and generates programs with the ABI and
runtime behavior of Appendix A.5. An empty program or a program without the
required `main` is rejected according to Appendix A.4, not accepted as a
runnable program.

Source input for 0.1 is UTF-8 encoded text in a single `.hina` file. In the
Stage0 v0.1 subset, non-ASCII bytes are permitted only inside comments, and
identifiers are ASCII; Unicode XID identifiers remain the long-term target
(design §4.2) but are deferred beyond 0.1. There are no string literals,
character literals, preprocessor directives, or modules in 0.1.

## 2. Lexical Structure

### 2.1 Source Encoding and Whitespace

- Source files are UTF-8. A conforming Stage0 v0.1 compiler scans bytes; it
  accepts ASCII source outside comments and permits non-ASCII bytes only
  inside comments. Any other non-ASCII byte is a lexical error
  (`unexpected character`).
- The space (U+0020), horizontal tab (U+0009), and carriage return (U+000D)
  are whitespace and are skipped, except that a CRLF pair is treated as one
  line break.
- LF (`\n`) and CRLF (`\r\n`) each produce one `NEWLINE` token whose span
  covers the complete line-break sequence. Every physical line break emits a
  `NEWLINE` token; the parser skips repeated `NEWLINE` tokens where the
  grammar permits. A lone CR is skipped and does not produce a token.
- There are no whitespace tokens other than `NEWLINE`.

### 2.2 Comments

- `//` starts a line comment that extends to (but does not include) the line
  break. `///` is a documentation comment and is lexed exactly like `//`; it
  produces no tokens in v0.1. The line break itself still produces a
  `NEWLINE` token.
- `/* ... */` is a block comment. Block comments nest: each `/*` increments
  the nesting depth and each `*/` decrements it; the comment ends when depth
  reaches zero. An unterminated block comment at end of file is an error
  `unterminated block comment` whose diagnostic span points at the opening
  `/*`.
- Comments produce no tokens, including no `NEWLINE` tokens for line breaks
  inside a block comment. Line and column tracking still advances through
  the comment so following tokens have correct positions.
- A compiler MUST NOT crash or overflow on deeply nested block comments; a
  depth counter (with any implementation limit handled as a diagnostic) is
  required.

### 2.3 Identifiers, Keywords, and Type Names

- An identifier is ASCII `[A-Za-z_][A-Za-z0-9_]*`. The long-term language
  direction is Unicode XID identifiers; Stage0 v0.1 is ASCII-only.
- Keywords are reserved and cannot be used as identifiers. They are:

  `fn`, `let`, `var`, `if`, `else`, `while`, `return`, `true`, `false`.

- The type names `Int`, `Bool`, and `Unit` are not keywords: they lex as
  identifiers and are recognized contextually in type positions (Section 3).
  The temporary builtin name `__builtin_print_i64` is an ordinary identifier
  that is reserved by semantic analysis (Appendix A.4).
- Identifiers and keywords are case-sensitive.

### 2.4 Integer Literals

Integer literals are unsigned literal forms; negative values are formed with
the unary `-` operator.

- Decimal: one or more decimal digits, e.g. `0`, `42`, `1_000`.
- Hexadecimal: lowercase `0x` prefix followed by one or more hexadecimal
  digits (upper- or lowercase `a`–`f`), e.g. `0x2A`.
- Binary: lowercase `0b` prefix followed by one or more binary digits, e.g.
  `0b1010`.
- Octal: lowercase `0o` prefix followed by one or more octal digits, e.g.
  `0o17`.
- Underscores may separate digits (`1_000`), but MUST NOT appear next to a
  base prefix (`0x_1`) or consecutively (`1__0`), and MUST NOT be the first or
  last character of a literal's digit sequence. Violations are reported as
  `invalid digit separator` or `invalid integer literal`.
- The prefix MUST be followed by a digit before any separator. If no digit
  follows the prefix (for example `0x` followed by whitespace or `EOF`),
  report `expected digits after 0x`, `expected digits after 0b`, or
  `expected digits after 0o` as appropriate. An underscore immediately after
  a prefix (`0x_1`) is reported as `invalid digit separator` or
  `invalid integer literal`.
- A digit that is not valid for the literal's base, a trailing identifier
  character immediately after the literal (e.g. `123abc`), or other malformed
  integer text is `invalid integer literal`.
- The literal value MUST fit in 0 through `INT64_MAX` = 9223372036854775807
  (all bases). A literal above that range is `integer literal out of range`.
  `INT64_MIN` cannot be written directly as a positive literal; it can be
  produced by arithmetic such as `-9223372036854775807 - 1` (the resulting
  wrapping arithmetic is described in Section 4.3).

### 2.5 Boolean Literals

`true` and `false` are the two boolean literals and have type `Bool`.

### 2.6 Punctuation and Operators

Punctuation and operators are matched by longest match. The complete set in
0.1 is:

| Category | Tokens |
|---|---|
| two-character | `->`, `==`, `!=`, `<=`, `>=`, `&&`, `||` |
| single-character | `+`, `-`, `*`, `/`, `%`, `!`, `<`, `>`, `=`, `(`, `)`, `{`, `}`, `,`, `:` |

A lone `&` or `|` is not a token and produces `unexpected character '&'` or
`unexpected character '|'`. Semicolons are not part of Hina: `;` produces
`unexpected character ';'` and MUST NOT be accepted as a statement
terminator. There are no string, character, or numeric-suffix tokens in 0.1;
characters such as `"` or `'` produce `unexpected character`.

### 2.7 Tokens, Spans, and Line/Column Positions

- The token stream for a source file always ends with one `EOF` token.
- Every token has a span covering a half-open byte range `[start, end)` in the
  source buffer, a 1-based `line`, and a 1-based byte `column` (columns count
  bytes within the line, which for ASCII source equal characters).
- `NEWLINE` spans cover the CRLF or LF sequence; `EOF` is a zero-width span at
  the end of the source.
- The lexer reports lexical errors, skips the offending character or malformed
  literal, and continues scanning, so multiple lexical diagnostics may be
  produced before `EOF`.
- Token text for identifiers, literals, and keywords is the exact source
  slice; integer tokens also carry the parsed non-negative value.

## 3. Grammar

The complete v0.1 EBNF is:

```ebnf
program     = { fn_decl } EOF ;
fn_decl     = "fn" IDENT "(" [ param { "," param } [ "," ] ] ")" "->" type block ;
param       = IDENT ":" type ;
type        = "Int" | "Bool" | "Unit" ;
block       = "{" { NEWLINE } { stmt } "}" ;
stmt        = let_stmt | var_stmt | assign_stmt | if_stmt | while_stmt | return_stmt | expr_stmt ;
let_stmt    = "let" IDENT [ ":" type ] "=" expr NEWLINE ;
var_stmt    = "var" IDENT [ ":" type ] "=" expr NEWLINE ;
assign_stmt = IDENT "=" expr NEWLINE ;
if_stmt     = "if" expr block [ "else" block ] NEWLINE? ;
while_stmt  = "while" expr block NEWLINE? ;
return_stmt = "return" [ expr ] NEWLINE ;
expr_stmt   = expr NEWLINE ;
expr        = or_expr ;
or_expr     = and_expr { "||" and_expr } ;
and_expr    = eq_expr { "&&" eq_expr } ;
eq_expr     = rel_expr { ( "==" | "!=" ) rel_expr } ;
rel_expr    = add_expr { ( "<" | "<=" | ">" | ">=" ) add_expr } ;
add_expr    = mul_expr { ( "+" | "-" ) mul_expr } ;
mul_expr    = unary { ( "*" | "/" | "%" ) unary } ;
unary       = ( "-" | "!" ) unary | call_or_primary ;
call_or_primary = IDENT "(" [ expr { "," expr } [ "," ] ] ")" | primary ;
primary     = INT | "true" | "false" | IDENT | "(" expr ")" ;
```

### 3.1 EBNF Notation and Terminals

- `{ X }` means zero or more repetitions of `X`; `[ X ]` means optional `X`;
  `|` separates alternatives; quoted strings are literal tokens.
- Uppercase metanames are lexical terminals: `IDENT` (identifier token),
  `INT` (integer literal token), `NEWLINE` (line-break token), and `EOF`.
- Whitespace other than `NEWLINE` and all comments are discarded before
  parsing; `NEWLINE` is significant only as a statement terminator and as a
  separator that may be skipped in specific positions described below.

### 3.2 Parsing Conventions

- At top level, the parser skips any number of `NEWLINE` tokens before,
  between, and after `fn_decl` productions, and parses until `EOF`. Functions
  may therefore be separated by blank lines.
- In a block, newlines immediately after `{` and between statements are
  skipped. An empty block `{}` (possibly containing only newlines) is valid.
  A missing `}` before `EOF` is a syntax error.
- Statements are newline-separated. `let`/`var` statements require a
  terminating `NEWLINE`; omitting it produces `expected newline after
  statement` (Appendix A.3 records the equivalent closing-`}` acceptance
  used in the v0.1 fixture corpus).
- An expression MUST be written on one physical line. A `NEWLINE` token ends
  expression parsing; if an operator has no right operand, the diagnostic is
  `expected expression`. Call arguments and parameter lists likewise cannot
  span lines; a newline inside an unclosed argument list produces
  `expected expression` or `expected ')'`.
- `let` and `var` require an initializer expression (`= expr`). The optional
  type annotation follows `:` after the name.
- An assignment statement is recognized when the current token is `IDENT`
  and the following token is `=`. Only a simple variable name may be
  assigned; there are no compound assignments or destructuring assignments
  in v0.1.
- `if` and `while` take a condition expression followed by a block. The
  `else` branch, when present, MUST be a block `{ ... }`; `else if` is not
  accepted in v0.1. A trailing newline after a closed `if`/`while` block is
  optional.
- `return` is followed by an expression on the same line or is a bare
  `return` when the next token is `NEWLINE` (or, at the end of a block, `}`).
- Trailing commas are permitted in parameter lists and call argument lists.
- A `type` must be the identifier text `Int`, `Bool`, or `Unit`; any other
  token produces `expected type`.
- The parser stops at the first syntax error, emits one diagnostic whose
  message begins `expected` (or `expected type` / `expected newline after
  statement`), and fails compilation. It MUST make progress on every path and
  MUST NOT loop or crash on malformed input.
- Parser nesting is limited to 256 total expression/statement/block nesting
  levels (counting nested prefix unary, parentheses, calls, and blocks, and
  including `if`/`while` bodies). Exceeding the limit is a syntax error whose
  diagnostic begins `expected` and contains `nesting depth limit` (for example
  `expected expression (nesting depth limit exceeded)`); parsing stops with
  the first error and compilation exits 1 without crashing. Inputs within the
  limit follow the ordinary grammar.
- The v0.1 grammar does not include modules, imports, attributes, structs,
  enums, traits, generics, strings, arrays, indexing, method calls, closures,
  match, for, loop, break, continue, `defer`, `unsafe`, or `comptime`.

Operator precedence and associativity are defined by the ordered alternatives
above: `||` is lowest; then `&&`; then `==` and `!=`; then `<`, `<=`, `>`,
`>=`; then `+` and `-`; then `*`, `/`, `%`; then unary `-` and `!`
(right-associative); then calls and primary expressions. All binary operators
are left-associative.

## 4. Types and Values

### 4.1 Types

The Stage0 v0.1 subset has exactly three types:

| Type | Meaning | Stage0 v0.1 status |
|---|---|---|
| `Int` | Signed 64-bit integer; alias of `I64`, two's-complement representation | Normative |
| `Bool` | Boolean: `true` or `false` | Normative |
| `Unit` | The unit type, with a single value (written `()` in the long-term design, not as a literal in v0.1) | Normative |

The approved design's wider type system is future work and is not accepted in
0.1: fixed-width integers (`I8`/`I16`/`I32`/`I64`/`ISize`,
`U8`/`U16`/`U32`/`U64`/`USize`, default `Int = I64`, `Uint = U64`), floating
point (`F32`/`F64`), `String`/`StringView`, `Never`, `Option[T]`,
`Result[T, E]`, `struct`, `enum`, `trait`, generics, arrays, slices, and
tuples. Such names are not valid type names in Stage0 v0.1 (`expected type`
if used as annotations).

There are no implicit conversions: an `Int` is never implicitly a `Bool`,
and a `Bool` is never implicitly an `Int`. Equality (`==`, `!=`) is defined
for two operands of the same type, restricted to `Int` and `Bool` in Stage0.

### 4.2 Values and Representations

- An `Int` value is any signed 64-bit value representable in two's
  complement. Integer literals produce non-negative `Int` values in
  `0..INT64_MAX`; unary `-` produces the two's-complement negation.
- A `Bool` value is `true` or `false`. In generated x86_64 code booleans are
  carried in 64-bit registers and stack slots as `0` (false) or `1` (true),
  with comparison and logical operators producing normalized `0`/`1`.
- `Unit` has one value. It has no literal syntax in v0.1; it arises from
  calling a `Unit`-returning function (including `__builtin_print_i64`) and
  from a bare `return` in a `Unit` function.
- `let` and `var` initializers in Stage0 v0.1 MUST have type `Int` or `Bool`;
  a `Unit` initializer is rejected (Appendix A.4). A value of type `Unit`
  may be used as an expression statement and as the return value of a `Unit`
  function.
- No null value, exceptions, or hidden heap allocations exist in the v0.1
  runtime. There are no strings or reference types in Stage0 v0.1.

### 4.3 Integer Arithmetic (Stage0 v0.1)

Integer arithmetic is defined over 64-bit two's-complement values. Stage0
v0.1 deliberately deviates from the final language's default overflow trap
(design §4.5); this deviation MUST be recorded in the Appendix and applies
only to the bootstrap compiler:

- `+`, `-`, `*`, and unary `-` wrap modulo 2^64 (two's-complement wrapping).
  No overflow diagnostic is emitted at compile time or runtime.
- `/` performs signed division truncating toward zero. `%` produces the
  remainder with the sign of the dividend. For example, `-7 / 3 == -2` and
  `-7 % 3 == -1`.
- Division or remainder by zero traps at runtime via the hardware `idiv`
  instruction (SIGFPE on Linux). The same applies to `INT64_MIN / -1` (the
  quotient is not representable). These are runtime traps, not compile-time
  errors, and no diagnostic is required for literal divisors in Stage0.
- Relational operators `<`, `<=`, `>`, `>=` perform signed 64-bit
  comparisons and return `Bool`.
- The eventual language default is overflow trapping with explicit wrapping
  operations and `unchecked` blocks (design §4.5); H0.2 aligns Stage0 with
  that rule. Code after H0.2 MUST NOT rely on silent wrapping.

### 4.4 Boolean, Unit, and Short-Circuit Semantics

- `&&` and `||` require `Bool` operands and produce `Bool`. They MUST
  short-circuit: `false && rhs` does not evaluate `rhs`, and `true || rhs`
  does not evaluate `rhs`. The result is normalized to `0`/`1` in codegen.
- `!` requires a `Bool` operand and produces its logical negation.
- `==` and `!=` require both operands to have the same type, which in
  Stage0 v0.1 must be `Int` or `Bool`, and produce `Bool`.
- `Unit` values are not comparable with `==`/`!=` in Stage0 v0.1 (operands
  are not `Int`/`Bool` or differ in type; Appendix A.6 gives the diagnostic).
- Integer arithmetic operators (`+`, `-`, `*`, `/`, `%`) and unary `-`
  require `Int` operands and produce `Int`. No operator is overloaded in 0.1.
- No operator has side effects except through evaluation of a function call
  (`__builtin_print_i64`); evaluation order is defined in Section 4.5.

### 4.5 Evaluation Order

- Function call arguments are evaluated left to right before the call.
- Binary operands are evaluated left operand first, then right operand, except
  that short-circuit operators skip the right operand when the result is
  determined by the left operand.
- Unary operand is evaluated before applying the operator.
- There are no unspecified-order evaluation points in Stage0 v0.1. A
  conforming implementation produces deterministic program behavior for
  programs without traps.

## 5. Declarations, Statements and Expressions

### 5.1 Program Structure and Functions

- A v0.1 program is a single source file containing zero or more top-level
  function declarations (`fn_decl`). There are no modules, imports, `pub`,
  attributes, constants (`const`), globals, or nested functions in 0.1.
- Every function signature is fully annotated: each parameter has the form
  `name: type`, and the return type is mandatory after `->`, including
  `-> Unit`. No parameter or return types are inferred.
- Function names are in one program-wide namespace and MUST be unique. All
  functions are visible to all other functions regardless of declaration
  order; recursion and mutual recursion are allowed. There is no overloading.
- A function declares at most 6 parameters in Stage0 v0.1 (the limit of the
  System V AMD64 integer argument registers used by the bootstrap backend).
  A function with more than 6 parameters is rejected by semantic analysis
  with a message containing `has more than 6 parameters`.
- Parameter names within a function MUST be unique.
- The name `__builtin_print_i64` is reserved: user declarations of that name
  are rejected with a message containing `reserved builtin`.
- Every executable Stage0 v0.1 program MUST contain exactly the entry point
  `fn main() -> Int` with no parameters. A missing `main`, a `main` with
  parameters, or a `main` returning `Bool`/`Unit` is rejected with a message
  containing `program must define 'fn main() -> Int'`. `main` is checked like
  any other function for duplicate names and body semantics.
- The unit of compilation is one file; there is no separate link-time
  library or name mangling in Stage0.

### 5.2 Bindings, Initialization, and Assignment

- `let name [ : Type ] = expr` introduces an immutable binding initialized
  from `expr`.
- `var name [ : Type ] = expr` introduces a mutable binding initialized from
  `expr`.
- The initializer is mandatory. Without a type annotation the binding's type
  is inferred as the initializer's type; in Stage0 v0.1 the initializer type
  MUST be `Int` or `Bool` (not `Unit`). With an annotation, the initializer
  type MUST equal the annotation, otherwise the diagnostic is
  `cannot initialize '<name>' of type <T> with <U>`.
- A `let` binding cannot be assigned after initialization; an assignment to it
  is `cannot assign to immutable binding '<name>'`. Function parameters are
  read-only/immutable in Stage0 v0.1; assigning to a parameter reports the
  same `cannot assign to immutable binding '<name>'` diagnostic. A `var`
  binding can be assigned a value of the same type; assigning another type is
  `cannot assign value of type <U> to '<name>' of type <T>`.
- Assignment is a statement of the form `name = expr`; there are no compound
  assignments (`+=`, `-=`, etc.), no multiple assignment, and no assignment
  to function names.
- Each block `{ ... }` introduces a lexical scope. Parameters live in the
  function's outermost scope. A binding is visible from its declaration
  onward in its scope and nested blocks. A declaration in a nested block MAY
  shadow an outer name; two declarations in the same scope, duplicate
  parameter names, or duplicate local names in the same block produce
  `duplicate name '<name>'`. Using an undeclared identifier produces
  `undefined name '<name>'`.
- The initializer expression is checked before the new binding is in scope,
  so `let x = x` refers to an outer `x` or is an undefined name, not to the
  binding being declared.

### 5.3 Statements

The statement forms of the v0.1 subset are:

- `let` and `var` declarations (Section 5.2);
- assignment `name = expr`;
- `if expr block [ else block ]`: the condition MUST have type `Bool`
  (`condition must be Bool`); both branches are blocks; `else` is optional;
  `else if` is not accepted in v0.1 (it is planned for H0.2);
- `while expr block`: the condition MUST have type `Bool`
  (`condition must be Bool`); the body is a block; there is no `break`,
  `continue`, `for`, `loop`, or `match` in 0.1;
- `return` or `return expr`: returns from the enclosing function. The value
  type MUST match the declared return type; a bare `return` has type `Unit`.
  A mismatch produces `return type mismatch: expected <T>, got <U>`;
- expression statement `expr`: the expression MUST have type `Unit`
  (`expression statement must have type Unit`). In v0.1 this means a call to
  a `Unit`-returning function (such as `__builtin_print_i64`); a bare
  expression of type `Int` or `Bool` is not a valid statement.

Stage0 v0.1 does not support tail-expression returns. The approved design
eventually returns the last expression of a function body as its value, but
in 0.1 a non-`Unit` function MUST contain explicit `return` statements covering
all paths. A final expression in a non-`Unit` function is not implicitly
returned; it is an expression statement and follows the `Unit` requirement
above. Tail-expression returns are planned for H0.2.

A block has a return path only through explicit `return` statements:

- the block returns on all paths if any statement in it returns on all paths
  (statements after such a statement are unreachable and do not remove the
  guarantee; unreachable code is not a v0.1 diagnostic);
- a `return` statement always returns;
- an `if` statement returns on all paths only if it has an `else` block and
  both its `then` and `else` blocks return on all paths; an `if` without
  `else` does not return on all paths;
- a `while` statement does not return on all paths (even if its condition is
  `true` or its body returns);
- all other statements do not return on all paths.

A function whose declared return type is not `Unit` MUST return on all paths;
otherwise semantic analysis reports
`function '<name>' must return a value on all paths`. A `Unit` function may
fall off the end of its body, which implicitly returns the `Unit` value; it
may also use bare `return`. A `return expr` in a `Unit` function is a type
mismatch unless `expr` has type `Unit`.

### 5.4 Expressions and Operator Precedence

The expression forms are: integer literal, boolean literal, identifier,
parenthesized expression `( expr )`, unary `-` / `!`, binary operators, and a
call `callee(arg, ...)` where `callee` is an identifier (user function or the
Stage0 builtin) and zero or more arguments are expressions separated by
commas, with an optional trailing comma. There are no function values,
closures, lambdas, method-call syntax, field access, indexing, casts, or
block expressions in v0.1.

Precedence, from highest to lowest:

| Precedence | Operators | Associativity | Operand/result types |
|---|---|---|---|
| 1 (highest) | primary, parentheses, call `f(...)` | — | as defined |
| 2 | unary `-`, unary `!` | Right | `-`: `Int -> Int`; `!`: `Bool -> Bool` |
| 3 | `*`, `/`, `%` | Left | `Int`, `Int` -> `Int` |
| 4 | `+`, `-` | Left | `Int`, `Int` -> `Int` |
| 5 | `<`, `<=`, `>`, `>=` | Left | `Int`, `Int` -> `Bool` |
| 6 | `==`, `!=` | Left | same type (`Int` or `Bool`) -> `Bool` |
| 7 | `&&` | Left | `Bool`, `Bool` -> `Bool` (short-circuit) |
| 8 (lowest) | `||` | Left | `Bool`, `Bool` -> `Bool` (short-circuit) |

Unary operators bind tighter than all binary operators, so `-a * b` parses as
`(-a) * b` and `!a == b` parses as `(!a) == b`. Binary operators of the same
precedence associate to the left. Comparisons are non-chaining by type:
`1 < 2 < 3` parses as `(1 < 2) < 3` and fails type checking because the left
operand of `<` would be `Bool`.

### 5.5 Temporary Builtin `__builtin_print_i64`

Stage0 v0.1 provides exactly one temporary builtin:

```hina
__builtin_print_i64(x: Int) -> Unit
```

It prints `x` as a signed decimal integer followed by a newline to standard
output (in the code generator, via libc `printf` with format `%ld\n`), and
returns `Unit`. It is available to all functions without declaration. Calling
it with the wrong number of arguments or with a non-`Int` argument produces
the call diagnostics of Section 6.4; the argument is 1-based in the message,
e.g. `argument 1 of '__builtin_print_i64' expects Int, got Bool`. The name is
reserved against user declarations (Section 5.1). The builtin is a bootstrap
device only: it is removed in H1 and replaced by `hina_std`; specifications and
programs after H1 MUST NOT depend on it.

## 6. Semantic Rules (Stage0 v0.1)

### 6.1 Analysis Order and Well-formedness

Semantic analysis runs only after lexing and parsing succeed:

1. Collect top-level function signatures program-wide: reject duplicate
   function names, reject the reserved builtin name, reject functions with
   more than 6 parameters, reject duplicate parameter names, and register the
   builtin signature `(Int) -> Unit`.
2. Check that `fn main() -> Int` with zero parameters exists; otherwise
   report `program must define 'fn main() -> Int'` (this check applies to an
   empty program too).
3. Check each function body with a lexical scope stack and record the type of
   every expression and the resolved callee of every call.
4. Any semantic error fails compilation; no code generation or linking is
   performed.

A function can call functions declared later in the file because all
signatures are collected first. An unknown callee is `undefined function
'<name>'`; an unknown variable is `undefined name '<name>'`.

### 6.2 Names, Scopes, and Mutability

- Function names: one global namespace, unique, except `main` which is checked
  as a function name too; the builtin name is unavailable to user code.
- Each function has an outermost scope holding its parameters. Each block,
  including the function body block, pushes a new scope on entry and pops it
  on exit. Lookup searches from innermost to outermost scope.
- A declaration (`let`/`var`) adds its name to the current scope. Declaring a
  name already present in the same scope (including two parameters with the
  same name, or two locals in the same block) is `duplicate name '<name>'`.
  Shadowing a name from an outer scope inside a nested block is allowed.
- `let` bindings are immutable; assigning one is `cannot assign to immutable
  binding '<name>'`. `var` bindings are mutable.
- Assignment target lookup: an undeclared name is `undefined name '<name>'`;
  the right-hand side must have the same type as the binding, otherwise
  `cannot assign value of type <U> to '<name>' of type <T>`.

### 6.3 Type Rules

- Literals: integer literals have type `Int`; `true`/`false` have type `Bool`.
- Identifier expression: resolves through the scope stack; undeclared names
  are `undefined name '<name>'`.
- `let`/`var` initialization: an optional annotation is compared with the
  initializer type; mismatch is
  `cannot initialize '<name>' of type <T> with <U>`. Without an annotation,
  the inferred type is the initializer type; a `Unit` initializer is rejected
  with the same `cannot initialize` diagnostic category (or an equivalent
  `cannot initialize '<name>' of type <T> with Unit` wording that names the
  binding and types). In all cases the initializer type MUST be `Int` or
  `Bool`.
- `if`/`while` conditions MUST be `Bool`, else `condition must be Bool`.
- Unary `-` requires `Int`, else `unary '-' expects Int`; unary `!` requires
  `Bool`, else `unary '!' expects Bool`.
- Binary arithmetic `+ - * / %` require two `Int` operands and yield `Int`;
  violating operands produce `operator '<op>' expects Int operands`.
- Relational `< <= > >=` require two `Int` operands and yield `Bool`; else
  `operator '<op>' expects Int operands`.
- Equality `== !=` require both operands to have the same type and that type
  must be `Int` or `Bool`; otherwise
  `operator '<op>' expects operands of the same type`. The result is `Bool`.
- Logical `&& ||` require two `Bool` operands and yield `Bool`; else
  `operator '<op>' expects Bool operands`. They are short-circuiting at
  runtime.
- Parenthesized expressions have the type of the inner expression.
- After an error in an expression, the checker may assign a fallback type
  (for example `Unit` or `Int`) so that checking can continue and report
  further independent errors without crashing; the program still fails
  because at least one error was recorded.
- No implicit conversion exists between `Int` and `Bool`; any mixing is a
  type error in the category above.
- Type names in annotations are exactly `Int`, `Bool`, `Unit` (parser-level
  `expected type` otherwise).

### 6.4 Calls and Builtin Checks

- A call expression `callee(arg1, ..., argN)` resolves `callee` first in the
  user function table, then as `__builtin_print_i64`. If neither exists, the
  diagnostic is `undefined function '<callee>'`.
- The number of arguments MUST equal the callee's parameter count; else
  `function '<callee>' expects <N> arguments, got <M>` (N and M are decimal
  counts; for the builtin `N = 1`).
- Each argument is checked against its parameter type; a mismatch is
  `argument <i> of '<callee>' expects <T>, got <U>` where `i` is 1-based.
  Argument expressions are checked in order even if an earlier argument
  fails, to report independent errors.
- All arguments are evaluated in order before the call; the callee's declared
  return type is the call expression's type. A `Unit`-returning call is valid
  as an expression statement; a non-`Unit` call used as an expression
  statement is `expression statement must have type Unit`.
- User functions and the builtin can call or be called according to these
  rules; the builtin cannot be redeclared (`reserved builtin`).

### 6.5 Return-Path Analysis

Return-path analysis is performed per function as described in Section 5.3:

- `always_returns(block)` is true if any statement in the block's sequence is
  `always_returns`; the block does not need to end in `return`;
- `ReturnStmt` is always returning;
- an `IfStmt` is always returning only when it has an `else` block and both
  `then` and `else` blocks are always returning;
- a `WhileStmt` and every other non-`return` statement are not always
  returning;
- unreachable statements after an always-returning statement are not an error
  in v0.1; checking may continue over them.
- If the function's return type is not `Unit` and
  `always_returns(body)` is false, report
  `function '<name>' must return a value on all paths`.
- A `Unit` function requires no return; falling off its end returns `Unit`.
- Every `ReturnStmt` value is type-checked: no value means `Unit`; a value
  expression's type must equal the declared return type, else
  `return type mismatch: expected <T>, got <U>`.

### 6.6 Runtime Behavior

- `main` receives no arguments, returns an `Int`; the process exit status is
  the low 8 bits of that returned value (standard Linux/POSIX truncation).
- `__builtin_print_i64` writes the decimal value and `\n` to stdout; it uses
  libc `printf` from the system C library.
- Integer wrapping, signed division/remainder, short-circuit evaluation, and
  hardware traps follow Sections 4.3–4.5 and Appendix A.2.
- The compiler emits no runtime bounds/overflow/type checks in Stage0 v0.1;
  all validation is static except hardware division traps.

## 7. Diagnostics

### 7.1 Format

Every user-facing diagnostic for invalid Hina source MUST have the first line:

```text
<path>:<line>:<col>: error: <message>
```

where `<path>` is the input path as given to the compiler, and `<line>` and
`<col>` are 1-based positions of the offending token or span. The Stage0
renderer also prints the source line and a caret line pointing at the column:

```text
<path>:<line>:<col>: error: <message>
<source line text>
     ^
```

Regarding the caret line, the renderer prints `max(1, col) - 1` spaces
followed by `^` and a newline. If the span/line is out of range it MUST still
print the first line and MUST NOT crash. Diagnostics are written to stderr by
the CLI; successful `check` produces no stdout output.

### 7.2 Severity, Phases, and Compilation Failure

- Stage0 v0.1 emits only error diagnostics (no warnings).
- Lexing: after a lexical error the lexer records the diagnostic, skips the
  offending character or malformed literal, and continues; the token stream
  still ends in `EOF`.
- Parsing: syntax errors are reported with a message starting `expected`
  (including `expected type` and `expected newline after statement`); the
  parser stops after the first syntax error and fails compilation.
- Semantic analysis: records errors and continues where it can, but returns
  failure if any error exists. No code generation, assembly, or linking is
  attempted after any failed phase.
- A diagnostic message must explain the error unambiguously; the exact
  message templates of Section 7.3 and Appendix A.6 are normative for the
  v0.1 error categories. Diagnostic error codes are not assigned in 0.1 and
  may be added in H0.2.

### 7.3 Error Message Catalog (v0.1)

Exact templates and categories required for Stage0 v0.1:

| Category | Message template (contains) |
|---|---|
| Unexpected character | `unexpected character '<c>'` |
| Unterminated block comment | `unterminated block comment` |
| Missing digits after base prefix | `expected digits after 0x` (analogously `0b`, `0o`) |
| Bad digit separator | `invalid digit separator` |
| Malformed integer literal | `invalid integer literal` |
| Integer out of range | `integer literal out of range` |
| Syntax error | a message beginning with `expected` (for example `expected ')'`, `expected expression`, `expected type`, `expected newline after statement`) |
| Duplicate name | `duplicate name '<name>'` |
| Undefined variable | `undefined name '<name>'` |
| Undefined function | `undefined function '<name>'` |
| Too many parameters | message containing `has more than 6 parameters` |
| Reserved builtin declaration | message containing `reserved builtin` |
| Missing/wrong main | `program must define 'fn main() -> Int'` |
| Initialization type mismatch | `cannot initialize '<name>' of type <T> with <U>` |
| Immutable assignment | `cannot assign to immutable binding '<name>'` |
| Assignment type mismatch | `cannot assign value of type <U> to '<name>' of type <T>` |
| Expression statement not Unit | `expression statement must have type Unit` |
| Condition not Bool | `condition must be Bool` |
| Unary type error | `unary '-' expects Int` / `unary '!' expects Bool` |
| Integer operator type error | `operator '<op>' expects Int operands` |
| Equality type error | `operator '<op>' expects operands of the same type` |
| Logical operator type error | `operator '<op>' expects Bool operands` |
| Argument count mismatch | `function '<name>' expects <N> arguments, got <M>` |
| Argument type mismatch | `argument <i> of '<name>' expects <T>, got <U>` (1-based `i`) |
| Return type mismatch | `return type mismatch: expected <T>, got <U>` |
| Missing return path | `function '<name>' must return a value on all paths` |

CLI and system failures use exit code 2 and explanatory stderr messages; an
unreadable input file produces a message containing `cannot read`, and usage
errors produce a message containing `usage:` (Appendix A.7).

## 8. Ownership, Capabilities and Concurrency (Draft — H0.2+)

This section is an informative draft for post-H0.1 milestones and is NOT
implemented by Stage0 v0.1. Stage0 values are all small `Copy` scalars
(`Int`, `Bool`, `Unit`), so no ownership, borrowing, or resource rules affect
the v0.1 subset. The approved design (sections 4.5–4.8) sets the following
direction, whose concrete syntax and static rules will be specified in the
H0.2+ revision of this document:

- **Value semantics and ownership.** Values have value semantics; assignment
  and passing do not implicitly deep-copy. Small `@derive(Copy)` POD types
  copy; other values are read-borrowed by default, transferred with `take`,
  or mutably borrowed with `inout`. Parameter modes are
  `fn f(x: T)` (read borrow for non-`Copy`, by value for `Copy`),
  `fn f(inout x: T)` (exclusive mutable borrow, called `f(inout value)`),
  and `fn f(take x: T)` (ownership transfer, called `f(take value)`).
  Return values own their result; `Shared[T]` handles are copyable.
- **Borrowing without lifetime annotations.** Borrow lifetimes are inferred;
  borrowing does not escape. Returned borrows are limited to the
  single-borrow-source rule (`self` or a unique borrow parameter); otherwise
  callers return owned values or bind views to a single owner. No lifetime
  syntax is introduced. Closure captures follow the same rules: non-escaping
  closures may borrow (including `inout`); escaping closures take ownership or
  capture `Shared` handles.
- **Shared ownership and interior mutability.** `Shared[T]` uses reference
  counting with `Weak[T]` to break cycles; a unique reference allows exclusive
  access through `inout`. `Cell[T]`/`Mutex[T]` provide interior mutability.
  Cross-thread sharing automatically uses atomic counts when `Send + Share`
  holds; thread-local non-`Send` shared values use non-atomic counts.
- **Deterministic destruction and linear resources.** Types implementing
  `Drop` run destructors deterministically at scope exit, ownership transfer,
  or overwrite; there is no GC finalizer. Compiler-tracked `linear` /
  `must_consume` resources (GPU handles, files, transactions) must be
  explicitly consumed. `defer { ... }` runs in reverse order at scope exit.
  Safe code must initialize values; `MaybeUninit[T]` operations require
  `unsafe`. Index/slice bounds and integer overflow trap by default in safe
  code, with checks removed when proven safe and explicit `wrapping_add` /
  `unchecked` available in controlled contexts.
- **Null, errors, and resources.** There is no null; optionality uses
  `Option[T]`. There are no exceptions; recoverable errors use
  `Result[T, E]`, the `Error` trait, and `?` propagation. Resource lifetime is
  ownership + `Drop` + linear constraints; FFI failures become `Result`; safe
  wrappers document invariants at `unsafe` boundaries.
- **Structured concurrency and data-race freedom.** `scope { ... }` owns
  spawned tasks, which must complete or be cancelled before the scope ends;
  `Task[T]` is awaitable with cooperative cancellation. `async fn` compiles to
  a state machine; an executor/worker threads are runtime-provided. `Send`
  (ownership transferable across threads) and `Share` (safe shared read-only
  or synchronized reference) are auto traits. Threads communicate through
  channels, task results, or isolated ownership; ordinary `Shared[T]` crosses
  threads only when `Send + Share`; mutable sharing requires `Mutex`, atomics,
  or message passing. There is no global mutable state; module-level `var` is
  thread-local or an explicit synchronized object. wasm single-thread has no
  COOP/COEP requirement; multi-thread is an optional enhancement when
  cross-origin isolated.
- **Capabilities and `unsafe`.** There are no implicit ambient permissions.
  Core capabilities (file system, network, process, environment, clock,
  random, etc.) are explicit values passed from the host to the entry point
  (`pub fn main(caps: Caps)`) and passed explicitly to code that needs them.
  Libraries may define opaque capability values constructed only by the host
  or trusted runtime. Application manifests declare required capabilities;
  platform shells grant them; tests use fake capabilities. `unsafe` appears
  only in `unsafe { ... }`, `unsafe fn`, and `unsafe extern` and permits raw
  pointer dereference/arithmetic, FFI calls, inline assembly, uninitialized
  memory operations, `unchecked` bounds/overflow, and layout reinterpretation.
  Every safe wrapper must document invariants; `@strict` can forbid `unsafe`
  in a module or package.
- **Extension mechanisms referenced by these rules.** `trait`/extension
  methods dispatch statically by default with explicit `dyn Trait`;
  generics monomorphize; `comptime` evaluates restricted pure compile-time
  functions; hygiene macros are based on typed syntax trees; attributes are a
  finite compiler set (`@derive(...)`, `@test`, `@export(c)`, `@repr(C)`,
  `@shader(...)`). Exact syntax for all of these is deferred to H0.2+ and
  requires a specification version update.

## 9. C ABI and Shader Subset (Draft — H1/H2)

This section is an informative draft for H1/H2 and is NOT implemented by
Stage0 v0.1. Stage0 has no `extern` declarations, no attributes, no C ABI
export/import of user functions, and no shader support. It uses the System V
AMD64 calling convention only internally (Appendix A.5) and links via the
system `cc` with libc for the temporary print builtin.

### 9.1 C ABI Direction (H1/H2)

- Hina will provide `@export(c)` and `extern "C"` import/export with the C
  calling convention: scalars, `@repr(C)` structs by value or pointer, function
  pointers, callbacks with `userdata`, and opaque handles with
  create/retain/release operations.
- Exports may be compiled as static libraries, dynamic libraries, or Wasm
  export modules. Error codes and out-parameters carry failures; unwinding
  MUST NOT cross the C ABI (`panic` aborts or is caught at the boundary).
  Thread affinity and callback threads are part of the exported contract;
  compilers provide thread-local/error-slot primitives.
- C headers will be generated from exported ABI definitions by a toolchain or
  Hina-UI component. The detailed ABI, handle, callback, thread, and error
  model is to be specified in `docs/specs/hina-abi.md`; it is not part of the
  Stage0 v0.1 subset.
- Package metadata, reproducible builds, lock files, and SPDX declarations
  are planned as part of the H1 toolchain and do not alter the v0.1 grammar.

### 9.2 Shader Subset and Hina Shader IR Direction (H1/H2)

- The Hina compiler will include a restricted shader front-end selected with
  `@shader(stage: vertex|fragment|compute, entry: "main")`, with its own Hina
  Shader IR and target code generation. Hina-UI does not implement a separate
  shader compiler/transpiler.
- The shader subset will support scalars/vectors/matrices, textures and
  samplers, vertex/instance/fragment/workgroup built-ins, uniform/push-
  constant/storage resource bindings, restricted loops/branches/functions,
  attributes such as `@location`/`@builtin`, and GLES precision qualifiers.
  It excludes pointers, heap allocation, generics, dynamic dispatch,
  closures, exceptions, and I/O. Entry signatures, stage built-ins, resource
  limits, and reflectable bindings are validated at compile time; invalid
  shaders MUST fail compilation with a diagnostic rather than crash at
  runtime.
- Planned outputs: SPIR-V for Vulkan in H1 (with reflection metadata), and
  MSL, HLSL (SM5.1 for D3D12; SM4.0+ for D3D11), GLSL 3.30, GLSL ES 3.00,
  and WGSL in H2, with cross-backend consistency tests. D3D11/D3D12 may use
  OS D3DCompiler as a transitional path; a self-hosted DXBC/DXIL generator is
  post-1.0 optional.
- Exact shader syntax, IR, reflection schema, and backend rules will be
  specified in `docs/specs/hina-shader-ir.md`; none of it is available in
  Stage0 v0.1.

## 10. Standard Library Interface (Draft — H0.2+)

This section is an informative draft for post-H0.1 milestones and is NOT
implemented by Stage0 v0.1. The 0.1 Stage0 compiler has no standard library,
no module/import syntax, and no `std` package. Its only output primitive is
the temporary `__builtin_print_i64` builtin (Appendix A.1), implemented by
emitting a call to libc `printf` and linking with the system C library.

The approved direction (design §4.14) for H0.2+ is the `hina_std` library,
licensed `GPL-3.0-or-later`:

- modules: `core` (primitive types, `Option`/`Result`/`Error`, traits, `Never`,
  ops, bounds/overflow helpers), `mem` (allocator interfaces, `Arena`,
  `Scratch`, `Shared`/`Weak`, `Cell`/`Mutex`, `MaybeUninit` unsafe
  interfaces, layout), `collections` (`Vec[T]`, `String`, `Map`, `Set`,
  `Deque`, iterator adapters, deterministic default hashing), `text` (UTF-8
  strings/views, basic grapheme/normalization helpers), and capability-based
  `io`/`fs`/`net`/`process`/`env`/`time`/`random` modules;
- concurrency modules `sync`/`task` (channels, atomics, task scopes,
  cancellation, executor interfaces, timers);
- later `fmt`/`parse`/`json` data-format support, `math`/`simd`, and `test`
  (`@test`, assertions, property testing, benchmarks);
- not in `hina_std`: UI, controls, GPU, rendering, fonts/text shaping, layout,
  `hina_i18n`, and design tokens, which belong to Hina-UI or independent
  packages.
- The H0.2 milestone plans a minimal `std/core` print/allocation surface and
  will align the temporary builtin's removal path; the full interface will be
  specified in `docs/specs/hina-std.md`. No `use`/module syntax is accepted in
  the v0.1 subset until that specification and the language version are
  updated.

## Appendix A. Stage0 v0.1 Subset

Appendix A is the normative specification for the H0.1 bootstrap compiler
(`bootstrap/stage0`, `hinac0`) and for the fixture corpus under
`bootstrap/stage0/tests/fixtures`. Where the rest of this document describes
future direction, this appendix fixes exactly what Stage0 v0.1 accepts and
rejects. Any expansion of the accepted language (including H0.2 structs,
enums, tail expressions, overflow traps, and standard-library support, or H1
C ABI/shader support) MUST update this document's version and this appendix
in the same change.

### A.1 Status, Restrictions, and Deviations from the Approved Design

The Stage 0 compiler is a temporary C++20 bootstrap implementation for
`x86_64` Linux only; it is removed after self-hosting (H1). The accepted
subset is deliberately strict:

- single source file; top-level `fn` declarations only; no modules, imports,
  `use`, `pub`, `extern`, attributes, constants, globals, or nested functions;
- scalar types only: `Int` (`I64`), `Bool`, `Unit`; no fixed-width integer
  families, floats, `String`/`StringView`, structs, enums, traits, generics,
  arrays, slices, tuples, `Option`/`Result`, pointers, closures, or `Never`
  values in source;
- only the operators and statement forms of Appendix A.3; no `match`, `for`,
  `loop`, `defer`, `unsafe`, `comptime`, macros, `?` error propagation, or
  `async`;
- at most 6 parameters per function (System V AMD64 integer registers);
- expressions and call arguments MUST stay on one physical line;
- parser nesting is limited to 256 total expression/statement/block nesting
  levels; exceeding the limit is a syntax error containing `nesting depth
  limit` (never a crash);
- `else` is followed only by a `{ ... }` block; `else if` is deferred to
  H0.2;
- no tail-expression return: a non-`Unit` function MUST use explicit `return`
  on all paths (H0.2 adds tail expressions);
- ASCII identifiers and ASCII source outside comments (UTF-8 in comments);
- no semicolons; newlines separate statements;
- entry point MUST be exactly `fn main() -> Int` with zero parameters;
- no standard library; `__builtin_print_i64` is the only I/O primitive.

The following explicit semantic deviations from the approved design apply ONLY
to Stage0 v0.1 and MUST NOT be relied upon after H0.2/H1:

1. **Wrapping integer arithmetic.** `+`, `-`, `*`, and unary `-` on `Int`
   wrap as 64-bit two's-complement arithmetic. The final language defaults to
   trapping on overflow; H0.2 aligns Stage0 with that behavior.
2. **Hardware trap on division/remainder by zero.** `/` and `%` use `idivq`;
   a zero divisor (and the overflow case `INT64_MIN / -1`) triggers a hardware
   trap (SIGFPE) at runtime. There is no compile-time rejection of constant
   zero divisors or overflow in Stage0.
3. **Temporary builtin `__builtin_print_i64`.** The signature
   `__builtin_print_i64(x: Int) -> Unit` prints `x` in signed decimal followed
   by a newline via libc `printf("%ld\n", x)`. It is a bootstrap device; H1
   removes it in favor of `hina_std`. User code MUST NOT declare a function
   with this reserved name.
4. **No tail-expression returns.** Unlike the eventual design where the last
   expression of a function body is its value, Stage0 v0.1 requires explicit
   `return` statements on all paths of non-`Unit` functions (H0.2 adds tail
   expressions). A final expression in a block is an expression statement and
   must have type `Unit`.

### A.2 Types, Values, and Arithmetic

- Types: exactly `Int`, `Bool`, `Unit`. `Int` is signed 64-bit two's
  complement; `Bool` is `true`/`false`; `Unit` is the single unit value with
  no literal syntax in v0.1.
- A `type` annotation is the exact identifier text `Int`, `Bool`, or `Unit`;
  any other token is `expected type`.
- Literals: integer literal tokens are non-negative and MUST be in
  `0..9223372036854775807`; boolean literals are `true` and `false`. Negative
  integers are formed with unary `-`.
- `let`/`var` initializers MUST have type `Int` or `Bool`; inferred binding
  types are therefore `Int` or `Bool` only. `Unit` initializers are rejected
  with `cannot initialize '<name>' of type <T> with Unit` (with annotation) or
  the equivalent `cannot initialize` diagnostic naming the binding and types.
- No implicit conversions exist. Arithmetic requires `Int` operands and
  yields `Int`; relational comparisons require `Int` operands and yield
  `Bool`; equality requires both operands of the same type and that type must
  be `Int` or `Bool`; logical operators require `Bool` operands and yield
  `Bool` and short-circuit.
- Arithmetic semantics: wrapping `+ - *` and unary `-` modulo 2^64; signed
  division truncating toward zero; remainder has sign of dividend
  (`-7 / 3 == -2`, `-7 % 3 == -1`); zero divisor and `INT64_MIN / -1` trap
  via `idivq` at runtime; comparisons are signed 64-bit; booleans are
  represented as `0`/`1` in codegen and `!`, comparisons, and logical
  operators produce normalized `0`/`1`.
- Evaluation order: arguments left to right; binary left operand before right
  (except short-circuited `&&`/`||` right operand); unary operand before
  operator. No unspecified evaluation order.
- Runtime exit status: `main` returns an `Int`; the process exit status is
  the low 8 bits of `%rax` on return from `main` (POSIX truncation).

### A.3 Normative Grammar and Parsing Rules

The normative grammar is the v0.1 EBNF of Section 3, repeated here:

```ebnf
program     = { fn_decl } EOF ;
fn_decl     = "fn" IDENT "(" [ param { "," param } [ "," ] ] ")" "->" type block ;
param       = IDENT ":" type ;
type        = "Int" | "Bool" | "Unit" ;
block       = "{" { NEWLINE } { stmt } "}" ;
stmt        = let_stmt | var_stmt | assign_stmt | if_stmt | while_stmt | return_stmt | expr_stmt ;
let_stmt    = "let" IDENT [ ":" type ] "=" expr NEWLINE ;
var_stmt    = "var" IDENT [ ":" type ] "=" expr NEWLINE ;
assign_stmt = IDENT "=" expr NEWLINE ;
if_stmt     = "if" expr block [ "else" block ] NEWLINE? ;
while_stmt  = "while" expr block NEWLINE? ;
return_stmt = "return" [ expr ] NEWLINE ;
expr_stmt   = expr NEWLINE ;
expr        = or_expr ;
or_expr     = and_expr { "||" and_expr } ;
and_expr    = eq_expr { "&&" eq_expr } ;
eq_expr     = rel_expr { ( "==" | "!=" ) rel_expr } ;
rel_expr    = add_expr { ( "<" | "<=" | ">" | ">=" ) add_expr } ;
add_expr    = mul_expr { ( "+" | "-" ) mul_expr } ;
mul_expr    = unary { ( "*" | "/" | "%" ) unary } ;
unary       = ( "-" | "!" ) unary | call_or_primary ;
call_or_primary = IDENT "(" [ expr { "," expr } [ "," ] ] ")" | primary ;
primary     = INT | "true" | "false" | IDENT | "(" expr ")" ;
```

Lexical terminals used by the grammar:

- `IDENT`: ASCII identifier `[A-Za-z_][A-Za-z0-9_]*` excluding the keywords
  `fn`, `let`, `var`, `if`, `else`, `while`, `return`, `true`, `false`.
  `Int`, `Bool`, `Unit` and `__builtin_print_i64` are `IDENT` tokens handled
  by context/semantic rules.
- `INT`: integer literal (Section 2.4) with value in `0..INT64_MAX`.
- `NEWLINE`: a physical line break (`\n` or `\r\n`); each emits one token.
- `EOF`: end-of-file token, always the last token.

Required parsing rules:

1. Top-level: skip all `NEWLINE` tokens before, between, and after function
   declarations; parse `fn_decl` until `EOF`. An empty token stream parses as
   an empty program; semantic analysis then rejects it for missing `main`.
2. Blocks: after `{`, skip any newlines; skip newlines between statements; an
   empty block (possibly with only newlines) is valid; missing `}` before
   `EOF` is a syntax error.
3. Statement termination: each statement ends with `NEWLINE`, except that the
   closing `}` of a block may terminate the final statement in that block in
   place of the required `NEWLINE`. This explicitly accepts single-line forms
   such as `fn main() -> Int { return 0 }` (used by fixture
   `invalid/missing_return.hina`). A `let`/`var` statement lacking either
   `NEWLINE` or `}` produces `expected newline after statement`.
4. `let`/`var`: keyword, identifier, optional `: type`, `=`, expression,
   statement terminator. The initializer expression is required; a missing
   expression yields a message beginning `expected`.
5. Assignment: recognized when the current token is `IDENT` and the next token
   is `=`. The left side must be a simple identifier; assignment is not a
   general expression. `let`/`var` bindings are declared only by their
   keywords, never by `:` in an assignment.
6. `if`/`while`: condition expression followed by a block; after `if`'s block
   an optional `else` is followed by a block (`else if` is a syntax error
   beginning `expected`). A trailing newline after the block is optional.
7. `return`: if the next token is `NEWLINE` or `}` it is a bare return (no
   value); otherwise parse one expression on the same line and require the
   statement terminator. The declared return type determines validity
   (`return type mismatch` in semantic analysis).
8. Expression bounding: expressions and call arguments MUST NOT contain a
   `NEWLINE` token. A `NEWLINE` while parsing an expression terminates the
   current expression; if an operator or comma needs a right operand, report
   `expected expression` (or `expected ')'` in an unclosed call argument
   list). Parentheses and calls cannot span physical lines.
9. Trailing commas are accepted in parameter lists and call argument lists.
10. The `type` rule accepts only the identifier text `Int`, `Bool`, or `Unit`;
    otherwise report `expected type`.
11. `fn main`'s return type MUST be written explicitly (`-> Int`); v0.1 does
    not allow omitting the return type. The parser does not special-case
    `main`; semantic analysis enforces the exact `fn main() -> Int`
    signature with zero parameters.
12. On the first syntax error, emit a diagnostic whose message begins
    `expected` (including `expected type` / `expected newline after
    statement`), stop parsing, and fail the compile. The parser MUST consume
    or fail on every path and MUST NOT loop or crash on malformed input.
13. Nesting depth: expression and statement/block nesting is limited to 256
    total levels. Exceeding the limit reports a diagnostic beginning `expected`
    and containing `nesting depth limit` (e.g. `expected expression (nesting
    depth limit exceeded)`), stops parsing with the first error, and exits 1
    without crashing. Deeply nested parentheses, calls, prefix unary
    operators, and `if`/`while` blocks are all bounded by this limit.

### A.4 Declarations, Statements, Semantics, and Entry Point

**Functions and signatures.**

- Every top-level `fn` declares a function in a single program-wide namespace;
  names MUST be unique. All functions are visible program-wide regardless of
  declaration order; recursion and mutual recursion are allowed.
- Each parameter is `name: type`; at most 6 parameters per function. More than
  6 parameters reports a message containing `has more than 6 parameters`.
  Parameter names MUST be unique in a function (`duplicate name '<name>'`).
- Return types are mandatory and explicit (`-> Int`, `-> Bool`, or `-> Unit`).
- No user function may be named `__builtin_print_i64` (message contains
  `reserved builtin`).
- The program MUST define `fn main() -> Int` with no parameters; missing or
  differently typed/parameterized `main` reports
  `program must define 'fn main() -> Int'`. An empty program fails this check.
- No function overloading, no nested functions, no globals, no constants.

**Scopes and bindings.**

- Parameters live in the function's outermost scope. Each block introduces a
  new lexical scope (the function body is a block). Inner blocks may shadow
  names from outer scopes; two declarations in the same scope, duplicate
  parameters, or two locals with the same name in one block are
  `duplicate name '<name>'`. Using an undeclared variable reports
  `undefined name '<name>'`; using an undeclared function reports
  `undefined function '<name>'`.
- `let` bindings are immutable; assigning one reports
  `cannot assign to immutable binding '<name>'`. Function parameters are
  read-only/immutable in Stage0 v0.1 and assigning one reports the same
  `cannot assign to immutable binding '<name>'` message. `var` bindings are
  mutable.
  Assignment to an undeclared name is `undefined name '<name>'`; assigning a
  value of a different type reports
  `cannot assign value of type <U> to '<name>' of type <T>`.
- `let`/`var` require an initializer. With an annotation, type mismatch reports
  `cannot initialize '<name>' of type <T> with <U>`. Without annotation the
  inferred type is the initializer's type; initializers MUST be `Int` or
  `Bool` (not `Unit`; rejected with `cannot initialize '<name>' of type <T>
  with Unit` or an equivalent message containing the binding and types).
  The initializer is checked before the binding enters scope.
- There are no compound assignments, no multiple assignment, no destructuring,
  and no declaration without initialization.

**Statements.**

- Only the statement forms in the grammar are accepted: `let`, `var`,
  assignment, `if` (optional `else` block), `while`, `return` (bare or with a
  value), and expression statements. There is no `break`, `continue`, `for`,
  `loop`, `match`, `defer`, `unsafe`, or block expression.
- `if`/`while` conditions MUST have type `Bool`; otherwise report
  `condition must be Bool`.
- A non-`Unit` function MUST have explicit `return` statements on all paths.
  Return-path coverage is computed as follows: a block returns if any
  statement in it returns; a `return` statement returns; an `if` with an
  `else` returns only if both `then` and `else` blocks return; an `if`
  without `else` and a `while` (regardless of condition or body) do not
  return; all other statements do not return. Unreachable statements after a
  returning statement are allowed and are not an error. If the body does not
  return on all paths, report
  `function '<name>' must return a value on all paths`. A `Unit` function may
  omit `return` and falls off its end returning `Unit`.
- `return` values are checked against the declared return type; a bare
  `return` has type `Unit`. Mismatch reports
  `return type mismatch: expected <T>, got <U>`.
- An expression statement MUST have type `Unit`; otherwise report
  `expression statement must have type Unit`. Calls returning `Unit`
  (including `__builtin_print_i64`) are valid expression statements.
- There are no tail-expression returns in v0.1: a final expression in a
  non-`Unit` function is not implicitly returned. Tail expressions are H0.2.

**Expressions, calls, and types.**

- Expression forms: `INT`, `true`/`false`, identifier, `( expr )`, unary
  `-`/`!`, binary `|| && == != < <= > >= + - * / %`, and calls
  `IDENT ( [args with optional trailing comma] )`. No string/char literals,
  no method calls, field access, indexing, casts, closures, or function
  values.
- Precedence and associativity are those of Section 3 and Section 5.4:
  primary/call; unary `- !` (right); `* / %`; `+ -`; `< <= > >=`;
  `== !=`; `&&`; `||`, with binary operators left-associative.
- Call resolution and checking: user functions (and the builtin) are looked
  up by name; unknown callee reports `undefined function '<name>'`. Wrong
  argument count reports
  `function '<callee>' expects <N> arguments, got <M>`. Argument type
  mismatch reports
  `argument <i> of '<callee>' expects <T>, got <U>` with 1-based `i`
  (including for `__builtin_print_i64`). Arguments are evaluated left to
  right.
- Type errors: unary `-` requires `Int` (`unary '-' expects Int`), unary `!`
  requires `Bool` (`unary '!' expects Bool`); `+ - * / %` and relational
  `< <= > >=` require `Int` operands (`operator '<op>' expects Int operands`);
  `&& ||` require `Bool` operands (`operator '<op>' expects Bool operands`);
  `== !=` require both operands to have the same `Int` or `Bool` type
  (`operator '<op>' expects operands of the same type`).
- `__builtin_print_i64` has exact signature `(x: Int) -> Unit`; it prints the
  signed decimal value and a newline to stdout using libc `printf("%ld\n", x)`
  and returns `Unit`. It is reserved (`reserved builtin`) and removed in H1.
- Semantic analysis records errors and continues where safe, but any error
  fails compilation; no code generation or linking occurs after any error.

### A.5 Code Generation, ABI, and Build Contract

Stage0 targets `x86_64` Linux and emits GNU assembler (AT&T syntax) text:

- Calling convention: System V AMD64. Integer arguments in order are passed in
  `%rdi`, `%rsi`, `%rdx`, `%rcx`, `%r8`, `%r9` (at most 6 parameters);
  return value is in `%rax`; `Bool` values are `0`/`1` in 64-bit registers and
  stack slots; `Unit`/void results do not guarantee `%rax` contents.
- Symbols: user function `main` emits global symbol `main`; every other Hina
  function `<name>` emits local label `hina_fn_<name>` (no name mangling/
  overloads in v0.1). Functions have `.type` directives; output starts with
  `.text` and contains `.globl main` for `main`.
- Locals and temporaries: all locals/temporaries are allocated stack slots at
  negative offsets from `%rbp` (8 bytes each); v0.1 does no register
  allocation and does not reclaim slots at scope exit. Function prologue
  `pushq %rbp; movq %rsp, %rbp; subq $frame_size, %rsp` with `frame_size` a
  multiple of 16 sufficient for all slots; epilogue `leave; ret`; a `Unit`
  path that falls off the body gets a trailing `leave; ret`.
- Expressions produce their value in `%rax`; `+ - *` use `addq/subq/imulq`
  (64-bit wrapping); `/ %` use `cqto; idivq` (quotient in `%rax`, remainder in
  `%rdx`); comparisons use `cmpq` with signed `setl/setle/setg/setge/sete/
  setne` and normalize to 0/1; `&&`/`||` MUST short-circuit with labels and
  normalize to 0/1; unary `-` uses `negq`; `!` uses `testq` + `sete` normalized
  to 0/1.
- Calls: evaluate arguments left to right, spill to stack/temporary slots,
  move into the ABI registers, and ensure `%rsp` is 16-byte aligned at the
  `call` instruction. User calls use `call hina_fn_<name>`. The builtin emits
  a call to `printf@PLT` with format `.LC_fmt_i64` `.string "%ld\n"` in
  `.rodata`, loading its argument into `%rsi`, `lea` format into `%rdi`, and
  zeroing `%eax` before the call. Calls are PIC-compatible: RIP-relative
  addressing for data/labels and `@PLT` for external calls.
- Assembly is assembled and linked by the system C compiler:
  `cc -x assembler <file.s> -o <out>` (with safe shell quoting of paths).
  No standalone ELF writer is implemented in Stage0. Generated assembly MUST
  be accepted by the system `cc` and MUST NOT crash the compiler. No runtime
  checks are emitted; wrapping arithmetic and `idivq` traps behave as
  specified in A.1/A.2.
- Failure hygiene: on any compile failure, no output executable is created
  or overwritten, `--emit-asm` is not written, and temporary `.s` files are
  removed. On link failure, any partial output is removed and the command
  returns exit code 2. Successful builds remove the temporary `.s` unless it
  was requested with `--emit-asm`.

### A.6 Diagnostics, Error Categories, and Fixture Expectations

Diagnostics follow Section 7.1 exactly: first line
`<path>:<line>:<col>: error: <message>`, with source line and caret line
optional but rendered by Stage0's `DiagBag::render` as specified. Positions are
1-based; columns count bytes; lexical errors continue scanning; the parser
stops at the first syntax error; semantic analysis reports errors and fails
compilation.

Stage0 CLI contract relevant to diagnostics and files:

- `hinac0 --version` prints exactly `hinac0 0.1.0-stage0\n` and exits 0;
  `--help` prints usage to stdout and exits 0.
- `hinac0 check <file.hina>` exits 0 with no stdout output on success; on user
  errors writes rendered diagnostics to stderr and exits 1; an unreadable file
  writes a message containing `cannot read` to stderr and exits 2.
- `hinac0 build <file.hina> -o <out> [--emit-asm <path>]` compiles and links;
  user errors exit 1 and do not create/overwrite `<out>` or `<path>`; IO/link/
  system failures and usage errors exit 2; usage errors emit `usage:` to
  stderr. Successful builds may emit assembly to `--emit-asm` and must clean
  temporary files.
- The compiler MUST NOT crash (no uncaught exception, signal, or assertion
  failure) on malformed, empty, or comment-only input, unterminated comments,
  deep comment nesting, missing braces, duplicate declarations, invalid
  characters, or files with ordinary ASCII/UTF-8 content. Empty/comment-only
  input parses to an empty program and is rejected for missing `main` (exit 1).

Required fixture corpus (`bootstrap/stage0/tests/fixtures`):

| Fixture | Expected result |
|---|---|
| `valid/return_42.hina` | Compiles; executable exits 42. |
| `valid/arith.hina` | Compiles; executable exits 0 and prints `55\n` on stdout. |
| `valid/unary.hina` | Compiles; executable exits 0 (checks `-7 / 3 == -2`, `-7 % 3 == -1`, `!(a < -10)`). |
| `valid/precedence.hina` | Compiles; executable exits 0 (`calc(4) == 12`, since `2 + 3*4 - 8/2 + 17%5 = 2 + 12 - 4 + 2 = 12`). |
| `valid/nested_calls.hina` | Compiles; executable exits 0 (`mix(1..6) = 91`, `add(3, 91) = 94`, compares `x == 3 + 91`; exercises 6 arguments and nested calls). |
| `valid/bool_eq.hina` | Compiles; executable exits 0. |
| `invalid/immutable_assign.hina` | Fails semantic analysis at line 3 with message containing `cannot assign to immutable binding 'x'`. |
| `invalid/type_mismatch.hina` | Fails semantic analysis with `cannot initialize 'x' of type Int with Bool` (line 1 also permitted; tests match message and file name). |
| `invalid/missing_return.hina` | Fails semantic analysis with `function 'f' must return a value on all paths`. |
| `invalid/unknown_call.hina` | Fails semantic analysis with `undefined function 'missing'`. |
| `invalid/builtin_misuse.hina` | Fails semantic analysis with `argument 1 of '__builtin_print_i64' expects Int, got Bool`. |
| `invalid/syntax.hina` | Fails parsing with a diagnostic message beginning `expected` and a valid `<path>:<line>:<col>: error:` location; no crash. |

The fixtures intentionally contain no SPDX header in H0.1 so line-number
assertions remain stable; `REUSE.toml` will cover them later. Fixtures contain
no semicolons (Hina statements are newline-separated), and `valid/precedence.hina`
contains `calc(4) == 12`.

### A.7 Planned Extensions (Version Bump Required)

The H0.2 milestone is planned to extend the Stage0 subset with structs, enums,
`match`, arrays/slices, methods, generics, `Result`/`?` error propagation,
reference modes, tail-expression returns, overflow-trap alignment, and a
minimal `std/core` print/allocation surface; H0.2 also begins compiling the
`compiler/` Hina sources. H1 adds the self-hosted compiler, C ABI exports, and
shader front-end/SPIR-V. None of those extensions is accepted in version 0.1:
implementing them MUST update this specification's version number and
Appendix A (including its grammar, semantic rules, error categories, and
fixture expectations) in the same change. The Stage0 C++20 compiler in
`bootstrap/stage0` is temporary bootstrap infrastructure only and is removed
after H1 self-hosting.
