---
name: bsc-nullability
description: "BiSheng C non-null pointers and nullability. When you need to understand NULLABLE (`_Nullable`), NONNULL (`_Nonnull`), VOS_NULL_PTR, null-safety checking, pointer nullability tracking, null check patterns, or -nullability-check compiler option, use this Skill."
---

# BiSheng C Nullability Skill

## 1. Overview

BSC tracks pointer nullability at compile time. The compiler prevents dereferencing or accessing members through pointers that may be null.

- `NONNULL` — pointer guaranteed non-null (default for `OWNED` and `BORROW`)
- `NULLABLE` — pointer may be null (default for raw pointers)
- `VOS_NULL_PTR` — null pointer literal (replaces `NULL` in safe zones)

## 2. Default Nullability

| Pointer kind | Default | Override |
|-------------|---------|----------|
| Raw pointer (`int *`) | Nullable | `int *NONNULL` |
| `OWNED` pointer (`int *OWNED`) | Nonnull | `int *OWNED NULLABLE` |
| `BORROW` pointer (`int *BORROW`) | Nonnull | `int *BORROW NULLABLE` |

```c
// Nullable pointers:
int *NULLABLE p1 = VOS_NULL_PTR;
int *BORROW NULLABLE p2 = VOS_NULL_PTR;
int *OWNED NULLABLE p3 = VOS_NULL_PTR;
int *p4 = VOS_NULL_PTR;                    // raw pointer is Nullable by default

// Nonnull pointers:
int *NONNULL p5 = &a;
int *BORROW p6 = &MUT a;           // BORROW is Nonnull by default
int *OWNED NULLABLE p7 = SAFE_MEMALLOC(int); // SAFE_MEMALLOC returns NULLABLE
```

## 3. Trackable Pointers

The compiler can track nullability only for pointers that:
1. Are **lvalues** (have a memory address)
2. Are **not** `volatile`
3. Are **not** obtained through array subscript (`[]`)

```c
SAFE void test(int *BORROW NULLABLE p, int *BORROW NULLABLE volatile vp) {
    int *BORROW NULLABLE q = VOS_NULL_PTR;
    int *BORROW NULLABLE arr[2] = {VOS_NULL_PTR, &MUT local};

    if ((q = p) != VOS_NULL_PTR) {
        *q = 1;  // ok: q is trackable lvalue
    }
    if (identity(p) != VOS_NULL_PTR) {
        *identity(p) = 3;  // error: function return is not lvalue
    }
    if (vp != VOS_NULL_PTR) {
        *vp = 4;  // error: volatile pointer not tracked
    }
    if (arr[1] != VOS_NULL_PTR) {
        *arr[1] = 5;  // error: array subscript not tracked
    }
}
```

### Workaround: copy through a trackable local

When you need to dereference an untrackable nullable pointer, first bind it to
a **fresh local variable** (which is trackable by virtue of being a plain lvalue),
then null-check and dereference the local:

```c
SAFE void use_untrackable(int *BORROW NULLABLE p, int *BORROW NULLABLE arr[]) {
    int *BORROW NULLABLE t1 = identity(p);  // trackable temp
    if (t1 != VOS_NULL_PTR) { *t1 = 3; }           // ok

    int *BORROW NULLABLE t3 = arr[1];       // trackable temp
    if (t3 != VOS_NULL_PTR) { *t3 = 5; }           // ok
}
```

The temp must be a local variable — not a struct member, not another array
element. This is the recommended pattern whenever you face an untrackable
nullable pointer.

## 4. Nullability State Changes

For **Nullable-marked** pointers: state changes as you narrow. After a successful null-check inside an `if`, the pointer is treated as Nonnull; the other branch keeps it as null. This narrowing is what makes `NULLABLE` workable in safe zones:

```c
SAFE int test(void) {
    int *OWNED NULLABLE a = SAFE_MEMALLOC(int);  // NULLABLE
    if (a != VOS_NULL_PTR) {
        SAFE_FREE(a);          // narrowed to Nonnull here
        return 1;
    }
    return 0;  // ok: no leak (a is null in this branch)
}
```

For **Nullable-marked** pointers, state changes via:
1. **Assignment with non-null expression** → becomes Nonnull
2. **Null check in control flow** → Nonnull in the non-null branch

```c
SAFE void test(void) {
    int *BORROW NULLABLE p1 = VOS_NULL_PTR;    // Nullable
    *p1 = 10;                                // error!

    int local = 10;
    p1 = &MUT local;                        // → Nonnull (non-null assignment)
    *p1 = 20;                                // ok

    p1 = foo(&MUT local);                   // → Nullable (foo returns NULLABLE)
    *p1 = 20;                                // error!

    p1 = bar(&MUT local);                   // → Nonnull (bar returns Nonnull)
    *p1 = 20;                                // ok

    int *BORROW NULLABLE p2 = foo(&MUT local);
    if (p2 != VOS_NULL_PTR)
        *p2 = 10;  // ok: Nonnull in true branch
    else
        *p2 = 20;  // error: Nullable in else branch
}
```

## 5. Null Check Patterns

In conditions of `if`/`while`/ternary, these patterns constitute null checks:

1. **Direct pointer**: `if (p)` / `while (s.p)`
2. **Logical operators**: `if (!p)` / `if (p && q)` / `if (p || q)`
3. **Explicit comparison**: `if (p != VOS_NULL_PTR)` / `if (VOS_NULL_PTR == p)`
4. **With assignment**: `if ((q = p) != VOS_NULL_PTR)` — only checks `q`
5. **In comma expression**: `if ((x, p != VOS_NULL_PTR))` — only checks last
6. **Parentheses**: any of above can be nested in parens

State updates:
- `if (e)` / `if (e != VOS_NULL_PTR)`: `e` is Nonnull in true branch
- `if (!e)` / `if (e == VOS_NULL_PTR)`: `e` is Nonnull in false/else branch
- `if (p && q)`: both Nonnull in true branch
- `if (!p || !q)`: both Nonnull in else branch

## 6. Assignment, Passing, and Return Rules

```c
// Cannot assign nullable value to Nonnull pointer:
int *BORROW p1 = VOS_NULL_PTR;          // error in safe zone
int *BORROW p2 = foo(&MUT local); // error if foo returns NULLABLE

// Cannot pass nullable argument to Nonnull parameter:
SAFE void bar(int *BORROW p) {}
bar(nullable_ptr);  // error

// Cannot return nullable from Nonnull return type:
SAFE int *BORROW return_nonnull(int *BORROW p) {
    int *BORROW NULLABLE q = VOS_NULL_PTR;
    return q;  // error
}
```

### Raw `const char*` parameters and C-string return types

Raw pointer parameters default to `NULLABLE`. Subscripting or dereferencing a nullable
pointer in a `SAFE` function is a compile error:

```c
// ERROR — s is NULLABLE by default; s[i] is a null-unsafe deref
SAFE size_t my_strlen(const char* s) {
    size_t n = 0;
    while (s[n]) { n++; }  // error: nullable pointer cannot be dereferenced
    return n;
}

// CORRECT — declare NONNULL; caller guarantees non-null at the call site
SAFE size_t my_strlen(const char* NONNULL s) {
    size_t n = 0;
    while (s[n]) { n++; }  // ok
    return n;
}
```

The same problem appears in the **return position** when a nullable return feeds a
`NONNULL` parameter:

```c
// Returns nullable by default
const char* mime_for_ext(const char* NONNULL ext);

// Parameter is NONNULL
SAFE Response make_response(String body, const char* NONNULL ct);

// ERROR — "cannot pass nullable pointer argument to nonnull parameter"
SAFE Response f(const char* NONNULL path) {
    return make_response(body, mime_for_ext(path));
}

// FIX — declare the return NONNULL when the function always returns a valid pointer
const char* NONNULL mime_for_ext(const char* NONNULL ext);
```

**Practical rule**: any `SAFE` function that subscripts a `const char*` parameter must
declare it `const char* NONNULL`. Any function whose return value is passed
unconditionally to a `NONNULL` parameter should declare its return `const char* NONNULL`
— provided it truly never returns null.

## 7. Type Casting

With `-nullability-check=all`, casting Nullable to Nonnull in non-safe zones is also checked:

```c
void foo() {
    int *p1 = VOS_NULL_PTR;
    int *p2 = (int *NONNULL)p1;   // error: nullable to nonnull cast
    int *OWNED p3 = (int *OWNED)p1; // error
}
```

After a null check, casting is allowed:

```c
void foo() {
    int *p1 = VOS_NULL_PTR;
    if (p1 != VOS_NULL_PTR) {
        int *NONNULL p2 = (int *NONNULL)p1;  // ok
        int *OWNED p3 = (int *OWNED)p1;       // ok
    }
}
```

## 8. Struct Members

```c
struct Data { int *BORROW NULLABLE value; };

SAFE void test(void) {
    int local = 10;
    // Init list: nullability inferred from initializer
    struct Data data1 = {.value = bar(&MUT local)};  // Nonnull
    *data1.value = 10;  // ok

    // Non-init-list: defaults to Nullable
    struct Data data2 = init_data(&MUT local);  // Nullable
    *data2.value = 10;  // error

    // Fix: reassign or null-check
    data2.value = bar(&MUT local);  // → Nonnull
    *data2.value = 10;               // ok

    if (data3.value != VOS_NULL_PTR)
        *data3.value = 10;           // ok
}
```

## 9. Compiler Options

`-nullability-check=<mode>`:

| Mode | Behavior |
|------|----------|
| `safeonly` (default) | Only check in `SAFE` zones |
| `all` | Check in all code (safe and non-safe) |

Without the option, behavior is equivalent to `-nullability-check=safeonly`.

> For borrowing and `BORROW NULLABLE`, see `bsc-borrowing` Skill
> For safe zones, see `bsc-safe-zone` Skill
