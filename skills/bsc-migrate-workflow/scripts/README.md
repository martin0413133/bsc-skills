# scripts/

辅助脚本，配合 `bsc-migrate-workflow` 各阶段使用。

| 脚本 | 阶段 | 用途 |
|---|---|---|
| `migrate.py` | orchestrator | 一键串起阶段 2–6 |
| `collect-files.py` | 4 | 按文件聚合编译日志里的错误 / 告警 |
| `add-safe.py` | 4 之前（preflight） | 批量给 .c/.h 里的函数定义加 `SAFE`，强制打开 BSC 严格检查 |

---

## `add-safe.py` — 强制 SAFE，让错误数变诚实

### 为什么需要

BSC 函数体没有 `SAFE` 修饰时**默认是 UNSAFE 的**——借用 / 所有权 / 安全区规则全部跳过检查。

这意味着 `clang -x bsc -fsyntax-only` 报出来的错误数严重低估真实迁移工作量：很多潜在的所有权 / 借用错误被「默认 UNSAFE」掩盖了。

`add-safe.py` 给每个函数定义批量加 `SAFE`，把检查统一打开。**第一遍跑完错误数会暴涨**（这就是它的目的：把藏的问题挖出来），然后才能按 collect-files / parse-warnings 的优先级清理。

### 安装依赖

脚本默认用 **tree-sitter** 做 AST 解析（比正则准）；没装会自动降级到正则。装 tree-sitter：

```bash
# 路 1：系统级（sudo）
sudo apt update
sudo apt install -y python3-pip
pip3 install --break-system-packages tree-sitter tree-sitter-c

# 路 2：venv（不用 sudo 装 pip，但仍要 sudo 装 python3-venv）
sudo apt install -y python3-venv
python3 -m venv ~/.bsc-venv
~/.bsc-venv/bin/pip install tree-sitter tree-sitter-c
# 后续用 ~/.bsc-venv/bin/python 跑脚本
```

验证：

```bash
python3 -c "import tree_sitter; from tree_sitter_c import language; tree_sitter.Parser(tree_sitter.Language(language())); print('OK')"
```

期望输出 `OK`。

> 如果没法安装 tree-sitter，直接 `--regex` 也能跑——准确率稍低（少数 K&R 风格 / 宏遮蔽返回类型的函数可能漏掉），但 lighttpd 这种现代 C 风格大概率结果一致。

### 使用

```bash
# 干跑（dry-run，默认；只报告，不写文件）
python3 add-safe.py /path/to/project/src

# 实际写
python3 add-safe.py /path/to/project/src --apply

# 输出 _Safe 原语而非 SAFE 宏（项目没用 bsc_compat 时）
python3 add-safe.py /path/to/project/src --apply --keyword _Safe

# 只处理特定 glob
python3 add-safe.py /path/to/project/src --include 'http_*.c'

# .c 和 .h 都处理
python3 add-safe.py /path/to/project/src --include '*.{c,h}'

# 强制走正则后端（即便 tree-sitter 装了）
python3 add-safe.py /path/to/project/src --regex
```

### 输出示例

```
Processed 87 files (tree-sitter backend).
  candidates examined : 1342
  already annotated   : 23
  ADDED  SAFE       : 1319

Top changed files (by add count):
  src/mod_webdav.c: +183  (already: 0, examined: 183)
  src/configfile.c: +96   (already: 0, examined: 96)
  ...

(dry run; re-run with --apply to modify in place)
```

### 注意

- **错误数会暴涨**。这是脚本的目的，**不是 bug**。原来"隐式 UNSAFE"挡掉的所有权 / 借用问题现在全部暴露。
- 工作流：跑完 `--apply` 后，立刻跑阶段 4 收集 build.log，按 collect-files 的文件优先级用 sub-agent 并行清理。
- 不动函数指针 typedef、struct 内的函数指针字段——这些走 `bsc-header-check`。
- 不动函数声明（.h 里的原型）——只动定义（.c 里有 body 的）。.h 的 SAFE 同步走 `bsc-header-check`。

### 输出影响示例（lighttpd 1.4）

| 阶段 | BSC 错误数 |
|---|---|
| baseline（无 SAFE） | 1070 |
| 跑 `add-safe.py --apply src/` | **预计 3000–5000**（实测请用户跑一遍补回数据） |
| 按 collect-files 优先级清完 | → 收敛到 0 |

### 已知边界情况

tree-sitter-c 不识别 BSC 关键字（`_Safe`/`_Owned`/`_Borrow`/`_Const`/`_Mut`/`_ArrayElem`/`_Nullable`/`_Nonnull`），脚本在解析前把它们替换成等长空格让 AST 干净，但仍可能踩到的两类场景：

- **函数式属性宏（`__attribute_nonnull__()`）紧贴函数定义**：tree-sitter 会把它当成函数声明符，导致 declarator 字段错误。检测改用 `body` 字段（编译块起始 `{`）取 preamble，覆盖这种情况。
- **首行只有 `_Safe`，其余在下一行**（如 `_Safe void foo() {...}`）：sanitize 后 function_definition 起点在 `void` 处，preamble 不含 `_Safe`。脚本会向上回看到上一个 `}`/`;` 边界，剔除注释后再 grep，捕到 `_Safe`。

`#if 0` 包裹的死代码会被 tree-sitter 当成普通函数定义，从而被加上 SAFE。无害（块本来就不编译），但下次清告警时会看到。
