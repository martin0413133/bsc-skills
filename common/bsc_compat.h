/**
 * BSC 兼容层 - 支持双编译器（标准 C 和 BSC）
 *
 * 在标准 C 下，所有 BSC 关键字和宏展开为空
 * 在 BSC 下，展开为实际的修饰词
 * 独立实现，不依赖 bishengc_safety.hbs
 */

#ifndef BSC_COMPAT_H
#define BSC_COMPAT_H

#include <stdlib.h>

#ifdef __bishengc

/* BSC 模式 */
#define BORROW _Borrow
#define OWNED _Owned
#define BSC_CONST _Const
#define MUT _Mut
#define SAFE _Safe
#define UNSAFE _Unsafe

/* 数组指针类型 */
#define OWNED_ARRAY     _Owned _ArrayElem
#define BORROW_ARRAY    _Borrow _ArrayElem
#define CONST_BORROW_ARRAY const _Borrow _ArrayElem

/* 类型转换宏 - 裸指针 ↔ owned */
#define TO_OWNED(p)             __take_from_raw(p)
#define FROM_OWNED(p)           __move_to_raw(p)

/* 类型转换宏 - 裸指针 ↔ owned 数组 */
#define TO_OWNED_ARR(p)         __take_array_from_raw(p)
#define FROM_OWNED_ARR(p)       __move_array_to_raw(p)

/* 类型转换宏 - 裸指针 ↔ borrow */
#define TO_BORROW(T, p)         ((T *)(p))
#define FROM_BORROW(T, p)       ((T *)(p))

/* 内存管理宏 - owned 指针 */
#define SAFE_MEMALLOC(T)        TO_OWNED((T *)malloc(sizeof(T)))
#define SAFE_CALLOC(T)          TO_OWNED((T *)calloc(1, sizeof(T)))
#define SAFE_FREE(p)            do {                                    \
    if (p != nullptr) {                                                 \
        UNSAFE { free(FROM_OWNED(p)); }                                 \
    }                                                                   \
} while (0)

/* 内存管理宏 - owned 数组指针 */
#define SAFE_MEMALLOC_ARR(T, n) TO_OWNED_ARR((T *)malloc(((n) ? (n) : 1) * sizeof(T)))
#define SAFE_CALLOC_ARR(T, n)   TO_OWNED_ARR((T *)calloc((n) ? (n) : 1, sizeof(T)))
#define SAFE_FREE_ARR(p)        do {                                    \
    if (p != nullptr) {                                                 \
        UNSAFE { free(FROM_OWNED_ARR(p)); }                             \
    }                                                                   \
} while (0)

#define SAFE_SWAP_ARR(l, r)     do {                                    \
    __typeof(*(l)) _tmp = *(l);                                         \
    *(l) = *(r);                                                        \
    *(r) = _tmp;                                                        \
} while (0)

#else
/* 标准 C 模式 */

#define BORROW
#define OWNED
#define BSC_CONST
#define MUT
#define SAFE
#define UNSAFE

/* 数组指针类型 - 标准 C 下为空 */
#define OWNED_ARRAY
#define BORROW_ARRAY
#define CONST_BORROW_ARRAY const

/* 类型转换宏 - 标准 C 下为空操作 */
#define TO_OWNED(p)             (p)
#define FROM_OWNED(p)           (p)
#define TO_OWNED_ARR(p)         (p)
#define FROM_OWNED_ARR(p)       (p)
#define TO_BORROW(T, p)         ((T)(p))
#define FROM_BORROW(T, p)       ((T)(p))

/* 内存管理宏 - owned 指针 */
#define SAFE_MEMALLOC(T)        ((T *)malloc(sizeof(T)))
#define SAFE_CALLOC(T)          ((T *)calloc(1, sizeof(T)))
#define SAFE_FREE(p)            free((void *)(p))

/* 内存管理宏 - owned 数组指针 */
#define SAFE_MEMALLOC_ARR(T, n) ((T *)malloc(((n) ? (n) : 1) * sizeof(T)))
#define SAFE_CALLOC_ARR(T, n)   ((T *)calloc((n) ? (n) : 1, sizeof(T)))
#define SAFE_FREE_ARR(p)        free((void *)(p))
#define SAFE_SWAP_ARR(l, r)     do {                    \
    __typeof(*(l)) __sw_t = *(l);                       \
    *(l) = *(r);                                        \
    *(r) = __sw_t;                                      \
} while (0)

#endif /* __bishengc */

#endif /* BSC_COMPAT_H */
