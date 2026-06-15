#!/usr/bin/env python3
"""从编译日志中收集需要清理的文件"""
import re
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

@dataclass
class FileInfo:
    path: str
    warning_count: int
    error_count: int
    categories: dict

def parse_build_log(log_file: str) -> dict:
    """解析编译日志，按文件统计告警"""
    files = defaultdict(lambda: FileInfo("", 0, 0, defaultdict(int)))

    pattern = r'(.+?):(\d+):(\d+): (error|warning): (.+)'

    with open(log_file, encoding='utf-8', errors='ignore') as f:
        for line in f:
            m = re.search(pattern, line)
            if m:
                filepath = m.group(1)
                level = m.group(4)
                message = m.group(5)

                if filepath not in files:
                    files[filepath] = FileInfo(filepath, 0, 0, defaultdict(int))

                if level == 'error':
                    files[filepath].error_count += 1
                else:
                    files[filepath].warning_count += 1

                # 分类顺序对齐 parse-warnings.py：先判 type-mismatch（覆盖
                # "incompatible _Borrow types"、"incompatible _Owned types" 这类
                # 看着像 borrow/owned 但实际是类型转换失败的诊断），再判 borrow/
                # ownership 等具体类别。
                msg_lower = message.lower()
                if any(k in msg_lower for k in [
                        'incompatible', 'cast', 'conversion', 'forbidden in the safe zone']):
                    files[filepath].categories['type-mismatch'] += 1
                elif any(k in msg_lower for k in [
                        'cannot borrow', 'is borrowed', 'mut borrow',
                        'mutable borrow', 'immutable borrow',
                        'does not live long enough', 'no _borrow qualified',
                        'subscript of _borrow']):
                    files[filepath].categories['borrow'] += 1
                elif any(k in msg_lower for k in [
                        'moved', 'use of all moved', 'memory leak', 'use after move']):
                    files[filepath].categories['ownership'] += 1
                elif any(k in msg_lower for k in ['nullable', 'nonnull', 'null pointer']):
                    files[filepath].categories['nullable'] += 1
                elif any(k in msg_lower for k in ['uninitialized', 'must be initialized']):
                    files[filepath].categories['init'] += 1
                elif any(k in msg_lower for k in [
                        'safe zone', 'unsafe', 'operator is forbidden']):
                    files[filepath].categories['safe-zone'] += 1
                else:
                    files[filepath].categories['other'] += 1

    return dict(files)

def print_report(files: dict):
    """输出报告"""
    if not files:
        print("✅ 无告警")
        return

    # 按告警数量排序
    sorted_files = sorted(files.values(), key=lambda x: x.warning_count + x.error_count, reverse=True)

    total_warnings = sum(f.warning_count for f in files.values())
    total_errors = sum(f.error_count for f in files.values())

    print(f"共 {len(files)} 个文件，{total_errors} 个错误，{total_warnings} 个告警\n")

    print("文件列表（按告警数量排序）：")
    for f in sorted_files:
        total = f.warning_count + f.error_count
        cats = ", ".join(f"{k}:{v}" for k, v in f.categories.items() if v > 0)
        print(f"  {f.path}: {total} 个（{cats}）")

    # 输出可直接用的文件列表
    print("\n" + "="*60)
    print("可用于子 agent 调度的文件列表：")
    print("="*60)
    for f in sorted_files:
        if f.error_count == 0:  # 只有告警没有错误的文件可以并行修
            print(f'"{f.path}",')

def main():
    if len(sys.argv) < 2:
        print("用法：collect-files.py <build.log>")
        sys.exit(1)

    files = parse_build_log(sys.argv[1])
    print_report(files)

if __name__ == '__main__':
    main()
