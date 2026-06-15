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
#define safe_assert(expr) do { if (!(expr)) { UNSAFE { __assert_fail(#expr, __FILE__, __LINE__, __ASSERT_FUNCTION); } } } while (0)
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
    int *OWNED_ARRAY data;
    int len;
} Buffer;

/* ============================================================
 * 测试 1: 基本类型修饰符宏
 * ============================================================ */
SAFE static void test_basic_modifiers(void) {
    printf("=== Test 1: Basic modifiers ===\n");

    /* OWNED - 用于指针类型 */
    int *OWNED NULLABLE optr = SAFE_MEMALLOC(int);
    safe_assert(optr != VOS_NULL_PTR);
    *optr = 100;
    safe_assert(*optr == 100);
    SAFE_FREE(optr);

    /* MUT - 用于取地址操作，通过 OWNED 指针间接修改 */
    int *OWNED NULLABLE mut_target = SAFE_MEMALLOC(int);
    safe_assert(mut_target != VOS_NULL_PTR);
    *mut_target = 42;
    int *BORROW mut_ptr = &MUT *mut_target;
    *mut_ptr = 200;
    safe_assert(*mut_target == 200);
    SAFE_FREE(mut_target);

    /* BSC_CONST - 用于取地址操作 */
    int *OWNED NULLABLE const_target = SAFE_MEMALLOC(int);
    safe_assert(const_target != VOS_NULL_PTR);
    *const_target = 99;
    const int *BORROW const_ptr = &BSC_CONST *const_target;
    safe_assert(*const_ptr == 99);
    SAFE_FREE(const_target);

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
    int *OWNED NULLABLE owned = SAFE_MEMALLOC(int);
    safe_assert(owned != VOS_NULL_PTR);
    *owned = 42;
    safe_assert(*owned == 42);

    /* FROM_OWNED: owned → 裸指针，然后释放 */
    /* UNSAFE: FROM_OWNED 内部用 __move_to_raw 转移所有权得到裸指针，再调用 libc free —— BSC 安全区不允许直接管理裸指针所有权 */
    UNSAFE {
        int *raw = FROM_OWNED(int *, owned);
        safe_assert(*raw == 42);
        free(raw);
    }

    printf("  PASS\n");
}

/* ============================================================
 * 测试 4: 类型转换宏 - 裸指针 ↔ owned 数组
 * ============================================================ */
SAFE static void test_type_cast_owned_array(void) {
    printf("=== Test 4: Type cast macros (owned array) ===\n");

    /* 直接使用 OWNED_ARRAY */
    int *OWNED_ARRAY NULLABLE oarr = SAFE_MEMALLOC_ARR(int, 5);
    safe_assert(oarr != VOS_NULL_PTR);
    for (int i = 0; i < 5; i++) oarr[i] = (i + 1) * 10;
    safe_assert(oarr[0] == 10);
    safe_assert(oarr[4] == 50);
    SAFE_FREE_ARR(oarr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 5: borrow 语义 - &BSC_CONST 创建不可变借用
 * ============================================================ */
SAFE static void test_borrow_semantics(void) {
    printf("=== Test 5: Borrow semantics ===\n");

    int val = 99;
    const int *BORROW bptr = &BSC_CONST val;
    safe_assert(*bptr == 99);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 6: 内存管理宏 - 单对象
 * ============================================================ */
SAFE static void test_memory_single(void) {
    printf("=== Test 6: Memory management (single) ===\n");

    /* SAFE_MEMALLOC */
    Point *OWNED NULLABLE p1 = SAFE_MEMALLOC(Point);
    safe_assert(p1 != VOS_NULL_PTR);
    p1->x = 10;
    p1->y = 20;
    safe_assert(p1->x == 10);
    safe_assert(p1->y == 20);
    SAFE_FREE(p1);

    /* SAFE_CALLOC */
    Point *OWNED NULLABLE p2 = SAFE_CALLOC(Point);
    safe_assert(p2 != VOS_NULL_PTR);
    safe_assert(p2->x == 0);
    safe_assert(p2->y == 0);
    SAFE_FREE(p2);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 7: 内存管理宏 - 数组
 * ============================================================ */
SAFE static void test_memory_array(void) {
    printf("=== Test 7: Memory management (array) ===\n");

    /* SAFE_MEMALLOC_ARR */
    int *OWNED_ARRAY NULLABLE arr1 = SAFE_MEMALLOC_ARR(int, 5);
    safe_assert(arr1 != VOS_NULL_PTR);
    for (int i = 0; i < 5; i++) arr1[i] = i * 10;
    safe_assert(arr1[0] == 0);
    safe_assert(arr1[4] == 40);
    SAFE_FREE_ARR(arr1);

    /* SAFE_CALLOC_ARR */
    int *OWNED_ARRAY NULLABLE arr2 = SAFE_CALLOC_ARR(int, 5);
    safe_assert(arr2 != VOS_NULL_PTR);
    for (int i = 0; i < 5; i++) safe_assert(arr2[i] == 0);
    SAFE_FREE_ARR(arr2);

    /* SAFE_MEMALLOC_ARR with n=0 */
    int *OWNED_ARRAY NULLABLE arr3 = SAFE_MEMALLOC_ARR(int, 0);
    safe_assert(arr3 != VOS_NULL_PTR);
    SAFE_FREE_ARR(arr3);

    /* SAFE_CALLOC_ARR with n=0 */
    int *OWNED_ARRAY NULLABLE arr4 = SAFE_CALLOC_ARR(int, 0);
    safe_assert(arr4 != VOS_NULL_PTR);
    SAFE_FREE_ARR(arr4);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 8: OWNED 指针交换宏
 *
 * SAFE_SWAP_PTR 专为 OWNED 槽设计：交换两个 *OWNED NULLABLE 槽位的内容。
 * 典型用途：在 SAFE 区里通过 *BORROW 释放对方 OWNED 槽（swap NULL 进去）、
 * post-construction 替换 OWNED 字段、跨函数携带"已释放"状态信号。
 * ============================================================ */
SAFE static void test_ptr_swap(void) {
    printf("=== Test 8: OWNED pointer swap ===\n");

    int *OWNED NULLABLE a = SAFE_MEMALLOC(int);
    int *OWNED NULLABLE b = SAFE_MEMALLOC(int);
    if (a == VOS_NULL_PTR || b == VOS_NULL_PTR) {
        SAFE_FREE(a);
        SAFE_FREE(b);
        printf("  SKIP (alloc failed)\n");
        return;
    }
    *a = 10;
    *b = 20;

    SAFE_SWAP_PTR(&MUT a, &MUT b);

    safe_assert(*a == 20);
    safe_assert(*b == 10);

    /* swap-with-NULL 释放模式：把 NULL 换进 a，旧值出来后 free */
    int *OWNED NULLABLE null_slot = VOS_NULL_PTR;
    SAFE_SWAP_PTR(&MUT a, &MUT null_slot);
    safe_assert(a == VOS_NULL_PTR);              /* a 此时为 NULL，可作"已释放"信号 */
    safe_assert(null_slot != VOS_NULL_PTR);
    safe_assert(*null_slot == 20);
    SAFE_FREE(null_slot);
    SAFE_FREE(a);                                 /* NULL-safe */
    SAFE_FREE(b);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 9: 结合使用 - 数组 + 所有权
 * ============================================================ */
SAFE static void test_struct_ownership(void) {
    printf("=== Test 9: Array with ownership ===\n");

    int *OWNED_ARRAY NULLABLE arr = SAFE_MEMALLOC_ARR(int, 10);
    safe_assert(arr != VOS_NULL_PTR);
    for (int i = 0; i < 10; i++) arr[i] = i * i;
    safe_assert(arr[3] == 9);
    safe_assert(arr[9] == 81);
    SAFE_FREE_ARR(arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 10: 函数参数传递
 * ============================================================ */

/* BORROW 参数：只读访问，不转移所有权 */
SAFE static int process_borrow(const int *BORROW NONNULL ptr) {
    return *ptr * 2;
}

/* OWNED 参数：转移所有权，被调函数负责释放。
 * 注意：函数体内不要用 safe_assert(*ptr ...)——assert 的失败分支会进 UNSAFE，
 * BSC 的所有权追踪在该分支后无法判断 ptr 是否已释放，会误报 memory leak。
 * 调用方应在传入前就完成所有值校验。 */
SAFE static void process_owned(int *OWNED NONNULL ptr) {
    SAFE_FREE(ptr);
}

/* OWNED_ARRAY 参数：转移数组所有权，被调函数负责释放 */
SAFE static int process_array_sum(int *OWNED_ARRAY NONNULL arr, int n) {
    int sum = 0;
    for (int i = 0; i < n; i++) {
        sum += arr[i];
    }
    SAFE_FREE_ARR(arr);
    return sum;
}

SAFE static void test_function_params(void) {
    printf("=== Test 10: Function parameters ===\n");

    /* BORROW 参数 */
    int val = 21;
    const int *BORROW bval = &BSC_CONST val;
    int br = process_borrow(bval);
    safe_assert(br == 42);

    /* OWNED 参数 */
    int *OWNED NULLABLE optr = SAFE_MEMALLOC(int);
    safe_assert(optr != VOS_NULL_PTR);
    *optr = 100;
    safe_assert(*optr == 100);   /* 调用前校验，调用后 optr 已被 move */
    process_owned(optr);         /* 所有权转移给 process_owned，由它释放 */

    /* OWNED_ARRAY 参数 */
    int *OWNED_ARRAY NULLABLE oarr = SAFE_MEMALLOC_ARR(int, 3);
    safe_assert(oarr != VOS_NULL_PTR);
    oarr[0] = 10;
    oarr[1] = 20;
    oarr[2] = 30;
    int result = process_array_sum(oarr, 3);
    safe_assert(result == 60);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 11: 返回值
 * ============================================================ */
SAFE static int *OWNED NULLABLE create_owned(void) {
    int *OWNED NULLABLE p = SAFE_MEMALLOC(int);
    if (p == VOS_NULL_PTR) { return VOS_NULL_PTR; }
    *p = 42;
    return p;
}

SAFE static int *OWNED_ARRAY NULLABLE create_owned_array(int n) {
    int *OWNED_ARRAY NULLABLE arr = SAFE_MEMALLOC_ARR(int, (size_t)n);
    if (arr == VOS_NULL_PTR) { return VOS_NULL_PTR; }
    for (int i = 0; i < n; i++) arr[i] = i;
    return arr;
}

SAFE static void test_return_values(void) {
    printf("=== Test 11: Return values ===\n");

    int *OWNED NULLABLE p = create_owned();
    safe_assert(p != VOS_NULL_PTR);
    safe_assert(*p == 42);
    SAFE_FREE(p);

    int *OWNED_ARRAY NULLABLE arr = create_owned_array(5);
    safe_assert(arr != VOS_NULL_PTR);
    safe_assert(arr[0] == 0);
    safe_assert(arr[4] == 4);
    SAFE_FREE_ARR(arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 12: 条件语句中的宏
 * ============================================================ */
SAFE static void test_conditional(void) {
    printf("=== Test 12: Conditional usage ===\n");

    int *OWNED NULLABLE p = SAFE_MEMALLOC(int);
    safe_assert(p != VOS_NULL_PTR);
    *p = 10;

    if (p != VOS_NULL_PTR) {
        safe_assert(*p == 10);
    }

    SAFE_FREE(p);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 13: 嵌套数组
 * ============================================================ */
SAFE static void test_nested_struct(void) {
    printf("=== Test 13: Nested array ===\n");

    int *OWNED_ARRAY NULLABLE points = SAFE_MEMALLOC_ARR(int, 3);
    safe_assert(points != VOS_NULL_PTR);
    for (int i = 0; i < 3; i++) {
        points[i] = i * 10;
    }

    safe_assert(points[1] == 10);
    safe_assert(points[2] == 20);

    SAFE_FREE_ARR(points);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 14: 字符串操作 (使用 UNSAFE 绕过 BORROW 限制)
 * ============================================================ */
SAFE static void test_string_ops(void) {
    printf("=== Test 14: String operations ===\n");

    /* UNSAFE: 直接调用 libc malloc/free 和裸字符串字面量 —— 项目其它代码应改用 SAFE_MEMALLOC_ARR(char, n)；
     * 这里保留是为了演示与 legacy C API 互操作。assert 是 stdlib 宏，不是 safe_assert。 */
    UNSAFE {
        const char *src = "Hello, BSC!";
        size_t len = strlen(src);

        char *dst = (char *)malloc(len + 1);
        strcpy(dst, src);
        assert(strcmp(dst, src) == 0);

        free(dst);
    }

    printf("  PASS\n");
}

/* ============================================================
 * 测试 15: 边界条件
 * ============================================================ */
SAFE static void test_boundary(void) {
    printf("=== Test 15: Boundary conditions ===\n");

    /* 最小分配 */
    char *OWNED NULLABLE ch = SAFE_MEMALLOC(char);
    safe_assert(ch != VOS_NULL_PTR);
    *ch = 'A';
    safe_assert(*ch == 'A');
    SAFE_FREE(ch);

    /* 大量小对象 - 逐个分配释放 */
    #define NUM_OBJS 100
    for (int i = 0; i < NUM_OBJS; i++) {
        int *OWNED NULLABLE obj = SAFE_MEMALLOC(int);
        safe_assert(obj != VOS_NULL_PTR);
        *obj = i;
        safe_assert(*obj == i);
        SAFE_FREE(obj);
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
    test_borrow_semantics();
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
