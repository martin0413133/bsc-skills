---
name: bsc-borrowing
description: "BiSheng C borrowing. When you need to understand BORROW pointers, &BSC_CONST (immutable borrow), &MUT (mutable borrow), borrow lifetime rules, freezing semantics, NLL (Non-Lexical Lifetimes), borrow type conversions, dereference/member access semantics, or borrow function signatures, use this Skill."
---

# BiSheng C Borrowing Skill

## Pick `BORROW`, Not `OWNED`, By Default for Pointer Parameters

A function that **reads or mutates** a value through a pointer but does **not
take ownership** must use `BORROW`, never `OWNED`.

- The function frees the pointer, transfers it onward, or stores it long-term → `T *OWNED`.
- The function only reads through the pointer → `const T *BORROW`.
- The function mutates *through* the pointer but does not free it → `T *BORROW`.
- The function does pointer arithmetic / iteration → raw `T *`.

`OWNED` parameters consume the caller's variable. Most C functions don't do
that. Defaulting to `OWNED` everywhere makes every call site a one-shot move
and forces ugly re-allocation patterns at the call sites — that's wrong.

For a translation context, follow the BSC migration workflow.

## CRITICAL: `BORROW` Syntax

**`BORROW` goes AFTER the `*`, not before the type.** It is a pointer qualifier.

```c
// CORRECT
const int *BORROW r = &BSC_CONST x;
int *BORROW mr = &MUT x;

// WRONG (does not compile)
BORROW int* r = &BSC_CONST x;
```

## 1. Overview

Temporary, non-owning references. The compiler enforces borrow rules at compile time — no dangling references, no aliased mutation.

## 2. Creating Borrows

```c
int x = 42;
const int *BORROW cr = &BSC_CONST x;   // immutable borrow — read only
int *BORROW mr = &MUT x;           // mutable borrow — read/write
```

From `OWNED` pointer: `&BSC_CONST *owned_ptr` or `&MUT *owned_ptr`.

`&MUT *p` / `&BSC_CONST *p` **do not evaluate `*p`** — they just rebind to the
object `p` points at. So `p` being null does **not** cause a dereference, and if
`p` is an `OWNED` pointer its ownership is **not** moved. (`p` may be a raw,
`OWNED`, or `BORROW` pointer.)

## 3. Semantics

| Type | Access | Aliasing |
|------|--------|----------|
| `const T *BORROW` | Read only | Multiple allowed simultaneously |
| `T *BORROW` | Read + Write | Exactly one at a time |

Mutable borrows implicitly convert to immutable: `T *BORROW` -> `const T *BORROW` (compiler inserts `&BSC_CONST *`). This works in declarations, assignments, function args, and returns.

## 4. Non-Lexical Lifetimes (NLL)

Borrow lifetimes use **NLL**: a borrow is active from its creation (or re-assignment) to its **last use**, NOT to the end of the lexical scope. NLL can be segmented — if a borrow variable is reassigned, it creates disjoint active ranges.

```c
void use(int *BORROW p) {}

void foo() {
    int local1 = 1, local2 = 2;
    int *BORROW p = &MUT local1;  // NLL segment 1 starts
    use(p);                          // NLL segment 1 ends (last use)
    // local1 is unfrozen here — p's borrow has ended
    local1 = 10;                     // OK: p is no longer active
    p = &MUT local2;                // NLL segment 2 starts (and ends — no further use)
}
```

Uses that extend NLL: function calls `use(p)`, `return p`, dereference `*p`, member access `p->field`, assignment `q = p`, re-borrow `&MUT *p` / `&BSC_CONST *p`, and type conversions of `p`. For a `BORROW _ArrayElem` pointer, subscript `p[i]`, pointer arithmetic (`p + n`, `p += n`, `++p`, …), and pointer subtraction `p - q` are uses too.

## 5. Rules

- **`BORROW` goes after the `*`**: write `int *BORROW`, NOT `BORROW int*`
- While **immutable borrow** active: original is read-only, no mutable borrows allowed
- While **mutable borrow** active: original is **frozen** — no reads, writes, moves, or borrows
- **Struct field borrows**: `&MUT e.field` freezes only **that field** (blocks whole-struct modification); other fields remain accessible. `&BSC_CONST e.field` puts the field into read-only state
- Borrow lifetime <= borrowed value's lifetime (compiler enforced)
- Cannot create borrow of a borrow: `int *BORROW *BORROW` is illegal
- Borrow variables must be initialized at declaration
- Cannot be global variables or union members
- `OWNED` and `BORROW` cannot coexist on same pointer: `int *OWNED BORROW` is illegal
- No indexing (`p[i]`) and no pointer arithmetic (`p + n`, `p++`) on **plain** borrow pointers. For an array-element borrow, use `BORROW _ArrayElem` (see §12) — that variant supports `[]`, `+`, `-`, `+=`, `-=`, `++`, `--`
- Cannot use `BORROW` pointer type as a generic type argument
- Traits and generics are not used in this migration; borrow rules apply only to plain pointers
- Cannot take borrow of a struct that itself contains borrow members
- Globals: in safe zones, only immutable borrows (`&BSC_CONST`) allowed; no mutable borrows of globals
- String literals: `&MUT "hello"` is forbidden; `&MUT * "hello"` is forbidden

### Reassignment rules
- Reassignment of a borrow variable requires the same type and the new source must have a lifetime >= the borrow variable's remaining lifetime

## 6. Dereference and Member Access

### Dereference (`*p`)
| Operation | Immutable borrow | Mutable borrow (T is Copy) | Mutable borrow (T is Move) |
|-----------|-----------------|---------------------------|---------------------------|
| Read `*p` | OK | OK | OK |
| Assign to `*p` | Error | OK | Error (cannot move-assign) |

### Member access (`p->field`)
- Immutable borrow: can read fields, cannot modify
- Mutable borrow: can read and modify fields (for Copy types)
- Immutable borrow cannot call mutable methods (`T *BORROW this` methods)

## 7. Type Conversions

- **Trait upcasting**: explicit cast required; no implicit downcasting from trait to concrete
- **`T *BORROW` → `void *BORROW`**: **implicit** when `T` is a trivial data type (no pointer fields, no `OWNED` fields); otherwise the conversion is **forbidden**, even with an explicit cast
  ```c
  struct S { int *ptr; };
  int a = 0; struct S s = {.ptr = VOS_NULL_PTR};
  SAFE {
      int *BORROW p1 = &MUT a;
      void *BORROW p2 = p1;                       // ok: int is trivial
      struct S *BORROW p3 = &MUT s;
      void *BORROW p4 = (void *BORROW)p3;        // error: S has pointer field
  }
  ```
- **`void *BORROW` → `T *BORROW`**: implicit conversion **forbidden**; explicit cast must be in `UNSAFE`
- **Between `BORROW` and raw pointer**: forbidden in `SAFE` zones; outside `SAFE`, casts go through the raw `T *` intermediate, never directly
- **Between `OWNED` and `BORROW`**: C-style casts in either direction are **forbidden**
- **Between mutable and immutable borrows**: explicit cast is forbidden. Mutable→immutable is implicit (compiler inserts `&BSC_CONST *`); the reverse is never allowed
- **`T *BORROW _ArrayElem` → `T *BORROW`**: allowed as an implicit conversion (equivalent to "re-borrow at the current element, dropping array-iteration semantics"). The reverse `T *BORROW` → `T *BORROW _ArrayElem` is forbidden
- **Implicit `_Bool` conversion**: `BORROW _Nullable` pointers can be used in conditions

## 8. Additional Rules

- Borrow pointers can be used in `if`/`while`/`do-while`/`for`/ternary conditions, but **NOT** in `switch`
- Forbidden operators on **plain** borrow pointers: `-`, `~`, `[]`, `++`, `--`, `*`(arithmetic), `/`, `%`, `&`(bitwise), `|`, `<<`, `>>`, binary `+`, binary `-`. `BORROW _ArrayElem` re-enables `[]`, binary `+`/`-`, `+=`/`-=`, `++`/`--` (see §12). The rest stay forbidden
- Comparison (`==`, `!=`, `<`, `<=`, `>`, `>=`) is allowed between same-typed borrows. Top-level `const`/`volatile`/`restrict` on the pointee are ignored when comparing — `int *BORROW` and `const int *BORROW` are comparable
- `sizeof(T *BORROW) == sizeof(T *)` and the same for `_Alignof`. `BORROW _ArrayElem` has the same size/alignment as `T *`
- String literals auto-borrow to `const char *BORROW` when passed to a `const char *BORROW` parameter (compiler inserts `&BSC_CONST *`)

## 9. Function Signatures

```c
struct vec {
    int *OWNED_ARRAY _Nullable items;
    size_t len;
    size_t cap;
};

// Read-only access
SAFE int vec_len(const struct vec *BORROW v) {
    return (int)v->len;
}

// Mutable access
SAFE void vec_push(struct vec *BORROW v, int value) { /* ... */ }

// Return borrow — lifetime tied to input borrow
SAFE int *BORROW vec_first(struct vec *BORROW v) { /* ... */ }
```

- If return is `BORROW` and one param is `BORROW`: return lifetime = param lifetime
- If multiple `BORROW` params: return lifetime = union of all param lifetimes
- If no `BORROW` params but return is `BORROW`: **compile error** — borrow return requires at least one borrow parameter

## 10. Design Patterns

These idioms come up repeatedly when the borrow checker rejects "obvious" C-style code.

### 10.1 Iterative traversal → convert to recursion

**Problem:** You want to walk a linked structure via a while-loop, reassigning a cursor
at each step. The borrow checker forbids this because step N+1's borrow is derived from
step N's borrow, and reassignment invalidates the chain.

```c
// WRONG — cannot reassign `current` while borrows live through it
SAFE struct node *BORROW walk(struct node *BORROW root, const struct path *BORROW p) {
    struct node *BORROW current = root;
    for (size_t i = 0; i < path_length(p); i++) {
        current = node_child(current, i);  // reassignment conflicts with derived borrow
    }
    return current;
}
```

**Fix:** convert to tail-recursion. Each recursive call has its own fresh stack frame,
so the borrow chain stays linear.

```c
SAFE static struct node *BORROW walk_rec(struct node *BORROW current,
                                          const struct path *BORROW p,
                                          size_t i) {
    if (i >= path_length(p)) { return current; }
    return walk_rec(node_child(current, i), p, i + 1);
}
SAFE struct node *BORROW walk(struct node *BORROW root, const struct path *BORROW p) {
    return walk_rec(root, p, 0);
}
```

The compiler typically optimizes tail-recursion back into a loop at `-O1` and above, so
there's no runtime cost. This pattern was necessary for BSC's `path_get_value` in parson.

### 10.2 Chain calls, don't name intermediate borrows

**Problem:** Extracting an intermediate value into a named variable can extend its
borrow past where you want.

```c
// Potentially awkward — `obj` borrows from `val` through the whole block
struct object *BORROW obj = value_get_object(&MUT val);
object_set_string(obj, name, value);
// ... lots of code ...
// any other borrow of `val` conflicts with `obj`
```

**Fix:** when a borrow is used in only one call, chain it:

```c
object_set_string(value_get_object(&MUT val), name, value);
// no named borrow — no lifetime extension
```

Name a borrow only when you use it multiple times; otherwise let it be a transient.

### 10.3 Scope the borrow tightly

If you must name a borrow but don't need it for the whole function, wrap it in a
block so its lifetime ends explicitly:

```c
{
    struct object *BORROW obj = value_get_object(&MUT val);
    object_set_string(obj, name, value);
}   // <-- `obj` released here
value_validate(&MUT val, &MUT schema);   // now free to mut-borrow `val` again
```

### 10.4 Extract the work, not the borrow

**Problem:** you need data from the borrow but also need the borrowee freely afterwards.

```c
// WRONG — `key` transitively extends `parent`'s borrow
const char *BORROW key = parent_get_name(parent, 0);
parent_set_value(parent, key, /* ... */);   // mut-borrow conflicts with key
```

**Fix:** copy the data you need, drop the borrow, then do the mutation.

```c
char *OWNED key_owned = VOS_NULL_PTR;
{
    const char *BORROW key = parent_get_name(parent, 0);
    key_owned = copy_string(key);   // returns char *OWNED
}
parent_set_value(parent, key_owned, /* ... */);   // parent is free again
SAFE_FREE(key_owned);
```

## 11. Complete Example

```c
#include <stdio.h>

void printValue(const int *BORROW ref) {
    printf("value = %d\n", *ref);
}

void doubleValue(int *BORROW ref) {
    *ref = *ref * 2;
}

const int *BORROW getFirst(const int *BORROW arr, int len) {
    return arr;
}

int main() {
    int x = 21;

    // Immutable borrow
    const int *BORROW cr = &BSC_CONST x;
    printValue(cr);
    printValue(&BSC_CONST x);   // inline borrow

    // Mutable borrow
    int *BORROW mr = &MUT x;
    doubleValue(mr);
    // NLL: mr's lifetime ended at last use (doubleValue call)
    printf("x = %d\n", x);  // OK: x is no longer frozen

    // Multiple immutable borrows are OK
    const int *BORROW r1 = &BSC_CONST x;
    const int *BORROW r2 = &BSC_CONST x;
    printf("r1=%d, r2=%d\n", *r1, *r2);

    // Struct field borrows — only the borrowed field is frozen
    struct Point { int x; int y; };
    struct Point p = {.x = 10, .y = 20};
    int *BORROW px = &MUT p.x;  // only p.x is frozen
    p.y = 30;                      // OK: p.y is a different field
    *px = 50;
    // px NLL ends here (last use above)

    // Mutable-to-immutable implicit conversion
    int val = 5;
    int *BORROW mp = &MUT val;
    const int *BORROW ip = mp;  // OK: implicit conversion

    // String literal auto-borrow
    void print_str(const char *BORROW s);
    print_str("hello");  // compiler auto-inserts &BSC_CONST *

    return 0;
}
```

## 12. `BORROW _ArrayElem`: Borrowing Into Arrays

Taking the address of an array element with `&MUT arr[i]` or `&BSC_CONST arr[i]`
yields a `BORROW _ArrayElem` pointer. This is a borrow that **remembers it
points into an array**, so subscript and arithmetic are allowed on it (unlike
plain `BORROW`).

```c
SAFE int foo(void) {
    int arr[4] = {1, 2, 3, 4};
    int *BORROW _ArrayElem p = &MUT arr[0];
    p = p + 1;            // ok: BORROW _ArrayElem supports +
    p += 1;               // ok: +=
    ++p;                  // ok: ++
    int x = p[0];         // ok: subscript

    int *BORROW q = p;   // ok: implicit downgrade to plain borrow
    // q + 1;             // error: plain borrow forbids arithmetic
    // q[0];              // error: plain borrow forbids subscript
    return x;
}
```

Rules specific to `BORROW _ArrayElem`:

- Allowed operators: `[]`, binary `+`, `-`, `+=`, `-=`, `++`, `--`. All other
  plain-`BORROW` restrictions still apply (no `*` arithmetic, no bitwise, etc.).
- **Arithmetic produces a reborrow.** `p2 = p1 + 5` is treated as `&MUT p1[5]`:
  `p2` borrows the same array, so `p1` is **frozen** until `p2`'s lifetime ends.
- **Pointer subtraction** between two same-type `BORROW _ArrayElem` pointers is
  allowed and yields the element distance: `int n = p2 - p1;`. (Comparison
  carries over from plain `BORROW` — see §8 — so `while (p <= end)` works.)
- Multiple `[]`/`*` accesses through the **same** `BORROW _ArrayElem` in one
  statement (e.g. `p[0] = p[1] + p[2];`) are all counted as uses of `p` itself —
  no temporary borrow is created, so this does not trip the borrow checker.
- **Implicit downgrade** `T *BORROW _ArrayElem` → `T *BORROW` is allowed
  (equivalent to "take a fresh plain borrow at the current element"). The
  reverse explicit cast is **forbidden**.
- For mixed `SAFE`/`UNSAFE` declarations, `BORROW _ArrayElem` is a single
  qualifier unit — a `SAFE` redeclaration may add `BORROW _ArrayElem` to a
  bare-pointer `UNSAFE` parameter, but cannot swap between `BORROW` and
  `BORROW _ArrayElem` once one is declared.
- `sizeof(T *BORROW _ArrayElem) == sizeof(T *)`.

### 12.1 Array decay to borrow pointers

Besides `&MUT arr[i]`, a `BORROW _ArrayElem` (or plain `BORROW`) can also be
produced by **array decay**. In assignment, argument passing, and return, an
array with element type `T` decays to whichever of these the target type asks
for, instead of decaying to a raw pointer:

- `T *BORROW _ArrayElem` / `const T *BORROW _ArrayElem`
- `T *BORROW` / `const T *BORROW`
- `void *BORROW` / `const void *BORROW` — in a safe zone requires `T` to be `is_trivial_data`
- `void *BORROW _ArrayElem` / `const void *BORROW _ArrayElem` — same `is_trivial_data` requirement

Any other target type makes the array decay to raw `T *`, exactly as in C.
Decaying to a borrow is treated as `&MUT arr[0]` / `&BSC_CONST arr[0]`, so normal
borrow-check rules apply.

```c
void take_elem(int *BORROW _ArrayElem p);
void take_borrow(int *BORROW p);

SAFE void foo(void) {
    int arr[4] = {1, 2, 3, 4};
    take_elem(arr);              // ok: decays to int *BORROW _ArrayElem
    take_borrow(arr);           // ok: decays to int *BORROW
    void *BORROW vp = arr;     // ok: int is is_trivial_data
}
```

Except for the operators above and these conversion rules, **everything else
that applies to plain `BORROW` (lifetime, freezing, NLL, nullability,
type-compatibility, no-borrow-of-borrow, etc.) applies identically to
`BORROW _ArrayElem`**. Most of the time you only see this type implicitly via
`&MUT arr[i]` and immediately bind it to a plain `BORROW`; name it explicitly
only when you need to subscript or step.

> For safe zones that require borrows, see `bsc-safe-zone` Skill
> For nullability with borrows, see `bsc-nullability` Skill
