---
name: bsc-migrate-check
description: "BiSheng C 迁移行为一致性审查。Use when users ask to check if BSC migration preserves original behavior, diff before/after migration, verify borrow/ownership annotations are semantically correct, or compare bep and migrated code."
---

# BiSheng C 迁移行为一致性审查

## 核心原则

**剔除修饰词后，代码行为必须和 bep 一致。**

修饰词包括：`BORROW`、`OWNED`、`&BSC_CONST`、`&MUT`、`SAFE`、`UNSAFE`、`NULLABLE`、`NONNULL`、`_ArrayElem`

大写宏包括：`BORROW`、`OWNED`、`BSC_CONST`、`MUT`（非 BSC 下为空）

## 类型互操作规则

### BSC 不支持的场景（必须用裸指针）

| 场景 | 原因 | 解决方案 |
|------|------|---------|
| 全局变量 | `OWNED` 不能是全局变量 | 用裸指针 + `UNSAFE` |
| 二级借用 | `T *BORROW *BORROW` 不合法 | 用裸指针 |
| 通过二级指针释放 | `OWNED` 指针不能做指针算术 | 用裸指针 |
| owned 数组 | `OWNED` 数组元素有析构限制 | 用裸指针或 `OWNED _ArrayElem` |

### 类型转换宏

> 定义见 `common/bsc_compat.h`。所有宏的 `T` 都是**完整指针类型**（含 `*` 和 cv-限定符），例如 `int *`、`const char *`、`MyStruct *`。

| 宏 | 底层实现（BSC 下） | 用途 |
|----|---------|------|
| `GET_BORROW_FROM_PTR(T, ptr)` | `_Unsafe((T _Borrow)(ptr))` | 裸指针 → 借用 |
| `FROM_OWNED(T, ptr)` | `__move_to_raw(ptr)` | `OWNED` → 裸指针 |
| `TO_OWNED(T, ptr)` | `__take_from_raw(ptr)` | 裸指针 → `OWNED` |
| `FROM_OWNED_ARR(T, ptr)` | `__move_array_to_raw(ptr)` | `OWNED _ArrayElem` → 裸指针 |
| `TO_OWNED_ARR(T, ptr)` | `__take_array_from_raw(ptr)` | 裸指针 → `OWNED _ArrayElem` |

> **没有 `FROM_BORROW` 宏**。借用 → 裸指针必须显式 `UNSAFE { (T *)b }` 并写注释说明原因，强制审计点。

### 转换规则

```
裸指针 ←→ OWNED 指针：必须用 TO_OWNED / FROM_OWNED（unsafe 区也不行直接 cast）
裸指针 → BORROW 指针：用 GET_BORROW_FROM_PTR
BORROW 指针 → 裸指针：UNSAFE { (T *)b } + 注释（无对应宏）
OWNED 指针 → BORROW 指针：隐式转换
BORROW 指针 → OWNED 指针：禁止
OWNED _ArrayElem → BORROW _ArrayElem：&MUT x[0]
BORROW _ArrayElem → OWNED _ArrayElem：禁止
```

**类型转换速查表：**

| 转换 | 方式 | 结果 |
|------|------|------|
| `OWNED` → `BORROW` | 隐式转换 | ✅ |
| `BORROW` → `OWNED` | 直接赋值 | ❌ |
| `OWNED_ARRAY` → `BORROW_ARRAY` | `&MUT x[0]` | ✅ |
| `BORROW_ARRAY` → `OWNED_ARRAY` | 直接赋值 | ❌ |
| 裸指针 → `OWNED` | `TO_OWNED(T, p)` | ✅ |
| `OWNED` → 裸指针 | `FROM_OWNED(T, p)` | ✅ |
| 裸指针 → `BORROW` | `GET_BORROW_FROM_PTR(T, p)` | ✅ |
| `BORROW` → 裸指针 | `UNSAFE { raw = (T *)b; }` + 注释 | ⚠️ 无宏，须审计 |

### 常见迁移模式

```c
// 1. 全局变量（BSC 不支持 OWNED 全局）
int *g_ptr;                    // 原始
int *OWNED g_ptr_bsc;         // 错误：OWNED 不能是全局
int *g_ptr_bsc;                // 正确：用裸指针

// 2. 二级指针释放
void free_ptr(int **pp) {      // 原始
    free(*pp);
}
void free_ptr(int *OWNED *BORROW pp) {  // 错误：二级借用
    SAFE_FREE(*pp);
}
void free_ptr(int **pp) {                  // 正确：用裸指针
    UNSAFE { free(*pp); }
}

// 3. 裸指针 ↔ Owned 转换
int *OWNED NULLABLE p = SAFE_MEMALLOC(int);  // SAFE_MEMALLOC 返回 NULLABLE
int *raw = FROM_OWNED(int *, p);              // OWNED → 裸指针
int *OWNED p2 = TO_OWNED(int *, raw);         // 裸指针 → OWNED（如果你能保证 raw 非空）

// 4. 裸指针 ↔ Borrow 转换
int *raw2 = get_ptr();
const int *BORROW b = GET_BORROW_FROM_PTR(const int *, raw2);
```

## 工作流

1. **先检查头文件接口**（使用 bsc-header-check skill）
2. 对比 bep 源码和迁移后的同名 .c/.h 文件
3. 识别所有修改点
4. 分类：纯标注 / 宏差异 / 行为变更
5. 输出需要审视的修改清单
6. **对行为变更进行验证：修改 → 编译 → 告警清零 → 回退 → 生成报告**

## 修改分类

### ✅ 安全（纯标注添加）
- 只加了 `BORROW`、`OWNED`、`&BSC_CONST`、`&MUT` 等修饰词
- 只加了 `BORROW`、`OWNED`、`BSC_CONST`、`MUT` 等宏
- 没有改变控制流、函数调用、变量赋值

### ✅ 宏差异（命名差异）
- `BORROW` vs `BORROW` 这类命名差异
- 裸代码相同，只是宏名不同

### ⚠️ 需要审视
- `&x` 被替换为 `&BSC_CONST x` 或 `&MUT x`（参数传递方式变了）
- 指针类型从 raw 变成 `BORROW`/`OWNED`（语义变了）
- 函数签名变化（参数/返回值类型变了）
- 新增的 `SAFE`/`UNSAFE` 块
- 栈变量地址传递变成 borrow 创建

### ❌ 行为变更（必须修复）
- 控制流变化（if/for/while 条件变了）
- 函数调用顺序变了
- 变量赋值/初始化变了
- 内存分配/释放时机变了
- 新增的代码行（非标注）

## 验证工作流

**对每个行为变更，执行以下流程：**

```
1. 判断是否需要验证
   - 大写宏修改（&x → &BSC_CONST x）→ 不需要验证（标准 C 下宏为空，行为一致）
   - 其他修改 → 需要验证
2. 需要验证时：
   a. 记录当前状态（git stash 或备份）
   b. 应用修改
   c. 编译验证
   d. 如果告警清零：
      - 记录修改内容
      - 回退修改（git stash pop 或恢复备份）
      - 生成问题分析报告
      - 生成修复补丁
   e. 如果仍有告警：
      - 保留修改
      - 继续修复
```

### 不需要验证的修改

| 修改类型 | 标准 C 行为 | BSC 行为 | 说明 |
|---------|------------|---------|------|
| `&x` → `&BSC_CONST x` | `&x`（宏为空） | `&BSC_CONST x` | 行为一致 |
| `&x` → `&MUT x` | `&x`（宏为空） | `&MUT x` | 行为一致 |
| `T *p` → `T *BORROW p` | `T *p`（宏为空） | `T *BORROW p` | 行为一致 |
| `T *p` → `T *OWNED p` | `T *p`（宏为空） | `T *OWNED p` | 行为一致 |

### 验证脚本

```bash
#!/bin/bash
# verify-change.sh <file> <description>

FILE=$1
DESC=$2
BACKUP="${FILE}.bak"

# 1. 备份
cp "$FILE" "$BACKUP"

# 2. 编译
bsc build 2>&1 | tee build.log

# 3. 检查告警数
ERRORS=$(grep -c "error:" build.log)
WARNINGS=$(grep -c "warning:" build.log)

echo "=== 验证结果 ==="
echo "文件: $FILE"
echo "描述: $DESC"
echo "错误数: $ERRORS"
echo "警告数: $WARNINGS"

if [ "$ERRORS" -eq 0 ] && [ "$WARNINGS" -eq 0 ]; then
    echo "状态: 告警清零"
    echo "操作: 回退修改"
    mv "$BACKUP" "$FILE"
else
    echo "状态: 仍有告警"
    echo "操作: 保留修改"
    rm "$BACKUP"
fi
```

### 报告生成

验证完成后，生成报告：

```markdown
# 行为变更验证报告

## 变更描述
- 文件: src/foo.c
- 行号: L42
- 变更: &x → &BSC_CONST x

## 验证结果
- 编译状态: 成功
- 告警数: 0
- 操作: 已回退

## 问题分析
该修改将 &x 替换为 &BSC_CONST x，改变了参数传递方式。
编译告警清零说明修改是正确的，但需要确认语义是否符合预期。

## 修复补丁
--- a/src/foo.c
+++ b/src/foo.c
@@ -42 +42 @@
-    bar(&x);
+    bar(&BSC_CONST x);
```

## 使用方式

```bash
# 单文件对比
python scripts/diff-check.py bep/foo.c migrated/foo.c

# 目录对比（按文件名匹配）
python scripts/diff-check.py bep/ migrated/
```

## 关键检查点

### 1. `&x` → `&BSC_CONST x` / `&MUT x`
传递方式从 raw pointer 变成 borrow：
- 原代码只读 → `&BSC_CONST` 安全
- 原代码写入 → 必须用 `&MUT`
- 原代码做指针算术 → borrow 可能不兼容

### 2. `T *` → `T *BORROW`
指针语义变了：
- 原代码如果 free 这个指针 → 现在不行了
- 原代码如果做指针算术 → 现在可能报错

### 3. `T *` → `T *OWNED`
所有权语义变了：
- 原代码如果多次使用这个指针 → 现在只有一次
- 原代码如果传递给多个函数 → 现在会转移所有权

### 4. `malloc`/`free` → `SAFE_MEMALLOC`/`SAFE_FREE`
分配方式变了：
- 检查释放时机是否一致
- 检查多级指针释放顺序

### 5. 新增的 `SAFE` 块
安全区约束：
- 检查块内是否有原本需要 `UNSAFE` 的操作
- 检查是否有 `&` 替换为 `&BSC_CONST`/`&MUT`

## 告警分类与对应 Skill

修复问题时，读取对应的 bsc-* skill 了解规则：

| 告警关键词 | 对应 Skill | 说明 |
|-----------|-----------|------|
| `borrow`, `BORROW`, `mut borrow` | `bsc-borrowing` | 借用规则问题 |
| `ownership`, `OWNED`, `moved` | `bsc-migrate-check` | 所有权问题 |
| `safe zone`, `&BSC_CONST`, `&MUT` | `bsc-safe-zone` | 安全区规则 |
| `nullable`, `_Nullable` | `bsc-nullability` | 空指针规则 |
| `init`, `uninitialized` | `bsc-initialization` | 初始化问题 |
| 其他 | `bsc-common-mistakes` | 通用错误模式 |

> 注：泛型、成员函数、trait、owned struct 特性在本次迁移中不使用。

## BSC Borrow 设计模式（参考 bsc-borrowing §10）

修复 borrow 问题时，使用这些模式：

1. **遍历改递归**：while-loop 遍历改尾递归
2. **链式调用**：不命名中间 borrow，直接链式调用
3. **紧凑作用域**：用 `{}` 限制 borrow 生命周期
4. **克隆数据**：需要数据但也要修改原值时，先克隆

## 修复原则

1. **先读对应 skill**，理解规则再改
2. **每次只修一类告警**，修完编译验证
3. **borrow 问题优先**
4. **不确定就问用户**
