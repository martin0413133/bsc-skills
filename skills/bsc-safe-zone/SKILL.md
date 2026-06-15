---
name: bsc-safe-zone
description: "BiSheng C safe zones. When you need to understand SAFE functions, SAFE blocks, UNSAFE escape blocks, safe zone restrictions (initialization, pointers, type casts, enum/float conversions, ++/-- semantics), or mixed safe/unsafe patterns, use this Skill."
---

# BiSheng C Safe Zones Skill

## A Function With `UNSAFE { ... }` Inside Is STILL `SAFE`

`SAFE` and `UNSAFE { ... }` are not in conflict; the whole point of an
`UNSAFE` block is to give the function a local escape. Do not demote a
function from `SAFE` to `UNSAFE` because its body needs one or two
escape lines. `UNSAFE` is contagious — making the function `UNSAFE`
forces every caller to also be `UNSAFE`.

## `UNSAFE` Blocks Must Be Minimal

Wrap only the statements that genuinely require the escape, and nothing
else. Re-check each line you put inside `UNSAFE { ... }`: if it would
compile fine in `SAFE`, move it out.

```c
// BAD — bloated UNSAFE block, only the assignment needs the escape
SAFE void f(uint8_t *buf, size_t i, uint8_t v) {
    UNSAFE {
        if (i >= cap) return;
        validate(v);
        buf[i] = v;
        log("wrote byte");
    }
}

// GOOD — only the raw subscript is UNSAFE
SAFE void f(uint8_t *buf, size_t i, uint8_t v) {
    if (i >= cap) return;
    validate(v);
    UNSAFE buf[i] = v;
    log("wrote byte");
}
```

`UNSAFE stmt;` (single statement, no braces) is often the right shape.

## 1. Overview

Designate code regions where the compiler enforces memory safety. Default context is `UNSAFE` (standard C compatibility). Use `SAFE` to opt in to strict checking.

## 2. Syntax

`SAFE` / `UNSAFE` can modify: function declarations, function definitions, function signatures, function pointers, statements, and parenthesized expressions.

```c
SAFE int add(int a, int b) { return a + b; }  // safe function

void example(void) {
    SAFE { int x = 10; }         // safe block
    SAFE int y = 1;              // safe statement
}

SAFE void process(const int *BORROW v) {
    UNSAFE { printf("%d\n", *v); }  // unsafe escape (printf is variadic)
    UNSAFE int c = 1;               // unsafe statement
    char d = UNSAFE((char)c);       // unsafe expression
}
```

Cannot use `SAFE`/`UNSAFE` on: global variables, type declarations outside functions, or `typedef` (except function pointer typedefs).

## 3. Restrictions (compiler-enforced)

In `SAFE` zones:

### Pointer operations
- **No `&` address-of** — use `&BSC_CONST` or `&MUT` to take borrows. Exception: taking the address of a function is allowed.
- **No raw pointer dereference** (`*rawptr`, `rawptr->field`) — `OWNED` and `BORROW` pointer dereference is OK
- **No pointer category casts** — no casting between `OWNED`/`BORROW`/raw pointers, no pointer-to-integer or integer-to-pointer casts. Exception: `T *OWNED` can be explicitly cast to `void *OWNED`.
- **No casts between pointers of different pointed-to types**
- **`VOS_NULL_PTR` required** — `NULL` is forbidden in safe zones; use `VOS_NULL_PTR` to initialize or compare pointers

#### Pointer conversion matrix

| Conversion | In `SAFE` | In `UNSAFE` |
|---|---|---|
| `T *BORROW` → `void *BORROW` (T is trivial data: no pointer fields, no `OWNED` fields) | **OK** (implicit) | OK |
| `T *BORROW` → `void *BORROW` (T has pointer fields or `OWNED` fields) | **Forbidden** (even with explicit cast) | Forbidden |
| `void *BORROW` → `T *BORROW` | **Forbidden** — explicit cast required, must be in `UNSAFE` | OK (explicit cast) |
| `T *BORROW _ArrayElem` → `T *BORROW` | OK (implicit) | OK |
| `T *BORROW` → `T *BORROW _ArrayElem` | Forbidden | Forbidden |
| `T *BORROW` → raw `T *` | **Forbidden everywhere** | Forbidden everywhere |
| `T *OWNED` → `void *OWNED` | OK (explicit cast) | OK |
| `void *OWNED` → `T *OWNED` | Forbidden in `SAFE`; in `UNSAFE`, allowed but the resulting struct's inner `OWNED` members do NOT own anything | OK (explicit cast, same caveat) |
| `T *OWNED` ↔ `T *OWNED _ArrayElem` (C cast) | Forbidden — these are distinct categories; use `SAFE_MEMALLOC_ARR(T, n)` / `TO_OWNED_ARR(T, p)` | Forbidden |
| `T *OWNED` → raw `T *` | Forbidden — use `FROM_OWNED(T, p)` | Forbidden — use `FROM_OWNED(T, p)` |
| `T *OWNED _ArrayElem` → raw `T *` | Forbidden — use `FROM_OWNED_ARR(T, p)` | Forbidden — use `FROM_OWNED_ARR(T, p)` |
| `fn(A *BORROW)` → `fn(B *BORROW)` (fn-ptr cast) | Forbidden in heterogeneous `SAFE`/`UNSAFE` declarations — use trampoline pattern | Forbidden in heterogeneous declarations — use trampoline pattern |

**The void-borrow two-step cast** is the canonical pattern for casting between unrelated struct pointer types inside a `SAFE` function (e.g. vtable trampolines):

```c
/* Goal: cast public_t *BORROW → private_t *BORROW */
private_t *BORROW NONNULL this = UNSAFE(
    (private_t *BORROW NONNULL)(void *BORROW NONNULL)self);
```

- Step 1: `public_t *BORROW → void *BORROW` — implicit, allowed in `SAFE`.
- Step 2: `void *BORROW → private_t *BORROW` — explicit cast, wrapped in `UNSAFE(expr)`.
- Direct `public_t *BORROW → private_t *BORROW` is **forbidden** (different pointed-to types).

### Array decay to borrow pointers
In assignment, argument passing, and return, an array `T[N]` can decay directly to a borrow pointer instead of a raw pointer when the target type is one of `T *BORROW _ArrayElem`, `T *BORROW`, `void *BORROW`, or `void *BORROW _ArrayElem`. The two `void *` forms require `T` to satisfy `is_trivial_data` **inside a safe zone** (else it's an error). Any other target makes the array decay to raw `T *` as in C. Decaying to a borrow counts as borrowing the first element, so the usual borrow-check rules apply. See `bsc-borrowing` §12.

### Raw pointer params/returns are allowed in signatures
A `SAFE` function **may** have raw pointer params/returns, and may have structs with pointer members or union types as params/returns. The restrictions apply to *operations on* pointers inside the safe zone, not their presence in signatures.

### Initialization rules
- **Pointer types** (raw, `OWNED`, `BORROW`, function pointers) **must** be initialized (use `VOS_NULL_PTR` if needed)
- **Structs/unions containing pointer fields** must be initialized with **complete** initializer lists (no partial init)
- **Basic types** (`int`, `float`, `char`, `_Bool`) and structs/unions **without** pointer fields **may** be left uninitialized or partially initialized

```c
SAFE {
    int a;                            // ok: basic type
    int *p;                           // error: pointer must be initialized
    int *p1 = VOS_NULL_PTR;                // ok
    struct HasPtr hp = {VOS_NULL_PTR, 0};  // ok: complete init
    struct HasPtr hp2 = {0};          // error: partial init (has pointer field)
}
```

#### Structs containing `OWNED` fields must use aggregate designated init — never a bare declarator

A struct that contains any `OWNED` field (directly or indirectly) must have all
`OWNED` sub-fields move-initialized at declaration. A bare declarator is rejected
in a safe zone:

```c
struct config {
    char *OWNED name;
    char *OWNED path;
    int ok;
};

// ERROR — "uninitialized declarator is forbidden in the safe zone"
struct config c;

// CORRECT — all OWNED fields provided via aggregate designated init
struct config c = {
    .name = SAFE_MEMALLOC(char),
    .path = SAFE_MEMALLOC(char),
    .ok   = 0
};
```

You cannot construct the struct first and assign `OWNED` fields afterward — see
the rule immediately below.

#### Cannot reassign an `OWNED` field after construction; use `SAFE_SWAP_PTR` instead

After a struct's `OWNED` fields are initialized, assigning to an `OWNED` field
directly is rejected:

```c
struct config c = { .name = SAFE_MEMALLOC(char), .path = SAFE_MEMALLOC(char), .ok = 0 };
char *OWNED newname = build_name();
c.name = newname;   // ERROR — "assign to part of OWNED value"
```

Two legal alternatives:

**A — move at construction** (preferred when the value is known before the struct is built):

```c
char *OWNED name = build_name();
struct config c = { .name = name, .path = SAFE_MEMALLOC(char), .ok = 0 };
// `name` is moved in; `name` is dead afterward
```

**B — `SAFE_SWAP_PTR` for post-construction replacement** (from `common/bsc_compat.h`):

```c
char *OWNED NULLABLE newname = build_name();
SAFE_SWAP_PTR(&MUT c.name, &MUT newname);
// swaps in place; old value lands in `newname` and is freed at scope end
SAFE_FREE(newname);
```

`SAFE_SWAP_PTR(left, right)` exchanges two `T *OWNED NULLABLE` slots without a
direct assignment statement, which the safe-zone rules permit. Both arguments
must be `&MUT` borrows (the macro internally takes `*BORROW`), and the slot
type must be `*OWNED NULLABLE`—`*OWNED` (nonnull) fields/locals don't match
because `SAFE_MEMALLOC`/`build_name`-style sources return NULLABLE. Make
the field NULLABLE if you intend to use this pattern, then `c.name` lives
as `char *OWNED NULLABLE` throughout the struct's lifetime.

### Increment/decrement (`++`/`--`)
`++` and `--` are **allowed**, but their result type is `void`. You can use them as standalone statements, but you cannot use the expression's value.

```c
SAFE void foo(void) {
    int a = 0;
    a++;                // ok: side-effect only
    int x = a++;        // error: result is void
    for (int i = 0; i < 10; i++) {}  // ok: iteration clause
}
```

### Type conversion rules
- **No narrowing implicit casts** (`long` to `int`, `double` to `float`, `int` to `float`) — explicit cast required
- **Compile-time-known values** are exempt from narrowing restrictions: a compile-time constant, or an integer-typed expression whose value range the compiler can determine, may convert implicitly as long as the target type can represent every value in that range. BSC guarantees the range of bitwise `&`, `|`, `^` is tracked at compile time; tracking of other operators is implementation-defined. It does **not** track a plain integer variable's runtime range — that falls back to the full type range (e.g. `unsigned short = some_uint | 0x10;` is an error even though the value fits)
- **No float-to-integer casts** (even explicit)
- **Int-to-float** conversions are allowed explicitly in safe zones
- **Enum conversions**: implicit enum-to-enum is forbidden; explicit is allowed only if target enum contains all values of source. Implicit enum-to-underlying-integer is allowed
- **Comparison/logical operators** (`==`, `!=`, `>=`, `<=`, `>`, `<`, `&&`, `||`, `!`): results are `int` type (0 or 1) and may implicitly convert to other integer types
- **`if`/`while`/`do-while`/`for` conditions**: any arithmetic **or pointer** type is allowed (as in C). Using a value as a condition is **not** counted as an implicit conversion to `_Bool`, so a condition never triggers a narrowing-conversion error

### Union rules
- **No union member access of any kind** in a safe zone — not via `.`, and not via `->` through a raw, `OWNED`, or `BORROW` pointer — for either read or write. **Taking a borrow of a union member** (`&MUT u.x` / `&BSC_CONST u.x`) is also forbidden.
- What **is** allowed: declaring/defining union variables, and holding raw or safe (`OWNED`/`BORROW`) pointers *to* a union — you just can't reach through to a member. Member access works inside an `UNSAFE {}` escape.

### Other restrictions
- **String-literal array init**: a `char` array initialized from a string literal must be at least as long as the literal **including** the trailing `\0` — `char a[3] = "abc";` is an error (needs 4), `char a[4] = "abc";` is ok
- **Array subscript/deref is allowed**: although raw-pointer deref is forbidden, indexing or dereferencing an **array** lvalue (`arr[i]`, `*arr`) is fine — the compiler treats it as a direct array operation, not as deref of the decayed raw pointer
- **No inline assembly**
- **No calling unsafe functions** — must wrap in `UNSAFE {}`
- **Empty params require `void`**: `SAFE void f(void)` — not `SAFE void f()`
- **No variadic params** — unless the function has `__attribute__((format(...)))`:
  ```c
  SAFE int foo(int a, ...);  // error
  __attribute__((format(printf, 1, 2)))
  SAFE int bar(const char *fmt, ...);  // ok (but va_start/va_arg/va_end still forbidden inside the body)
  ```
- **Switch**: `case`/`default` only in first-level block after `switch`; no variable declarations in that first-level block

## 4. Generic Safety Rules

- Traits and generics are not used in this migration; the `SAFE`/`UNSAFE` rules below cover plain functions only
- All `SAFE` function declarations and definitions for the same function must agree on safety level (see §5 for mixed-mode rules)

## 5. Mixed-Mode Declarations (SAFE/UNSAFE overloading)

The same function can have both `SAFE` and `UNSAFE` declarations:

```c
UNSAFE int* foo(int* p);              // unsafe version
SAFE int* OWNED foo(int* OWNED p);  // safe version: adds OWNED
```

- `SAFE` declaration may **add** `OWNED`, `BORROW`, `OWNED _ArrayElem`, or `BORROW _ArrayElem` to raw pointer params/returns. `OWNED _ArrayElem` and `BORROW _ArrayElem` are added as **whole units** — you cannot upgrade a plain `OWNED` to `OWNED _ArrayElem` across declarations.
- Must **not remove** qualifiers present in the `UNSAFE` declaration, nor swap `OWNED` for `BORROW` (and vice versa). Standard C qualifiers (`const`, `volatile`, …) on the **return type** must also be preserved; on **parameter types** they are stripped for compatibility.
- In safe context, only `SAFE` overload is callable. In unsafe context, `SAFE` version preferred when types match.
- **Generic functions do NOT support mixed mode**
- If a function has multiple declarations of the same safety level, they must be consistent

## 6. Function Pointer Rules

- `SAFE` function pointers can only be assigned from functions that have a `SAFE` declaration
- `UNSAFE` function pointers can be assigned from either `SAFE` or `UNSAFE` functions (if types are compatible)

```c
SAFE void safe_fn(void);
UNSAFE void unsafe_fn(void);

SAFE void (*sp)(void) = VOS_NULL_PTR;
sp = safe_fn;    // ok
sp = unsafe_fn;  // error: no SAFE declaration available
```

## 7. Complete Example

```c
#include <stdio.h>
#include "bishengc_safety.h"

SAFE int add(int a, int b) { return a + b; }

SAFE int readBorrow(const int *BORROW ref) {
    return *ref;  // ok: BORROW dereference is safe
}

void mixedFunction(void) {
    int *raw = (int *)malloc(sizeof(int));
    *raw = 100;
    SAFE {
        int x = 42;
        int y;  // ok: basic type, no init needed
        const int *BORROW ref = &BSC_CONST x;
        y = readBorrow(ref);
        UNSAFE {
            printf("from safe zone: %d\n", y);
            free(raw);
        }
    }
}

SAFE int main(void) {
    int sum = add(10, 20);
    const int *BORROW r = &BSC_CONST sum;
    UNSAFE { printf("sum = %d\n", *r); }
    return 0;
}
```

> For initialization analysis (field-level tracking), see `bsc-initialization` Skill
> For borrowing (required in safe zones), see `bsc-borrowing` Skill
> For nullability checking, see `bsc-nullability` Skill
> For common safe zone mistakes, see `bsc-common-mistakes` Skill
