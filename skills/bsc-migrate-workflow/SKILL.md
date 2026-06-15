---
name: bsc-migrate-workflow
description: "Use when migrating a C codebase to BiSheng C end-to-end, orchestrating the bep→migrated pipeline, dispatching parallel sub-agents to clean BSC warnings, or asking which migration step to run next."
---

# BSC 迁移工作流

把一份 C 源码（bep）端到端迁到 BSC：**头文件先修 → 行为对比 → 编译收告警 → 并行清理 → 双编译器验证**。

> 本 skill 只做编排。每一步的细节规则在子 skill 里：[bsc-header-check]、[bsc-migrate-check]、[bsc-clean-warnings]、[bsc-type-cast]、[bsc-borrowing]。

[bsc-header-check]: ../bsc-header-check/SKILL.md
[bsc-migrate-check]: ../bsc-migrate-check/SKILL.md
[bsc-clean-warnings]: ../bsc-clean-warnings/SKILL.md
[bsc-type-cast]: ../bsc-type-cast/SKILL.md
[bsc-borrowing]: ../bsc-borrowing/SKILL.md

---

## 决策入口

| 我现在的处境 | 跳到 |
|---|---|
| 不知道从哪起步 | [一键运行](#一键运行) |
| 头文件刚迁过来还没校对 | [阶段 2：检查头文件](#阶段-2检查头文件) |
| 头文件校对完了，担心行为变了 | [阶段 3：对比行为](#阶段-3对比行为) |
| 编译有一堆告警/错误 | [阶段 5：清理告警](#阶段-5清理告警并行) |
| 告警清完，要验收 | [阶段 6：验证（双编译器）](#阶段-6验证双编译器) |
| 不确定要用哪个宏 | [Quick Reference](#quick-reference项目宏速查) |

---

## 端到端流程

```
[1] 准备：定位 bep / 目标目录 / 宏可用
      ↓
[2] bsc-header-check：先校正头文件标注（下游告警的根因）
      ↓
[3] bsc-migrate-check：bep ↔ migrated 行为一致性
      ↓
[4] 编译并收集告警 → build.log
      ↓
[5] bsc-clean-warnings：按文件分组，主 Agent 并行调度 sub-agent 修复
      ↓
[6] 双编译器验证：gcc/clang（stdc）+ bsc，再跑测试
```

### 一键运行

```bash
# 全流程
python3 skills/bsc-migrate-workflow/scripts/migrate.py \
    --bep /path/to/bep --out /path/to/migrated

# 单步：--step ∈ {check, diff, build, clean, verify, all}
python3 skills/bsc-migrate-workflow/scripts/migrate.py \
    --bep /path/to/bep --out /path/to/migrated --step check
```

---

## Quick Reference（项目宏速查）

> 项目用 `common/bsc_compat.h` 的宏支持**双编译**（标准 C + BSC）。迁移代码**必须**走宏，不能直接写 `_Owned`/`_Borrow`/`_Safe`/`nullptr`。

### 修饰词

| 用途 | 宏 | BSC 下展开 | stdc 下展开 |
|---|---|---|---|
| 所有权指针 | `OWNED` | `_Owned` | 空 |
| 借用指针 | `BORROW` | `_Borrow` | 空 |
| 不可变借用 | `BSC_CONST` | `_Const` | 空 |
| 可变借用 | `MUT` | `_Mut` | 空 |
| 安全区 | `SAFE` | `_Safe` | 空 |
| 不安全区 | `UNSAFE` | `_Unsafe` | 空 |
| 空指针字面量 | `VOS_NULL_PTR` | `nullptr` | `NULL` |
| OWNED 数组 | `OWNED_ARRAY` | `_Owned _ArrayElem` | 空 |
| BORROW 数组 | `BORROW_ARRAY` | `_Borrow _ArrayElem` | 空 |

### 裸指针 ↔ OWNED / BORROW

| 转换 | 宏 | 备注 |
|---|---|---|
| 裸 → `OWNED` | `TO_OWNED(T, p)` | BSC 下 = `__take_from_raw(p)` |
| `OWNED` → 裸 | `FROM_OWNED(T, p)` | BSC 下 = `__move_to_raw(p)`，**转移所有权** |
| 裸 → `BORROW` | `GET_BORROW_FROM_PTR(T, p)` | 不转移所有权 |
| `BORROW` → 裸 | **无宏**：用 `UNSAFE { raw = (T *)b; }` 并写注释 | 强制显式声明 unsafety，便于审计 |
| 数组版本 | `TO_OWNED_ARR` / `FROM_OWNED_ARR` | |

### 内存（禁用 `malloc`/`calloc`/`free`/`realloc`）

| 用途 | 宏 | 返回 / 入参约束 |
|---|---|---|
| 单对象分配 | `SAFE_MEMALLOC(T)` | 返回 `T *OWNED NULLABLE`（OOM 返回 `VOS_NULL_PTR`） |
| 单对象清零分配 | `SAFE_CALLOC(T)` | 同上 |
| 单对象释放 | `SAFE_FREE(p)` | 接 NULLABLE ✅ |
| 数组分配 | `SAFE_MEMALLOC_ARR(T, n)` | 返回 `T *OWNED_ARRAY NULLABLE` |
| 数组清零分配 | `SAFE_CALLOC_ARR(T, n)` | 同上 |
| 数组释放 | `SAFE_FREE_ARR(arr)` | **不接** NULLABLE，必须先 `if (arr != VOS_NULL_PTR) { ... }` narrow |
| OWNED 槽交换 | `SAFE_SWAP_PTR(&MUT l, &MUT r)` | 两侧必须都是 `T *OWNED NULLABLE` 槽（同类型 T），传 `&MUT` 借用；用于"通过 *BORROW 释放 OWNED 槽"、"post-construction 替换 OWNED 字段"、"跨函数携带已释放 NULL 信号"——见 `common/bsc_compat.h` 注释 |

> ⚠️ **共有陷阱**：迁移者经常把 `safe_malloc<T>(val)`（`bishengc_safety.hbs`，OOM 内部 panic、返回 non-null）直接替换成 `SAFE_MEMALLOC(T)`（`bsc_compat.h`，返回 NULLABLE），导致 `int *OWNED p = SAFE_MEMALLOC(int);` 被编译器拒：`nonnull pointer cannot be assigned by nullable pointer`。正确写法是 `int *OWNED NULLABLE p = SAFE_MEMALLOC(int);` 后 narrow。
>
> ⚠️ **释放端不对称**：`SAFE_FREE(NULLABLE p)` 可空直接调；`SAFE_FREE_ARR(NULLABLE arr)` 不可，要先 narrow（`bsc_compat.h` 里有详细注释，BSC 编译器对 OWNED 数组 + `_Nullable` + void* cast 组合有 bug）。

---

## 适配你的项目布局

本 skill 的 bash 示例用 `<PROJECT>` / `<BEP>` / `<MIGRATED>` / `<COMPAT>` / `<BUILD_CMD>` 四个占位符。开工前先填好：

| 占位符 | 含义 | lighttpd 示例 |
|---|---|---|
| `<PROJECT>` | 当前项目根目录 | `/home/zly/lighttpd1.4` |
| `<BEP>` | 迁移前 C 源码（不存在就用上一个 git tag） | `git show <tag>:src` |
| `<MIGRATED>` | 迁移后 BSC 源码（多数项目是 in-place） | `<PROJECT>/src` |
| `<COMPAT>` | `bsc_compat.h` 在项目里的位置 | `<PROJECT>/src/bsc_compat.h` |
| `<BUILD_CMD>` | 项目编译命令（`.bsc-project.md`） | `~/bsc/llvm-project/install/bin/clang -x bsc -DHAVE_CONFIG_H -Ibuild-cmake/build -Isrc -I/home/zly/bsc/llvm-project/install/include/libcbs -Wno-nullability-completeness -fsyntax-only` |

**没有 `<BEP>` 怎么办**（in-place 迁移最常见的情况）：跳过阶段 3 的目录 diff，改用 `git show <pre-bsc-sha>:src/foo.c` 临时取出 bep 版本做单文件 diff。

**头文件不在 `include/` 里**：lighttpd 这种放 `src/*.h` 的项目，把下文 `include/*.h` 全替换成 `<MIGRATED>/*.h`。

## 阶段详解

### 阶段 1：准备

```bash
ls <PROJECT>                                    # 确认项目根
ls <COMPAT>                                     # 确认双编译宏可用
grep -nE "SAFE_MEMALLOC|OWNED|BORROW" <COMPAT>  # 抽样验证
<BUILD_CMD> <MIGRATED>/buffer.c                 # 单文件 smoke test
```

#### 架构兼容性检查（必做，撞墙提前发现）

某些 C 代码模式跟 BSC 规则**根本不兼容**，需要在阶段 1 决定怎么避或怎么改造，避免迁到一半才发现要重设计核心类型。

```bash
# 1) 含 _Owned 字段的核心 struct 是否被全局 static 表用？
#    （A5/A7 实测：含 _Owned 字段的 struct 不能作全局变量）
grep -nE "^static const +\w+ +\w+\[\]" <MIGRATED>/*.c | head
# 然后人工对照：这些表用的 struct 在 buffer.h 等头文件里是否含 *_Owned 字段？

# 2) 含 _Borrow 字段的 struct 是否被任何函数作 *_Borrow 形参？
#    （E15 实测：含 _Borrow 字段的 struct 不能再被 _Borrow 限定）
grep -rnE "\bstruct \w+ +\*_Borrow" <MIGRATED>/*.h

# 3) union 是否含 _Owned / _Borrow 字段？（E6/E7 实测全部禁）
grep -rnE "^\s*union \w+" <MIGRATED>/*.h
```

**任何一项命中**，迁移前必须**先决定**：
- a) 重设计核心类型，把 `OWNED` / `BORROW` 字段改回裸指针，把所有权追踪放到包装函数；
- b) **Layout-compatible static struct + 一次性 `UNSAFE` cast**（推荐，详见下方）；
- c) 把全局表改成函数局部 once-init（`UNSAFE static T arr[N]`）；
- d) 缩小本次迁移范围，绕开撞墙模块。

#### 方案 b：Layout-compatible 静态表

针对 "`buffer` 含 `OWNED` 字段、`static const buffer table[]` 拒绝" 这种最常见的场景：

```c
/* buffer (在 buffer.h):
 *   typedef struct { char *OWNED NULLABLE ptr; uint32_t used; uint32_t size; } buffer;
 * 含 OWNED，不能作全局变量。 */

/* 解决：定义同 layout、无 OWNED 的兄弟 struct */
struct buf_static {
    const char *ptr;
    uint32_t used;
    uint32_t size;
};

static const struct buf_static http_versions[] = {
    { "HTTP/1.0", 9, 0 },
    { "HTTP/1.1", 9, 0 },
    /* ... */
};

/* 在 SAFE API 边界一次性 reinterpret */
SAFE const buffer *http_version_buf (http_version_t i) {
    UNSAFE {
        return (const buffer *)&http_versions[i];
    }
}
```

合法性论证：
1. `char *OWNED NULLABLE` 与 `char *` 大小、对齐相同（bsc-borrowing §10），两个 struct 字段偏移一致，reinterpret 是 layout 安全的。
2. 调用方拿到 `const buffer *` 永远不取所有权（无 `FROM_OWNED`），所以 "撒谎说有 OWNED" 不会触发错误的所有权追踪。
3. `UNSAFE` 限定符把"这个 cast 是有意的"声明清楚，便于审计。

lighttpd 真实案例：`src/http_kv.c` 用本模式把 `static const buffer http_versions[]` / `http_methods[]` 迁通——见 [assets/lighttpd-validation.md](assets/lighttpd-validation.md)。整体效果：`http_kv.h + http_kv.c` 从 223 个错误降到 0，整 src 错误数 1063 → 997（-6.2%）。

### 阶段 2：检查头文件

> **头文件标注错误是下游所有 .c 告警的根因**。先校头文件，再碰源文件。

```bash
# check-header.py 接受单文件 / 目录 / glob 模式（绝对或相对都行）
python3 skills/bsc-header-check/scripts/check-header.py <MIGRATED>
# 或 glob：
python3 skills/bsc-header-check/scripts/check-header.py '<MIGRATED>/*.h'
```

重点修：
- 返回 `BORROW` 但参数列表里没有 `BORROW`（借用从哪里来？）
- `const` 参数被标 `OWNED`
- 释放函数（`free_xxx`）参数标了 `BORROW`，应为 `OWNED`
- 函数指针 `typedef` 漏写 `SAFE`
- 出参传新分配用 `T **` 而不是 `T *OWNED *`
- 数组形参用裸指针而不是 `T *BORROW _ArrayElem` / `BORROW_ARRAY`

详细规则见 [bsc-header-check]。

### 阶段 3：对比行为

> 剔除修饰词后，迁移后的代码必须和 bep **完全等价**。

```bash
# 目录对比（有 <BEP> 独立目录时；脚本递归扫子目录并跳 build*/.git/ 等生成目录）
python3 skills/bsc-migrate-check/scripts/diff-check.py <BEP> <MIGRATED>

# 单文件对比
python3 skills/bsc-migrate-check/scripts/diff-check.py <BEP>/src/foo.c <MIGRATED>/foo.c
```

**没有 `<BEP>` 时**（in-place 迁移）改用 git：

```bash
git -C <PROJECT> log --oneline -- <MIGRATED>/foo.c   # 找迁移前的 commit
git -C <PROJECT> show <pre-bsc-sha>:src/foo.c > /tmp/foo.c.bep
python3 skills/bsc-migrate-check/scripts/diff-check.py /tmp/foo.c.bep <MIGRATED>/foo.c
```

关注两类输出：
- ❌ **行为变更**（控制流、计算、副作用顺序）→ 必须修
- ⚠️ **修饰词带来的隐式改动**（如析构时机）→ 人工审视

详细规则见 [bsc-migrate-check]。

### 阶段 4：编译收集告警

#### Preflight：批量加 SAFE，让错误数变诚实（强烈推荐）

BSC 函数体没有 `SAFE` 时**默认是 UNSAFE 的**——借用 / 所有权 / 安全区检查全跳过。直接 build 出来的错误数会**严重低估**真实工作量。

先用 `add-safe.py` 批量给函数定义加 `SAFE`：

```bash
# 干跑预览
python3 skills/bsc-migrate-workflow/scripts/add-safe.py <MIGRATED>

# 实际写入
python3 skills/bsc-migrate-workflow/scripts/add-safe.py <MIGRATED> --apply

# 默认用 tree-sitter（AST 解析，准）；没装会自动降级正则。
# 安装：pip3 install --break-system-packages tree-sitter tree-sitter-c
# 详见 skills/bsc-migrate-workflow/scripts/README.md
```

跑完错误数会暴涨——**这是脚本的目的**，把原来藏在隐式 UNSAFE 后面的所有权 / 借用问题挖出来。然后才是真实的 build.log。

#### 收集编译错误

```bash
# <BUILD_CMD> 来自 .bsc-project.md。整 src 跑一遍输出 build.log。
cd <PROJECT>
: > build.log
for f in <MIGRATED>/*.c; do
    <BUILD_CMD> "$f" >> build.log 2>&1
done

# collect-files.py 按文件聚合并分类，分类口径已对齐 parse-warnings.py
python3 skills/bsc-migrate-workflow/scripts/collect-files.py build.log
```

输出示例（lighttpd 实测）：

```
共 66 个文件，1007 个错误，2 个告警
文件列表（按告警数量排序）：
  src/http_kv.h: 208 个（type-mismatch:208）
  src/chunk.c: 19 个（type-mismatch:19）
  src/keyvalue.c: 19 个（type-mismatch:19）
  ...
```

> 实测印证了"先修头文件"策略：1 个头文件（`src/http_kv.h`）的 208 个错误约占总数 21%，把它修好下游绝大多数 .c 错误会自动消失。

### 阶段 5：清理告警（并行）

> **前提**：阶段 2 已完成。头文件接口正确时，文件间告警才相互独立。

#### 主 Agent 调度策略

1. 按告警数降序排，告警多的文件优先（关键路径）
2. 每个文件派一个 sub-agent（Claude Code 里用 `Agent` 工具的 `general-purpose` 类型）
3. **Sub-agent 只改代码，不跑编译**；主 Agent 全部完成后统一编译验证
4. 同一时刻一个文件只允许一个 sub-agent 修改

#### Sub-agent 提示词模板

```text
修复 <file_path> 的所有 BSC 告警。

参考的 skill：
- bsc-clean-warnings：告警分类与修复优先级
- bsc-borrowing：借用规则
- bsc-type-cast：宏转换规则

约束：
1. 只改这一个文件
2. 不改任何头文件（阶段 2 已校正）
3. 不要执行编译
4. 完成后用 markdown 列出每处修改
```

#### Sub-agent 内部修复顺序

| 顺序 | 类别 | 常用工具 |
|---|---|---|
| 1 | type-mismatch | `TO_OWNED` / `FROM_OWNED` / `GET_BORROW_FROM_PTR`；`BORROW`→裸用 `UNSAFE { (T *)b }` + 注释 |
| 2 | ownership（use-after-move / leak） | 调整顺序；补 `SAFE_FREE`；先存临时变量再消耗 |
| 3 | borrow（冲突） | 缩小借用作用域；必要时克隆 |
| 4 | nullable | 加 null check；或确认非空后用 `NONNULL` |
| 5 | init | 显式初始化；必要时 `__assume_initialized` |
| 6 | safe-zone | `UNSAFE { … }` 包裹，**必须写注释**（理由 + 安全论证），见 CLAUDE.md §5 |

#### 并行可行性

| 场景 | 并行？ |
|---|---|
| 文件互相独立 | ✅ |
| 共享头文件，但本阶段只改 .c | ✅ |
| 文件互相 `#include` 且需要同步修改 .c | ⚠️ 串行 |
| 多个 sub-agent 改同一文件 | ❌ 禁止 |

详细告警分类与单类修法见 [bsc-clean-warnings]。

### 阶段 6：验证（双编译器）

**必须同时通过 stdc 和 BSC 两条编译。**

```bash
# 1. 标准 C：宏全部展开为空时仍是合法 C
#    用项目的常规 gcc/clang 构建（cmake/meson/Make 都行）；不要带 -x bsc。
cd <PROJECT>
<STDC_BUILD_CMD>            # 例：cmake --build build-cmake -j4
                            # 例：gcc -DHAVE_CONFIG_H -Ibuild-cmake/build -Isrc -c src/*.c

# 2. BSC：宏展开为修饰词时符合所有权/借用规则
: > build2.log
for f in <MIGRATED>/*.c; do
    <BUILD_CMD> "$f" >> build2.log 2>&1
done

# 3. 剩余告警分类
python3 skills/bsc-clean-warnings/scripts/parse-warnings.py build2.log

# 4. 功能测试（沿用项目原有的测试入口）
<TEST_CMD>                  # 例：ctest --test-dir build-cmake
                            # 例：make check
```

#### 为什么必须双编译

| 编译器 | 验证什么 | 漏掉的代价 |
|---|---|---|
| gcc/clang（宏为空） | 代码仍是合法 C | 项目无法用标准 C 工具链构建/被静态分析 |
| bsc（宏为修饰词） | 所有权/借用/安全区规则全过 | 迁移可能根本没起作用（宏被误删等） |

---

## 反模式：`SAFE + UNSAFE { 整个函数体 }`

迁移时一个看起来"对"的偷懒：函数加 `SAFE` 修饰、整个 body 裹一个 `UNSAFE { ... }`，错误数立刻归零，看着挺爽。

**但这违反了 `bsc-safe-zone` 的核心规则**："UNSAFE Blocks Must Be Minimal"。整体裹的代价：
- 编译器对该函数的 90% 操作不再做所有权 / 借用 / 安全区检查
- 跟普通 C 函数没两样，BSC 价值清零
- 后续 code review 时无法定位到具体的不安全点

正确做法：先按**全 SAFE** 写函数体，撞到具体诊断再单点豁免——`UNSAFE(expr)` 表达式（一行）或 `UNSAFE { stmt; }` 单语句块。最终 UNSAFE 应当点状分布在 3–5 处具体位置，每处都对应一个可解释的 BSC 限制（libc 调用、layout cast、enum 转换等）。

lighttpd 真实案例：`http_kv.c` 第一版整体裹 25 行 UNSAFE，重写后只剩 4 处点状 UNSAFE 约 4 行，错误数相同（997 → 997），但 90% 代码恢复了 BSC 检查。

## 已知编译器 Bug（迁移中必踩，会引起 double-free 或返回值错误）

### Bug 1：`if/while/for/switch` 条件里直接消耗 `OWNED`，move-tracking 失效

```c
// 危险：double free
if (consume(owned_value) == 1) { ... }
// owned_value 被认为还存活，后续作用域结束又会析构

// 安全：拆成临时变量
int r = consume(owned_value);
if (r == 1) { ... }
```

**症状**：`free(): double free detected in tcache 2`

**触发**：`if/while/for/switch` 的控制表达式里调用了消耗 `OWNED` 参数的函数。

### Bug 2：`OWNED` 局部变量的析构在 `return` 借用读取之前执行

```c
// 危险：返回值错误
SAFE bool check(const T *BORROW a) {
    T local = make();
    return helper(a, &BSC_CONST local);   // local 已被析构
}

// 安全：先求值，再 return
SAFE bool check(const T *BORROW a) {
    T local = make();
    bool r = helper(a, &BSC_CONST local);
    return r;
}
```

**症状**：返回值错误；插入一句无关 `printf(...)` 后"自愈"——典型悬空借用读取。

**触发**：函数有 `OWNED` 局部变量，`return` 表达式通过借用读取该变量，被调函数实际解引用了借用。

> ⚠️ 取局部变量借用**只能**写 `&BSC_CONST local` / `&MUT local`，不要走 `GET_BORROW_FROM_PTR(T, &local)`——后者经裸指针中转，会断掉借用 checker 的跟踪。BORROW↔BORROW 类型不一致时用 `BORROW_CAST(T, b)`，同样不要绕 raw。

---

## 已知限制：C 二级指针 release 接口在 bep-preserving 阶段无干净改法

C 习语 `void release(T **pp) { free(*pp); *pp = NULL; }` 在 BSC 里**没有保持 bep（原 C 源码）签名不变**的等价写法。实测：

| 试图保留二级指针签名的写法 | 实测结果 |
|---|---|
| `SAFE void release(T *OWNED *pp)` + SAFE caller `release(&c)` | ❌ `'&' operator is forbidden in the safe zone`（raw outer + safe zone） |
| 同上 + caller 包 `UNSAFE { release(&c); }` | ❌ `memory leak of value: 'c'`（UNSAFE 块对 BSC ownership-analysis 不透明） |
| `SAFE void release(T *OWNED NULLABLE *BORROW pp)` 内直写 `SAFE_FREE(*pp)` | ❌ `_Borrow type does not allow move ownership`（直接 move-out 借用槽被拒） |
| 同上但函数体用 `SAFE_SWAP_PTR(pp, &MUT NULL_tmp); SAFE_FREE(NULL_tmp);` | ✅ 编译过，**但签名仍跟 bep 不同**（caller 需要写 `release(&MUT c)` 而非 `release(&c)`，BSC 借用语法） |

> 注意 `SAFE_SWAP_PTR` 在 `common/bsc_compat.h` 已经支持 OWNED 槽（参数类型 `T *OWNED NULLABLE *BORROW NONNULL`），能让"通过 *BORROW 释放对方 OWNED 槽"在 SAFE 区合法。技术上**可以**保持二级指针签名做 release——但调用语法必须改 BSC 化，bep 严格意义上仍变了。

### 迁移策略（项目政策）

撞到 C 二级指针 release / reset / "释放并置 NULL" 接口时：

1. **不要在阶段 1（bep-preserving 翻译）里硬改**。任何能编过 BSC 的写法都至少改动调用现场语法（`&c` → `&MUT c`、外层加 BORROW 等），不存在严格 bep 保留方案。
2. **找用户对话**确认这处接口是否可以延后再改、改的优先级、是否有外部调用方约束（共享库、跨模块 ABI、回调注册等）。
3. **记录为阶段 2 任务**（接口设计调整阶段，可以打破 bep）。阶段 2 有两种推荐改法：
   - **首选——改成一级 OWNED 入参**：`SAFE void release(T *OWNED NULLABLE p)`（C `free` 的字面对应）。调用方 `release(c);` 后 BSC 单函数内 move-tracking 自动接管 use-after-free 检查——比 C 运行时 `*pp = NULL` 强。**前提是**调用链下游不依赖"运行时检查 c 是否被释放"——BSC move-state 是单函数内分析，**不跨函数**。
   - **次选——保留二级指针 + `SAFE_SWAP_PTR` 释放**：`SAFE void release(T *OWNED NULLABLE *BORROW pp)`，函数体用 `SAFE_SWAP_PTR(pp, &MUT NULL_tmp); SAFE_FREE(NULL_tmp);`。适合"调用链下游需要靠 NULL 值判断已释放"的场景（跨函数边界 BSC 不传 moved 状态，必须靠运行时 NULL）。
4. **阶段 1 期间的占位**：保留原 C 签名 + 函数体整段 UNSAFE 包裹 + 头部 TODO 注释指向阶段 2 ticket。违反"UNSAFE 等级阶梯"，但**只在这条政策下被允许**作为临时态。

> 这条政策覆盖所有"C 二级指针修改调用方 OWNED 槽"接口：release、reset、reassign、init-into-slot 等。

> 一级签名 vs 二级签名的选择关键在**跨函数 release 状态传递**：单函数内用一级即可（move-tracking 给你最严格的静态保护）；跨函数需要让上游知道"已释放"时必须二级 + `SAFE_SWAP_PTR` 把 NULL 写进槽。

---

## Common Mistakes

| 错误 | 现象 | 修法 |
|---|---|---|
| 源码直接写 `_Owned`/`_Borrow`/`nullptr` | stdc 编译失败 | 用宏：`OWNED`/`BORROW`/`VOS_NULL_PTR` |
| 头文件函数漏 `SAFE` | 调用方报 "calling unsafe function" | 头文件每个函数（含函数指针 typedef）加 `SAFE` |
| 直接调 `malloc`/`free` | 违反项目约束 | `SAFE_MEMALLOC(T)` / `SAFE_FREE(p)` |
| 跳过 stdc 验证 | 标准 C 工具链坏掉 | 阶段 6 双编译，缺一不可 |
| Sub-agent 自己跑编译 | 并发污染、告警归因混乱 | 只主 Agent 编译 |
| 跳过阶段 2 直接清告警 | 告警在文件间反复横跳 | 头文件错时下游告警是症状不是根因 |
| Bug 1 / Bug 2 模式 | double-free 或返回值错 | 拆临时变量 |

---

## 何时**不**用本 skill

- 单文件、单行修改：直接改
- 非 BSC 迁移（如纯 C 重构）：用普通 C 工具
- 只是想理解某个语言特性：读 [bsc-overview]、[bsc-borrowing]、[bsc-safe-zone]

---

## 实战参照

[`assets/lighttpd-validation.md`](assets/lighttpd-validation.md) —— 在 lighttpd 1.4 上跑完 6 阶段流程的实测记录，含每个阶段的实际命令、输出、踩到的 3 个脚本 bug 与 5 处文档差距、修复结论。新项目上手前可对照它的"占位符 → 项目变量"表先填好自己的版本。

[bsc-overview]: ../bsc-overview/SKILL.md
[bsc-safe-zone]: ../bsc-safe-zone/SKILL.md
