# BSC 头文件标注约束测试报告

> **测试编译器**：`/home/zly/bsc/llvm-project/install/bin/clang` (BiSheng C 15.0.4 fork)
> **驱动脚本**：[`run_matrix.py`](run_matrix.py) — 共 78 个独立 case
> **原始结果**：[`matrix-results.md`](matrix-results.md)
> **更新日期**：2026-06-14

测试方法：每个组合写入独立 `.c` 文件 → `clang -xbsc -fsyntax-only` → 记录 OK / 首条 error。

---

## A. 全局变量与 `static`

| ID | 声明 | 结果 | 说明 |
|----|------|------|------|
| A1 | `int *OWNED g = nullptr;` | ❌ | `type of global variable cannot be qualified by '_Owned'` |
| A2 | `int *BORROW g = &_Const x;` | ❌ | `cannot be qualified by '_Borrow'` |
| A3 | `int *g = (int*)0;` | ✅ | 全局裸指针 OK |
| A4 | `int *_Nullable g = (int*)0;` | ✅ | 全局 `_Nullable` 裸指针 OK |
| A5 | `struct S{int *OWNED p;}; struct S g;` | ❌ | `'struct S' contains '_Owned' type` |
| A6 | `struct S{int *p;}; struct S g;` | ✅ | 含**裸**指针成员 OK |
| A7 | `struct S{int *BORROW p;}; struct S g;` | ❌ | `'struct S' contains '_Borrow' type` |
| A8 | `SAFE f(){ static int *OWNED p; }` | ❌ | `defining mutable global variables is not allowed within the safe zone` |
| A9 | `SAFE f(){ static int *p; }` | ❌ | 同上 — 不带 `UNSAFE` 修饰的可变 `static` 在 SAFE 函数内禁 |
| A10 | `UNSAFE f(){ static int *p; }` | ✅ | UNSAFE 函数内可以 |
| A11 | `SAFE f(){ static const int K = 1; }` | ✅ | `const` 不可变 OK |
| A12 | `static const int K = 1;` (文件作用域) | ✅ | OK |
| A13 | `SAFE f(){ UNSAFE static int x = 1; }` | ✅ | **单行 `UNSAFE` 修饰**绕过限制 |
| A14 | `SAFE f(){ UNSAFE static int *p = (int*)0; }` | ✅ | 裸指针 static 也可 |
| A15 | `SAFE f(){ UNSAFE static int *OWNED _Nullable q = nullptr; }` | ✅ | OWNED static 也可 |

**规则汇总：**
- 全局变量 / 文件作用域：**不能**直接或间接（通过 struct 成员）含 `OWNED`/`BORROW`。
- SAFE 函数内：默认禁可变 `static`；**单行 `UNSAFE` 修饰**（`UNSAFE static T x = ...;`）即可放行，不必把整个函数改成 UNSAFE。
- 需要可变模块状态又想保持 SAFE 接口时：在函数体内用 `UNSAFE static`，仍须人工保证并发 / 生命周期安全。
- `static const` 任何场景都 OK。

---

## B. 数组（参数 / 借用 / 隐式转换）

| ID | 写法 | 结果 | 说明 |
|----|------|------|------|
| B1 | `void f(int arr[10])` | ✅ | C 兼容，等价 `int *` |
| B2 | `void f(int arr[])` | ✅ | C 兼容，等价 `int *` |
| B3 | `void f(int *BORROW_ARRAY arr, size_t n)` | ✅ | 推荐写法 |
| B4 | `void f(const int *BORROW_ARRAY arr, size_t n)` | ✅ | 只读数组 |
| B5 | `int f(int *BORROW_ARRAY arr){ return arr[0]; }` | ✅ | `_ArrayElem` 允许 `[]` |
| B6 | `int a[3]; g(a);` → `int *BORROW_ARRAY` 形参 | ✅ | 裸数组**隐式**转 `BORROW_ARRAY` |
| B7 | `int f(int *BORROW p){ return p[0]; }` | ❌ | `subscript of _Borrow pointer is not allowed` |
| B8 | `void f(int *BORROW p){ p++; }` | ❌ | `'++' is not supported on 'int *_Borrow'` |
| B9 | `BORROW_ARRAY` → `BORROW` 形参 | ✅ | 隐式**降级** OK |
| B10 | `BORROW` → `BORROW_ARRAY` 形参 | ❌ | 反向**不允许** |

**规则汇总：**
- 函数若需要 `arr[i]` / `arr++` / `arr + n`：参数必须 `T *BORROW_ARRAY`。
- 只解引用一个元素：`T *BORROW` 即可。
- 调用方传入裸数组（`int a[N]`）会自动衰退为 `*BORROW_ARRAY`，无需手动转。
- `_ArrayElem` 是单向语义：**降级**到普通 `BORROW` OK，反向**禁止**。

---

## C. 二级指针（修正版 — 实测覆盖）

> ⚠️ 此节修正旧报告的二级指针结论。

| ID | 签名 | 结果 | 函数体使用 | 说明 |
|----|------|------|-----------|------|
| C1 | `void f(int *BORROW *pp)` | ✅ | 调用方传 `&borrow_var` | 外裸内借 |
| C2 | `void f(int **BORROW pp)` | ✅ | `*pp = newv;` 可写穿 | 外借内裸 |
| C3 | `void f(int *OWNED *BORROW pp)` | ✅ | 调用方持有 OWNED，函数借 | 外借内 owned |
| C4 | `void f(int *BORROW *BORROW pp)` | ❌ | — | `type of 'int *_Borrow' cannot be qualified by '_Borrow'` |
| C5 | `void f(int *BORROW *OWNED pp)` | ✅* | 函数必须**消费** `pp` 否则泄漏 | 外 owned 内借 |
| C6 | `void f(int *OWNED *OWNED pp)` | ❌ | — | 实测：消费 `*pp` 后 `pp` 已被部分 move，无法再消费整体（`use of all moved value: pp`）。**实际不可用** |
| C7 | `void f(int **OWNED pp)` | ✅* | 函数必须**消费** `pp` | 外 owned 内裸 |
| C8 | `void f(int *OWNED *pp)` | ✅ | `*pp = __take_from_raw(...)` 用于出参 | 外裸内 owned ⭐ 出参常用 |
| C9 | `void f(int **pp)` | ✅ | 双裸，C 风格 | 退化方案 |

\* 需要在函数内部消费掉 `OWNED` 参数（释放或转移），否则 `memory leak`。

**规则汇总：**
- **禁用**：`*BORROW *BORROW`（C4，BSC 不允许嵌套 borrow）。
- **实际不可用**：`*OWNED *OWNED`（C6，partial move 死锁）。
- **可用 7 种**：C1, C2, C3, C5, C7, C8, C9。
- **首选模式**：
  - 出参传出新分配 → `T *OWNED *pp`（C8）+ `*pp = __take_from_raw(...)`。
  - 借给函数让其修改内层指针 → `T **BORROW pp`（C2）。
  - 转移所有权数组并由函数释放 → `T **OWNED pp`（C7）。
  - 其余复杂场景 → 退化为 `T **pp`（C9）+ UNSAFE，并在头文件注释所有权。

---

## D. `OWNED` 数组

| ID | 写法 | 结果 | 说明 |
|----|------|------|------|
| D1 | `int *OWNED_ARRAY arr = SAFE_MEMALLOC_ARR(int, 10); SAFE_FREE_ARR(arr);` | ✅ | 标准分配/释放 |
| D2 | `arr[0] = 1;` | ✅ | `_ArrayElem` 允许下标 |
| D3 | `arr++;` | ❌ | `'++' is not supported on 'int *_Owned _ArrayElem'` |
| D4 | `int *OWNED_ARRAY _Nullable arr = ...` | ✅ | `SAFE_MEMALLOC_ARR` 返回 `_Nullable`，必须 narrow 或加 `_Nullable` |
| D5 | `void take(int *OWNED_ARRAY arr)` | ✅ | OWNED 数组作参数 |
| D6 | `int *OWNED_ARRAY make(size_t n)` | ✅ | OWNED 数组作返回值 |
| D7 | `struct S { int *OWNED_ARRAY arr; }` | ✅ | OWNED 数组作结构体成员 |
| D8 | `int *OWNED p; p[0] = 1;` | ❌ | `_Owned pointer ... do not support ArraySubscript` |
| D9 | `OWNED_ARRAY` 隐式传给 `BORROW_ARRAY` 形参 | ❌ | `forbidden in the safe zone` |
| D10 | 显式 `use(&_Mut arr[0], n)` | ✅ | 通过元素借用进入 `BORROW_ARRAY` |

**规则汇总：**
- `OWNED` 单对象**禁**下标 / 算术（D8）。要数组就用 `*OWNED_ARRAY` + `SAFE_MEMALLOC_ARR(T, n)`。
- `OWNED_ARRAY` 仍**禁** `++`（D3）—— 拥有数组**头**的指针不可移动。要遍历需要先借用：`int *BORROW_ARRAY it = &_Mut arr[0]; it++;`。
- `OWNED_ARRAY` 不会**隐式**降到 `BORROW_ARRAY`（D9，跟 `OWNED → BORROW` 单对象规则不同）。要借出去给函数：**显式** `&_Mut arr[0]`（D10）。
- `SAFE_MEMALLOC_ARR(T, n)` 总是返回 `_Nullable`，本地变量必须声明 `*OWNED_ARRAY _Nullable` 或先 narrow。

---

## E. 组合与边界

| ID | 场景 | 结果 | 说明 |
|----|------|------|------|
| E1 | `const int *BORROW_ARRAY _Nullable` | ✅ | 4 种限定符可叠加 |
| E2 | 返回 `*BORROW`，含 BORROW 参数，但 `s->p` 是**裸**成员 | ❌ | 裸指针成员不能隐式作 BORROW 返回，需 `&_Const *s->p` |
| E3 | 返回 `*BORROW`，无任何 BORROW 参数 | ❌ | `no _Borrow qualified type found in the function parameters` |
| E4 | `typedef SAFE int (*cb_t)(...)` | ✅ | 函数指针 SAFE |
| E5 | `typedef int (*cb_t)(...)` 给 SAFE 函数用 | ✅ | typedef 上的 SAFE 可省略，但**不推荐**（调用点可能不报错但语义弱） |
| E6 | `union U { int *BORROW p; }` | ❌ | union 不能含 BORROW |
| E7 | `union U { int *OWNED p; }` | ❌ | union 不能含 OWNED |
| E8 | 局部 `int *OWNED p = nullptr;` | ❌ | `nonnull pointer cannot be assigned by nullable` |
| E9 | 局部 `int *OWNED _Nullable p = nullptr;` | ✅ | 必须加 `_Nullable` 才能存 null |
| E10 | 含 OWNED 成员的 struct 作 `*BORROW` 参数 | ✅ | OK |
| E11 | 含 OWNED 成员的 struct 作 `*OWNED` 参数（消费） | ✅ | OK |
| E12 | 返回 `int *BORROW *`（外裸内借） | ✅ | 二级指针作返回 |
| E13 | 返回 `*BORROW_ARRAY`，含同类参数 | ✅ | 数组借用穿透 |
| E14 | `int *OWNED_ARRAY _Nullable make(...)` | ✅ | 可空 OWNED 数组返回 |
| **E15** | 含 BORROW 成员的 struct 作 `*BORROW` 参数 | ❌ | `'struct S' contains '_Borrow' type` |

**规则汇总：**
- **OWNED struct 成员 vs BORROW struct 成员的不对称性**（E10/E15）：
  - struct 可以**含 OWNED 成员**，并被 `*BORROW` / `*OWNED` 借用 / 接管（E10/E11）。
  - struct **不能含 BORROW 成员**作为 `*BORROW` 参数（E15）—— 规则跟全局变量（A7）一致：任何携带 `_Borrow` 的容器在被 `_Borrow` 二次限定时报错。
- **结论**：本次迁移**不要**在结构体里放 `BORROW` 成员；改成裸指针 + 文档约定生命周期。
- `OWNED` 不带 `_Nullable` 时不能存 `nullptr`（E8/E9），全部 OWNED 局部变量初始化为 nullptr 时必须加 `_Nullable`。
- `union` 不能含 OWNED/BORROW（E6/E7）。
- 返回 BORROW 必须**有** BORROW 参数（E3），并且返回值必须**确实**来自某个 BORROW 参数（E2 失败因为成员是裸指针不可隐式转）。

---

## F. 实现语义 → 标注（编译器是否拦得住）

这一节回答用户的核心诉求：**根据实现的真实语义，决定头文件的标注；编译器在哪些错标注上能给出诊断，哪些不能。**

| ID | 实现做了什么 | 该用的标注 | 错标会被诊断吗 | 说明 |
|----|-------------|-----------|----------------|------|
| F1 | `return SAFE_MEMALLOC(int);` | `int *OWNED` | — | 正确：✅ |
| F2 | UNSAFE 体内 `return malloc(...);`，签名标**裸** | （错） | ❌ 不诊断 | **编译过**！UNSAFE 把 malloc 包成裸指针，上游没人知道要 free。这是头文件审查的**主战场** |
| F3 | malloc 返回，签名标 `BORROW` | （错） | ✅ 诊断 | `no _Borrow qualified type found in the function parameters` |
| F4 | `return SAFE_MEMALLOC_ARR(int, n);` | `int *OWNED_ARRAY` | — | 正确 |
| F5 | UNSAFE 体内 `calloc(n, ...)`，签名标 `int *OWNED` | （次优） | ❌ 不诊断 | 编译过，但调用方无法 `arr[i]`（D8）。应该改为 `*OWNED_ARRAY` |
| F6 | `return &_Const s->v;`（v 是 struct 字段） | `const int *BORROW`，需 BORROW 参数 | — | 正确 |
| F7 | UNSAFE 体内 `return &s->v;`，签名标**裸** | （错） | ❌ 不诊断 | 编译过，生命周期保护丢失 |
| F8 | `return &g_v;`（g_v 静态全局） | 裸指针 | — | 正确（不能用 BORROW，无 BORROW 参数） |
| F9 | `return &g_v;`，签名标 `BORROW` | （错） | ✅ 诊断 | `no _Borrow qualified type found in the parameters` |
| F10 | `*pp = __take_from_raw(malloc(...));`（出参传新分配） | `T *OWNED *pp` | — | 正确 ⭐ |
| F11 | 同 F10 但签名标 `T **` | （错） | ❌ 不诊断 | 编译过，调用方不知道要 free |
| F12 | `return *p;`（只读） | `const T *BORROW` | — | 正确 |
| F13 | `*p = *p + 1;`（修改） | `T *BORROW` | — | 正确 |
| F14 | 只读，但签名漏 `const` | （次优） | ❌ 不诊断 | 编译过，调用方失去 const 信号 |
| F15 | `SAFE_FREE(p);` 参数标 `OWNED` | `T *OWNED` | — | 正确 |
| F16 | 同 F15 但参数标 `BORROW` | （错） | ✅ 诊断 | `conversion from 'int *_Borrow' to 'void *_Owned' is forbidden` |
| F17 | `g = p;`（把入参存到全局），参数 `BORROW` | （错） | ✅ 诊断 | `incompatible _Borrow types` |
| F18 | 在 wrapper 函数里把 BORROW 入参传给另一个 BORROW 函数 | 链式 `*BORROW` | — | 生命周期正确传递 |
| F19 | 返回局部变量地址的 BORROW | （错） | ✅ 诊断 (NLL) | `local.v does not live long enough` |
| F20 | UNSAFE 体内 `calloc(1, sizeof(T))` 标 `OWNED` | `T *OWNED` | — | 正确（注意：用于**单**对象，要数组就用 `*OWNED_ARRAY`） |

**关键发现 — UNSAFE 块是头文件标注的"黑洞"：**

任何 UNSAFE 函数体可以把 `void*`/`int*` 任意装配成裸指针返回，编译器对**头文件签名**不会回头校验函数体的实际语义。因此 **F2 / F5 / F7 / F11 / F14 类错标全部静默通过编译**。这就是为什么 SKILL 必须先讲 "看实现写标注" 的决策树 —— 编译器只能拦下"标注互相矛盾"，拦不下"标注比实现弱"。

**编译器能拦下的错标：**
1. 返回 BORROW 但无 BORROW 参数（F3, F9）。
2. BORROW → OWNED 自动转（F16）—— `BORROW` 参数不能 `free`。
3. BORROW 入参写穿到全局裸指针（F17）。
4. 借用生命周期不够长（F19，NLL 检查）。

**编译器拦不下的错标（需要 code review）：**
1. `malloc` 返回值标成裸指针（F2）。
2. `calloc(n,T)` 返回值标 `*OWNED` 而非 `*OWNED_ARRAY`（F5） —— 调用方无法 `[i]`。
3. 入参成员返回标裸指针（F7） —— 生命周期保护丢失。
4. 出参传新分配但用 `T **`（F11）。
5. 只读形参漏 `const`（F14）。

---

## G. SAFE 区里 raw → `_Borrow` 的合法形式

触发场景：`_Safe` 函数返回裸指针（指向静态全局或上游接口），在另一个 `_Safe` 调用点要把它传给 `_Borrow` 形参。例如：

```c
_Safe const buffer *http_version_buf(http_version_t i);   // 返回静态表 -> 裸
_Safe void buffer_append_buffer(buffer *_Borrow b, const buffer *_Borrow src);

_Safe static inline void http_version_append(buffer *_Borrow b, http_version_t v) {
    /* 需要把裸的 http_version_buf(...) 转给 _Borrow 形参 */
}
```

| ID | 写法 | 结果 |
|----|------|------|
| G1 | `take(get_raw())` | ❌ `conversion ... forbidden in safe zone` |
| G2 | `take((int*)get_raw())` | ❌ 同上 |
| G3 | `take((int*_Borrow)get_raw())`（无 `_Unsafe`） | ❌ 同上 |
| G4 | `take(_Unsafe((int*)get_raw()))` —— cast 仅到裸 | ❌ 同上 |
| **G5** | `take(_Unsafe((int*_Borrow)get_raw()))` ⭐ | ✅ |
| G6 | `_Unsafe { int *_Borrow b = (int*)get_raw(); }` | ❌ `incompatible _Borrow types` |
| G7 | `_Unsafe { int *_Borrow b = (int*_Borrow)get_raw(); }` | ✅ |
| G8 | `take(&_Const *get_raw())` | ❌ `'*' operator is forbidden in the safe zone` |

**规则**：合法形式只有两种，**且 cast 必须显式 `T *_Borrow`，cast 必须被 `_Unsafe` 包住**：

```c
/* 表达式形式（推荐） */
take(_Unsafe((T *_Borrow)raw_ptr));

/* 块形式 */
_Unsafe {
    T *_Borrow b = (T *_Borrow)raw_ptr;
    take(b);
}
```

`common/bsc_compat.h` 的 `GET_BORROW_FROM_PTR(T, p)` 宏已修正为 `_Unsafe((T _Borrow)(p))`（`T` 是完整指针类型如 `int *`），对应 G5。

**头文件层面的影响**：`_Safe static inline` wrapper 在头文件里调用上游"返回裸指针的 `_Safe` 函数"时，必须用 G5/G7 形式做转换，**不能**写 `&_Const *raw`（这是直觉错误，G8 实测拒）。

---

## H. 双编译宏（`SAFE_MEMALLOC` / `SAFE_FREE` 系列）的 nullability

`common/bsc_compat.h` 提供的双编译宏在 BSC 模式下展开为 `bsc_malloc<T>()` / `bsc_free<T>(p)` 等泛型函数。**这些泛型函数的返回值和参数 nullability 跟 `bishengc_safety.hbs` 里的 `safe_malloc<T>(val)` / `safe_free` 不一样**，迁移时极易踩坑。

| ID | 写法 | 结果 | 说明 |
|----|------|------|------|
| H1 | `int *_Owned p = SAFE_MEMALLOC(int);` | ❌ | `nonnull pointer cannot be assigned by nullable pointer` —— `bsc_malloc<T>` 返回 `_Nullable` |
| H2 | `int *_Owned _Nullable p = SAFE_MEMALLOC(int); SAFE_FREE(p);` | ✅ | 正确写法 |
| H3 | `SAFE_FREE(p)` 其中 `p` 是 `_Owned _Nullable` | ✅ | `bsc_free<T>` 参数标 `_Nullable` |
| **H4** | `SAFE_FREE_ARR(arr)` 其中 `arr` 是 `_Owned _ArrayElem _Nullable` | ❌ | `cannot pass nullable pointer argument` —— `bsc_free_array<T>` 参数标 `_Null_unspecified`（BSC 编译器 bug 绕过） |
| H5 | `if (arr != nullptr) SAFE_FREE_ARR(arr);` narrow 后 | ✅ | 唯一正确写法 |

**规则汇总：**
- `SAFE_MEMALLOC` / `SAFE_CALLOC` / `SAFE_MEMALLOC_ARR` / `SAFE_CALLOC_ARR` **全部返回 `_Nullable`**。本地变量必须配 `_Nullable`，或先 narrow 才能转给 `*OWNED` 形参。
- `SAFE_FREE` 接 `_Nullable`：✅
- `SAFE_FREE_ARR` **不接** `_Nullable`：❌，必须 narrow（`if (arr != VOS_NULL_PTR)`）再调。原因写在 `bsc_compat.h` 的 `bsc_free_array` 注释里——BSC 编译器对 `__move_array_to_raw + _Nullable + void* cast` 的组合无法正确剥离 `_Owned`，绕过法是参数标 `_Null_unspecified`，把 narrow 责任推给调用方。

这一节对应文档常见错误：把 `safe_malloc<int>(0)`（返回 non-null，panic-on-OOM）"等价"替换成 `SAFE_MEMALLOC(int)`（返回 `_Nullable`，OOM 返回 nullptr）。语义不同，编译器在 H1/H4 上会拦下，但 docs 里 LHS 类型若仍写 `*_Owned`（漏 `_Nullable`）就会同样报错。

---

## 关键规则速查（Cheat Sheet）

```
┌─────────────────────────────────────────────────────────────────┐
│  全局 / static                                                  │
├─────────────────────────────────────────────────────────────────┤
│  • OWNED / BORROW（直接或通过 struct 成员）       — 禁         │
│  • static 可变（包括裸指针）在 SAFE 函数内       — 禁         │
│  • static const                                  — OK          │
│  • 文件作用域裸指针 / _Nullable 裸指针            — OK          │
└─────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────┐
│  数组形参                                                       │
├─────────────────────────────────────────────────────────────────┤
│  • 函数体只需取一个元素            → T *BORROW                  │
│  • 函数体需要 [] / ++ / 算术      → T *BORROW_ARRAY        │
│  • 只读                          → 加 const                    │
│  • 可空                          → 加 _Nullable                │
│  • 兼容 C: T arr[N] / T arr[]    → 等价 T *                    │
└─────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────┐
│  二级指针（按用途选）                                           │
├─────────────────────────────────────────────────────────────────┤
│  出参传出新分配         → T *OWNED *pp        ⭐               │
│  修改外层指向            → T **BORROW pp                       │
│  接管 OWNED 数组转移     → T **OWNED pp（消费 pp）              │
│  借入持有 OWNED 的指针   → T *OWNED *BORROW pp                  │
│  不能用                  → T *BORROW *BORROW、T *OWNED *OWNED  │
│  C 风格退化              → T **pp（裸） + 文档约定              │
└─────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────┐
│  OWNED 数组                                                     │
├─────────────────────────────────────────────────────────────────┤
│  分配                    → SAFE_MEMALLOC_ARR(T, n)              │
│  类型                    → T *OWNED_ARRAY _Nullable        │
│  下标                    → arr[i]        ✅                     │
│  ++ / 指针算术           → ❌（用借用迭代 &_Mut arr[0]）        │
│  传 BORROW_ARRAY    → ❌ 隐式；✅ 显式 &_Mut arr[0]        │
│  释放                    → SAFE_FREE_ARR(arr)                   │
└─────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────┐
│  返回值（按语义选）                                             │
├─────────────────────────────────────────────────────────────────┤
│  函数 malloc 单对象      → T *OWNED                             │
│  函数 calloc(n, T)       → T *OWNED_ARRAY                  │
│  返回入参成员/借用       → T *BORROW（必须有 BORROW 参数）     │
│  返回 static / global   → T *（裸指针，不能 BORROW）           │
│  返回临时（生命周期短）   → 不要返回；改出参或重设计           │
└─────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────┐
│  结构体成员                                                     │
├─────────────────────────────────────────────────────────────────┤
│  含 OWNED 成员，作 BORROW/OWNED 参数         — ✅              │
│  含 BORROW 成员，作 BORROW 参数              — ❌（E15）       │
│  含 OWNED / BORROW 成员，作全局              — ❌（A5/A7）     │
│  → 结论：本次迁移结构体成员**不**使用 BORROW；OWNED 仅在非全局  │
└─────────────────────────────────────────────────────────────────┘
```

---

## 总结：编译器视角 vs 设计视角

| 维度 | 编译器拦得住 | 编译器拦不住，靠 code review |
|------|-------------|------------------------------|
| 标注互相矛盾 | ✅ | — |
| BORROW 生命周期不足 | ✅ NLL | — |
| BORROW 升级为 OWNED | ✅ | — |
| 返回 BORROW 无 BORROW 参数 | ✅ | — |
| UNSAFE 体内合成的指针标弱 | — | **❗** F2/F5/F7/F11 |
| 漏标 `const` / `_Nullable` | — | **❗** F14 |
| OWNED 单对象 vs OWNED 数组混淆 | — | **❗** F5 |

**头文件检查的核心工作就是补齐这张表右列。** 实现里只要存在 `_Unsafe { ... }`，它返回的指针类型、出参填写的指针类型、入参实际接管的责任，都必须人工对照实现去标注，编译器无法代劳。
