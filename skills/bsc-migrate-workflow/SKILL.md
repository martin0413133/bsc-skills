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
| 项目刚 setup，要确认 BSC 环境能跑 | [阶段 1：准备](#阶段-1准备) |
| 头文件刚迁过来还没校对 | [阶段 2：检查头文件](#阶段-2检查头文件) |
| 头文件校对完了，担心行为变了 | [阶段 3：对比行为](#阶段-3对比行为) |
| 想看完整告警全貌 / 给后续清理排优先级 | [阶段 4：编译收集告警](#阶段-4编译收集告警) |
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

本 skill 的 bash 示例用 `<PROJECT>` / `<BEP>` / `<MIGRATED>` / `<COMPAT>` / `<BUILD_CMD>` 五个占位符。开工前先填好：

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
- b) **Layout-compatible static struct + 一次性 `UNSAFE` cast**（推荐用于含 OWNED 字段的核心 struct 又必须存在 `static const T table[]` 的场景，lighttpd 实测通过）——完整代码示例、合法性论证、适用边界见 [assets/layout-compatible-static-table.md](assets/layout-compatible-static-table.md)；
- c) 把全局表改成函数局部 once-init（`UNSAFE static T arr[N]`）；
- d) 缩小本次迁移范围，绕开撞墙模块。

> 选项 a/b 都是**非平凡类型重设计**（新的所有权流、新的 SAFE/UNSAFE 边界）——决定前**必须**先按 [bsc-design] 走一遍设计 checklist（OWNED 字段 vs 裸指针的取舍、union 替代策略、析构器设计），不要凭直觉拍板。选项 c/d 是回避策略，不涉及类型设计，可以直接做。

[bsc-design]: ../bsc-design/SKILL.md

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

#### Sub-agent 调度（头文件 ≥ 5 个时推荐）

头文件少（1–4 个）就主 agent 串行修。**头文件多 + 每个标注错误多**时，跟阶段 5 一样派 sub-agent 并行——但**比阶段 5 多一道依赖判定**，因为头文件会 `#include` 彼此。

```bash
# 1. 先建头文件依赖图：每个 .h include 了项目内的哪些 .h
for h in <MIGRATED>/*.h; do
    echo "$h:"
    grep -oE '#include +"[^"]+\.h"' "$h" | sed 's/.*"\(.*\)".*/  \1/'
done
```

调度规则：

1. **独立头文件**（彼此不互相 include）→ 每个派一个 sub-agent，并行
2. **被多个其他头 include 的"底层" .h**（如 `buffer.h`、`base.h`） → 先单独修，等它稳定再派 sub-agent 改依赖它的上层头
3. **互相 include 的环** → 主 agent 串行手工修（sub-agent 拿不到完整视图）
4. 同一时刻一个 .h 只允许一个 sub-agent 修改

#### Sub-agent 提示词模板（头文件版）

```text
修正 <header_path> 的 BSC 标注错误。

参考的 skill：bsc-header-check（标注规则与决策树）

输入：check-header.py 对该文件的输出（粘贴在下方）
<paste check-header.py output for this file>

约束：
1. 只改这一个 .h
2. 不改任何 .c（阶段 5 才处理实现）
3. 不要执行编译
4. 不要碰其他头文件——即使发现别的 .h 也有问题，列出来交还主 agent
5. 完成后用 markdown 列出每处修改 + 引用 bsc-header-check 的具体规则
```

> 阶段 5 那条"主 agent 全部完成后统一编译验证"在阶段 2 也适用：sub-agent 修完所有 .h 后，主 agent 重跑 `check-header.py` 验收，再进阶段 3。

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

#### 何时把 build 步骤丢给 sub-agent

默认主 agent 直接跑 build 循环——足够快、context 开销小。**但**当下列条件命中时，把 build 整段丢给一个 sub-agent，让它只把汇总表回传：

| 触发条件 | 阈值 |
|---|---|
| 预计 build.log 行数 | ≥ 3000 行（每文件 ~50 行错误 × 60+ 文件） |
| 主 agent context 剩余 | < 40% |
| 同一 build 需要反复重跑 | ≥ 3 次（每轮拉一份新 log） |

Sub-agent 提示词（build 版）：

```text
跑 <PROJECT> 下的 BSC build 循环并按文件汇总错误。

步骤：
1. cd <PROJECT>
2. : > build.log
3. for f in <MIGRATED>/*.c; do <BUILD_CMD> "$f" >> build.log 2>&1; done
4. python3 skills/bsc-migrate-workflow/scripts/collect-files.py build.log

只回传：
- collect-files.py 的完整输出（文件列表 + 分类计数）
- build.log 的总行数与生成路径
- 中途失败的命令（如果有）

不要回传 build.log 原文。
```

这样主 agent 只承担"文件列表 + 计数表"这点 context，足够做阶段 5 的优先级排序与 sub-agent 派发。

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
- bsc-common-mistakes：通用陷阱（修饰词位置、union 成员访问、SAFE 区 ++/-- 返回 void 等）
  ＋已知编译器 Bug §7.6/§7.7（OWNED 在 if/while/for 条件、return 借用读取局部 OWNED）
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

## 已知编译器 Bug 与 C 二级指针政策

> 这些坑在迁移中**必踩**，但完整的诊断、reproducer、根因分析放在更合适的地方，避免本文档重复维护。

- **`OWNED` 实参在 `if`/`while`/`for`/`switch` 条件里直接消耗 → double-free**：拆成 `int r = consume(x); if (r == 1) {...}`。完整 reproducer + 适用/不适用清单见 `bsc-common-mistakes` §7.6。
- **`OWNED` 局部变量析构在 `return` 借用读取之前执行 → 返回值悄悄错**：把返回表达式先存进临时 `int r = helper(...); return r;`。完整诊断思路见 `bsc-common-mistakes` §7.7。
- **取局部变量借用只能用 `&BSC_CONST local` / `&MUT local`**，不要走 `GET_BORROW_FROM_PTR(T, &local)`——后者经裸指针中转会断掉借用 checker 跟踪。BORROW↔BORROW 类型不一致时用 `BORROW_CAST(T, b)`，同样不要绕 raw。
- **C 二级指针 release（`void release(T **pp)`）在 bep-preserving 阶段没有干净改法**：保留实测对照表、一级/二级签名权衡、项目政策（阶段 1 占位 + 阶段 2 重设计）见 [assets/double-pointer-release-policy.md](assets/double-pointer-release-policy.md)。

---

## Common Mistakes（工作流特有）

> 通用 BSC 错误（修饰词位置、`malloc` 禁用、`SAFE`/`UNSAFE` 用法等）见 `bsc-common-mistakes`；这里只列**迁移工作流特有**的陷阱。

| 错误 | 现象 | 修法 |
|---|---|---|
| 跳过 stdc 验证 | 标准 C 工具链坏掉、CI/静态分析失败 | 阶段 6 双编译，缺一不可 |
| Sub-agent 自己跑编译 | 并发污染、告警归因混乱 | 只主 Agent 编译 |
| 跳过阶段 2 直接清告警 | 告警在文件间反复横跳 | 头文件错时下游告警是症状不是根因 |
| 跳过 preflight `add-safe.py` | 错误数严重低估真实工作量 | 函数体默认 UNSAFE，必须先批量加 `SAFE` |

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
