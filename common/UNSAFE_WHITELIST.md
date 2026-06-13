# UNSAFE 白名单 — BSC 不支持的场景

在 BiSheng C 中，`UNSAFE` 仅允许用于以下 BSC 语言本身不支持的场景。  
使用前必须确认当前代码确实属于以下情况之一，否则**禁止使用 `UNSAFE`**。

## BSC 不支持的场景（必须用裸指针）

| 场景 | 原因 | 解决方案 |
|------|------|---------|
| 全局变量 | `_Owned` 不能是全局变量 | 用裸指针 + `_Unsafe` |
| 二级借用 | `T *_Borrow *_Borrow` 不合法 | 用裸指针 |
| 通过二级指针释放 | `_Owned` 指针不能做指针算术 | 用裸指针 |
| owned 数组 | `_Owned` 数组元素有析构限制 | 用裸指针或 `_Owned _ArrayElem` |

## 使用规范

1. **每次使用 `UNSAFE` 时必须在注释中注明属于上述哪种场景**
2. **注释必须说明**：
   - 属于白名单中的哪个场景
   - 为什么无法使用安全替代方案
3. **不允许将 `UNSAFE` 作为捷径**来绕过本应能解决的编译错误

## 示例

```c
// GOOD — 全局变量场景，注释清晰
// UNSAFE: 全局变量不支持 _Owned
static MyStruct *_Owned g_instance = VOS_NULL_PTR;

// GOOD — 二级指针释放场景
// UNSAFE: 通过二级指针释放，BSC 不支持
void release_resource(MyStruct **pp) {
    UNSAFE {
        free(*pp);
        *pp = VOS_NULL_PTR;
    }
}

// BAD — 不属于白名单场景
SAFE void bad_example(void *p) {
    UNSAFE {  // WRONG — 无注释，且不属于白名单场景
        free(p);
    }
}
```
