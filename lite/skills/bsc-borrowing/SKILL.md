---
name: bsc-borrowing
description: "BiSheng C borrowing. When you pass pointers without transferring ownership, use &BSC_CONST or &MUT, or design functions that read/mutate without consuming, use this Skill."
---

# BSC Borrowing (Lite)

## 1. Critical Rule

`BORROW` is a **pointer qualifier**, like `const`. It goes AFTER `*`, never before the type.

```c
int *BORROW p = &MUT x;              // CORRECT
BORROW int* p = ...;                   // WRONG — compile error
```

Pattern: `T *BORROW`. Never `BORROW T*`.

## 2. What `BORROW` Means

- `T *BORROW` is a pointer that **does NOT own** what it points to.
- Borrows are temporary — the original variable keeps ownership.
- Use borrows when a function needs to read or mutate a value but shouldn't consume it.

## 3. Two Kinds of Borrow

**Immutable borrow** — read-only access:
```c
const int *BORROW r = &BSC_CONST x;    // read-only borrow of x
int y = *r;                           // OK to read
*r = 5;                               // ERROR: can't write through const BORROW
```

**Mutable borrow** — read/write access:
```c
int *BORROW m = &MUT x;             // mutable borrow of x
*m = 5;                               // OK to write
```

Use `&BSC_CONST` to create an immutable borrow, `&MUT` for a mutable one. Never use plain `&` in `SAFE` code.

## 4. The One-Writer-Or-Many-Readers Rule

At any moment, a value can have:
- **Many immutable borrows** (all readers), OR
- **Exactly one mutable borrow** (one writer), OR
- **Neither** (just the owner)

Never both. Never two writers.

```c
int x = 10;
const int *BORROW r1 = &BSC_CONST x;
const int *BORROW r2 = &BSC_CONST x;   // OK: multiple readers
int val = *r1 + *r2;

int *BORROW w = &MUT x;             // ERROR: reader r1 still alive
```

Fix: let the immutable borrows end before starting a mutable one.

```c
{
    const int *BORROW r = &BSC_CONST x;
    int val = *r;
}   // r ends here
int *BORROW w = &MUT x;             // OK now
*w = 20;
```

## 5. Function Signatures With Borrows

```c
// Read-only function — takes const BORROW
SAFE size_t buffer_clen(const struct buffer *BORROW b);

// Mutating function — takes mut BORROW
SAFE void buffer_append_char(struct buffer *BORROW b, char c);

// Caller
struct buffer b = ...;                       // some constructed plain struct
size_t n = buffer_clen(&BSC_CONST b);        // immutable borrow
buffer_append_char(&MUT b, 'x');             // mutable borrow
```

## 6. Borrow Lifetime

A borrow must not outlive the value it points to:

```c
// WRONG — returning a borrow to a local
SAFE const int *BORROW bad(void) {
    int x = 42;
    return &BSC_CONST x;   // ERROR: x dies at scope exit
}

// OK — borrow comes from a parameter, lifetime tied to input
SAFE const int *BORROW get_field(const Node *BORROW n) {
    return &BSC_CONST n->value;
}
```

## 7. Borrowing From `OWNED`

```c
int *OWNED _Nullable p = SAFE_MEMALLOC(int);
if (p == VOS_NULL_PTR) return;
*p = 42;
const int *BORROW r = &BSC_CONST *p;     // borrow the (now-narrowed) pointee
int v = *r;
SAFE_FREE(p);                            // borrow r must have ended by now
```

## 8. Nullable Borrows

A `BORROW` may be nullable if absence is meaningful:

```c
SAFE const struct entry *BORROW _Nullable map_find(const struct map *BORROW m, int key);

const struct entry *BORROW _Nullable result = map_find(&BSC_CONST m, 42);
if (result != VOS_NULL_PTR) {
    use(result);
}
```

By default `T *BORROW` is non-null. Add `_Nullable` only when the function genuinely may not find a value.

## 9. Where `BORROW` Is NOT Allowed

- **Global / file-scope variables** — `int *BORROW g;` is rejected (`cannot be qualified by '_Borrow'`)
- **Transitively through struct fields** — a struct that contains a `BORROW` member cannot be:
  - a global variable (`struct S { int *BORROW p; } g;` → error: "indirectly contains `_Borrow`")
  - **a `*BORROW` parameter** (`SAFE void f(struct S *BORROW s)` → same "indirectly contains `_Borrow`" error)
  Because of this, putting `BORROW` inside a struct field is almost always a mistake — change the field to a raw pointer and use a function signature like `SAFE void f(struct S *BORROW s, const int *BORROW value)` instead.
- **Union members** — `union U { int *BORROW p; }` is rejected
- **Nested borrow on a pointer** — `int *BORROW *BORROW pp` is forbidden (`type of 'int *_Borrow' cannot be qualified by '_Borrow'`). For double-pointer borrows pick `int *BORROW *pp` (outer raw, inner borrow) or `int **BORROW pp` (outer borrow, inner raw)
- **`[]`, `++`, pointer arithmetic on plain `BORROW`** — use `T *BORROW_ARRAY` instead; that variant re-enables subscript and arithmetic

`BORROW` is only allowed on: function parameters, return types, local variables, and (rarely) struct fields that never escape to global/parameter scope.

## 10. Common Mistakes

**Plain `&` in `SAFE` code:**
```c
SAFE void f(void) {
    int x = 1;
    int *p = &x;                 // ERROR: plain & forbidden in SAFE
    int *BORROW p = &MUT x;    // OK
}
```

**Overlapping mut borrows:**
```c
int *BORROW w1 = &MUT x;
int *BORROW w2 = &MUT x;       // ERROR: w1 still live
```

**Outliving the owner:**
```c
const int *BORROW r;
{
    int local = 5;
    r = &BSC_CONST local;            // r borrows local
}
int v = *r;                       // ERROR: local is gone
```

**Mutable borrow while readers live:**
```c
const int *BORROW r = &BSC_CONST x;
int *BORROW w = &MUT x;         // ERROR: r still alive
```
