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

/* 类型转换宏 - 裸指针 → borrow (T 为基类型，如 int)
 *
 * 实测: 在 _Safe 区把 raw -> _Borrow 既不能用 (T *)p 隐式过去，也不能只用
 * _Unsafe((T *)p) —— cast 必须显式落到 T *_Borrow 上，且必须被 _Unsafe 包住。
 *  - _Unsafe((T *_Borrow)p)  ✅
 *  - _Unsafe { (T *_Borrow)p }  ✅
 *  - (T *_Borrow)p          ❌ "conversion ... forbidden in the safe zone"
 *  - _Unsafe((T *)p) 赋给 _Borrow 变量  ❌ 同上
 *
 * 注意：BORROW → 裸指针 没有对应宏，必须显式 UNSAFE { (T *)b } 并写注释说明原因。 */
#define GET_BORROW_FROM_PTR(T, p)            _Unsafe((T *_Borrow)(p))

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

/* 指针交换
 * 外层 *BORROW NONNULL：传入的借用本身必须非空（函数解引用 left/right）。
 * 内层 *NULLABLE：被交换的两个 T* 可空，更通用——NONNULL 也能隐式适配。 */
SAFE void bsc_swap_ptr<T>(T *NULLABLE *BORROW NONNULL left,
                          T *NULLABLE *BORROW NONNULL right) {
    UNSAFE {
        T *tmp = *left;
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
#define GET_BORROW_FROM_PTR(T, p)            ((T *)(p))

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
