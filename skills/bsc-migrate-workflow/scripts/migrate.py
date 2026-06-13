#!/usr/bin/env python3
"""BSC 迁移工作流编排脚本"""
import argparse
import subprocess
import sys
from pathlib import Path

def run_cmd(cmd, desc):
    """运行命令并打印结果"""
    print(f"\n{'='*60}")
    print(f"📋 {desc}")
    print(f"{'='*60}")
    print(f"$ {cmd}\n")
    result = subprocess.run(cmd, shell=True, capture_output=False)
    return result.returncode == 0

def step_check(bep_dir, out_dir):
    """阶段 2：检查头文件"""
    script = Path(__file__).parent.parent.parent / "bsc-header-check/scripts/check-header.py"
    headers = list(Path(out_dir).glob("include/*.h"))

    if not headers:
        print("⚠️  未找到头文件")
        return True

    cmd = f"python3 {script} {' '.join(str(h) for h in headers)}"
    return run_cmd(cmd, "检查头文件标注")

def step_diff(bep_dir, out_dir):
    """阶段 3：对比行为"""
    script = Path(__file__).parent.parent.parent / "bsc-migrate-check/scripts/diff-check.py"
    cmd = f"python3 {script} {bep_dir} {out_dir}"
    return run_cmd(cmd, "对比行为一致性")

def step_build():
    """阶段 4：编译"""
    cmd = "bsc build 2>&1 | tee build.log"
    return run_cmd(cmd, "编译并收集告警")

def step_clean():
    """阶段 5：清理告警"""
    script = Path(__file__).parent.parent.parent / "bsc-clean-warnings/scripts/parse-warnings.py"
    cmd = f"python3 {script} build.log"
    return run_cmd(cmd, "分析告警")

def step_verify():
    """阶段 6：验证"""
    cmd = "bsc build 2>&1 | tee build2.log"
    success = run_cmd(cmd, "重新编译")

    if success:
        script = Path(__file__).parent.parent.parent / "bsc-clean-warnings/scripts/parse-warnings.py"
        cmd = f"python3 {script} build2.log"
        run_cmd(cmd, "检查剩余告警")

    return success

def main():
    parser = argparse.ArgumentParser(description="BSC 迁移工作流")
    parser.add_argument("--bep", required=True, help="bep 源码目录")
    parser.add_argument("--out", required=True, help="迁移输出目录")
    parser.add_argument("--step", choices=["check", "diff", "build", "clean", "verify", "all"],
                       default="all", help="执行哪个阶段")
    args = parser.parse_args()

    bep_dir = Path(args.bep).resolve()
    out_dir = Path(args.out).resolve()

    if not bep_dir.exists():
        print(f"❌ bep 目录不存在: {bep_dir}")
        sys.exit(1)
    if not out_dir.exists():
        print(f"❌ 输出目录不存在: {out_dir}")
        sys.exit(1)

    print(f"🚀 BSC 迁移工作流")
    print(f"   bep: {bep_dir}")
    print(f"   out: {out_dir}")

    if args.step == "all":
        steps = [
            ("check", "检查头文件标注"),
            ("diff", "对比行为一致性"),
            ("build", "编译收集告警"),
            ("clean", "分析告警"),
            ("verify", "验证修复"),
        ]
        for step_name, desc in steps:
            print(f"\n{'#'*60}")
            print(f"## 阶段: {desc}")
            print(f"{'#'*60}")

            if step_name == "check":
                step_check(bep_dir, out_dir)
            elif step_name == "diff":
                step_diff(bep_dir, out_dir)
            elif step_name == "build":
                step_build()
            elif step_name == "clean":
                step_clean()
            elif step_name == "verify":
                step_verify()
    elif args.step == "check":
        step_check(bep_dir, out_dir)
    elif args.step == "diff":
        step_diff(bep_dir, out_dir)
    elif args.step == "build":
        step_build()
    elif args.step == "clean":
        step_clean()
    elif args.step == "verify":
        step_verify()

if __name__ == '__main__':
    main()
