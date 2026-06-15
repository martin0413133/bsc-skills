# Layout-compatible 静态表方案

> 抽自 `bsc-migrate-workflow` 阶段 1 的架构兼容性检查。
> 适用场景：核心 struct 含 `OWNED` 字段，又必须以 `static const T table[]` 形式存在（A5/A7 实测：含 `_Owned` 字段的 struct 不能作全局变量）。

## 问题

```c
/* buffer (在 buffer.h):
 *   typedef struct {
 *       char *OWNED NULLABLE ptr;
 *       uint32_t used;
 *       uint32_t size;
 *   } buffer;
 *
 * 含 OWNED 字段，不能作全局变量。
 * 但 lighttpd 有 static const buffer http_versions[] / http_methods[]
 * 这种"运行时只读、字符串常量当 ptr"的静态表，必须能编过。 */
```

## 方案

定义同 layout、无 OWNED 字段的兄弟 struct，存表用它；对外暴露 SAFE API，在边界一次性 reinterpret。

```c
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
SAFE const buffer *http_version_buf(http_version_t i) {
    UNSAFE {
        return (const buffer *)&http_versions[i];
    }
}
```

## 合法性论证

1. `char *OWNED NULLABLE` 与 `char *` 大小、对齐相同（见 `bsc-borrowing` §10），两个 struct 的字段偏移一致，reinterpret 是 layout 安全的。
2. 调用方拿到 `const buffer *` 永远不取所有权（无 `FROM_OWNED`），所以"撒谎说有 OWNED"不会触发错误的所有权追踪。
3. `UNSAFE` 限定符把"这个 cast 是有意的"声明清楚，便于审计。

## 实测背书

lighttpd 真实案例：`src/http_kv.c` 用本模式把 `static const buffer http_versions[]` / `http_methods[]` 迁通——见 [lighttpd-validation.md](lighttpd-validation.md)。

整体效果：`http_kv.h + http_kv.c` 从 223 个错误降到 0，整 src 错误数 1063 → 997（-6.2%）。

## 适用边界

只在以下条件都成立时用：

- 静态表里的指针字段实际上指向**静态生命周期数据**（字符串字面量、其他全局数组等）；
- 调用方拿到的 `const T *` 路径上**没有任何 `FROM_OWNED` 或析构调用**；
- 业务上确实不能改成"动态构造的 `OWNED` 表 + once-init"。

如果第 2 条不成立（调用方会析构），这是真实 UB，不要用本方案。
