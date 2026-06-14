---
name: bsc-design
description: "BiSheng C design and architecture decisions. Load this Skill BEFORE writing a plan, proposal, or implementation that involves any non-trivial BSC change — including: new modules or APIs, new functions with OWNED/BORROW parameters, refactors that change ownership flow, adding features to existing types, choosing where the SAFE/UNSAFE boundary goes, deciding between value types and *OWNED pointers, union-replacement strategies, or destructor design. Use this Skill at PLANNING time, not after the plan is written. Skip only for: typo fixes, comment edits, single-line bug fixes that don't change types or signatures."
---

# BiSheng C Design Skill

BSC is not just "C with annotations" — the ownership system changes how APIs are shaped.
This skill covers design decisions you face when **starting from a blank file**, not when
porting existing C.

> **本次迁移不使用以下 BSC 特性**：`OWNED struct`（含 `_Public:` / `_Private:` 可见性、`~Name(this)` 析构、`Type::method` 成员函数）、业务代码中的泛型（`<T>`、`Vec<T>`、`String`、`Option<T>`、`Box<T>`、`Rc<T>`、`JSON_Object` 等；泛型仅允许在 `common/bsc_compat.h` 的内部 inline 函数中使用）、Trait（`_Trait` / `_Impl`）、以及 `BORROW` 作 struct 字段。
>
> 本文档保留它们的设计讨论仅作背景；任何代码示例若涉及这些特性，请在自己项目中改写为**普通 `struct` + 手写 `release` 函数 / 普通自由函数 / 具体类型**等价形式（例如 `Vec<T>` → `T *OWNED_ARRAY _Nullable items + size_t len`；`String` → `char *OWNED`；`Type::method(obj, x)` → `type_method(obj, x)`）。
>
> 标记为 **(本次迁移不使用)** 的小节仅供理解 BSC 语法本身，不要在迁移项目里照抄。

## 1. Rules of Thumb (read this first)

Eight rules to consult when designing any BSC API. If you only remember one thing,
remember **Rule 2**.

### Rule 1 — Return values, borrow arguments
Return `OWNED` by value; take `BORROW` as arguments. Only take `OWNED` arguments when
the function truly **consumes** (moves) the value (e.g. push-into-container, takeover-setter).

```c
// GOOD: caller keeps ownership, function borrows
SAFE char *OWNED format_greeting(const char *BORROW name);

// BAD: caller must move a value it probably still wants
SAFE char *OWNED format_greeting(char *OWNED name);
```

### Rule 2 — Make the `UNSAFE` surface as small as possible
Don't mark whole functions `UNSAFE` just because one line needs it. Wrap the minimum
with `UNSAFE { ... }` and keep the function's interface `SAFE`. An `UNSAFE` interface
is **contagious** — every caller pays the cost.

```c
// GOOD: interface SAFE, only the raw-pointer copy loop is unsafe
SAFE char *OWNED_ARRAY copy_cstr(const char *BORROW s, size_t n) {
    char *OWNED_ARRAY buf = SAFE_MEMALLOC_ARR(char, n);
    UNSAFE { /* 与外部 C 字符串交互，绕过指针运算限制 */
        for (size_t i = 0; i < n; i++) { ((char *)buf)[i] = s[i]; }
    }
    return buf;
}

// BAD: whole function is UNSAFE for one line's sake
UNSAFE char *OWNED_ARRAY copy_cstr(const char *BORROW s, size_t n) {
    /* ... */
}
```

### Rule 3 — Choose `T` vs `T *OWNED` deliberately

This is a real design decision, not a default. Both are valid; pick based on the type's
size, lifetime, and use sites.

**Return `T` (by value) when:**
- The type is **small to medium** (~< few hundred bytes) — moves are cheap.
- The caller will use it locally and let it drop at scope exit.
- Nullability isn't needed (no "no result" case to represent).
- You want zero-allocation construction.

```c
SAFE struct Point  point_new(int x, int y);             // small, local use
SAFE struct Config config_from_file(const char *BORROW path);  // medium, owned by caller
```

**Return `T *OWNED` when:**
- The type is **large** — pointer-move is `O(1)`, value-move copies bytes.
- The result may be **null** (`T *OWNED _Nullable`) — value types can't naturally
  represent absence without an extra "has value" flag.
- The result will be **stored in a container of pointers** (e.g. a node array of
  `struct Node *OWNED` for graph/tree nodes — recursive types can't be value-stored).
- The caller's lifetime model needs **explicit `SAFE_FREE` / release** (e.g., handing off
  to C code, custom allocators).

```c
SAFE struct Buffer *OWNED buffer_with_capacity(size_t mb);             // large
SAFE struct Node *OWNED _Nullable tree_find(struct Tree *BORROW t, Key k);  // may be absent
```

**Reality check:** real codebases mix both. A `parse_file` function might return a
medium struct by value, but inside that struct hold `struct JsonObject *OWNED` /
`struct JsonArray *OWNED` because those subtypes are heap-allocated and need to be
nullable. Don't assume value-return is always right; assume **the right choice depends
on size and nullability**.

### Rule 4 — Many `BSC_CONST` readers OR one `MUT` writer (never both)

`BSC_CONST` borrows compose: any number of immutable borrows can coexist on the same value.
What the checker forbids is **overlapping a `MUT` with anything else** — another `MUT`,
or any `BSC_CONST`.

```c
// FINE: many readers, no writer
const T* BORROW r1 = &BSC_CONST x;
const T* BORROW r2 = &BSC_CONST x;
const T* BORROW r3 = &BSC_CONST x;
read(r1); read(r2); read(r3);   // all OK

// BAD: writer overlaps reader
const T* BORROW r = &BSC_CONST x;
T* BORROW w = &MUT x;          // error: r is still live
modify(w);

// BAD: two writers overlap
T* BORROW w1 = &MUT x;
T* BORROW w2 = &MUT x;          // error: w1 is still live
```

**Design implication:** if your API needs multiple readers, take `const T* BORROW` and
pass freely. If it needs to mutate, take `T* BORROW` (mut) and ensure no other borrow is
live during the call. If you find yourself wanting overlapping `MUT` borrows, the design
is wrong — restructure.

```c
// COMMON DESIGN ERROR: tries to mut-borrow `val` twice
struct JsonObject *BORROW obj = json_get_object(&MUT val);   // mut borrow #1
json_validate(&MUT val, &MUT schema);                         // mut borrow #2 — conflicts

// FIX: scope the first borrow tightly
{
    struct JsonObject *BORROW obj = json_get_object(&MUT val);
    json_obj_set_string(obj, ...);
}   // borrow #1 ends here
json_validate(&MUT val, &MUT schema);   // now OK
```

### Rule 5 — Release functions own, functions move (本次迁移不使用 `OWNED struct` 析构)

BSC 原生支持 `OWNED struct` 的析构函数（`~Name(this)` 在作用域退出时自动跑），但**本次迁移不用**。改用：

- 普通 `struct` + `OWNED` / `OWNED_ARRAY` 字段，把所有权暴露在字段层级。
- 手写 `SAFE void name_release(struct Name *OWNED p)`，负责释放每个 `OWNED` 字段再释放结构体本身。
- 调用方在 `OWNED` 离开作用域前显式调用 release（与"析构自动跑"不同，需要主动管理）。

```c
struct Config {
    char *OWNED name;
    int  *OWNED_ARRAY _Nullable values;
    size_t values_len;
};

SAFE void config_release(struct Config *OWNED c) {
    SAFE_FREE(c->name);
    SAFE_FREE_ARR(c->values);
    SAFE_FREE(c);
}
```

### Rule 6 — Free functions only (本次迁移不使用成员函数)

BSC 原生支持 `Type::method` 成员函数语法与 `obj->method(arg)` 调用糖；**本次迁移不用**。
所有"逻辑上属于某个类型"的操作一律写成自由函数，约定命名前缀（如 `config_*`、`buffer_*`）：

```c
SAFE size_t string_length(const char *BORROW s);
SAFE struct Config config_from_file(const char *BORROW path);
```

### Rule 7 — Pick the unsafe seam deliberately
Every BSC library has at least one `UNSAFE` seam. Place it at the **boundary** where
BSC's model doesn't match reality:

- **FFI / system calls** (`fopen`, `read`, pointer arithmetic on buffers)
- **Interior mutability / shared references** (手写引用计数容器在共享借出位置必然有
  `UNSAFE` 缝)
- **Performance-critical hot paths** (where the checker would force unnecessary clones)

Lookups that may miss are **not** a seam — return `T *BORROW _Nullable` (compile-time
nullability tracking keeps the call site `SAFE`). See Rule 8.

Never put the seam in the middle of business logic.

### Rule 8 — Prefer `_Nonnull`; reach for `_Nullable` only when "absent" is real

`OWNED` and `BORROW` default to `_Nonnull`. Keep them that way unless the API genuinely
has a no-result/optional/absent case to represent. `_Nullable` forces every use site to
null-check before deref — choosing it when the pointer is never actually null just adds
caller burden for no benefit.

**Keep default `_Nonnull`** when:
- The parameter is required (no "absent input" case)
- The return is always produced when the function returns successfully
- The struct field is always populated after construction

**Reach for `_Nullable`** when:
- Allocation may fail and you surface that: `T *OWNED _Nullable try_alloc(size_t)`
- Cleanup paths hold a pointer that may not have been set: `Node *OWNED _Nullable item = VOS_NULL_PTR;`
- A struct field is legitimately optional
- A setter accepts "clear" as a valid input: `void set_cache(Cache *OWNED _Nullable c)`

```c
// GOOD — Nonnull by default; caller doesn't null-check
SAFE void render(const Canvas *BORROW c, const Frame *BORROW f);

// GOOD — allocation may fail, nullable surfaces it
SAFE Buffer *OWNED _Nullable try_create_buffer(size_t n);

// BAD — declared _Nullable out of caution; callers null-check for no reason
SAFE void render(const Canvas *BORROW _Nullable c, const Frame *BORROW _Nullable f);
```

Changing a pointer's nullability (Nonnull ↔ Nullable) on an existing API is a **breaking
change** — every caller's null-check assumption shifts. Decide at design time, not patch time.

> For compile-time nullability tracking mechanics and null-check patterns, see `bsc-nullability` Skill.

---

## 2. Designing Types

### Value type, plain struct with OWNED fields, or pointer-shared via context?

本次迁移只剩三类选项（BSC 的 `OWNED struct` / `_Trait` 不在内）：

| Your type has... | Use |
|---|---|
| 纯数据，无堆指针、无资源 | Plain `struct`（按值传递） |
| 含堆内存字段（`*OWNED` / `*OWNED_ARRAY` / 其他需要 release 的字段） | Plain `struct` + `OWNED` 字段 + 手写 `name_release()` |
| 进程级共享只读状态（worker 线程读取） | `SAFE_MEMALLOC` 出来后 `__move_to_raw` 转裸指针，放进 context（见 §4） |

**不需要动态分发**：业务代码不使用 `_Trait`。若需多种"变体"，用 tag 字段 + 联合的等价替代（见下文 "Replacing C unions"）。

### Replacing C unions

C unions 让 `double`、`char*` 等共用一块存储槽。BSC 里 union 不能持有 `OWNED` 字段，
release 函数也无法知道当前激活的是哪个变体。

**唯一选项（本次迁移）：tagged struct** — 所有字段并存，由 `kind` 标签字段区分激活变体；
`name_release()` 内部按 `kind` 释放对应的 `OWNED` 字段，未激活字段保持 `_Nullable` 为
`VOS_NULL_PTR`。简单、所有权清晰，代价是内存占用偏大。

```c
enum ValueKind { VK_NUM, VK_STR };
struct Value {
    enum ValueKind kind;
    double num;                       /* VK_NUM 时有效 */
    char *OWNED _Nullable str;        /* VK_STR 时有效，否则为 VOS_NULL_PTR */
};

SAFE void value_release(struct Value *OWNED v) {
    SAFE_FREE(v->str);   /* 宏对 _Nullable 安全 */
    SAFE_FREE(v);
}
```

> BSC 原生还有基于 trait 的 sum type 方案（按变体分别 `_Impl`），但本次迁移不用。

### Release function design (本次迁移不使用 `OWNED struct` 析构)

本次迁移不用 `OWNED struct` 的 `~Name(this)` 自动析构。所有需要清理的资源都改写成手写
`SAFE void name_release(struct Name *OWNED p)`，调用方在 `OWNED` 离开作用域前显式调用。

`release` 函数中需要显式处理：

- 每个 `*OWNED` 字段 → `SAFE_FREE(p->field)`；每个 `*OWNED_ARRAY` 字段 → `SAFE_FREE_ARR(p->arr)`。
- **非内存资源**（文件句柄、socket、锁）→ 在 `UNSAFE` 块里关闭对应 C API，加注释说明。
- 需要**清理前的副作用**（日志、通知观察者）→ 在释放字段前调用。

```c
struct FileHandle {
    FILE *fp;   /* 裸 C 指针：FILE* 没有 OWNED 语义，靠 release 显式 fclose */
};

SAFE void file_handle_release(struct FileHandle *OWNED h) {
    UNSAFE { /* 跨 C FFI：fclose 接收裸 FILE* */
        if (h->fp != VOS_NULL_PTR) { fclose(h->fp); }
    }
    SAFE_FREE(h);
}
```

---

## 3. Designing APIs

### Value-in, value-out vs. borrow-in, borrow-out

```c
// Pattern A: ownership transfer
SAFE struct Obj *OWNED obj_new(void);                                 // produces owned value
SAFE void obj_set_value(struct Obj *BORROW self, struct Value v);     // consumes `v` (by value)

// Pattern B: read-only access
SAFE const char *BORROW obj_get_name(const struct Obj *BORROW self, size_t i);
SAFE size_t obj_get_count(const struct Obj *BORROW self);

// Pattern C: mutation via borrow
SAFE void obj_clear(struct Obj *BORROW self);
```

**Rule:** read → `BORROW self` + `BORROW` returns. Mutate → `BORROW self` (mut)
+ `void` return or status code. Construct → `OWNED` return, no `self`.

### Returning `BORROW` that depends on a local

This bites everyone eventually. If you compute a local owned buffer and want to return a
`BORROW` to something looked up through it, the checker rejects it because the local
dies at scope exit.

**Three legitimate fixes:**

1. **Restructure** — take the key by borrow from the caller:
   ```c
   SAFE struct Entry *BORROW table_lookup(struct Table *BORROW t, const char *BORROW key);
   ```

2. **Recursion** — if the local is a transformation of an input, pass the transformed
   value into a recursive call where its lifetime is self-contained.

3. **Minimal `UNSAFE` seam** — for lookups that the checker can't model (hash-map hits),
   cast through a raw pointer inside a tight `UNSAFE` block. Document why.

### Free-function layout (本次迁移不使用成员函数)

BSC 原生支持 `TypeName::method` 声明 + `obj->method(arg)` 调用糖；本次迁移**不用**。
统一写成自由函数，第一个参数显式表达 `self` 的借用关系：

```c
// 自由函数：第一个参数是 self，借用语义显式
SAFE RetType type_method(struct TypeName *BORROW self, ArgT arg);

// 调用
type_method(obj, arg);
```

`self` 应当是 `*BORROW`（const 或 mut）；只有构造函数 / 工厂函数返回 `OWNED`，没有 `self`。
绝不把 `self` 写成裸 `T*`。

### Constructor pattern

本次迁移用自由函数 + 命名约定（`type_new` / `type_with_capacity` / `type_from_*`）：

```c
SAFE struct Config config_new(void);
SAFE struct Config config_with_capacity(size_t cap);
SAFE struct Config config_from_file(const char *BORROW path);
```

工厂函数返回值（`struct Config` 按值，或 `struct Config *OWNED`）按 Rule 3 选；带堆字段的类型
配套提供 `type_release`。

---

## 4. Designing Ownership Flow

### Where ownership lives

For every heap allocation, decide: **who owns it, for how long, and how does it get
freed?** Then make the types reflect the answer.

```c
// Owner: the struct. Lifetime: with the struct. Freed: by cache_release().
struct Cache {
    struct Entry *OWNED_ARRAY _Nullable entries;
    size_t                              len;
    size_t                              cap;
};

// Owner: the caller of add(). Lifetime: until it's moved into the cache.
SAFE void cache_add(struct Cache *BORROW self, struct Entry *OWNED e);   // consumes `e`

// Owner: the cache. Returned as a borrow for read-only use.
SAFE const struct Entry *BORROW cache_get(const struct Cache *BORROW self, size_t i);
```

### Move semantics at API edges

When a function takes `T *OWNED` (or owns-via-value semantics), the caller loses
access to the variable after the call. Design your API so the caller either:

- **Moves it in deliberately** (e.g. `cache_add(c, e)` — `e` is consumed, caller expects that)
- **Passes a copy** if they need to keep using the value (caller writes an explicit
  `entry_dup(&BSC_CONST *e)` and moves the copy)

Don't have "sometimes consumes, sometimes doesn't" functions — pick one and stick to it.

### Sharing: avoid

BSC is single-owner by default。本次迁移**不使用** `Rc<T>` / `Box<T>` 之类的泛型容器。
如果确有共享需求，要么手写引用计数模式（一个 `*OWNED` 结构维护 `refcount`，借出 `*BORROW`
给读者，写者把 release 等到 refcount 归零时调用；难写易错，优先重构掉），要么按 §下文
"Sharing long-lived read-only state with worker threads" 做进程级共享。

### Sharing long-lived read-only state with worker threads

对生命周期等于进程、worker 线程要常读的不可变数据（config、router、lookup table），即便
有引用计数也无济于事（跨线程难）。改用裸指针 + 共享 context 的模式：

1. Heap-allocate with `SAFE_MEMALLOC(T)` to get a stable address.
2. Call `__move_to_raw` inside an `UNSAFE` block to transfer ownership to a raw pointer.
   No destructor will run on it — this is an intentional process-lifetime allocation.
   Document it.
3. Store the raw pointer as `const T* _Nonnull` in a plain (non-`OWNED`) shared context
   struct passed to each thread.
4. Cross the thread boundary only with plain copy types (`int` fds, indices). Never pass
   `BORROW` or `OWNED` pointers across threads. `BORROW → raw` is **forbidden in both
   `SAFE` and `UNSAFE`** — there is no cast from a `BORROW` pointer to a raw pointer,
   anywhere.

```c
// In UNSAFE block inside the thread-pool setup function:
Config *OWNED cfgp = SAFE_MEMALLOC(Config);   // stable heap address; takes ownership
Router *OWNED rtp  = SAFE_MEMALLOC(Router);
*cfgp = config;                                /* explicit init since macro returns uninit */
*rtp  = router;

// Intentional process-lifetime allocation — no paired free.
static struct ServerCtx ctx;
ctx.config = (const Config* _Nonnull)__move_to_raw(cfgp);
ctx.router = (const Router* _Nonnull)__move_to_raw(rtp);

// Worker threads reconstruct a BORROW from the raw pointer:
SAFE void worker(int fd, void* _Nonnull ctx_raw) {
    struct ServerCtx* ctx = UNSAFE((struct ServerCtx*)ctx_raw);
    const Config* BORROW cfg = UNSAFE(&BSC_CONST *(ctx->config));
    ...
}
```

The explicit `(const T* _Nonnull)` cast is required when assigning into a `_Nonnull`-typed
field, because `__move_to_raw` returns a nullable raw pointer and the field's declared type
enforces nonnull. The `ServerCtx` struct itself must be `static` (or heap-allocated) so its
address remains valid after the setup function returns.

---

## 5. Designing the `SAFE` / `UNSAFE` boundary

### Pick the boundary at design time, not during debugging

Before writing code, list which functions will be `SAFE` and which `UNSAFE`. Common
library structure:

```
Public API (.h)
  ├── SAFE for 90% of the surface
  └── UNSAFE for:
        - Constructors that take raw C strings (const char*)
        - Functions that interop with existing C libraries
        - Destructors that close system resources

Internal impl (.c)
  ├── SAFE where the model permits
  └── UNSAFE blocks (NOT whole functions) for:
        - pointer arithmetic
        - aliasing that the checker over-rejects
```

### When to use `UNSAFE` blocks inside `SAFE` functions

Totally legitimate when:

- You need `printf`/`puts` (formatted output is considered unsafe in BSC)
- You're doing pointer arithmetic over a known-safe buffer (e.g. iterating a `char *OWNED_ARRAY`)
- You're casting between `OWNED` and raw for `__take_from_raw` / `__move_to_raw` (C FFI)

Not legitimate for:

- Skipping the borrow checker because it's "annoying"
- Bypassing a diagnostic you don't understand — figure out why it fires first

---

## 6. Anti-Patterns

### Anti-pattern: `UNSAFE` all the way down
Symptom: every function is `UNSAFE`. You're writing C with a .c extension (compiled with `-xbsc`).
Fix: mark the public API `SAFE` and push the `UNSAFE` parts into blocks inside each
function. The checker still helps you at the boundaries.

### Anti-pattern: God struct
Symptom: one struct with 15 owning fields, most unused in most code paths.
Fix: split into smaller structs composed via `OWNED` fields. Release functions compose
(outer release 调内层 release）；borrows compose；design stays modular.

### Anti-pattern: returning raw `T*` instead of `T *BORROW`
Symptom: a lookup returns `T*` (raw) instead of `T *BORROW`, forcing callers into
`UNSAFE` just to use it.
Fix: if the function always succeeds, return `T *BORROW`. If it can fail, return
`T *BORROW _Nullable` — compile-time nullability tracking keeps callers `SAFE` while
representing the miss case.

### Anti-pattern: release function that does too much
Symptom: `name_release` reaches into unrelated subsystems, calls logging, modifies global state.
Fix: release functions should only release resources owned by `self`. Side effects belong
in explicit methods the caller invokes.

### Anti-pattern: designing for C first, then "porting"
Symptom: you wrote a C-style API (`struct JsonValue *parse(const char *)`) and are now
fighting the borrow checker.
Fix: start from the BSC types (`SAFE struct JsonValue *OWNED parse(const char *BORROW)`)
and let the signatures drive the implementation.

---

## 7. A Worked Example

A simple key-value store, designed BSC-first（plain struct + 手写 release，自由函数）：

```c
// In kvstore.h
#include "bsc_compat.h"

struct KVEntry {
    char *OWNED key;
    char *OWNED value;
};

struct KVStore {
    struct KVEntry *OWNED_ARRAY _Nullable entries;
    size_t                                len;
    size_t                                cap;
};

SAFE struct KVStore *OWNED kvstore_new(void);
SAFE void               kvstore_release(struct KVStore *OWNED self);

SAFE void   kvstore_set(struct KVStore *BORROW self,
                        char *OWNED key, char *OWNED value);  /* 消费 key/value */
SAFE const char *BORROW _Nullable
            kvstore_get(const struct KVStore *BORROW self,
                        const char *BORROW key);
SAFE size_t kvstore_len(const struct KVStore *BORROW self);
```

Design notes:
- **Rule 1:** `kvstore_new()` returns `*OWNED`，read 函数取 `const *BORROW self`，
  mutate 函数取 `*BORROW self`。
- **Rule 3:** `KVStore` 含堆数组字段 → 返 `*OWNED`，调用方显式调 `kvstore_release`。
- **Rule 5:** Release 函数遍历 `entries`，对每个 `KVEntry` 释放 `key` / `value` 再
  `SAFE_FREE_ARR(entries)`，最后 `SAFE_FREE(self)`。
- **Rule 7:** The `UNSAFE` seam is only needed inside `kvstore_set` if we want to dedupe
  (lookup-then-insert on a linear scan is fine `SAFE`; a hash probe would need it).

---

## 8. Quick Reference

| Question | Answer |
|---|---|
| Should I return `T` or `T *OWNED`? | `T` for small + non-null + local use; `*OWNED` for large, nullable, or container-stored |
| Should I take `T`, `T *OWNED`, or `T *BORROW`? | `BORROW` for read, mut-`BORROW` for modify, value/`OWNED` for consume |
| Should this be `SAFE` or `UNSAFE`? | `SAFE` unless you can't — then wrap `UNSAFE` blocks inside |
| Do I need a `release` function? | Yes whenever the struct has any `OWNED` / `OWNED_ARRAY` / 非内存资源字段；空 release 也比依赖析构稳 |
| Should this be a member or a free function? | 一律自由函数（迁移项目不用成员函数语法）；命名前缀表达归属 |
| 联合体（union）替代？ | 固定用 tagged struct；trait sum type 不用 |
| Can I share ownership? | 不能用 `Rc<T>`。重新设计成单一 owner + `BORROW`；进程级共享见 §4 |

Before you write a single line of BSC: sketch the types first, annotate who owns
what, decide where the `UNSAFE` seams go. The code almost writes itself after that.
