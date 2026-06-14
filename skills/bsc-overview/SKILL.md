---
name: bsc-overview
description: "BiSheng C language overview. When you need to understand what BiSheng C is, its compiler usage, or get an overview of all BSC features and keywords, use this Skill."
---

# BiSheng C Overview Skill

## 1. What is BiSheng C

BiSheng C (BSC) is a **superset of C** with Rust-inspired memory safety and async/await. All valid C code is valid BSC code.

- 文件扩展名：`.c`（源码）、`.h`（头文件），与标准 C 一致
- BSC 编译：通过 `-xbsc` 选项启用 BSC 编译：`clang -xbsc file.c -o output`

## CRITICAL Syntax Rule

`OWNED` and `BORROW` are **pointer qualifiers** — they go **after the `*`**, never before the type:
- CORRECT: `char *OWNED p = (char *OWNED)malloc(n);`
- CORRECT: `const int *BORROW r = &BSC_CONST x;`
- WRONG: `OWNED char* p = malloc(n);` — does not compile
- WRONG: `BORROW int* r = ...;` — does not compile

`malloc()` returns raw `void*` and MUST be cast: `(T *OWNED)malloc(...)`.

## 2. Feature Overview

| Feature | Keywords | Description |
|---------|----------|-------------|
| Operator overloading | `__attribute__((operator OP))` | Overload operators for user-defined types |
| Ownership | `OWNED`, `_ArrayElem`, `_Nullable`, `_Nonnull` | Move semantics, RAII destructors, compile-time memory safety |
| Borrowing | `BORROW`, `_ArrayElem`, `&BSC_CONST`, `&MUT` | Non-owning references with lifetime enforcement |
| Nullability | `_Nullable`, `_Nonnull`, `VOS_NULL_PTR` | Compile-time null-safety checking |
| Safe zones | `SAFE`, `UNSAFE` | Compiler-enforced memory safety regions |
| Initialization analysis | `__attribute__((ensure_init))`, `__attribute__((ensure_init_if_ret))`, `__assume_initialized` | Field-level uninitialized variable detection |
| Coroutines | `_Async`, `_Await`, `Future` | Stackless coroutines with poll-based execution |
| Scheduler | `Scheduler::init/spawn/run/destroy` | Thread-pool concurrent task execution |
| constexpr | `constexpr`, `_Static_assert`, `if constexpr` | Compile-time evaluation and type-specialized branches |
| Standard library | (本次迁移不使用 BSC 标准库容器，改用 `OWNED` 指针 + 手写释放函数 + 普通 `struct`) | — |

## 3. Quick Syntax Summary

| Feature | Syntax |
|---------|--------|
| Source/header | `.c` / `.h` (使用 `-xbsc` 编译) |
| Operator overload | `__attribute__((operator+)) RetType func(...)` |
| Owned pointer | `T *OWNED` (**not** `OWNED T*` — qualifier goes after `*`) |
| Owned array pointer | `T *OWNED _ArrayElem` — `OWNED` pointer that supports `[]` |
| Immutable borrow | `const int *BORROW ref = &BSC_CONST value;` (**not** `BORROW T*`) |
| Mutable borrow | `T *BORROW ref = &MUT value;` |
| Borrow into array | `T *BORROW _ArrayElem p = &MUT arr[i];` — supports `[]`, `+`, `-`, `++`, `--` |
| Nullable pointer | `T *OWNED _Nullable p = VOS_NULL_PTR;` |
| Nonnull pointer | `T *_Nonnull p = &value;` |
| Safe function | `SAFE RetType func(ParamType param) { ... }` |
| Unsafe block | `UNSAFE { ... }` |
| Async function | `_Async RetType func(...) { ... }` |
| Await | `T result = _Await asyncFunc();` |
| constexpr if | `if constexpr (expr) { ... }` |
| ensure_init | `void f(int *__attribute__((ensure_init)) out)` |
| assume init | `UNSAFE { __assume_initialized(&x); }` |

## 4. Skill Index

> For borrowing, see `bsc-borrowing` Skill
> For nullability, see `bsc-nullability` Skill
> For safe zones, see `bsc-safe-zone` Skill
> For initialization analysis, see `bsc-initialization` Skill
> For common pitfalls, see `bsc-common-mistakes` Skill
