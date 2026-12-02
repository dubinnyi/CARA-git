#!/usr/bin/env python3
"""Level 4 Differential Testing ("Golden Master"): Legacy CARA (Lua 5.1) vs CARA (Python 3).

Runs the same real CARA repository scripts on BOTH binaries in headless offscreen mode
and compares output files and error behaviour line-by-line.

Usage:
  python3 tests/diff_lua_vs_py.py \
    --lua-cara ./build-qt6/CARA \
    --py-cara  ./build-py3/CARA \
    --repo     /path/to/project.cara
"""

import argparse
import difflib
import os
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def strip_missing_spectra(src_cara: str, dst_cara: str) -> int:
    """Create a temporary copy of .cara with missing external spectrum file nodes removed
    so legacy Lua CARA (whose Serializer always pops a QMessageBox) can load headlessly."""
    tree = ET.parse(src_cara)
    root = tree.getroot()
    removed = 0
    for proj in root.findall(".//project"):
        for spec_el in list(proj.findall("spectrum")):
            path = spec_el.get("path", "")
            if path and not os.path.exists(path):
                proj.remove(spec_el)
                removed += 1
    tree.write(dst_cara, encoding="iso-8859-1", xml_declaration=True)
    return removed


def run_cara(binary: str, cara_file: str, script_path: str, mode_flag: str = "-b",
             log_path: str = None, timeout_s: int = 30):
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    cmd = [binary, cara_file, mode_flag]
    if log_path:
        cmd.extend(["-g", log_path])
    cmd.append(script_path)
    proc = subprocess.run(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        env=env,
        timeout=timeout_s,
    )
    return proc.returncode, proc.stdout, proc.stderr


def compare_files(label: str, lua_file: str, py_file: str, sort_lines: bool = False) -> bool:
    if not os.path.exists(lua_file):
        print(f"  [FAIL] {label}: legacy Lua CARA did not create {lua_file}")
        return False
    if not os.path.exists(py_file):
        print(f"  [FAIL] {label}: Python 3 CARA did not create {py_file}")
        return False
    l_lines = open(lua_file, errors="replace").read().splitlines()
    p_lines = open(py_file, errors="replace").read().splitlines()
    if sort_lines:
        l_cmp, p_cmp = sorted(l_lines), sorted(p_lines)
    else:
        l_cmp, p_cmp = l_lines, p_lines

    if l_cmp == p_cmp:
        mode = "sorted-lines" if sort_lines else "exact byte-for-byte"
        print(f"  [MATCH] {label}: IDENTICAL ({len(l_lines)} lines, {mode})")
        return True

    diff = list(difflib.unified_diff(l_cmp, p_cmp, fromfile="lua", tofile="python", n=2))
    print(f"  [DIFF]  {label}: Lua={len(l_lines)} lines vs Python={len(p_lines)} lines ({len(diff)} diff lines):")
    for d in diff[:30]:
        print("   ", d)
    return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lua-cara", required=True, help="Path to legacy Lua CARA binary")
    ap.add_argument("--py-cara", required=True, help="Path to Python 3 CARA binary")
    ap.add_argument("--repo", required=True, help="Path to real .cara repository")
    args = ap.parse_args()

    workdir = tempfile.mkdtemp(prefix="cara_diff_")
    try:
        clean_cara = os.path.join(workdir, "test_repo.cara")
        n_rem = strip_missing_spectra(args.repo, clean_cara)
        print(f"Prepared headless-safe copy of {os.path.basename(args.repo)} (stripped {n_rem} missing spectrum files)")

        lua_etm = os.path.join(workdir, "lua_etm.txt")
        py_etm = os.path.join(workdir, "py_etm.txt")
        lua_rep = os.path.join(workdir, "lua_assign_report.txt")
        py_rep = os.path.join(workdir, "py_assign_report.txt")
        lua_err_out = os.path.join(workdir, "lua_err.txt")
        py_err_out = os.path.join(workdir, "py_err.txt")

        # --- Legacy Lua 5.1 driver (runs in -s silent GUI mode with real Qt QPushButton:click()) ---
        lua_stdout_file = os.path.join(workdir, "lua_stdout.txt")
        lua_driver = os.path.join(workdir, "driver.lua")
        with open(lua_driver, "w") as f:
            f.write(f"""
local _cap_f = io.open({lua_stdout_file!r}, "w")
local _orig_print = print
print = function(...)
    local parts = {{}}
    for i = 1, select("#", ...) do
        parts[i] = tostring(select(i, ...))
    end
    _cap_f:write(table.concat(parts, "\\t") .. "\\n")
    _cap_f:flush()
    return _orig_print(...)
end

-- Case A: Save_E-TM BEFORE CopyAttributes (must emit Lua write error to stderr)
script.execute("Save_E-TM")
t.FileLE:setText({lua_etm!r} .. ".empty")
t.SaveButton:click()
t.CancelButton:click()

-- Case B: CopyAttributes -> Save_E-TM
script.execute("CopyAttributes")
t.CopyButton:click()
if t and t.CancelButton then t.CancelButton:click() end

script.execute("Save_E-TM")
t.FileLE:setText({lua_etm!r})
t.SaveButton:click()
if t and t.CancelButton then t.CancelButton:click() end

-- Case C: CountSystems
print("=== COUNT_SYSTEMS_START ===")
script.execute("CountSystems")
t.okbutton:click()
print("=== COUNT_SYSTEMS_END ===")

-- Case D: CalcMassOfLabeledProtein
print("=== CALC_MASS_START ===")
script.execute("CalcMassOfLabeledProtein")
t.okbutton:click()
print("=== CALC_MASS_END ===")

-- Case E: AssignmentReport -> file
script.execute("AssignmentReport")
t.OutputMethodCB:setCurrentItem(1)
t.FilenameLE:setText({lua_rep!r})
t.okbutton:click()
_cap_f:close()
os.exit(0)
""")

        # --- Python 3 driver (using REAL Qt button.click()!) ---
        py_driver = os.path.join(workdir, "driver.py")
        with open(py_driver, "w") as f:
            f.write(f"""
import faulthandler, sys
faulthandler.dump_traceback_later(30, file=sys.__stderr__, exit=True)
import cara
from cara import dlg, gui

def click_button(win_label_hint, btn_text):
    gui.process_events()
    wins = [w for w in gui.top_level_widgets() if w.is_visible()]
    assert wins, f"No visible window for {{win_label_hint}}"
    win = wins[-1]
    for ch in win.find_children():
        if ch.class_name() == "QPushButton" and ch.get_text().strip() == btn_text:
            ch.click()
            gui.process_events()
            return
    raise AssertionError(f"Button {{btn_text!r}} not found in {{win_label_hint}}")

# Case A: Save_E-TM BEFORE CopyAttributes (must emit strict Lua write error)
gui.clear_callback_errors()
dlg.doscript("Save_E-TM")
t.FileLE.setText({py_etm!r} + ".empty")
click_button("Save_E-TM empty", "Copy")
errs = gui.get_callback_errors()
with open({py_err_out!r}, "w") as ef:
    ef.write(f"ok={{len(errs) == 0}}\\nerr={{errs[0].splitlines()[0] if errs else ''}}\\n")
gui.close_all_windows()

# Case B: CopyAttributes -> Save_E-TM
gui.clear_callback_errors()
dlg.doscript("CopyAttributes")
click_button("CopyAttributes", "Copy")
assert not gui.get_callback_errors(), gui.get_callback_errors()
gui.close_all_windows()

gui.clear_callback_errors()
dlg.doscript("Save_E-TM")
t.FileLE.setText({py_etm!r})
click_button("Save_E-TM", "Copy")
assert not gui.get_callback_errors(), gui.get_callback_errors()
gui.close_all_windows()

# Case C: CountSystems
print("=== COUNT_SYSTEMS_START ===")
gui.clear_callback_errors()
dlg.doscript("CountSystems")
click_button("CountSystems", "OK")
assert not gui.get_callback_errors(), gui.get_callback_errors()
print("=== COUNT_SYSTEMS_END ===")
gui.close_all_windows()

# Case D: CalcMassOfLabeledProtein
print("=== CALC_MASS_START ===")
gui.clear_callback_errors()
dlg.doscript("CalcMassOfLabeledProtein")
click_button("CalcMassOfLabeledProtein", "OK")
assert not gui.get_callback_errors(), gui.get_callback_errors()
print("=== CALC_MASS_END ===")
gui.close_all_windows()

# Case E: AssignmentReport -> file
gui.clear_callback_errors()
dlg.doscript("AssignmentReport")
t.OutputMethodCB.activate_item(1)
t.FilenameLE.setText({py_rep!r})
click_button("AssignmentReport", "OK")
assert not gui.get_callback_errors(), gui.get_callback_errors()
gui.close_all_windows()
faulthandler.cancel_dump_traceback_later()
""")

        print("\nRunning legacy Lua 5.1 CARA (-s silent GUI mode)...")
        l_rc, l_out, l_err = run_cara(args.lua_cara, clean_cara, lua_driver, mode_flag="-s")
        if os.path.exists(lua_stdout_file):
            l_out = open(lua_stdout_file, errors="replace").read()
        print(f"  Lua exit={l_rc} (captured stdout={len(l_out)} bytes)")

        print("Running Python 3 CARA (-b batch mode)...")
        p_rc, p_out, p_err = run_cara(args.py_cara, clean_cara, py_driver, mode_flag="-b")
        print(f"  Python exit={p_rc}")
        if p_rc != 0:
            print("  Python STDERR:", p_err[-800:])

        print("\n=== Differential Comparison (Lua 5.1 vs Python 3) ===")
        all_ok = (p_rc == 0)

        # Compare Case A error parity (Lua prints callback error to stderr, Python captures it via gui.get_callback_errors)
        l_err_lines = [ln for ln in (l_err + "\n" + l_out).splitlines() if "write" in ln or "string expected" in ln]
        l_e = l_err_lines[0] if l_err_lines else l_err.strip()
        p_e = open(py_err_out).read().strip() if os.path.exists(py_err_out) else "<missing>"
        err_match = ("string expected, got table" in l_e) and ("string expected, got table" in p_e)
        print(f"  [{'MATCH' if err_match else 'DIFF '}] Save_E-TM empty error parity:")
        print(f"      Lua:    {l_e}")
        print(f"      Python: {p_e.replace(chr(10), ' | ')}")
        all_ok = all_ok and err_match

        # Compare Case B output file (E-TM.txt): exact or sorted (Lua puts key 0 in hash part after 1..N)
        exact_etm = compare_files("CopyAttributes -> Save_E-TM (E-TM.txt, exact)", lua_etm, py_etm, sort_lines=False)
        if not exact_etm:
            all_ok = compare_files("CopyAttributes -> Save_E-TM (E-TM.txt, order-independent)", lua_etm, py_etm, sort_lines=True) and all_ok

        # Compare Case C & D stdout sections
        def extract_section(text: str, marker: str):
            a = text.find(f"=== {marker}_START ===")
            b = text.find(f"=== {marker}_END ===")
            if a == -1 or b == -1:
                return []
            return [ln.strip() for ln in text[a:b].splitlines()[1:] if ln.strip()]

        for sec in ("COUNT_SYSTEMS", "CALC_MASS"):
            ls = extract_section(l_out, sec)
            ps = extract_section(p_out, sec)
            if ls == ps and ls:
                print(f"  [MATCH] {sec}: IDENTICAL ({len(ls)} output lines)")
            elif sorted(ls) == sorted(ps) and ls:
                print(f"  [MATCH] {sec}: IDENTICAL ({len(ls)} lines, order-independent)")
            else:
                print(f"  [DIFF ] {sec}: Lua={len(ls)} vs Python={len(ps)}")
                for d in list(difflib.unified_diff(sorted(ls), sorted(ps), fromfile="lua", tofile="python", n=2))[:20]:
                    print("   ", d)
                all_ok = False

        # Compare Case E (AssignmentReport 3162 lines):
        # 1) Exact match on the summary statistics table at the bottom (all counts, %, SDs, Ave Devs)
        # 2) Token-multiset match across the entire 3162-line report (invariant to Lua pairs() hash order)
        l_rep_lines = open(lua_rep, errors="replace").read().splitlines()
        p_rep_lines = open(py_rep, errors="replace").read().splitlines()
        marker = "found   missing   complete"
        l_idx = next((i for i, ln in enumerate(l_rep_lines) if marker in ln), -1)
        p_idx = next((i for i, ln in enumerate(p_rep_lines) if marker in ln), -1)
        if l_idx != -1 and p_idx != -1:
            l_sum = l_rep_lines[l_idx:]
            p_sum = p_rep_lines[p_idx:]
            if l_sum == p_sum:
                print(f"  [MATCH] AssignmentReport summary table: IDENTICAL byte-for-byte ({len(l_sum)} lines)")
            else:
                print(f"  [DIFF ] AssignmentReport summary table:")
                for d in list(difflib.unified_diff(l_sum, p_sum, fromfile="lua", tofile="python", n=2))[:25]:
                    print("   ", d)
                all_ok = False
        else:
            print(f"  [WARN ] Summary marker not found (l_idx={l_idx}, p_idx={p_idx})")

        from collections import Counter
        l_toks = Counter(open(lua_rep, errors="replace").read().split())
        p_toks = Counter(open(py_rep, errors="replace").read().split())
        if l_toks == p_toks and len(l_rep_lines) == len(p_rep_lines):
            print(f"  [MATCH] AssignmentReport full body: IDENTICAL line count ({len(l_rep_lines)}) & exact token multiset ({sum(l_toks.values())} tokens)")
        else:
            diff_keys = set(l_toks) ^ set(p_toks) | {k for k in l_toks if l_toks[k] != p_toks[k]}
            print(f"  [DIFF ] AssignmentReport token diff ({len(diff_keys)} differing tokens): {list(diff_keys)[:15]}")
            all_ok = False

        print(f"\nDifferential test result: {'ALL MATCH' if all_ok else 'DIFFERENCES FOUND'}")
        sys.exit(0 if all_ok else 1)
    finally:
        shutil.rmtree(workdir, ignore_errors=True)


if __name__ == "__main__":
    main()
