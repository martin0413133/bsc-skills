---
name: bsc-migrate-workflow
description: "BSC 迁移整体流程编排。Use when users ask to migrate C code to BiSheng C, run the full migration workflow, or need guidance on migration steps."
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
        读取 bsc-ownership skill 了解所有权规则。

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
