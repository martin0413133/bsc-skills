---
name: bsc-type-cast
description: "BSC 类型转换规则。Use when users ask about type conversion between OWNED/BORROW/raw pointers, need to cast between different pointer types, or encounter type mismatch errors in BSC migration."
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
| 裸指针 → `BORROW` | `GET_BORROW_FROM_PTR(T, p)` | ✅ |
| `BORROW` → 裸指针 | `UNSAFE { raw = (T *)b; }` + 注释 | ⚠️ 无宏，须审计 |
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

**规则：** `OWNED` 可以隐式转换为 `BORROW`，因为借用不转移所有权。

### 2. BORROW → OWNED（禁止）

```c
int *BORROW b = ...;
int *OWNED o = b;  // ❌ 编译错误
```

**规则：** `BORROW` 不能转换为 `OWNED`，因为借用不拥有所有权，不能转移。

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

### 决策表：要"借一个" / 要"换借用类型" / 要"裸→借"，到底用哪个？

**先按"输入是什么"分支，再选宏。** 借用 checker 是否断链，完全由你选哪个入口决定：

| 你手上是 | 想要 | 用什么 | 借用 checker 状态 |
|---|---|---|---|
| 局部变量、struct 字段、数组元素 | `T *BORROW` / `const T *BORROW` | `&MUT x` / `&BSC_CONST x` | ✅ 完整跟踪（NLL 段从这里起算） |
| 已有 `T *BORROW b` | `U *BORROW`（变更指向类型） | `BORROW_CAST(U *, b)` | ✅ 跟踪保留（输出借用挂回 `b` 的来源 place） |
| 已有 `T *OWNED p` | `T *BORROW` / `const T *BORROW` | 隐式转换（直接传） / `&MUT *p` / `&BSC_CONST *p` | ✅ 跟踪保留 |
| **真正的裸指针**（全局表、`__move_to_raw` 出来的、外部 API 返回的） | `T *BORROW` | `GET_BORROW_FROM_PTR(T *, raw)` | ❌ **断链**——输入没有生命周期，输出借用 checker 无可跟踪 |

**反模式（必读）**：

```c
// ❌ 把局部变量塞进 GET_BORROW_FROM_PTR
T local = make();
helper(a, GET_BORROW_FROM_PTR(const T *, &local));
//        ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
// `&local` 已经带有"绑定到这个 local"的生命周期，但 GET_BORROW_FROM_PTR
// 走的是 raw → BORROW 通道，把入参当裸指针 cast，借用 checker 失去对
// `local` 的活性追踪。等价于人工把"局部还活着吗"的检查关了。

// ✅ 走 &BSC_CONST / &MUT
helper(a, &BSC_CONST local);   // 借用 checker 跟踪 local 的 NLL 段

// ❌ BORROW ↔ BORROW 类型不一致时绕一次 raw
foo(GET_BORROW_FROM_PTR(struct base *, b));   // b 已经是 BORROW，断链
// ✅ 直接 BORROW_CAST
foo(BORROW_CAST(struct base *, b));           // 跟踪保留
```

**口诀**：`GET_BORROW_FROM_PTR` 这个名字里的 `_FROM_PTR` 就是"从裸指针来"——输入不是裸指针就别用，否则你在主动放弃 BSC 给你的免费 lifetime 跟踪。

### 6. 裸指针 ↔ BORROW

```c
// 裸指针 → BORROW
int *raw = ...;
int *BORROW b = GET_BORROW_FROM_PTR(int, raw);  // ✅ 宏展开为 UNSAFE((int *BORROW)raw)

// BORROW → 裸指针：无宏，必须 UNSAFE + 注释
int *BORROW b = ...;
int *raw;
UNSAFE { raw = (int *)b; }  // UNSAFE: <原因，例如：传 legacy C API，调用方保证 b 生命周期>
```

**规则（实测 G 节）：**
- 裸 → `BORROW`：必须用 `GET_BORROW_FROM_PTR` 宏 = `UNSAFE((T *BORROW)(p))`。
  以下写法**全部失败**：
  - `(T *)raw` 直接传给 `BORROW` 参数 → `conversion ... forbidden in safe zone`（G1/G2）
  - `(T *BORROW)raw` 不加 `UNSAFE` 包裹 → 同上（G3）
  - `UNSAFE((T *)raw)` —— cast 没到 `BORROW`，外层 UNSAFE 没用 → 同上（G4）
  - `UNSAFE { int *BORROW b = (T *)raw; }` —— 块内仍要显式 `(T *BORROW)` cast（G6）
  - `&BSC_CONST *raw` 想在 SAFE 区"现场取借用" → `'*' operator is forbidden in the safe zone`（G8）
  
  **唯一两种合法形式**：
  ```c
  // 表达式形式（推荐，紧凑）：
  take(UNSAFE((T *BORROW)raw));
  
  // 块形式（cast 也必须显式 BORROW）：
  UNSAFE {
      T *BORROW b = (T *BORROW)raw;
      take(b);
  }
  ```
- `BORROW` → 裸：**没有 `FROM_BORROW`**。必须显式 `UNSAFE { (T *)b }` 并写注释——强制审计每一处剥离借用的位置

### 6.1 通过借用结构体读 `OWNED` 字段（迁移高频模式）

场景：函数收到 `T *BORROW this`，结构体内有 `char *OWNED NULLABLE ptr` 字段，要把 `ptr` 当裸 `const char *` 用（传给 libc / 跨 BSC 边界）。

```c
SAFE void f(const buffer *BORROW b) {
    // ❌ 直接 cast：incompatible _Owned types, cannot cast 'char *_Owned _Nullable' to 'const char *'
    // const char *p = (const char *)b->ptr;

    // ✅ 标准模式：先 &BSC_CONST *X 把 OWNED 借出为 const-borrow，再 cast 到裸
    //    &BSC_CONST 比 UNSAFE 表达式更轻量，因为这是合法的"借用 owned 字段的指向"，
    //    而不是真的剥离 OWNED 限定符。
    const char *p = (const char *)&BSC_CONST *b->ptr;

    // 同理，可变借用：
    // char *m = (char *)&MUT *b->ptr;
}
```

`buffer.h` 内部代码大量使用这个模式，例如 `((char *)&MUT *b->ptr)[len] = '\0'` 写终止符，`UNSAFE(((const char *)&BSC_CONST *b->ptr)[len-1])` 读尾字节。**迁移真实 C 项目（lighttpd / httpd 类）里"`struct.ptr` 是 OWNED + 函数到处 `s->ptr` 当裸字符串用"是最常见的转换模式之一**。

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
int *OWNED o = (int *OWNED)raw;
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
