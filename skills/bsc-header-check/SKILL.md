---
name: bsc-header-check
description: "检查 BSC 头文件接口标注是否正确。Use when users ask to check if header file annotations are correct, verify OWNED/BORROW/SAFE function signatures, decide how to annotate globals/arrays/double-pointers/owned-arrays/struct-members, or find root cause of type mismatch errors in BSC migration."
---

# BSC 头文件接口标注检查

## 核心原则

**头文件标注错误是下游大量告警的根因。先修头文件，再修源文件。**

更重要的是：**编译器只能拦下"标注互相矛盾"，拦不下"标注比实现弱"。** 实现里凡有 `UNSAFE` 块包出来的指针，其 OWNED / BORROW / `_ArrayElem` / NULLABLE / `const` 都必须人工对照实现语义标注 —— 这就是头文件审查的主战场。

**审查面**：本技能不只看函数声明的参数 / 返回值。每一处"指针带限定符"的写法都要按本章规则核对：

- 函数声明（参数、返回值）—— 路径 1/2 + 生命周期规则
- **函数指针 typedef / 形参 / 结构体成员 / 返回值** —— "函数指针类型标注"节
- **结构体成员的指针类型**（单/双指针、数组、函数指针）—— "结构体成员标注"节
- 全局 / static 变量 —— "全局变量与 static"节
- 数组（普通 / `OWNED` 两形态 / 函数形参退化）—— "数组" + "OWNED 数组的两种形态"节
- 二级指针的笛卡尔积 —— "二级指针"节

## 标注的两条决策路径

写一个函数签名的时候，按下面两条路径之一定结论：

### 路径 1：从实现语义反推（推荐）

| 实现里这一段在做什么 | 头文件该标 | 编译器会诊断错标吗 |
|---------------------|-----------|-------------------|
| `return SAFE_MEMALLOC(T);` | `T *OWNED` | ✅ |
| `return SAFE_MEMALLOC_ARR(T, n);` | `T *OWNED_ARRAY NULLABLE` | ✅ |
| `UNSAFE { return (T*)malloc(...); }` | **应**该 `T *OWNED`，错标裸指针 | ❌ 静默通过 |
| `UNSAFE { return (T*)calloc(n, sizeof(T)); }` | **应**该 `T *OWNED_ARRAY`，错标 `T *OWNED` 则调用方无法下标 | ❌ 静默通过 |
| `return &BSC_CONST s->v;`（s 是 BORROW 参数） | `const T *BORROW` + 有 BORROW 参数 | ✅ |
| `return &g_static;`（返回全局/静态） | `T *`（裸指针；不能 BORROW） | ✅ |
| `*pp = TO_OWNED(T *, malloc(...));`（出参传新分配） | `T *OWNED *pp` | ❌ 标 `T **pp` 也过 |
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
| 可能为 NULL | 加 NULLABLE，使用前必须检查 |
| 返回入参借用 | `T *BORROW` **且**必须有 BORROW 参数 |
| 返回新分配单对象 | `T *OWNED` |
| 返回新分配数组 | `T *OWNED_ARRAY NULLABLE` |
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
| `int *NULLABLE g = (int*)0;` | ✅ |
| `SAFE void f(){ static int *p; }` | ❌ SAFE 函数内默认禁可变 `static` |
| `SAFE void f(){ UNSAFE static int *p = (int*)0; }` | ✅ **单行 `UNSAFE`** 修饰即可放行（A13/A14/A15） |
| `SAFE void f(){ UNSAFE static int *OWNED NULLABLE q = VOS_NULL_PTR; }` | ✅ OWNED static 也行 |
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
static MyStruct *NULLABLE g_inst = VOS_NULL_PTR;
```

含资源的全局**禁止**用 OWNED struct 包装（即便用了，BSC 也会报错）。

## 数组：普通数组 + `BORROW_ARRAY`

**规则：函数参数只要是"数组用法"（实现里出现 `p[i]` / `p++` / `p+n` / `memcpy(p,…,n)` / `memset(p,…,n)` / `strncpy(p,…,n)` / 任何 `n`-字节 buffer 传递），形参就必须标 `T *BORROW_ARRAY`，不留裸指针。**

`_ArrayElem` 是用 `[]` / `++` / 算术的**门票**。普通 `BORROW` 不支持下标。

| 函数体怎么用 | 形参怎么标 |
|-------------|-----------|
| 只解引用一次 `*p`（单值） | `T *BORROW p` |
| 下标 `p[i]` / `p++` / `p+n` | `T *BORROW_ARRAY p`（+ `size_t n`） |
| `memcpy/strncpy/memset` 这类需要 buffer 的 | `T *BORROW_ARRAY p`（+ `size_t n`） |
| 只读数组 | `const T *BORROW_ARRAY p` |
| 可空数组 | `T *BORROW_ARRAY NULLABLE p` |
| 旧 C 风格 `T arr[N]` / `T arr[]` | 等价 `T *`，编译过，但**必须**改 `*BORROW_ARRAY` |

调用方传入裸数组 `int a[3]; f(a);` 会**隐式**衰退为 `int *BORROW_ARRAY`，无需 cast。所以把形参从裸指针升成 `BORROW_ARRAY` 对 plain-C 调用方**不破坏兼容**。

为什么不留裸数组：
1. 裸数组进函数后，内部 `arr[i]` 必须包 `UNSAFE`——把成本转嫁给函数体，而 `BORROW_ARRAY` 让边界处一次性把承诺写明。
2. 裸数组 = 编译器对"buffer 长度" / "调用方还活着"零信息；`BORROW_ARRAY` 至少把生命周期挂上 BORROW 的 NLL 检查。
3. 跨头文件 review 时，裸数组看不出是单值还是 buffer，签名歧义。

转换方向（实测）：
- `BORROW_ARRAY` → `BORROW`：✅ 隐式降级
- `BORROW` → `BORROW_ARRAY`：❌ 不允许（禁止凭空获得算术能力）

## `OWNED` 数组（D 节实测 + 补测）

BSC 对"数组里塞 OWNED"有一条硬限制：**只允许一种形态，其余全部禁止**。审查头文件时不要混淆。

### 唯一合法：`T *OWNED_ARRAY`（堆数组，头指针 OWNED）

`OWNED_ARRAY` = `_Owned _ArrayElem`：**一个** OWNED 指针指向一段连续的 T；**元素 `T` 本身不是 OWNED**，只是普通 T。`OWNED` 限定挂在数组的"头指针"上，不在元素上。

```c
// 分配
int *OWNED_ARRAY NULLABLE arr = SAFE_MEMALLOC_ARR(int, n);
if (arr == VOS_NULL_PTR) return;       // 必须 narrow，因为下面 SAFE_FREE_ARR 不接 NULLABLE

// 下标 OK（narrow 之后 arr 是 Nonnull）
arr[0] = 1;

// ❌ ++ 不允许（OWNED 数组的"头指针"不可移动）
arr++;   // error

// ✅ 借出元素位置作为迭代器
int *BORROW_ARRAY it = &MUT arr[0];
it++;    // OK

// ❌ 隐式传给 BORROW_ARRAY 形参
extern SAFE void f(int *BORROW_ARRAY p, size_t n);
f(arr, n);                   // error: forbidden in the safe zone

// ✅ 显式借用第一个元素
f(&MUT arr[0], n);          // OK

// 释放
SAFE_FREE_ARR(arr);
```

形参 / 返回值 / 结构体成员都可以是 `T *OWNED_ARRAY`。`SAFE_MEMALLOC_ARR(T, n)` 总是返回 NULLABLE，本地变量必须声明为 `*OWNED_ARRAY NULLABLE` 或先 narrow 才能转。

### 禁止形态：`T *OWNED x[N]` 与"OWNED 嵌套数组"（实测）

**`T *OWNED x[N]`（数组的元素是 OWNED 指针）在任何位置都不能用：**

| 位置 | 结果 | 编译器消息 |
|------|------|-----------|
| 局部 `T *OWNED x[N]` / `T *OWNED NULLABLE x[N]` | ❌ | `type of array cannot be qualified by '_Owned'` |
| 结构体成员 `struct S { T *OWNED x[N]; };` | ❌ | 同上 |
| 全局 `T *OWNED x[N];` | ❌ | 同上 + `type of global variable cannot be qualified by '_Owned'`（双重违规） |
| 函数参数 `void f(T *OWNED x[N])` | ❌ | 同上 |

**"堆数组的元素也是 OWNED"也禁止**：`T *OWNED *OWNED_ARRAY` / `T *OWNED *OWNED_ARRAY NULLABLE` 等任何"`OWNED` 嵌在另一层 `OWNED` / `OWNED_ARRAY` / 数组里"的写法都被拒：

```
error: pointee type of '... *OWNED *OWNED _ArrayElem ...' cannot be _Owned or _Borrow
       pointers or contain _Owned or _Borrow qualified fields
```

> 实测脚本：`assets/run_matrix.py` 中可加 B/C 节复现；本节结论是 2026-06 实测的当前编译器行为。

### 想表达"固定 N 个 OWNED"怎么办？

BSC 的设计是：**OWNED 必须独立持有，不能从聚合容器里"被聚合"地持有**。要表达"固定 N 个 OWNED"，**只能用命名字段拆开**：

```c
// ✅ 合法：N 个命名 OWNED 字段
struct quad_node {
    int data;
    struct quad_node *OWNED NULLABLE c0;
    struct quad_node *OWNED NULLABLE c1;
    struct quad_node *OWNED NULLABLE c2;
    struct quad_node *OWNED NULLABLE c3;
};

SAFE void quad_release(struct quad_node *OWNED node) {
    SAFE_FREE(node->c0);
    SAFE_FREE(node->c1);
    SAFE_FREE(node->c2);
    SAFE_FREE(node->c3);
    SAFE_FREE(node);
}

// ❌ 禁止：哪怕全是 _Nullable + 全 NULL 初始化也不允许
struct quad_node_BAD {
    struct quad_node_BAD *OWNED NULLABLE children[4];   /* 编译器拒 */
};
```

下标访问的便利只能放弃。可接受时改用"长度可变 + 元素是普通 T 或裸指针"的形态 A，把所有权追踪外移：

```c
// ✅ 替代：把元素降为裸指针，所有权由外层 struct 的析构函数集中管理
struct ptr_table {
    int   count;
    Node *items_raw[8];        /* 裸指针数组 OK */
};
// 注释里写清楚 items_raw 的所有权约定，本 struct 的 release 负责逐个 SAFE_FREE
```

### 速查

|  | `T *OWNED_ARRAY` | `T *OWNED x[N]` |
|---|---|---|
| 编译 | ✅ | ❌ 任何位置 |
| 哪个是 OWNED | 头指针 | （不存在） |
| 元素类型 | `T`（普通） | — |
| `[i]` 下标 | ✅ | — |
| 分配 | `SAFE_MEMALLOC_ARR(T, n)` | — |
| 释放 | `SAFE_FREE_ARR(arr)` | — |
| 作函数形参 | ✅ | — |
| 作 struct 成员 | ✅ | — |
| 作全局 | ❌（OWNED 头指针禁全局） | — |

## 二级指针（C 节实测 + 2026-06 补测）

> 读这张表的钥匙：**外层限定决定"`pp` 这个槽的归属"，内层限定决定"`*pp` 这个槽的归属"**。两个槽各自能不能被申请 / 释放 / 借用 / 改写，**还要看是不是配上了 `SAFE_SWAP_PTR`**——SAFE 区里 `*BORROW` 直接 move-out 内层 OWNED 是被禁的，但 `SAFE_SWAP_PTR` 这个 UNSAFE-encapsulated swap 给"原地释放/替换"留了一条合法通道。下表是 **实测** 行为。

| 签名 | 编译 | callee 可做（SAFE 区内） | callee **不可**做 | caller 视角 |
|------|------|------------------------|-------------------|-----------|
| `T *BORROW *pp` | ✅ | 读 `*pp` 拿到借用 | 改 `*pp` 写新借用、释放任何 | 仅读入；持有 `*BORROW` 变量 |
| `T **BORROW pp` | ✅ | `*pp = new_raw;` 改写裸槽 | 释放（无所有权追踪） | 提供 `pp` 和 `*pp`（裸） |
| `T *OWNED *BORROW pp` | ✅ | `*pp = NEW;`（看似可，**会静默泄漏旧 OWNED**）；用 `SAFE_SWAP_PTR(pp, &MUT tmp)` 可原地释放/替换 | 直写 `SAFE_FREE(*pp)` ❌ `_Borrow type does not allow move ownership`；`tmp = *pp` 等直接 move-out ❌ 同 | caller 始终持有 OWNED；调用后仍需自己 `SAFE_FREE` |
| `T *OWNED NULLABLE *BORROW pp` | ✅ | 同上 + 推荐：`SAFE_SWAP_PTR(pp, &MUT null_tmp); SAFE_FREE(null_tmp);` 完成 release-through-borrow，调用方可通过 `*pp == VOS_NULL_PTR` 检测已释放 | 同上 | 同上 |
| `T *OWNED *pp`（外层裸） | ✅（仅签名编译） | SAFE 区不能 `*pp`、不能 `&` raw 指针 —— 双侧都**必须** UNSAFE：`UNSAFE { *pp = TO_OWNED(T *, malloc(...)); }` | 同上 | caller 也只能 UNSAFE 调：在 SAFE 区被传 `&c` 报 `'&' operator is forbidden in the safe zone` |
| `T **OWNED pp`（函数体须消费 pp） | ✅ | 释放两层（外层 + 内层） | 不释放就 leak | caller 转交两层裸所有权 |
| `T *BORROW *OWNED pp`（函数体须消费 pp） | ✅ 罕见 | 释放外层；内层借用按 BORROW 生命周期 | — | caller 转交 `pp` 容器所有权 |
| `T **pp` | ✅ | UNSAFE + 注释 | 文档约定 | 文档约定 |
| `T *BORROW *BORROW pp` | ❌ | `cannot be qualified by '_Borrow'` | — | — |
| `T *OWNED *OWNED pp` | ❌ 实际不可用 | 消费 `*pp` 后 `pp` 成 partial move | — | — |

**口诀：**
- 想"调用方持有 OWNED 槽，函数初次填充 / 原地释放 / 替换" → `T *OWNED NULLABLE *BORROW pp` + 用 `SAFE_SWAP_PTR` 做实际改动
- 想"函数消费旧的、产新的，原子替换" → 一级签名：`T *OWNED replace(T *OWNED old)` + 调用方 `c = replace(c);`（不需要二级指针）
- 想出参写新分配（C 风格） → `T *OWNED *pp` + 双侧 UNSAFE（不推荐）
- 让函数改"裸值"语义 → `T **BORROW pp`
- 整体转交（两层都给）→ `T **OWNED pp`

### `T *OWNED NULLABLE *BORROW pp` 的实际能力（实测）

| 函数体写法 | 编译 | 备注 |
|---|---|---|
| `*pp = SAFE_MEMALLOC(T);`（fill into NULL slot） | ✅ | 仅当 *pp 实际为 NULL 时无泄漏；**编译器不验证 caller 传 NULL** |
| `SAFE_FREE(*pp); *pp = VOS_NULL_PTR;`（直接释放） | ❌ `_Borrow type does not allow move ownership` | 直接 move-out 借用槽不允许 |
| `T *OWNED tmp = *pp; *pp = new; SAFE_FREE(tmp);`（手写 swap-via-move） | ❌ 同上 | 任何裸 move-out 都被拒 |
| **`SAFE_SWAP_PTR(pp, &MUT null_tmp); SAFE_FREE(null_tmp);`**（swap-with-NULL 释放）⭐ | ✅ | 用宏内部的 UNSAFE 块绕过 move-from-borrow 规则 |
| `SAFE_SWAP_PTR(pp, &MUT new_tmp); SAFE_FREE(new_tmp);`（swap-with-NEW 替换） | ✅ | 旧 OWNED 出来到 new_tmp，新 OWNED 进 *pp |

**结论**：这个签名**可以**实现 fill / release / replace 三种语义，关键是**用 `SAFE_SWAP_PTR` 而非直写**。

```c
/* ✅ fill-once 出参 */
SAFE void create_cache(Cache *OWNED NULLABLE *BORROW slot) {
    /* 约定：调用方必须在 *slot == VOS_NULL_PTR 时调用 */
    *slot = SAFE_MEMALLOC(Cache);
}

/* ✅ 释放 borrow-到的 OWNED 槽：swap-with-NULL */
SAFE void release_cache(Cache *OWNED NULLABLE *BORROW slot) {
    Cache *OWNED NULLABLE null_tmp = VOS_NULL_PTR;
    SAFE_SWAP_PTR(slot, &MUT null_tmp);    /* *slot 现在为 NULL */
    SAFE_FREE(null_tmp);                    /* 旧 OWNED 从 null_tmp 释放 */
}

/* ✅ 替换：把新 OWNED swap 进去，旧的出来后释放 */
SAFE void replace_cache(Cache *OWNED NULLABLE *BORROW slot,
                        Cache *OWNED NULLABLE new_one) {
    SAFE_SWAP_PTR(slot, &MUT new_one);     /* new_one 进 *slot，旧的进 new_one */
    SAFE_FREE(new_one);
}

SAFE void caller(void) {
    Cache *OWNED NULLABLE c = VOS_NULL_PTR;
    create_cache(&MUT c);     /* c 装入新 OWNED */
    release_cache(&MUT c);    /* c 释放并回 NULL */
    if (c == VOS_NULL_PTR) { /* 状态可检测 */ }
    SAFE_FREE(c);             /* NULL-safe */
}
```

### `SAFE_SWAP_PTR` 为什么让上面的事变可能

`SAFE_SWAP_PTR(l, r)` 内部用 `_Unsafe` 块完成 move：

```c
SAFE void bsc_swap_ptr<T>(T *OWNED NULLABLE *BORROW NONNULL left,
                          T *OWNED NULLABLE *BORROW NONNULL right) {
    UNSAFE {
        T *OWNED NULLABLE tmp = *left;
        *left = *right;
        *right = tmp;
    }
}
```

- 对外暴露：SAFE 函数，调用现场不需要 `UNSAFE` 包。
- 对内：`_Unsafe` 块里 `tmp = *left;` 是 move-from-borrow，按硬规则违法，但 UNSAFE 给它放行。
- 所有权零变化：left 的 OWNED 进入 right，right 的 OWNED 进入 left，无消失无复制。

**关键作用：跨函数携带"已释放"状态**。BSC 的 moved-state 分析是**单函数内**的——caller 不知道 callee 内部把变量 move 了。要让调用链上游知道某个 OWNED 槽已释放，**只能靠运行时 NULL 值**（C 的 `*pp = NULL` 语义在 BSC 里依然有意义）。`SAFE_SWAP_PTR(pp, &MUT NULL_tmp)` 就是把 NULL 合法写入 `*pp` 的方式。

### caller 视角的硬规则（不会因为函数体做什么而变）

无论函数体内对 `*pp` 做什么（swap、写 NEW、不动），**`T *OWNED [NULLABLE] *BORROW pp`**：

- **不接管 caller 对 OWNED 的归属**。Caller 进入函数前持有 OWNED 变量本身，返回后仍持有它。
- Caller **仍需**自行 `SAFE_FREE(c)`（NULL-safe），否则 BSC 在作用域结束时报 `memory leak of value: 'c'`（实测）。
- 区别只在 *运行时 c 的当前值*：函数若做了 release-via-swap，c 此时是 NULL，`SAFE_FREE(c)` 是 no-op；否则 c 持有有效 OWNED，`SAFE_FREE(c)` 真正释放。
- 因此这个签名对 caller 的契约是"借出槽位"——既可以填、可以换、可以清空，但 caller 始终是"OWNED 变量的最终守门人"。

## 函数指针类型标注

函数指针 typedef 漏 SAFE 比漏函数 SAFE 更隐蔽 —— 没有 typedef 名时，编译器报"调用了 unsafe 函数"指不到源头。每个出现函数指针类型的位置（typedef / 形参 / 返回值 / 结构体成员 / 数组）都按下面三件事各自标对。

### 三件事

| 标注位 | 规则 |
|--------|------|
| 整体 `SAFE`/`UNSAFE` | 必须显式 `SAFE`，否则被调点报"调用了 unsafe 函数" |
| 参数限定符 | `BORROW` / `OWNED` / `_ArrayElem` / `NULLABLE` / `const`，规则同普通函数（见路径 1/2） |
| 返回值限定符 | 同函数返回值，含生命周期规则（`BORROW` 返回需有 `BORROW` 参数） |

```c
/* typedef */
typedef SAFE int (*hash_fn)(const void *BORROW key, size_t len);
typedef SAFE void (*free_fn)(void *OWNED p);                /* 释放回调 */
typedef SAFE Node *OWNED NULLABLE (*alloc_fn)(size_t);      /* 分配回调 */

/* 函数指针作形参（函数指针本身没有所有权概念，不加 OWNED/BORROW） */
SAFE void htbl_set_hash(struct htbl *BORROW t, hash_fn h);

/* 函数指针作返回值 */
SAFE hash_fn htbl_get_hash(const struct htbl *BORROW t);

/* 函数指针作 struct 成员 —— vtable 模式 */
struct allocator_vtbl {
    SAFE void *OWNED NULLABLE (*alloc)(size_t);
    SAFE void                 (*release)(void *OWNED p);
    SAFE size_t               (*size_of)(const void *BORROW p);
};

/* 函数指针数组（dispatch 表）—— 必须先 typedef，不能行内挂 SAFE */
typedef SAFE int (*handler_fn)(struct request *BORROW req);
static handler_fn const handlers[] = {
    [HTTP_GET]  = handle_get,
    [HTTP_POST] = handle_post,
    /* ... */
};
```

### 常见错标（实测）

| 写法 | 结果 | 备注 |
|------|------|------|
| `typedef int (*cb)(int *BORROW);`（漏 SAFE） | typedef **本身编译过**；**调用点**报 `_Unsafe function call is forbidden in the safe zone` | 错误延迟到调用点，错误信息难追溯到 typedef，所以漏 SAFE 是隐蔽 bug |
| 行内函数指针形参 `void f(int (*cb)(...))` | 同上，调用点失败 | 一律 typedef + SAFE，禁行内 |
| `struct V { void (*release)(void *OWNED); };`（漏 SAFE） | struct 声明编译过；**vtable 调用点**失败 | 同上 |
| `static SAFE int (*const arr[])(int)` 行内挂 SAFE | ❌ `'_Safe' can only appear before on function or statement or parenthesized expression` | 函数指针数组必须先 typedef 再用，不能行内 |
| `SAFE void cb(void *p);` 当 `typedef SAFE void (*cb)(void *OWNED);` 用 | ❌ `err_funcPtr_incompatible` | 函数指针的 OWNED/BORROW 类别必须**精确一致**，无隐式提升 |
| 异构 fn-ptr cast（`A *BORROW` 参数 cast 成 `B *BORROW` 参数） | ❌ SAFE 区被拒 | 用 trampoline pattern（[bsc-design] §5）|
| 函数指针成员漏 `_Nullable`，结构体局部不初始化 | ❌ `err_nonnull_init_by_default` | SAFE 函数指针默认 nonnull |

### 设计选择

- 同一接口只有一种实现 → 不用函数指针，直接 `SAFE` 函数顶
- 接口有多种运行时分发的实现 → 函数指针；多函数指针 + 公共上下文 → 包成 vtable struct
- 函数指针 typedef 名以 `_fn` / `_cb` 结尾，便于审查时一眼识别
- 函数指针不需要 OWNED/BORROW 限定符（函数本身没有所有权语义）；只有它的参数/返回值有限定符

## 结构体成员标注

> 关键不对称（E 节实测）：struct **可以**含 OWNED 成员被 BORROW/OWNED 参数包装；但 struct **不能**含 BORROW 成员被 BORROW 参数包装（间接 borrow 触发"不能嵌套 borrow"）。

| 场景 | 规则 |
|------|------|
| 含 OWNED 成员的 struct 作 `*BORROW` / `*OWNED` 参数 | ✅ |
| 含 OWNED 成员的 struct 作**全局** | ❌（A5）含 OWNED 类型 |
| 含 BORROW 成员的 struct 作**任何** `*BORROW` 用途 | ❌（E15）含 BORROW 类型 |
| 含 BORROW 成员的 struct 作**全局** | ❌（A7） |
| 含**裸**指针成员的 struct | ✅ 任意位置可用 |

**本次迁移结论**：结构体成员**不**使用 BORROW；OWNED 仅用于非全局且非嵌套场景；其余统一用裸指针 + 文档说明所有权。

释放含 `OWNED` 成员的结构体：

```c
SAFE void free_struct(struct WithPtr *OWNED s) {
    SAFE_FREE(s->name);
    SAFE_FREE(s);
}
```

## NULLABLE 与 `OWNED` 的初始化

| 写法 | 结果 |
|------|------|
| `int *OWNED p = VOS_NULL_PTR;` | ❌ `nonnull pointer cannot be assigned by nullable pointer` |
| `int *OWNED NULLABLE p = VOS_NULL_PTR;` | ✅ |
| `int *OWNED p = SAFE_MEMALLOC(int);` | ❌ `nonnull pointer cannot be assigned by nullable pointer` —— `SAFE_MEMALLOC` 返回 NULLABLE，可能 OOM |
| `int *OWNED NULLABLE p = SAFE_MEMALLOC(int);` | ✅（推荐写法，使用前 narrow 到非空） |
| `int *OWNED_ARRAY NULLABLE arr = SAFE_MEMALLOC_ARR(int, n);` | ✅ 数组分配同样返回 NULLABLE |
| `SAFE_FREE(p);` 其中 `p` 是 NULLABLE | ✅ `SAFE_FREE` 参数标 NULLABLE，可空 |
| `SAFE_FREE_ARR(arr);` 其中 `arr` 是 NULLABLE | ❌ `cannot pass nullable pointer argument` —— `SAFE_FREE_ARR` 参数标 `_Null_unspecified`（BSC 编译器对 `__move_array_to_raw + _Nullable + (void*) cast` 组合有 bug），必须先 `if (arr != VOS_NULL_PTR) { SAFE_FREE_ARR(arr); }` narrow |

> **关键**：项目所有 `SAFE_MEMALLOC` / `SAFE_CALLOC` / `SAFE_MEMALLOC_ARR` / `SAFE_CALLOC_ARR` 都返回 NULLABLE —— `common/bsc_compat.h` 里 `bsc_malloc<T>` 系列在 OOM 时返回 `VOS_NULL_PTR`。本地变量类型必须配 NULLABLE，或 narrow 后转给 `*OWNED` 形参。这跟 `bishengc_safety.hbs` 的 `safe_malloc<T>(val)`（OOM 内部 panic、返回 non-null）**不同**，迁移时容易混淆。
>
> **释放端不对称**：`SAFE_FREE(NULLABLE p)` 可空直接调；`SAFE_FREE_ARR(NULLABLE arr)` 不可，要先 `if`-narrow。原因写在 `common/bsc_compat.h` `bsc_free_array` 注释里——BSC 编译器对 OWNED 数组 + `_Nullable` + void* cast 组合有 bug，绕过法是参数用 `_Null_unspecified` + 调用方 narrow。

## `union` 不能含 OWNED / BORROW

```c
union U { int *OWNED p; int *q; };   // ❌
union U { int *BORROW p; int *q; };  // ❌
union U { int *p; int *q; };         // ✅ 裸指针 OK
```

## SAFE 区里把"裸指针"转给 `*BORROW` 参数（实测 G 节）

**典型场景**：内联函数 `SAFE static inline f(buffer *BORROW b, ...)` 把上游 `SAFE const buffer *get_static(void)` 返回的裸指针，转发给另一个 `SAFE void g(const buffer *BORROW x)`。

编译器对**裸 → BORROW** 的转换在 SAFE 区**全面拒绝**，包括：

| 写法 | 结果 |
|------|------|
| `g(get_static())` | ❌ |
| `g((const buffer *)get_static())` | ❌ |
| `g((const buffer *BORROW)get_static())`（无 `UNSAFE`） | ❌ |
| `g(UNSAFE((const buffer *)get_static()))`（cast 仅到裸） | ❌ |
| `g(&BSC_CONST *get_static())` | ❌ `'*' operator is forbidden in the safe zone` |
| **`g(UNSAFE((const buffer *BORROW)get_static()))`** ⭐ | ✅ |
| `UNSAFE { g((const buffer *BORROW)get_static()); }` | ✅ |
| `UNSAFE { const buffer *BORROW b = (const buffer *)get_static(); g(b); }` | ❌（cast 必须到 BORROW） |
| `UNSAFE { const buffer *BORROW b = (const buffer *BORROW)get_static(); g(b); }` | ✅ |

**结论**：`UNSAFE(...)` 表达式形式必须**同时**满足两个条件：
1. cast 显式落到 `T *BORROW`（不能停在 `T *`）
2. 整个 cast 表达式被 `UNSAFE()` 包住（或处在 `UNSAFE { }` 块里）

项目宏 `GET_BORROW_FROM_PTR(T, p)` 已修正为 `UNSAFE((T BORROW)(p))`（`T` 是完整指针类型如 `const buffer *`），安全包装上面"⭐"那一行。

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

## 实操：批量处理头文件（P1/P2）

> 这是 `bsc-migrate-workflow` / `bsc-clean-warnings` 在 P1/P2 阶段调用的判断规则。给头文件批量加标注、按调用方数量排序、给 libc 加二次安全声明，都在本节执行。

### 头文件该怎么标（P2 [A]）

按函数语义决定参数/返回值的标注：

| 函数行为 | 参数标注 | 返回值标注 |
|---|---|---|
| 读 / 读改（不取所有权） | `T *BORROW` | 若返回内部数据：`T *BORROW`；若新分配：`T *OWNED` |
| 释放 / 销毁 / 转入容器 | `T *OWNED` | 一般 void |
| 输出参数（callee 写指针给 caller） | `T *OWNED *BORROW out` | — |
| 数组形参 / 字符串形参 | `T *BORROW _ArrayElem` 或 `BORROW_ARRAY` | — |
| `const T *` 入参（读不改） | `const T *BORROW` | — |
| 整 `T` 值入参（callee 拥有局部拷贝） | `T t`（无需限定） | — |

每个函数都要加 `SAFE`（包括 `static inline`）。**头文件用 BSC 宏前要 `#include "bsc_compat.h"`**——否则 .c 调用方报 "use of undeclared identifier SAFE/BORROW"。

实测样例（lighttpd `src/chunk.h`）：

```c
/* 新分配 buffer，所有权转给调用方 */
SAFE buffer *OWNED chunk_buffer_acquire(void);
/* 释放 buffer，OWNED 消费 */
SAFE void chunk_buffer_release(buffer *OWNED b);
/* 借用读 + 修改，不释放 */
SAFE size_t chunk_buffer_prepare_append(buffer *BORROW b, size_t sz);
/* 借用读写两个 chunkqueue，不消费 */
SAFE void chunkqueue_steal(chunkqueue *BORROW restrict dest,
                           chunkqueue *BORROW restrict src,
                           off_t len);
```

### 实现端同步签名（P2 [B]）

.c 的函数**定义**必须和 .h 的声明完全一致，否则编译器报 "conflicting types"。加完头之后 .c 是阻断状态——必须连带改完。常见做法：sed/正则把 `void func(T * const p, ...)` 替成 `SAFE void func(T *BORROW const p, ...)`。

### 外部接口的二次 _Safe 声明（P1）

项目用到的 libc / 系统调用 / 不可改的第三方库函数，**不要在调用现场 UNSAFE，而是在 `bsc_compat.h` 加一行二次 _Safe 声明**：

```c
#ifdef __bishengc
_Safe int memcmp(const void *_Borrow _Nonnull s1,
                 const void *_Borrow _Nonnull s2, size_t n);
_Safe ssize_t pread(int fd, void *_Borrow _Nonnull buf, size_t cnt, off_t off);
/* 项目内私有函数若不便改头文件，也可在这里二次声明 */
#endif
```

二次声明只需描述 _Safe 视角下的合理签名；编译器/链接器看到的仍是 libc 原始符号。`_Nonnull` 是因为 libc 一般 UB 接 NULL。

### 头文件优先级排序命令

P2 一次做不完所有头文件。**按调用方数量排序**，调用多的头先做杠杆最大：

```bash
for h in src/*.h; do
  callers=$(grep -lE "[\"<]$(basename $h)[\">]" src/*.c 2>/dev/null | wc -l)
  errs=$(grep -c "$h" build.log 2>/dev/null)
  printf "%4d callers | %5d errs | %s\n" "$callers" "$errs" "$h"
done | sort -rn | head -10
```

每修一个头 + 同步 .c → **全量重编 + parse-warnings 看错误数走向**。预期：本头自身错误 → 0，但同时 .c 实现端可能暴露 100+ 新错误（之前被头错误覆盖）。这是好兆头，说明 root cause 在动。

## 实测依据

完整测试矩阵（78 case）：
- [`assets/run_matrix.py`](assets/run_matrix.py) — 驱动脚本，可直接运行
- [`assets/matrix-results.md`](assets/matrix-results.md) — 原始结果
- [`assets/constraints-test-report.md`](assets/constraints-test-report.md) — 按 A/B/C/D/E/F 六节整理的实测报告，含全部"实现 → 标注"决策依据
