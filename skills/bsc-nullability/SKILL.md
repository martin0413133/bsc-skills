---
name: bsc-nullability
description: "BiSheng C non-null pointers and nullability. When you need to understand _Nullable, _Nonnull, VOS_NULL_PTR, null-safety checking, pointer nullability tracking, null check patterns, or -nullability-check compiler option, use this Skill."
---

# BiSheng C Nullability Skill

## 1. Overview

BSC tracks pointer nullability at compile time. The compiler prevents dereferencing or accessing members through pointers that may be null.

- `_Nonnull` — pointer guaranteed non-null (default for `OWNED` and `BORROW`)
- `_Nullable` — pointer may be null (default for raw pointers)
- `VOS_NULL_PTR` — null pointer literal (replaces `NULL` in safe zones)

## 2. Default Nullability

| Pointer kind | Default | Override |
|-------------|---------|----------|
| Raw pointer (`int *`) | Nullable | `int *_Nonnull` |
| `OWNED` pointer (`int *OWNED`) | Nonnull | `int *OWNED _Nullable` |
| `BORROW` pointer (`int *BORROW`) | Nonnull | `int *BORROW _Nullable` |

```c
// Nullable pointers:
int *_Nullable p1 = VOS_NULL_PTR;
int *BORROW _Nullable p2 = VOS_NULL_PTR;
int *OWNED _Nullable p3 = VOS_NULL_PTR;
int *p4 = VOS_NULL_PTR;                    // raw pointer is Nullable by default

// Nonnull pointers:
int *_Nonnull p5 = &a;
int *BORROW p6 = &MUT a;           // BORROW is Nonnull by default
int *OWNED _Nullable p7 = SAFE_MEMALLOC(int); // SAFE_MEMALLOC returns _Nullable
```

## 3. Trackable Pointers

The compiler can track nullability only for pointers that:
1. Are **lvalues** (have a memory address)
2. Are **not** `volatile`
3. Are **not** obtained through array subscript (`[]`)

```c
SAFE void test(int *BORROW _Nullable p, int *BORROW _Nullable volatile vp) {
    int *BORROW _Nullable q = VOS_NULL_PTR;
    int *BORROW _Nullable arr[2] = {VOS_NULL_PTR, &MUT local};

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
SAFE void use_untrackable(int *BORROW _Nullable p, int *BORROW _Nullable arr[]) {
    int *BORROW _Nullable t1 = identity(p);  // trackable temp
    if (t1 != VOS_NULL_PTR) { *t1 = 3; }           // ok

    int *BORROW _Nullable t3 = arr[1];       // trackable temp
    if (t3 != VOS_NULL_PTR) { *t3 = 5; }           // ok
}
```

The temp must be a local variable — not a struct member, not another array
element. This is the recommended pattern whenever you face an untrackable
nullable pointer.

## 4. Nullability State Changes

For **Nullable-marked** pointers: state changes as you narrow. After a successful null-check inside an `if`, the pointer is treated as Nonnull; the other branch keeps it as null. This narrowing is what makes `_Nullable` workable in safe zones:

```c
SAFE int test(void) {
    int *OWNED _Nullable a = SAFE_MEMALLOC(int);  // _Nullable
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
    int *BORROW _Nullable p1 = VOS_NULL_PTR;    // Nullable
    *p1 = 10;                                // error!

    int local = 10;
    p1 = &MUT local;                        // → Nonnull (non-null assignment)
    *p1 = 20;                                // ok

    p1 = foo(&MUT local);                   // → Nullable (foo returns _Nullable)
    *p1 = 20;                                // error!

    p1 = bar(&MUT local);                   // → Nonnull (bar returns Nonnull)
    *p1 = 20;                                // ok

    int *BORROW _Nullable p2 = foo(&MUT local);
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
int *BORROW p2 = foo(&MUT local); // error if foo returns _Nullable

// Cannot pass nullable argument to Nonnull parameter:
SAFE void bar(int *BORROW p) {}
bar(nullable_ptr);  // error

// Cannot return nullable from Nonnull return type:
SAFE int *BORROW return_nonnull(int *BORROW p) {
    int *BORROW _Nullable q = VOS_NULL_PTR;
    return q;  // error
}
```

### Raw `const char*` parameters and C-string return types

Raw pointer parameters default to `_Nullable`. Subscripting or dereferencing a nullable
pointer in a `SAFE` function is a compile error:

```c
// ERROR — s is _Nullable by default; s[i] is a null-unsafe deref
SAFE size_t my_strlen(const char* s) {
    size_t n = 0;
    while (s[n]) { n++; }  // error: nullable pointer cannot be dereferenced
    return n;
}

// CORRECT — declare _Nonnull; caller guarantees non-null at the call site
SAFE size_t my_strlen(const char* _Nonnull s) {
    size_t n = 0;
    while (s[n]) { n++; }  // ok
    return n;
}
```

The same problem appears in the **return position** when a nullable return feeds a
`_Nonnull` parameter:

```c
// Returns nullable by default
const char* mime_for_ext(const char* _Nonnull ext);

// Parameter is _Nonnull
SAFE Response make_response(String body, const char* _Nonnull ct);

// ERROR — "cannot pass nullable pointer argument to nonnull parameter"
SAFE Response f(const char* _Nonnull path) {
    return make_response(body, mime_for_ext(path));
}

// FIX — declare the return _Nonnull when the function always returns a valid pointer
const char* _Nonnull mime_for_ext(const char* _Nonnull ext);
```

**Practical rule**: any `SAFE` function that subscripts a `const char*` parameter must
declare it `const char* _Nonnull`. Any function whose return value is passed
unconditionally to a `_Nonnull` parameter should declare its return `const char* _Nonnull`
— provided it truly never returns null.

## 7. Type Casting

With `-nullability-check=all`, casting Nullable to Nonnull in non-safe zones is also checked:

```c
void foo() {
    int *p1 = VOS_NULL_PTR;
    int *p2 = (int *_Nonnull)p1;   // error: nullable to nonnull cast
    int *OWNED p3 = (int *OWNED)p1; // error
}
```

After a null check, casting is allowed:

```c
void foo() {
    int *p1 = VOS_NULL_PTR;
    if (p1 != VOS_NULL_PTR) {
        int *_Nonnull p2 = (int *_Nonnull)p1;  // ok
        int *OWNED p3 = (int *OWNED)p1;       // ok
    }
}
```

## 8. Struct Members

```c
struct Data { int *BORROW _Nullable value; };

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

> For borrowing and `BORROW _Nullable`, see `bsc-borrowing` Skill
> For safe zones, see `bsc-safe-zone` Skill
