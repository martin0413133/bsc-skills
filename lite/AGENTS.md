
# BiSheng C (BSC) — Project Rules

## Pointer Qualifier Grammar (CRITICAL)

`_Owned`, `_Borrow`, `_Nullable`, `_Nonnull` are pointer qualifiers, like `const`. They go AFTER `*`, never before the type.

Correct: `int *_Owned p`, `const int *_Borrow r`, `int *_Owned _Nullable q`
Wrong:   `_Owned int *p`, `_Nullable int *q`  (causes "unknown type name" error)

## Quick Rules

- `.c`/`.h` files: compile with `clang -x bsc file.c -o output` (no renaming needed)
- Include `bsc_compat.h` (the dual-compile shim) and use `SAFE_MEMALLOC(T)` / `SAFE_FREE(p)` / `SAFE_MEMALLOC_ARR(T, n)` / `SAFE_FREE_ARR(arr)`. Do NOT include `bishengc_safety.hbs` directly — its `safe_malloc<T>` / `safe_free` are BSC-only generics
- Raw↔`_Owned` C casts are **forbidden everywhere**, even in `_Unsafe`. Use `__take_from_raw(raw_ptr)` and `__move_to_raw(owned_ptr)` instead of `(T *_Owned)` / `(T *)` casts
- `_Owned` and `_Borrow` are **non-null by default** — add `_Nullable` if the value may be null
- Use `nullptr`, never `NULL`, in BSC code
- Inside `_Safe`: `&` is forbidden — use `&_Const x` (read) or `&_Mut x` (write)

## Project-Specific Info

This file is installed as a symlink to the BiSheng C Skills repo. Per-project info (compile command, includes, custom verify steps) lives in `.bsc-project.md` at your project root. If `.bsc-project.md` is missing or still says `[FILL IN: ...]`, **ASK the user** for the project's compile command before writing or editing any BSC code.

## Code Verification

After writing or editing any `.c`, `.h`, `.cbs`, or `.hbs` file, run the verify command from `.bsc-project.md`. Fix all compiler errors before reporting the task complete.
