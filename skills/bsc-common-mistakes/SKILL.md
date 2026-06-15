---
name: bsc-common-mistakes
description: "BiSheng C common mistakes and fixes. When you encounter BSC compilation errors, need to debug code, or want to avoid common pitfalls with ownership, borrowing, or safe zones, use this Skill."
---

# BiSheng C Common Mistakes Skill

## 1. Safe Zone Mistakes

### 1.1 Using `&` instead of `&BSC_CONST`/`&MUT`
```c
SAFE void f(void) {
    int x = 42;
    // int* p = &x;                    // error: '&' forbidden in safe zone
    const int *BORROW p = &BSC_CONST x;  // correct
}
```

### 1.2 Using `++`/`--` result as expression
`++`/`--` are allowed as statements but return `void` — cannot use the result.
```c
SAFE void f(void) {
    int i = 0;
    i++;                               // ok: side-effect only
    for (int j = 0; j < 10; j++) {}    // ok: iteration clause
    // int x = i++;                    // error: result type is void
    // x[len++] = v;                   // error: "array subscript is not an integer"
                                       // (the ++ expression is void, can't be subscript)
}
```
**Common migration pattern**: a C codebase littered with `arr[len++] = ...` must be split for `SAFE` zones:
```c
arr[len] = v;
++len;
```

### 1.3 Empty params without `void`
```c
// SAFE int f() { return 42; }     // error
SAFE int f(void) { return 42; }    // correct
```

### 1.4 Partial init of structs with pointer fields
Only structs with pointer fields require complete initializers. Basic-type-only structs may be partially initialized.
```c
SAFE {
    struct HasPtr hp = {VOS_NULL_PTR, 0};  // ok: complete init (has pointer field)
    // struct HasPtr hp2 = {0};       // error: partial init
    struct NoPtr { int a; int b; };
    struct NoPtr np = {0};            // ok: no pointer fields
}
```

### 1.5 Union member access in safe zone
Unions can be declared/initialized/passed and you may hold pointers (raw,
`OWNED`, `BORROW`) *to* a union, but **reaching a member is forbidden** — via
`.`, via `->` (even through an `OWNED` or `BORROW` pointer), and taking a
borrow of a member (`&MUT u.x`) is forbidden too.
```c
SAFE {
    union U { int i; float f; } u = {.i = 1};
    // int x = u.i;                   // error: read via .
    // u.i = 2;                       // error: write via .
    // int *BORROW b = &MUT u.i;    // error: borrow of a member
    UNSAFE { int x = u.i; }          // ok: unsafe escape
}
```

### 1.6 Forbidden casts in safe zone
No cross-category pointer casts (`OWNED`/`BORROW`/raw), no pointer-integer casts, no float-to-integer casts. Exception: `T *OWNED` to `void *OWNED` is allowed.

### 1.7 Mutable borrow of global in safe zone
Only `&BSC_CONST` of globals allowed; `&MUT` of globals is forbidden.
```c
int g = 10;
SAFE void f(void) {
    // int *BORROW p = &MUT g;          // error
    const int *BORROW p = &BSC_CONST g;     // ok
}
```

## 2. Ownership Mistakes

### 2.1 Wrong `OWNED`/`BORROW` qualifier placement
**#1 LLM mistake.** `OWNED`/`BORROW` go **after the `*`**, not before the type.
```c
// WRONG                              // CORRECT
// OWNED char* msg                   char *OWNED NULLABLE msg = SAFE_MEMALLOC(char);
// BORROW int* r                     const int *BORROW r = &BSC_CONST x;
```
Pattern: always `T *OWNED` and `T *BORROW`, never `OWNED T*` or `BORROW T*`.

### 2.2 Using variable after ownership transfer
```c
int *OWNED NULLABLE p = SAFE_MEMALLOC(int);  // SAFE_MEMALLOC returns NULLABLE
int *OWNED NULLABLE q = p;        // p moved
// printf("%d\n", *p);    // error: use of moved value
```

### 2.3 Forgetting to release `OWNED` before scope ends
```c
void f(void) {
    int *OWNED NULLABLE p = SAFE_MEMALLOC(int);
    SAFE_FREE(p);   // must release: free, pass, or return
}
```

### 2.4 Pointer arithmetic on `OWNED`
```c
int *OWNED NULLABLE p = SAFE_MEMALLOC(int);
// p++;                    // error: no arithmetic on OWNED
// p[3] = 0;               // error: no [] on plain OWNED
```

For a heap **array** that you want to subscript, use `T *OWNED_ARRAY`
(allocate with `SAFE_MEMALLOC_ARR(T, n)`, free with `SAFE_FREE_ARR(arr)`). It
supports `p[i]` but still forbids arithmetic — `OWNED_ARRAY` is **not** a free
upgrade to a C-style array pointer.

```c
int *OWNED_ARRAY NULLABLE arr = SAFE_MEMALLOC_ARR(int, 10);
if (arr == VOS_NULL_PTR) return;       // SAFE_FREE_ARR refuses NULLABLE, narrow first
arr[3] = 3;                            // ok: _ArrayElem allows subscript
// arr += 1;                           // error: still no arithmetic
SAFE_FREE_ARR(arr);
```

## 3. Borrowing Mistakes

### 3.1 Mutable borrow while immutable borrow active
```c
int x = 42;
{
    const int *BORROW r = &BSC_CONST x;
    printf("%d\n", *r);
}
int *BORROW mr = &MUT x;  // ok: immutable borrow ended
```

### 3.2 Borrow outlives source
```c
// const int *BORROW dangling(void) {
//     int x = 42;
//     return &BSC_CONST x;  // error: borrow outlives local
// }
```

### 3.3 Returning a borrow that depends on a local helper value

One of the most common ownership-model collisions. You compute a local owned
buffer to use as a key, then want to return the borrow you looked up through it.

```c
// WRONG — `key` dies at scope exit, but the returned borrow transitively depends on it
SAFE struct value *BORROW lookup(struct obj *BORROW o, const char *k) {
    char *OWNED key = copy_cstring(k);
    struct value *BORROW child = obj_get_value(o, key);
    SAFE_FREE(key);
    return child;   // error: `key` does not live long enough (in the version without SAFE_FREE)
}
```

**Three legitimate fixes, in order of preference:**

**Fix A — Take the key as a borrow from the caller** (best). The caller owns the
buffer, its lifetime covers the call:
```c
SAFE struct value *BORROW lookup(struct obj *BORROW o, const char *BORROW key) {
    return obj_get_value(o, key);
}
```

**Fix B — Recursion** when the helper value is produced per-step of a traversal.
Pass the remainder of the path into a recursive call; the helper's lifetime is
self-contained to one recursion level:
```c
SAFE static struct value *BORROW navigate(struct parent *BORROW p,
                                           const struct path *BORROW path,
                                           size_t pos) {
    char *OWNED segment = path_slice(path, pos);   // local; freed at return
    struct value *BORROW child = parent_get(p, segment);
    SAFE_FREE(segment);
    // tail-call recursion carries child's lifetime, not segment's
    return navigate_further(child, path, pos + 1);
}
```

**Fix C — Minimal `UNSAFE` block** when the lookup genuinely has a lifetime the
checker can't model (e.g., hash-map hit is guaranteed to return a pointer into
existing data). Cast through raw pointer:
```c
SAFE struct value *BORROW lookup(struct obj *BORROW o, const char *k) {
    char *OWNED key = copy_cstring(k);
    UNSAFE {
        struct value *BORROW child = (struct value *BORROW)obj_get_value(o, key);
        // `key` freed at end of block, but the returned borrow points into `o`,
        // not into `key` — checker can't see that.
        SAFE_FREE(key);
        return child;
    }
}
```

Use Fix C only when A and B are structurally impossible. Document **why** — next reader
will ask.

### 3.4 How to read BSC borrow-checker diagnostics

The BSC compiler's borrow diagnostics are more informative than they look at
first. **Always read the `note:` lines, not just the `error:` line** — the
`note:` is where the hint lives.

**Borrow conflict (alias):**
```
file.c:22:29: error: cannot borrow `b` as mutable more than once at a time
file.c:21:29: note: first mut borrow occurs here
```
The `note:` tells you exactly which earlier line started the conflicting
borrow. Fix: scope the first borrow tighter (wrap it in a block that ends
before the second borrow) or restructure so only one is live at a time.

**Borrow across a conflicting mutation:**
```
error: cannot use `X` because it was mutably borrowed
error: cannot borrow `*X` as mutable more than once at a time
```
Same idea — `note:` points to the first borrow. Typical fix: scope that first
borrow, or do the operation in a different order.

**Use after move (no `note:` today — known gap):**
```
file.c:12:13: error: use of moved value: `b`
```
The compiler currently does NOT print a `note:` for where `b` was moved. Use
LSP `hover` on `b`'s declaration to see its full ownership flow (it shows
`Moved into foo()` with the exact line).

**Lifetime / borrow returns:**
```
error: no BORROW qualified type found in the function parameters,
       the return type is not allowed to be BORROW qualified
```
This explains the rule directly — the function returns a `BORROW` but has
no `BORROW` param whose lifetime the return could be tied to. Fix: add a
`BORROW` parameter whose lifetime matches the returned borrow, or return
an owned value instead.

**Not-obvious messages that trip people up:**
- `does not live long enough` — the compiler name for a local whose
  lifetime is shorter than the context demands (usually a returned
  `BORROW` pointing to a local). See §3.3 for three fixes.
- `cannot cast between OWNED and raw pointer` — you need
  `TO_OWNED(T, p)` / `FROM_OWNED(T, p)` for ownership transfer, or
  `(T *)&MUT *p` / `(T *)&BSC_CONST *p` for a non-transferring cast.

**When the diagnostic still isn't enough, use LSP hover:**

Hover on the complaining variable — BSC's LSP reports its **full ownership timeline including the
live range**:

```
Ownership Flow:
line 21: Declared
line 21: Mut borrow of b
Live range: lines 21-21
```

For an owned value, hover also shows `Moved into foo()` with line numbers.
This is the information the use-after-move diagnostic should print but
doesn't — LSP fills the gap.

## 4. Nullability Mistakes

### 4.1 `OWNED` pointer without `NULLABLE` when it can be null
```c
// int *OWNED p = VOS_NULL_PTR;               // error: OWNED is Nonnull by default
int *OWNED NULLABLE p = VOS_NULL_PTR;         // correct
```

### 4.2 Dereferencing nullable pointer without null check
```c
SAFE void f(int *BORROW NULLABLE p) {
    // *p = 10;                           // error: nullable pointer
    if (p != VOS_NULL_PTR) { *p = 10; }       // correct: null check first
}
```

### 4.3 Passing nullable to nonnull parameter
```c
SAFE void bar(int *BORROW p) {}     // nonnull param
SAFE void f(int *BORROW NULLABLE p) {
    // bar(p);                          // error: nullable to nonnull
    if (p != VOS_NULL_PTR) { bar(p); }      // correct: checked
}
```

## 5. Initialization Mistakes

### 5.1 Using variable before initializing
```c
SAFE void f(void) {
    int x;
    // int y = x;                       // error: uninitialized
    x = 42;
    int y = x;                          // correct
}
```

### 5.2 Array element-by-element assignment not counted
```c
SAFE void f(void) {
    int arr[3];
    arr[0] = 1; arr[1] = 2; arr[2] = 3;
    // int x = arr[0];                  // error: arr not considered initialized
    // FIX: use init list or __assume_initialized
    int arr2[3] = {1, 2, 3};
    int x = arr2[0];                    // correct
}
```

### 5.3 Taking address of uninitialized variable
```c
SAFE void f(void) {
    int x;
    // int *BORROW p = &MUT x;       // error: x uninitialized
    int x2 = 0;
    int *BORROW p = &MUT x2;         // correct
}
```

## 6. Async Mistakes

### 6.1 `_Await` in binary expression
```c
// int result = _Await compute(1) + _Await compute(2);  // error
int a = _Await compute(1);
int b = _Await compute(2);
int result = a + b;
```

### 6.2 Multiple `_Await` in same argument list
```c
// f(_Await g(), _Await h());          // error: multiple _Await at same level
int a = _Await g();
f(a, _Await h());                      // correct: pre-evaluate one
```

## 7. Debugging Runtime Memory Bugs

When BSC code compiles cleanly but **double-frees** or **uses freed memory**
at runtime, follow this triage flow before suspecting the compiler.

### 7.1 Use valgrind, not gdb, to localize double-free

`free(): double free detected in tcache 2` from glibc gives you only the second
free's stack trace under gdb. Valgrind shows BOTH frees and the original `malloc`,
which is what you need to find the aliasing root cause.

```bash
valgrind --error-exitcode=1 --leak-check=no ./binary
```

Look for the "Invalid read" / "Invalid free" report. The "Address X is N bytes inside
a block of size M free'd" line tells you where the same address was freed earlier,
plus the stack at that earlier free.

### 7.2 Rule out test-order pollution before blaming the compiler

If a function works in isolation (standalone repro binary) but fails when called
after other tests in a larger suite, the bug is **state pollution**, not codegen:

- **Mutable globals** (e.g., parser cursors, allocation counters) that earlier
  tests left in a non-zero state
- **Static caches** in your library that don't reset between calls
- **Heap layout sensitivity** — a leak in test N only manifests as a double-free
  in test N+M when allocation sizes happen to alias

Reproduce with: build a minimal `main` that calls **only the failing function**
in a fresh process. If it passes, the bug is contextual.

### 7.3 Inspect the desugared AST (driver mode) before claiming compiler bug

Most "compiler bug" hypotheses for destructor double-frees turn out to be wrong.
Verify with:

```bash
clang -Xclang -ast-dump -fsyntax-only file.c -I./include
```

For each `OWNED` local the compiler synthesises a hidden move-flag and emits a
conditional free at scope exit. Look for the flag and the matching free for the
variable you suspect — if the compiler's machinery is intact, the bug is in
your library's heap-pointer aliasing.

**Do NOT use `clang -cc1 -fsyntax-only` for this** — it lacks system includes,
which causes spurious "invalid" type errors in the AST.

### 7.4 Common library-level causes of double-free

When the compiler is doing the right thing, the real cause is usually one of:

- **Tagged-struct-as-union**: every instance carries a heap pointer for every
  variant, so two instances can alias if construction shares pointers
  unintentionally. See `/bsc-design` Rule 7 and §2 "Replacing C unions."
- **`SAFE_SWAP_PTR` between aliased pointers**: a swap that leaves both sides
  pointing at overlapping ownership.
- **Returning a borrow whose underlying owned value is moved by the caller**:
  the borrow becomes dangling.
- **Manual `UNSAFE` byte-assignment overwriting an `OWNED` slot without
  freeing the previous contents**: the old heap pointers leak (single
  copy) or alias (if they were just shifted in by `memmove`).

### 7.5 Triage flow summary

1. Reproduce under valgrind → get both free sites + malloc origin.
2. Test in isolation → confirm/deny test-order pollution.
3. Driver-mode AST dump → confirm compiler destructor insertion is correct.
4. Only THEN consider compiler-level bug. In practice, >90% of double-frees in
   BSC projects trace to library-level aliasing, not codegen.

### 7.6 Known compiler bug: `OWNED` arg in `if`/`while`/`for` condition is not move-tracked

The BSC destructor desugar pass only runs move-tracking for statements whose
**outer** type is `BinaryOperator`, `DeclStmt`, or `CallExpr`. When a function
call consuming an `OWNED` argument appears **inside an `if`/`while`/`for`/`switch`
condition**, the outer statement is `IfStmt` (etc.), so the move-tracking is
skipped entirely. The internal move-flag never flips, and the synthesised
free at scope exit runs on already-freed memory → double free.

**Symptom:** `free(): double free detected in tcache 2` immediately after a
function call that takes `OWNED` argument(s) and is wrapped in an `if` condition.

**Minimal reproducer:**

```c
#include "common/bsc_compat.h"

struct box {
    int *OWNED data;
};

SAFE void box_release(struct box *BORROW b) {
    SAFE_FREE(b->data);
}

SAFE struct box box_new(void) {
    struct box b = { .data = SAFE_MEMALLOC(int) };
    return b;
}

SAFE int box_consume(struct box *OWNED b) {  /* takes ownership */
    box_release(b);
    SAFE_FREE(b);
    return 1;
}

int main(void) {
    struct box *OWNED b = SAFE_MEMALLOC(struct box);
    *b = box_new();
    if (box_consume(b) == 1) { }   /* BUG: b not marked moved -> double free at } */
    return 0;
}
```

The structural rule is the same: a `CallExpr` that consumes an `OWNED` argument
inside an `if`/`while`/`for`/`switch` condition does not get its move-flag flipped,
so the variable looks "still live" at scope exit and the compiler-synthesised free
runs again.

**Workaround** — store the call result in a local before testing:

```c
// BAD — double free
if (consume(owned_value) == 1) { ... }

// GOOD — extract the call
int result = consume(owned_value);
if (result == 1) { ... }

// ALSO GOOD — call as standalone statement
consume(owned_value);
if (some_other_check) { ... }
```

**This bug applies to**:
- `if (call(owned) ...)` and `if (... call(owned) ...)`
- `while (call(owned) ...)`, `for (...; call(owned); ...)`
- `switch (call(owned))`
- Any condition expression containing a `CallExpr` that consumes `OWNED` args

**This bug does NOT apply to**:
- `T result = call(owned);` followed by `if (result ...)` — DeclStmt is checked
- `call(owned);` as a standalone statement — CallExpr is checked
- `lhs = call(owned);` as a top-level assignment — BinaryOperator is checked

**When you suspect this bug:** convert one suspected call site to the workaround
form. If the double-free goes away, you've confirmed it. Apply the same workaround
to all sibling sites in the same scope.

### 7.7 Known compiler bug: synthesised free runs BEFORE a return expression that borrows the `OWNED` local

The same scope-exit free-injection pass orders the synthesised free **before**
the `ReturnStmt`. If the return expression is a call that reads through a
borrow of an in-scope `OWNED` local (e.g. `return helper(&BSC_CONST b, ...)`),
the call runs **on already-freed memory** and returns a wrong value — no crash,
no warning, just a silently-corrupt return.

**Workaround** — stash the call result in a named local first, so the borrow
use happens in an earlier `DeclStmt` (which the move-tracker visits before
inserting the free):

```c
// BAD — wrong return value
SAFE int check(const struct box *BORROW a) {
    struct box b = box_new();
    return helper(a, &BSC_CONST b);   /* helper runs on already-freed b */
}

// GOOD — stash result; helper runs while b is still live
SAFE int check(const struct box *BORROW a) {
    struct box b = box_new();
    int r = helper(a, &BSC_CONST b);
    return r;
}
```

If a helper's return value looks inverted or nonsensical and the helper's own
logic is correct, suspect this ordering bug. Inserting a `printf` between the
last borrow-use and the return often makes it "start working", because the
print forces the borrow use into a separate earlier statement.

## 8. Quick Reference

| Mistake | Fix |
|---------|-----|
| `OWNED char*` | `char *OWNED` — qualifier after `*` |
| `BORROW int*` | `int *BORROW` — qualifier after `*` |
| `&` in `SAFE` | Use `&BSC_CONST` or `&MUT` |
| `int x = i++` in `SAFE` | `i++` ok as statement; result is `void` |
| `SAFE int f()` | `SAFE int f(void)` |
| Partial init in safe | Required only for structs **with pointer fields** |
| Union member in safe (`.`/`->`/`&MUT`) | Forbidden — use `UNSAFE {}` escape |
| Cast categories in safe | No cross-casts (except `T *OWNED` to `void *OWNED`) |
| `&MUT` global in safe | Forbidden — only `&BSC_CONST` of globals |
| Use after move | Use before transferring ownership |
| Owned not freed | `SAFE_FREE`, pass, or return before scope ends |
| `_Await` in expr | Assign to variable first |
| Multiple `_Await` in args | Pre-evaluate one: `int a = _Await g(); f(a, _Await h());` |
| `OWNED BORROW` | Illegal — pick one |
| Borrow of borrow | `T *BORROW *BORROW` — restriction (pick single level) |
| `OWNED` without `NULLABLE` | Add `NULLABLE` if pointer can be null |
| Deref nullable | Null-check first: `if (p != VOS_NULL_PTR) { *p = ... }` |
| Array init by element | Use init list `{1,2,3}` or `__assume_initialized` |
| Uninitialized local | Initialize before use; field-level tracking applies |
| Wrong return value from borrow of owned local | Stash into a local first; see §7.7 |

> For safe zone rules, see `bsc-safe-zone` Skill
> For nullability rules, see `bsc-nullability` Skill
> For initialization analysis, see `bsc-initialization` Skill
