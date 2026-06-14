| ID | 描述 | 结果 | 首条 error |
|----|------|------|-----------|
| A1 | OWNED 全局指针 | ERR | type of global variable cannot be qualified by '_Owned' |
| A2 | BORROW 全局指针 | ERR | type of global variable cannot be qualified by '_Borrow' |
| A3 | 裸指针全局 | OK |  |
| A4 | _Nullable 裸指针全局 | OK |  |
| A5 | 含 OWNED 成员的结构体作全局 | ERR | type of global variable cannot be qualified by '_Owned'(even indirectly), 'struct S' contains '_Owned' type |
| A6 | 含裸指针成员的结构体作全局 | OK |  |
| A7 | 含 BORROW 成员的结构体作全局 | ERR | type of global variable cannot be qualified by '_Borrow'(even indirectly), 'struct S' contains '_Borrow' type |
| A8 | SAFE 函数里 static OWNED | ERR | defining mutable global variables is not allowed within the safe zone |
| A9 | SAFE 函数里 static 裸指针 | ERR | defining mutable global variables is not allowed within the safe zone |
| A10 | UNSAFE 函数里 static 裸指针 | OK |  |
| A11 | SAFE 函数里 static const int 常量 | OK |  |
| A12 | 全局 const int 常量 | OK |  |
| A13 | SAFE 函数里 _Unsafe static int 单行 | OK |  |
| A14 | SAFE 函数里 _Unsafe static 裸指针 | OK |  |
| A15 | SAFE 函数里 _Unsafe static *OWNED _Nullable | OK |  |
| B1 | T arr[N] 参数 | OK |  |
| B2 | T arr[] 参数 | OK |  |
| B3 | T *BORROW _ArrayElem 参数 | OK |  |
| B4 | const T *BORROW _ArrayElem 参数 | OK |  |
| B5 | BORROW _ArrayElem 下标访问 | OK |  |
| B6 | 裸数组传给 BORROW _ArrayElem | OK |  |
| B7 | 普通 BORROW [] 下标 | ERR | subscript of _Borrow pointer is not allowed |
| B8 | 普通 BORROW ++ | ERR | '++' is not supported on 'int *_Borrow' |
| B9 | BORROW _ArrayElem 隐式降级到 BORROW | OK |  |
| B10 | BORROW 不能升级到 BORROW _ArrayElem | ERR | conversion from type 'int *_Borrow' to 'int *_Borrow _ArrayElem' is forbidden in the safe zone |
| C1 | T *BORROW *pp | OK |  |
| C2 | T **BORROW pp | OK |  |
| C3 | T *OWNED *BORROW pp | OK |  |
| C4 | T *BORROW *BORROW pp | ERR | type of 'int *_Borrow' cannot be qualified by '_Borrow' |
| C5 | T *BORROW *OWNED pp + 消费 | OK |  |
| C6 | T *OWNED *OWNED pp + 消费 | ERR | use of all moved value: `pp` |
| C7 | T **OWNED pp + 消费 | OK |  |
| C8 | T *OWNED *pp | OK |  |
| C9 | T **pp 双裸 | OK |  |
| C10 | C8: 通过 *pp 转移 OWNED 出去 | OK |  |
| C11 | C2: 写穿 BORROW pp 修改 *pp | OK |  |
| D1 | OWNED _ArrayElem 分配释放 | OK |  |
| D2 | OWNED _ArrayElem 下标 | OK |  |
| D3 | OWNED _ArrayElem ++ | ERR | '++' is not supported on 'int *_Owned _ArrayElem' |
| D4 | OWNED _ArrayElem _Nullable + free | OK |  |
| D5 | OWNED _ArrayElem 作参数 | OK |  |
| D6 | OWNED _ArrayElem 作返回值 | OK |  |
| D7 | OWNED _ArrayElem 作结构体成员 | OK |  |
| D8 | OWNED 无 _ArrayElem 下标 | ERR | _Owned pointer type ('int *_Owned') do not support ArraySubscript operate |
| D9 | OWNED _ArrayElem → BORROW _ArrayElem 隐式 | ERR | conversion from type 'int *_Owned _ArrayElem' to 'int *_Borrow _ArrayElem' is forbidden in the safe zone |
| D10 | OWNED _ArrayElem 显式 &_Mut[0] 借用 | OK |  |
| E1 | const + BORROW + _ArrayElem + _Nullable | OK |  |
| E2 | 返回 BORROW，含 BORROW 参数，裸成员 | ERR | incompatible _Borrow types, cannot cast 'int *const' to 'const int *_Borrow' |
| E3 | 返回 BORROW，无 BORROW 参数 | ERR | no _Borrow qualified type found in the function parameters, the return type is not allowed to be _Borrow qualified |
| E4 | SAFE 函数指针 typedef | OK |  |
| E5 | 非 SAFE 函数指针 typedef | OK |  |
| E6 | BORROW 作 union 成员 | ERR | type of union field cannot be qualified by '_Borrow' |
| E7 | OWNED 作 union 成员 | ERR | type of union field cannot be qualified by '_Owned' |
| E8 | 局部 OWNED 不带 _Nullable 初值 nullptr | ERR | nonnull pointer cannot be assigned by nullable pointer |
| E9 | 局部 OWNED _Nullable 初值 nullptr | OK |  |
| E10 | 含 OWNED 成员的结构体作 BORROW 参数 | OK |  |
| E11 | 含 OWNED 成员的结构体作 OWNED 参数 | ERR | use of all moved value: `s` |
| E12 | BORROW 嵌套：外裸内借作返回 | OK |  |
| E13 | 返回 BORROW _ArrayElem，含 BE 参数 | OK |  |
| E14 | OWNED 数组返回 _Nullable | OK |  |
| E15 | struct 含 BORROW 成员能否作 BORROW 参数 | ERR | type of 'struct S' cannot be qualified by '_Borrow'(even indirectly), 'struct S' contains '_Borrow' type |
| F1 | malloc 返回标 OWNED 正确 | OK |  |
| F2 | malloc 返回标裸指针 失检测 | OK |  |
| F3 | malloc 返回标 BORROW | ERR | no _Borrow qualified type found in the function parameters, the return type is not allowed to be _Borrow qualified |
| F4 | 数组分配返回标 OWNED _ArrayElem | OK |  |
| F5 | 数组分配返回标 OWNED 单对象 | OK |  |
| F6 | 返回入参成员，标 BORROW 正确 | OK |  |
| F7 | 返回入参成员，标裸指针 合法但失保护 | OK |  |
| F8 | 返回静态变量地址 裸指针正确 | OK |  |
| F9 | 返回静态变量标 BORROW | ERR | no _Borrow qualified type found in the function parameters, the return type is not allowed to be _Borrow qualified |
| F10 | 出参传出 OWNED: T *OWNED *pp 正确 | OK |  |
| F11 | 出参传出但标二级裸 合法但失保护 | OK |  |
| F12 | 只读用 const BORROW 正确 | OK |  |
| F13 | 修改用 BORROW 正确 | OK |  |
| F14 | 只读但标可变 BORROW 失约束 | OK |  |
| F15 | free 在内调，参数标 OWNED 正确 | OK |  |
| F16 | free 在内调，参数标 BORROW 错 | ERR | conversion from type 'int *_Borrow' to 'void *_Owned' is forbidden in the safe zone |
| F17 | BORROW 入参存到全局 | ERR | incompatible _Borrow types, cannot cast 'int *_Borrow' to 'int *' |
| F18 | BORROW 入参跨函数返回 [生命周期 OK] | OK |  |
| F19 | BORROW 入参跨函数返回 [生命周期不匹配] | ERR | `local.v` does not live long enough |
| F20 | calloc(1,T) 返回 OWNED 单对象 | OK |  |
| G1 | 裸 → _Borrow 直接传 _Safe 函数参数 | ERR | conversion from type 'int *' to 'int *_Borrow' is forbidden in the safe zone |
| G2 | 裸 → _Borrow 加 (T*) cast | ERR | conversion from type 'int *' to 'int *_Borrow' is forbidden in the safe zone |
| G3 | 裸 → _Borrow 加显式 (T*_Borrow) cast | ERR | conversion from type 'int *' to 'int *_Borrow' is forbidden in the safe zone |
| G4 | 裸 → _Borrow 用 _Unsafe((T*)raw) | ERR | conversion from type 'int *' to 'int *_Borrow' is forbidden in the safe zone |
| G5 | 裸 → _Borrow 用 _Unsafe((T*_Borrow)raw) ⭐ | OK |  |
| G6 | 裸 → _Borrow 在 _Unsafe 块里只 (T*) cast | ERR | incompatible _Borrow types, cannot cast 'int *' to 'int *_Borrow' |
| G7 | 裸 → _Borrow 在 _Unsafe 块里 (T*_Borrow) cast | OK |  |
| G8 | &_Const *raw_ptr 在 _Safe 区取借用 | ERR | '*' operator is forbidden in the safe zone |
| H1 | SAFE_MEMALLOC 返回 _Nullable，赋给 *_Owned 失败 | ERR | nonnull pointer cannot be assigned by nullable pointer |
| H2 | SAFE_MEMALLOC 赋给 *_Owned _Nullable 成功 | OK |  |
| H3 | SAFE_FREE 接 _Nullable | OK |  |
| H4 | SAFE_FREE_ARR 接 _Nullable 失败 | ERR | cannot pass nullable pointer argument |
| H5 | SAFE_FREE_ARR narrow 后 OK | OK |  |
