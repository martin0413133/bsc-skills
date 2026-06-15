/**
 * BSC 兼容层 - 支持双编译器（标准 C 和 BSC）
 *
 * 在标准 C 下，所有 BSC 关键字和宏展开为空
 * 在 BSC 下，展开为实际的修饰词
 *
 * 设计原则：
 *   - 内存管理使用泛型函数，声明为 SAFE，实现使用 UNSAFE
 *   - 类型安全由编译器保证
 *   - 不依赖 bishengc_safety.hbs，独立实现
 */

#ifndef BSC_COMPAT_H
#define BSC_COMPAT_H

#include <stdlib.h>
#include <stdint.h>

#ifdef __bishengc

/* BSC 模式 - 关键字定义 */
#define BORROW _Borrow
#define OWNED _Owned
#define BSC_CONST _Const
#define MUT _Mut
#define SAFE _Safe
#define UNSAFE _Unsafe
#define VOS_NULL_PTR nullptr
#define NULLABLE _Nullable
#define NONNULL _Nonnull

/* 数组指针类型限定符 */
#define OWNED_ARRAY     _Owned _ArrayElem
#define BORROW_ARRAY    _Borrow _ArrayElem

/* 类型转换宏 - 裸指针 ↔ owned */
#define TO_OWNED(T, p)             __take_from_raw(p)
#define FROM_OWNED(T, p)           __move_to_raw(p)

/* 类型转换宏 - 裸指针 ↔ owned 数组 */
#define TO_OWNED_ARR(T, p)         __take_array_from_raw(p)
#define FROM_OWNED_ARR(T, p)       __move_array_to_raw(p)

/* 类型转换宏 - 裸指针 → borrow
 *
 * T 为**完整指针类型**，包含 `*` 和任何 cv-限定符：
 *   GET_BORROW_FROM_PTR(const char *, p)  →  _Unsafe((const char * _Borrow)p)
 *   GET_BORROW_FROM_PTR(int *,        p)  →  _Unsafe((int * _Borrow)p)
 *
 * 实测: 在 _Safe 区把 raw -> _Borrow 既不能用 (T*)p 隐式过去，也不能只用
 * _Unsafe((T*)p) —— cast 必须显式落到 `T _Borrow` 上，且必须被 _Unsafe 包住。
 *  - _Unsafe((T _Borrow)p)  ✅
 *  - _Unsafe { (T _Borrow)p }  ✅
 *  - (T _Borrow)p           ❌ "conversion ... forbidden in the safe zone"
 *  - _Unsafe((T)p) 赋给 _Borrow 变量  ❌ 同上
 *
 * ⚠️ **只在输入是真正的裸指针时用**。如果你手头是局部变量 (`&local`)
 * 或已经持有 `BORROW`，**不要**绕路 raw —— 走 `&MUT local` / `&BSC_CONST local`
 * 或 `BORROW_CAST` 才能让 borrow checker 继续跟踪生命周期。把局部 `&local`
 * 灌进 GET_BORROW_FROM_PTR，会丢掉编译器对该局部的活性追踪，等价于人工
 * 切断借用链。
 *
 * 注意：BORROW → 裸指针 没有对应宏，必须显式 UNSAFE { (T)b } 并写注释说明原因。 */
#define GET_BORROW_FROM_PTR(T, p)            _Unsafe((T _Borrow)(p))

/* 类型转换宏 - borrow → borrow（变更指向类型，保留借用链）
 *
 * T 为**完整指针类型**，包含 `*` 和任何 cv-限定符，**不**含 `_Borrow`。
 *   BORROW_CAST(struct base *, b)        →  _Unsafe((struct base * _Borrow)b)
 *   BORROW_CAST(const buffer *, b)       →  _Unsafe((const buffer * _Borrow)b)
 *
 * 与 GET_BORROW_FROM_PTR 的关键区别：
 *   - GET_BORROW_FROM_PTR：输入是**裸指针**（无生命周期），结果借用没有
 *     有意义的来源对象，借用 checker 无从跟踪。
 *   - BORROW_CAST：输入是**已有借用**（已绑定到某个 place），cast 只改变
 *     pointee 类型，借用 checker 仍能把输出借用挂到同一个 place 上跟踪。
 *
 * 何时用：BORROW ↔ BORROW 类型不一致的报错（`err_borrow_qualcheck_incompatible`
 * "incompatible _Borrow types"），例如 `void *BORROW` ↔ `T *BORROW`、
 * struct 上下行 reinterpret cast、layout-compat 兄弟 struct 等。
 *
 * 何时**不要**用：
 *   - 拿局部变量地址 —— 直接 `&MUT local` / `&BSC_CONST local`，根本不需要 cast。
 *   - 输入是裸指针 —— 用 GET_BORROW_FROM_PTR（明确接受借用链断裂）。 */
#define BORROW_CAST(T, b)                    _Unsafe((T _Borrow)(b))

/* 标准库函数二次安全声明
 * 全部标 NONNULL：libc 这些函数传入 NULL 是未定义行为，调用方必须保证非空。 */
SAFE size_t strlen(const char *BORROW NONNULL s);
SAFE char *NONNULL strcpy(char *BORROW NONNULL dst, const char *BORROW NONNULL src);
SAFE int strcmp(const char *BORROW NONNULL s1, const char *BORROW NONNULL s2);
SAFE int printf(const char *BORROW NONNULL __fmt, ...) __attribute__((format(printf, 1, 2)));

/* 内存管理 - 单对象泛型函数 */
SAFE T *OWNED NULLABLE bsc_malloc<T>(void) {
    UNSAFE {
        T *addr = (T *)malloc(sizeof(T));
        if (addr == VOS_NULL_PTR) { return VOS_NULL_PTR; }
        return TO_OWNED(T *, addr);
    }
}

SAFE T *OWNED NULLABLE bsc_calloc<T>(void) {
    UNSAFE {
        T *addr = (T *)calloc(1, sizeof(T));
        if (addr == VOS_NULL_PTR) { return VOS_NULL_PTR; }
        return TO_OWNED(T *, addr);
    }
}

SAFE void bsc_free<T>(T *OWNED NULLABLE p) {
    UNSAFE {
        if (p != VOS_NULL_PTR) {
            free(FROM_OWNED(T *, p));
        }
    }
}

/* 内存管理 - 数组泛型函数 */
SAFE T *OWNED_ARRAY NULLABLE bsc_malloc_array<T>(size_t n) {
    UNSAFE {
        size_t count = (n > 0) ? n : 1;
        T *addr = (T *)malloc(count * sizeof(T));
        if (addr == VOS_NULL_PTR) { return VOS_NULL_PTR; }
        return TO_OWNED_ARR(T *, addr);
    }
}

SAFE T *OWNED_ARRAY NULLABLE bsc_calloc_array<T>(size_t n) {
    UNSAFE {
        size_t count = (n > 0) ? n : 1;
        T *addr = (T *)calloc(count, sizeof(T));
        if (addr == VOS_NULL_PTR) { return VOS_NULL_PTR; }
        return TO_OWNED_ARR(T *, addr);
    }
}

/* 调用方保证 p 非空（NONNULL）；bsc_malloc_array 返回 NULLABLE，调用方需 narrow 后再 free。
 * uintptr_t 中转：BSC 编译器在 __move_array_to_raw 带 nullability 的 OWNED_ARRAY 上
 * 无法正确剥离 OWNED，直接 (void*) cast 会报 "cannot cast _Owned _ArrayElem to void*"；
 * 经整数中转剥除所有 BSC 限定符，是已知的 workaround。 */
SAFE void bsc_free_array<T>(T *OWNED_ARRAY NONNULL p) {
    UNSAFE {
        free((void *)(uintptr_t)FROM_OWNED_ARR(T *, p));
    }
}

/* OWNED 指针交换
 *
 * **专为 OWNED 槽设计**，不覆盖裸指针、函数指针等其他指针类型。存在意义只有一个：
 * 绕开 BSC "通过 `*BORROW` 不能 move 出内层 OWNED" 的硬规则（`_Borrow type does
 * not allow move ownership`），使得 SAFE 区里能"原地释放 / 替换" borrow-到的
 * OWNED 槽。
 *
 * 工作方式：函数体内部用 `_Unsafe` 块完成 swap，对外暴露 SAFE 语义——left 的
 * OWNED 进入 right，right 的 OWNED 进入 left。所有权零变化，仅"位置"互换。
 *
 * 典型用法 1：通过 *BORROW 释放对方 OWNED 槽（swap 出 NULL 进去）
 *   SAFE void reset(struct foo *BORROW f) {
 *       struct cache *OWNED NULLABLE tmp = VOS_NULL_PTR;
 *       SAFE_SWAP_PTR(&MUT f->c, &MUT tmp);
 *       SAFE_FREE(tmp);
 *       // f->c 现已 NULL；调用方可 `if (f->c == VOS_NULL_PTR)` 检测已释放
 *   }
 *
 * 典型用法 2：post-construction 替换 OWNED 字段
 *   SAFE_SWAP_PTR(&MUT obj->name, &MUT newname);
 *   SAFE_FREE(newname);   // newname 此时持有旧 name
 *
 * 跨函数携带"已释放"状态：BSC 的 moved-state 是**单函数内**分析，跨函数边界后
 * 调用方无法仅靠 BSC 类型信息知道某个 OWNED 槽是否已被消耗——必须靠运行时的
 * NULL 值传递信号。这正是 C 风格 `*pp = NULL` 语义在 BSC 里仍然有价值的原因，
 * 本宏给出"在 SAFE 区把 NULL 写进 OWNED 槽"的合法路径。 */
SAFE void bsc_swap_ptr<T>(T *OWNED NULLABLE *BORROW NONNULL left,
                          T *OWNED NULLABLE *BORROW NONNULL right) {
    UNSAFE {
        T *OWNED NULLABLE tmp = *left;
        *left = *right;
        *right = tmp;
    }
}

/* 便捷宏 - 保持 API 兼容 */
#define SAFE_MEMALLOC(T)        bsc_malloc<T>()
#define SAFE_CALLOC(T)          bsc_calloc<T>()
#define SAFE_FREE(p)            bsc_free(p)
#define SAFE_MEMALLOC_ARR(T, n) bsc_malloc_array<T>(n)
#define SAFE_CALLOC_ARR(T, n)   bsc_calloc_array<T>(n)
#define SAFE_FREE_ARR(p)        bsc_free_array(p)
#define SAFE_SWAP_PTR(l, r)     bsc_swap_ptr(l, r)

#else
/* 标准 C 模式 - 所有宏展开为空 */
#define BORROW
#define OWNED
#define BSC_CONST
#define MUT
#define SAFE
#define UNSAFE
#define VOS_NULL_PTR NULL
#define NULLABLE
#define NONNULL

/* 数组指针类型 - 标准 C 下为空 */
#define OWNED_ARRAY
#define BORROW_ARRAY

/* 类型转换宏 - 标准 C 下为空操作 */
#define TO_OWNED(T, p)             ((T)(p))
#define FROM_OWNED(T, p)           ((T)(p))
#define TO_OWNED_ARR(T, p)         ((T)(p))
#define FROM_OWNED_ARR(T, p)       ((T)(p))
#define GET_BORROW_FROM_PTR(T, p)            ((T)(p))
#define BORROW_CAST(T, b)                    ((T)(b))

/* 内存管理宏 */
#define SAFE_MEMALLOC(T)        ((T *)malloc(sizeof(T)))
#define SAFE_CALLOC(T)          ((T *)calloc(1, sizeof(T)))
#define SAFE_FREE(p)            free((void *)(p))

/* 内存管理宏 - 数组 */
#define SAFE_MEMALLOC_ARR(T, n) ((T *)malloc(((n) ? (n) : 1) * sizeof(T)))
#define SAFE_CALLOC_ARR(T, n)   ((T *)calloc((n) ? (n) : 1, sizeof(T)))
#define SAFE_FREE_ARR(p)        free((void *)(p))

/* 指针交换 */
#define SAFE_SWAP_PTR(l, r)     do {                    \
    __typeof(*(l)) __sw_t = *(l);                       \
    *(l) = *(r);                                        \
    *(r) = __sw_t;                                      \
} while (0)

#endif /* __bishengc */

#endif /* BSC_COMPAT_H */
