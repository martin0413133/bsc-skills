---
name: bsc-safe-zone
description: "BiSheng C safe zones. When you write SAFE functions, UNSAFE escape blocks, or decide where the safety boundary goes, use this Skill."
---

# BSC Safe Zones (Lite)

## 1. What `SAFE` and `UNSAFE` Mean

- `SAFE` = compiler enforces memory safety (ownership, borrow checking, nullability).
- `UNSAFE` = standard C behavior, no extra checking.
- **Default context is `UNSAFE`.** You opt in to safety with `SAFE`.

```c
SAFE int add(int a, int b) { return a + b; }       // safety-checked
void plain(void) { int x = 5; }                      // default UNSAFE
```

## 2. Rules Inside `SAFE` Code

**Plain `&` is forbidden — use `&BSC_CONST` or `&MUT`:**
```c
SAFE void f(void) {
    int x = 1;
    int *p = &x;                 // ERROR
    int *BORROW p = &MUT x;    // OK
}
```

**Raw pointer dereference is forbidden:**
```c
SAFE void f(int *raw) {
    int v = *raw;                // ERROR: can't deref raw pointer
}
SAFE void g(const int *BORROW b) {
    int v = *b;                  // OK: BORROW deref is safe
}
```

**Use `VOS_NULL_PTR`, not `NULL`:**
```c
SAFE void f(void) {
    int *OWNED _Nullable p = NULL;       // ERROR
    int *OWNED _Nullable p = VOS_NULL_PTR;    // OK
}
```

**Pointer variables must be initialized:**
```c
SAFE {
    int *OWNED _Nullable p = VOS_NULL_PTR;    // OK
    int *OWNED p;                         // ERROR: must initialize
}
```

**No casts between different pointer types:**
```c
SAFE {
    int *OWNED a = ...;
    char *OWNED b = (char *OWNED)a;    // ERROR: different pointed-to types
}
```

**Mutable `static` inside `SAFE` bodies needs a per-declaration `UNSAFE`:**
```c
SAFE void f(void) {
    static int *p = (int*)0;                  // ERROR: "defining mutable global
                                              // variables is not allowed within
                                              // the safe zone"
    UNSAFE static int *p = (int*)0;           // OK: per-declaration UNSAFE
    UNSAFE static int *OWNED q = nullptr;     // OK: same
    static const int K = 1;                   // OK: const doesn't need UNSAFE
}
```
You do NOT need to convert the whole function to `UNSAFE`. The `UNSAFE` single-statement form (`UNSAFE static T x = ...;`) is enough. Reads / writes of that variable still need an `UNSAFE { ... }` block. Concurrency and reentrancy safety become your responsibility after `UNSAFE`.

## 3. `UNSAFE` Escape Blocks

When you need a C operation inside a `SAFE` function, wrap it in `UNSAFE { ... }`:

```c
SAFE void f(const int *BORROW v) {
    UNSAFE { printf("%d\n", *v); }      // printf is variadic, needs UNSAFE
}
```

Three forms:
```c
UNSAFE { ... }              // block
UNSAFE int x = 1;           // statement
char c = UNSAFE((char)n);   // expression
```

## 4. Design Principle — Keep `UNSAFE` Small

**Make the `SAFE` interface wide, the `UNSAFE` surface tiny.**

```c
// GOOD — function is SAFE, only the one unsafe line is wrapped
SAFE char *OWNED dup_cstr(const char *s) {
    UNSAFE {
        size_t n = strlen(s) + 1;
        return __take_from_raw((char*)memcpy(malloc(n), s, n));
    }
}

// BAD — whole function is UNSAFE just for one wrapping
UNSAFE char *OWNED dup_cstr(const char *s) {
    size_t n = strlen(s) + 1;
    return __take_from_raw((char*)memcpy(malloc(n), s, n));
}
```

Once a function is `UNSAFE`, every caller must also be `UNSAFE` or wrap the call — the cost spreads. Keep the boundary shallow.

## 5. Pointer Conversion Rules

| Conversion | In `SAFE` |
|---|---|
| `T *BORROW` → `void *BORROW` | OK (implicit) |
| `void *BORROW` → `T *BORROW` | Requires `UNSAFE(expr)` cast |
| `T *OWNED` → `void *OWNED` | OK (explicit cast) |
| `T *OWNED` → raw `T *` | Forbidden (use `__move_to_raw` via `UNSAFE`) |
| `T *BORROW` → raw `T *` | Forbidden |
| Cast between two different `T *BORROW` types | Forbidden |

## 6. The Void-Borrow Two-Step Cast

To cast between two unrelated `BORROW` pointer types (e.g. in a vtable trampoline), go through `void *BORROW`:

```c
// Goal: cast public_t *BORROW to private_t *BORROW
private_t *BORROW _Nonnull this = UNSAFE(
    (private_t *BORROW _Nonnull)(void *BORROW _Nonnull)self);
```

- `public_t *BORROW → void *BORROW` — implicit, allowed in `SAFE`
- `void *BORROW → private_t *BORROW` — explicit, requires `UNSAFE(expr)`

## 7. When You Legitimately Need `UNSAFE`

- Calling C library functions (e.g. `printf`, `memcpy`, `fopen`)
- Raw pointer arithmetic
- Casting between unrelated pointer types
- FFI boundaries (transferring ownership to/from C code)

Not legitimate uses:
- "Getting rid of an error you don't understand" — investigate first
- Skipping nullability checks out of convenience

## 8. Common Mistakes

**Forgetting `VOS_NULL_PTR`:**
```c
SAFE void f(void) {
    int *OWNED _Nullable p = NULL;       // ERROR
    int *OWNED _Nullable p = VOS_NULL_PTR;    // OK
}
```

**Plain `&` in `SAFE`:**
```c
SAFE void f(int x) {
    int *p = &x;                          // ERROR
    int *BORROW p = &MUT x;             // OK
}
```

**Whole function marked `UNSAFE` unnecessarily:**
```c
UNSAFE void process(const int *BORROW v) {
    UNSAFE { printf("%d", *v); }         // Inner UNSAFE was needed — but
}                                          // the function didn't have to be UNSAFE.
                                          // Mark it SAFE instead.
```
