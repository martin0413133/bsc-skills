---
name: bsc-clean-warnings
description: "BiSheng C 编译告警清理。Use when users ask to fix BSC compiler warnings, clean up borrow/ownership warnings, reduce build warnings, or fix compilation errors in BiSheng C projects."
---

# BiSheng C 告警清理

> **示例代码用大写宏**（`SAFE`/`OWNED`/`BORROW`/`SAFE_MEMALLOC`/`VOS_NULL_PTR` 等），来自 `common/bsc_compat.h`。如果项目自己的 `bsc_compat.h` **只定义 BSC 原语**（`_Safe`/`_Owned`/`_Borrow`，lighttpd 风格），脚本 `add-safe.py --refresh-headers` 会自动补上大写宏的双编译 shim，并给动过的 .c 加上 `#include "bsc_compat.h"`。否则手工替换示例中的大写宏成对应原语。

## 效率最高的清理顺序

错误数下降是 **杠杆**驱动的，不是均匀的。一次 `__attribute__` 行的修改可以消掉数百个下游错；一次单点 UNSAFE 只能消一个。**按杠杆从高到低做**：

```
P0  add-safe.py --refresh-headers --apply           ← 杠杆 ★★★★★
    保证 SAFE/OWNED/BORROW/GET_BORROW_FROM_PTR 宏全可用
    （否则 build.log 全是 unknown type name 'SAFE'，没法读）
            ↓
P1  bsc_compat.h 加二次 _Safe 声明                  ← 杠杆 ★★★★★
    项目用到的 libc 函数（memcpy/memcmp/strncmp/pread/...）一次写完
    一行声明消 50+ 调用现场的 UNSAFE
            ↓
P2  按"调用方数量"排序的头文件，依次过 [A]+[B]      ← 杠杆 ★★★★
    [A] 头里给每个函数加 SAFE + 参数 BORROW/OWNED
    [B] 同步 .c 实现的签名（不然 "conflicting types"）
    >>> 调用方多的头文件优先：grep -l "<header>" src/*.c | wc -l <<<
    实测 lighttpd：http_kv.h 2 个函数 → -208 errors
            ↓
P3  按"struct 字段误标"批量修                       ← 杠杆 ★★★★
    OWNED/BORROW 字段语义是数组的，加 _ArrayElem
    例：buffer.ptr 改 char *OWNED_ARRAY → 所有 b->ptr[i] / b->ptr+n 一起通
    要做：grep -nE "char \*_Owned\b|char \*_Borrow\b" *.h 找漏标
            ↓
P4  collect-files.py 排前 5 大错误文件，串行修      ← 杠杆 ★★★
    错误数 ≥30 的单文件先过，剩下交给 P5 并行
            ↓
P5  剩余文件并行：sub-agent 一文件一 agent          ← 杠杆 ★★
    主 agent 不参与编辑，只编译验证
            ↓
P6  单点 UNSAFE 修（最后手段）                       ← 杠杆 ★
    每写一个 UNSAFE 都登记 TODO：根因是什么？能不能 P1-P3 解决？
```

**两条死线**，做错了后面全乱：

- **每完成一个 P 阶段，全量重编译 + parse-warnings.py，看错误数与分类有没有按预期变**。没变就停下找问题——多半是改错方向了。
- **不要混用 P 阶段**。比如不要在 P2 里顺手做 P6——你修一个单点 UNSAFE 时，可能 P3 的字段类型改一下就让整文件几十处一起消失。

### 杠杆估算（lighttpd 实测）

| 阶段 | 单位操作 | 消错数 | 杠杆比 |
|---|---|---|---|
| P1 | 给 strncmp 加二次 _Safe 声明 | 50+ 调用现场 | 1:50 |
| P2 | http_kv.h 加 SAFE+BORROW（2 函数） | 208 type-mismatch | 1:104 |
| P3 | buffer.ptr 改 `*OWNED_ARRAY`（1 字段） | 估 100+（涉及 b->ptr[i], +offset 等） | 1:100 |
| P6 | 单点 UNSAFE expression | 1 | 1:1 |

倒过来做（先 P6 后 P2）会把时间浪费在反复返工上：每修一个 P6 单点，做完 P2 后那个文件可能整段重写。

## 工作流（脚本侧）

1. 运行编译（项目自己的 `<BUILD_CMD>`，来自 `.bsc-project.md`），捕获到 `build.log`
2. `python3 skills/bsc-clean-warnings/scripts/parse-warnings.py build.log` 分类
3. `python3 skills/bsc-migrate-workflow/scripts/collect-files.py build.log` 看哪个文件错最多
4. **读对应的 bsc-* skill 了解规则**（每类下方都标了）
5. 按上面 P0–P6 顺序修，每过一个 P 全量重编译 + 分类

> 没跑过 [add-safe.py](../bsc-migrate-workflow/scripts/README.md#add-safepy)？BSC 函数体没 `SAFE` 时默认 UNSAFE，所有检查都跳，告警数被严重低估。`--refresh-headers` 同时补 SAFE/OWNED/BORROW/`GET_BORROW_FROM_PTR` 宏定义到 bsc_compat.h，给每个 .c 自动加 `#include "bsc_compat.h"`。

## 分类总览

| 类别 | 对应 Skill | 触发场景 |
|---|---|---|
| `type-mismatch` | [bsc-type-cast] / [bsc-migrate-check] | 裸 ↔ OWNED/BORROW cast、函数指针类型 |
| `ownership` | [bsc-borrowing] / [bsc-design] | use-after-move、leak、temporary 临时变量 |
| `borrow` | [bsc-borrowing] | 借用冲突、生命周期 |
| `nullable` | [bsc-nullability] | nullable ↔ nonnull |
| `init` | [bsc-initialization] | ensure_init / 返回未初始化 |
| `safe-zone` | [bsc-safe-zone] | 安全区禁止操作 |
| `string-literal` | [bsc-common-mistakes] | 字符串字面量类型不匹配 |
| `nullability-cast` | [bsc-common-mistakes] | nullable 字面量 cast |
| `other` | [bsc-common-mistakes] | 杂项 |

[bsc-type-cast]: ../bsc-type-cast/SKILL.md
[bsc-migrate-check]: ../bsc-migrate-check/SKILL.md
[bsc-borrowing]: ../bsc-borrowing/SKILL.md
[bsc-design]: ../bsc-design/SKILL.md
[bsc-nullability]: ../bsc-nullability/SKILL.md
[bsc-initialization]: ../bsc-initialization/SKILL.md
[bsc-safe-zone]: ../bsc-safe-zone/SKILL.md
[bsc-common-mistakes]: ../bsc-common-mistakes/SKILL.md

## 诊断 ID 详表

> **诊断 ID 列说明**：`err_*` 是 BiSheng C 编译器源码 (`DiagnosticBSCSemaKinds.td`) 里的内部 token，**不会出现在 build.log**。看 build.log 时按"错误消息"列里的关键字 grep 或用 `parse-warnings.py` 自动分类。
>
> **消息文本与编译器输出的差异**：编译器输出用 BSC 小写原语（`_Owned`/`_Borrow`/`_Safe`）和反引号包变量名（`` `var` ``）。下表为可读性用了大写宏/单引号，grep 时按小写原语和子字符串去搜。
>
> **迁移阶段决定看到哪些消息**：preflight（刚加 SAFE）阶段的大头是 type-mismatch + safe-zone（裸 ↔ `_Borrow`/`_Owned` 的 cast 被拒）；下面表里的 borrow-conflict 类（`cannot borrow ... because ...`、`does not live long enough`）要等 cast 都打通、编译器能跑借用检查后才浮现。lighttpd 实测：1432 errors 阶段，`safe-zone:1177 + type-mismatch:229 + ownership:8`，borrow-conflict 类**为 0**。

### type-mismatch

| 诊断 ID | 错误消息关键字 | 修法入口 |
|---|---|---|
| `err_incompatible_pointer_cast` | `incompatible conversion from pointer type` | [bsc-type-cast] |
| `err_incompatible_const_cast` | `incompatible conversion from const type` | 加 `const` 或剥 `const` |
| `err_incompatible_owned_cast` | `incompatible conversion from non _Owned type to _Owned type` | `TO_OWNED(T, p)` |
| `err_owned_raw_cast_disallowed` | `cannot cast between _Owned and raw pointer` | `TO_OWNED` / `FROM_OWNED` |
| `err_owned_array_raw_cast_disallowed` | `cannot cast between _Owned _ArrayElem and raw pointer` | `TO_OWNED_ARR` / `FROM_OWNED_ARR` |
| `err_owned_qualcheck_incompatible` | `incompatible _Owned types, cannot cast` | 调签名 / 包 reinterpret 宏 |
| `err_borrow_qualcheck_incompatible` | `incompatible _Borrow types, cannot cast` | `BORROW_CAST(T, b)`（输入已是 BORROW，保留借用链）；裸指针入口才用 `GET_BORROW_FROM_PTR(T, p)` |
| `err_owned_funcPtr_incompatible` / `err_funcPtr_incompatible` | `incompatible BORROW function pointer types` | 头文件函数指针 typedef 加 `SAFE` |
| `err_nested_owned_borrow_type_check` / `err_owned_qualifier_non_pointer` | `type cannot be qualified by` | 删非指针上的 OWNED / 嵌套限定 |
| `err_typecheck_invalid_owned_binOp` | `invalid operands to binary expression` | OWNED 不支持二元运算，先 borrow 再算 |
| `err_typecheck_invalid_owned_arrsub` | `_Owned pointer type do not support ArraySubscript` | 转 BORROW 再下标 |
| `err_typecheck_invalid_borrow_not_pointer` | `BORROW type requires a pointer or reference` | BORROW 只能修饰指针 |
| `err_borrow_qualcheck_compare` | `incompatible BORROW types, cannot be compared` | 统一两侧 BORROW 类型 |

### ownership

| 诊断 ID | 错误消息关键字 | 修法 |
|---|---|---|
| `err_ownership_use_moved` / `_use_partially_moved` / `_use_all_moved` | `use of moved value: '%0'` | 调用顺序；不要重复消耗 |
| `err_ownership_use_uninit` / `_use_possibly_uninit` | `use of (possibly) uninitialized value` | 声明时初始化 |
| `err_ownership_assign_*` | `assign to _Owned/moved/partially moved value` | 先 `SAFE_FREE` 旧值再赋新 |
| `err_owned_temporary_memLeak` | `memory leak because temporary variable is _Owned` | 把临时值存到本地变量，再消耗 |
| `err_ownership_memory_leak` / `_memory_leak_field` | `memory leak of value` | 路径上补 `SAFE_FREE` |

### borrow

| 诊断 ID | 错误消息关键字 | 修法 |
|---|---|---|
| `err_borrow_assign_when_borrowed` | `cannot assign to '%0' because it is borrowed` | 缩借用作用域 |
| `err_borrow_move_when_borrowed` | `cannot move out of '%0' because it is borrowed` | 同上 |
| `err_borrow_use_when_mut_borrowed` | `cannot use '%0' because it was mutably borrowed` | 同上 |
| `err_borrow_mut_borrow_more_than_once` | `cannot borrow '%0' as mutable more than once at a time` | 串行化 |
| `err_borrow_not_live_long` | `'%0' does not live long enough` | 把被借者生命周期拉长 |
| `err_borrow_immut_borrow_when_mut_borrowed` / `_mut_borrow_when_immut_borrowed` | `cannot borrow '%0' as ... because it is also borrowed as ...` | 拆作用域 / 改顺序 |
| `err_typecheck_borrow_func` | `no _Borrow qualified type found in the function parameters` | 返回 BORROW，必须有 BORROW 入参 |
| `err_typecheck_borrow_subscript` | `subscript of _Borrow pointer is not allowed` | 转 BORROW_ARRAY 或先 deref |
| `err_owned_and_borrow_conflict` | `cannot combine 'OWNED' and 'BORROW' qualifiers` | 二选一 |
| `err_borrow_on_borrow` | `BORROW qualified type is not allowed` | 不能借用借用 |
| `err_mut_expr_unmodifiable` | `the expression after '&MUT' must be modifiable` | 加 MUT 的被借对象本身要可变 |
| `err_safe_mut` | `global or static variables are not allowed to be mutably borrowed within the safe zone` | 改设计；详见 [bsc-design] 全局变量节 |

### safe-zone

| 诊断 ID | 错误消息关键字 | 修法 |
|---|---|---|
| `err_unsafe_cast` / `err_unsafe_implicit_cast` | `(implicit) conversion from type ... to ... is forbidden in the safe zone` | 包命名宏 / `UNSAFE` 表达式 |
| `err_safe_zone_ptr_arithmetic` | `use of '++'/'--' on raw pointer not supported in safe zone` | 拆成两行；见下方 §`x[len++]` |
| `err_safe_function` | `is forbidden in the _Safe function` | 视具体诊断，多半要 libc 二次声明 |
| `err_safe_global_var` | `defining mutable global variables is not allowed within the safe zone` | 全局改 const 或 once-init |
| `err_safe_string_init_too_long` | `too-long initializer-string for char array is forbidden in safe zone` | 改用 `const char *` 指针 |

### nullable

| 诊断 ID | 错误消息关键字 | 修法 |
|---|---|---|
| `err_nullable_pointer_dereference` / `err_nullable_pointer_access_member` | `nullable pointer cannot be dereferenced` / `cannot access member` | `if (p != VOS_NULL_PTR)` narrow |
| `err_pass_nullable_argument` / `err_return_nullable` / `err_nullable_cast_nonnull` | `cannot pass/return/cast nullable pointer ...` | narrow 后传；或签名改 `NULLABLE` |
| `err_nonnull_assigned_by_nullable` | `nonnull pointer cannot be assigned by nullable pointer` | 接收方先标 `NULLABLE`，narrow 后再赋 nonnull |
| `err_nonnull_init_by_default` | `type contains nonnull pointer must be properly initialized` | 显式初始化所有 nonnull 字段 |

### init

| 诊断 ID | 错误消息关键字 | 修法 |
|---|---|---|
| `err_ensure_init_not_init` / `_maybe_not_init` | `not initialized at return in ensure_init function` | 所有路径都赋值 `*p` |
| `err_ensure_init_ptr_aliased` | `ensure_init parameter cannot be reassigned or aliased` | 不要 `p = ...` 或 `T *q = p;` |
| `err_ensure_init_deref_read_uninit` | `use of uninitialized '*%0' in ensure_init function` | 先写后读 |
| `err_return_uninit` / `err_return_possibly_uninit` | `return value of '%0' is (possibly) not initialized` | 加初始值 / 调用 ensure_init 函数 |
| `err_assume_init_bad_arg` | `__assume_initialized requires '&' expression` | 形如 `__assume_initialized(&x)` |

### string-literal / nullability-cast / other

详见 [bsc-common-mistakes]。常见：

- `cannot take mutable borrow of string literal` → 改 `const char *BORROW`，不要 mut borrow `"..."`
- `cannot pass string literal to parameter of type` → 参数加 `const`
- `cannot cast an object of type` 涉及 nullable 字面量 → 显式 `NULLABLE` / `NONNULL` 限定

---

## P1/P2 详细：头文件 + 二次声明的判断规则

> **本节内容已迁移到 [`bsc-header-check`] skill。** 执行 P1（libc 二次 _Safe 声明）/ P2 [A]（头文件标注）/ P2 [B]（.c 同步签名）/ 头文件优先级排序时，加载 `bsc-header-check` 查 "实操：批量处理头文件（P1/P2）" 一节。这里只保留入口提示，不再重复内容。

---

## 关键经验（lighttpd 实战沉淀）

### UNSAFE 等级阶梯（最重要）

`UNSAFE` 是有等级的。同样的不安全操作，包装方式不同，BSC 检查覆盖率和审计成本天差地别：

```
业务代码 0 个 UNSAFE   >  命名宏  >  表达式  >  单语句  >  整块  >  整函数体
        ^最佳                                              ^反模式
```

| 形式 | 例 | 影响 |
|---|---|---|
| 0 个（封装到项目宏） | `GET_BORROW_FROM_PTR(const char, p)` | 业务代码看不见 UNSAFE；审计目标集中在 `bsc_compat.h` |
| 命名宏 | 同上，宏定义内 `UNSAFE((T *BORROW)(p))` | 同上 |
| 单表达式 `UNSAFE(expr)` | `memcmp(UNSAFE((const void *BORROW)x), s, n)` | 单点豁免；调用其余部分仍由 SAFE 检查 |
| 单语句 `UNSAFE { stmt; }` | `UNSAFE { *p = v; }` | 一行豁免 |
| 整块 `UNSAFE { ... }` 多行 | 函数体大段裹起来 | 块内所有 borrow/ownership/null 检查全跳 |
| **整函数体 `SAFE` + `UNSAFE { 全部 }`** | 反模式 | BSC 价值清零，跟普通 C 没区别 |

**操作原则**：先按全 SAFE 写，撞到具体诊断单点豁免；若同一模式（raw→borrow、layout cast、int→enum）出现 ≥3 次，**抽到 `bsc_compat.h` 做命名宏**。lighttpd `http_kv.c` 第一版 1 处整裹 → 第四版业务代码 0 处可见 UNSAFE，错误数全程相同（997 → 997），代码质量层层提升。

### `bsc_compat.h` 项目级 infra（不会就写不优雅）

UNSAFE 多到爆，多半不是业务问题，是基础设施缺位。`bsc_compat.h` 应承担：

1. **libc 二次安全声明**：把项目用到的 libc 函数声明成 `_Safe`，调用现场不需要 `_Unsafe { strlen(s); }`
   ```c
   #ifdef __bishengc
   _Safe int memcmp(const void *_Borrow _Nonnull s1,
                    const void *_Borrow _Nonnull s2, size_t n);
   _Safe void *memcpy(void *_Borrow _Nonnull dst,
                      const void *_Borrow _Nonnull src, size_t n);
   /* ...memmove / memset / strncmp 同样 */
   #endif
   ```
2. **共性 UNSAFE 模式命名宏**：raw→BORROW、int→enum、layout cast
   ```c
   #ifdef __bishengc
   #define GET_BORROW_FROM_PTR(T, p)   _Unsafe((T *_Borrow)(p))
   #define BSC_INT_TO_ENUM(T, v)       _Unsafe((T)(v))
   #else
   #define GET_BORROW_FROM_PTR(T, p)   ((T *)(p))
   #define BSC_INT_TO_ENUM(T, v)       ((T)(v))
   #endif
   ```
3. **泛型内存宏** `SAFE_MEMALLOC`/`SAFE_FREE`/`SAFE_MEMALLOC_ARR`/`SAFE_FREE_ARR` 等

`grep -rn "_Unsafe" src/` 的结果应当**只命中 `bsc_compat.h` 自己 + 1-2 个文件级 layout-cast 宏**。业务代码命中 ≥10 个 → 该抽 infra 了。

> 具体模式（`x[len++]`、OWNED 字段访问、`&BSC_CONST *p` 语义）见下方"常见单点修法"。

### 编译器 Bug 1：条件表里直接消耗 OWNED → double-free

```c
// ❌ 危险：double free
if (consume(owned_value) == 1) { ... }   // move-tracking 失效

// ✅ 拆临时变量
int r = consume(owned_value);
if (r == 1) { ... }
```

症状：`free(): double free detected in tcache 2`。触发：`if/while/for/switch` 控制表达式里调用消耗 OWNED 参数的函数。

### 编译器 Bug 2：return 借用读取 OWNED 局部 → 返回值错

```c
// ❌ 返回值错；插入无关 printf 后"自愈"
SAFE bool check(const T *BORROW a) {
    T local = make();
    return helper(a, &BSC_CONST local);   // local 已被析构
}

// ✅ 先求值再 return
SAFE bool check(const T *BORROW a) {
    T local = make();
    bool r = helper(a, &BSC_CONST local);
    return r;
}
```

触发：函数有 `OWNED` 局部变量，`return` 表达式通过借用读取该局部，被调函数实际解引用了借用。

> ⚠️ 反模式提醒：**不要**写成 `helper(a, GET_BORROW_FROM_PTR(const T *, &local))`。`&local` 已经是带生命周期的地址，走 `GET_BORROW_FROM_PTR` 会经裸指针中转，**断掉借用链**——借用 checker 不再追踪 `local` 与该借用之间的关系，本可被静态拦下的悬空借用反而沉默通过。正确写法就是 `&BSC_CONST local`（或 `&MUT local`）。同理，BORROW↔BORROW 类型不匹配请用 `BORROW_CAST(T, b)`，不要绕一遍 raw。

---

## 常见单点修法

> 借用结构性问题（遍历改递归、链式调用、紧凑作用域、克隆数据）已在 [bsc-borrowing] §10 完整给出；不在此重复。下面只列单点诊断的小型修法。

### borrow-mismatch：借用未释放就改

```c
// ❌
int x = 42;
const int *BORROW r = &BSC_CONST x;
/* ... 使用 r ... */
x = 10;   // error: cannot modify while borrowed

// ✅ 调顺序
x = 10;
const int *BORROW r = &BSC_CONST x;
```

### mutable-alias：两个 mut borrow

```c
// ❌
int *BORROW r1 = &MUT x;
int *BORROW r2 = &MUT x;   // error

// ✅ 拆作用域
int *BORROW r1 = &MUT x;
/* 用 r1 */
{
    int *BORROW r2 = &MUT x;
    /* 用 r2 */
}
```

### use-after-free：释放后访问

```c
// ❌
SAFE_FREE(p);
printf("%d\n", *p);

// ✅ 调顺序
printf("%d\n", *p);
SAFE_FREE(p);
```

### header 里的 `static inline` 调 SAFE 函数失败

`static inline foo(buffer *const b) { buffer_append_buffer(b, ...); }` — `buffer_append_buffer` 要 BORROW，传 raw 失败。

```c
// ❌ 原始
static inline void http_version_append (buffer * const b, ...) {
    buffer_append_buffer(b, http_version_buf(version));   // 报 incompatible _Borrow
}

// ✅ 头里加 SAFE + 参数 BORROW + 用 GET_BORROW_FROM_PTR cast 返回值
SAFE static inline void http_version_append (buffer *BORROW b, ...) {
    buffer_append_buffer(b, GET_BORROW_FROM_PTR(const buffer *,
                                                 http_version_buf(version)));
}
```

注意：header 用 `GET_BORROW_FROM_PTR` / `SAFE` / `BORROW` 必须 `#include "bsc_compat.h"`，否则下游 .c 报 "use of undeclared identifier"。

> 行 391 的错误消息 `incompatible _Borrow` 是 BSC 编译器原样输出（用 BSC 小写原语），保留以便 grep。

### OWNED 字段需要下标 / 偏移：把字段改成 `OWNED_ARRAY`

**这是根因解，必须首选。** `OWNED` 单独不允许 `p[i]` / `p+n` / 解引用为序列；`OWNED _ArrayElem` 允许。如果字段语义是"指向一段内存的首元素"（buffer.ptr、字符串、数组），它的类型本来就该是 `_ArrayElem`——之前没标是迁移漏掉。

```c
// ❌ buffer.h 里 ptr 标错：本来是数组指针，标成了普通 OWNED
typedef struct {
    char *OWNED NULLABLE ptr;    /* ← 错；任何 ptr[i] / ptr+n 都炸 */
    uint32_t used, size;
} buffer;

// ✅ 标 _ArrayElem：本意就是字符序列
typedef struct {
    char *OWNED_ARRAY NULLABLE ptr;   /* OWNED_ARRAY = OWNED _ArrayElem */
    uint32_t used, size;
} buffer;
```

改完后，调用现场所有这类问题**一起消失**：
```c
b->ptr[i]                          /* OK，_ArrayElem 允许下标 */
b->ptr + offset                    /* OK，_ArrayElem 允许指针算术 */
&MUT b->ptr[offset]                /* OK，可以取第 N 个元素的可变借用 */
strncmp(b->ptr, s, n)              /* OK（strncmp 有二次 SAFE 声明时） */
```

判断原则：

| 字段语义 | 该标 |
|---|---|
| 指向单个对象（struct、单 int） | `T *OWNED` |
| 指向序列（数组、字符串、缓冲） | `T *OWNED_ARRAY` |
| BORROW 同理 | `T *BORROW` vs `T *BORROW_ARRAY` |

### 反模式：用裸指针 / 单点 UNSAFE 绕开 OWNED 字段的偏移问题

**永远不要走这条路。** 出现 `OWNED` 字段需要下标 / 偏移的告警时，**唯一正确的修法**就是上一节"把字段改成 `OWNED_ARRAY`"——`OWNED_ARRAY`（= `OWNED _ArrayElem`）本身就支持下标和指针算术。

下面这些"过渡修法"**全部是反模式**，迁移过程中不允许出现：

- ❌ 在调用点 `UNSAFE` cast 成裸 `const char *` —— 把所有权和借用都丢掉，本来能被静态拦下的越界/悬空借用全部沉默通过
- ❌ 封装一个 `BUF_AS_RAW_CONST(b)` 之类的"通用降级宏" —— 等于把反模式制度化，全代码库扩散
- ❌ "TODO：以后再改 `OWNED_ARRAY`" —— 这个 TODO 不会被修完，过渡变永久

**根因解只有一个**：在创建该 struct / 字段时就标 `OWNED_ARRAY`。如果你正在迁移一个旧 header 还没改 `OWNED_ARRAY`：**先把 header 改完再继续**，不要先在调用点豁免——参考 P2 [A]/[B] 的工作流（[bsc-header-check] "实操：批量处理头文件"）。改完 header 后，所有 `b->ptr[i]` / `b->ptr+n` 调用点一次性归零，不留 UNSAFE 散点。

### `++var` / `var++` 在 SAFE 区返回 void

```c
// ❌ ++var 是表达式，返回类型 void，作下标 / 比较 / 三元运算全炸
x[len++] = v;                  // array subscript is not an integer
if (++r->loops_per_request > 5) { ... }    // invalid operands ('void' and 'int')
while (++tm->tm_wday < 7) { ... }          // 同上

// ✅ 拆两行
x[len] = v;
++len;

++r->loops_per_request;
if (r->loops_per_request > 5) { ... }
```

注意：复合赋值 `+=` / `-=` / `*=` 也返回 void，同样拆。

---

## 与 sub-agent 协作时

`bsc-migrate-workflow` 阶段 5 主 Agent 派 sub-agent 修文件时，每个 sub-agent 应：

1. 只改自己分到的那个 .c 文件
2. 不改头文件（头文件错应该在 [bsc-header-check] 阶段就修完）
3. 不跑编译（主 Agent 全部完成后统一编译）
4. 严格按上面"修复优先级"内顺序处理同一文件的多类告警
5. 用 `UNSAFE` 时**必须写注释**说明：理由 + 安全论证 + 是否有更安全替代——见 CLAUDE.md §5

完成后向主 Agent 报告每处修改的 markdown 列表。
