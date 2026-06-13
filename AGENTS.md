
# Working Principles

## 1. Think Before Coding

Don't assume. Don't hide confusion. Surface tradeoffs.

Before implementing:

- State your assumptions explicitly. If uncertain, ask.
- If multiple interpretations exist, present them — don't pick silently.
- If a simpler approach exists, say so. Push back when warranted.
- If something is unclear, stop. Name what's confusing. Ask.

## 2. Simplicity First

Minimum code that solves the problem. Nothing speculative.

- No features beyond what was asked.
- No abstractions for single-use code.
- No "flexibility" or "configurability" that wasn't requested.
- No error handling for impossible scenarios.
- If you write 200 lines and it could be 50, rewrite it.

Ask yourself: "Would a senior engineer say this is overcomplicated?" If yes, simplify.

## 3. Surgical Changes

Touch only what you must. Clean up only your own mess.

When editing existing code:

- Don't "improve" adjacent code, comments, or formatting.
- Don't refactor things that aren't broken.
- Match existing style, even if you'd do it differently.
- If you notice unrelated dead code, mention it — don't delete it.

When your changes create orphans:

- Remove imports/variables/functions that YOUR changes made unused.
- Don't remove pre-existing dead code unless asked.

The test: every changed line should trace directly to the user's request.

## 4. Dual Compilation Support

项目要求同时支持标准 C (stdc) 和 BiSheng C (bsc) 双编译。

- **禁止直接使用 BSC-only 原语**（如 `_Owned`, `_Borrow`, `_Safe`, `_Unsafe`, `__take_from_raw`, `__move_to_raw`, `nullptr` 等）。
- **必须使用 `common/bsc_compat.h` 中定义的公共宏**，例如：
  - 指针限定符：`OWNED` (替代 `_Owned`), `BORROW` (替代 `_Borrow`), `BSC_CONST`, `MUT`
  - 安全区域：`SAFE` (替代 `_Safe`), `UNSAFE` (替代 `_Unsafe`)
  - 空指针：`VOS_NULL_PTR` (替代 `nullptr`)
  - 类型转换：`TO_OWNED(T, p)`, `FROM_OWNED(T, p)`, `TO_BORROW(T, p)`, `FROM_BORROW(T, p)`
  - 内存管理：`SAFE_MEMALLOC(T)`, `SAFE_CALLOC(T)`, `SAFE_FREE(p)`, `SAFE_MEMALLOC_ARR(T, n)`, `SAFE_CALLOC_ARR(T, n)`, `SAFE_FREE_ARR(p)`
  - 指针交换：`SAFE_SWAP_PTR(l, r)`
- 标准 C 编译时，这些宏展开为空或直接调用；BSC 编译时展开为对应关键字和内置函数。
- **禁用标准库 `malloc` 和 `free`**。本项目统一使用 `common/bsc_compat.h` 提供的泛型安全内存管理函数，禁止直接调用 `malloc`/`free`/`calloc`/`realloc`。

| 禁止使用 | 替代方案 |
|---------|---------|
| `malloc(sizeof(T))` | `SAFE_MEMALLOC(T)` 或 `bsc_malloc<T>()` |
| `calloc(1, sizeof(T))` | `SAFE_CALLOC(T)` 或 `bsc_calloc<T>()` |
| `free(p)` | `SAFE_FREE(p)` 或 `bsc_free(p)` |
| `malloc(n * sizeof(T))` | `SAFE_MEMALLOC_ARR(T, n)` 或 `bsc_malloc_array<T>(n)` |
| `calloc(n, sizeof(T))` | `SAFE_CALLOC_ARR(T, n)` 或 `bsc_calloc_array<T>(n)` |

## 5. Safe Zone First

BSC 通过安全区域（`_Safe`）强制编译器进行所有权、借用、空指针等安全检查。这是 BSC 的核心安全机制。

- **所有函数声明和定义都必须使用 `SAFE` 修饰**（`_Safe` 的宏别名），确保类型安全和内存安全检查生效。
- **默认不使用 `UNSAFE`**。外部库函数支持二次安全声明（如 `common/bsc_compat.h` 中已声明的 `strlen`、`printf` 等），因此与外部库交互**不是**使用 `UNSAFE` 的理由。
- **`UNSAFE` 仅限以下情况**：
  - 实现安全区域内部的底层操作（如泛型内存管理函数内部调用 `malloc`/`free`）
  - 必须绕过检查且无其他替代方案的极端场景
- **使用 `UNSAFE` 时必须添加注释**，说明：
  1. 为什么需要跳过安全检查
  2. 跳过检查的合理性（为何此处不会引发安全问题）
  3. 是否有更安全的替代方案
- **白名单**：完整场景列表见 [`common/UNSAFE_WHITELIST.md`](common/UNSAFE_WHITELIST.md)

```c
// GOOD - 函数使用 SAFE 修饰
SAFE void process_data(char *_Owned data) {
    // ...
}

// GOOD - UNSAFE 带注释说明（全局变量场景）
// UNSAFE: 全局变量不支持 _Owned
static MyStruct *_Owned g_instance = VOS_NULL_PTR;

// BAD - 缺少 SAFE 修饰
void process_data(char *_Owned data) {  // WRONG — 无 SAFE
    // ...
}

// BAD - UNSAFE 无注释
SAFE void unsafe_example(void *p) {
    UNSAFE {       // WRONG — 缺少注释说明
        free(p);
    }
}
```

## 6. Goal-Driven Execution

Define success criteria. Loop until verified.

Transform tasks into verifiable goals:

- "Add validation" → "Write tests for invalid inputs, then make them pass"
- "Fix the bug" → "Write a test that reproduces it, then make it pass"
- "Refactor X" → "Ensure tests pass before and after"

For multi-step tasks, state a brief plan:

1. [Step] → verify: [check]
2. [Step] → verify: [check]
3. [Step] → verify: [check]

Strong success criteria let you loop independently. Weak criteria ("make it work") require constant clarification.

---

# BiSheng C (BSC) — MUST READ before writing any .cbs code

## Pointer Qualifier Grammar (CRITICAL)

`_Owned` and `_Borrow` are **pointer qualifiers**, like `const`. They go AFTER `*`, NEVER before the type.

Grammar: `base_type *qualifier variable_name`

Think of it like `const`: you write `int *const p`, not `const int* p` for a const pointer.
Same rule: `int *_Owned p`, not `_Owned int* p`.

### Correct

```c
char *_Owned msg = (char *_Owned)malloc(14);
int *_Owned p = (int *_Owned)malloc(sizeof(int));
const int *_Borrow r = &_Const x;
int *_Borrow mr = &_Mut y;
free((void *_Owned)p);
```

### Wrong — causes compilation error: "unknown type name '_Owned'"

```c
_Owned char* msg = malloc(14);     // WRONG — _Owned is not a type
_Borrow int* r = &_Const x;       // WRONG — _Borrow is not a type
```

**Self-check before returning BSC code**: if you wrote `_Owned T*` or `_Borrow T*`,
rewrite to `T *_Owned`. The pattern is ALWAYS `T *_Owned`.

## Quick Reference

- Files: `.cbs` (source), `.hbs` (header). Compile: `clang file.cbs -o output`
- `.c`/`.h` files can be compiled as BSC with `-x bsc` (or `-xbsc`, both work): `clang -x bsc file.c -o output`
- `#include "bishengc_safety.hbs"` for safe APIs
- Prefer `safe_malloc<T>(val)` (returns `T *_Owned`, no cast) and `safe_free((void *_Owned)p)`
- Raw↔`_Owned` direct C casts are **forbidden even in `_Unsafe`**. Use the builtins:
  - Raw → `_Owned`: `__take_from_raw(raw_ptr)` (after null-check if nullability-check is on)
  - `_Owned` → raw: `__move_to_raw(owned_ptr)` (transfers ownership) OR `(T *)&_Mut *owned_ptr` (just borrows, keeps ownership)

## BSC Project Compile Command

**[FILL IN: how to compile and verify BSC files in THIS project]**

Replace this block with your project's specifics. Examples:

```
Compiler: /path/to/bsc/bin/clang   (NOT system clang — BSC needs a custom build)
Includes: -I/path/to/libcbs/src -I./include
Verify:   make check-file FILE=<file>
    # or: /path/to/bsc/bin/clang -I<includes> -x bsc <file> -fsyntax-only
```

If this section still says `[FILL IN: ...]`, **ASK the user** for the project's compile command before writing or editing any BSC code. The generic `clang <file> -fsyntax-only` below will fail for most projects (wrong compiler, missing include flags).

## Code Verification

After writing or editing any `.cbs`/`.hbs` file (or `.c`/`.h` compiled with `-x bsc`), run the project's verify command from the section above. Fix all compiler errors before reporting the task complete.

## LSP — Use Proactively

BSC-aware clangd exposes ownership flow and live ranges. Before non-trivial changes to
`_Owned`/`_Borrow` code, `hover` on the variable to see where it was moved, borrowed, or
freed — don't guess from local context. For the full reference (availability probe,
known clangd limitations, fallback-to-Grep rules), load `/bsc-lsp`.

## When to Load Other Skills

- Non-trivial BSC change (new struct, new `_Owned`/`_Borrow` signature, refactor crossing ownership timelines, `_Safe`/`_Unsafe` boundary decision) → load `/bsc-design` BEFORE planning.
- Translating/porting C to BSC → load `/c-to-bsc` BEFORE starting. Changing file extensions alone is NOT a translation.
