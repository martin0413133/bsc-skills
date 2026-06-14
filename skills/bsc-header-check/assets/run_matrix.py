#!/usr/bin/env python3
"""BSC 标注矩阵测试 — 每个 case 单独编译，记录 OK/ERR + 首条 error。"""
import subprocess
from pathlib import Path

CC = "/home/zly/bsc/llvm-project/install/bin/clang"
INC = "/home/zly/bsc/llvm-project/install/include/libcbs"
HERE = Path(__file__).resolve().parent
DIR = HERE / "cases"
OUT = HERE / "matrix-results.md"
DIR.mkdir(parents=True, exist_ok=True)

H = '#include "bishengc_safety.hbs"\n'
MAIN = "int main(void){return 0;}\n"

rows = []

def case(cid, desc, body):
    f = DIR / f"{cid}.c"
    f.write_text(H + body + "\n" + MAIN)
    r = subprocess.run(
        [CC, "-xbsc", f"-I{INC}", "-fsyntax-only", str(f)],
        capture_output=True, text=True
    )
    log = (r.stderr or "") + (r.stdout or "")
    if "error:" not in log:
        rows.append((cid, desc, "OK", ""))
    else:
        first_err = ""
        for line in log.splitlines():
            if "error:" in line:
                first_err = line.split("error:", 1)[1].strip()[:220]
                break
        rows.append((cid, desc, "ERR", first_err))

# ========== A: 全局变量 / static ==========
case("A1", "OWNED 全局指针", "int *_Owned g = nullptr;")
case("A2", "BORROW 全局指针", "int x = 0;\nint *_Borrow g = &_Const x;")
case("A3", "裸指针全局", "int *g = (int*)0;")
case("A4", "_Nullable 裸指针全局", "int *_Nullable g = (int*)0;")
case("A5", "含 OWNED 成员的结构体作全局", "struct S { int *_Owned p; };\nstruct S g_s;")
case("A6", "含裸指针成员的结构体作全局", "struct S { int *p; char *name; };\nstruct S g_s;")
case("A7", "含 BORROW 成员的结构体作全局", "struct S { int *_Borrow p; };\nstruct S g_s;")
case("A8", "SAFE 函数里 static OWNED",
     "_Safe void f(void){ static int *_Owned p = nullptr; (void)p; }")
case("A9", "SAFE 函数里 static 裸指针",
     "_Safe void f(void){ static int *p = (int*)0; (void)p; }")
case("A10", "UNSAFE 函数里 static 裸指针",
     "_Unsafe void f(void){ static int *p = (int*)0; (void)p; }")
case("A11", "SAFE 函数里 static const int 常量",
     "_Safe void f(void){ static const int K = 1; (void)K; }")
case("A12", "全局 const int 常量",
     "static const int K = 1;")
case("A13", "SAFE 函数里 _Unsafe static int 单行",
     "_Safe void f(void){ _Unsafe static int x = 1; (void)x; }")
case("A14", "SAFE 函数里 _Unsafe static 裸指针",
     "_Safe void f(void){ _Unsafe static int *p = (int*)0; (void)p; }")
case("A15", "SAFE 函数里 _Unsafe static *OWNED _Nullable",
     "_Safe void f(void){ _Unsafe static int *_Owned _Nullable q = nullptr; (void)q; }")

# ========== B: 数组参数 ==========
case("B1", "T arr[N] 参数",
     "_Safe void f(int arr[10]){(void)arr;}")
case("B2", "T arr[] 参数",
     "_Safe void f(int arr[]){(void)arr;}")
case("B3", "T *BORROW _ArrayElem 参数",
     "_Safe void f(int *_Borrow _ArrayElem arr, size_t n){(void)arr;(void)n;}")
case("B4", "const T *BORROW _ArrayElem 参数",
     "_Safe void f(const int *_Borrow _ArrayElem arr, size_t n){(void)arr;(void)n;}")
case("B5", "BORROW _ArrayElem 下标访问",
     "_Safe int f(int *_Borrow _ArrayElem arr){ return arr[0]; }")
case("B6", "裸数组传给 BORROW _ArrayElem",
     "_Safe void g(int *_Borrow _ArrayElem p);\n"
     "_Safe void f(void){ int a[3] = {1,2,3}; g(a); }")
case("B7", "普通 BORROW [] 下标",
     "_Safe int f(int *_Borrow p){ return p[0]; }")
case("B8", "普通 BORROW ++",
     "_Safe void f(int *_Borrow p){ p++; (void)p; }")
case("B9", "BORROW _ArrayElem 隐式降级到 BORROW",
     "_Safe int read(int *_Borrow p){ return *p; }\n"
     "_Safe int caller(int *_Borrow _ArrayElem arr){ return read(arr); }")
case("B10", "BORROW 不能升级到 BORROW _ArrayElem",
     "_Safe int idx(int *_Borrow _ArrayElem p){ return p[0]; }\n"
     "_Safe int caller(int *_Borrow p){ return idx(p); }")

# ========== C: 二级指针 ==========
case("C1", "T *BORROW *pp", "_Safe void f(int *_Borrow *pp){(void)pp;}")
case("C2", "T **BORROW pp", "_Safe void f(int **_Borrow pp){(void)pp;}")
case("C3", "T *OWNED *BORROW pp", "_Safe void f(int *_Owned *_Borrow pp){(void)pp;}")
case("C4", "T *BORROW *BORROW pp", "_Safe void f(int *_Borrow *_Borrow pp){(void)pp;}")
case("C5", "T *BORROW *OWNED pp + 消费",
     "_Safe void f(int *_Borrow *_Owned pp){\n"
     "  _Unsafe { free((void*)__move_to_raw(pp)); }\n"
     "}")
case("C6", "T *OWNED *OWNED pp + 消费",
     "_Safe void f(int *_Owned *_Owned pp){\n"
     "  _Unsafe {\n"
     "    free(__move_to_raw(*pp));\n"
     "    free((void*)__move_to_raw(pp));\n"
     "  }\n"
     "}")
case("C7", "T **OWNED pp + 消费",
     "_Safe void f(int **_Owned pp){\n"
     "  _Unsafe { free((void*)__move_to_raw(pp)); }\n"
     "}")
case("C8", "T *OWNED *pp", "_Safe void f(int *_Owned *pp){(void)pp;}")
case("C9", "T **pp 双裸", "_Safe void f(int **pp){(void)pp;}")
case("C10", "C8: 通过 *pp 转移 OWNED 出去",
     "_Safe void f(int *_Owned *pp){\n"
     "  _Unsafe { *pp = __take_from_raw((int*)malloc(sizeof(int))); }\n"
     "}")
case("C11", "C2: 写穿 BORROW pp 修改 *pp",
     "_Safe void f(int **_Borrow pp, int *v){\n"
     "  _Unsafe { *pp = v; }\n"
     "}")

# ========== D: OWNED 数组 ==========
case("D1", "OWNED _ArrayElem 分配释放",
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem arr = safe_malloc_array<int>(10, 0);\n"
     "  safe_free_array(arr);\n"
     "}")
case("D2", "OWNED _ArrayElem 下标",
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem arr = safe_malloc_array<int>(10, 0);\n"
     "  arr[0] = 1;\n"
     "  safe_free_array(arr);\n"
     "}")
case("D3", "OWNED _ArrayElem ++",
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem arr = safe_malloc_array<int>(10, 0);\n"
     "  arr++;\n"
     "  safe_free_array(arr);\n"
     "}")
case("D4", "OWNED _ArrayElem _Nullable + free",
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem _Nullable arr = safe_malloc_array<int>(10, 0);\n"
     "  safe_free_array(arr);\n"
     "}")
case("D5", "OWNED _ArrayElem 作参数",
     "_Safe void take(int *_Owned _ArrayElem arr){ safe_free_array(arr); }")
case("D6", "OWNED _ArrayElem 作返回值",
     "_Safe int *_Owned _ArrayElem make(size_t n){ return safe_malloc_array<int>(n, 0); }")
case("D7", "OWNED _ArrayElem 作结构体成员",
     "struct S { int *_Owned _ArrayElem arr; };")
case("D8", "OWNED 无 _ArrayElem 下标",
     "_Safe void f(void){\n"
     "  int *_Owned p = safe_malloc<int>(0);\n"
     "  p[0] = 1;\n"
     "  safe_free<int>(p);\n"
     "}")
case("D9", "OWNED _ArrayElem → BORROW _ArrayElem 隐式",
     "_Safe void use(int *_Borrow _ArrayElem p, size_t n);\n"
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem arr = safe_malloc_array<int>(10, 0);\n"
     "  use(arr, 10);\n"
     "  safe_free_array(arr);\n"
     "}")
case("D10", "OWNED _ArrayElem 显式 &_Mut[0] 借用",
     "_Safe void use(int *_Borrow _ArrayElem p, size_t n);\n"
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem arr = safe_malloc_array<int>(10, 0);\n"
     "  use(&_Mut arr[0], 10);\n"
     "  safe_free_array(arr);\n"
     "}")

# ========== E: 组合 / 边界 ==========
case("E1", "const + BORROW + _ArrayElem + _Nullable",
     "_Safe int f(const int *_Borrow _ArrayElem _Nullable arr){\n"
     "  if (arr == nullptr) return 0;\n"
     "  return arr[0];\n"
     "}")
case("E2", "返回 BORROW，含 BORROW 参数，裸成员",
     "struct S { int *p; };\n"
     "_Safe const int *_Borrow get(const struct S *_Borrow s){\n"
     "  _Unsafe { return s->p; }\n"
     "}")
case("E3", "返回 BORROW，无 BORROW 参数",
     "struct S { int *p; };\n"
     "_Safe const int *_Borrow get(const struct S *s){\n"
     "  _Unsafe { return s->p; }\n"
     "}")
case("E4", "SAFE 函数指针 typedef",
     "typedef _Safe int (*cb_t)(const int *_Borrow p);\n"
     "_Safe void use(cb_t cb){ (void)cb; }")
case("E5", "非 SAFE 函数指针 typedef",
     "typedef int (*cb_t)(const int *_Borrow p);\n"
     "_Safe void use(cb_t cb){ (void)cb; }")
case("E6", "BORROW 作 union 成员",
     "union U { int *_Borrow p; int *q; };")
case("E7", "OWNED 作 union 成员",
     "union U { int *_Owned p; int *q; };")
case("E8", "局部 OWNED 不带 _Nullable 初值 nullptr",
     "_Safe void f(void){ int *_Owned p = nullptr; (void)p; }")
case("E9", "局部 OWNED _Nullable 初值 nullptr",
     "_Safe void f(void){ int *_Owned _Nullable p = nullptr; (void)p; }")
case("E10", "含 OWNED 成员的结构体作 BORROW 参数",
     "struct S { int *_Owned p; };\n"
     "_Safe void f(struct S *_Borrow s){(void)s;}")
case("E11", "含 OWNED 成员的结构体作 OWNED 参数",
     "struct S { int *_Owned p; };\n"
     "_Safe void f(struct S *_Owned s){\n"
     "  _Unsafe {\n"
     "    free(__move_to_raw(s->p));\n"
     "    free((void*)__move_to_raw(s));\n"
     "  }\n"
     "}")
case("E12", "BORROW 嵌套：外裸内借作返回",
     "_Safe int *_Borrow *get(int *_Borrow *pp){ return pp; }")
case("E13", "返回 BORROW _ArrayElem，含 BE 参数",
     "_Safe int *_Borrow _ArrayElem first(int *_Borrow _ArrayElem arr){ return arr; }")
case("E14", "OWNED 数组返回 _Nullable",
     "_Safe int *_Owned _ArrayElem _Nullable make(size_t n){\n"
     "  return safe_malloc_array<int>(n, 0);\n"
     "}")
case("E15", "struct 含 BORROW 成员能否作 BORROW 参数",
     "struct S { int *_Borrow p; };\n"
     "_Safe void f(struct S *_Borrow s){(void)s;}")

# ========== F: 实现语义 → 标注 ==========
case("F1", "malloc 返回标 OWNED 正确",
     "_Safe int *_Owned make(void){ return safe_malloc<int>(0); }")
case("F2", "malloc 返回标裸指针 失检测",
     "_Safe int *make(void){\n"
     "  _Unsafe { return (int*)malloc(sizeof(int)); }\n"
     "}")
case("F3", "malloc 返回标 BORROW",
     "_Safe int *_Borrow make(void){\n"
     "  _Unsafe { return (int*)malloc(sizeof(int)); }\n"
     "}")
case("F4", "数组分配返回标 OWNED _ArrayElem",
     "_Safe int *_Owned _ArrayElem make(size_t n){ return safe_malloc_array<int>(n, 0); }")
case("F5", "数组分配返回标 OWNED 单对象",
     "_Safe int *_Owned make(size_t n){\n"
     "  _Unsafe { return __take_from_raw((int*)calloc(n, sizeof(int))); }\n"
     "}")
case("F6", "返回入参成员，标 BORROW 正确",
     "struct S { int v; };\n"
     "_Safe const int *_Borrow get(const struct S *_Borrow s){ return &_Const s->v; }")
case("F7", "返回入参成员，标裸指针 合法但失保护",
     "struct S { int v; };\n"
     "_Safe const int *get(const struct S *_Borrow s){\n"
     "  _Unsafe { return &s->v; }\n"
     "}")
case("F8", "返回静态变量地址 裸指针正确",
     "static int g_v = 0;\n"
     "_Safe int *get(void){ _Unsafe { return &g_v; } }")
case("F9", "返回静态变量标 BORROW",
     "static int g_v = 0;\n"
     "_Safe int *_Borrow get(void){ _Unsafe { return &_Mut g_v; } }")
case("F10", "出参传出 OWNED: T *OWNED *pp 正确",
     "_Safe void alloc_out(int *_Owned *pp){\n"
     "  _Unsafe { *pp = __take_from_raw((int*)malloc(sizeof(int))); }\n"
     "}")
case("F11", "出参传出但标二级裸 合法但失保护",
     "_Safe void alloc_out(int **pp){\n"
     "  _Unsafe { *pp = (int*)malloc(sizeof(int)); }\n"
     "}")
case("F12", "只读用 const BORROW 正确",
     "_Safe int read(const int *_Borrow p){ return *p; }")
case("F13", "修改用 BORROW 正确",
     "_Safe void inc(int *_Borrow p){ *p = *p + 1; }")
case("F14", "只读但标可变 BORROW 失约束",
     "_Safe int read(int *_Borrow p){ return *p; }")
case("F15", "free 在内调，参数标 OWNED 正确",
     "_Safe void consume(int *_Owned p){ safe_free((void*_Nullable _Owned)p); }")
case("F16", "free 在内调，参数标 BORROW 错",
     "_Safe void consume(int *_Borrow p){ safe_free((void*_Nullable _Owned)p); }")
case("F17", "BORROW 入参存到全局",
     "extern int *g;\n"
     "_Safe void store(int *_Borrow p){ _Unsafe { g = p; } }")
case("F18", "BORROW 入参跨函数返回 [生命周期 OK]",
     "struct S { int v; };\n"
     "_Safe const int *_Borrow inner(const struct S *_Borrow s){ return &_Const s->v; }\n"
     "_Safe const int *_Borrow outer(const struct S *_Borrow s){ return inner(s); }")
case("F19", "BORROW 入参跨函数返回 [生命周期不匹配]",
     "struct S { int v; };\n"
     "_Safe const int *_Borrow get(const struct S *_Borrow s){\n"
     "  struct S local = {0};\n"
     "  return &_Const local.v;\n"
     "}")
case("F20", "calloc(1,T) 返回 OWNED 单对象",
     "_Safe int *_Owned make(void){\n"
     "  _Unsafe { return __take_from_raw((int*)calloc(1, sizeof(int))); }\n"
     "}")

# ========== G: SAFE 区里 raw → _Borrow 的转换 ==========
# 触发场景：_Safe 函数返回裸指针（例如指向静态全局），
# 在另一个 _Safe 调用点要传给 _Borrow 形参。
case("G1", "裸 → _Borrow 直接传 _Safe 函数参数",
     "extern _Safe int *get_raw(void);\n"
     "extern _Safe void take(int *_Borrow b);\n"
     "_Safe void use(void){ take(get_raw()); }")
case("G2", "裸 → _Borrow 加 (T*) cast",
     "extern _Safe int *get_raw(void);\n"
     "extern _Safe void take(int *_Borrow b);\n"
     "_Safe void use(void){ take((int*)get_raw()); }")
case("G3", "裸 → _Borrow 加显式 (T*_Borrow) cast",
     "extern _Safe int *get_raw(void);\n"
     "extern _Safe void take(int *_Borrow b);\n"
     "_Safe void use(void){ take((int*_Borrow)get_raw()); }")
case("G4", "裸 → _Borrow 用 _Unsafe((T*)raw)",
     "extern _Safe int *get_raw(void);\n"
     "extern _Safe void take(int *_Borrow b);\n"
     "_Safe void use(void){ take(_Unsafe((int*)get_raw())); }")
case("G5", "裸 → _Borrow 用 _Unsafe((T*_Borrow)raw) ⭐",
     "extern _Safe int *get_raw(void);\n"
     "extern _Safe void take(int *_Borrow b);\n"
     "_Safe void use(void){ take(_Unsafe((int*_Borrow)get_raw())); }")
case("G6", "裸 → _Borrow 在 _Unsafe 块里只 (T*) cast",
     "extern _Safe int *get_raw(void);\n"
     "_Safe void use(void){\n"
     "  _Unsafe { int *_Borrow b = (int*)get_raw(); (void)b; }\n"
     "}")
case("G7", "裸 → _Borrow 在 _Unsafe 块里 (T*_Borrow) cast",
     "extern _Safe int *get_raw(void);\n"
     "_Safe void use(void){\n"
     "  _Unsafe { int *_Borrow b = (int*_Borrow)get_raw(); (void)b; }\n"
     "}")
case("G8", "&_Const *raw_ptr 在 _Safe 区取借用",
     "extern _Safe int *get_raw(void);\n"
     "extern _Safe void take(const int *_Borrow b);\n"
     "_Safe void use(void){ take(&_Const *get_raw()); }")

# ========== H: 双编译宏的 nullability ==========
# 不通过 bsc_compat.h（用 -include 同名宏定义模拟项目宏，固化在 SKILL.md 文档里的语义）
case("H1", "SAFE_MEMALLOC 返回 _Nullable，赋给 *_Owned 失败",
     "#include \"/home/zly/bsc/BiShengCSkills/common/bsc_compat.h\"\n"
     "_Safe void f(void){ int *_Owned p = SAFE_MEMALLOC(int); _Unsafe { (void)p; } }")
case("H2", "SAFE_MEMALLOC 赋给 *_Owned _Nullable 成功",
     "#include \"/home/zly/bsc/BiShengCSkills/common/bsc_compat.h\"\n"
     "_Safe void f(void){ int *_Owned _Nullable p = SAFE_MEMALLOC(int); SAFE_FREE(p); }")
case("H3", "SAFE_FREE 接 _Nullable",
     "#include \"/home/zly/bsc/BiShengCSkills/common/bsc_compat.h\"\n"
     "_Safe void f(void){ int *_Owned _Nullable p = SAFE_MEMALLOC(int); SAFE_FREE(p); }")
case("H4", "SAFE_FREE_ARR 接 _Nullable 失败",
     "#include \"/home/zly/bsc/BiShengCSkills/common/bsc_compat.h\"\n"
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem _Nullable arr = SAFE_MEMALLOC_ARR(int, 10);\n"
     "  SAFE_FREE_ARR(arr);\n"
     "}")
case("H5", "SAFE_FREE_ARR narrow 后 OK",
     "#include \"/home/zly/bsc/BiShengCSkills/common/bsc_compat.h\"\n"
     "_Safe void f(void){\n"
     "  int *_Owned _ArrayElem _Nullable arr = SAFE_MEMALLOC_ARR(int, 10);\n"
     "  if (arr == nullptr) return;\n"
     "  SAFE_FREE_ARR(arr);\n"
     "}")

# 输出
OUT.write_text(
    "| ID | 描述 | 结果 | 首条 error |\n"
    "|----|------|------|-----------|\n"
    + "".join(f"| {cid} | {desc} | {st} | {err} |\n" for cid, desc, st, err in rows)
)
print(f"Done. {len(rows)} cases. Results in {OUT}")
