#!/usr/bin/env python3
"""检查 BSC 头文件接口标注是否正确"""
import re
import sys
from pathlib import Path
from dataclasses import dataclass, field
from typing import List, Dict, Optional

@dataclass
class Issue:
    file: str
    line: int
    severity: str  # 'error', 'warning', 'info'
    message: str
    code: str

@dataclass
class FunctionDecl:
    name: str
    return_type: str
    params: List[str]
    line: int
    file: str
    raw: str

def parse_function_decl(line: str, line_no: int, filename: str) -> Optional[FunctionDecl]:
    """解析函数声明"""
    # 简单匹配：返回类型 函数名(参数)
    # 忽略宏、typedef 等
    pattern = r'^\s*(?:static\s+|extern\s+)*(?:const\s+)*(\S+)\s+(\w+)\s*\((.+)\)\s*;'
    m = re.search(pattern, line)
    if m:
        return FunctionDecl(
            name=m.group(2),
            return_type=m.group(1),
            params=[p.strip() for p in m.group(3).split(',')],
            line=line_no,
            file=filename,
            raw=line.strip(),
        )
    return None

def check_function(func: FunctionDecl) -> List[Issue]:
    """检查函数声明的标注"""
    issues = []
    raw = func.raw

    # 1. 返回 _Borrow 但没有 _Borrow 参数
    if '_Borrow' in func.return_type:
        has_borrow_param = any('_Borrow' in p for p in func.params)
        if not has_borrow_param:
            issues.append(Issue(
                file=func.file,
                line=func.line,
                severity='error',
                message=f"函数 '{func.name}' 返回 _Borrow 但参数中没有 _Borrow",
                code=func.raw,
            ))

    # 2. const 参数用 _Owned
    for param in func.params:
        if 'const' in param and '_Owned' in param:
            issues.append(Issue(
                file=func.file,
                line=func.line,
                severity='error',
                message=f"函数 '{func.name}' 的 const 参数不应该用 _Owned",
                code=func.raw,
            ))

    # 3. _Owned 参数但函数名暗示只读
    read_only_hints = ['print', 'print', 'dump', 'show', 'display', 'log', 'debug']
    if any(hint in func.name.lower() for hint in read_only_hints):
        for param in func.params:
            if '_Owned' in param:
                issues.append(Issue(
                    file=func.file,
                    line=func.line,
                    severity='warning',
                    message=f"函数 '{func.name}' 名字暗示只读，但参数 '{param}' 用了 _Owned",
                    code=func.raw,
                ))

    # 4. _Borrow 参数但函数名暗示释放
    free_hints = ['free', 'destroy', 'cleanup', 'release', 'delete', 'drop']
    if any(hint in func.name.lower() for hint in free_hints):
        for param in func.params:
            if '_Borrow' in param and 'void' in param:
                issues.append(Issue(
                    file=func.file,
                    line=func.line,
                    severity='error',
                    message=f"函数 '{func.name}' 名字暗示释放，但参数 '{param}' 用了 _Borrow",
                    code=func.raw,
                ))

    # 5. 返回值是指针但没有标注
    if func.return_type.endswith('*') and '_Owned' not in func.return_type and '_Borrow' not in func.return_type:
        issues.append(Issue(
            file=func.file,
            line=func.line,
            severity='info',
            message=f"函数 '{func.name}' 返回指针但没有 _Owned/_Borrow 标注",
            code=func.raw,
        ))

    return issues

def analyze_header(filename: str) -> List[Issue]:
    """分析单个头文件"""
    issues = []
    with open(filename, encoding='utf-8', errors='ignore') as f:
        for i, line in enumerate(f, 1):
            # 跳过注释和空行
            stripped = line.strip()
            if not stripped or stripped.startswith('//') or stripped.startswith('/*'):
                continue

            func = parse_function_decl(line, i, filename)
            if func:
                issues.extend(check_function(func))

    return issues

def diff_header_impl(header_files: List[str], impl_files: List[str]) -> List[Issue]:
    """对比头文件和源文件中的函数签名"""
    issues = []

    # 解析头文件中的声明
    header_funcs = {}
    for f in header_files:
        with open(f, encoding='utf-8', errors='ignore') as fh:
            for i, line in enumerate(fh, 1):
                func = parse_function_decl(line, i, f)
                if func:
                    header_funcs[func.name] = func

    # 解析源文件中的定义
    for f in impl_files:
        with open(f, encoding='utf-8', errors='ignore') as fh:
            for i, line in enumerate(fh, 1):
                func = parse_function_decl(line, i, f)
                if func and func.name in header_funcs:
                    # 对比参数类型
                    header_func = header_funcs[func.name]
                    if len(header_func.params) != len(func.params):
                        issues.append(Issue(
                            file=f,
                            line=i,
                            severity='error',
                            message=f"函数 '{func.name}' 参数数量不匹配：头文件 {len(header_func.params)} 个，实现 {len(func.params)} 个",
                            code=func.raw,
                        ))

    return issues

def print_report(issues: List[Issue]):
    """输出报告"""
    if not issues:
        print("✅ 未发现问题")
        return

    errors = [i for i in issues if i.severity == 'error']
    warnings = [i for i in issues if i.severity == 'warning']
    infos = [i for i in issues if i.severity == 'info']

    print(f"共发现 {len(issues)} 个问题（{len(errors)} 错误，{len(warnings)} 告警，{len(infos)} 提示）\n")

    if errors:
        print("❌ 错误（必须修复）：")
        for issue in errors:
            print(f"  {issue.file}:{issue.line}")
            print(f"    {issue.message}")
            print(f"    {issue.code}")
            print()

    if warnings:
        print("⚠️  告警（建议修复）：")
        for issue in warnings:
            print(f"  {issue.file}:{issue.line}")
            print(f"    {issue.message}")
            print(f"    {issue.code}")
            print()

    if infos:
        print("ℹ️  提示：")
        for issue in infos:
            print(f"  {issue.file}:{issue.line}")
            print(f"    {issue.message}")
            print()

def main():
    if len(sys.argv) < 2:
        print("用法：")
        print("  check-header.py <header.h>           # 检查单个头文件")
        print("  check-header.py include/*.h          # 检查多个头文件")
        print("  check-header.py --diff include/ src/ # 对比头文件和源文件")
        sys.exit(1)

    if sys.argv[1] == '--diff':
        if len(sys.argv) < 4:
            print("用法：check-header.py --diff <header_dir> <impl_dir>")
            sys.exit(1)

        header_dir = Path(sys.argv[2])
        impl_dir = Path(sys.argv[3])

        header_files = list(header_dir.glob('*.h'))
        impl_files = list(impl_dir.glob('*.c')) + list(impl_dir.glob('*.cpp'))

        issues = diff_header_impl(
            [str(f) for f in header_files],
            [str(f) for f in impl_files],
        )
        print_report(issues)
    else:
        all_issues = []
        for arg in sys.argv[1:]:
            p = Path(arg)
            # 三种入参：文件、目录、glob 模式（相对或绝对）
            if p.is_file():
                all_issues.extend(analyze_header(str(p)))
                continue
            if p.is_dir():
                for f in sorted(p.rglob('*.h')):
                    if f.is_file():
                        all_issues.extend(analyze_header(str(f)))
                continue
            # glob: 分离基目录 + 相对模式
            anchor = Path(p.anchor) if p.is_absolute() else Path('.')
            try:
                rel = p.relative_to(anchor) if p.is_absolute() else p
            except ValueError:
                rel = p
            for f in anchor.glob(str(rel)):
                if f.is_file():
                    all_issues.extend(analyze_header(str(f)))

        print_report(all_issues)

if __name__ == '__main__':
    main()
