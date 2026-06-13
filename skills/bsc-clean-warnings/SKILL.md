---
name: bsc-clean-warnings
description: "BiSheng C 编译告警清理。Use when users ask to fix BSC compiler warnings, clean up borrow/ownership warnings, reduce build warnings, or fix compilation errors in BiSheng C projects."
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
