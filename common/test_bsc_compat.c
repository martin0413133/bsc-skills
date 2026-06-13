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
static void test_basic_modifiers(void) {
    printf("=== Test 1: Basic modifiers ===\n");

    int val = 42;

    /* BORROW */
    int *BORROW bptr = &val;
    assert(*bptr == 42);

    /* OWNED */
    int *OWNED optr = (int *)malloc(sizeof(int));
    *optr = 100;
    assert(*optr == 100);
    free(optr);

    /* BSC_CONST */
    const int *BSC_CONST cptr = &val;
    assert(*cptr == 42);

    /* MUT */
    int *MUT mptr = &val;
    *mptr = 200;
    assert(val == 200);

    /* SAFE / UNSAFE */
    SAFE int safe_func(void) { return 1; }
    (void)safe_func;
    UNSAFE { (void)val; }

    printf("  PASS\n");
}

/* ============================================================
 * 测试 2: 数组指针类型宏
 * ============================================================ */
static void test_array_pointer_types(void) {
    printf("=== Test 2: Array pointer types ===\n");

    int arr[5] = {10, 20, 30, 40, 50};

    /* OWNED_ARRAY */
    int *OWNED_ARRAY oarr = arr;
    assert(oarr[0] == 10);
    assert(oarr[4] == 50);

    /* BORROW_ARRAY */
    int *BORROW_ARRAY barr = arr;
    assert(barr[2] == 30);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 3: 类型转换宏 - 裸指针 ↔ owned
 * ============================================================ */
static void test_type_cast_owned(void) {
    printf("=== Test 3: Type cast macros (owned) ===\n");

    /* TO_OWNED: 裸指针 → owned */
    int *raw = (int *)malloc(sizeof(int));
    *raw = 42;
    int *OWNED owned = TO_OWNED(int *, raw);
    assert(*owned == 42);

    /* FROM_OWNED: owned → 裸指针 */
    int *back = FROM_OWNED(int *, owned);
    assert(*back == 42);
    free(back);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 4: 类型转换宏 - 裸指针 ↔ owned 数组
 * ============================================================ */
static void test_type_cast_owned_array(void) {
    printf("=== Test 4: Type cast macros (owned array) ===\n");

    /* TO_OWNED_ARR: 裸指针 → owned 数组 */
    int *raw_arr = (int *)malloc(5 * sizeof(int));
    for (int i = 0; i < 5; i++) raw_arr[i] = (i + 1) * 10;
    int *OWNED_ARRAY oarr = TO_OWNED_ARR(int *, raw_arr);
    assert(oarr[0] == 10);
    assert(oarr[4] == 50);

    /* FROM_OWNED_ARR: owned 数组 → 裸指针 */
    int *back_arr = FROM_OWNED_ARR(int *, oarr);
    assert(back_arr[2] == 30);
    free(back_arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 5: 类型转换宏 - borrow
 * ============================================================ */
static void test_type_cast_borrow(void) {
    printf("=== Test 5: Type cast macros (borrow) ===\n");

    int val = 99;
    int *raw = &val;

    /* TO_BORROW */
    int *BORROW bptr = TO_BORROW(int *, raw);
    assert(*bptr == 99);

    /* FROM_BORROW */
    int *back = FROM_BORROW(int *, bptr);
    assert(*back == 99);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 6: 内存管理宏 - 单对象
 * ============================================================ */
static void test_memory_single(void) {
    printf("=== Test 6: Memory management (single) ===\n");

    /* SAFE_MEMALLOC */
    Point *SAFE p1 = SAFE_MEMALLOC(Point);
    assert(p1 != NULL);
    p1->x = 10;
    p1->y = 20;
    assert(p1->x == 10);
    assert(p1->y == 20);
    SAFE_FREE(p1);

    /* SAFE_CALLOC */
    Point *SAFE p2 = SAFE_CALLOC(Point);
    assert(p2 != NULL);
    assert(p2->x == 0);
    assert(p2->y == 0);
    SAFE_FREE(p2);

    /* SAFE_FREE with NULL */
    SAFE_FREE(NULL);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 7: 内存管理宏 - 数组
 * ============================================================ */
static void test_memory_array(void) {
    printf("=== Test 7: Memory management (array) ===\n");

    /* SAFE_MEMALLOC_ARR */
    int *SAFE arr1 = SAFE_MEMALLOC_ARR(int, 5);
    assert(arr1 != NULL);
    for (int i = 0; i < 5; i++) arr1[i] = i * 10;
    assert(arr1[0] == 0);
    assert(arr1[4] == 40);
    SAFE_FREE_ARR(arr1);

    /* SAFE_CALLOC_ARR */
    int *SAFE arr2 = SAFE_CALLOC_ARR(int, 5);
    assert(arr2 != NULL);
    for (int i = 0; i < 5; i++) assert(arr2[i] == 0);
    SAFE_FREE_ARR(arr2);

    /* SAFE_MEMALLOC_ARR with n=0 */
    int *SAFE arr3 = SAFE_MEMALLOC_ARR(int, 0);
    assert(arr3 != NULL);
    SAFE_FREE_ARR(arr3);

    /* SAFE_CALLOC_ARR with n=0 */
    int *SAFE arr4 = SAFE_CALLOC_ARR(int, 0);
    assert(arr4 != NULL);
    SAFE_FREE_ARR(arr4);

    /* SAFE_FREE_ARR with NULL */
    SAFE_FREE_ARR(NULL);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 8: 数组交换宏
 * ============================================================ */
static void test_ptr_swap(void) {
    printf("=== Test 8: Pointer swap ===\n");

    int x = 10;
    int y = 20;
    int *MUT px = &x;
    int *MUT py = &y;

    SAFE_SWAP_PTR(&MUT px, &MUT py);

    assert(*px == 20);
    assert(*py == 10);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 9: 结合使用 - 结构体 + 所有权
 * ============================================================ */
static void test_struct_ownership(void) {
    printf("=== Test 9: Struct with ownership ===\n");

    Buffer *SAFE buf = SAFE_MEMALLOC(Buffer);
    assert(buf != NULL);

    buf->len = 10;
    buf->data = SAFE_MEMALLOC_ARR(int, buf->len);
    assert(buf->data != NULL);

    for (int i = 0; i < buf->len; i++) {
        buf->data[i] = i * i;
    }
    assert(buf->data[3] == 9);

    SAFE_FREE_ARR(buf->data);
    SAFE_FREE(buf);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 10: 函数参数传递
 * ============================================================ */
static int process_borrow(int *BORROW ptr) {
    return *ptr * 2;
}

static void process_owned(int *OWNED ptr) {
    *ptr = *ptr + 1;
    free(ptr);
}

static void process_array(int *OWNED_ARRAY arr, int n) {
    for (int i = 0; i < n; i++) {
        arr[i] = arr[i] * 2;
    }
    free(arr);
}

static void test_function_params(void) {
    printf("=== Test 10: Function parameters ===\n");

    /* borrow 参数 */
    int val = 21;
    int result = process_borrow(&val);
    assert(result == 42);

    /* owned 参数 */
    int *OWNED optr = SAFE_MEMALLOC(int);
    *optr = 100;
    process_owned(optr);

    /* owned array 参数 */
    int *OWNED_ARRAY oarr = SAFE_MEMALLOC_ARR(int, 3);
    oarr[0] = 1;
    oarr[1] = 2;
    oarr[2] = 3;
    process_array(oarr, 3);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 11: 返回值
 * ============================================================ */
static int *OWNED create_owned(void) {
    int *OWNED p = SAFE_MEMALLOC(int);
    *p = 42;
    return p;
}

static int *OWNED_ARRAY create_owned_array(int n) {
    int *OWNED_ARRAY arr = SAFE_MEMALLOC_ARR(int, n);
    for (int i = 0; i < n; i++) arr[i] = i;
    return arr;
}

static void test_return_values(void) {
    printf("=== Test 11: Return values ===\n");

    int *OWNED p = create_owned();
    assert(*p == 42);
    SAFE_FREE(p);

    int *OWNED_ARRAY arr = create_owned_array(5);
    assert(arr[0] == 0);
    assert(arr[4] == 4);
    SAFE_FREE_ARR(arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 12: 条件语句中的宏
 * ============================================================ */
static void test_conditional(void) {
    printf("=== Test 12: Conditional usage ===\n");

    int *OWNED p = SAFE_MEMALLOC(int);
    *p = 10;

    if (p != VOS_NULL_PTR) {
        assert(*p == 10);
    }

    int *OWNED arr = SAFE_MEMALLOC_ARR(int, 3);
    arr[0] = 100;
    arr[1] = 200;
    arr[2] = 300;

    if (arr != VOS_NULL_PTR) {
        assert(arr[1] == 200);
    }

    SAFE_FREE(p);
    SAFE_FREE_ARR(arr);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 13: 嵌套结构
 * ============================================================ */
typedef struct {
    Point *SAFE points;
    int count;
} PointArray;

static void test_nested_struct(void) {
    printf("=== Test 13: Nested struct ===\n");

    PointArray *SAFE pa = SAFE_MEMALLOC(PointArray);
    pa->count = 3;
    pa->points = SAFE_MEMALLOC_ARR(Point, pa->count);

    for (int i = 0; i < pa->count; i++) {
        pa->points[i].x = i * 10;
        pa->points[i].y = i * 20;
    }

    assert(pa->points[1].x == 10);
    assert(pa->points[2].y == 40);

    SAFE_FREE_ARR(pa->points);
    SAFE_FREE(pa);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 14: 字符串操作
 * ============================================================ */
static void test_string_ops(void) {
    printf("=== Test 14: String operations ===\n");

    const char *src = "Hello, BSC!";
    size_t len = strlen(src);

    char *OWNED dst = SAFE_MEMALLOC_ARR(char, len + 1);
    strcpy(dst, src);
    assert(strcmp(dst, src) == 0);

    SAFE_FREE_ARR(dst);

    printf("  PASS\n");
}

/* ============================================================
 * 测试 15: 边界条件
 * ============================================================ */
static void test_boundary(void) {
    printf("=== Test 15: Boundary conditions ===\n");

    /* 最小分配 */
    char *OWNED ch = SAFE_MEMALLOC(char);
    *ch = 'A';
    assert(*ch == 'A');
    SAFE_FREE(ch);

    /* 大量小对象 */
    #define NUM_OBJS 100
    int *OWNED objs[NUM_OBJS];
    for (int i = 0; i < NUM_OBJS; i++) {
        objs[i] = SAFE_MEMALLOC(int);
        *objs[i] = i;
    }
    for (int i = 0; i < NUM_OBJS; i++) {
        assert(*objs[i] == i);
        SAFE_FREE(objs[i]);
    }

    printf("  PASS\n");
}

/* ============================================================
 * 主函数
 * ============================================================ */
int main(void) {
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
