#!/usr/bin/env python3
"""
add-safe.py — Prepend `SAFE` (or `_Safe`) to every function definition in
.c/.h files so BSC strict checking applies uniformly.

Why: without `SAFE`, a function body is implicitly UNSAFE under BSC and the
borrow / ownership / safe-zone rules are NOT enforced. The error count from
`clang -x bsc -fsyntax-only` then dramatically underreports real migration
work. Forcing every function `SAFE` makes the count honest.

Parser: tree-sitter (tree-sitter-c). Falls back to a regex pass with --regex
or when tree-sitter isn't installed (with a warning).

Dependencies:
    pip3 install tree-sitter tree-sitter-c

Usage:
    # Dry run on a directory (default; reports only, doesn't modify)
    python3 add-safe.py /path/to/project/src

    # Apply changes in place
    python3 add-safe.py /path/to/project/src --apply

    # Emit raw `_Safe` instead of macro `SAFE`
    python3 add-safe.py /path/to/project/src --apply --keyword _Safe

    # Restrict to a glob (default: *.c)
    python3 add-safe.py /path/to/project/src --include 'http_*.c'

    # Both .c and .h
    python3 add-safe.py /path/to/project/src --include '*.{c,h}'

    # Force regex fallback (skip tree-sitter even if installed)
    python3 add-safe.py /path/to/project/src --regex

What it does:
    - Walks the tree-sitter AST of each file
    - Finds every `function_definition` node
    - Skips any whose modifier list already contains _Safe / _Unsafe / SAFE / UNSAFE
    - Inserts `SAFE ` at the start of the return-type tokens
      (after `static` / `inline` / `__attribute__(...)` and other prefixes)

Limitations:
    - Does NOT touch typedef'd function pointers or function-pointer fields in
      structs — those need manual SAFE annotation per bsc-header-check.
    - Does NOT touch function declarations (prototypes) in headers; only
      definitions get SAFE. Use bsc-header-check to align the headers separately.
    - Adding SAFE will make BSC reject code that uses raw `&x`, `*raw_ptr`,
      `NULL` in safe zones, etc. That's the *point* — you now see what needs
      migration. Expect the error count to spike, not drop, on first run.
"""

from __future__ import annotations
import argparse
import re
import sys
from pathlib import Path
from typing import Tuple

# ----------------------- tree-sitter backend -----------------------

def _ts_backend():
    """Return (Language, Parser, query) or None if tree-sitter not installed."""
    try:
        import tree_sitter
        from tree_sitter_c import language as c_lang
    except ImportError:
        return None
    Language = tree_sitter.Language
    Parser = tree_sitter.Parser
    lang = Language(c_lang())
    parser = Parser(lang)
    return lang, parser


# BSC keywords that tree-sitter-c misparses as identifiers (e.g. _Safe ends up
# in a separate ERROR/declaration node, breaking the "already annotated" check
# and the insertion point). Neutralizing them before parsing — by replacing
# each occurrence with same-length whitespace so byte offsets are preserved —
# lets tree-sitter produce a clean function_definition AST while the original
# source is still used for detection and insertion.
_BSC_PARSE_HOSTILE_RE = re.compile(
    rb'\b(_Safe|_Unsafe|_Owned|_Borrow|_Const|_Mut|_ArrayElem|_Nullable|_Nonnull)\b'
)


def _sanitize_for_parse(src: bytes) -> bytes:
    """Replace BSC keywords with same-length spaces so tree-sitter-c parses
    cleanly. Byte offsets are preserved, so AST positions map 1:1 to original."""
    return _BSC_PARSE_HOSTILE_RE.sub(lambda m: b' ' * (m.end() - m.start()), src)


def _ts_collect_functions(parser, lang, src: bytes):
    """Walk tree and yield function_definition nodes."""
    tree = parser.parse(src)
    nodes = []
    cursor = tree.walk()
    visited_children = False
    while True:
        if not visited_children:
            n = cursor.node
            if n.type == 'function_definition':
                nodes.append(n)
                # Don't descend into nested functions (rare in C; never in lighttpd-style)
                if not cursor.goto_first_child():
                    if not cursor.goto_next_sibling():
                        visited_children = True
                else:
                    visited_children = False
            else:
                if not cursor.goto_first_child():
                    if not cursor.goto_next_sibling():
                        visited_children = True
                else:
                    visited_children = False
        else:
            if cursor.goto_next_sibling():
                visited_children = False
            elif not cursor.goto_parent():
                break
    return nodes


_SAFETY_RE = re.compile(rb'\b(_Safe|_Unsafe|SAFE|UNSAFE)\b')
_BLOCK_COMMENT_RE = re.compile(rb'/\*.*?\*/', re.DOTALL)
_LINE_COMMENT_RE = re.compile(rb'//[^\n]*')
_COMPAT_INCLUDE_RE = re.compile(rb'^\s*#\s*include\s*[<"]([^>"]*bsc[-_]compat[^>"]*\.h)[>"]', re.MULTILINE)
_ANY_INCLUDE_RE = re.compile(rb'^\s*#\s*include\b[^\n]*\n', re.MULTILINE)


def _strip_c_comments(b: bytes) -> bytes:
    return _LINE_COMMENT_RE.sub(b'', _BLOCK_COMMENT_RE.sub(b' ', b))


def _needs_compat_include(src: bytes) -> bool:
    """True if src is missing an include of any bsc_compat-like header."""
    stripped = _strip_c_comments(src)
    return _COMPAT_INCLUDE_RE.search(stripped) is None


def _insert_compat_include(src: bytes, include_line: bytes) -> bytes:
    """Insert `include_line` after the FIRST top-level `#include`.
    Picking the LAST `#include` would often land inside a `#if/#elif` block
    (project files commonly include backend-specific headers conditionally
    near the bottom of the include cluster). The first include — usually
    `#include "first.h"` or `<stdio.h>` — is reliably outside any
    conditional, so the inserted line is always active."""
    m = _ANY_INCLUDE_RE.search(src)
    if m is not None:
        return src[:m.end()] + include_line + src[m.end():]
    return include_line + src


def _function_already_annotated(func_node, src: bytes) -> bool:
    """Look for an existing SAFE/_Safe/UNSAFE marker that belongs to this
    function. Checks two regions:
      1) inside the function_definition node, between its start and the body
         opening brace — the body field is more reliable than the declarator
         when a `__attribute_nonnull__()`-style macro confuses tree-sitter into
         picking the macro call as the declarator
      2) the source between the previous `}` or `;` boundary and the start of
         the node — needed because BSC keywords on a leading line sometimes
         end up in a separate AST node above function_definition, even after
         sanitization (e.g. `_Safe` left of `void foo() {...}` yields a
         function_definition that starts at `void`)."""
    body = func_node.child_by_field_name('body')
    inner_end = body.start_byte if body is not None else func_node.end_byte
    preamble = _strip_c_comments(src[func_node.start_byte:inner_end])
    if _SAFETY_RE.search(preamble):
        return True
    start = func_node.start_byte
    cut = max(0, start - 1024)
    region = _strip_c_comments(src[cut:start])
    boundary = max(region.rfind(b'}'), region.rfind(b';'))
    if boundary >= 0:
        region = region[boundary + 1:]
    return bool(_SAFETY_RE.search(region))


def _process_ts(path: Path, apply: bool, keyword: str, parser, lang,
                inject_include: bytes = b'') -> Tuple[int, int, int]:
    src = path.read_bytes()
    sanitized = _sanitize_for_parse(src)
    nodes = _ts_collect_functions(parser, lang, sanitized)
    n_examined = len(nodes)
    n_already = 0
    n_added = 0
    insertions = []
    for node in nodes:
        if _function_already_annotated(node, src):
            n_already += 1
            continue
        insertions.append((node.start_byte, (keyword + ' ').encode()))
        n_added += 1
    if not (apply and (insertions or inject_include)):
        return n_examined, n_already, n_added
    out = bytearray(src)
    for off, data in sorted(insertions, key=lambda x: -x[0]):
        out[off:off] = data
    new_src = bytes(out)
    if inject_include and insertions and _needs_compat_include(new_src):
        new_src = _insert_compat_include(new_src, inject_include)
    path.write_bytes(new_src)
    return n_examined, n_already, n_added


# ----------------------- regex fallback backend -----------------------

_SAFETY_RE_TXT = re.compile(r'\b(_Safe|_Unsafe|SAFE|UNSAFE)\b')

_ATTR_LINE_RE = re.compile(
    r'^\s*('
    r'__attribute__\s*\(\(.*\)\)'
    r'|__attribute_[a-zA-Z_]+\s*(?:\(\)\s*)?'
    r')\s*(?:$|\\\s*$)'
)

_SKIP_PREFIX = ('#', '//', '/*', '*', '}', ';')
_NON_FUNC_NAMES = {
    'if', 'while', 'for', 'switch', 'do', 'return', 'sizeof', 'typeof',
    '_Static_assert', 'static_assert',
}


def _is_attr_line(line: str) -> bool:
    return bool(_ATTR_LINE_RE.match(line))


def _is_function_def_header(header: str) -> bool:
    h = re.sub(r'/\*.*?\*/', ' ', header, flags=re.DOTALL)
    h = re.sub(r'//.*', ' ', h)
    h = ' '.join(h.split())
    if '{' not in h:
        return False
    m = re.search(r'([a-zA-Z_]\w*)\s*\(', h)
    if not m:
        return False
    name = m.group(1)
    if name in _NON_FUNC_NAMES:
        return False
    before = h[:m.start()].rstrip()
    if not before or not re.search(r'\w', before) or '=' in before:
        return False
    return True


def _find_brace(lines, start_idx, max_lookahead):
    end = min(start_idx + max_lookahead, len(lines))
    for j in range(start_idx, end):
        ln = re.sub(r'"[^"]*"', '', lines[j])
        if ';' in ln:
            return -1
        if '{' in ln:
            return j
    return -1


def _process_regex(path: Path, apply: bool, keyword: str,
                   inject_include: bytes = b'') -> Tuple[int, int, int]:
    text = path.read_text()
    lines = text.split('\n')
    out = []
    n_examined = n_already = n_added = 0
    i = 0
    while i < len(lines):
        line = lines[i]
        if _is_attr_line(line):
            out.append(line)
            i += 1
            continue
        stripped = line.lstrip()
        if (not stripped
                or line[:1].isspace()
                or any(stripped.startswith(p) for p in _SKIP_PREFIX)):
            out.append(line)
            i += 1
            continue
        brace = _find_brace(lines, i, 16)
        if brace < 0:
            out.append(line)
            i += 1
            continue
        header = '\n'.join(lines[i:brace + 1])
        if not _is_function_def_header(header):
            out.append(line)
            i += 1
            continue
        n_examined += 1
        if _SAFETY_RE_TXT.search(header):
            n_already += 1
            out.extend(lines[i:brace + 1])
            i = brace + 1
            continue
        out.append(f'{keyword} {lines[i]}')
        out.extend(lines[i + 1:brace + 1])
        n_added += 1
        i = brace + 1
    new_text = '\n'.join(out)
    if apply and n_added > 0:
        new_bytes = new_text.encode()
        if inject_include and _needs_compat_include(new_bytes):
            new_bytes = _insert_compat_include(new_bytes, inject_include)
        path.write_bytes(new_bytes)
    return n_examined, n_already, n_added


# ----------------------- driver -----------------------

# ---------------------------------------------------------------------------
# Header refresh: ensure the project bsc_compat.h defines SAFE/OWNED/... so the
# SAFE the script inserts actually compiles. lighttpd-style projects ship a
# bsc_compat.h that defines ONLY the BSC primitives (`_Safe`, `_Owned`, ...);
# without a refresh step, every inserted SAFE becomes `unknown type name 'SAFE'`.

_REFRESH_MARK = b'/* added by add-safe.py: uppercase-macro shim for SAFE/OWNED/... */'

# Single, idempotent block. Re-running is a no-op (marker detected).
# Includes (a) modifier-macro aliases over BSC primitives, (b) cast helpers
# that the bsc-clean-warnings SKILL relies on at every type-mismatch fix.
_REFRESH_BLOCK = b"""
""" + _REFRESH_MARK + b"""
#ifdef __bishengc
#  ifndef SAFE
#    define SAFE        _Safe
#    define UNSAFE      _Unsafe
#    define OWNED       _Owned
#    define BORROW      _Borrow
#    define BSC_CONST   _Const
#    define MUT         _Mut
#    define OWNED_ARRAY    _Owned _ArrayElem
#    define BORROW_ARRAY   _Borrow _ArrayElem
#    define VOS_NULL_PTR   nullptr
     /* Cast helpers. Pass the FULL pointee type (including '*' and cv-qualifiers)
      *   GET_BORROW_FROM_PTR(const char *, p)  ->  _Unsafe((const char *_Borrow)p)
      *   BSC_INT_TO_ENUM(http_method_t, i)     ->  _Unsafe((http_method_t)i) */
#    define GET_BORROW_FROM_PTR(T, p)   _Unsafe((T _Borrow)(p))
#    define BSC_INT_TO_ENUM(T, v)       _Unsafe((T)(v))
#  endif
#else
#  ifndef SAFE
#    define SAFE
#    define UNSAFE
#    define OWNED
#    define BORROW
#    define BSC_CONST
#    define MUT
#    define OWNED_ARRAY
#    define BORROW_ARRAY
#    define VOS_NULL_PTR   NULL
#    define GET_BORROW_FROM_PTR(T, p)   ((T)(p))
#    define BSC_INT_TO_ENUM(T, v)       ((T)(v))
#  endif
#endif
/* end add-safe.py block */
"""


_PROJECT_ROOT_MARKERS = ('.git', 'CMakeLists.txt', 'Makefile.am', 'meson.build',
                         'configure.ac', 'pyproject.toml', 'package.json')


def _project_root_for(path: Path) -> Path:
    """Walk up from `path` until a project-root marker is found. If none found
    within 8 ancestors, fall back to the path's directory itself (refuse to
    cross into the user home / filesystem root)."""
    cur = path.resolve()
    if cur.is_file():
        cur = cur.parent
    start = cur
    for _ in range(8):
        for m in _PROJECT_ROOT_MARKERS:
            if (cur / m).exists():
                return cur
        if cur == cur.parent:
            break
        cur = cur.parent
    return start


def _find_project_compat_headers(paths):
    """Locate bsc_compat.h-like files in the projects enclosing the input paths.
    Search is limited to each input's project root (closest ancestor with a
    .git/Makefile/CMakeLists.txt/... marker) — never escapes that boundary,
    so it cannot rewrite unrelated sibling projects under $HOME."""
    seen_roots, roots = set(), []
    for p in paths:
        root = _project_root_for(Path(p))
        if root not in seen_roots:
            seen_roots.add(root)
            roots.append(root)
    seen_files, results = set(), []
    for root in roots:
        try:
            candidates = []
            for pat in ('bsc_compat*.h', '**/bsc_compat*.h', 'bsc-compat*.h', '**/bsc-compat*.h'):
                candidates.extend(root.glob(pat))
        except (PermissionError, OSError):
            continue
        for c in candidates:
            try:
                rp = c.resolve()
            except OSError:
                continue
            if rp in seen_files:
                continue
            seen_files.add(rp)
            try:
                if rp.stat().st_size > 256 * 1024:
                    continue
            except OSError:
                continue
            results.append(rp)
    return results


def _refresh_compat_header(path: Path, apply: bool) -> Tuple[bool, str]:
    """Append the uppercase-macro shim to a bsc_compat.h if it doesn't already
    define SAFE. Returns (changed, reason)."""
    try:
        data = path.read_bytes()
    except OSError as e:
        return False, f'read failed: {e}'
    if _REFRESH_MARK in data:
        return False, 'already refreshed'
    if re.search(rb'^\s*#\s*define\s+SAFE\b', data, re.MULTILINE):
        return False, 'SAFE already defined elsewhere'
    new_data = data
    if not new_data.endswith(b'\n'):
        new_data += b'\n'
    new_data += _REFRESH_BLOCK
    if apply:
        path.write_bytes(new_data)
    return True, 'added macros'


def expand_paths(paths, include_glob):
    files = []
    for p in paths:
        path = Path(p)
        if path.is_file():
            files.append(path)
        elif path.is_dir():
            files.extend(sorted(path.rglob(include_glob)))
        else:
            print(f'WARN: {p} not found', file=sys.stderr)
    return files


def main():
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument('paths', nargs='+', help='Files or directories to process')
    ap.add_argument('--apply', action='store_true',
                    help='Modify files in place (default: dry run)')
    ap.add_argument('--keyword', default='SAFE',
                    help='Annotation to insert (default: SAFE — the dual-compile '
                         'macro; --refresh-headers ensures the project bsc_compat.h '
                         'defines it. Override with _Safe to emit the raw BSC '
                         'primitive instead.)')
    ap.add_argument('--refresh-headers', action='store_true', default=True,
                    help='Before inserting SAFE, refresh the project bsc_compat.h '
                         'to ensure SAFE/UNSAFE/OWNED/BORROW/... macros are '
                         'defined (default: on; pass --no-refresh-headers to skip)')
    ap.add_argument('--no-refresh-headers', dest='refresh_headers',
                    action='store_false',
                    help='Disable --refresh-headers')
    ap.add_argument('--include', default='*.c',
                    help='Glob for directory mode (default: *.c; use *.{c,h} for both)')
    ap.add_argument('--regex', action='store_true',
                    help='Force regex fallback even if tree-sitter is installed')
    args = ap.parse_args()

    backend = None if args.regex else _ts_backend()
    if backend is None and not args.regex:
        print('NOTE: tree-sitter not available — falling back to regex backend.\n'
              '      Install with: pip install tree-sitter tree-sitter-c\n',
              file=sys.stderr)

    inject_include = b''
    if args.refresh_headers and args.keyword == 'SAFE':
        headers = _find_project_compat_headers(args.paths)
        if not headers:
            print('NOTE: --refresh-headers on, but no bsc_compat*.h found near input paths.\n'
                  '      Continuing without refresh. If your project has no compat header,\n'
                  '      the inserted SAFE will fail to compile until you add one.',
                  file=sys.stderr)
        for h in headers:
            changed, reason = _refresh_compat_header(h, args.apply)
            mark = 'REFRESHED' if (changed and args.apply) else ('would refresh' if changed else 'skip')
            print(f'[header] {h} : {mark} ({reason})')
        # Pick the first compat header as the include target. Use just the
        # basename — the project's existing include search paths handle it.
        if headers:
            inject_include = f'#include "{headers[0].name}"\n'.encode()

    # Crude {c,h} brace expansion in include
    if '{' in args.include and '}' in args.include:
        head, _, rest = args.include.partition('{')
        opts, _, tail = rest.partition('}')
        globs = [head + o + tail for o in opts.split(',')]
    else:
        globs = [args.include]

    all_files = []
    for g in globs:
        all_files.extend(expand_paths(args.paths, g))
    seen, files = set(), []
    for f in all_files:
        rp = f.resolve()
        if rp not in seen:
            seen.add(rp)
            files.append(f)

    if backend is None:
        process = lambda f: _process_regex(f, args.apply, args.keyword, inject_include)
    else:
        lang, parser = backend
        process = lambda f: _process_ts(f, args.apply, args.keyword, parser, lang, inject_include)

    total_examined = total_already = total_added = 0
    affected = []
    for f in files:
        try:
            ex, al, ad = process(f)
        except Exception as e:
            print(f'ERROR processing {f}: {e}', file=sys.stderr)
            continue
        total_examined += ex
        total_already += al
        total_added += ad
        if ad or al:
            affected.append((f, ex, al, ad))

    backend_name = 'tree-sitter' if backend else 'regex'
    print(f'\nProcessed {len(files)} files ({backend_name} backend).')
    print(f'  candidates examined : {total_examined}')
    print(f'  already annotated   : {total_already}')
    label = 'would add' if not args.apply else 'ADDED'
    print(f'  {label} {args.keyword:6}    : {total_added}')

    if affected:
        print('\nTop changed files (by add count):')
        for f, ex, al, ad in sorted(affected, key=lambda r: -r[3])[:20]:
            print(f'  {f}: +{ad}  (already: {al}, examined: {ex})')

    if not args.apply and total_added:
        print('\n(dry run; re-run with --apply to modify in place)')


if __name__ == '__main__':
    main()
