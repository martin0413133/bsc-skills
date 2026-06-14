---
name: bsc-header-check
description: "检查 BSC 头文件接口标注是否正确。Use when users ask to check if header file annotations are correct, verify OWNED/BORROW/SAFE function signatures, decide how to annotate globals/arrays/double-pointers/owned-arrays/struct-members, or find root cause of type mismatch errors in BSC migration."
---

# BSC 头文件接口标注检查

## 核心原则

**头文件标注错误是下游大量告警的根因。先修头文件，再修源文件。**

更重要的是：**编译器只能拦下"标注互相矛盾"，拦不下"标注比实现弱"。** 实现里凡有 `UNSAFE` 块包出来的指针，其 OWNED / BORROW / `_ArrayElem` / `_Nullable` / `const` 都必须人工对照实现语义标注 —— 这就是头文件审查的主战场。

## 标注的两条决策路径

写一个函数签名的时候，按下面两条路径之一定结论：

### 路径 1：从实现语义反推（推荐）

| 实现里这一段在做什么 | 头文件该标 | 编译器会诊断错标吗 |
|---------------------|-----------|-------------------|
| `return SAFE_MEMALLOC(T);` | `T *OWNED` | ✅ |
| `return SAFE_MEMALLOC_ARR(T, n);` | `T *OWNED_ARRAY _Nullable` | ✅ |
| `UNSAFE { return (T*)malloc(...); }` | **应**该 `T *OWNED`，错标裸指针 | ❌ 静默通过 |
| `UNSAFE { return (T*)calloc(n, sizeof(T)); }` | **应**该 `T *OWNED_ARRAY`，错标 `T *OWNED` 则调用方无法下标 | ❌ 静默通过 |
| `return &_Const s->v;`（s 是 BORROW 参数） | `const T *BORROW` + 有 BORROW 参数 | ✅ |
| `return &g_static;`（返回全局/静态） | `T *`（裸指针；不能 BORROW） | ✅ |
| `*pp = __take_from_raw(malloc(...));`（出参传新分配） | `T *OWNED *pp` | ❌ 标 `T **pp` 也过 |
| `*p = newv;`（修改入参指向的值） | `T *BORROW` | — |
| `return *p;`（只读） | `const T *BORROW` | ❌ 漏 const 静默通过 |
| `SAFE_FREE(p);`（在内部释放入参） | `T *OWNED` | ✅ 错标 BORROW 会报 |
| 把入参存到全局 / 长生命周期容器 | **不能** BORROW；必须 OWNED 或拷贝 | ✅ |

**结论**：写头文件时**先读实现**。遇到 `UNSAFE` 块返回 / 出参写入的指针，编译器**不会**回头校验，所有判断都靠人工。

### 路径 2：从参数/返回值在函数边界的角色反推

| 角色 | 推荐标注 |
|------|---------|
| 只读访问 | `const T *BORROW` |
| 修改内容不转移 | `T *BORROW` |
| 接管释放责任 | `T *OWNED` |
| 需要 `[]` / 算术 | 加 `_ArrayElem` |
| 可能为 NULL | 加 `_Nullable`，使用前必须检查 |
| 返回入参借用 | `T *BORROW` **且**必须有 BORROW 参数 |
| 返回新分配单对象 | `T *OWNED` |
| 返回新分配数组 | `T *OWNED_ARRAY _Nullable` |
| 返回全局 / 静态 | 裸指针 `T *`（不能 BORROW，无 BORROW 参数） |
| 通过出参传出新分配 | `T *OWNED *pp` |
| 函数指针 typedef | 加 `SAFE`（`typedef SAFE int (*cb)(...);`） |

## `SAFE` 修饰

**所有头文件函数声明 + 函数指针 typedef 都必须有 `SAFE`。** 不带 `SAFE` 的函数会被 SAFE 函数当作 unsafe，调用点报"调用了 unsafe 函数"。

```c
// ✅
SAFE void process(int *BORROW p);
typedef SAFE void (*callback_t)(int *BORROW p);

// ❌ 漏 SAFE
void process(int *BORROW p);
typedef void (*callback_t)(int *BORROW p);
```

## 返回借用的生命周期规则

| 场景 | 返回值生命周期 |
|------|---------------|
| 一个 `BORROW` 参数 | = 该参数生命周期 |
| 多个 `BORROW` 参数 | = 所有 BORROW 参数生命周期的并集 |
| 无 `BORROW` 参数 | **编译错误**：`no _Borrow qualified type found in the function parameters` |

```c
// 一个 BORROW 参数
const char *BORROW get_name(const Struct *BORROW this);

// 多个 BORROW 参数（生命周期取并集）
const char *BORROW pick(const Struct *BORROW a, const Struct *BORROW b);

// ❌ 无 BORROW 参数，不能返回 BORROW
const char *BORROW get_static(void);   // 编译错误

// 返回全局/静态：裸指针
char *get_version(void);
```

## 全局变量与 `static`（A 节实测）

| 写法 | 结果 |
|------|------|
| `int *OWNED g;` / `int *BORROW g;` | ❌ 全局不能 `OWNED`/`BORROW` |
| `struct S { int *OWNED p; }; struct S g;` | ❌ 结构体**间接**含 `OWNED` 也禁 |
| `struct S { int *BORROW p; }; struct S g;` | ❌ 间接含 `BORROW` 也禁 |
| `struct S { int *p; }; struct S g;` | ✅ 含**裸**指针成员 OK |
| `int *_Nullable g = (int*)0;` | ✅ |
| `SAFE void f(){ static int *p; }` | ❌ SAFE 函数内默认禁可变 `static` |
| `SAFE void f(){ UNSAFE static int *p = (int*)0; }` | ✅ **单行 `UNSAFE`** 修饰即可放行（A13/A14/A15） |
| `SAFE void f(){ UNSAFE static int *OWNED _Nullable q = nullptr; }` | ✅ OWNED static 也行 |
| `SAFE void f(){ static const int K=1; }` | ✅ `const` 任何场景都 OK |
| `UNSAFE void f(){ static int *p; }` | ✅ UNSAFE 函数内 OK |

**SAFE 函数内确实需要可变模块状态：** 用 `UNSAFE static` 单行修饰，不必把整个函数改为 UNSAFE。

```c
SAFE int next_id(void) {
    UNSAFE static int counter = 0;     // 单行 UNSAFE 修饰
    UNSAFE { counter++; }              // 修改仍要 UNSAFE 块
    UNSAFE { return counter; }
}
```

并发 / 重入安全须人工保证，编译器在 UNSAFE 之后不再帮你检查。

**含资源的全局变量怎么办？**

```c
// 全局裸指针 + 在文档里写清楚所有权
// OWNERSHIP: 由 mod_init 分配，mod_shutdown 释放
static MyStruct *_Nullable g_inst = VOS_NULL_PTR;
```

含资源的全局**禁止**用 OWNED struct 包装（即便用了，BSC 也会报错）。

## 数组：普通数组 + `BORROW_ARRAY`

`_ArrayElem` 是用 `[]` / `++` / 算术的**门票**。普通 `BORROW` 不支持下标。

| 函数体怎么用 | 形参怎么标 |
|-------------|-----------|
| 只解引用一次 `*p` | `T *BORROW p` |
| 下标 `p[i]` / `p++` / `p+n` | `T *BORROW_ARRAY p`（+ `size_t n`） |
| 只读数组 | `const T *BORROW_ARRAY p` |
| 可空数组 | `T *BORROW_ARRAY _Nullable p` |
| 旧 C 风格 `T arr[N]` / `T arr[]` | 等价 `T *`，编译过，但推荐改 `*BORROW_ARRAY` |

调用方传入裸数组 `int a[3]; f(a);` 会**隐式**衰退为 `int *BORROW_ARRAY`，无需 cast。

转换方向（实测）：
- `BORROW_ARRAY` → `BORROW`：✅ 隐式降级
- `BORROW` → `BORROW_ARRAY`：❌ 不允许（禁止凭空获得算术能力）

## `OWNED` 数组（D 节实测）

`OWNED` 单对象**不能**下标 / 算术。要堆数组就用 `*OWNED_ARRAY`：

```c
// 分配
int *OWNED_ARRAY _Nullable arr = SAFE_MEMALLOC_ARR(int, n);
if (arr == VOS_NULL_PTR) return;       // 必须 narrow，因为下面 SAFE_FREE_ARR 不接 _Nullable

// 下标 OK（narrow 之后 arr 是 Nonnull）
arr[0] = 1;

// ❌ ++ 不允许（OWNED 数组的"头指针"不可移动）
arr++;   // error

// ✅ 借出元素位置作为迭代器
int *BORROW_ARRAY it = &_Mut arr[0];
it++;    // OK

// ❌ 隐式传给 BORROW_ARRAY 形参
extern SAFE void f(int *BORROW_ARRAY p, size_t n);
f(arr, n);                   // error: forbidden in the safe zone

// ✅ 显式借用第一个元素
f(&_Mut arr[0], n);          // OK

// 释放
SAFE_FREE_ARR(arr);
```

形参 / 返回值 / 结构体成员都可以是 `T *OWNED_ARRAY`。`SAFE_MEMALLOC_ARR(T, n)` 总是返回 `_Nullable`，本地变量必须声明为 `*OWNED_ARRAY _Nullable` 或先 narrow 才能转。

## 二级指针（C 节实测 — 修正旧表）

| 签名 | 编译 | 典型用法 |
|------|------|---------|
| `int *BORROW *pp` | ✅ | 调用方传 `&borrow_var` 给函数读 |
| `int **BORROW pp` | ✅ | 函数透过 `*pp = newv;` 写穿外层 |
| `int *OWNED *BORROW pp` | ✅ | 函数借入"拥有指针的位置" |
| `int *BORROW *BORROW pp` | ❌ | `cannot be qualified by '_Borrow'` — 禁用嵌套借用 |
| `int *BORROW *OWNED pp` | ✅（函数体需消费 pp） | 罕见 |
| `int *OWNED *OWNED pp` | ❌ 实际不可用 | 消费 `*pp` 后 `pp` 成 partial move，无法整体释放 |
| `int **OWNED pp` | ✅（函数体需消费 pp） | 接管二级裸数组所有权 |
| **`int *OWNED *pp`** ⭐ | ✅ | **出参传新分配**：`UNSAFE { *pp = __take_from_raw(malloc(...)); }` |
| `int **pp` | ✅ | C 风格双裸，配 UNSAFE 用，靠注释说明所有权 |

**首选模式：**
- 出参传出新分配 → `T *OWNED *pp`
- 借给函数让其修改内层指针 → `T **BORROW pp`
- 转移持有 OWNED 的二级指针 → `T **OWNED pp` 或 `T *OWNED *OWNED pp`（后者实际不可用，改 `T **OWNED`）
- 其余复杂场景 → 退化为 `T **pp` + UNSAFE，并在头文件注释所有权约定

### 二级指针的责任划分

| 签名 | 调用方负责 | 函数负责 |
|------|-----------|---------|
| `T *BORROW *pp` | 分配 `pp`，确保 `*pp` 在调用期有效 | 不释放任何 |
| `T **BORROW pp` | 分配 `pp` 和 `*pp` | 不释放 |
| `T *OWNED *BORROW pp` | 分配 `pp`，`*pp` 由函数释放或交还 | 释放 `*pp` |
| `T *OWNED *pp` | 分配 `pp`；调用后**必须** `SAFE_FREE(*pp)` | 写 `*pp = OWNED 新指针` |
| `T **OWNED pp` | 分配 `pp` 和 `*pp`，传出所有权 | 释放两层 |
| `T **pp` | 文档约定 | 文档约定 |

## 结构体成员标注

> 关键不对称（E 节实测）：struct **可以**含 OWNED 成员被 BORROW/OWNED 参数包装；但 struct **不能**含 BORROW 成员被 BORROW 参数包装（间接 borrow 触发"不能嵌套 borrow"）。

| 场景 | 规则 |
|------|------|
| 含 OWNED 成员的 struct 作 `*BORROW` / `*OWNED` 参数 | ✅ |
| 含 OWNED 成员的 struct 作**全局** | ❌（A5）含 `_Owned` 类型 |
| 含 BORROW 成员的 struct 作**任何** `*BORROW` 用途 | ❌（E15）含 `_Borrow` 类型 |
| 含 BORROW 成员的 struct 作**全局** | ❌（A7） |
| 含**裸**指针成员的 struct | ✅ 任意位置可用 |

**本次迁移结论**：结构体成员**不**使用 BORROW；OWNED 仅用于非全局且非嵌套场景；其余统一用裸指针 + 文档说明所有权。

释放含 `OWNED` 成员的结构体：

```c
SAFE void free_struct(struct WithPtr *OWNED s) {
    UNSAFE { free(__move_to_raw(s->name)); }
    UNSAFE { free((void*)__move_to_raw(s)); }
}
```

## `_Nullable` 与 `OWNED` 的初始化

| 写法 | 结果 |
|------|------|
| `int *OWNED p = nullptr;` | ❌ `nonnull pointer cannot be assigned by nullable pointer` |
| `int *OWNED _Nullable p = nullptr;` | ✅ |
| `int *OWNED p = SAFE_MEMALLOC(int);` | ❌ `nonnull pointer cannot be assigned by nullable pointer` —— `bsc_malloc<T>` 返回 `_Nullable`，可能 OOM |
| `int *OWNED _Nullable p = SAFE_MEMALLOC(int);` | ✅（推荐写法，使用前 narrow 到非空） |
| `int *OWNED_ARRAY _Nullable arr = SAFE_MEMALLOC_ARR(int, n);` | ✅ 数组分配同样返回 `_Nullable` |
| `SAFE_FREE(p);` 其中 `p` 是 `_Nullable` | ✅ `bsc_free<T>` 参数标 `_Nullable`，可空 |
| `SAFE_FREE_ARR(arr);` 其中 `arr` 是 `_Nullable` | ❌ `cannot pass nullable pointer argument` —— `bsc_free_array<T>` 参数标 `_Null_unspecified`（BSC 编译器对 `__move_array_to_raw + _Nullable + (void*) cast` 组合有 bug），必须先 `if (arr != VOS_NULL_PTR) { SAFE_FREE_ARR(arr); }` narrow |

> **关键**：项目所有 `SAFE_MEMALLOC` / `SAFE_CALLOC` / `SAFE_MEMALLOC_ARR` / `SAFE_CALLOC_ARR` 都返回 `_Nullable` —— `common/bsc_compat.h` 里 `bsc_malloc<T>` 系列在 OOM 时返回 `nullptr`。本地变量类型必须配 `_Nullable`，或 narrow 后转给 `*OWNED` 形参。这跟 `bishengc_safety.hbs` 的 `safe_malloc<T>(val)`（OOM 内部 panic、返回 non-null）**不同**，迁移时容易混淆。
>
> **释放端不对称**：`SAFE_FREE(_Nullable p)` 可空直接调；`SAFE_FREE_ARR(_Nullable arr)` 不可，要先 `if`-narrow。原因写在 `common/bsc_compat.h` `bsc_free_array` 注释里——BSC 编译器对 OWNED 数组 + `_Nullable` + void* cast 组合有 bug，绕过法是参数用 `_Null_unspecified` + 调用方 narrow。

## `union` 不能含 OWNED / BORROW

```c
union U { int *OWNED p; int *q; };   // ❌
union U { int *BORROW p; int *q; };  // ❌
union U { int *p; int *q; };         // ✅ 裸指针 OK
```

## SAFE 区里把"裸指针"转给 `*BORROW` 参数（实测 G 节）

**典型场景**：内联函数 `_Safe static inline f(buffer *_Borrow b, ...)` 把上游 `_Safe const buffer *get_static(void)` 返回的裸指针，转发给另一个 `_Safe void g(const buffer *_Borrow x)`。

编译器对**裸 → `_Borrow`** 的转换在 SAFE 区**全面拒绝**，包括：

| 写法 | 结果 |
|------|------|
| `g(get_static())` | ❌ |
| `g((const buffer *)get_static())` | ❌ |
| `g((const buffer *BORROW)get_static())`（无 `_Unsafe`） | ❌ |
| `g(_Unsafe((const buffer *)get_static()))`（cast 仅到裸） | ❌ |
| `g(&_Const *get_static())` | ❌ `'*' operator is forbidden in the safe zone` |
| **`g(_Unsafe((const buffer *BORROW)get_static()))`** ⭐ | ✅ |
| `_Unsafe { g((const buffer *BORROW)get_static()); }` | ✅ |
| `_Unsafe { const buffer *BORROW b = (const buffer *)get_static(); g(b); }` | ❌（cast 必须到 `_Borrow`） |
| `_Unsafe { const buffer *BORROW b = (const buffer *BORROW)get_static(); g(b); }` | ✅ |

**结论**：`_Unsafe(...)` 表达式形式必须**同时**满足两个条件：
1. cast 显式落到 `T *BORROW`（不能停在 `T *`）
2. 整个 cast 表达式被 `_Unsafe()` 包住（或处在 `_Unsafe { }` 块里）

项目宏 `GET_BORROW_FROM_PTR(T, p)` 已修正为 `_Unsafe((T *BORROW)(p))`，安全包装上面"⭐"那一行。

## 编译器**拦不下**的错标（code review 重点）

这五类在 UNSAFE 块掩护下静默通过编译，全靠人工：

1. **`malloc` 返回标裸指针** — 上游不知道要 free。
2. **`calloc(n, sizeof(T))` 返回标 `*OWNED`（漏 `_ArrayElem`）** — 调用方无法 `[i]`。
3. **返回入参成员标裸指针** — 生命周期保护丢失。
4. **出参用 `T **pp` 而非 `T *OWNED *pp`** — 调用方不知道要 free。
5. **只读形参漏 `const`** — 失去 const 信号。

## 禁用 / 不使用的特性

| 特性 | 状态 |
|------|------|
| `OWNED struct`（含析构、可见性、成员函数等） | 本次迁移不用 |
| 泛型 | 仅 `bsc_compat.h` 内部 inline 函数，业务代码禁用 |
| 成员函数 | 不用 |
| Trait | 不用 |
| `BORROW` 作 struct 成员 | 不用（E15 限制） |

## 实测依据

完整测试矩阵（78 case）：
- [`assets/run_matrix.py`](assets/run_matrix.py) — 驱动脚本，可直接运行
- [`assets/matrix-results.md`](assets/matrix-results.md) — 原始结果
- [`assets/constraints-test-report.md`](assets/constraints-test-report.md) — 按 A/B/C/D/E/F 六节整理的实测报告，含全部"实现 → 标注"决策依据
