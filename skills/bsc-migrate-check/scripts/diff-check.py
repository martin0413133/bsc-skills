#!/usr/bin/env python3
"""对比 bep 和迁移后的同名 .c/.h 文件，找出行为变更"""
import re
import sys
from pathlib import Path
from dataclasses import dataclass, field
from typing import List, Dict

# 大写宏：非 BSC 下为空，BSC 下展开为修饰词
MACROS = re.compile(r'\b(BORROW|OWNED|CONST|MUT)\b')

# BSC 修饰词
BSC_MODS = re.compile(
    r'\b(_Borrow|_Owned|_Safe|_Unsafe|_Nullable|_Nonnull|_ArrayElem|_Const|_Mut)\b'
)

# 借用创建
BORROW_CREATE = re.compile(r'&(_Const|_Mut|CONST|MUT)\s')

@dataclass
class Change:
    line_no: int
    category: str  # 'safe', 'macro-only', 'review', 'behavior'
    original: str
    migrated: str
    description: str

@dataclass
class FileReport:
    filename: str
    changes: List[Change] = field(default_factory=list)

    @property
    def safe_count(self):
        return len([c for c in self.changes if c.category == 'safe'])

    @property
    def macro_count(self):
        return len([c for c in self.changes if c.category == 'macro-only'])

    @property
    def review_count(self):
        return len([c for c in self.changes if c.category == 'review'])

    @property
    def behavior_count(self):
        return len([c for c in self.changes if c.category == 'behavior'])

def normalize(line: str) -> str:
    """移除所有 BSC 修饰词和宏，得到裸代码"""
    result = MACROS.sub('', line)
    result = BSC_MODS.sub('', result)
    result = BORROW_CREATE.sub('&', result)
    return re.sub(r'\s+', ' ', result).strip()

def classify(orig: str, mig: str) -> str:
    """分类修改类型"""
    orig_bare = normalize(orig)
    mig_bare = normalize(mig)

    # 裸代码一样 → 纯标注
    if orig_bare == mig_bare:
        return 'safe'

    # 检查是否只是 BORROW/_Borrow 命名差异
    orig_no_macro = MACROS.sub('', orig)
    mig_no_bsc = BSC_MODS.sub('', mig)
    orig_clean = re.sub(r'\s+', ' ', orig_no_macro).strip()
    mig_clean = re.sub(r'\s+', ' ', mig_no_bsc).strip()
    if orig_clean == mig_clean:
        return 'macro-only'

    # 地址传递方式变了
    if '&_Const' in mig or '&_Mut' in mig or 'CONST' in mig or 'MUT' in mig:
        return 'review'

    # 指针类型变了（原始没有对应宏）
    if ('_Borrow' in mig and 'BORROW' not in orig) or \
       ('BORROW' in mig and '_Borrow' not in orig):
        return 'review'
    if ('_Owned' in mig and 'OWNED' not in orig) or \
       ('OWNED' in mig and '_Owned' not in orig):
        return 'review'

    return 'behavior'

def get_description(orig: str, mig: str, category: str) -> str:
    """生成修改描述"""
    if category == 'safe':
        return '纯标注，行为不变'
    if category == 'macro-only':
        return '宏命名差异，行为不变'

    if category == 'review':
        if '&_Const' in mig or '&_Mut' in mig or 'CONST' in mig or 'MUT' in mig:
            return '地址传递方式变更'
        if '_Borrow' in mig or 'BORROW' in mig:
            return '指针类型变更'
        if '_Owned' in mig or 'OWNED' in mig:
            return '指针类型变更'
        if '_Safe' in mig or '_Unsafe' in mig:
            return '安全区变更'

    return '行为变更'

def diff_files(orig_path: str, mig_path: str) -> FileReport:
    """对比两个文件"""
    with open(orig_path, encoding='utf-8', errors='ignore') as f:
        orig_lines = f.readlines()
    with open(mig_path, encoding='utf-8', errors='ignore') as f:
        mig_lines = f.readlines()

    report = FileReport(filename=Path(orig_path).name)

    max_len = max(len(orig_lines), len(mig_lines))
    for i in range(max_len):
        o = orig_lines[i].rstrip('\n') if i < len(orig_lines) else ''
        m = mig_lines[i].rstrip('\n') if i < len(mig_lines) else ''

        if o != m:
            cat = classify(o, m)
            desc = get_description(o, m, cat)
            report.changes.append(Change(i + 1, cat, o, m, desc))

    return report

def print_report(report: FileReport, orig_path: str, mig_path: str):
    """输出单文件报告"""
    print(f"{'=' * 60}")
    print(f"对比：{orig_path}")
    print(f"  →：{mig_path}")
    print(f"共 {len(report.changes)} 处修改")
    print(f"  ✅ 安全：{report.safe_count}")
    print(f"  ✅ 宏差异：{report.macro_count}")
    print(f"  ⚠️  审视：{report.review_count}")
    print(f"  ❌ 变更：{report.behavior_count}")

    if report.behavior_count > 0:
        print(f"\n❌ 行为变更（必须修复）：")
        for c in report.changes:
            if c.category == 'behavior':
                print(f"  L{c.line_no}: {c.description}")
                print(f"    原：{c.original}")
                print(f"    现：{c.migrated}")

    if report.review_count > 0:
        print(f"\n⚠️  需要审视：")
        for c in report.changes:
            if c.category == 'review':
                print(f"  L{c.line_no}: {c.description}")
                print(f"    原：{c.original}")
                print(f"    现：{c.migrated}")

    print()

def print_summary(reports: List[FileReport]):
    """输出汇总"""
    total = sum(len(r.changes) for r in reports)
    safe = sum(r.safe_count for r in reports)
    macro = sum(r.macro_count for r in reports)
    review = sum(r.review_count for r in reports)
    behavior = sum(r.behavior_count for r in reports)

    print(f"{'=' * 60}")
    print(f"汇总：{len(reports)} 个文件")
    print(f"共 {total} 处修改")
    print(f"  ✅ 安全：{safe}")
    print(f"  ✅ 宏差异：{macro}")
    print(f"  ⚠️  审视：{review}")
    print(f"  ❌ 变更：{behavior}")

    if behavior > 0:
        print(f"\n❌ 有 {behavior} 处行为变更需要修复")

    if review > 0:
        print(f"⚠️  有 {review} 处需要审视")

def main():
    if len(sys.argv) < 3:
        print("用法：")
        print("  diff-check.py <bep_dir> <migrated_dir>  # 目录对比")
        print("  diff-check.py <original.c> <migrated.c>  # 单文件对比")
        sys.exit(1)

    a = Path(sys.argv[1])
    b = Path(sys.argv[2])

    reports = []

    if a.is_file() and b.is_file():
        # 单文件模式
        report = diff_files(str(a), str(b))
        reports.append(report)
        print_report(report, str(a), str(b))
    elif a.is_dir() and b.is_dir():
        # 目录模式：递归按相对路径匹配（real-world 项目都有 src/, include/ 等子目录）
        # 跳过常见生成目录避免噪音
        SKIP = {'build', 'build-cmake', 'build-meson', 'build-scons',
                '.git', '.svn', 'node_modules', 'cmake-build-debug',
                'cmake-build-release', 'out', 'dist'}
        for ext in ('*.c', '*.h'):
            for f in sorted(a.rglob(ext)):
                if any(part in SKIP for part in f.parts):
                    continue
                rel = f.relative_to(a)
                mig = b / rel
                if mig.exists():
                    report = diff_files(str(f), str(mig))
                    reports.append(report)
                    print_report(report, str(f), str(mig))
    else:
        print(f"错误：{a} 或 {b} 不存在")
        sys.exit(1)

    if len(reports) > 1:
        print_summary(reports)

if __name__ == '__main__':
    main()
