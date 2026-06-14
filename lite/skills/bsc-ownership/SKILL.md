---
name: bsc-ownership
description: "BiSheng C ownership. When you write OWNED pointers, manage heap memory, design destructors, or work with SAFE_MEMALLOC/SAFE_FREE, use this Skill."
---

# BSC Ownership (Lite)

## 1. Critical Rule

`OWNED` is a **pointer qualifier**, like `const`. It goes AFTER `*`, never before the type.

```c
int *OWNED _Nullable p = SAFE_MEMALLOC(int);    // CORRECT (SAFE_MEMALLOC returns _Nullable)
OWNED int* p = ...;                              // WRONG — compile error
```

Pattern: `T *OWNED`. Never `OWNED T*`.

## 2. What `OWNED` Means

- `T *OWNED` means the pointer **owns** the heap memory it points to.
- Exactly one owner at a time. Passing an `OWNED` to a function transfers ownership (moves it); the original variable becomes unusable after the move.
- When an `OWNED` pointer goes out of scope without being moved, the compiler auto-frees it.

## 3. Allocation and Freeing

Always prefer the project's dual-compile macros from `common/bsc_compat.h` — they map to `bsc_malloc<T>` / `bsc_free` under BSC and to plain `malloc` / `free` under standard C:

```c
#include "bsc_compat.h"

int *OWNED _Nullable p = SAFE_MEMALLOC(int);       // single-object alloc (uninit)
int *OWNED _Nullable q = SAFE_CALLOC(int);         // single-object alloc (zeroed)
SAFE_FREE(p);                                       // ✅ SAFE_FREE accepts _Nullable
SAFE_FREE(q);

int *OWNED_ARRAY _Nullable arr = SAFE_MEMALLOC_ARR(int, n);
if (arr == VOS_NULL_PTR) return;                    // narrow before SAFE_FREE_ARR
... use arr ...
SAFE_FREE_ARR(arr);                                 // ❌ would error on _Nullable
```

> **All four allocators return `_Nullable`** — under BSC they return `nullptr` on OOM, and the local variable type must match. If a downstream API takes a non-null `*OWNED`, narrow first: `if (p != VOS_NULL_PTR) { take(p); }`.
>
> **Release asymmetry**: `SAFE_FREE(_Nullable p)` works; `SAFE_FREE_ARR(_Nullable arr)` does NOT — the array-release macro requires Nonnull. Always narrow before `SAFE_FREE_ARR`. See `bsc-nullability` §8 for the BSC-compiler bug that forces this.

Do **not** call `safe_malloc<T>` / `safe_free` from `bishengc_safety.hbs` directly — those are BSC-only generic templates and break dual compilation. Always go through the `SAFE_*` macros.

For variable-size or string allocations not covered by the macros, fall back to raw `malloc`/`free` in `UNSAFE`:

```c
UNSAFE {
    char *OWNED buf = (char *OWNED)malloc(size);
    free((void *OWNED)buf);
}
```

## 4. Move Semantics

Passing `OWNED` to a function consumes it:

```c
void consume(int *OWNED p);   // takes ownership

int *OWNED _Nullable p = SAFE_MEMALLOC(int);
if (p == VOS_NULL_PTR) return;  // narrow before passing to a Nonnull-taking consume
consume(p);                     // ownership moved
// p is now unusable — using it is a compile error
```

If you want to keep access, pass a `BORROW` instead (see `bsc-borrowing`).

## 5. Structs That Own Resources

> **本次迁移不使用 `OWNED struct`**（含析构、`_Public:`/`_Private:`、`~Name()` 析构函数、成员函数）。资源型结构体一律用**普通 `struct` + `OWNED` 字段 + 手写 release 函数**的形式。

```c
struct Buffer {
    char *OWNED data;
    size_t len;
};

/* 手写 release：释放所有 OWNED 字段，再释放结构体本身。 */
SAFE void buffer_release(struct Buffer *OWNED b) {
    SAFE_FREE(b->data);
    SAFE_FREE(b);
}
```

调用方负责在 `OWNED` 离开作用域前显式调用 release（与 OWNED struct 的"析构自动跑"不同）。

含 `OWNED` 字段的普通 struct 仍受以下限制：不能作全局 / file-scope 变量；不能作 union 成员。详见 §7。

## 6. Nullable `OWNED`

By default `T *OWNED` is **non-null**. If it may be null, add `_Nullable`:

```c
int *OWNED _Nullable p = VOS_NULL_PTR;       // OK — nullable
if (condition) {
    p = SAFE_MEMALLOC(int);              // assign later
}
SAFE_FREE(p);                             // safe even if null (macro handles it)
```

Use `VOS_NULL_PTR`, not `NULL`, in BSC code.

## 7. Where `OWNED` Is NOT Allowed

- **Global variables** — cannot use `OWNED` on file-scope or `static` variables
- **Transitively through struct fields** — `struct S { int *OWNED p; };` cannot be a global / file-scope variable either (the container "indirectly contains `_Owned`")
- **Union members** — `OWNED` cannot qualify a union member
- **Array elements** — `int *OWNED arr[10]` is forbidden
- **No `[]`, no arithmetic on `OWNED`** — for a heap array you want to index, use `T *OWNED_ARRAY` with `SAFE_MEMALLOC_ARR(T, n)` / `SAFE_FREE_ARR(arr)` (the array variants are the only way to legally subscript an owning pointer)
- **Even `T *OWNED_ARRAY` bans `++` and pointer arithmetic** — the owning head pointer is immovable. To iterate, borrow first: `int *BORROW_ARRAY it = &MUT arr[0]; it++;`
- **`OWNED_ARRAY` does not implicitly decay to `BORROW_ARRAY`** — passing `arr` to a `T *BORROW_ARRAY` parameter is rejected in safe zone. Use `&MUT arr[0]` (or `&BSC_CONST arr[0]`) explicitly to borrow the first element
Use `OWNED` only on local variables, function parameters, return types, and struct fields. (`OWNED struct` is not used in this migration — see §5.)

## 8. Common Mistakes

**Use after move:**
```c
int *OWNED _Nullable p = SAFE_MEMALLOC(int);
consume(p);           // moved
int x = *p;           // ERROR: p is moved
```

**Forgetting `_Nullable`:**
```c
int *OWNED p = VOS_NULL_PTR;                    // ERROR: OWNED is non-null by default
int *OWNED _Nullable p = VOS_NULL_PTR;          // OK
```

**Wrong qualifier placement:**
```c
OWNED int *p = ...;     // ERROR: "unknown type name 'OWNED'"
int *OWNED p = ...;     // OK
```

**Partial move of struct:**
```c
struct S { char *OWNED a; char *OWNED b; };
struct S *OWNED s = ...;
consume(s->a);        // ERROR: can't move one OWNED field while keeping the rest
/* Fix: move the whole s (consume(s) and have consume() free fields), or
 * release the unused field first via SAFE_FREE before transferring the rest. */
```
