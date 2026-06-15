# C 二级指针 release 接口的迁移政策

> 抽自 `bsc-migrate-workflow`。覆盖所有"C 二级指针修改调用方 OWNED 槽"接口：release、reset、reassign、init-into-slot 等。

## 问题陈述

C 习语 `void release(T **pp) { free(*pp); *pp = NULL; }` 在 BSC 里**没有保持 bep（原 C 源码）签名不变**的等价写法。

## 实测对照表

| 试图保留二级指针签名的写法 | 实测结果 |
|---|---|
| `SAFE void release(T *OWNED *pp)` + SAFE caller `release(&c)` | `'&' operator is forbidden in the safe zone`（raw outer + safe zone） |
| 同上 + caller 包 `UNSAFE { release(&c); }` | `memory leak of value: 'c'`（UNSAFE 块对 BSC ownership-analysis 不透明） |
| `SAFE void release(T *OWNED NULLABLE *BORROW pp)` 内直写 `SAFE_FREE(*pp)` | `_Borrow type does not allow move ownership`（直接 move-out 借用槽被拒） |
| 同上但函数体用 `SAFE_SWAP_PTR(pp, &MUT NULL_tmp); SAFE_FREE(NULL_tmp);` | 编译过，**但签名仍跟 bep 不同**（caller 需要写 `release(&MUT c)` 而非 `release(&c)`） |

> 注：`SAFE_SWAP_PTR`（参数类型 `T *OWNED NULLABLE *BORROW NONNULL`）能让"通过 `*BORROW` 释放对方 OWNED 槽"在 SAFE 区合法。技术上**可以**保持二级指针签名做 release——但调用语法必须改 BSC 化，bep 严格意义上仍变了。

## 迁移政策（项目政策）

撞到这类接口时：

### 1. 阶段 1（bep-preserving 翻译）：不要硬改

任何能编过 BSC 的写法都至少改动调用现场语法（`&c` → `&MUT c`、外层加 BORROW 等），不存在严格 bep 保留方案。

### 2. 找用户对话

确认这处接口：

- 是否可以延后再改；
- 改的优先级；
- 是否有外部调用方约束（共享库、跨模块 ABI、回调注册等）。

### 3. 记录为阶段 2 任务（接口设计调整阶段，可以打破 bep）

阶段 2 有两种推荐改法：

**首选——改成一级 OWNED 入参**：

```c
SAFE void release(T *OWNED NULLABLE p);  // C `free` 的字面对应
```

调用方 `release(c);` 后 BSC 单函数内 move-tracking 自动接管 use-after-free 检查——比 C 运行时 `*pp = NULL` 强。

**前提**：调用链下游不依赖"运行时检查 c 是否被释放"——BSC move-state 是单函数内分析，**不跨函数**。

**次选——保留二级指针 + `SAFE_SWAP_PTR` 释放**：

```c
SAFE void release(T *OWNED NULLABLE *BORROW pp) {
    T *OWNED NULLABLE tmp = VOS_NULL_PTR;
    SAFE_SWAP_PTR(pp, &MUT tmp);
    SAFE_FREE(tmp);
}
```

适合"调用链下游需要靠 NULL 值判断已释放"的场景（跨函数边界 BSC 不传 moved 状态，必须靠运行时 NULL）。

### 4. 阶段 1 期间的占位

保留原 C 签名 + 函数体整段 UNSAFE 包裹 + 头部 TODO 注释指向阶段 2 ticket。

违反"UNSAFE 等级阶梯"，但**只在这条政策下被允许**作为临时态。

## 一级 vs 二级签名的决策关键

**跨函数 release 状态传递**：

- **单函数内**用一级即可（move-tracking 给你最严格的静态保护）；
- **跨函数**需要让上游知道"已释放"时，必须二级 + `SAFE_SWAP_PTR` 把 NULL 写进槽。
