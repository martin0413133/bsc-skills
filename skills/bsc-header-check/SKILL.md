---
name: bsc-header-check
description: "检查 BSC 头文件接口标注是否正确。Use when users ask to check if header file annotations are correct, verify _Owned/_Borrow function signatures, or find root cause of type mismatch errors in BSC migration."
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
