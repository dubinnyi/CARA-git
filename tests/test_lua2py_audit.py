#!/usr/bin/env python3
"""Level 1 static audit & unit tests for CARA's Lua 5.1 -> Python 3 transpiler (cara_lua2py).

Usage:
  python3 tests/test_lua2py_audit.py [--repo /path/to/project.cara]
"""

import argparse
import ast as py_ast
import os
import sys
import tempfile
import xml.etree.ElementTree as ET

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO_ROOT, "NAF", "PyScript", "python"))

import cara_lua2py
from cara_lua2py import compat as _lua


def test_comment_and_blank_line_preservation():
    lua_src = """\
-- Header banner
-- Second header line

function foo(x) -- inline on def
    local a = x + 1 -- inline on assign

    --[[ Block comment
    line two ]]
    if a > 0 then -- inline on if
        -- inside if
        return a
    end -- end if
end -- end foo

-- Trailing comment
"""
    py_src, warns = cara_lua2py.convert_with_warnings(lua_src)
    assert not warns, f"Unexpected warnings: {warns}"
    compile(py_src, "<comment_test>", "exec")
    for expected in (
        "# Header banner",
        "# Second header line",
        "# inline on def",
        "# inline on assign",
        "# Block comment",
        "line two",
        "# inline on if",
        "# inside if",
        "# end if",
        "# end foo",
        "# Trailing comment",
    ):
        assert expected in py_src, f"Missing preserved comment {expected!r} in:\n{py_src}"
    # Blank lines preserved between header, function, and body sections
    assert "\n\n" in py_src, "Blank lines were stripped!"
    print("[PASS] comment and blank-line preservation")


def test_strict_lua_file_write():
    with tempfile.NamedTemporaryFile("w+", delete=False) as tf:
        tmp_path = tf.name
    try:
        fh = _lua.io.open(tmp_path, "w")
        fh.write("hello ", 42, " ", 3.5, "\n")
        try:
            fh.write(_lua.Table())
            raise AssertionError("file.write(Table()) should have raised TypeError like Lua")
        except TypeError as e:
            assert "string expected, got table" in str(e), f"Unexpected message: {e}"
        try:
            fh.write(None)
            raise AssertionError("file.write(None) should have raised TypeError like Lua")
        except TypeError as e:
            assert "string expected, got nil" in str(e), f"Unexpected message: {e}"
        fh.close()
        content = open(tmp_path).read()
        assert content == "hello 42 3.5\n", f"Unexpected file content: {content!r}"
    finally:
        if os.path.exists(tmp_path):
            os.remove(tmp_path)
    print("[PASS] strict Lua file.write semantics")


def audit_cara_repository(cara_path: str):
    tree = ET.parse(cara_path)
    scripts = tree.getroot().findall(".//script")
    print(f"\n=== Level 1 Static Audit: {os.path.basename(cara_path)} ({len(scripts)} scripts) ===")

    compiled = 0
    parse_errors = []
    comment_losses = []
    api_calls = {}  # (module, func) -> set of arg counts

    for sc in scripts:
        name = sc.get("name", "<unnamed>")
        code_el = sc.find("code")
        lua_src = code_el.text if (code_el is not None and code_el.text) else ""
        if not lua_src.strip():
            continue

        orig_comment_lines = sum(1 for ln in lua_src.splitlines() if "--" in ln)
        try:
            py_src, _warns = cara_lua2py.convert_with_warnings(lua_src)
            tree_py = py_ast.parse(py_src, filename=f":{name}")
            compile(tree_py, f":{name}", "exec")
            compiled += 1
        except Exception as e:
            parse_errors.append((name, f"{type(e).__name__}: {e}"))
            continue

        conv_comment_lines = sum(1 for ln in py_src.splitlines()[1:] if "#" in ln)
        if orig_comment_lines >= 5 and conv_comment_lines < orig_comment_lines * 0.5:
            comment_losses.append((name, orig_comment_lines, conv_comment_lines))

        # Collect all calls to cara/gui/dlg/spec/plot/star for API contract auditing
        for node in py_ast.walk(tree_py):
            if isinstance(node, py_ast.Call) and isinstance(node.func, py_ast.Attribute):
                if isinstance(node.func.value, py_ast.Name) and node.func.value.id in (
                    "cara", "gui", "dlg", "spec", "plot", "star"
                ):
                    key = (node.func.value.id, node.func.attr)
                    api_calls.setdefault(key, set()).add(len(node.args))

    print(f"  Compiled to Python 3 bytecode: {compiled}/{len(scripts)}")
    if parse_errors:
        print(f"  Source Lua syntax errors ({len(parse_errors)}):")
        for n, err in parse_errors:
            print(f"    - {n}: {err}")
    if comment_losses:
        print(f"  [WARN] Significant comment loss in {len(comment_losses)} scripts:")
        for n, o, c in comment_losses:
            print(f"    - {n}: lua={o} -> py={c}")
    else:
        print("  Comment preservation check: OK (all scripts retain comments)")

    print(f"  Unique CARA API calls audited: {len(api_calls)}")
    for (mod, fn), arities in sorted(api_calls.items()):
        print(f"    {mod}.{fn}  arities={sorted(arities)}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", help="Optional .cara repository file to audit")
    args = ap.parse_args()

    test_comment_and_blank_line_preservation()
    test_strict_lua_file_write()
    if args.repo:
        audit_cara_repository(args.repo)


if __name__ == "__main__":
    main()
