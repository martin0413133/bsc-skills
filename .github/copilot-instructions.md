# BiSheng C (BSC) Language Reference

> BiSheng C is a superset of C with Rust-inspired memory safety, traits, generics, and async/await.
> Source files: `.cbs`. Header files: `.hbs`. Compiler: `clang file.cbs -o output`.

## CRITICAL: Pointer Qualifier Grammar — Read Before Writing Any BSC Code

`_Owned` and `_Borrow` are **pointer qualifiers** (like `const`). They go AFTER `*`, NEVER before the type.

Grammar: `base_type *qualifier variable_name`

Think of it like `const`: you write `int *const p`, not `const int* p` for a const pointer. Same rule: write `int *_Owned p`, not `_Owned int* p`.

Correct:
```c
char *_Owned msg = (char *_Owned)malloc(14);
int *_Owned p = (int *_Owned)malloc(sizeof(int));
const int *_Borrow r = &_Const x;
int *_Borrow mr = &_Mut y;
free((void *_Owned)p);
```

Wrong — causes compilation error "unknown type name '_Owned'":
```c
_Owned char* msg = malloc(14);     // WRONG
_Borrow int* r = &_Const x;       // WRONG
```

If you ever write `_Owned T*` or `_Borrow T*`, rewrite it: move the qualifier after `*` → `T *_Owned`.

`malloc()` MUST be cast: `(T *_Owned)malloc(n)`. `free()` MUST cast: `free((void *_Owned)p)`.

## C-to-BSC Translation

If translating/porting C code to BSC, you MUST read the "C to BiSheng C Translation Skill" section below BEFORE starting. Changing file extensions alone is NOT a translation — every pointer must be annotated with `_Owned` or `_Borrow`.

---


# BiSheng C Borrowing Skill

## Pick `_Borrow`, Not `_Owned`, By Default for Pointer Parameters

A function that **reads or mutates** a value through a pointer but does **not
take ownership** must use `_Borrow`, never `_Owned`.

- The function frees the pointer, transfers it onward, or stores it long-term → `T *_Owned`.
- The function only reads through the pointer → `const T *_Borrow`.
- The function mutates *through* the pointer but does not free it → `T *_Borrow`.
- The function does pointer arithmetic / iteration → raw `T *`.

`_Owned` parameters consume the caller's variable. Most C functions don't do
that. Defaulting to `_Owned` everywhere makes every call site a one-shot move
and forces ugly re-allocation patterns at the call sites — that's wrong.

For a translation context, follow the BSC migration workflow.

## CRITICAL: `_Borrow` Syntax

**`_Borrow` goes AFTER the `*`, not before the type.** It is a pointer qualifier.

```c
// CORRECT
const int *_Borrow r = &_Const x;
int *_Borrow mr = &_Mut x;

// WRONG (does not compile)
_Borrow int* r = &_Const x;
```

## 1. Overview

Temporary, non-owning references. The compiler enforces borrow rules at compile time — no dangling references, no aliased mutation.

## 2. Creating Borrows

```c
int x = 42;
const int *_Borrow cr = &_Const x;   // immutable borrow — read only
int *_Borrow mr = &_Mut x;           // mutable borrow — read/write
```

From `_Owned` pointer: `&_Const *owned_ptr` or `&_Mut *owned_ptr`.

`&_Mut *p` / `&_Const *p` **do not evaluate `*p`** — they just rebind to the
object `p` points at. So `p` being null does **not** cause a dereference, and if
`p` is an `_Owned` pointer its ownership is **not** moved. (`p` may be a raw,
`_Owned`, or `_Borrow` pointer.)

## 3. Semantics

| Type | Access | Aliasing |
|------|--------|----------|
| `const T *_Borrow` | Read only | Multiple allowed simultaneously |
| `T *_Borrow` | Read + Write | Exactly one at a time |

Mutable borrows implicitly convert to immutable: `T *_Borrow` -> `const T *_Borrow` (compiler inserts `&_Const *`). This works in declarations, assignments, function args, and returns.

## 4. Non-Lexical Lifetimes (NLL)

Borrow lifetimes use **NLL**: a borrow is active from its creation (or re-assignment) to its **last use**, NOT to the end of the lexical scope. NLL can be segmented — if a borrow variable is reassigned, it creates disjoint active ranges.

```c
void use(int *_Borrow p) {}

void foo() {
    int local1 = 1, local2 = 2;
    int *_Borrow p = &_Mut local1;  // NLL segment 1 starts
    use(p);                          // NLL segment 1 ends (last use)
    // local1 is unfrozen here — p's borrow has ended
    local1 = 10;                     // OK: p is no longer active
    p = &_Mut local2;                // NLL segment 2 starts (and ends — no further use)
}
```

Uses that extend NLL: function calls `use(p)`, `return p`, dereference `*p`, member access `p->field`, assignment `q = p`, re-borrow `&_Mut *p` / `&_Const *p`, and type conversions of `p`. For a `_Borrow _ArrayElem` pointer, subscript `p[i]`, pointer arithmetic (`p + n`, `p += n`, `++p`, …), and pointer subtraction `p - q` are uses too.

## 5. Rules

- **`_Borrow` goes after the `*`**: write `int *_Borrow`, NOT `_Borrow int*`
- While **immutable borrow** active: original is read-only, no mutable borrows allowed
- While **mutable borrow** active: original is **frozen** — no reads, writes, moves, or borrows
- **Struct field borrows**: `&_Mut e.field` freezes only **that field** (blocks whole-struct modification); other fields remain accessible. `&_Const e.field` puts the field into read-only state
- Borrow lifetime <= borrowed value's lifetime (compiler enforced)
- Cannot create borrow of a borrow: `int *_Borrow *_Borrow` is illegal
- Borrow variables must be initialized at declaration
- Cannot be global variables or union members
- `_Owned` and `_Borrow` cannot coexist on same pointer: `int *_Owned _Borrow` is illegal
- No indexing (`p[i]`) and no pointer arithmetic (`p + n`, `p++`) on **plain** borrow pointers. For an array-element borrow, use `_Borrow _ArrayElem` (see §12) — that variant supports `[]`, `+`, `-`, `+=`, `-=`, `++`, `--`
- Cannot use `_Borrow` pointer type as a generic type argument
- No `_Trait` impl for borrow types; no member functions for borrow types
- Cannot take borrow of a struct that itself contains borrow members
- Globals: in safe zones, only immutable borrows (`&_Const`) allowed; no mutable borrows of globals
- String literals: `&_Mut "hello"` is forbidden; `&_Mut * "hello"` is forbidden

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
- Immutable borrow cannot call mutable methods (`T *_Borrow this` methods)

## 7. Type Conversions

- **Trait upcasting**: explicit cast required; no implicit downcasting from trait to concrete
- **`T *_Borrow` → `void *_Borrow`**: **implicit** when `T` is a trivial data type (no pointer fields, not an `_Owned struct`); otherwise the conversion is **forbidden**, even with an explicit cast
  ```c
  struct S { int *ptr; };
  int a = 0; struct S s = {.ptr = nullptr};
  _Safe {
      int *_Borrow p1 = &_Mut a;
      void *_Borrow p2 = p1;                       // ok: int is trivial
      struct S *_Borrow p3 = &_Mut s;
      void *_Borrow p4 = (void *_Borrow)p3;        // error: S has pointer field
  }
  ```
- **`void *_Borrow` → `T *_Borrow`**: implicit conversion **forbidden**; explicit cast must be in `_Unsafe`
- **Between `_Borrow` and raw pointer**: forbidden in `_Safe` zones; outside `_Safe`, casts go through the raw `T *` intermediate, never directly
- **Between `_Owned` and `_Borrow`**: C-style casts in either direction are **forbidden**
- **Between mutable and immutable borrows**: explicit cast is forbidden. Mutable→immutable is implicit (compiler inserts `&_Const *`); the reverse is never allowed
- **`T *_Borrow _ArrayElem` → `T *_Borrow`**: allowed as an implicit conversion (equivalent to "re-borrow at the current element, dropping array-iteration semantics"). The reverse `T *_Borrow` → `T *_Borrow _ArrayElem` is forbidden
- **Implicit `_Bool` conversion**: `_Borrow _Nullable` pointers can be used in conditions

## 8. Additional Rules

- Borrow pointers can be used in `if`/`while`/`do-while`/`for`/ternary conditions, but **NOT** in `switch`
- Forbidden operators on **plain** borrow pointers: `-`, `~`, `[]`, `++`, `--`, `*`(arithmetic), `/`, `%`, `&`(bitwise), `|`, `<<`, `>>`, binary `+`, binary `-`. `_Borrow _ArrayElem` re-enables `[]`, binary `+`/`-`, `+=`/`-=`, `++`/`--` (see §12). The rest stay forbidden
- Comparison (`==`, `!=`, `<`, `<=`, `>`, `>=`) is allowed between same-typed borrows. Top-level `const`/`volatile`/`restrict` on the pointee are ignored when comparing — `int *_Borrow` and `const int *_Borrow` are comparable
- `sizeof(T *_Borrow) == sizeof(T *)` and the same for `_Alignof`. `_Borrow _ArrayElem` has the same size/alignment as `T *`
- String literals auto-borrow to `const char *_Borrow` when passed to a `const char *_Borrow` parameter (compiler inserts `&_Const *`)

## 9. Function Signatures

```c
// Read-only access
_Safe int len(const Vec<int> *_Borrow this) {
    return this->len;
}

// Mutable access
_Safe void push(Vec<int> *_Borrow this, int value) { ... }

// Return borrow — lifetime tied to input borrow
_Safe int *_Borrow first(Vec<int> *_Borrow this) { ... }
```

- If return is `_Borrow` and one param is `_Borrow`: return lifetime = param lifetime
- If multiple `_Borrow` params: return lifetime = union of all param lifetimes
- If no `_Borrow` params but return is `_Borrow`: **compile error** — borrow return requires at least one borrow parameter

## 10. Design Patterns

These idioms come up repeatedly when the borrow checker rejects "obvious" C-style code.

### 10.1 Iterative traversal → convert to recursion

**Problem:** You want to walk a linked structure via a while-loop, reassigning a cursor
at each step. The borrow checker forbids this because step N+1's borrow is derived from
step N's borrow, and reassignment invalidates the chain.

```c
// WRONG — cannot reassign `current` while borrows live through it
_Safe T* _Borrow walk(Root* _Borrow root, const Path* _Borrow p) {
    T* _Borrow current = root;
    for (size_t i = 0; i < p->length(); i++) {
        current = current->child(i);   // reassignment conflicts with derived borrow
    }
    return current;
}
```

**Fix:** convert to tail-recursion. Each recursive call has its own fresh stack frame,
so the borrow chain stays linear.

```c
_Safe static T* _Borrow walk_rec(T* _Borrow current, const Path* _Borrow p, size_t i) {
    if (i >= p->length()) { return current; }
    return walk_rec(current->child(i), p, i + 1);
}
_Safe T* _Borrow walk(Root* _Borrow root, const Path* _Borrow p) {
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
JSON_Object* _Borrow obj = val.get_object();
obj->set_string(name, value);
// ... lots of code ...
// any other borrow of `val` conflicts with `obj`
```

**Fix:** when a borrow is used in only one call, chain it:

```c
val.get_object()->set_string(name, value);
// no named borrow — no lifetime extension
```

Name a borrow only when you use it multiple times; otherwise let it be a transient.

### 10.3 Scope the borrow tightly

If you must name a borrow but don't need it for the whole function, wrap it in a
block so its lifetime ends explicitly:

```c
{
    JSON_Object* _Borrow obj = val.get_object();
    obj->set_string(name, value);
}   // <-- `obj` released here
val.validate(&_Mut schema);   // now free to mut-borrow `val` again
```

### 10.4 Extract the work, not the borrow

**Problem:** you need data from the borrow but also need the borrowee freely afterwards.

```c
// WRONG — `key` transitively extends `parent`'s borrow
const String* _Borrow key = parent->get_name(0);
parent->set_value(key, ...);   // mut-borrow conflicts with key
```

**Fix:** clone the data you need, drop the borrow, then do the mutation.

```c
String key_owned;
{
    const String* _Borrow key = parent->get_name(0);
    key_owned = clone_string(key);
}
parent->set_value(&_Const key_owned, ...);   // parent is free again
```

## 11. Complete Example

```c
#include <stdio.h>

void printValue(const int *_Borrow ref) {
    printf("value = %d\n", *ref);
}

void doubleValue(int *_Borrow ref) {
    *ref = *ref * 2;
}

const int *_Borrow getFirst(const int *_Borrow arr, int len) {
    return arr;
}

int main() {
    int x = 21;

    // Immutable borrow
    const int *_Borrow cr = &_Const x;
    printValue(cr);
    printValue(&_Const x);   // inline borrow

    // Mutable borrow
    int *_Borrow mr = &_Mut x;
    doubleValue(mr);
    // NLL: mr's lifetime ended at last use (doubleValue call)
    printf("x = %d\n", x);  // OK: x is no longer frozen

    // Multiple immutable borrows are OK
    const int *_Borrow r1 = &_Const x;
    const int *_Borrow r2 = &_Const x;
    printf("r1=%d, r2=%d\n", *r1, *r2);

    // Struct field borrows — only the borrowed field is frozen
    struct Point { int x; int y; };
    struct Point p = {.x = 10, .y = 20};
    int *_Borrow px = &_Mut p.x;  // only p.x is frozen
    p.y = 30;                      // OK: p.y is a different field
    *px = 50;
    // px NLL ends here (last use above)

    // Mutable-to-immutable implicit conversion
    int val = 5;
    int *_Borrow mp = &_Mut val;
    const int *_Borrow ip = mp;  // OK: implicit conversion

    // String literal auto-borrow
    void print_str(const char *_Borrow s);
    print_str("hello");  // compiler auto-inserts &_Const *

    return 0;
}
```

## 12. `_Borrow _ArrayElem`: Borrowing Into Arrays

Taking the address of an array element with `&_Mut arr[i]` or `&_Const arr[i]`
yields a `_Borrow _ArrayElem` pointer. This is a borrow that **remembers it
points into an array**, so subscript and arithmetic are allowed on it (unlike
plain `_Borrow`).

```c
_Safe int foo(void) {
    int arr[4] = {1, 2, 3, 4};
    int *_Borrow _ArrayElem p = &_Mut arr[0];
    p = p + 1;            // ok: _Borrow _ArrayElem supports +
    p += 1;               // ok: +=
    ++p;                  // ok: ++
    int x = p[0];         // ok: subscript

    int *_Borrow q = p;   // ok: implicit downgrade to plain borrow
    // q + 1;             // error: plain borrow forbids arithmetic
    // q[0];              // error: plain borrow forbids subscript
    return x;
}
```

Rules specific to `_Borrow _ArrayElem`:

- Allowed operators: `[]`, binary `+`, `-`, `+=`, `-=`, `++`, `--`. All other
  plain-`_Borrow` restrictions still apply (no `*` arithmetic, no bitwise, etc.).
- **Arithmetic produces a reborrow.** `p2 = p1 + 5` is treated as `&_Mut p1[5]`:
  `p2` borrows the same array, so `p1` is **frozen** until `p2`'s lifetime ends.
- **Pointer subtraction** between two same-type `_Borrow _ArrayElem` pointers is
  allowed and yields the element distance: `int n = p2 - p1;`. (Comparison
  carries over from plain `_Borrow` — see §8 — so `while (p <= end)` works.)
- Multiple `[]`/`*` accesses through the **same** `_Borrow _ArrayElem` in one
  statement (e.g. `p[0] = p[1] + p[2];`) are all counted as uses of `p` itself —
  no temporary borrow is created, so this does not trip the borrow checker.
- **Implicit downgrade** `T *_Borrow _ArrayElem` → `T *_Borrow` is allowed
  (equivalent to "take a fresh plain borrow at the current element"). The
  reverse explicit cast is **forbidden**.
- For mixed `_Safe`/`_Unsafe` declarations, `_Borrow _ArrayElem` is a single
  qualifier unit — a `_Safe` redeclaration may add `_Borrow _ArrayElem` to a
  bare-pointer `_Unsafe` parameter, but cannot swap between `_Borrow` and
  `_Borrow _ArrayElem` once one is declared.
- `sizeof(T *_Borrow _ArrayElem) == sizeof(T *)`.

### 12.1 Array decay to borrow pointers

Besides `&_Mut arr[i]`, a `_Borrow _ArrayElem` (or plain `_Borrow`) can also be
produced by **array decay**. In assignment, argument passing, and return, an
array with element type `T` decays to whichever of these the target type asks
for, instead of decaying to a raw pointer:

- `T *_Borrow _ArrayElem` / `const T *_Borrow _ArrayElem`
- `T *_Borrow` / `const T *_Borrow`
- `void *_Borrow` / `const void *_Borrow` — in a safe zone requires `T` to be `is_trivial_data`
- `void *_Borrow _ArrayElem` / `const void *_Borrow _ArrayElem` — same `is_trivial_data` requirement

Any other target type makes the array decay to raw `T *`, exactly as in C.
Decaying to a borrow is treated as `&_Mut arr[0]` / `&_Const arr[0]`, so normal
borrow-check rules apply.

```c
void take_elem(int *_Borrow _ArrayElem p);
void take_borrow(int *_Borrow p);

_Safe void foo(void) {
    int arr[4] = {1, 2, 3, 4};
    take_elem(arr);              // ok: decays to int *_Borrow _ArrayElem
    take_borrow(arr);           // ok: decays to int *_Borrow
    void *_Borrow vp = arr;     // ok: int is is_trivial_data
}
```

Except for the operators above and these conversion rules, **everything else
that applies to plain `_Borrow` (lifetime, freezing, NLL, nullability,
type-compatibility, no-borrow-of-borrow, etc.) applies identically to
`_Borrow _ArrayElem`**. Most of the time you only see this type implicitly via
`&_Mut arr[i]` and immediately bind it to a plain `_Borrow`; name it explicitly
only when you need to subscript or step.

> For safe zones that require borrows, see `bsc-safe-zone` Skill
> For nullability with borrows, see `bsc-nullability` Skill

---


# BiSheng C 告警清理

## 工作流

1. 运行编译，捕获告警到文件
2. 用脚本解析分类
3. **读取对应的 bsc-* skill 了解规则**
4. 按文件逐个修复，每修一类重新编译验证

## 告警分类与对应 Skill（基于编译器诊断定义）

> 注：泛型、成员函数、trait、owned struct、async 特性在本次迁移中不使用，相关告警已移除。

### type-mismatch（类型不一致）→ bsc-migrate-check

> 迁移中最常见的问题。BSC 引入了新类型，裸指针和 `_Owned`/`_Borrow` 指针不能直接 cast。

| 诊断 ID | 错误消息 | 说明 |
|---------|---------|------|
| `err_incompatible_pointer_cast` | `incompatible conversion from pointer type` | 指针类型不兼容转换 |
| `err_incompatible_const_cast` | `incompatible conversion from const type` | const 类型不兼容转换 |
| `err_incompatible_owned_cast` | `incompatible conversion from non _Owned type to _Owned type` | 非 _Owned 转 _Owned 不兼容 |
| `err_owned_raw_cast_disallowed` | `cannot cast between _Owned and raw pointer` | 禁止 _Owned 和 raw 指针直接转换 |
| `err_owned_array_raw_cast_disallowed` | `cannot cast between _Owned _ArrayElem and raw pointer` | 禁止 _Owned _ArrayElem 和 raw 指针直接转换 |
| `err_owned_qualcheck_incompatible` | `incompatible _Owned types, cannot cast` | _Owned 类型不兼容 |
| `err_borrow_qualcheck_incompatible` | `incompatible _Borrow types, cannot cast` | _Borrow 类型不兼容 |
| `err_owned_funcPtr_incompatible` | `cannot cast %0 to %1` | _Owned 函数指针不兼容 |
| `err_funcPtr_incompatible` | `incompatible _Borrow function pointer types` | _Borrow 函数指针不兼容 |
| `err_nested_owned_borrow_type_check` | `type cannot be qualified by` | 嵌套 _Owned/_Borrow 类型检查 |
| `err_owned_qualifier_non_pointer` | `type cannot be qualified by` | 非指针类型不能用 _Owned |
| `err_typecheck_invalid_owned_binOp` | `invalid operands to binary expression` | _Owned 指针不支持二元运算 |
| `err_typecheck_invalid_owned_arrsub` | `_Owned pointer type do not support ArraySubscript` | _Owned 指针不支持下标 |
| `err_typecheck_invalid_borrow_not_pointer` | `_Borrow type requires a pointer or reference` | _Borrow 类型必须是指针或引用 |
| `err_borrow_qualcheck_compare` | `incompatible _Borrow types, cannot be compared` | _Borrow 类型不兼容不能比较 |

**修复方式：** 使用类型转换宏（见 bsc-migrate-check Skill）

### ownership（所有权）→ bsc-migrate-check

| 诊断 ID | 错误消息 | 说明 |
|---------|---------|------|
| `err_ownership_use_moved` | `use of moved value: '%0'` | 使用已移动的值 |
| `err_ownership_use_partially_moved` | `use of partially moved value: '%0'` | 使用部分移动的值 |
| `err_ownership_use_all_moved` | `use of all moved value: '%0'` | 使用全部移动的值 |
| `err_ownership_use_uninit` | `use of uninitialized value: '%0'` | 使用未初始化的值 |
| `err_ownership_use_possibly_uninit` | `use of possibly uninitialized value: '%0'` | 使用可能未初始化的值 |
| `err_ownership_assign_owned` | `assign to _Owned value: '%0'` | 赋值给 _Owned 值 |
| `err_ownership_assign_partially_moved` | `assign to partially moved value: '%0'` | 赋值给部分移动的值 |
| `err_ownership_assign_all_moved` | `assign to all moved value: '%0'` | 赋值给全部移动的值 |
| `err_ownership_assign_field_owned` | `assign to part of _Owned value: '%0'` | 赋值给 _Owned 值的部分 |
| `err_ownership_assign_field_moved` | `assign to part of moved value: '%0'` | 赋值给移动值的部分 |
| `err_owned_raw_cast_disallowed` | `cannot cast between _Owned and raw pointer` | 禁止 _Owned 和 raw 指针转换 |
| `err_owned_array_raw_cast_disallowed` | `cannot cast between _Owned _ArrayElem and raw pointer` | 禁止 _Owned _ArrayElem 和 raw 指针转换 |
| `err_typecheck_invalid_owned_binOp` | `invalid operands to binary expression` | _Owned 指针不支持二元运算 |
| `err_typecheck_invalid_owned_arrsub` | `_Owned pointer type do not support ArraySubscript` | _Owned 指针不支持下标 |
| `err_owned_temporary_memLeak` | `memory leak because temporary variable is _Owned` | 临时变量内存泄漏 |
| `err_ownership_memory_leak` | `memory leak of value: '%0'` | 内存泄漏 |
| `err_ownership_memory_leak_field` | `field memory leak of value: '%0'` | 字段内存泄漏 |

### borrow（借用）→ bsc-borrowing

| 诊断 ID | 错误消息 | 说明 |
|---------|---------|------|
| `err_borrow_assign_when_borrowed` | `cannot assign to '%0' because it is borrowed` | 借用期间不能赋值 |
| `err_borrow_move_when_borrowed` | `cannot move out of '%0' because it is borrowed` | 借用期间不能移动 |
| `err_borrow_use_when_mut_borrowed` | `cannot use '%0' because it was mutably borrowed` | 可变借用期间不能使用 |
| `err_borrow_mut_borrow_more_than_once` | `cannot borrow '%0' as mutable more than once at a time` | 同时多次可变借用 |
| `err_borrow_not_live_long` | `'%0' does not live long enough` | 生命周期不够长 |
| `err_borrow_immut_borrow_when_mut_borrowed` | `cannot borrow '%0' as immutable because it is also borrowed as mutable` | 可变借用期间不能不可变借用 |
| `err_borrow_mut_borrow_when_immut_borrowed` | `cannot borrow '%0' as mutable because it is also borrowed as immutable` | 不可变借用期间不能可变借用 |
| `err_typecheck_borrow_func` | `no _Borrow qualified type found in the function parameters` | 返回 _Borrow 但参数没有 _Borrow |
| `err_typecheck_borrow_subscript` | `subscript of _Borrow pointer is not allowed` | _Borrow 指针不支持下标 |
| `err_owned_and_borrow_conflict` | `cannot combine '_Owned' and '_Borrow' qualifiers` | 不能同时使用 _Owned 和 _Borrow |
| `err_borrow_on_borrow` | `_Borrow qualified type is not allowed` | 借用的借用不允许 |
| `err_mut_expr_unmodifiable` | `the expression after '&_Mut' must be modifiable` | &_Mut 后的表达式必须可修改 |
| `err_safe_mut` | `global or static variables are not allowed to be mutably borrowed within the safe zone` | 安全区内不能可变借用全局/静态变量 |

### safe-zone（安全区）→ bsc-safe-zone

| 诊断 ID | 错误消息 | 说明 |
|---------|---------|------|
| `err_unsafe_cast` | `conversion from type %0 to %1 is forbidden in the safe zone` | 安全区禁止类型转换 |
| `err_unsafe_implicit_cast` | `implicit conversion from type %0 to %1 is forbidden in the safe zone` | 安全区禁止隐式转换 |
| `err_safe_zone_ptr_arithmetic` | `use of '++'/'--' on raw pointer not supported in safe zone` | 安全区禁止指针算术 |
| `err_safe_function` | `is forbidden in the _Safe function` | _Safe 函数禁止的操作 |
| `err_safe_global_var` | `defining mutable global variables is not allowed within the safe zone` | 安全区禁止定义可变全局变量 |
| `err_safe_string_init_too_long` | `too-long initializer-string for char array is forbidden in safe zone` | 安全区禁止过长字符串初始化 |

### nullable（空指针）→ bsc-nullability

| 诊断 ID | 错误消息 | 说明 |
|---------|---------|------|
| `err_nullable_pointer_dereference` | `nullable pointer cannot be dereferenced` | 不能解引用 nullable 指针 |
| `err_pass_nullable_argument` | `cannot pass nullable pointer argument` | 不能传递 nullable 指针参数 |
| `err_return_nullable` | `cannot return nullable pointer type` | 不能返回 nullable 指针 |
| `err_nullable_cast_nonnull` | `cannot cast nullable pointer to nonnull type` | 不能将 nullable 转为 nonnull |
| `err_nullable_pointer_access_member` | `cannot access member through nullable pointer` | 不能通过 nullable 指针访问成员 |
| `err_nonnull_assigned_by_nullable` | `nonnull pointer cannot be assigned by nullable pointer` | nonnull 不能被 nullable 赋值 |
| `err_nonnull_init_by_default` | `type contains nonnull pointer must be properly initialized` | nonnull 指针必须正确初始化 |

### init（初始化）→ bsc-initialization

| 诊断 ID | 错误消息 | 说明 |
|---------|---------|------|
| `err_ensure_init_not_init` | `'*%0' not initialized at return in ensure_init function` | ensure_init 函数返回时未初始化 |
| `err_ensure_init_maybe_not_init` | `'*%0' may not be initialized on all paths` | ensure_init 函数可能未初始化 |
| `err_ensure_init_ptr_aliased` | `ensure_init parameter cannot be reassigned or aliased` | ensure_init 参数不能被重赋值 |
| `err_ensure_init_deref_read_uninit` | `use of uninitialized '*%0' in ensure_init function` | ensure_init 函数使用未初始化值 |
| `err_return_uninit` | `return value of '%0' is not initialized on all paths` | 返回值未初始化 |
| `err_return_possibly_uninit` | `return value of '%0' may not be initialized` | 返回值可能未初始化 |
| `err_assume_init_bad_arg` | `__assume_initialized requires '&' expression` | __assume_initialized 需要 '&' 表达式 |



## 使用方式

```bash
# 编译并捕获告警
bsc build 2>&1 | tee /tmp/build.log

# 解析告警
python3 scripts/parse-warnings.py /tmp/build.log
```

## 修复原则

1. **先读对应 skill**，理解规则再改
2. **每次只修一类告警**，修完编译验证
3. **borrow 问题优先**：使用 `bsc-borrowing` §10 的设计模式
4. **不确定就问用户**

## BSC Borrow 设计模式（参考 bsc-borrowing §10）

### 10.1 遍历改递归

```c
// WRONG — cannot reassign `current` while borrows live through it
Safe T* _Borrow walk(Root* _Borrow root, const Path* _Borrow p) {
    T* _Borrow current = root;
    for (size_t i = 0; i < p->length(); i++) {
        current = current->child(i);   // reassignment conflicts
    }
    return current;
}

// CORRECT — tail recursion
Safe static T* _Borrow walk_rec(T* _Borrow current, const Path* _Borrow p, size_t i) {
    if (i >= p->length()) { return current; }
    return walk_rec(current->child(i), p, i + 1);
}
```

### 10.2 链式调用，不命名中间 borrow

```c
// Potentially awkward
JSON_Object* _Borrow obj = val.get_object();
obj->set_string(name, value);

// CORRECT — chain calls
val.get_object()->set_string(name, value);
```

### 10.3 紧凑作用域

```c
{
    JSON_Object* _Borrow obj = val.get_object();
    obj->set_string(name, value);
}   // obj released here
val.validate(&_Mut schema);   // now free to mut-borrow again
```

### 10.4 克隆数据而不是借用

```c
// WRONG — key transitively extends parent's borrow
const String* _Borrow key = parent->get_name(0);
parent->set_value(key, ...);

// CORRECT — clone data, drop borrow
String key_owned;
{
    const String* _Borrow key = parent->get_name(0);
    key_owned = clone_string(key);
}
parent->set_value(&_Const key_owned, ...);
```

## 修复优先级

1. **errors**（编译错误，必须先修）
2. **ownership**（use-after-move 会导致运行时崩溃）
3. **borrow**（借用冲突）
4. **nullable**（空指针）
5. **init**（未初始化）
6. **safe-zone**（安全区规则）
7. **other**（其他）

## 常见修复模式

### borrow-mismatch

变量的借用在某个点失效后仍被使用。

```c
// 错误
int x = 42;
const int *_Borrow r = &_Const x;
// ... r 仍在使用 ...
x = 10;  // error: cannot modify while borrowed

// 修复：调整借用位置
x = 10;
const int *_Borrow r = &_Const x;
```

### mutable-alias

同一数据存在多个可变借用。

```c
// 错误
int *_Borrow r1 = &_Mut x;
int *_Borrow r2 = &_Mut x;  // error

// 修复：合并或拆分
int *_Borrow r1 = &_Mut x;
// 使用完 r1
{
    int *_Borrow r2 = &_Mut x;
    // 使用 r2
}
```

### use-after-free

变量在释放后被访问。

```c
// 错误
safe_free((void *_Owned)p);
printf("%d\n", *p);  // error

// 修复：删除释放或调整位置
printf("%d\n", *p);
safe_free((void *_Owned)p);
```

---


# BiSheng C Common Mistakes Skill

## 1. Safe Zone Mistakes

### 1.1 Using `&` instead of `&_Const`/`&_Mut`
```c
_Safe void f(void) {
    int x = 42;
    // int* p = &x;                    // error: '&' forbidden in safe zone
    const int *_Borrow p = &_Const x;  // correct
}
```

### 1.2 Using `++`/`--` result as expression
`++`/`--` are allowed as statements but return `void` — cannot use the result.
```c
_Safe void f(void) {
    int i = 0;
    i++;                               // ok: side-effect only
    for (int j = 0; j < 10; j++) {}    // ok: iteration clause
    // int x = i++;                    // error: result type is void
}
```

### 1.3 Empty params without `void`
```c
// _Safe int f() { return 42; }     // error
_Safe int f(void) { return 42; }    // correct
```

### 1.4 Partial init of structs with pointer fields
Only structs with pointer fields require complete initializers. Basic-type-only structs may be partially initialized.
```c
_Safe {
    struct HasPtr hp = {nullptr, 0};  // ok: complete init (has pointer field)
    // struct HasPtr hp2 = {0};       // error: partial init
    struct NoPtr { int a; int b; };
    struct NoPtr np = {0};            // ok: no pointer fields
}
```

### 1.5 Union member access in safe zone
Unions can be declared/initialized/passed and you may hold pointers (raw,
`_Owned`, `_Borrow`) *to* a union, but **reaching a member is forbidden** — via
`.`, via `->` (even through an `_Owned` or `_Borrow` pointer), and taking a
borrow of a member (`&_Mut u.x`) is forbidden too.
```c
_Safe {
    union U { int i; float f; } u = {.i = 1};
    // int x = u.i;                   // error: read via .
    // u.i = 2;                       // error: write via .
    // int *_Borrow b = &_Mut u.i;    // error: borrow of a member
    _Unsafe { int x = u.i; }          // ok: unsafe escape
}
```

### 1.6 Forbidden casts in safe zone
No cross-category pointer casts (`_Owned`/`_Borrow`/raw), no pointer-integer casts, no float-to-integer casts. Exception: `T *_Owned` to `void *_Owned` is allowed.

### 1.7 Mutable borrow of global in safe zone
Only `&_Const` of globals allowed; `&_Mut` of globals is forbidden.
```c
int g = 10;
_Safe void f(void) {
    // int *_Borrow p = &_Mut g;          // error
    const int *_Borrow p = &_Const g;     // ok
}
```

## 2. Ownership Mistakes

### 2.1 Wrong `_Owned`/`_Borrow` qualifier placement
**#1 LLM mistake.** `_Owned`/`_Borrow` go **after the `*`**, not before the type.
```c
// WRONG                              // CORRECT
// _Owned char* msg                   char *_Owned msg = safe_malloc('\0');
// _Borrow int* r                     const int *_Borrow r = &_Const x;
```
Pattern: always `T *_Owned` and `T *_Borrow`, never `_Owned T*` or `_Borrow T*`.

### 2.2 Using variable after ownership transfer
```c
int *_Owned p = safe_malloc(42);
int *_Owned q = p;        // p moved
// printf("%d\n", *p);    // error: use of moved value
```

### 2.3 Forgetting to release `_Owned` before scope ends
```c
void f(void) {
    int *_Owned p = safe_malloc(42);
    safe_free((void *_Owned)p);   // must release: free, pass, or return
}
```

### 2.4 Pointer arithmetic on `_Owned`
```c
int *_Owned p = safe_malloc(42);
// p++;                    // error: no arithmetic on _Owned
// p[3] = 0;               // error: no [] on plain _Owned
```

For a heap **array** that you want to subscript, use `T *_Owned _ArrayElem`
(allocate with `safe_malloc_array`, free with `safe_free_array`). It supports
`p[i]` but still forbids arithmetic — `_Owned _ArrayElem` is **not** a free
upgrade to a C-style array pointer.

```c
int *_Owned _ArrayElem arr = safe_malloc_array(10, 0);
arr[3] = 3;                            // ok: _ArrayElem allows subscript
// arr += 1;                           // error: still no arithmetic
safe_free_array((void *_Owned _ArrayElem)arr);
```

## 3. Borrowing Mistakes

### 3.1 Mutable borrow while immutable borrow active
```c
int x = 42;
{
    const int *_Borrow r = &_Const x;
    printf("%d\n", *r);
}
int *_Borrow mr = &_Mut x;  // ok: immutable borrow ended
```

### 3.2 Borrow outlives source
```c
// const int *_Borrow dangling(void) {
//     int x = 42;
//     return &_Const x;  // error: borrow outlives local
// }
```

### 3.3 Returning a borrow that depends on a local helper value

One of the most common ownership-model collisions. You compute a local `String`
(or other owned value) to use as a key, then want to return the borrow you looked up
through it.

```c
// WRONG — `key` dies at scope exit, but the returned borrow transitively depends on it
_Safe JSON_Value* _Borrow lookup(Obj* _Borrow this, const char* k) {
    String key = String::from(k);
    JSON_Value* _Borrow child = this->get_value(&_Const key);
    return child;   // error: `key` does not live long enough
}
```

**Three legitimate fixes, in order of preference:**

**Fix A — Take the key as a borrow from the caller** (best). The caller owns the
`String`, its lifetime covers the call:
```c
_Safe JSON_Value* _Borrow lookup(Obj* _Borrow this, const String* _Borrow key) {
    return this->get_value(key);
}
```

**Fix B — Recursion** when the helper value is produced per-step of a traversal.
Pass the remainder of the path into a recursive call; the helper's lifetime is
self-contained to one recursion level:
```c
_Safe static T* _Borrow navigate(Parent* _Borrow p, const Path* _Borrow path, size_t pos) {
    String segment = path->slice(pos, ...);   // local; destroyed at return
    T* _Borrow child = p->get(&_Const segment);
    // tail-call recursion carries child's lifetime, not segment's
    return navigate_further(child, path, next_pos);
}
```

**Fix C — Minimal `_Unsafe` block** when the lookup genuinely has a lifetime the
checker can't model (e.g., hash-map hit is guaranteed to return a pointer into
existing data). Cast through raw pointer:
```c
_Safe JSON_Value* _Borrow lookup(Obj* _Borrow this, const char* k) {
    String key = String::from(k);
    _Unsafe {
        JSON_Value* _Borrow child = (JSON_Value* _Borrow)this->get_value(&_Const key);
        // `key` destroyed at end of block, but the returned borrow points into `this`,
        // not into `key` — checker can't see that.
        return child;
    }
}
```

Use Fix C only when A and B are structurally impossible. Document **why** — next reader
will ask. This is the pattern used by `dotget_value` in parson.

### 3.4 How to read BSC borrow-checker diagnostics

The BSC compiler's borrow diagnostics are more informative than they look at
first. **Always read the `note:` lines, not just the `error:` line** — the
`note:` is where the hint lives.

**Borrow conflict (alias):**
```
file.cbs:22:29: error: cannot borrow `b` as mutable more than once at a time
file.cbs:21:29: note: first mut borrow occurs here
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
file.cbs:12:13: error: use of moved value: `b`
```
The compiler currently does NOT print a `note:` for where `b` was moved. Use
LSP `hover` on `b`'s declaration to see its full ownership flow (it shows
`Moved into foo()` with the exact line).

**Lifetime / borrow returns:**
```
error: no _Borrow qualified type found in the function parameters,
       the return type is not allowed to be _Borrow qualified
```
This explains the rule directly — the function returns a `_Borrow` but has
no `_Borrow` param whose lifetime the return could be tied to. Fix: add a
`_Borrow` parameter whose lifetime matches the returned borrow, or return
an owned value instead.

**Not-obvious messages that trip people up:**
- `does not live long enough` — the compiler name for a local whose
  lifetime is shorter than the context demands (usually a returned
  `_Borrow` pointing to a local). See §3.3 for three fixes.
- `cannot cast between _Owned and raw pointer` — you need
  `__take_from_raw` / `__move_to_raw` for ownership transfer, or
  `(T *)&_Mut *p` / `(T *)&_Const *p` for a non-transferring cast.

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

## 4. Trait Mistakes

### 4.1 Non-pointer trait variable
```c
// _Trait Printable obj;       // error: only pointer form
_Trait Printable* obj = &val;  // correct
```

### 4.2 Missing `struct` keyword
```c
// void S::method(S* this) { ... }               // error (unless typedef-ed)
void struct S::method(struct S* this) { ... }     // correct
```

### 4.3 `_Impl` before methods defined
```c
// Define methods FIRST, then _Impl
void struct Circle::print(struct Circle* this) { ... }
_Impl _Trait Printable for struct Circle;
```

## 5. Nullability Mistakes

### 5.1 `_Owned` pointer without `_Nullable` when it can be null
```c
// int *_Owned p = nullptr;               // error: _Owned is Nonnull by default
int *_Owned _Nullable p = nullptr;        // correct
```

### 5.2 Dereferencing nullable pointer without null check
```c
_Safe void f(int *_Borrow _Nullable p) {
    // *p = 10;                           // error: nullable pointer
    if (p != nullptr) { *p = 10; }       // correct: null check first
}
```

### 5.3 Passing nullable to nonnull parameter
```c
_Safe void bar(int *_Borrow p) {}     // nonnull param
_Safe void f(int *_Borrow _Nullable p) {
    // bar(p);                          // error: nullable to nonnull
    if (p != nullptr) { bar(p); }      // correct: checked
}
```

## 6. Initialization Mistakes

### 6.1 Using variable before initializing
```c
_Safe void f(void) {
    int x;
    // int y = x;                       // error: uninitialized
    x = 42;
    int y = x;                          // correct
}
```

### 6.2 Array element-by-element assignment not counted
```c
_Safe void f(void) {
    int arr[3];
    arr[0] = 1; arr[1] = 2; arr[2] = 3;
    // int x = arr[0];                  // error: arr not considered initialized
    // FIX: use init list or __assume_initialized
    int arr2[3] = {1, 2, 3};
    int x = arr2[0];                    // correct
}
```

### 6.3 Taking address of uninitialized variable
```c
_Safe void f(void) {
    int x;
    // int *_Borrow p = &_Mut x;       // error: x uninitialized
    int x2 = 0;
    int *_Borrow p = &_Mut x2;         // correct
}
```

## 7. Async Mistakes

### 7.1 `_Await` in binary expression
```c
// int result = _Await compute(1) + _Await compute(2);  // error
int a = _Await compute(1);
int b = _Await compute(2);
int result = a + b;
```

### 7.2 Multiple `_Await` in same argument list
```c
// f(_Await g(), _Await h());          // error: multiple _Await at same level
int a = _Await g();
f(a, _Await h());                      // correct: pre-evaluate one
```

## 8. Debugging Runtime Memory Bugs

When BSC code compiles cleanly but **double-frees** or **uses freed memory**
at runtime, follow this triage flow before suspecting the compiler.

### 8.1 Use valgrind, not gdb, to localize double-free

`free(): double free detected in tcache 2` from glibc gives you only the second
free's stack trace under gdb. Valgrind shows BOTH frees and the original `malloc`,
which is what you need to find the aliasing root cause.

```bash
valgrind --error-exitcode=1 --leak-check=no ./binary
```

Look for the "Invalid read" / "Invalid free" report. The "Address X is N bytes inside
a block of size M free'd" line tells you where the same address was freed earlier,
plus the stack at that earlier free.

### 8.2 Rule out test-order pollution before blaming the compiler

If a function works in isolation (standalone repro binary) but fails when called
after other tests in a larger suite, the bug is **state pollution**, not codegen:

- **Mutable globals** (e.g., parser cursors, allocation counters) that earlier
  tests left in a non-zero state
- **Static caches** in your library that don't reset between calls
- **Heap layout sensitivity** — a leak in test N only manifests as a double-free
  in test N+M when allocation sizes happen to alias

Reproduce with: build a minimal `main` that calls **only the failing function**
in a fresh process. If it passes, the bug is contextual.

### 8.3 Inspect the desugared AST (driver mode) before claiming compiler bug

Most "compiler bug" hypotheses for destructor double-frees turn out to be wrong.
Verify with:

```bash
clang -Xclang -ast-dump -fsyntax-only file.cbs -I./include
```

Look for the `varname_is_moved` flag and the `if (!varname_is_moved) ~Type(varname)`
IfStmt for the variable you suspect. If the compiler's machinery is intact, the
bug is in your library's heap-pointer aliasing.

**Do NOT use `clang -cc1 -fsyntax-only` for this** — it lacks system includes,
which makes every `_Owned struct` spuriously "invalid" in the AST.

### 8.4 Common library-level causes of double-free

When the compiler is doing the right thing, the real cause is usually one of:

- **Tagged-struct-as-union**: every instance carries a heap pointer for every
  variant, so two instances can alias if construction shares pointers
  unintentionally. See `/bsc-design` Rule 7 and §2 "Replacing C unions."
- **`safe_swap` between aliased pointers**: a swap that leaves both sides
  pointing at overlapping ownership.
- **Returning a borrow whose underlying owned value is moved by the caller**:
  the borrow becomes dangling.
- **Manual `_Unsafe` byte-assignment overwriting an `_Owned` slot without
  destructing the previous contents**: the old heap pointers leak (single
  copy) or alias (if they were just shifted in by `memmove`).

### 8.5 Triage flow summary

1. Reproduce under valgrind → get both free sites + malloc origin.
2. Test in isolation → confirm/deny test-order pollution.
3. Driver-mode AST dump → confirm compiler destructor insertion is correct.
4. Only THEN consider compiler-level bug. In practice, >90% of double-frees in
   BSC projects trace to library-level aliasing, not codegen.

### 8.6 Known compiler bug: `_Owned` arg in `if`/`while`/`for` condition is not move-tracked

The BSC destructor desugar pass (`SemaBSCDestructor.cpp::VisitCompoundStmt`) only
runs move-tracking for statements whose **outer** type is `BinaryOperator`,
`DeclStmt`, or `CallExpr`. When a function call consuming an `_Owned` argument
appears **inside an `if`/`while`/`for`/`switch` condition**, the outer statement
is `IfStmt` (etc.), so the move-tracking is skipped entirely. The `is_moved`
flag never gets set to 1, and the destructor fires at scope exit on already-freed
memory → double free.

**Symptom:** `free(): double free detected in tcache 2` immediately after a
function call that takes `_Owned` argument(s) and is wrapped in an `if` condition.

**Minimal reproducer (29 lines):**

```c
#include "bishengc_safety.hbs"
#include <stdlib.h>

_Owned struct Box {
_Public:
    int *_Owned data;
    ~Box(Box this) {
        _Unsafe { free((void*)__move_to_raw(this.data)); }
    }
};

_Safe Box Box::new(void) {
    Box b = { .data = safe_malloc(0) };
    return b;
}

_Safe int consume(Box b) { return 1; }   /* takes ownership */

int main(void) {
    Box b = Box::new();
    if (consume(b) == 1) { }  /* BUG: b not marked moved → double free at } */
    return 0;
}
```

**AST evidence** — dump with `clang -Xclang -ast-dump -fsyntax-only`:
- Working pattern (`int r = consume(b); if (r == 1) {}`): AST shows
  `BinaryOperator '=' b_is_moved = 1` after the call.
- Buggy pattern (`if (consume(b) == 1) {}`): NO `b_is_moved = 1` assignment,
  only the initial `b_is_moved = 0` and the destructor `if (!b_is_moved)` check.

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
- Any condition expression containing a `CallExpr` that consumes `_Owned` args

**This bug does NOT apply to**:
- `T result = call(owned);` followed by `if (result ...)` — DeclStmt is checked
- `call(owned);` as a standalone statement — CallExpr is checked
- `lhs = call(owned);` as a top-level assignment — BinaryOperator is checked

**When you suspect this bug:** convert one suspected call site to the workaround
form. If the double-free goes away, you've confirmed it. Apply the same workaround
to all sibling sites in the same scope.

### 8.7 Known compiler bug: destructor of `_Owned` local fires BEFORE a return expression that borrows it

The destructor desugar pass emits the destructor `IfStmt` for each `_Owned` local
as a sibling statement **before** the `ReturnStmt` at scope end. If the return
expression is a call that reads through a borrow of that local
(`return f(&_Const b, ...)`), the call runs **on already-destructed memory** and
returns a wrong value. No crash, no warning — just a silently-corrupt return.

This is distinct from §8.6: that one is a missing move-flag assignment in an
`if`/`while` condition. This one is misordering between destructor insertion
and the `ReturnStmt`'s operand evaluation, even when no move is involved.

**Symptom:** a `_Safe` function returning `_Bool` or `int` that contains an
`_Owned` local and a `return f(...borrow of that local...);` returns the wrong
value. Adding any `_Unsafe { printf(...); }` between the call and the return
makes it "start working" — because the print forces the value into a named
temporary whose lifetime spans the destructor.

**Minimal reproducer (30 lines):**

```c
#include "string.hbs"
#include <stdio.h>

_Safe static String make(void) { _Unsafe { return String::from("x"); } }

_Safe static _Bool buggy(const String* _Borrow a) {
    String b = make();
    return a->equals(&_Const b);   /* BUG: returns 0 even though a == b */
}

_Safe static _Bool stashed(const String* _Borrow a) {
    String b = make();
    _Bool r = a->equals(&_Const b);
    return r;                       /* OK: returns 1 */
}

int main(void) {
    String a = make();
    _Unsafe {
        printf("buggy   = %d\n", (int)buggy  (&_Const a));  /* prints 0 */
        printf("stashed = %d\n", (int)stashed(&_Const a));  /* prints 1 */
    }
    return 0;
}
```

**AST evidence** — dump with `clang -Xclang -ast-dump -fsyntax-only`.

Buggy pattern's `CompoundStmt`:
```
├── DeclStmt: b = make()
├── DeclStmt: b_is_moved = 0
├── IfStmt: if (!b_is_moved) ~String(b)     ← destructor fires HERE
└── ReturnStmt
    └── CallExpr: a->equals(&_Const b)      ← b read AFTER destructor
```

Stashed pattern's `CompoundStmt`:
```
├── DeclStmt: b = make()
├── DeclStmt: b_is_moved = 0
├── DeclStmt: r = a->equals(&_Const b)      ← b read BEFORE destructor
├── IfStmt:  if (!b_is_moved) ~String(b)
└── ReturnStmt: return r
```

Same set of nodes, different order. The pass inserts the destructor `IfStmt` at
the end of the statement list regardless of whether the trailing `ReturnStmt`'s
operand still borrows the owned local.

**Triggering conditions** — all three must hold:
1. The function has an `_Owned` local (`String`, any `_Owned struct`) still in scope at return.
2. The return expression is a `CallExpr` that takes a `*_Borrow` to that local (directly or transitively through another arg).
3. The callee actually **dereferences** that borrow to compute the return value. Callees that ignore the borrow argument don't trigger the bug.

**Workaround** — stash the call result in a named local first:

```c
// BAD — wrong return value
_Safe _Bool check(const String* _Borrow a) {
    String b = make();
    return a->equals(&_Const b);
}

// GOOD — same code, result stashed in a local
_Safe _Bool check(const String* _Borrow a) {
    String b = make();
    _Bool r = a->equals(&_Const b);
    return r;
}
```

The stashing forces the use of `b` into an earlier `DeclStmt`, which completes
before the destructor slot. The `ReturnStmt` then only reads `r` (a plain
`_Bool`, no borrow), so the destructor ordering no longer matters.

**How to notice this bug in the wild:** the values coming back from a helper
function look inverted or nonsensical, but the helper's own logic is correct.
Insert a `printf` between the last borrow-use and the return — if the bug
disappears, you're hitting §8.7. Apply the stash workaround.

**This bug applies to any return-expression shape where the return value depends
on a callee reading through a borrow of an in-scope `_Owned` local**, including:
- `return owned_local.method(...);` where the method reads `this`
- `return helper(&_Const owned_local);`
- `return outer(inner(&_Const owned_local));`

**This bug does NOT apply when:**
- The return expression doesn't reference the `_Owned` local at all
- The return value is already a plain copy computed before the return statement
- The `_Owned` local has been moved out before the return (then the destructor
  is skipped by `b_is_moved=1`, and there's no freed-memory read)

## 9. Quick Reference

| Mistake | Fix |
|---------|-----|
| `_Owned char*` | `char *_Owned` — qualifier after `*` |
| `_Borrow int*` | `int *_Borrow` — qualifier after `*` |
| `&` in `_Safe` | Use `&_Const` or `&_Mut` |
| `int x = i++` in `_Safe` | `i++` ok as statement; result is `void` |
| `_Safe int f()` | `_Safe int f(void)` |
| Partial init in safe | Required only for structs **with pointer fields** |
| Union member in safe (`.`/`->`/`&_Mut`) | Forbidden — use `_Unsafe {}` escape |
| Cast categories in safe | No cross-casts (except `T *_Owned` to `void *_Owned`) |
| `&_Mut` global in safe | Forbidden — only `&_Const` of globals |
| `_Trait T var` | `_Trait T* ptr` |
| Missing `struct` | `struct S` unless typedef-ed |
| Use after move | Use before transferring ownership |
| Owned not freed | `safe_free`, pass, or return before scope ends |
| `_Await` in expr | Assign to variable first |
| Multiple `_Await` in args | Pre-evaluate one: `int a = _Await g(); f(a, _Await h());` |
| `_Owned _Borrow` | Illegal — pick one |
| Borrow of borrow | `T *_Borrow *_Borrow` — restriction (pick single level) |
| `_Owned` without `_Nullable` | Add `_Nullable` if pointer can be null |
| Deref nullable | Null-check first: `if (p != nullptr) { *p = ... }` |
| Array init by element | Use init list `{1,2,3}` or `__assume_initialized` |
| Uninitialized local | Initialize before use; field-level tracking applies |
| Wrong return value from borrow of owned local | Stash into a local first; see §8.7 |

> For safe zone rules, see `bsc-safe-zone` Skill
> For nullability rules, see `bsc-nullability` Skill
> For initialization analysis, see `bsc-initialization` Skill

---


# BiSheng C Design Skill

BSC is not just "C with annotations" — the ownership system changes how APIs are shaped.
This skill covers design decisions you face when **starting from a blank file**, not when
porting existing C.

## 1. Rules of Thumb (read this first)

Eight rules to consult when designing any BSC API. If you only remember one thing,
remember **Rule 2**.

### Rule 1 — Return values, borrow arguments
Return `_Owned` by value; take `_Borrow` as arguments. Only take `_Owned` arguments when
the function truly **consumes** (moves) the value (e.g. `Vec::push`, `set_string`).

```c
// GOOD: caller keeps ownership, function borrows
_Safe String format_greeting(const String* _Borrow name);

// BAD: caller must move a value it probably still wants
_Safe String format_greeting(String name);
```

### Rule 2 — Make the `_Unsafe` surface as small as possible
Don't mark whole functions `_Unsafe` just because one line needs it. Wrap the minimum
with `_Unsafe { ... }` and keep the function's interface `_Safe`. An `_Unsafe` interface
is **contagious** — every caller pays the cost.

```c
// GOOD: interface _Safe, only the cast is unsafe
_Safe String from_cstr(const char* s) {
    _Unsafe { return String::from(s); }
}

// BAD: whole function is _Unsafe for one line's sake
_Unsafe String from_cstr(const char* s) {
    return String::from(s);
}
```

### Rule 3 — Choose `T` vs `T *_Owned` deliberately

This is a real design decision, not a default. Both are valid; pick based on the type's
size, lifetime, and use sites.

**Return `T` (by value) when:**
- The type is **small to medium** (~< few hundred bytes) — moves are cheap.
- The caller will use it locally and let it drop at scope exit.
- Nullability isn't needed (no "no result" case to represent).
- You want zero-allocation construction.

```c
_Safe String String::new(void);                       // small, local use
_Safe JSON_Value json_parse_file(String filename);    // medium, owned by caller
```

**Return `T *_Owned` when:**
- The type is **large** — pointer-move is `O(1)`, value-move copies bytes.
- The result may be **null** (`T *_Owned _Nullable`) — value types can't naturally
  represent absence without `Option<T>` overhead.
- The result will be **stored in a container** that holds pointers (`Vec<Node *_Owned>`
  for graph/tree nodes — recursive types can't be value-stored).
- The caller's lifetime model needs **explicit `safe_free`** (e.g., handing off to
  C code, custom allocators).

```c
_Safe Buffer *_Owned Buffer::with_capacity(size_t mb);   // large
_Safe Node *_Owned _Nullable find(Tree* _Borrow t, Key k);  // may be absent
```

**Reality check:** parson uses both. `json_parse_file` returns `JSON_Value` by value (the
struct is ~100 bytes), but internally `JSON_Value_Value` holds `JSON_Object *_Owned`
and `JSON_Array *_Owned` because those subtypes are heap-allocated and need to be
nullable. Don't assume value-return is always right; assume **the right choice depends
on size and nullability**.

### Rule 4 — Many `_Const` readers OR one `_Mut` writer (never both)

`_Const` borrows compose: any number of immutable borrows can coexist on the same value.
What the checker forbids is **overlapping a `_Mut` with anything else** — another `_Mut`,
or any `_Const`.

```c
// FINE: many readers, no writer
const T* _Borrow r1 = &_Const x;
const T* _Borrow r2 = &_Const x;
const T* _Borrow r3 = &_Const x;
read(r1); read(r2); read(r3);   // all OK

// BAD: writer overlaps reader
const T* _Borrow r = &_Const x;
T* _Borrow w = &_Mut x;          // error: r is still live
modify(w);

// BAD: two writers overlap
T* _Borrow w1 = &_Mut x;
T* _Borrow w2 = &_Mut x;          // error: w1 is still live
```

**Design implication:** if your API needs multiple readers, take `const T* _Borrow` and
pass freely. If it needs to mutate, take `T* _Borrow` (mut) and ensure no other borrow is
live during the call. If you find yourself wanting overlapping `_Mut` borrows, the design
is wrong — restructure.

```c
// COMMON DESIGN ERROR: tries to mut-borrow `val` twice
JSON_Object* _Borrow obj = val.get_object();   // mut borrow #1
val.validate(&_Mut schema);                     // mut borrow #2 — conflicts

// FIX: scope the first borrow tightly
{
    JSON_Object* _Borrow obj = val.get_object();
    obj->set_string(...);
}   // borrow #1 ends here
val.validate(&_Mut schema);   // now OK
```

### Rule 5 — Destructors own, functions move
`_Owned struct` destructors fire **automatically** on scope exit. Don't write explicit
`free_*(ptr)` functions unless the type is heap-allocated and held by a raw pointer
(i.e. the destructor can't reach it).

```c
_Owned struct Config {
    String name;     // ~String fires automatically
    Vec<int> values; // ~Vec fires automatically

    ~Config(Config this) {
        // usually EMPTY — sub-field destructors run on their own
    }
};
```

### Rule 6 — Members for dispatch, free functions for everything else
Use `Type::method(...)` when (a) the function logically belongs to the type, (b) you
want `this->method()` dot-syntax at call sites, or (c) you need trait dispatch.
Otherwise, free functions are simpler and compose better.

```c
// Member: belongs to the type, reads naturally
_Safe size_t String::length(const String* _Borrow this);

// Free: utility, no natural "owner"
_Safe String json_parse_file(String filename);
```

### Rule 7 — Pick the unsafe seam deliberately
Every BSC library has at least one `_Unsafe` seam. Place it at the **boundary** where
BSC's model doesn't match reality:

- **FFI / system calls** (`fopen`, `read`, pointer arithmetic on buffers)
- **Interior mutability / shared references** (reference-counted containers like
  `Rc<T>` expose `_Unsafe` peek methods)
- **Performance-critical hot paths** (where the checker would force unnecessary clones)

Lookups that may miss are **not** a seam — return `T *_Borrow _Nullable` (compile-time
nullability tracking keeps the call site `_Safe`). See Rule 8.

Never put the seam in the middle of business logic.

### Rule 8 — Prefer `_Nonnull`; reach for `_Nullable` only when "absent" is real

`_Owned` and `_Borrow` default to `_Nonnull`. Keep them that way unless the API genuinely
has a no-result/optional/absent case to represent. `_Nullable` forces every use site to
null-check before deref — choosing it when the pointer is never actually null just adds
caller burden for no benefit.

**Keep default `_Nonnull`** when:
- The parameter is required (no "absent input" case)
- The return is always produced when the function returns successfully
- The struct field is always populated after construction

**Reach for `_Nullable`** when:
- Allocation may fail and you surface that: `T *_Owned _Nullable try_alloc(size_t)`
- Cleanup paths hold a pointer that may not have been set: `Node *_Owned _Nullable item = nullptr;`
- A struct field is legitimately optional
- A setter accepts "clear" as a valid input: `void set_cache(Cache *_Owned _Nullable c)`

```c
// GOOD — Nonnull by default; caller doesn't null-check
_Safe void render(const Canvas *_Borrow c, const Frame *_Borrow f);

// GOOD — allocation may fail, nullable surfaces it
_Safe Buffer *_Owned _Nullable try_create_buffer(size_t n);

// BAD — declared _Nullable out of caution; callers null-check for no reason
_Safe void render(const Canvas *_Borrow _Nullable c, const Frame *_Borrow _Nullable f);
```

Changing a pointer's nullability (Nonnull ↔ Nullable) on an existing API is a **breaking
change** — every caller's null-check assumption shifts. Decide at design time, not patch time.

> For compile-time nullability tracking mechanics and null-check patterns, see `bsc-nullability` Skill.

---

## 2. Designing Types

### Value type, `_Owned struct`, or trait?

| Your type has... | Use |
|---|---|
| Plain data (no heap pointers, no cleanup) | Plain `struct` (not `_Owned`) |
| Fields that own heap memory (`String`, `Vec`, `*_Owned`) | `_Owned struct` |
| Needs dynamic dispatch (multiple "kinds" behind one interface) | `_Trait` + `_Impl` |
| A closed set of variants (like a union) | `_Owned struct` with a tag field + inner union replacement |

**Don't reach for `_Trait` unless you actually need dynamic dispatch.** If you know the
concrete type at compile time, a plain `_Owned struct` or generic `<T>` is faster and
clearer.

### Replacing C unions

C unions let you put a `double`, `char*`, and a pointer all in the same storage slot.
In BSC that's unsound: the destructor can't know which variant is active, so it can't
run the right field's destructor.

**Two options:**

1. **Tagged struct** — all fields coexist; destructor runs over all of them (even
   inactive ones). Simple but wastes memory. Parson's `JSON_Value_Value` does this,
   with a FIXME comment acknowledging the cost.

2. **Trait-based sum type** — one trait with one `_Impl` per variant. Dynamic dispatch
   overhead, but memory-efficient and type-safe. Use when variants have very different
   sizes.

**Rule of thumb:** if the largest variant is <3× the smallest, use tagged struct. If
they're wildly different sizes (e.g., a variant holds a 1KB buffer), use traits.

### Destructor design

The destructor body is usually **empty**. BSC auto-inserts destructor calls for every
`_Owned` field. Only write explicit cleanup when:

- The struct holds a **raw pointer** to heap memory (not `*_Owned`). You must
  `safe_free` it manually.
- There's a **resource** other than memory (file handle, socket, lock) that needs
  release.
- You need to run **logic** before cleanup (logging, notifying observers).

```c
_Owned struct FileHandle {
    FILE *_Owned fp;   // destructor fires automatically? NO — FILE* has no destructor

    ~FileHandle(FileHandle this) {
        _Unsafe { fclose(__move_to_raw(this.fp)); }
    }
};
```

---

## 3. Designing APIs

### Value-in, value-out vs. borrow-in, borrow-out

```c
// Pattern A: ownership transfer
_Safe JSON_Object JSON_Object::new(void);            // produces owned value
_Safe void Obj::set_value(Obj* _Borrow this, JSON_Value v);  // consumes `v`

// Pattern B: read-only access
_Safe const String* _Borrow Obj::get_name(const Obj* _Borrow this, size_t i);
_Safe size_t Obj::get_count(const Obj* _Borrow this);

// Pattern C: mutation via borrow
_Safe void Obj::clear(Obj* _Borrow this);
```

**Rule:** read → `_Borrow this` + `_Borrow` returns. Mutate → `_Borrow this` (mut)
+ `void` return or status code. Construct → `_Owned` return, no `this`.

### Returning `_Borrow` that depends on a local

This bites everyone eventually. If you compute a local `String` and want to return a
`_Borrow` to something looked up through it, the checker rejects it because the local
dies at scope exit.

**Three legitimate fixes:**

1. **Restructure** — take the key by borrow from the caller:
   ```c
   _Safe T* _Borrow lookup(Table* _Borrow t, const String* _Borrow key);
   ```

2. **Recursion** — if the local is a transformation of an input, pass the transformed
   value into a recursive call where its lifetime is self-contained.

3. **Minimal `_Unsafe` seam** — for lookups that the checker can't model (hash-map hits),
   cast through a raw pointer inside a tight `_Unsafe` block. Document why. (Parson's
   `dotget_value` does this.)

### Member function layout

```c
// Declare in .hbs
_Safe RetType TypeName::method(TypeName* _Borrow this, ArgT arg);

// Define in .cbs — same signature
_Safe RetType TypeName::method(TypeName* _Borrow this, ArgT arg) {
    ...
}

// Call
obj->method(arg);     // sugar for TypeName::method(obj, arg)
```

For `_Safe` member functions, `this` is **always** a `_Borrow` (const or mut) or the
value type (for constructors). Never raw `T*`.

### Constructor pattern

BSC has no special constructor syntax. Use `Type::new` (and variants `with_capacity`,
`from`, `default`) as a convention:

```c
_Safe String String::new(void);
_Safe String String::with_capacity(size_t cap);
_Unsafe String String::from(const char* cstr);

_Safe Config Config::new(void);
_Safe Config Config::from_file(String path);
```

---

## 4. Designing Ownership Flow

### Where ownership lives

For every heap allocation, decide: **who owns it, for how long, and how does it get
freed?** Then make the types reflect the answer.

```c
// Owner: the struct. Lifetime: with the struct. Freed: by destructor.
_Owned struct Cache { Vec<Entry> entries; };

// Owner: the caller of add(). Lifetime: until it's moved into the vec.
_Safe void Cache::add(Cache* _Borrow this, Entry e);  // consumes `e`

// Owner: the cache. Returned as a borrow for read-only use.
_Safe const Entry* _Borrow Cache::get(const Cache* _Borrow this, size_t i);
```

### Move semantics at API edges

When a function takes `_Owned T` (or `T` by value for an owned type), the caller loses
access to the variable after the call. Design your API so the caller either:

- **Moves it in deliberately** (e.g. `vec.push(item)` — item is consumed, caller expects that)
- **Passes a clone** if they need to keep using the value (`vec.push(item.clone())`)

Don't have "sometimes consumes, sometimes doesn't" functions — pick one and stick to it.

### Sharing: avoid, or use `Rc<T>`

BSC is single-owner by default. If two places need to own the same value, use
`Rc<T>` (reference-counted) from stdlib-advanced. Don't invent your own sharing scheme —
you'll break the ownership invariants.

### Sharing long-lived read-only state with worker threads

`Rc<T>` is single-threaded. For immutable data that must be readable from worker threads
for the lifetime of the process (config, router, lookup tables), the correct pattern is:

1. Heap-allocate with `safe_malloc` to get a stable address.
2. Call `__move_to_raw` inside an `_Unsafe` block to transfer ownership to a raw pointer.
   No destructor will run on it — this is an intentional process-lifetime allocation.
   Document it.
3. Store the raw pointer as `const T* _Nonnull` in a plain (non-`_Owned`) shared context
   struct passed to each thread.
4. Cross the thread boundary only with plain copy types (`int` fds, indices). Never pass
   `_Borrow` or `_Owned` pointers across threads. `_Borrow → raw` is **forbidden in both
   `_Safe` and `_Unsafe`** — there is no cast from a `_Borrow` pointer to a raw pointer,
   anywhere.

```c
// In _Unsafe block inside the thread-pool setup function:
Config *_Owned cfgp = safe_malloc(config);   // stable heap address; takes ownership
Router *_Owned rtp  = safe_malloc(router);

// Intentional process-lifetime allocation — no paired free.
static struct ServerCtx ctx;
ctx.config = (const Config* _Nonnull)__move_to_raw(cfgp);
ctx.router = (const Router* _Nonnull)__move_to_raw(rtp);

// Worker threads reconstruct a _Borrow from the raw pointer:
_Safe void worker(int fd, void* _Nonnull ctx_raw) {
    struct ServerCtx* ctx = _Unsafe((struct ServerCtx*)ctx_raw);
    const Config* _Borrow cfg = _Unsafe(&_Const *(ctx->config));
    ...
}
```

The explicit `(const T* _Nonnull)` cast is required when assigning into a `_Nonnull`-typed
field, because `__move_to_raw` returns a nullable raw pointer and the field's declared type
enforces nonnull. The `ServerCtx` struct itself must be `static` (or heap-allocated) so its
address remains valid after the setup function returns.

---

## 5. Designing the `_Safe` / `_Unsafe` boundary

### Pick the boundary at design time, not during debugging

Before writing code, list which functions will be `_Safe` and which `_Unsafe`. Common
library structure:

```
Public API (.hbs)
  ├── _Safe for 90% of the surface
  └── _Unsafe for:
        - Constructors that take raw C strings (const char*)
        - Functions that interop with existing C libraries
        - Destructors that close system resources

Internal impl (.cbs)
  ├── _Safe where the model permits
  └── _Unsafe blocks (NOT whole functions) for:
        - pointer arithmetic
        - aliasing that the checker over-rejects
```

### When to use `_Unsafe` blocks inside `_Safe` functions

Totally legitimate when:

- You need `printf`/`puts` (formatted output is considered unsafe in BSC)
- You're doing pointer arithmetic over a known-safe buffer (`string->get(i)` returning a raw char pointer)
- You're casting between `_Owned` and raw for `__take_from_raw` / `__move_to_raw` (C FFI)

Not legitimate for:

- Skipping the borrow checker because it's "annoying"
- Bypassing a diagnostic you don't understand — figure out why it fires first

---

## 6. Anti-Patterns

### Anti-pattern: `_Unsafe` all the way down
Symptom: every function is `_Unsafe`. You're writing C with a .cbs extension.
Fix: mark the public API `_Safe` and push the `_Unsafe` parts into blocks inside each
function. The checker still helps you at the boundaries.

### Anti-pattern: God struct
Symptom: one `_Owned struct` with 15 fields, most unused in most code paths.
Fix: split into smaller structs composed via `_Owned` fields. Destructors compose;
borrows compose; design stays modular.

### Anti-pattern: returning raw `T*` instead of `T *_Borrow`
Symptom: a lookup returns `T*` (raw) instead of `T *_Borrow`, forcing callers into
`_Unsafe` just to use it.
Fix: if the function always succeeds, return `T *_Borrow`. If it can fail, return
`T *_Borrow _Nullable` — compile-time nullability tracking keeps callers `_Safe` while
representing the miss case.

### Anti-pattern: destructor that does too much
Symptom: destructor reaches into unrelated subsystems, calls logging, modifies global state.
Fix: destructors should only release resources owned by `this`. Side effects belong
in explicit methods the caller invokes.

### Anti-pattern: designing for C first, then "porting"
Symptom: you wrote a C-style API (`JSON_Value* parse(const char*)`) and are now
fighting the borrow checker.
Fix: start from the BSC types (`_Owned JSON_Value parse(String)`) and let the
signatures drive the implementation.

---

## 7. A Worked Example

A simple key-value store, designed BSC-first:

```c
// In kvstore.hbs
#include "string.hbs"
#include "vec.hbs"

_Owned struct KVEntry {
    String key;
    String value;
};

_Owned struct KVStore {
_Public:
    Vec<KVEntry> entries;

    ~KVStore(KVStore this) {
        // empty — Vec<KVEntry> auto-destructs, which auto-destructs each KVEntry,
        // which auto-destructs each String.
    }
};

_Safe KVStore KVStore::new(void);
_Safe void KVStore::set(KVStore* _Borrow this, String key, String value);
_Safe const String* _Borrow KVStore::get(const KVStore* _Borrow this, const String* _Borrow key);
_Safe size_t KVStore::len(const KVStore* _Borrow this);
```

Design notes:
- **Rule 1:** `new()` returns by value, mutating methods take `_Borrow this`, read methods take `const _Borrow this`.
- **Rule 3:** `KVStore` is a value type — no `*_Owned` needed at the API.
- **Rule 5:** Destructor is empty; field destructors handle everything.
- **Rule 7:** The `_Unsafe` seam is only needed inside `set` if we want to dedupe
  (lookup-then-insert on a linear scan is fine `_Safe`; a hash probe would need it).

---

## 8. Quick Reference

| Question | Answer |
|---|---|
| Should I return `T` or `T *_Owned`? | `T` for small + non-null + local use; `*_Owned` for large, nullable, or container-stored |
| Should I take `T`, `T *_Owned`, or `T *_Borrow`? | `_Borrow` for read, mut-`_Borrow` for modify, value/`_Owned` for consume |
| Should this be `_Safe` or `_Unsafe`? | `_Safe` unless you can't — then wrap `_Unsafe` blocks inside |
| Do I need a destructor body? | Only if there's a raw pointer, a non-memory resource, or custom cleanup logic |
| Should this be a member or a free function? | Member if it logically belongs to the type or you want dot-syntax; free otherwise |
| Union or trait sum type? | Tagged struct for small variants; trait for wildly-sized variants |
| Can I share ownership? | Use `Rc<T>` from stdlib-advanced; don't invent sharing schemes |

Before you write a single line of BSC: sketch the types first, annotate who owns
what, decide where the `_Unsafe` seams go. The code almost writes itself after that.

---


# BSC 头文件接口标注检查

## 核心原则

**头文件标注错误是下游大量告警的根因。先修头文件，再修源文件。**

## 标注原则

### `_Safe` 修饰

**所有头文件声明和函数指针定义都必须补充 `_Safe` 修饰。**

没有 `_Safe` 修饰的函数，其他 `_Safe` 函数调用时会报错："调用了 unsafe 函数"。

```c
// 错误：没有 _Safe 修饰
_Safe void process(int *_Borrow p);

// 函数指针也需要 _Safe
typedef void (*callback_t)(int *_Borrow p);          // 错误
typedef _Safe void (*callback_t)(int *_Borrow p);    // 正确
```

### 函数参数标注

| 参数语义 | 正确标注 | 说明 |
|---------|---------|------|
| 只读访问 | `const T *_Borrow` | 不动数据 |
| 修改但不转移 | `T *_Borrow` | 修改指针指向的值，但不转移所有权 |
| 转移所有权 | `T *_Owned` | 调用后原指针失效 |
| 指针算术/遍历 | `T *` | 裸指针 |
| 数组下标访问 | `T *_Borrow _ArrayElem` | 需要 `[]` 或 `++`/`--` |

### 函数返回值标注

| 返回值语义 | 正确标注 | 说明 |
|-----------|---------|------|
| 返回入参的借用 | `T *_Borrow` | **必须有 `_Borrow` 参数**，生命周期绑定 |
| 返回新分配 | `T *_Owned` | 调用者负责释放 |
| 返回静态/全局数据 | `T *`（裸指针） | 无生命周期约束 |
| 返回临时值 | `T *`（裸指针） | 函数结束即失效 |

**注意：没有 `_Borrow` 参数时，返回 `_Borrow` 是编译错误。**

```c
// 错误：返回 _Borrow 但没有 _Borrow 参数
const char *_Borrow get_name(void);

// 正确：返回值的生命周期绑定到参数
const char *_Borrow get_name(const Struct *_Borrow this);

// 正确：返回新分配的数据
char *_Owned create_name(void);

// 正确：返回静态数据（裸指针）
char *get_version(void);
```

### 返回借用的生命周期规则

| 场景 | 返回值生命周期 |
|------|---------------|
| 一个 `_Borrow` 参数 | = 该参数的生命周期 |
| 多个 `_Borrow` 参数 | = 所有参数生命周期的并集 |
| 无 `_Borrow` 参数 | **编译错误** |

```c
// 场景1：一个 _Borrow 参数
const char *_Borrow get_name(const Struct *_Borrow this) {
    return this->name;  // 生命周期 = this
}

// 场景2：多个 _Borrow 参数
const char *_Borrow get_common(const Struct *_Borrow a, const Struct *_Borrow b) {
    return a->name;  // 生命周期 = a 和 b 的并集
}

// 场景3：无 _Borrow 参数（编译错误）
const char *_Borrow get_static(void);  // 错误：没有 _Borrow 参数
```

### 结构体成员标注

| 场景 | 规则 |
|------|------|
| 全局变量的结构体 | 成员指针不能是 `_Owned`，用裸指针 |
| 嵌套结构体 | 成员指针不能是 `_Owned`，用裸指针 |
| 可空指针 | 用 `_Nullable` + 检查 |

### `_ArrayElem`

需要下标 `[]` 或算术 `++`/`--` 时使用 `_ArrayElem`。

### `_Nullable`

指针可能为 NULL 时添加 `_Nullable`，使用前必须检查。

### 二级指针

二级指针的标注规则：

| 组合 | 声明 | 结果 | 说明 |
|------|------|------|------|
| 1 | `T *_Borrow *pp` | ✅ | 外层裸指针，内层借用 |
| 2 | `T **_Borrow pp` | ✅ | 外层借用，内层裸指针 |
| 3 | `T *_Owned *_Borrow pp` | ✅ | 外层借用，内层 owned |
| 4 | `T *_Borrow *_Borrow pp` | ❌ | 不能嵌套借用 |
| 5 | `T *_Borrow *_Owned pp` | ✅ | 外层 owned，内层借用 |
| 6 | `T *_Owned *_Owned pp` | ✅ | 两层都是 owned |
| 7 | `T **_Owned pp` | ✅ | 外层 owned，内层裸指针 |
| 8 | `T *_Owned *pp` | ✅ | 外层裸指针，内层 owned |

### 调用点 vs 函数实现的责任

| 组合 | 调用点责任 | 函数实现责任 |
|------|-----------|-------------|
| 1 | 分配 `pp`，确保 `*pp` 有效 | 不释放 |
| 2 | 分配 `pp` 和 `*pp`，确保有效 | 不释放 |
| 3 | 分配 `pp`，`*pp` 由被调用者释放 | 释放 `*pp` |
| 5 | 分配 `pp`，传递所有权给函数 | 释放 `pp`，不释放 `*pp` |
| 6 | 分配 `pp` 和 `*pp`，传递所有权给函数 | 释放 `*pp` 和 `pp` |
| 7 | 分配 `pp` 和 `*pp`，传递所有权给函数 | 释放 `*pp` 和 `pp` |
| 8 | 分配 `pp`，`*pp` 由被调用者释放 | 释放 `*pp` |

### 释放示例

```c
#include "bishengc_safety.hbs"

// 分配
int *_Owned _ArrayElem _Nullable arr = SAFE_CALLOC(int, 10);

// 释放
SAFE_FREE(arr);

// 交换
SAFE_SWAP_ARR(&arr1, &arr2);
```

**调用点 vs 函数实现的责任：**

| 组合 | 调用点责任 | 函数实现责任 |
|------|-----------|-------------|
| 1 | 分配 `pp`，确保 `*pp` 有效 | 不释放 |
| 2 | 分配 `pp` 和 `*pp`，确保有效 | 不释放 |
| 3 | 分配 `pp`，`*pp` 由函数释放 | 释放 `*pp` |
| 5 | 分配 `pp`，传递所有权给函数 | 释放 `pp`，不释放 `*pp` |
| 6 | 分配 `pp` 和 `*pp`，传递所有权给函数 | 释放 `*pp` 和 `pp` |
| 7 | 分配 `pp` 和 `*pp`，传递所有权给函数 | 释放 `*pp` 和 `pp` |
| 8 | 分配 `pp`，`*pp` 由函数释放 | 释放 `*pp` |

### 含指针的结构体

含 `_Borrow` 或 `_Owned` 成员的结构体，**结构体指针必须用裸指针**（不能用 `_Borrow`/`_Owned`）。

```c
struct WithPtr {
    int *_Borrow data;  // 成员是 borrow
    char *_Owned name;  // 成员是 owned
};

// ✅ 正确：结构体指针用裸指针
void func(struct WithPtr *s);

// ❌ 错误：结构体指针不能用 _Borrow
void func(struct WithPtr *_Borrow s);  // 编译报错
```

**释放 `_Owned` 成员需要用 `__move_to_raw`：**

```c
void free_struct(struct WithPtr *s) {
    _Unsafe { free(__move_to_raw(s->name)); }
    _Unsafe { free(s); }
}
```

## 禁用特性

本次迁移不使用：
- `_Owned struct`
- 泛型（仅__bishengc分支下受限使用，仅inline函数使用）
- 成员函数
- Trait

## 详细约束

测试报告见 [assets/constraints-test-report.md](assets/constraints-test-report.md)

---


# BiSheng C Initialization Analysis Skill

## 1. Overview

BSC performs compile-time data-flow analysis to ensure variables are initialized before use. Analysis tracks initialization at the **struct field level**. By default active in `_Safe` zones; configurable via `-uninit-check`.

## 2. Rules

### Rule 1: All locals must be initialized before use

```c
_Safe void example(void) {
    int x;
    int y = x;  // error: use of uninitialized value: `x`
}
```

### Rule 2: Field-level tracking for structs

Partial field initialization is detected. When all fields are initialized, the struct auto-promotes to fully initialized.

```c
struct Pair { int a; int b; };

_Safe void partial(void) {
    struct Pair p;
    p.a = 1;
    struct Pair q = p;  // error: p.b uninitialized
}

_Safe void full(void) {
    struct Pair p;
    p.a = 1;
    p.b = 2;           // all fields done → p auto-promotes
    struct Pair q = p;  // ok
}
```

### Rule 3: All control-flow paths must initialize

```c
_Safe void example(int cond) {
    int x;
    if (cond) { x = 1; }
    // else path: x uninitialized
    int y = x;  // error: use of possibly uninitialized value: `x`
}
```

### Rule 4: Address-of is a use

Taking `&`, `&_Mut`, or `&_Const` of an uninitialized variable is an error. Exception: `ensure_init` parameters and `__assume_initialized` arguments.

```c
_Safe void example(void) {
    int x;
    int *_Borrow p = &_Mut x;  // error: use of uninitialized value: `x`
}
```

### Rule 5: Functions must initialize return values on all paths

```c
_Safe int example(int cond) {
    if (cond) { return 1; }
}  // error: return value may not be initialized on all paths
```

### Rule 6: Array element assignment does NOT initialize

Element-by-element assignment does not mark an array as initialized. Arrays must use init lists or `__assume_initialized`.

```c
_Safe void bad(void) {
    int arr[3];
    arr[0] = 1; arr[1] = 2; arr[2] = 3;
    int x = arr[0];  // error: arr still uninitialized
}

_Safe void good(void) {
    int arr[3] = {1, 2, 3};  // ok: init list
    int x = arr[0];
}

_Safe void assume(void) {
    int arr[3];
    arr[0] = 1; arr[1] = 2; arr[2] = 3;
    _Unsafe { __assume_initialized(&arr); }
    int x = arr[0];  // ok
}
```

This also applies to array fields inside structs:

```c
typedef struct { int a[2]; int b; } ArrStruct;

_Safe void bad(void) {
    ArrStruct s;
    s.a[0] = 1; s.a[1] = 2; s.b = 3;
    ArrStruct t = s;  // error: s.a uninitialized
}

_Safe void good(void) {
    ArrStruct s = {{1, 2}, 3};
    ArrStruct t = s;  // ok
}
```

### Rule 7: Union — writing any member initializes the whole union

```c
// Compile with -uninit-check=all (union access forbidden in safe zones)
union U { int a; float f; };

void example(void) {
    union U u;
    u.a = 42;
    float f = u.f;  // ok: entire union initialized via u.a
}
```

Writing a struct member within a union variant also initializes the whole union. Known limitation: cross-variant reads of unwritten bytes pass without error.

### Rule 8: Nested structs — arbitrary depth tracking

```c
struct Inner { int x; int y; };
struct Outer { struct Inner inner; int z; };

_Safe void example(void) {
    struct Outer o;
    o.inner.x = 1;
    o.inner.y = 2;  // inner auto-promotes
    o.z = 3;        // o auto-promotes
    struct Outer p = o;  // ok
}
```

### Rule 9: Global and static variables are implicitly initialized

```c
static int global_count;

_Safe void example(void) {
    int x = global_count;  // ok: guaranteed zero-initialized by C spec
}
```

## 3. `__attribute__((ensure_init))`

A parameter attribute that establishes an initialization contract:
- **Caller side**: after the call, `*param` is marked as initialized
- **Callee side**: compiler verifies `*param` is initialized on all return paths

```c
void init_int(int *__attribute__((ensure_init)) out);

_Safe void caller(void) {
    int x;
    _Unsafe { init_int(&x); }  // x marked initialized after call
    int y = x;                  // ok
}

// Compiler validates the contract:
void good_init(int *__attribute__((ensure_init)) out) {
    *out = 42;  // ok
}

void bad_init(int *__attribute__((ensure_init)) out) {
}  // error: ensure_init parameter 'out' not initialized at return
```

### Field-level partial initialization

```c
struct Pair { int a; int b; };
void init_field(int *__attribute__((ensure_init)) p);

_Safe void example(void) {
    struct Pair p;
    _Unsafe {
        init_field(&p.a);  // only p.a marked
        init_field(&p.b);  // p.b marked → p auto-promotes
    }
    struct Pair q = p;  // ok
}
```

### Safe zone usage

```c
_Safe void init_safe(int *_Borrow __attribute__((ensure_init)) out);

_Safe void caller(void) {
    int x;
    init_safe(&_Mut x);  // ok in safe zone with &_Mut
    int y = x;            // ok
}
```

### Restrictions before `*param` is initialized

Cannot reassign or alias the `ensure_init` pointer before fulfilling the contract:

```c
void bad(int *__attribute__((ensure_init)) out) {
    int local;
    out = &local;   // error: cannot reassign before *out initialized
}

void bad2(int *__attribute__((ensure_init)) out) {
    int *p = out;   // error: cannot alias before *out initialized
}
```

After initialization, free use is allowed:

```c
void ok(int *__attribute__((ensure_init)) out) {
    *out = 42;       // contract fulfilled
    int *p = out;    // ok: *out already initialized
    out = &local;    // ok
}
```

### Delegation

`ensure_init` can delegate to another `ensure_init` function:

```c
void init_val(int *__attribute__((ensure_init)) out);

void init_delegated(int *__attribute__((ensure_init)) out) {
    init_val(out);  // ok: delegates to another ensure_init
}
```

### Redeclaration rules

Same safety-level redeclarations must be consistent (both have `ensure_init` or neither). Different safety levels (`_Safe` vs non-safe) are independent overloads where differences are allowed.

### Function pointer compatibility

`ensure_init` is part of the function type. Cannot assign a non-`ensure_init` function to an `ensure_init` function pointer:

```c
typedef _Safe void (*InitFn)(int *__attribute__((ensure_init)) _Borrow out);

_Safe void has_attr(int *__attribute__((ensure_init)) _Borrow out) { *out = 1; }
_Safe void no_attr(int *_Borrow out) { *out = 1; }

_Safe void test(void) {
    InitFn fn = has_attr;  // ok
    // InitFn fn2 = no_attr;  // error: missing ensure_init
}
```

Indirect calls through function pointers support `ensure_init` tracking:

```c
_Safe void indirect_call(InitFn fn) {
    int x;
    fn(&_Mut x);   // x marked initialized via ensure_init
    int y = x;     // ok
}
```

## 4. `__attribute__((ensure_init_if_ret(arg)))`

A **conditional** init contract: the pointed-to memory is only required to be
initialized when the function **returns `arg`**. This models the common C idiom
of an out-param that's filled only on success and left untouched on failure —
which plain `ensure_init` (which demands init on *all* return paths) cannot
express.

```c
// fills *info only when it returns 0
_Safe unsigned int Init(Info *_Borrow __attribute__((ensure_init_if_ret(0))) info);

_Safe unsigned int example(void) {
    Info info;                                  // no redundant init needed
    unsigned int ret = Init(&_Mut info);
    if (ret != 0) return ret;                   // failure path: info still uninit
    unsigned int size = GetSize(&_Const info);  // ok: on ret==0, info is initialized
    return 0;
}
```

Use this instead of pre-initializing the variable redundantly, or instead of an
unsafe `__assume_initialized` (which would skip verifying the callee actually
initializes it).

### Declaration rules

- **Parameters only** — not globals or locals.
- The parameter must be a **raw pointer or mutable borrow to a non-`const` type**
  (`int *`, `int *_Borrow`; not `const int *_Borrow`).
- The function's **return type must be an integer type or `_Bool`**.
- `arg` must be an **integer literal** (may be negative; not a float or char).
- **Mutually exclusive with `ensure_init`** on the same parameter.

### Redeclaration & function-pointer compatibility

- Same-safety-level redeclarations must agree on presence **and** `arg`. If an
  `_Unsafe` declaration carries it, the paired `_Safe` declaration's matching
  parameter must carry it with the same `arg`.
- Assigning a function **without** the contract to a function-pointer type that
  **has** it is an error; the reverse (strong→weak) is allowed. If both sides
  have it, the `arg` values must match.

### Caller side

You may take `&`/`&_Mut` of an uninitialized variable **only if** the resulting
expression is passed **directly** as the `ensure_init_if_ret` argument (binding
it to a borrow first is an error). After the call, the variable counts as
initialized **only on the branch where the return value equals `arg`**:

```c
_Safe int bar(int *_Borrow __attribute__((ensure_init_if_ret(0))));

_Safe void good(void) {
    int a;
    int res = bar(&_Mut a);
    if (res != 0) return;     // bail on the non-arg path
    int b = a;                // ok: here res==0, so a is initialized
}
_Safe void bad(void) {
    int a;
    (void)bar(&_Mut a);
    int b = a;                // error: no return-value check, a may be uninit
}
```

The return-value check may be written `e == v`, `e != v`, `v == e`, or `v != e`
(`v` an integer/`_Bool` literal). `e` may be the call itself, or a variable that
was assigned the call's result directly and not address-taken / re-borrowed /
reassigned in between. (Sub-comparisons buried inside `&&`/`||` are **not**
recognized as the check.)

### Callee side

`*p` starts uninitialized; on the "return `arg`" path it must be fully
initialized (all struct fields) or it's an error. Repointing `p`, or assigning
`p` to another pointer, is allowed but only **after** `*p` is initialized.

```c
typedef struct { int a; int b; } S;
_Safe unsigned int ok(int a, S *_Borrow __attribute__((ensure_init_if_ret(0))) p) {
    if (a == 2) return 1;       // return-1 path: no init required
    p->a = 1; p->b = 2;
    return 0;                   // return-0 path: fully initialized
}
```

### Known limitations (conservative false errors)

The check is a flow-sensitive reaching-definition analysis — no loop trip-count
reasoning, no path correlation:
- A loop body is treated as possibly executing 0 times, even with a constant
  bound — initialize before the loop or use `do-while`.
- Two separate `if`s testing the same variable are treated as independent —
  merge the checks into one `if`.
- Copying the return value into a local that is later reassigned / address-taken
  drops the association with the call.

## 5. `__assume_initialized`

Built-in function to mark a variable as initialized at a program point. No contract verification — user guarantees correctness.

```c
_Safe void example(void) {
    int x;
    _Unsafe { __assume_initialized(&x); }
    int y = x;  // ok
}
```

- Must use `&` prefix: `__assume_initialized(&x)` (not `__assume_initialized(x)`)
- Only in `_Unsafe` blocks
- Path-sensitive: only effective on the CFG path where it executes
- One variable per call
- For arrays: `__assume_initialized(&arr)` (required due to array decay)
- For structs: marks all fields as initialized

### Supported argument forms

The address-of operand must be one of:

| Form | Meaning |
|------|---------|
| `&x` | local variable; if `x` is an `ensure_init` pointer parameter, also marks `*x` initialized |
| `&x.f.g...` | local struct field, any nesting (pure field path) |
| `&*p` | the object pointed-to by an `ensure_init` parameter `p` |
| `&p->f.g...` | field of the object pointed-to by an `ensure_init` parameter (pure field path) |

When all fields of `*p` are marked through `&p->...`, `*p` is automatically
promoted to fully initialized.

```c
struct Pair { int a; int b; };
void assume_through_ptr(struct Pair *__attribute__((ensure_init)) out) {
    out->a = 1;
    _Unsafe { __assume_initialized(&out->b); }   // all fields covered → *out initialized
}
```

### **Array subscripts (`[i]`) are NOT allowed in the path**

Init analysis treats arrays as **single units** — individual elements are not
tracked, so you can only assume the whole array, never an element.

```c
struct WithArr { int arr[3]; };
struct Outer   { struct WithArr s[2]; };

_Safe void example(void) {
    struct WithArr w;
    _Unsafe { __assume_initialized(&w.arr); }       // ok: whole array field

    // _Unsafe { __assume_initialized(&w.arr[0]); }     // error: subscript in path
    // _Unsafe { __assume_initialized(&o.s[0].arr); }   // error: subscript in middle
    // _Unsafe { __assume_initialized(&o.s[0].arr[0]); }// error: subscript at end
}
```

```c
// Path-sensitive:
_Safe void example(int cond) {
    int x;
    if (cond) { _Unsafe { __assume_initialized(&x); } }
    int y = x;  // error: possibly uninitialized (not all paths)
}
```

## 6. Compiler Options

`-uninit-check=<mode>`:

| Mode | Behavior |
|------|----------|
| `none` | Disable initialization analysis |
| `safeonly` (default) | Check in `_Safe` zones only; `ensure_init` contract verification always active |
| `all` | Check in all code (including non-safe) |

Note: `ensure_init` contract verification is active whenever mode is not `none`, even outside safe zones.

> For safe zone rules, see `bsc-safe-zone` Skill
> For common initialization mistakes, see `bsc-common-mistakes` Skill

---


# BiSheng C 迁移行为一致性审查

## 核心原则

**剔除修饰词后，代码行为必须和 bep 一致。**

修饰词包括：`_Borrow`、`_Owned`、`&_Const`、`&_Mut`、`_Safe`、`_Unsafe`、`_Nullable`、`_Nonnull`、`_ArrayElem`

大写宏包括：`BORROW`、`OWNED`、`CONST`、`MUT`（非 BSC 下为空）

## 类型互操作规则

### BSC 不支持的场景（必须用裸指针）

| 场景 | 原因 | 解决方案 |
|------|------|---------|
| 全局变量 | `_Owned` 不能是全局变量 | 用裸指针 + `_Unsafe` |
| 二级借用 | `T *_Borrow *_Borrow` 不合法 | 用裸指针 |
| 通过二级指针释放 | `_Owned` 指针不能做指针算术 | 用裸指针 |
| owned 数组 | `_Owned` 数组元素有析构限制 | 用裸指针或 `_Owned _ArrayElem` |

### 类型转换宏

| 宏 | 底层实现 | 用途 |
|----|---------|------|
| `BORROW_CAST(T*, ptr)` | `(T *)&_Const *ptr` 或 `(T *)&_Mut *ptr` | 裸指针 → 借用 |
| `GET_BORROW_FROM_PTR(T*, ptr)` | 从裸指针获取借用 | 从裸指针获取借用 |
| `OWNED_INTO(ptr)` | `__move_to_raw(ptr)` | `_Owned` → 裸指针 |
| `OWNED_FROM(ptr)` | `__take_from_raw(ptr)` | 裸指针 → `_Owned` |
| `OWNED_ARRAY_INTO(ptr)` | `__move_array_to_raw(ptr)` | `_Owned _ArrayElem` → 裸指针 |
| `OWNED_ARRAY_FROM(ptr)` | `__take_array_from_raw(ptr)` | 裸指针 → `_Owned _ArrayElem` |

### 转换规则

```
裸指针 ←→ _Owned 指针：必须用 TO_OWNED / FROM_OWNED（unsafe 区也不行直接 cast）
裸指针 ←→ _Borrow 指针：必须用 TO_BORROW / FROM_BORROW
_Owned 指针 → _Borrow 指针：隐式转换
_Borrow 指针 → _Owned 指针：禁止
_Owned _ArrayElem → _Borrow _ArrayElem：&MUT x[0]
_Borrow _ArrayElem → _Owned _ArrayElem：禁止
```

**类型转换速查表：**

| 转换 | 方式 | 结果 |
|------|------|------|
| `OWNED` → `BORROW` | 隐式转换 | ✅ |
| `BORROW` → `OWNED` | 直接赋值 | ❌ |
| `OWNED_ARRAY` → `BORROW_ARRAY` | `&MUT x[0]` | ✅ |
| `BORROW_ARRAY` → `OWNED_ARRAY` | 直接赋值 | ❌ |
| 裸指针 → `OWNED` | `TO_OWNED(p)` | ✅ |
| `OWNED` → 裸指针 | `FROM_OWNED(p)` | ✅ |
| 裸指针 → `BORROW` | `TO_BORROW(T, p)` | ✅ |
| `BORROW` → 裸指针 | `FROM_BORROW(T, p)` | ✅ |

### 常见迁移模式

```c
// 1. 全局变量（BSC 不支持 _Owned 全局）
int *g_ptr;                    // 原始
int *_Owned g_ptr_bsc;         // 错误：_Owned 不能是全局
int *g_ptr_bsc;                // 正确：用裸指针

// 2. 二级指针释放
void free_ptr(int **pp) {      // 原始
    free(*pp);
}
void free_ptr(int *_Owned *_Borrow pp) {  // 错误：二级借用
    safe_free((void *_Owned)*pp);
}
void free_ptr(int **pp) {                  // 正确：用裸指针
    _Unsafe { free(*pp); }
}

// 3. 裸指针 ↔ Owned 转换
int *_Owned p = safe_malloc(42);
int *raw = OWNED_INTO(p);     // _Owned → 裸指针
int *_Owned p2 = OWNED_FROM(raw);  // 裸指针 → _Owned

// 4. 裸指针 ↔ Borrow 转换
int *raw = get_ptr();
const int *_Borrow b = BORROW_CAST(const int *, raw);
```

## 工作流

1. **先检查头文件接口**（使用 bsc-header-check skill）
2. 对比 bep 源码和迁移后的同名 .c/.h 文件
3. 识别所有修改点
4. 分类：纯标注 / 宏差异 / 行为变更
5. 输出需要审视的修改清单
6. **对行为变更进行验证：修改 → 编译 → 告警清零 → 回退 → 生成报告**

## 修改分类

### ✅ 安全（纯标注添加）
- 只加了 `_Borrow`、`_Owned`、`&_Const`、`&_Mut` 等修饰词
- 只加了 `BORROW`、`OWNED`、`CONST`、`MUT` 等宏
- 没有改变控制流、函数调用、变量赋值

### ✅ 宏差异（命名差异）
- `BORROW` vs `_Borrow` 这类命名差异
- 裸代码相同，只是宏名不同

### ⚠️ 需要审视
- `&x` 被替换为 `&_Const x` 或 `&_Mut x`（参数传递方式变了）
- 指针类型从 raw 变成 `_Borrow`/`_Owned`（语义变了）
- 函数签名变化（参数/返回值类型变了）
- 新增的 `_Safe`/`_Unsafe` 块
- 栈变量地址传递变成 borrow 创建

### ❌ 行为变更（必须修复）
- 控制流变化（if/for/while 条件变了）
- 函数调用顺序变了
- 变量赋值/初始化变了
- 内存分配/释放时机变了
- 新增的代码行（非标注）

## 验证工作流

**对每个行为变更，执行以下流程：**

```
1. 判断是否需要验证
   - 大写宏修改（&x → &_Const x）→ 不需要验证（标准 C 下宏为空，行为一致）
   - 其他修改 → 需要验证
2. 需要验证时：
   a. 记录当前状态（git stash 或备份）
   b. 应用修改
   c. 编译验证
   d. 如果告警清零：
      - 记录修改内容
      - 回退修改（git stash pop 或恢复备份）
      - 生成问题分析报告
      - 生成修复补丁
   e. 如果仍有告警：
      - 保留修改
      - 继续修复
```

### 不需要验证的修改

| 修改类型 | 标准 C 行为 | BSC 行为 | 说明 |
|---------|------------|---------|------|
| `&x` → `&_Const x` | `&x`（宏为空） | `&_Const x` | 行为一致 |
| `&x` → `&_Mut x` | `&x`（宏为空） | `&_Mut x` | 行为一致 |
| `T *p` → `T *BORROW p` | `T *p`（宏为空） | `T *_Borrow p` | 行为一致 |
| `T *p` → `T *OWNED p` | `T *p`（宏为空） | `T *_Owned p` | 行为一致 |

### 验证脚本

```bash
#!/bin/bash
# verify-change.sh <file> <description>

FILE=$1
DESC=$2
BACKUP="${FILE}.bak"

# 1. 备份
cp "$FILE" "$BACKUP"

# 2. 编译
bsc build 2>&1 | tee build.log

# 3. 检查告警数
ERRORS=$(grep -c "error:" build.log)
WARNINGS=$(grep -c "warning:" build.log)

echo "=== 验证结果 ==="
echo "文件: $FILE"
echo "描述: $DESC"
echo "错误数: $ERRORS"
echo "警告数: $WARNINGS"

if [ "$ERRORS" -eq 0 ] && [ "$WARNINGS" -eq 0 ]; then
    echo "状态: 告警清零"
    echo "操作: 回退修改"
    mv "$BACKUP" "$FILE"
else
    echo "状态: 仍有告警"
    echo "操作: 保留修改"
    rm "$BACKUP"
fi
```

### 报告生成

验证完成后，生成报告：

```markdown
# 行为变更验证报告

## 变更描述
- 文件: src/foo.c
- 行号: L42
- 变更: &x → &_Const x

## 验证结果
- 编译状态: 成功
- 告警数: 0
- 操作: 已回退

## 问题分析
该修改将 &x 替换为 &_Const x，改变了参数传递方式。
编译告警清零说明修改是正确的，但需要确认语义是否符合预期。

## 修复补丁
--- a/src/foo.c
+++ b/src/foo.c
@@ -42 +42 @@
-    bar(&x);
+    bar(&_Const x);
```

## 使用方式

```bash
# 单文件对比
python scripts/diff-check.py bep/foo.c migrated/foo.c

# 目录对比（按文件名匹配）
python scripts/diff-check.py bep/ migrated/
```

## 关键检查点

### 1. `&x` → `&_Const x` / `&_Mut x`
传递方式从 raw pointer 变成 borrow：
- 原代码只读 → `&_Const` 安全
- 原代码写入 → 必须用 `&_Mut`
- 原代码做指针算术 → borrow 可能不兼容

### 2. `T *` → `T *_Borrow`
指针语义变了：
- 原代码如果 free 这个指针 → 现在不行了
- 原代码如果做指针算术 → 现在可能报错

### 3. `T *` → `T *_Owned`
所有权语义变了：
- 原代码如果多次使用这个指针 → 现在只有一次
- 原代码如果传递给多个函数 → 现在会转移所有权

### 4. `malloc`/`free` → `safe_malloc`/`safe_free`
分配方式变了：
- 检查释放时机是否一致
- 检查多级指针释放顺序

### 5. 新增的 `_Safe` 块
安全区约束：
- 检查块内是否有原本需要 `_Unsafe` 的操作
- 检查是否有 `&` 替换为 `&_Const`/`&_Mut`

## 告警分类与对应 Skill

修复问题时，读取对应的 bsc-* skill 了解规则：

| 告警关键词 | 对应 Skill | 说明 |
|-----------|-----------|------|
| `borrow`, `_Borrow`, `mut borrow` | `bsc-borrowing` | 借用规则问题 |
| `ownership`, `_Owned`, `moved` | `bsc-migrate-check` | 所有权问题 |
| `safe zone`, `&_Const`, `&_Mut` | `bsc-safe-zone` | 安全区规则 |
| `nullable`, `_Nullable` | `bsc-nullability` | 空指针规则 |
| `init`, `uninitialized` | `bsc-initialization` | 初始化问题 |
| 其他 | `bsc-common-mistakes` | 通用错误模式 |

> 注：泛型、成员函数、trait、owned struct 特性在本次迁移中不使用。

## BSC Borrow 设计模式（参考 bsc-borrowing §10）

修复 borrow 问题时，使用这些模式：

1. **遍历改递归**：while-loop 遍历改尾递归
2. **链式调用**：不命名中间 borrow，直接链式调用
3. **紧凑作用域**：用 `{}` 限制 borrow 生命周期
4. **克隆数据**：需要数据但也要修改原值时，先克隆

## 修复原则

1. **先读对应 skill**，理解规则再改
2. **每次只修一类告警**，修完编译验证
3. **borrow 问题优先**
4. **不确定就问用户**

---


# BSC 迁移工作流

## 整体流程

```
┌─────────────────────────────────────────────────────────────┐
│                    1. 准备阶段                               │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐         │
│  │ 收集 bep 源码 │  │ 确认宏定义   │  │ 确认目标目录 │         │
│  └─────────────┘  └─────────────┘  └─────────────┘         │
└─────────────────────────────────────────────────────────────┘
                           ↓
┌─────────────────────────────────────────────────────────────┐
│                    2. 检查阶段                               │
│  ┌─────────────────────────────────────────────────────┐   │
│  │ bsc-header-check: 检查头文件标注                       │   │
│  │  → 修复接口定义错误（根因）                             │   │
│  └─────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────┘
                           ↓
┌─────────────────────────────────────────────────────────────┐
│                    3. 对比阶段                               │
│  ┌─────────────────────────────────────────────────────┐   │
│  │ bsc-migrate-check: 对比行为一致性                      │   │
│  │  → 找出行为变更（必须修复）                             │   │
│  │  → 找出需要审视的修改                                   │   │
│  └─────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────┘
                           ↓
┌─────────────────────────────────────────────────────────────┐
│                    4. 编译阶段                               │
│  ┌─────────────────────────────────────────────────────┐   │
│  │ bsc build → 收集告警                                   │   │
│  └─────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────┘
                           ↓
┌─────────────────────────────────────────────────────────────┐
│                    5. 清理阶段                               │
│  ┌─────────────────────────────────────────────────────┐   │
│  │ bsc-clean-warnings: 清理编译告警                       │   │
│  │  → 按优先级修复：type-mismatch → ownership → borrow   │   │
│  └─────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────┘
                           ↓
┌─────────────────────────────────────────────────────────────┐
│                    6. 验证阶段                               │
│  ┌─────────────────────────────────────────────────────┐   │
│  │ 重新编译 → 确认无告警                                   │   │
│  │ 运行测试 → 确认功能正确                                 │   │
│  └─────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────┘
```

## 使用方式

```bash
# 完整迁移
python3 scripts/migrate.py --bep /path/to/bep --out /path/to/migrated

# 只检查头文件
python3 scripts/migrate.py --bep /path/to/bep --out /path/to/migrated --step check

# 只对比行为
python3 scripts/migrate.py --bep /path/to/bep --out /path/to/migrated --step diff

# 只清理告警
python3 scripts/migrate.py --bep /path/to/bep --out /path/to/migrated --step clean
```

## 阶段详解

### 阶段 1：准备

```bash
# 确认 bep 源码位置
ls /path/to/bep/

# 确认宏定义
grep -n "BORROW\|OWNED\|CONST\|MUT" include/*.h

# 确认目标目录
ls /path/to/migrated/
```

### 阶段 2：检查头文件

```bash
# 检查头文件标注
python3 skills/bsc-header-check/scripts/check-header.py include/*.h

# 修复发现的问题
# 重点关注：
# - 返回 _Borrow 但无 _Borrow 参数
# - const 参数用 _Owned
# - 释放函数参数用 _Borrow
```

### 阶段 3：对比行为

```bash
# 对比迁移前后
python3 skills/bsc-migrate-check/scripts/diff-check.py /path/to/bep /path/to/migrated

# 重点关注：
# - ❌ 行为变更（必须修复）
# - ⚠️ 需要审视的修改
```

### 阶段 4：编译

```bash
# 编译并收集告警
bsc build 2>&1 | tee build.log
```

### 阶段 5：清理告警

### 并行调度策略

**前提：头文件接口已正确，文件间告警独立。**

```bash
# 1. 收集所有需要清理的文件
python3 scripts/collect-files.py build.log

# 2. 输出类似：
# src/foo.c: 12 个告警
# src/bar.c: 8 个告警
# src/baz.c: 5 个告警

# 3. 主 agent 调度子 agent 并行修复
```

### 主 Agent 调度逻辑

```python
# 伪代码
files = collect_files_from_build_log("build.log")

# 按告警数量排序，优先处理告警多的文件
files.sort(key=lambda x: x.warning_count, reverse=True)

# 并行调度子 agent（注意：不要同时修改同一个文件）
for file in files:
    actor(
        subagent_type="general",
        description=f"修复 {file.name} 的 {file.warning_count} 个告警",
        prompt=f"""
        修复 {file.path} 的所有 BSC 告警。

        读取 bsc-migrate-workflow skill 了解修复策略。
        读取 bsc-borrowing skill 了解借用规则。

        注意：
        - 只修改这个文件，不要修改其他文件
        - 头文件接口已正确，不需要修改头文件
        - **不要编译，只做修改**
        - 修复后列出修改了什么
        """,
        context="none",
    )

# 等待所有子 agent 完成
# 主 agent 统一编译验证（标准 C + BSC 双编译器）
```

### 子 Agent 修复策略

每个子 agent 负责一个文件，按优先级修复：

1. **type-mismatch**（类型不一致）
   - 裸指针 → `_Owned`：用 `OWNED_FROM`
   - `_Owned` → 裸指针：用 `OWNED_INTO`
   - 裸指针 → `_Borrow`：用 `BORROW_CAST`
   - `_Borrow` → 裸指针：用 `GET_BORROW_FROM_PTR`

2. **ownership**（所有权）
   - use-after-move：在移动前使用
   - memory leak：确保释放

3. **borrow**（借用冲突）
   - 缩小借用作用域
   - 克隆数据而不是借用

4. **nullable**（空指针）
   - 添加 null check
   - 使用 `_Nonnull`

5. **init**（未初始化）
   - 初始化变量
   - 使用 `__assume_initialized`

6. **safe-zone**（安全区）
   - 用 `_Unsafe` 包裹不安全操作
   - 避免安全区禁止的操作

### 并行注意事项

| 场景 | 处理方式 |
|------|---------|
| 文件独立 | ✅ 可并行 |
| 文件有共享头文件 | ✅ 可并行（只改 .c 不改 .h） |
| 文件互相 include | ⚠️ 谨慎，可能需要串行 |
| 告警在同一行 | ❌ 串行处理 |

**子 agent 不要编译，只做修改。主 agent 统一编译验证。**

### 阶段 6：验证

**需要同时验证两个编译器：**

```bash
# 1. 标准 C 编译器（验证宏展开为空时能编译）
echo "=== 标准 C 编译器 ==="
gcc -c src/*.c -Iinclude/ -o /dev/null

# 2. BSC 编译器（验证宏展开为修饰词时能编译）
echo "=== BSC 编译器 ==="
bsc build 2>&1 | tee build.log

# 3. 检查告警
python3 skills/bsc-clean-warnings/scripts/parse-warnings.py build.log

# 4. 运行测试
make test
```

**为什么需要双编译器验证：**

| 编译器 | 验证内容 |
|-------|---------|
| gcc/clang | 宏展开为空时，代码是合法 C |
| bsc | 宏展开为修饰词时，代码符合 BSC 规则 |

**典型问题：**

```c
// 这行代码在 BSC 下合法，但标准 C 下可能不合法
int *BORROW p = &CONST x;

// 如果 BORROW 宏定义有问题，标准 C 编译器会报错
```

## 已知编译器 Bug（必须注意）

### Bug 1: `if`/`while`/`for` 中的 `_Owned` 参数不触发 move-tracking

```c
// 危险：double free
if (consume(owned_value) == 1) { ... }

// 安全：先存到临时变量
int result = consume(owned_value);
if (result == 1) { ... }
```

**症状：** `free(): double free detected in tcache 2`

**触发条件：**
- `if (call(owned) ...)`
- `while (call(owned) ...)`
- `for (...; call(owned); ...)`
- `switch (call(owned))`

**解决方案：** 把调用结果存到临时变量，再判断。

### Bug 2: `_Owned` 局部变量的析构函数在 return 借用之前执行

```c
// 危险：返回值错误
_Safe _Bool check(const String* _Borrow a) {
    String b = make();
    return a->equals(&_Const b);  // 返回 0，即使 a == b
}

// 安全：先存到临时变量
_Safe _Bool check(const String* _Borrow a) {
    String b = make();
    _Bool r = a->equals(&_Const b);
    return r;  // 返回 1
}
```

**症状：** 返回值错误，但逻辑正确。加 `printf` 后"恢复正常"。

**触发条件：**
1. 函数有 `_Owned` 局部变量
2. return 表达式通过借用读取该变量
3. 被调函数实际解引用了借用

**解决方案：** 把调用结果存到临时变量，再 return。

## 修复策略

### 类型不一致（最多）

```c
// 1. 裸指针 → _Owned：用 OWNED_FROM
int *_Owned p = OWNED_FROM(raw);

// 2. _Owned → 裸指针：用 OWNED_INTO
int *raw = OWNED_INTO(p);

// 3. 裸指针 → _Borrow：用 BORROW_CAST
const int *_Borrow b = BORROW_CAST(const int *, raw);

// 4. _Borrow → 裸指针：用 GET_BORROW_FROM_PTR
int *raw = GET_BORROW_FROM_PTR(int *, b);
```

### 借用冲突

```c
// 1. 缩小借用作用域
{
    const int *_Borrow r = &_Const x;
    // 使用 r
}
x = 10;  // 现在可以修改

// 2. 克隆数据
String key_owned;
{
    const String *_Borrow key = parent->get_name(0);
    key_owned = clone_string(key);
}
parent->set_value(&_Const key_owned, ...);
```

### Ownership 问题

```c
// 1. use-after-move：在移动前使用
int val = *p;
safe_free((void *_Owned)p);
printf("%d\n", val);  // 使用 val 而不是 p

// 2. memory leak：确保释放
int *_Owned p = safe_malloc(42);
// ... 使用 p ...
safe_free((void *_Owned)p);  // 确保释放
```

---


# BiSheng C Nullability Skill

## 1. Overview

BSC tracks pointer nullability at compile time. The compiler prevents dereferencing or accessing members through pointers that may be null.

- `_Nonnull` — pointer guaranteed non-null (default for `_Owned` and `_Borrow`)
- `_Nullable` — pointer may be null (default for raw pointers)
- `nullptr` — null pointer literal (replaces `NULL` in safe zones)

## 2. Default Nullability

| Pointer kind | Default | Override |
|-------------|---------|----------|
| Raw pointer (`int *`) | Nullable | `int *_Nonnull` |
| `_Owned` pointer (`int *_Owned`) | Nonnull | `int *_Owned _Nullable` |
| `_Borrow` pointer (`int *_Borrow`) | Nonnull | `int *_Borrow _Nullable` |

```c
// Nullable pointers:
int *_Nullable p1 = nullptr;
int *_Borrow _Nullable p2 = nullptr;
int *_Owned _Nullable p3 = nullptr;
int *p4 = nullptr;                    // raw pointer is Nullable by default

// Nonnull pointers:
int *_Nonnull p5 = &a;
int *_Borrow p6 = &_Mut a;           // _Borrow is Nonnull by default
int *_Owned p7 = safe_malloc<int>(5); // _Owned is Nonnull by default
```

## 3. Trackable Pointers

The compiler can track nullability only for pointers that:
1. Are **lvalues** (have a memory address)
2. Are **not** `volatile`
3. Are **not** obtained through array subscript (`[]`)

```c
_Safe void test(int *_Borrow _Nullable p, int *_Borrow _Nullable volatile vp) {
    int *_Borrow _Nullable q = nullptr;
    int *_Borrow _Nullable arr[2] = {nullptr, &_Mut local};

    if ((q = p) != nullptr) {
        *q = 1;  // ok: q is trackable lvalue
    }
    if (identity(p) != nullptr) {
        *identity(p) = 3;  // error: function return is not lvalue
    }
    if (vp != nullptr) {
        *vp = 4;  // error: volatile pointer not tracked
    }
    if (arr[1] != nullptr) {
        *arr[1] = 5;  // error: array subscript not tracked
    }
}
```

### Workaround: copy through a trackable local

When you need to dereference an untrackable nullable pointer, first bind it to
a **fresh local variable** (which is trackable by virtue of being a plain lvalue),
then null-check and dereference the local:

```c
_Safe void use_untrackable(int *_Borrow _Nullable p, int *_Borrow _Nullable arr[]) {
    int *_Borrow _Nullable t1 = identity(p);  // trackable temp
    if (t1 != nullptr) { *t1 = 3; }           // ok

    int *_Borrow _Nullable t3 = arr[1];       // trackable temp
    if (t3 != nullptr) { *t3 = 5; }           // ok
}
```

The temp must be a local variable — not a struct member, not another array
element. This is the recommended pattern whenever you face an untrackable
nullable pointer.

## 4. Nullability State Changes

For **Nonnull-marked** pointers: state is always Nonnull. If null-checked, the null branch treats it as null (useful for `_Owned` leak prevention):

```c
_Safe int test(void) {
    int *_Owned a = safe_malloc<int>(1);  // Nonnull
    if (a != nullptr) {
        safe_free((void *_Owned)a);
        return 1;
    }
    return 0;  // ok: no leak error (a treated as null in this branch)
}
```

For **Nullable-marked** pointers, state changes via:
1. **Assignment with non-null expression** → becomes Nonnull
2. **Null check in control flow** → Nonnull in the non-null branch

```c
_Safe void test(void) {
    int *_Borrow _Nullable p1 = nullptr;    // Nullable
    *p1 = 10;                                // error!

    int local = 10;
    p1 = &_Mut local;                        // → Nonnull (non-null assignment)
    *p1 = 20;                                // ok

    p1 = foo(&_Mut local);                   // → Nullable (foo returns _Nullable)
    *p1 = 20;                                // error!

    p1 = bar(&_Mut local);                   // → Nonnull (bar returns Nonnull)
    *p1 = 20;                                // ok

    int *_Borrow _Nullable p2 = foo(&_Mut local);
    if (p2 != nullptr)
        *p2 = 10;  // ok: Nonnull in true branch
    else
        *p2 = 20;  // error: Nullable in else branch
}
```

## 5. Null Check Patterns

In conditions of `if`/`while`/ternary, these patterns constitute null checks:

1. **Direct pointer**: `if (p)` / `while (s.p)`
2. **Logical operators**: `if (!p)` / `if (p && q)` / `if (p || q)`
3. **Explicit comparison**: `if (p != nullptr)` / `if (nullptr == p)`
4. **With assignment**: `if ((q = p) != nullptr)` — only checks `q`
5. **In comma expression**: `if ((x, p != nullptr))` — only checks last
6. **Parentheses**: any of above can be nested in parens

State updates:
- `if (e)` / `if (e != nullptr)`: `e` is Nonnull in true branch
- `if (!e)` / `if (e == nullptr)`: `e` is Nonnull in false/else branch
- `if (p && q)`: both Nonnull in true branch
- `if (!p || !q)`: both Nonnull in else branch

## 6. Assignment, Passing, and Return Rules

```c
// Cannot assign nullable value to Nonnull pointer:
int *_Borrow p1 = nullptr;          // error in safe zone
int *_Borrow p2 = foo(&_Mut local); // error if foo returns _Nullable

// Cannot pass nullable argument to Nonnull parameter:
_Safe void bar(int *_Borrow p) {}
bar(nullable_ptr);  // error

// Cannot return nullable from Nonnull return type:
_Safe int *_Borrow return_nonnull(int *_Borrow p) {
    int *_Borrow _Nullable q = nullptr;
    return q;  // error
}
```

### Raw `const char*` parameters and C-string return types

Raw pointer parameters default to `_Nullable`. Subscripting or dereferencing a nullable
pointer in a `_Safe` function is a compile error:

```c
// ERROR — s is _Nullable by default; s[i] is a null-unsafe deref
_Safe size_t my_strlen(const char* s) {
    size_t n = 0;
    while (s[n]) { n++; }  // error: nullable pointer cannot be dereferenced
    return n;
}

// CORRECT — declare _Nonnull; caller guarantees non-null at the call site
_Safe size_t my_strlen(const char* _Nonnull s) {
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
_Safe Response make_response(String body, const char* _Nonnull ct);

// ERROR — "cannot pass nullable pointer argument to nonnull parameter"
_Safe Response f(const char* _Nonnull path) {
    return make_response(body, mime_for_ext(path));
}

// FIX — declare the return _Nonnull when the function always returns a valid pointer
const char* _Nonnull mime_for_ext(const char* _Nonnull ext);
```

**Practical rule**: any `_Safe` function that subscripts a `const char*` parameter must
declare it `const char* _Nonnull`. Any function whose return value is passed
unconditionally to a `_Nonnull` parameter should declare its return `const char* _Nonnull`
— provided it truly never returns null.

## 7. Type Casting

With `-nullability-check=all`, casting Nullable to Nonnull in non-safe zones is also checked:

```c
void foo() {
    int *p1 = nullptr;
    int *p2 = (int *_Nonnull)p1;   // error: nullable to nonnull cast
    int *_Owned p3 = (int *_Owned)p1; // error
}
```

After a null check, casting is allowed:

```c
void foo() {
    int *p1 = nullptr;
    if (p1 != nullptr) {
        int *_Nonnull p2 = (int *_Nonnull)p1;  // ok
        int *_Owned p3 = (int *_Owned)p1;       // ok
    }
}
```

## 8. Struct Members

```c
struct Data { int *_Borrow _Nullable value; };

_Safe void test(void) {
    int local = 10;
    // Init list: nullability inferred from initializer
    struct Data data1 = {.value = bar(&_Mut local)};  // Nonnull
    *data1.value = 10;  // ok

    // Non-init-list: defaults to Nullable
    struct Data data2 = init_data(&_Mut local);  // Nullable
    *data2.value = 10;  // error

    // Fix: reassign or null-check
    data2.value = bar(&_Mut local);  // → Nonnull
    *data2.value = 10;               // ok

    if (data3.value != nullptr)
        *data3.value = 10;           // ok
}
```

## 9. Compiler Options

`-nullability-check=<mode>`:

| Mode | Behavior |
|------|----------|
| `safeonly` (default) | Only check in `_Safe` zones |
| `all` | Check in all code (safe and non-safe) |

Without the option, behavior is equivalent to `-nullability-check=safeonly`.

> For borrowing and `_Borrow _Nullable`, see `bsc-borrowing` Skill
> For safe zones, see `bsc-safe-zone` Skill

---


# BiSheng C Overview Skill

## 1. What is BiSheng C

BiSheng C (BSC) is a **superset of C** with Rust-inspired memory safety and async/await. All valid C code is valid BSC code.

- Source files: `.cbs` (or `.c` compiled with `-x bsc`)
- Header files: `.hbs` (or `.h` compiled with `-x bsc`)
- Compiler: clang fork — `clang file.cbs -o output`, or `clang -x bsc file.c -o output` to treat a `.c` file as BSC

## CRITICAL Syntax Rule

`_Owned` and `_Borrow` are **pointer qualifiers** — they go **after the `*`**, never before the type:
- CORRECT: `char *_Owned p = (char *_Owned)malloc(n);`
- CORRECT: `const int *_Borrow r = &_Const x;`
- WRONG: `_Owned char* p = malloc(n);` — does not compile
- WRONG: `_Borrow int* r = ...;` — does not compile

`malloc()` returns raw `void*` and MUST be cast: `(T *_Owned)malloc(...)`.

## 2. Feature Overview

| Feature | Keywords | Description |
|---------|----------|-------------|
| Operator overloading | `__attribute__((operator OP))` | Overload operators for user-defined types |
| Ownership | `_Owned`, `_ArrayElem`, `_Nullable`, `_Nonnull`, `_Public` | Move semantics, RAII destructors, compile-time memory safety |
| Borrowing | `_Borrow`, `_ArrayElem`, `&_Const`, `&_Mut` | Non-owning references with lifetime enforcement |
| Nullability | `_Nullable`, `_Nonnull`, `nullptr` | Compile-time null-safety checking |
| Safe zones | `_Safe`, `_Unsafe` | Compiler-enforced memory safety regions |
| Initialization analysis | `__attribute__((ensure_init))`, `__attribute__((ensure_init_if_ret))`, `__assume_initialized` | Field-level uninitialized variable detection |
| Coroutines | `_Async`, `_Await`, `Future` | Stackless coroutines with poll-based execution |
| Scheduler | `Scheduler::init/spawn/run/destroy` | Thread-pool concurrent task execution |
| constexpr | `constexpr`, `_Static_assert`, `if constexpr` | Compile-time evaluation and type-specialized branches |
| Standard library | `Vec<T>`, `String`, `Option<T>`, `Result<T>` | Safe containers with RAII |

## 3. Quick Syntax Summary

| Feature | Syntax |
|---------|--------|
| Source/header | `.cbs` / `.hbs` |
| Operator overload | `__attribute__((operator+)) RetType func(...)` |
| Owned pointer | `T *_Owned` (**not** `_Owned T*` — qualifier goes after `*`) |
| Owned array pointer | `T *_Owned _ArrayElem` — `_Owned` pointer that supports `[]` |
| Immutable borrow | `const T *_Borrow ref = &_Const value;` (**not** `_Borrow T*`) |
| Mutable borrow | `T *_Borrow ref = &_Mut value;` |
| Borrow into array | `T *_Borrow _ArrayElem p = &_Mut arr[i];` — supports `[]`, `+`, `-`, `++`, `--` |
| Nullable pointer | `T *_Owned _Nullable p = nullptr;` |
| Nonnull pointer | `T *_Nonnull p = &value;` |
| Safe function | `_Safe RetType func(ParamType param) { ... }` |
| Unsafe block | `_Unsafe { ... }` |
| Async function | `_Async RetType func(...) { ... }` |
| Await | `T result = _Await asyncFunc();` |
| constexpr if | `if constexpr (expr) { ... }` |
| ensure_init | `void f(int *__attribute__((ensure_init)) out)` |
| assume init | `_Unsafe { __assume_initialized(&x); }` |

## 4. Skill Index

> For borrowing, see `bsc-borrowing` Skill
> For nullability, see `bsc-nullability` Skill
> For safe zones, see `bsc-safe-zone` Skill
> For initialization analysis, see `bsc-initialization` Skill
> For common pitfalls, see `bsc-common-mistakes` Skill

---


# BiSheng C Safe Zones Skill

## A Function With `_Unsafe { ... }` Inside Is STILL `_Safe`

`_Safe` and `_Unsafe { ... }` are not in conflict; the whole point of an
`_Unsafe` block is to give the function a local escape. Do not demote a
function from `_Safe` to `_Unsafe` because its body needs one or two
escape lines. `_Unsafe` is contagious — making the function `_Unsafe`
forces every caller to also be `_Unsafe`.

## `_Unsafe` Blocks Must Be Minimal

Wrap only the statements that genuinely require the escape, and nothing
else. Re-check each line you put inside `_Unsafe { ... }`: if it would
compile fine in `_Safe`, move it out.

```c
// BAD — bloated _Unsafe block, only the assignment needs the escape
_Safe void f(uint8_t *buf, size_t i, uint8_t v) {
    _Unsafe {
        if (i >= cap) return;
        validate(v);
        buf[i] = v;
        log("wrote byte");
    }
}

// GOOD — only the raw subscript is _Unsafe
_Safe void f(uint8_t *buf, size_t i, uint8_t v) {
    if (i >= cap) return;
    validate(v);
    _Unsafe buf[i] = v;
    log("wrote byte");
}
```

`_Unsafe stmt;` (single statement, no braces) is often the right shape.

## 1. Overview

Designate code regions where the compiler enforces memory safety. Default context is `_Unsafe` (standard C compatibility). Use `_Safe` to opt in to strict checking.

## 2. Syntax

`_Safe` / `_Unsafe` can modify: function declarations, function definitions, function signatures, function pointers, statements, and parenthesized expressions.

```c
_Safe int add(int a, int b) { return a + b; }  // safe function

void example(void) {
    _Safe { int x = 10; }         // safe block
    _Safe int y = 1;              // safe statement
}

_Safe void process(const int *_Borrow v) {
    _Unsafe { printf("%d\n", *v); }  // unsafe escape (printf is variadic)
    _Unsafe int c = 1;               // unsafe statement
    char d = _Unsafe((char)c);       // unsafe expression
}
```

Cannot use `_Safe`/`_Unsafe` on: global variables, type declarations outside functions, or `typedef` (except function pointer typedefs).

## 3. Restrictions (compiler-enforced)

In `_Safe` zones:

### Pointer operations
- **No `&` address-of** — use `&_Const` or `&_Mut` to take borrows. Exception: taking the address of a function is allowed.
- **No raw pointer dereference** (`*rawptr`, `rawptr->field`) — `_Owned` and `_Borrow` pointer dereference is OK
- **No pointer category casts** — no casting between `_Owned`/`_Borrow`/raw pointers, no pointer-to-integer or integer-to-pointer casts. Exception: `T *_Owned` can be explicitly cast to `void *_Owned`.
- **No casts between pointers of different pointed-to types**
- **`nullptr` required** — `NULL` is forbidden in safe zones; use `nullptr` to initialize or compare pointers

#### Pointer conversion matrix

| Conversion | In `_Safe` | In `_Unsafe` |
|---|---|---|
| `T *_Borrow` → `void *_Borrow` (T is trivial data: no pointers, not `_Owned struct`) | **OK** (implicit) | OK |
| `T *_Borrow` → `void *_Borrow` (T has pointer fields / is `_Owned struct`) | **Forbidden** (even with explicit cast) | Forbidden |
| `void *_Borrow` → `T *_Borrow` | **Forbidden** — explicit cast required, must be in `_Unsafe` | OK (explicit cast) |
| `T *_Borrow _ArrayElem` → `T *_Borrow` | OK (implicit) | OK |
| `T *_Borrow` → `T *_Borrow _ArrayElem` | Forbidden | Forbidden |
| `T *_Borrow` → raw `T *` | **Forbidden everywhere** | Forbidden everywhere |
| `T *_Owned` → `void *_Owned` | OK (explicit cast) | OK |
| `void *_Owned` → `T *_Owned` | Forbidden in `_Safe`; in `_Unsafe`, allowed but the resulting struct's inner `_Owned` members do NOT own anything | OK (explicit cast, same caveat) |
| `T *_Owned` ↔ `T *_Owned _ArrayElem` (C cast) | Forbidden — these are distinct categories; use `safe_malloc_array`/`__take_array_from_raw` | Forbidden |
| `T *_Owned` → raw `T *` | Forbidden — use `__move_to_raw` | Forbidden — use `__move_to_raw` |
| `T *_Owned _ArrayElem` → raw `T *` | Forbidden — use `__move_array_to_raw` | Forbidden — use `__move_array_to_raw` |
| `fn(A *_Borrow)` → `fn(B *_Borrow)` (fn-ptr cast) | Forbidden in heterogeneous `_Safe`/`_Unsafe` declarations — use trampoline pattern | Forbidden in heterogeneous declarations — use trampoline pattern |

**The void-borrow two-step cast** is the canonical pattern for casting between unrelated struct pointer types inside a `_Safe` function (e.g. vtable trampolines):

```c
/* Goal: cast public_t *_Borrow → private_t *_Borrow */
private_t *_Borrow _Nonnull this = _Unsafe(
    (private_t *_Borrow _Nonnull)(void *_Borrow _Nonnull)self);
```

- Step 1: `public_t *_Borrow → void *_Borrow` — implicit, allowed in `_Safe`.
- Step 2: `void *_Borrow → private_t *_Borrow` — explicit cast, wrapped in `_Unsafe(expr)`.
- Direct `public_t *_Borrow → private_t *_Borrow` is **forbidden** (different pointed-to types).

### Array decay to borrow pointers
In assignment, argument passing, and return, an array `T[N]` can decay directly to a borrow pointer instead of a raw pointer when the target type is one of `T *_Borrow _ArrayElem`, `T *_Borrow`, `void *_Borrow`, or `void *_Borrow _ArrayElem`. The two `void *` forms require `T` to satisfy `is_trivial_data` **inside a safe zone** (else it's an error). Any other target makes the array decay to raw `T *` as in C. Decaying to a borrow counts as borrowing the first element, so the usual borrow-check rules apply. See `bsc-borrowing` §12.

### Raw pointer params/returns are allowed in signatures
A `_Safe` function **may** have raw pointer params/returns, and may have structs with pointer members or union types as params/returns. The restrictions apply to *operations on* pointers inside the safe zone, not their presence in signatures.

### Initialization rules
- **Pointer types** (raw, `_Owned`, `_Borrow`, function pointers) **must** be initialized (use `nullptr` if needed)
- **Structs/unions containing pointer fields** must be initialized with **complete** initializer lists (no partial init)
- **Basic types** (`int`, `float`, `char`, `_Bool`) and structs/unions **without** pointer fields **may** be left uninitialized or partially initialized

```c
_Safe {
    int a;                            // ok: basic type
    int *p;                           // error: pointer must be initialized
    int *p1 = nullptr;                // ok
    struct HasPtr hp = {nullptr, 0};  // ok: complete init
    struct HasPtr hp2 = {0};          // error: partial init (has pointer field)
}
```

#### `_Owned struct` must use aggregate designated init — never a bare declarator

An `_Owned struct` always contains `_Owned` fields (directly or through `String`/`Vec`
members). A bare declarator is always rejected in a safe zone:

```c
// ERROR — "uninitialized declarator is forbidden in the safe zone"
Request r;

// CORRECT — all fields provided via aggregate designated init
Request r = {
    .method  = String::new(),
    .path    = String::new(),
    .headers = Vec<Header>::new(),
    .body    = String::new(),
    .ok      = 0
};
```

All `_Owned` sub-fields must be move-initialized inside the brace list. You cannot
construct the struct first and assign fields afterward — see the rule immediately below.

#### Cannot reassign an `_Owned` struct field after construction; use `safe_swap` instead

After an `_Owned struct` is initialized, assigning to an `_Owned` field is rejected:

```c
Config c = { .name = String::new(), ... };
String newname = build_name();
c.name = newname;   // ERROR — "assign to part of _Owned value"
```

Two legal alternatives:

**A — move at construction** (preferred when the value is known before the struct is built):

```c
String name = build_name();
Config c = { .name = name, ... };  // `name` is moved in; `name` is dead afterward
```

**B — `safe_swap` for post-construction replacement** (from `bishengc_safety.hbs`):

```c
String newname = build_name();
safe_swap(&_Mut c.name, &_Mut newname);
// swaps in place; old value lands in `newname` and destructs at scope end
```

`safe_swap<T>(T* _Borrow left, T* _Borrow right)` exchanges two owned values without a
direct assignment statement, which the safe-zone rules permit.

### Increment/decrement (`++`/`--`)
`++` and `--` are **allowed**, but their result type is `void`. You can use them as standalone statements, but you cannot use the expression's value.

```c
_Safe void foo(void) {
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
- **No union member access of any kind** in a safe zone — not via `.`, and not via `->` through a raw, `_Owned`, or `_Borrow` pointer — for either read or write. **Taking a borrow of a union member** (`&_Mut u.x` / `&_Const u.x`) is also forbidden.
- What **is** allowed: declaring/defining union variables, and holding raw or safe (`_Owned`/`_Borrow`) pointers *to* a union — you just can't reach through to a member. Member access works inside an `_Unsafe {}` escape.

### Other restrictions
- **String-literal array init**: a `char` array initialized from a string literal must be at least as long as the literal **including** the trailing `\0` — `char a[3] = "abc";` is an error (needs 4), `char a[4] = "abc";` is ok
- **Array subscript/deref is allowed**: although raw-pointer deref is forbidden, indexing or dereferencing an **array** lvalue (`arr[i]`, `*arr`) is fine — the compiler treats it as a direct array operation, not as deref of the decayed raw pointer
- **No inline assembly**
- **No calling unsafe functions** — must wrap in `_Unsafe {}`
- **Empty params require `void`**: `_Safe void f(void)` — not `_Safe void f()`
- **No variadic params** — unless the function has `__attribute__((format(...)))`:
  ```c
  _Safe int foo(int a, ...);  // error
  __attribute__((format(printf, 1, 2)))
  _Safe int bar(const char *fmt, ...);  // ok (but va_start/va_arg/va_end still forbidden inside the body)
  ```
- **Switch**: `case`/`default` only in first-level block after `switch`; no variable declarations in that first-level block

## 4. Trait and Generic Safety Rules

- `_Trait` functions declared `_Safe` require implementation functions to also be `_Safe`; if trait function is not `_Safe`, implementation can be `_Safe` (compiler warns)
- `_Safe` generic functions: all instantiations are checked for safety
- Member functions can also be `_Safe`/`_Unsafe` modified with same rules as global functions

## 5. Mixed-Mode Declarations (_Safe/_Unsafe overloading)

The same function can have both `_Safe` and `_Unsafe` declarations:

```c
_Unsafe int* foo(int* p);              // unsafe version
_Safe int* _Owned foo(int* _Owned p);  // safe version: adds _Owned
```

- `_Safe` declaration may **add** `_Owned`, `_Borrow`, `_Owned _ArrayElem`, or `_Borrow _ArrayElem` to raw pointer params/returns. `_Owned _ArrayElem` and `_Borrow _ArrayElem` are added as **whole units** — you cannot upgrade a plain `_Owned` to `_Owned _ArrayElem` across declarations.
- Must **not remove** qualifiers present in the `_Unsafe` declaration, nor swap `_Owned` for `_Borrow` (and vice versa). Standard C qualifiers (`const`, `volatile`, …) on the **return type** must also be preserved; on **parameter types** they are stripped for compatibility.
- In safe context, only `_Safe` overload is callable. In unsafe context, `_Safe` version preferred when types match.
- **Generic functions do NOT support mixed mode**
- If a function has multiple declarations of the same safety level, they must be consistent

## 6. Function Pointer Rules

- `_Safe` function pointers can only be assigned from functions that have a `_Safe` declaration
- `_Unsafe` function pointers can be assigned from either `_Safe` or `_Unsafe` functions (if types are compatible)

```c
_Safe void safe_fn(void);
_Unsafe void unsafe_fn(void);

_Safe void (*sp)(void) = nullptr;
sp = safe_fn;    // ok
sp = unsafe_fn;  // error: no _Safe declaration available
```

## 7. Complete Example

```c
#include <stdio.h>
#include "bishengc_safety.hbs"

_Safe int add(int a, int b) { return a + b; }

_Safe int readBorrow(const int *_Borrow ref) {
    return *ref;  // ok: _Borrow dereference is safe
}

void mixedFunction(void) {
    int *raw = (int *)malloc(sizeof(int));
    *raw = 100;
    _Safe {
        int x = 42;
        int y;  // ok: basic type, no init needed
        const int *_Borrow ref = &_Const x;
        y = readBorrow(ref);
        _Unsafe {
            printf("from safe zone: %d\n", y);
            free(raw);
        }
    }
}

_Safe int main(void) {
    int sum = add(10, 20);
    const int *_Borrow r = &_Const sum;
    _Unsafe { printf("sum = %d\n", *r); }
    return 0;
}
```

> For initialization analysis (field-level tracking), see `bsc-initialization` Skill
> For borrowing (required in safe zones), see `bsc-borrowing` Skill
> For nullability checking, see `bsc-nullability` Skill
> For common safe zone mistakes, see `bsc-common-mistakes` Skill

---


# BSC 类型转换规则

## 核心原则

**BSC 的类型转换比标准 C 严格得多。不能随意 cast，必须遵循所有权规则。**

## 转换速查表

| 转换 | 方式 | 结果 |
|------|------|------|
| `OWNED` → `BORROW` | 隐式转换 | ✅ |
| `BORROW` → `OWNED` | 直接赋值 | ❌ |
| `OWNED_ARRAY` → `BORROW_ARRAY` | `&MUT x[0]` | ✅ |
| `BORROW_ARRAY` → `OWNED_ARRAY` | 直接赋值 | ❌ |
| 裸指针 → `OWNED` | `TO_OWNED(p)` | ✅ |
| `OWNED` → 裸指针 | `FROM_OWNED(p)` | ✅ |
| 裸指针 → `BORROW` | `TO_BORROW(T, p)` | ✅ |
| `BORROW` → 裸指针 | `FROM_BORROW(T, p)` | ✅ |
| 裸指针 → `OWNED_ARRAY` | `TO_OWNED_ARR(p)` | ✅ |
| `OWNED_ARRAY` → 裸指针 | `FROM_OWNED_ARR(p)` | ✅ |

## 详细规则

### 1. OWNED → BORROW（隐式转换）

```c
int *OWNED o = SAFE_MEMALLOC(int);
int *BORROW b = o;  // ✅ 隐式转换
// b 是借用，不拥有所有权
// o 仍然拥有所有权
```

**规则：** `_Owned` 可以隐式转换为 `_Borrow`，因为借用不转移所有权。

### 2. BORROW → OWNED（禁止）

```c
int *BORROW b = ...;
int *OWNED o = b;  // ❌ 编译错误
```

**规则：** `_Borrow` 不能转换为 `_Owned`，因为借用不拥有所有权，不能转移。

### 3. OWNED_ARRAY → BORROW_ARRAY

```c
int *OWNED_ARRAY arr = SAFE_CALLOC_ARR(int, 10);
int *BORROW_ARRAY brr = &MUT arr[0];  // ✅
// brr 是借用，不拥有所有权
```

**规则：** 通过 `&MUT x[0]` 获取借用。

### 4. BORROW_ARRAY → OWNED_ARRAY（禁止）

```c
int *BORROW_ARRAY brr = ...;
int *OWNED_ARRAY arr = brr;  // ❌ 编译错误
```

**规则：** 不能从借用转为拥有所有权。

### 5. 裸指针 ↔ OWNED

```c
// 裸指针 → OWNED
int *raw = ...;
int *OWNED o = TO_OWNED(raw);  // ✅

// OWNED → 裸指针
int *OWNED o = ...;
int *raw = FROM_OWNED(o);  // ✅
// o 现在失效，不能继续使用
```

**规则：** 必须使用 `TO_OWNED` / `FROM_OWNED` 宏，不能直接 cast。

### 6. 裸指针 ↔ BORROW

```c
// 裸指针 → BORROW
int *raw = ...;
int *BORROW b = TO_BORROW(int, raw);  // ✅

// BORROW → 裸指针
int *BORROW b = ...;
int *raw = FROM_BORROW(int, b);  // ✅
```

**规则：** 必须使用 `TO_BORROW` / `FROM_BORROW` 宏。

### 7. 裸指针 ↔ OWNED_ARRAY

```c
// 裸指针 → OWNED_ARRAY
int *raw = ...;
int *OWNED_ARRAY arr = TO_OWNED_ARR(raw);  // ✅

// OWNED_ARRAY → 裸指针
int *OWNED_ARRAY arr = ...;
int *raw = FROM_OWNED_ARR(arr);  // ✅
```

**规则：** 必须使用 `TO_OWNED_ARR` / `FROM_OWNED_ARR` 宏。

## 常见错误

### 1. 直接 cast OWNED 和裸指针

```c
// 错误
int *OWNED o = (int *_Owned)raw;
int *raw = (int *)o;

// 正确
int *OWNED o = TO_OWNED(raw);
int *raw = FROM_OWNED(o);
```

### 2. BORROW 转 OWNED

```c
// 错误
int *BORROW b = ...;
int *OWNED o = b;

// 正确：需要复制数据
int *OWNED o = SAFE_MEMALLOC(int);
*o = *b;
```

### 3. 从 OWNED_ARRAY 获取 BORROW_ARRAY 方式错误

```c
// 错误
int *OWNED_ARRAY arr = ...;
int *BORROW_ARRAY brr = arr;  // ❌

// 正确
int *BORROW_ARRAY brr = &MUT arr[0];
```

## 使用 bsc_compat.h

```c
#include "bsc_compat.h"  // 位于 common/ 目录

// 类型转换
int *raw = ...;
int *OWNED o = TO_OWNED(raw);
int *raw2 = FROM_OWNED(o);

// 数组类型转换
int *OWNED_ARRAY arr = ...;
int *BORROW_ARRAY brr = &MUT arr[0];
```

---


## Reminder: Pointer Qualifier Placement

Before returning BSC code, verify: `_Owned` and `_Borrow` go AFTER `*`.
- `char *_Owned` — CORRECT
- `_Owned char*` — WRONG (compilation error)

Pattern: `T *_Owned`, `T *_Borrow`. Never `_Owned T*`, never `_Borrow T*`.
