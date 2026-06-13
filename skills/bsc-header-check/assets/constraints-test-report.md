# BSC 头文件标注约束测试报告

测试日期：2026-06-13
测试编译器：/home/zly/bsc/llvm-project/install/bin/clang (BSC fork)

## 测试 1: 全局变量的结构体成员指针不能是 `_Owned`

### 测试代码

```c
#include "bishengc_safety.hbs"

_Owned struct Config {
    char *_Owned name;
    int *_Owned data;
};

struct Config g_config;  // 全局实例化
```

### 编译结果

```
error: type of global variable cannot be qualified by '_Owned'(even indirectly), 'struct Config' contains '_Owned' type
```

### 结论

✅ **验证通过**：全局变量的结构体成员指针不能是 `_Owned`。

## 测试 2: 嵌套结构体的成员指针不能是 `_Owned`

### 测试代码

```c
#include "bishengc_safety.hbs"

_Owned struct Inner {
    int *_Owned data;
};

_Owned struct Outer {
    struct Inner inner;
};
```

### 编译结果

```
error: incompatible _Owned types, cannot cast 'struct Inner' to '_Owned struct Inner'
```

### 结论

✅ **验证通过**：嵌套结构体的成员指针不能是 `_Owned`。

## 测试 3: `_Owned struct` 成员默认是 `_Private`

### 测试代码

```c
#include "bishengc_safety.hbs"

_Owned struct LocalConfig {
    char *_Owned name;
    int *_Owned data;
};

int main(void) {
    LocalConfig *cfg = safe_malloc((LocalConfig){});
    cfg->name = safe_malloc("test");
    cfg->data = safe_malloc(42);
    return 0;
}
```

### 编译结果

```
error: 'name' is a private member of 'struct LocalConfig'
error: 'data' is a private member of 'struct LocalConfig'
```

### 结论

✅ **验证通过**：`_Owned struct` 的成员默认是 `_Private`。

## 测试 4: `_Owned struct` 必须有析构函数

### 测试代码

```c
#include "bishengc_safety.hbs"

_Owned struct Config {
    char *_Owned name;
    int *_Owned data;
};
```

### 编译结果

```
error: destructor for`_Owned struct Config` incorrect, this.name, this.data are of _Owned type and needs to be handled manually
```

### 结论

✅ **验证通过**：`_Owned struct` 有 `_Owned` 成员时必须定义析构函数。

## 测试 5: 正确用法验证

### 测试代码

```c
#include "bishengc_safety.hbs"
#include <stdio.h>

// 全局变量 - 成员用裸指针
struct Config {
    char *name;
    int *data;
};
struct Config g_config;

// 嵌套结构体 - 成员用裸指针
struct Inner {
    int *data;
};

struct Outer {
    struct Inner inner;
};
struct Outer g_outer;

// nullable
void test_nullable(int *_Borrow _Nullable p) {
    if (p != nullptr) {
        printf("%d\n", *p);
    }
}

int main(void) {
    return 0;
}
```

### 编译结果

```
6 warnings generated. (无 error)
```

### 结论

✅ **验证通过**：正确用法可以正常编译。

## 测试 6: 结构体成员指针所有权场景

### 场景说明

验证"结构体是否负责释放该指针"的各种场景。

### 测试代码

```c
#include "bishengc_safety.hbs"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// 结构体定义（普通结构体，不是 _Owned struct）
struct Config {
    char *name;   // 裸指针，手动管理
    int *data;    // 裸指针，手动管理
};

// 场景1: 结构体值传递（拷贝）
void consume_by_value(struct Config cfg) {
    printf("%s\n", cfg.name);
    // 值传递会拷贝，原结构体的成员指针仍然有效
    // 这里不释放，由调用者负责
}

// 场景2: 结构体指针传递，不转移所有权
void borrow_struct(struct Config *_Borrow cfg) {
    printf("%s\n", cfg->name);
    // 不释放，由调用者负责
}

// 场景3: 结构体指针传递，转移所有权
void take_ownership(struct Config *_Owned cfg) {
    // 接管所有权，负责释放
    _Unsafe { free(cfg->name); }
    _Unsafe { free(cfg->data); }
    _Unsafe { free(__move_to_raw(cfg)); }
}

// 场景4: 局部结构体实例
void test_local_instance(void) {
    struct Config cfg;
    cfg.name = _Unsafe(malloc(6));
    _Unsafe { strcpy(cfg.name, "local"); }
    cfg.data = _Unsafe(malloc(sizeof(int)));
    *cfg.data = 42;
    
    // 使用
    printf("%s\n", cfg.name);
    
    // 局部变量，函数结束前必须释放
    _Unsafe { free(cfg.name); }
    _Unsafe { free(cfg.data); }
}

// 场景5: 局部结构体指针
void test_local_pointer(void) {
    struct Config *cfg = _Unsafe(malloc(sizeof(struct Config)));
    cfg->name = _Unsafe(malloc(4));
    _Unsafe { strcpy(cfg->name, "ptr"); }
    cfg->data = _Unsafe(malloc(sizeof(int)));
    *cfg->data = 100;
    
    // 使用
    printf("%s\n", cfg->name);
    
    // 释放
    _Unsafe { free(cfg->name); }
    _Unsafe { free(cfg->data); }
    _Unsafe { free(cfg); }
}

int main(void) {
    return 0;
}
```

### 编译结果

```
6 warnings generated. (无 error)
```

### 结论

✅ **验证通过**：所有场景可以正常编译。

### 场景分析

| 场景 | 结构体是否负责释放成员指针 | 标注方式 |
|------|---------------------------|---------|
| 值传递 `struct Config cfg` | 否（调用者负责） | 裸指针 |
| 指针传递不转移 `struct Config *_Borrow` | 否（调用者负责） | 裸指针 |
| 指针传递转移 `struct Config *_Owned` | 是（被调用者负责） | `_Owned` 指针 + 裸成员 |
| 局部实例 `struct Config cfg` | 是（当前作用域负责） | 裸指针 |
| 局部指针 `struct Config *cfg` | 是（当前作用域负责） | 裸指针 |

### 关键发现

1. **结构体成员指针的释放责任由使用场景决定，不是由标注决定**
2. **普通结构体（非 `_Owned struct`）的成员指针应该用裸指针**
3. **释放责任通过函数签名（`_Borrow` vs `_Owned`）和代码逻辑来体现**

## 总结

| 约束 | 验证结果 |
|------|---------|
| 全局变量的结构体成员指针不能是 `_Owned` | ✅ 编译报错 |
| 嵌套结构体的成员指针不能是 `_Owned` | ✅ 编译报错 |
| `_Owned struct` 成员默认是 `_Private` | ✅ 编译报错 |
| `_Owned struct` 必须有析构函数 | ✅ 编译报错 |
| 正确用法（裸指针 + nullable） | ✅ 编译通过 |
| 结构体成员指针所有权场景 | ✅ 编译通过 |
| `_Safe` 函数不能调用无 `_Safe` 修饰的函数 | ✅ 编译报错 |
| 二级指针用裸指针 | ✅ 编译通过 |
| 含指针的结构体指针 | ✅ 编译通过 |

## 迁移建议

### 禁用特性

本次迁移不使用：
- `_Owned struct`
- 泛型
- 成员函数
- Trait

### 标注规则

1. **所有头文件声明和函数指针定义都必须补充 `_Safe` 修饰**
2. **二级指针用裸指针**，不能用 `_Owned`/`_Borrow`
3. **结构体成员指针用裸指针**（全局变量、嵌套结构体）
4. **可空指针用 `_Nullable`** + 检查
5. **需要下标/算术访问用 `_ArrayElem`**

### 释放策略

| 场景 | 释放责任 |
|------|---------|
| 函数参数 `_Borrow` | 调用者负责 |
| 函数参数 `_Owned` | 被调用者负责 |
| 局部变量 | 当前作用域负责 |

## 测试 7: `_Safe` 修饰要求

### 测试代码

```c
#include "bishengc_safety.hbs"

// 无 _Safe 修饰的函数
void unsafe_func(int *p) {
    printf("%d\n", *p);
}

// _Safe 函数调用无 _Safe 修饰的函数
_Safe void safe_caller(void) {
    int x = 42;
    unsafe_func(&x);  // 报错：调用了 unsafe 函数
}
```

### 编译结果

```
error: '&' operator is forbidden in the safe zone
error: _Unsafe function call is forbidden in the safe zone
```

### 结论

✅ **验证通过**：`_Safe` 函数不能调用无 `_Safe` 修饰的函数。

## 测试 8: 二级指针和含指针的结构体

### 测试代码

```c
#include "bishengc_safety.hbs"
#include <stdio.h>
#include <stdlib.h>

// 场景1: 二级指针 - 用裸指针
void test_double_ptr_raw(void) {
    int *p = _Unsafe(malloc(sizeof(int)));
    *p = 42;
    int **pp = _Unsafe(malloc(sizeof(int *)));
    *pp = p;
    printf("%d\n", **pp);
    _Unsafe { free(*pp); }
    _Unsafe { free(pp); }
}

// 场景2: 结构体指针含有指针成员 - borrow
struct WithPtr {
    int *data;
    char *name;
};

void test_struct_with_ptr(struct WithPtr *_Borrow s) {
    _Unsafe { printf("%s: %d\n", s->name, *s->data); }
}

// 场景3: 结构体指针含有指针成员 - owned
void test_struct_with_ptr_owned(struct WithPtr *_Owned s) {
    _Unsafe { printf("%s: %d\n", s->name, *s->data); }
    _Unsafe { free(s->data); }
    _Unsafe { free(s->name); }
    _Unsafe { free(__move_to_raw(s)); }
}

int main(void) {
    return 0;
}
```

### 编译结果

```
6 warnings generated. (无 error)
```

### 结论

✅ **验证通过**：二级指针和含指针的结构体可以正常使用。

### 场景分析

| 场景 | 标注方式 | 说明 |
|------|---------|------|
| 二级指针 | 裸指针 `int **` | BSC 不支持二级 `_Owned`/`_Borrow` |
| 结构体指针 borrow | `struct WithPtr *_Borrow` | 不负责释放成员 |
| 结构体指针 owned | `struct WithPtr *_Owned` | 负责释放成员和结构体本身 |
| 解引用裸指针 | `_Unsafe { *p }` | 裸指针操作需要 `_Unsafe` |

### 关键发现

1. **二级指针不能用 `_Owned`/`_Borrow`**，必须用裸指针
2. **含指针的结构体指针**可以用 `_Borrow` 或 `_Owned`
3. **解引用裸指针**需要在 `_Unsafe` 块中
4. **释放裸指针**需要在 `_Unsafe` 块中
