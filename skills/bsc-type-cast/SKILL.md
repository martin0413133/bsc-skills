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

### 6. 裸指针 ↔ BORROW

```c
// 裸指针 → BORROW
int *raw = ...;
int *BORROW b = GET_BORROW_FROM_PTR(int, raw);  // ✅ 宏展开为 _Unsafe((int *_Borrow)raw)

// BORROW → 裸指针：无宏，必须 UNSAFE + 注释
int *BORROW b = ...;
int *raw;
UNSAFE { raw = (int *)b; }  // UNSAFE: <原因，例如：传 legacy C API，调用方保证 b 生命周期>
```

**规则（实测 G 节）：**
- 裸 → `BORROW`：必须用 `GET_BORROW_FROM_PTR` 宏 = `_Unsafe((T *_Borrow)(p))`。
  以下写法**全部失败**：
  - `(T *)raw` 直接传给 `_Borrow` 参数 → `conversion ... forbidden in safe zone`（G1/G2）
  - `(T *_Borrow)raw` 不加 `_Unsafe` 包裹 → 同上（G3）
  - `_Unsafe((T *)raw)` —— cast 没到 `_Borrow`，外层 _Unsafe 没用 → 同上（G4）
  - `_Unsafe { int *_Borrow b = (T *)raw; }` —— 块内仍要显式 `(T *_Borrow)` cast（G6）
  - `&_Const *raw` 想在 SAFE 区"现场取借用" → `'*' operator is forbidden in the safe zone`（G8）
  
  **唯一两种合法形式**：
  ```c
  // 表达式形式（推荐，紧凑）：
  take(_Unsafe((T *_Borrow)raw));
  
  // 块形式（cast 也必须显式 _Borrow）：
  _Unsafe {
      T *_Borrow b = (T *_Borrow)raw;
      take(b);
  }
  ```
- `BORROW` → 裸：**没有 `FROM_BORROW`**。必须显式 `UNSAFE { (T *)b }` 并写注释——强制审计每一处剥离借用的位置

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
