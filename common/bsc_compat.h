/**
 * BSC 兼容层 - 支持双编译器（标准 C 和 BSC）
 *
 * 在标准 C 下，所有 BSC 关键字和宏展开为空
 * 在 BSC 下，展开为实际的修饰词
 *
 * 设计原则：
 *   - 内存管理使用泛型函数，声明为 _Safe，实现使用 _Unsafe
 *   - 类型安全由编译器保证
 *   - 不依赖 bishengc_safety.hbs，独立实现
 */

#ifndef BSC_COMPAT_H
#define BSC_COMPAT_H

#include <stdlib.h>

#ifdef __bishengc

/* BSC 模式 - 关键字定义 */
#define BORROW _Borrow
#define OWNED _Owned
#define BSC_CONST _Const
#define MUT _Mut
#define SAFE _Safe
#define UNSAFE _Unsafe
#define VOS_NULL_PTR nullptr

/* 数组指针类型限定符 */
#define OWNED_ARRAY     _Owned _ArrayElem
#define BORROW_ARRAY    _Borrow _ArrayElem

/* 类型转换宏 - 裸指针 ↔ owned */
#define TO_OWNED(T, p)             __take_from_raw(p)
#define FROM_OWNED(T, p)           __move_to_raw(p)

/* 类型转换宏 - 裸指针 ↔ owned 数组 */
#define TO_OWNED_ARR(T, p)         __take_array_from_raw(p)
#define FROM_OWNED_ARR(T, p)       __move_array_to_raw(p)

/* 类型转换宏 - 裸指针 ↔ borrow (T 为基类型，如 int) */
#define TO_BORROW(T, p)            ((T *)(p))
#define FROM_BORROW(T, p)          ((T *)(p))

/* 标准库函数二次安全声明 */
_Safe size_t strlen(const char *_Borrow s);
_Safe char *strcpy(char *_Borrow dst, const char *_Borrow src);
_Safe int strcmp(const char *_Borrow s1, const char *_Borrow s2);
_Safe int printf(const char *_Borrow __fmt, ...) __attribute__((format(printf, 1, 2)));

/* 内存管理 - 单对象泛型函数 */
_Safe T *_Owned bsc_malloc<T>(void) {
    _Unsafe {
        return (T *)__take_from_raw(malloc(sizeof(T)));
    }
}

_Safe T *_Owned bsc_calloc<T>(void) {
    _Unsafe {
        return (T *)__take_from_raw(calloc(1, sizeof(T)));
    }
}

_Safe void bsc_free<T>(T *_Owned p) {
    _Unsafe {
        free(__move_to_raw(p));
    }
}

/* 内存管理 - 数组泛型函数 */
_Safe T *_Owned _ArrayElem bsc_malloc_array<T>(size_t n) {
    _Unsafe {
        size_t count = (n > 0) ? n : 1;
        return (T *)__take_array_from_raw(malloc(count * sizeof(T)));
    }
}

_Safe T *_Owned _ArrayElem bsc_calloc_array<T>(size_t n) {
    _Unsafe {
        size_t count = (n > 0) ? n : 1;
        return (T *)__take_array_from_raw(calloc(count, sizeof(T)));
    }
}

_Safe void bsc_free_array<T>(T *_Owned _ArrayElem p) {
    _Unsafe {
        free(__move_array_to_raw(p));
    }
}

/* 指针交换 */
_Safe void bsc_swap_ptr<T>(T **_Borrow left, T **_Borrow right) {
    _Unsafe {
        T *tmp = *(T *_Nonnull)left;
        *(T *_Nonnull)left = *(T *_Nonnull)right;
        *(T *_Nonnull)right = tmp;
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

/* 数组指针类型 - 标准 C 下为空 */
#define OWNED_ARRAY
#define BORROW_ARRAY

/* 类型转换宏 - 标准 C 下为空操作 */
#define TO_OWNED(T, p)             ((T)(p))
#define FROM_OWNED(T, p)           ((T)(p))
#define TO_OWNED_ARR(T, p)         ((T)(p))
#define FROM_OWNED_ARR(T, p)       ((T)(p))
#define TO_BORROW(T, p)            ((T *)(p))
#define FROM_BORROW(T, p)          ((T *)(p))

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
