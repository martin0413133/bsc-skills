#!/usr/bin/env python3
"""解析 BiSheng C 编译输出，基于编译器源码的诊断定义精确分类"""
import re
import sys
from collections import defaultdict
from dataclasses import dataclass, field
from typing import List, Dict

@dataclass
class Warning:
    file: str
    line: int
    col: int
    level: str
    message: str

@dataclass
class Category:
    name: str
    skill: str
    patterns: List[str] = field(default_factory=list)
    warnings: List[Warning] = field(default_factory=list)

# BSC 诊断定义（从 DiagnosticBSCSemaKinds.td 提取）
CATEGORIES = {
    'type-mismatch': Category(
        'type-mismatch', 'bsc-migrate-check',
        patterns=[
            r'incompatible conversion from.*pointer type',
            r'incompatible conversion from const type',
            r'incompatible conversion from non _Owned type.*to _Owned type',
            r'cannot cast between _Owned and raw pointer',
            r'cannot cast between _Owned _ArrayElem and raw pointer',
            r'incompatible _Owned types',
            r'incompatible _Borrow types',
            r'cannot cast between _Owned and raw pointer',
            r'err_owned_funcPtr_incompatible',
            r'err_funcPtr_incompatible',
            r'err_owned_qualcheck_incompatible',
            r'err_borrow_qualcheck_incompatible',
            r'err_owned_raw_cast_disallowed',
            r'err_owned_array_raw_cast_disallowed',
            r'err_nested_owned_borrow_type_check',
            r'err_owned_qualifier_non_pointer',
            r'err_typecheck_invalid_owned_binOp',
            r'err_typecheck_invalid_owned_arrsub',
            r'err_typecheck_invalid_borrow_not_pointer',
            r'err_borrow_qualcheck_compare',
            # qualifier-placement errors: struct with _Owned/_Borrow field used
            # in an array or as a global — BSC rejects the indirect qualifier
            r'type of array cannot be qualified by',
            r'type of global variable cannot be qualified by',
        ],
    ),
    'borrow': Category(
        'borrow', 'bsc-borrowing',
        patterns=[
            r'cannot borrow',
            r'cannot assign.*because it is borrowed',
            r'cannot move out of.*because it is borrowed',
            r'cannot use.*because it was mutably borrowed',
            r'is borrowed here',
            r'first mut borrow occurs here',
            r'does not live long enough',
            r'dropped here while still borrowed',
            r'cannot borrow.*as immutable because it is also borrowed as mutable',
            r'mutable borrow occurs here',
            r'cannot borrow.*as mutable because it is also borrowed as immutable',
            r'immutable borrow occurs here',
            r'no _Borrow qualified type found',
            r'subscript of _Borrow pointer is not allowed',
            r'cannot combine.*_Owned.*and.*_Borrow',
            r'_Borrow.*qualified type is not allowed',
            r'typecheck_borrow',
            r'borrow_qualcheck',
            r'move_borrow',
            r'borrow_on_borrow',
            r'mut_expr_unmodifiable',
            r'mut_or_const_expr_func',
            r'safe_mut',
        ],
    ),
    'ownership': Category(
        'ownership', 'bsc-borrowing',
        patterns=[
            r'use of moved value',
            r'use of partially moved value',
            r'use of all moved value',
            r'use of uninitialized value',
            r'use of possibly uninitialized value',
            r'assign to _Owned value',
            r'assign to partially moved value',
            r'assign to all moved value',
            r'assign to part of _Owned value',
            r'assign to part of moved value',
            r'assign to subfield _Owned value',
            r'cannot cast between _Owned and raw pointer',
            r'cannot cast between _Owned _ArrayElem and raw pointer',
            r'invalid operands to binary expression',
            r'_Owned pointer type.*do not support ArraySubscript',
            r'memory leak because temporary variable.*is _Owned',
            r'memory leak of value',
            r'field memory leak of value',
            r'argument must be an _Owned pointer type',
            r'argument must be a raw pointer type',
            r'argument must be an _Owned _ArrayElem pointer type',
            r'__move_to_raw',
            r'__take_from_raw',
            r'__move_array_to_raw',
            r'__take_array_from_raw',
            r'invalid cast to.*void.*_Owned',
            r'cannot pass or return a cast from.*void.*_Owned',
            r'ownership_',
        ],
    ),
    'safe-zone': Category(
        'safe-zone', 'bsc-safe-zone',
        patterns=[
            r'forbidden in the safe zone',
            r'forbidden in safe',
            r'implicit conversion.*forbidden in the safe zone',
            r'use of.*on raw pointer not supported in safe zone',
            r'result of.*cannot be used as return value in safe zone',
            r'conversion from type.*to.*is forbidden',
            r'is forbidden in the _Safe function',
            r'defining mutable global variables is not allowed within the safe zone',
            r'too-long initializer-string for char array is forbidden in safe zone',
            r'prefix/postfix.*in safe zone produce void',
            r'assigning an unsafe function pointer to a safe function pointer type is not allowed',
            r'redeclaration of.*has incompatible.*type',
            r'no matching declaration of.*for call type',
            r'no matching declaration of.*for assignment to',
            r'candidate declaration has type',
            r'argument.*doesn.*t match parameter type',
            r'call passes.*argument.*but candidate takes',
            r'unsafe_cast',
            r'unsafe_implicit_cast',
            r'safe_zone_ptr_arithmetic',
            r'safe_function',
            r'safe_global_var',
            r'safe_string_init_too_long',
            # union field access requires _Unsafe block — surfaces in _Safe code
            r'access to union field is _Unsafe',
            # array[i++] in _Safe zone: ++ returns void, so subscript becomes non-integer
            r'array subscript is not an integer',
        ],
    ),
    'nullable': Category(
        'nullable', 'bsc-nullability',
        patterns=[
            r'nullable pointer cannot be dereferenced',
            r'cannot pass nullable pointer argument',
            r'cannot return nullable pointer type',
            r'cannot cast nullable pointer to nonnull type',
            r'cannot access member through nullable pointer',
            r'nonnull pointer cannot be assigned by nullable pointer',
            r'type contains nonnull pointer must be properly initialized',
            r'nullable_pointer_dereference',
            r'pass_nullable_argument',
            r'return_nullable',
            r'nullable_cast_nonnull',
            r'nullable_pointer_access_member',
            r'nonnull_assigned_by_nullable',
            r'nonnull_init_by_default',
        ],
    ),
    'init': Category(
        'init', 'bsc-initialization',
        patterns=[
            r'not initialized at return in.*ensure_init.*function',
            r'may not be initialized on all paths at return in.*ensure_init.*function',
            r'ensure_init effect cannot be verified',
            r'cannot be reassigned or aliased before.*is initialized',
            r'use of uninitialized.*in.*ensure_init.*function',
            r'incompatible function pointer types.*ensure_init',
            r'__assume_initialized requires',
            r'__assume_initialized argument cannot contain an array subscript',
            r'return value of.*is not initialized on all paths',
            r'return value of.*may not be initialized on all paths',
            r'err_return_uninit',
            r'err_return_possibly_uninit',
            r'err_ensure_init',
            r'err_assume_init',
        ],
    ),
    'nullability-cast': Category(
        'nullability-cast', 'bsc-common-mistakes',
        patterns=[
            r'cannot cast an object of type',
            r'err_bsc_nullptr_cast',
        ],
    ),
    'string-literal': Category(
        'string-literal', 'bsc-common-mistakes',
        patterns=[
            r'cannot take mutable borrow of string literal',
            r'cannot take mutable borrow through string literal',
            r'cannot pass string literal to parameter of type',
        ],
    ),
}

def classify_warning(message: str) -> str:
    """根据编译器诊断定义精确分类"""
    for cat_name, cat in CATEGORIES.items():
        for pattern in cat.patterns:
            if re.search(pattern, message, re.IGNORECASE):
                return cat_name
    return 'other'

def parse_warnings(log_file: str) -> List[Warning]:
    """解析编译输出"""
    with open(log_file, encoding='utf-8', errors='ignore') as f:
        lines = f.readlines()

    warnings = []
    # 匹配编译器输出格式：file:line:col: level: message
    pattern = r'(.+?):(\d+):(\d+): (error|warning): (.+)'

    for line in lines:
        m = re.search(pattern, line)
        if m:
            warnings.append(Warning(
                file=m.group(1),
                line=int(m.group(2)),
                col=int(m.group(3)),
                level=m.group(4),
                message=m.group(5),
            ))

    return warnings

def categorize(warnings: List[Warning]) -> Dict[str, Category]:
    """将告警分类"""
    # 重置分类
    result = {k: Category(v.name, v.skill, v.patterns) for k, v in CATEGORIES.items()}
    result['other'] = Category('other', 'bsc-common-mistakes')

    for w in warnings:
        cat = classify_warning(w.message)
        result[cat].warnings.append(w)

    return result

def print_report(categories: Dict[str, Category]):
    """输出报告"""
    total = sum(len(c.warnings) for c in categories.values())
    errors = sum(len([w for w in c.warnings if w.level == 'error'])
                 for c in categories.values())
    warns = sum(len([w for w in c.warnings if w.level == 'warning'])
                for c in categories.values())

    print(f"共 {total} 个诊断（{errors} 错误，{warns} 告警）\n")

    # 按优先级排序输出
    priority_order = [
        'type-mismatch', # 类型不一致（迁移中最常见）
        'ownership',     # use-after-move 会导致运行时崩溃
        'borrow',        # 借用冲突
        'nullable',      # 空指针
        'init',          # 未初始化
        'safe-zone',     # 安全区规则
        'string-literal', # 字符串字面量
        'nullability-cast', # 空指针转换
        'other',         # 其他
    ]

    for cat_name in priority_order:
        cat = categories.get(cat_name)
        if not cat or not cat.warnings:
            continue

        errs = [w for w in cat.warnings if w.level == 'error']
        warns = [w for w in cat.warnings if w.level == 'warning']

        if errs:
            print(f"❌ {cat_name} 错误（{len(errs)} 个）→ 读 {cat.skill}")
            by_file = defaultdict(int)
            for w in errs:
                by_file[w.file] += 1
            for fname, count in sorted(by_file.items(), key=lambda x: -x[1])[:5]:
                print(f"    {fname}: {count}")

        if warns:
            print(f"⚠️  {cat_name} 告警（{len(warns)} 个）→ 读 {cat.skill}")
            by_file = defaultdict(int)
            for w in warns:
                by_file[w.file] += 1
            for fname, count in sorted(by_file.items(), key=lambda x: -x[1])[:5]:
                print(f"    {fname}: {count}")

    print(f"\n📈 修复顺序建议：")
    print("  1. type-mismatch（类型不一致，迁移中最常见）")
    print("  2. ownership 错误（use-after-move 导致运行时崩溃）")
    print("  3. borrow 错误（借用冲突）")
    print("  4. nullable 错误（空指针解引用）")
    print("  5. init 错误（未初始化变量）")
    print("  6. safe-zone 错误（安全区违规）")
    print("  7. 其他")

def main():
    if len(sys.argv) < 2:
        print("用法：parse-warnings.py <build.log>")
        sys.exit(1)

    log_file = sys.argv[1]
    warnings = parse_warnings(log_file)
    categories = categorize(warnings)
    print_report(categories)

if __name__ == '__main__':
    main()
