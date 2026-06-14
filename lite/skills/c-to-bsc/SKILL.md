---
name: c-to-bsc
description: "BiSheng C translation from C. When you translate C code to BSC, add ownership annotations, or migrate a C project to BSC, you MUST use this Skill first. This lite version keeps .c/.h file extensions and uses -x bsc to compile."
---

# C to BSC Translation (Lite — Keep `.c`/`.h` Extensions)

## Core Approach — Change as Little as Possible

**Change the C codebase as little as you can.** Only ADD BSC ownership annotations. Change anything else only if the compiler genuinely requires it.

- Keep `.c`/`.h` extensions; compile with `clang -x bsc file.c` (or `-xbsc`, both work).
- The one new include you typically need: `#include "bsc_compat.h"` (the project's dual-compile shim) — gives you `SAFE_MEMALLOC`/`SAFE_FREE` and the `OWNED`/`BORROW`/`SAFE`/`UNSAFE` aliases. Do NOT include `bishengc_safety.hbs` directly: its `safe_malloc<T>` / `safe_free` are BSC-only generics and break dual compilation.

## TOP RULE: Safe by Default — `UNSAFE` is Compiler-Driven

**Mark every function `SAFE`. Write every body as if it were `SAFE`. Add `UNSAFE` ONLY where the compiler reports an error you cannot fix any other way.**

Workflow:

1. Annotate the function `SAFE`; translate the body with no `UNSAFE`.
2. Compile. For each diagnostic, first try to fix it **without** `UNSAFE` — convert `&` to `&BSC_CONST`/`&MUT`, swap raw `malloc`/`free` for `SAFE_MEMALLOC`/`SAFE_FREE`, fix `OWNED`/`BORROW`/`_Nullable` annotations, restructure the line.
3. Only when no `SAFE`-zone form works (variadic `printf`, raw pointer arithmetic, FFI, raw subscripting), wrap the **single offending statement** in `UNSAFE stmt;` (no braces) or `UNSAFE { ... }` (smallest block).
4. Re-compile and repeat.

Forbidden: marking the whole function `UNSAFE` for one bad line; wrapping multiple lines when one triggered the error; adding `UNSAFE` pre-emptively before compiling; using `UNSAFE` to escape borrow-checker errors (fix the annotations instead).

## TOP RULE 2: Every Pointer in a Function Signature MUST Be Annotated

**No bare `T *` in any parameter or return type.** Every pointer in a function declaration / definition / parameter list must carry `OWNED` or `BORROW`, OR fall into one of four narrow raw cases: output double-pointer (`T **out`), function pointer, opaque cast intermediary, or arithmetic cursor.

Decision tree:

1. Function frees / transfers / stores → `T *OWNED`.
2. Function only reads → `const T *BORROW`.
3. Function mutates but does not free → `T *BORROW`.
4. None of the above → re-read the body and the call sites; do NOT leave bare `T *` as a placeholder.

The annotation MUST match between the `.h` declaration and the `.c` definition. A bare-`T*` declaration with an annotated definition (or vice versa) is a bug.

```c
// WRONG — bare T*, ownership unspecified
Node *find(Container *c, int id);
void enqueue(Container *c, Node *item);

// CORRECT
const Node *BORROW find(const Container *BORROW c, int id);
void enqueue(Container *BORROW c, Node *OWNED item);
```

## Step 1: Default to `SAFE`; Keep `UNSAFE` Minimal

This is the TOP RULE applied per function. Default the signature to `SAFE`. Compile. Wrap only the lines the compiler rejects in `UNSAFE { ... }` (or `UNSAFE stmt;`).

**`UNSAFE` is contagious**: an `UNSAFE` function forces every caller to also be in `UNSAFE` context. Don't mark a whole function `UNSAFE` to avoid wrapping one line. A function with an `UNSAFE { ... }` block inside is **still `SAFE`** — that is the whole point.

```c
// GOOD — interface SAFE, only the unsafe op is wrapped
SAFE void log_value(const int *BORROW v) {
    UNSAFE { printf("%d\n", *v); }
}

// BAD — whole function UNSAFE for one line
UNSAFE void log_value(const int *BORROW v) {
    printf("%d\n", *v);
}
```

## Step 2: Classify Every Pointer

For every pointer in the code, decide which category it belongs in:

**A — Owned** (`T *OWNED`): the code frees it, or it came from `malloc`/`calloc`/`strdup`.

**B — Borrowed** (`T *BORROW`): it aliases someone else's allocation; the code does NOT free it.

**C — Raw** (plain `T *`): interior pointer, iterator, pointer arithmetic result.

**Rule of thumb**: if a pointer touches `malloc`/`free`, it is almost always Category A.

## Step 3: Replace `malloc`/`free`

```c
// BEFORE (C)
Node *n = (Node*)malloc(sizeof(Node));
free(n);

// AFTER (BSC, dual-compile via bsc_compat.h)
#include "bsc_compat.h"

Node *OWNED n = SAFE_MEMALLOC(Node);  /* or SAFE_CALLOC(Node) if you need zeroing */
SAFE_FREE(n);
```

For variable-size allocations or `strdup`, use raw `malloc` inside `UNSAFE`, then convert to `OWNED` with `__take_from_raw`. **Direct `(T *OWNED)malloc(...)` C casts are forbidden everywhere** — even inside `UNSAFE` — per compiler rule. You MUST use the builtins:

```c
UNSAFE {
    char *raw = (char *)malloc(length + 1);
    if (raw == VOS_NULL_PTR) { /* handle */ }
    char *OWNED buf = __take_from_raw(raw);    // raw → OWNED via builtin
    // ...use buf...
    SAFE_FREE(buf);                            // dual-compile-safe free
}
```

Going the other way — `OWNED` → raw — uses `__move_to_raw(p)` (transfers ownership out; `p` becomes unusable) or `(T *)&MUT *p` (just borrows, `p` keeps ownership).

## Step 4: Annotate Struct Fields

**Rule**: the struct's cleanup/delete function is the source of truth. If cleanup frees `field` → mark `OWNED`. If it doesn't → leave plain (raw pointer) or use a value type.

```c
// BEFORE (C)
typedef struct Token {
    char *name;
    char *value;
    int kind;
} Token;

// AFTER — cleanup frees name and value, kind is plain data
typedef struct Token {
    char *OWNED name;
    char *OWNED value;
    int kind;
} Token;
```

**`BORROW` as a struct field is heavily restricted** in BSC — the `BORROW` field can't borrow from the containing struct or its other members, and a struct containing a `BORROW` can't itself be borrowed. For back-references (linked lists, trees, graphs with parent pointers), **do NOT** use `BORROW` — use raw pointers and wrap access in `UNSAFE`. The stdlib `LinkedList<T>` uses raw pointers for this reason.

## Step 5: Annotate Function Signatures

**Function takes a value it will free** → `OWNED` parameter:
```c
void container_add(Container *BORROW c, Node *OWNED item);
```

**Function just reads** → `const BORROW` parameter **and** `const BORROW` receiver:
```c
size_t count_items(const Node *BORROW list);
// For getters on a container, both receiver and return must be const:
const Entry *BORROW get(const Container *BORROW this, size_t i);
```

**Function mutates but doesn't free** → mut `BORROW` parameter:
```c
void container_clear(Container *BORROW c);
```

**Function creates and returns heap memory** → `OWNED` return:
```c
Node *OWNED create_node(void);
```

**Const-correctness of getters matters.** If you write a read-only getter with a non-const `Container *BORROW` receiver, it becomes unreachable from any caller that holds a `const Container *BORROW`. For read-only accessors (names starting with `get_`/`find_`/`has_`/`count_`/`is_`/`peek_`), make BOTH the receiver and the returned pointer `const`.

## Step 6: Convert `&` to `&BSC_CONST` / `&MUT` in `SAFE` Functions

In `SAFE` functions, plain `&` is forbidden:

```c
// BEFORE (C)
SAFE void init(int *out) { *out = 0; }
SAFE void caller(void) {
    int x = 42;
    init(&x);                              // ERROR in SAFE: plain &
}

// AFTER (BSC)
SAFE void init(int *BORROW out) { *out = 0; }
SAFE void caller(void) {
    int x = 42;
    init(&MUT x);                         // writes through → &MUT
}
```

Use `&BSC_CONST x` when the target is read-only, `&MUT x` when the target is written.

## Step 7: `OWNED` Pointers With Null

If an `OWNED` pointer can ever be null (init to `VOS_NULL_PTR`, error path), add `_Nullable`:

```c
// WRONG
cJSON *OWNED item = NULL;                 // ERROR: OWNED is non-null

// CORRECT
cJSON *OWNED _Nullable item = VOS_NULL_PTR;    // OK
if (cond) {
    item = create_item();
}
SAFE_FREE(item);   // safe even when item is _Nullable
```

Use `VOS_NULL_PTR` instead of `NULL` in BSC code.

## Step 8: Compile

```bash
clang -x bsc file.c -fsyntax-only
```

Fix errors iteratively. The most common errors:

- **"unknown type name 'OWNED'"** — you wrote `OWNED T*`; rewrite as `T *OWNED`.
- **"OWNED pointer cannot be null"** — add `_Nullable`.
- **"use of moved value"** — you passed `OWNED` to a function, then used it again. Use `BORROW` instead, or pass a clone.
- **"cannot borrow as mutable more than once"** — two mut borrows overlap. Scope them tighter.
- **"plain & forbidden in SAFE"** — use `&BSC_CONST` or `&MUT`.

## Checklist

- [ ] Kept `.c`/`.h` extensions; compile with `clang -x bsc file.c`
- [ ] Platform-specific code (`#ifdef _WIN32`, `__declspec`, etc.) LEFT IN PLACE — BSC clang handles it
- [ ] `#include` paths unchanged (still reference `.h`)
- [ ] `#include "bsc_compat.h"` added (the project's dual-compile shim, NOT `bishengc_safety.hbs` directly)
- [ ] Functions default to `SAFE`; `UNSAFE` only wraps specific operations (not whole functions)
- [ ] Every `UNSAFE` corresponds to a real compiler diagnostic that no `SAFE`-zone fix could resolve. No pre-emptive `UNSAFE`; deleting it would re-introduce a compile error.
- [ ] Every pointer classified: `OWNED`, `BORROW`, or raw
- [ ] Struct fields annotated based on whether the cleanup function frees them
- [ ] Every pointer in every function signature annotated — no bare `T *` in parameter or return type unless it is a documented raw case (output double-pointer, function pointer, opaque cast, arithmetic cursor); declarations and definitions agree
- [ ] Function parameters and returns annotated
- [ ] Read-only getters (`get_`/`find_`/`has_`/`count_`/`is_`/`peek_`) take `const T *BORROW this` AND return `const ...*BORROW`
- [ ] `malloc(sizeof(T))` → `SAFE_MEMALLOC(T)`; `calloc(1, sizeof(T))` → `SAFE_CALLOC(T)`
- [ ] `malloc(n*sizeof(T))` → `SAFE_MEMALLOC_ARR(T, n)`; `calloc(n, sizeof(T))` → `SAFE_CALLOC_ARR(T, n)`
- [ ] `free(p)` → `SAFE_FREE(p)`; `free(arr)` for array → `SAFE_FREE_ARR(arr)`
- [ ] Plain `&` in `SAFE` converted to `&BSC_CONST` or `&MUT`
- [ ] `NULL` → `VOS_NULL_PTR`
- [ ] `OWNED` pointers that can be null marked `_Nullable`
- [ ] Code compiles with `clang -x bsc file.c -fsyntax-only`
