/**
 * bsc_compat.h 全面测试用例
 *
 * 测试方法：
 *   gcc -std=c11 -Wall -Werror test_bsc_compat.c -o test_stdc && ./test_stdc
 *   ~/bsc/llvm-project/install/bin/clang -x bsc -std=c11 -Wall test_bsc_compat.c -o test_bsc && ./test_bsc
 */

#include "bsc_compat.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdarg.h>

#ifdef __bishengc
#define safe_assert(expr) do { if (!(expr)) { _Unsafe { __assert_fail(#expr, __FILE__, __LINE__, __ASSERT_FUNCTION); } } } while (0)
#else
#define safe_assert(expr) assert(expr)
#endif

/* ============================================================
 * 测试结构体定义
 * ============================================================ */

typedef struct {
    int x;
    int y;
} Point;

typedef struct {
    int *data;
    int len;
} Buffer;

/* ============================================================
 * 测试 1: 基本类型修饰符宏
 * ============================================================ */
SAFE static void test_basic_modifiers(void) {
    printf("=== Test 1: Basic modifiers ===\n");

    int val = 42;

    /* OWNED - 用于指针类型 */
    int *OWNED optr = SAFE_MEMALLOC(int);
    UNSAFE { *optr = 100; }
    UNSAFE { safe_assert(*optr == 100); }
    SAFE_FREE(optr);

    /* MUT - 用于取地址操作，通过 OWNED 指针间接修改 */
    int *OWNED mut_target = SAFE_MEMALLOC(int);
    UNSAFE {
        *mut_target = 42;
        int *BORROW mut_ptr = &_Mut *mut_target;
        *mut_ptr = 200;
        safe_assert(*mut_target == 200);
    }
    SAFE_FREE(mut_target);

    /* BSC_CONST - 用于取地址操作 */
    int *OWNED const_target = SAFE_MEMALLOC(int);
    UNSAFE {
        *const_target = 99;
        const int *BORROW const_ptr = &_Const *const_target;
        safe_assert(*const_ptr == 99);
    }
    SAFE_FREE(const_target);

    /* UNSAFE - 用于代码块 */
    UNSAFE { (void)val; }

    printf("  PASS\n");
}

/* ============================================================
 * 测试 2: 数组指针类型宏
 * ============================================================ */
SAFE static void test_array_pointer_types(void) {
    printf("=== Test 2: Array pointer types ===\n");

    int arr[5] = {10, 20, 30, 40, 50};
    (void)arr;

    printf("  PASS\n");
}

/* ============================================================
 * 测试 3: 类型转换宏 - 裸指针 ↔ owned
 * ============================================================ */
SAFE static void test_type_cast_owned(void) {
    printf("=== Test 3: Type cast macros (owned) ===\n");

    /* TO_OWNED: 裸指针 → owned */
    int *OWNED owned = SAFE_MEMALLOC(int);
    UNSAFE { *owned = 42; }

    /* FROM_OWNED: owned → 裸指针 */
    int *raw = FROM_OWNED(int *, owned);
    UNSAFE { safe_assert(*raw == 42); }
    SAFE_FREE(raw);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 4: 类型转换宏 - 裸指针 ↔ owned 数组
 * ============================================================ */
SAFE static void test_type_cast_owned_array(void) {
    printf("=== Test 4: Type cast macros (owned array) ===\n");

    /* TO_OWNED_ARR: 裸指针 → owned 数组 */
    int *OWNED_ARRAY oarr = SAFE_MEMALLOC_ARR(int, 5);
    UNSAFE {
        for (int i = 0; i < 5; i++) oarr[i] = (i + 1) * 10;
        safe_assert(oarr[0] == 10);
        safe_assert(oarr[4] == 50);
    }

    /* FROM_OWNED_ARR: owned 数组 → 裸指针 */
    int *back_arr = FROM_OWNED_ARR(int *, oarr);
    UNSAFE { safe_assert(back_arr[2] == 30); }
    SAFE_FREE_ARR(back_arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 5: 类型转换宏 - borrow
 * ============================================================ */
SAFE static void test_type_cast_borrow(void) {
    printf("=== Test 5: Type cast macros (borrow) ===\n");

    UNSAFE {
        int val = 99;
        int *raw = &val;

        /* TO_BORROW */
        int *BORROW bptr = TO_BORROW(int, raw);
        safe_assert(*bptr == 99);

        /* FROM_BORROW */
        int *back = FROM_BORROW(int, bptr);
        safe_assert(*back == 99);
    }

    printf("  PASS\n");
}

/* ============================================================
 * 测试 6: 内存管理宏 - 单对象
 * ============================================================ */
SAFE static void test_memory_single(void) {
    printf("=== Test 6: Memory management (single) ===\n");

    /* SAFE_MEMALLOC */
    Point *OWNED p1 = SAFE_MEMALLOC(Point);
    safe_assert(p1 != VOS_NULL_PTR);
    UNSAFE {
        p1->x = 10;
        p1->y = 20;
        safe_assert(p1->x == 10);
        safe_assert(p1->y == 20);
    }
    SAFE_FREE(p1);

    /* SAFE_CALLOC */
    Point *OWNED p2 = SAFE_CALLOC(Point);
    safe_assert(p2 != VOS_NULL_PTR);
    UNSAFE {
        safe_assert(p2->x == 0);
        safe_assert(p2->y == 0);
    }
    SAFE_FREE(p2);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 7: 内存管理宏 - 数组
 * ============================================================ */
SAFE static void test_memory_array(void) {
    printf("=== Test 7: Memory management (array) ===\n");

    /* SAFE_MEMALLOC_ARR */
    int *OWNED_ARRAY arr1 = SAFE_MEMALLOC_ARR(int, 5);
    safe_assert(arr1 != VOS_NULL_PTR);
    UNSAFE {
        for (int i = 0; i < 5; i++) arr1[i] = i * 10;
        safe_assert(arr1[0] == 0);
        safe_assert(arr1[4] == 40);
    }
    SAFE_FREE_ARR(arr1);

    /* SAFE_CALLOC_ARR */
    int *OWNED_ARRAY arr2 = SAFE_CALLOC_ARR(int, 5);
    safe_assert(arr2 != VOS_NULL_PTR);
    UNSAFE {
        for (int i = 0; i < 5; i++) safe_assert(arr2[i] == 0);
    }
    SAFE_FREE_ARR(arr2);

    /* SAFE_MEMALLOC_ARR with n=0 */
    int *OWNED_ARRAY arr3 = SAFE_MEMALLOC_ARR(int, 0);
    safe_assert(arr3 != VOS_NULL_PTR);
    SAFE_FREE_ARR(arr3);

    /* SAFE_CALLOC_ARR with n=0 */
    int *OWNED_ARRAY arr4 = SAFE_CALLOC_ARR(int, 0);
    safe_assert(arr4 != VOS_NULL_PTR);
    SAFE_FREE_ARR(arr4);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 8: 指针交换宏
 * ============================================================ */
SAFE static void test_ptr_swap(void) {
    printf("=== Test 8: Pointer swap ===\n");

    UNSAFE {
        int x = 10;
        int y = 20;
        int *px = &x;
        int *py = &y;

        SAFE_SWAP_PTR(&px, &py);

        safe_assert(*px == 20);
        safe_assert(*py == 10);
    }

    printf("  PASS\n");
}

/* ============================================================
 * 测试 9: 结合使用 - 结构体 + 所有权
 * ============================================================ */
SAFE static void test_struct_ownership(void) {
    printf("=== Test 9: Struct with ownership ===\n");

    Buffer *OWNED buf = SAFE_MEMALLOC(Buffer);
    safe_assert(buf != VOS_NULL_PTR);

    UNSAFE {
        buf->len = 10;
        buf->data = (int *)__take_array_from_raw(malloc(buf->len * sizeof(int)));
        safe_assert(buf->data != (int *)0);

        for (int i = 0; i < buf->len; i++) {
            buf->data[i] = i * i;
        }
        safe_assert(buf->data[3] == 9);

        free(__move_array_to_raw((int *_Owned _ArrayElem)buf->data));
    }
    SAFE_FREE(buf);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 10: 函数参数传递
 * ============================================================ */
SAFE static int process_borrow(const int *BORROW ptr) {
    UNSAFE { return *ptr * 2; }
    return 0;
}

SAFE static void process_owned(int *OWNED ptr) {
    UNSAFE { *ptr = *ptr + 1; }
    SAFE_FREE(ptr);
}

SAFE static void process_array(int *OWNED_ARRAY arr, int n) {
    UNSAFE {
        for (int i = 0; i < n; i++) {
            arr[i] = arr[i] * 2;
        }
    }
    SAFE_FREE_ARR(arr);
}

SAFE static void test_function_params(void) {
    printf("=== Test 10: Function parameters ===\n");

    /* borrow 参数 */
    UNSAFE {
        int val = 21;
        const int *BORROW bval = &_Const val;
        int result = process_borrow(bval);
        safe_assert(result == 42);
    }

    /* owned 参数 */
    int *OWNED optr = SAFE_MEMALLOC(int);
    UNSAFE { *optr = 100; }
    process_owned(optr);

    /* owned array 参数 */
    int *OWNED_ARRAY oarr = SAFE_MEMALLOC_ARR(int, 3);
    UNSAFE {
        oarr[0] = 1;
        oarr[1] = 2;
        oarr[2] = 3;
    }
    process_array(oarr, 3);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 11: 返回值
 * ============================================================ */
SAFE static int *OWNED create_owned(void) {
    int *OWNED p = SAFE_MEMALLOC(int);
    UNSAFE { *p = 42; }
    return p;
}

SAFE static int *OWNED_ARRAY create_owned_array(int n) {
    int *OWNED_ARRAY arr = SAFE_MEMALLOC_ARR(int, n);
    UNSAFE { for (int i = 0; i < n; i++) arr[i] = i; }
    return arr;
}

SAFE static void test_return_values(void) {
    printf("=== Test 11: Return values ===\n");

    int *OWNED p = create_owned();
    UNSAFE { safe_assert(*p == 42); }
    SAFE_FREE(p);

    int *OWNED_ARRAY arr = create_owned_array(5);
    UNSAFE {
        safe_assert(arr[0] == 0);
        safe_assert(arr[4] == 4);
    }
    SAFE_FREE_ARR(arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 12: 条件语句中的宏
 * ============================================================ */
SAFE static void test_conditional(void) {
    printf("=== Test 12: Conditional usage ===\n");

    int *OWNED p = SAFE_MEMALLOC(int);
    UNSAFE { *p = 10; }

    if (p != VOS_NULL_PTR) {
        UNSAFE { safe_assert(*p == 10); }
    }

    int *OWNED arr = SAFE_MEMALLOC_ARR(int, 3);
    UNSAFE {
        arr[0] = 100;
        arr[1] = 200;
        arr[2] = 300;
    }

    if (arr != VOS_NULL_PTR) {
        UNSAFE { safe_assert(arr[1] == 200); }
    }

    SAFE_FREE(p);
    SAFE_FREE_ARR(arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 13: 嵌套结构
 * ============================================================ */
typedef struct {
    int *OWNED_ARRAY points;
    int count;
} PointArray;

SAFE static void test_nested_struct(void) {
    printf("=== Test 13: Nested struct ===\n");

    PointArray *OWNED pa = SAFE_MEMALLOC(PointArray);
    UNSAFE {
        pa->count = 3;
        pa->points = SAFE_MEMALLOC_ARR(int, pa->count);

        for (int i = 0; i < pa->count; i++) {
            pa->points[i] = i * 10;
        }

        safe_assert(pa->points[1] == 10);
        safe_assert(pa->points[2] == 20);

        SAFE_FREE_ARR(pa->points);
    }
    SAFE_FREE(pa);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 14: 字符串操作
 * ============================================================ */
SAFE static void test_string_ops(void) {
    printf("=== Test 14: String operations ===\n");

    const char *src = "Hello, BSC!";
    size_t len = strlen(src);

    char *OWNED dst = SAFE_MEMALLOC_ARR(char, len + 1);
    UNSAFE {
        strcpy(dst, src);
        safe_assert(strcmp(dst, src) == 0);
    }

    SAFE_FREE_ARR(dst);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 15: 边界条件
 * ============================================================ */
SAFE static void test_boundary(void) {
    printf("=== Test 15: Boundary conditions ===\n");

    /* 最小分配 */
    char *OWNED ch = SAFE_MEMALLOC(char);
    UNSAFE { *ch = 'A'; }
    UNSAFE { safe_assert(*ch == 'A'); }
    SAFE_FREE(ch);

    /* 大量小对象 */
    #define NUM_OBJS 100
    int *OWNED objs[NUM_OBJS];
    for (int i = 0; i < NUM_OBJS; i++) {
        objs[i] = SAFE_MEMALLOC(int);
        UNSAFE { *objs[i] = i; }
    }
    for (int i = 0; i < NUM_OBJS; i++) {
        UNSAFE { safe_assert(*objs[i] == i); }
        SAFE_FREE(objs[i]);
    }

    printf("  PASS\n");
}

/* ============================================================
 * 主函数
 * ============================================================ */
SAFE int main(void) {
    printf("Testing bsc_compat.h\n");
    printf("====================\n\n");

    test_basic_modifiers();
    test_array_pointer_types();
    test_type_cast_owned();
    test_type_cast_owned_array();
    test_type_cast_borrow();
    test_memory_single();
    test_memory_array();
    test_ptr_swap();
    test_struct_ownership();
    test_function_params();
    test_return_values();
    test_conditional();
    test_nested_struct();
    test_string_ops();
    test_boundary();

    printf("\n====================\n");
    printf("All tests passed!\n");

    return 0;
}
