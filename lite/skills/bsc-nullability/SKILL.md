---
name: bsc-nullability
description: "BiSheng C nullability. When you use _Nullable or _Nonnull, handle null pointers, or decide whether an API can accept/return null, use this Skill."
---

# BSC Nullability (Lite)

## 1. Critical Rule

`_Nullable` and `_Nonnull` are **pointer qualifiers**, like `const`. They go AFTER `*`, never before the type.

```c
int *OWNED _Nullable p = VOS_NULL_PTR;     // CORRECT
_Nullable int *p = VOS_NULL_PTR;             // WRONG
```

## 2. Defaults

| Pointer kind | Default |
|---|---|
| `T *OWNED` | `_Nonnull` |
| `T *BORROW` | `_Nonnull` |
| Raw `T *` | `_Nullable` |

So `T *OWNED` cannot be null unless you explicitly add `_Nullable`:

```c
int *OWNED p = VOS_NULL_PTR;                      // ERROR: OWNED is non-null
int *OWNED _Nullable p = VOS_NULL_PTR;            // OK
```

## 3. When to Use `_Nullable`

Reach for `_Nullable` only when **absence is meaningful**:

- Allocation may fail: `T *OWNED _Nullable try_alloc(size_t n)`
- Lookup may miss: `T *BORROW _Nullable find(Map *BORROW m, Key k)`
- Cleanup paths where a pointer may not have been set
- Struct fields that are legitimately optional

Don't use `_Nullable` "just in case" — it forces every caller to null-check. Default to `_Nonnull`.

## 4. Null Literal

Use `VOS_NULL_PTR`, not `NULL`, in BSC code. `NULL` is forbidden in `SAFE` zones.

```c
int *OWNED _Nullable p = VOS_NULL_PTR;    // OK
int *OWNED _Nullable p = NULL;       // ERROR in SAFE
```

## 5. Null-Checking Pattern

You must null-check a `_Nullable` pointer before dereferencing:

```c
SAFE void process(const Node *BORROW _Nullable n) {
    if (n == VOS_NULL_PTR) return;
    // After this point, the compiler knows n is non-null
    int v = n->value;              // OK
}
```

Using `!=` / `==` with `VOS_NULL_PTR` tells the compiler the pointer is definitely non-null after the check.

## 6. Common Patterns

**Allocation that may fail:**
```c
UNSAFE {
    char *OWNED _Nullable buf = (char *OWNED _Nullable)malloc(size);
    if (buf == VOS_NULL_PTR) {
        return -1;
    }
    // buf is now known non-null
    use(buf);
    SAFE_FREE(buf);
}
```

**Optional struct field:**
```c
struct Cache {
    size_t capacity;
    struct Entry *OWNED _Nullable active;    // may or may not be populated
};
```

**Lookup returning absent:**
```c
SAFE const struct Entry *BORROW _Nullable lookup(
    const struct Map *BORROW m, int k);

const Entry *BORROW _Nullable e = lookup(&BSC_CONST m, key);
if (e != VOS_NULL_PTR) {
    use(*e);
}
```

## 7. Changing Nullability Is a Breaking Change

Adding or removing `_Nullable` on an existing API is a **breaking change** for every caller:
- Removing `_Nullable` means callers that passed null now fail to compile.
- Adding `_Nullable` means callers must now null-check before deref.

Decide nullability at design time, not later.

## 8. Free Accepts `_Nullable`

`SAFE_FREE` / `SAFE_FREE_ARR` — the project's dual-compile macros — wrap a `bsc_free` that already accepts `_Nullable OWNED`, so they are safe to call on a possibly-null pointer:

```c
int *OWNED _Nullable p = maybe_alloc();
SAFE_FREE(p);    // OK even if p is null; macro internalises the cast
```

If you must call the underlying BSC primitive directly (BSC-only TU, e.g. inside `bsc_compat.h`), the cast `(void *_Nullable OWNED)p` is required: if the source is `_Nullable`, the cast must preserve it — narrowing to `_Nonnull` is a type error.

## 9. Common Mistakes

**Assigning null to non-null `OWNED`:**
```c
int *OWNED p = VOS_NULL_PTR;                 // ERROR
int *OWNED _Nullable p = VOS_NULL_PTR;       // OK
```

**Using `NULL`:**
```c
int *OWNED _Nullable p = NULL;          // ERROR in SAFE
int *OWNED _Nullable p = VOS_NULL_PTR;       // OK
```

**Dereferencing without checking:**
```c
SAFE void f(Node *BORROW _Nullable n) {
    int v = n->value;                     // ERROR: n may be null
    if (n != VOS_NULL_PTR) {
        int v = n->value;                 // OK after check
    }
}
```

**Defaulting to `_Nullable` without reason:**
```c
// BAD — caller has to null-check for no reason
SAFE void render(const Frame *BORROW _Nullable f);

// GOOD — non-null default, caller doesn't null-check
SAFE void render(const Frame *BORROW f);
```
