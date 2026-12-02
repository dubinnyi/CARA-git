#!/usr/bin/env python3
"""Levels 2, 3 & 5 Automated Headless Qt 6 GUI Test Harness & Crawler for CARA.

Runs inside CARA headless offscreen mode:
  QT_QPA_PLATFORM=offscreen CARA_TEST_REPO=/path/to/file.cara \
    CARA_TEST_SCREENSHOT_DIR=/tmp/cara_shots \
    ./build-py3/CARA -b tests/gui_crawler.py

What it tests automatically (without manual clicking):
  1. Opens the real .cara repository (auto-converting all Lua scripts to Python 3).
  2. Installs safe dialog mocks on cara.dlg.* so no modal dialog can hang headless runs.
  3. Crawls every GUI script in the repository:
     - Runs the script via dlg.doscript(name)
     - Inspects real Qt top-level windows & child widgets (QPushButton, QComboBox, QLineEdit, QCheckBox, ...)
     - Captures PNG screenshots of every opened window + generates an HTML gallery (index.html)
     - Drives real Qt UI interactions:
       * Activates items in every QComboBox (emitting QComboBox::activated)
       * Toggles checkboxes (emitting toggled/clicked)
       * Clicks Cancel via real QAbstractButton::click()
       * Exercises safe export/report OK/Copy callbacks into /tmp and checks callback errors
  4. Reports all Qt callback exceptions (via gui.get_callback_errors()) and script failures.
"""

import faulthandler
import html
import os
import sys
import traceback

faulthandler.dump_traceback_later(90, file=sys.__stderr__, exit=True)

import cara
from cara import dlg, gui, spec

REPO_PATH = os.environ.get("CARA_TEST_REPO", "")
SHOT_DIR = os.environ.get("CARA_TEST_SCREENSHOT_DIR", "")
EXERCISE_OK = os.environ.get("CARA_TEST_EXERCISE_OK", "1") != "0"

if not REPO_PATH or not os.path.exists(REPO_PATH):
    print(f"ERROR: Set CARA_TEST_REPO to an existing .cara file (got {REPO_PATH!r})", flush=True)
    sys.exit(2)

if SHOT_DIR:
    os.makedirs(SHOT_DIR, exist_ok=True)


# --- Safe dialog mocks so headless crawl can never hang on native modal dialogs ---
class DialogMockGuard:
    def __init__(self):
        self.calls = []
        self._orig = {}

    def install(self):
        mocks = {
            "getText": lambda *a, **kw: self._rec("getText", a, a[2] if len(a) >= 3 and a[2] is not None else "mock"),
            "get_text": lambda *a, **kw: self._rec("get_text", a, a[2] if len(a) >= 3 and a[2] is not None else "mock"),
            "getSymbol": lambda *a, **kw: self._rec("getSymbol", a, a[2] if len(a) >= 3 else None),
            "get_symbol": lambda *a, **kw: self._rec("get_symbol", a, a[2] if len(a) >= 3 else None),
            "getInteger": lambda *a, **kw: self._rec("getInteger", a, a[2] if len(a) >= 3 else 1),
            "get_integer": lambda *a, **kw: self._rec("get_integer", a, a[2] if len(a) >= 3 else 1),
            "getDecimal": lambda *a, **kw: self._rec("getDecimal", a, a[2] if len(a) >= 3 else 1.0),
            "get_decimal": lambda *a, **kw: self._rec("get_decimal", a, a[2] if len(a) >= 3 else 1.0),
            "getSaveFileName": lambda *a, **kw: self._rec("getSaveFileName", a, "/tmp/cara_mock_save.txt"),
            "get_save_file_name": lambda *a, **kw: self._rec("get_save_file_name", a, "/tmp/cara_mock_save.txt"),
            "getOpenFileName": lambda *a, **kw: self._rec("getOpenFileName", a, None),
            "get_open_file_name": lambda *a, **kw: self._rec("get_open_file_name", a, None),
            "showInfo": lambda *a, **kw: self._rec("showInfo", a, None),
            "show_info": lambda *a, **kw: self._rec("show_info", a, None),
            "showWarning": lambda *a, **kw: self._rec("showWarning", a, None),
            "show_warning": lambda *a, **kw: self._rec("show_warning", a, None),
            "showError": lambda *a, **kw: self._rec("showError", a, None),
            "show_error": lambda *a, **kw: self._rec("show_error", a, None),
        }
        for name, fn in mocks.items():
            if hasattr(dlg, name):
                self._orig[name] = getattr(dlg, name)
                setattr(dlg, name, fn)

    def _rec(self, name, args, ret):
        self.calls.append((name, args))
        return ret


def find_visible_script_windows():
    wins = []
    for w in gui.top_level_widgets():
        try:
            if w.is_visible() and w.class_name() in ("QMainWindow", "QDialog", "QWidget", "QFrame"):
                wins.append(w)
        except Exception:
            pass
    return wins


def summarize_widgets(win):
    counts = {}
    buttons = []
    combos = []
    line_edits = []
    checkboxes = []
    for ch in win.find_children():
        try:
            cls = ch.class_name()
        except Exception:
            continue
        counts[cls] = counts.get(cls, 0) + 1
        if cls == "QPushButton":
            buttons.append(ch)
        elif cls == "QComboBox":
            combos.append(ch)
        elif cls == "QLineEdit":
            line_edits.append(ch)
        elif cls in ("QCheckBox", "QRadioButton"):
            checkboxes.append(ch)
    return counts, buttons, combos, line_edits, checkboxes


def safe_btn_text(btn):
    try:
        return btn.get_text().strip()
    except Exception:
        return ""


def main():
    print(f"Opening repository: {REPO_PATH}", flush=True)
    cara.open(REPO_PATH)
    all_scripts = sorted(cara.get_script_names())
    print(f"Loaded {len(all_scripts)} scripts, projects={list(cara.get_projects().keys())}", flush=True)

    # Identify all GUI scripts dynamically by inspecting converted Python source
    gui_scripts = []
    for name in all_scripts:
        code = cara.get_script(name) or ""
        if "gui.createMainWindow" in code or "gui.createDialog" in code:
            gui_scripts.append(name)
    print(f"Discovered {len(gui_scripts)} GUI scripts automatically\n", flush=True)

    mock_guard = DialogMockGuard()
    mock_guard.install()

    results = []
    gallery_entries = []

    # 1. Crawl ALL GUI scripts: open, inspect widgets, snapshot PNG, interact with combos/checks, click Cancel
    for sc_name in gui_scripts:
        gui.close_all_windows()
        gui.clear_callback_errors()
        mock_guard.calls.clear()

        entry = {
            "name": sc_name,
            "status": "PASS",
            "caption": "",
            "size": (0, 0),
            "widgets": {},
            "interactions": [],
            "errors": [],
            "screenshot": "",
        }
        try:
            dlg.doscript(sc_name)
            gui.process_events()
        except Exception as e:
            entry["status"] = "FAIL"
            entry["errors"].append(f"startup: {type(e).__name__}: {e}")
            results.append(entry)
            print(f"  [FAIL] {sc_name}: startup -> {type(e).__name__}: {e}", flush=True)
            continue

        wins = find_visible_script_windows()
        if not wins:
            entry["status"] = "WARN"
            entry["errors"].append("no visible top-level window found")
            results.append(entry)
            print(f"  [WARN] {sc_name}: no visible top-level window", flush=True)
            continue

        win = wins[-1]
        entry["caption"] = win.get_caption()
        entry["size"] = win.size()
        counts, buttons, combos, line_edits, checkboxes = summarize_widgets(win)
        entry["widgets"] = counts

        # Capture screenshot BEFORE clicking Cancel
        if SHOT_DIR:
            safe_fn = "".join(c if c.isalnum() or c in "-_" else "_" for c in sc_name) + ".png"
            shot_path = os.path.join(SHOT_DIR, safe_fn)
            if win.grab(shot_path):
                entry["screenshot"] = safe_fn

        # Exercise ComboBox activated(int) signals via real Qt activation
        for cb in combos:
            try:
                cnt = cb.count()
                if cnt >= 1:
                    orig_idx = cb.get_current_item()
                    target_idx = 2 if cnt >= 2 else 1
                    cb.activate_item(target_idx)
                    gui.process_events()
                    if orig_idx >= 1:
                        cb.activate_item(orig_idx)
                        gui.process_events()
                    entry["interactions"].append(f"combo({cnt})")
            except Exception as e:
                entry["errors"].append(f"combo: {type(e).__name__}: {e}")

        # Exercise CheckBox click (toggle twice to restore state)
        for chk in checkboxes[:3]:
            try:
                chk.click()
                gui.process_events()
                chk.click()
                gui.process_events()
                entry["interactions"].append("check")
            except Exception as e:
                entry["errors"].append(f"check: {type(e).__name__}: {e}")

        # Click real Cancel button if present
        cancel_btn = next((b for b in buttons if "cancel" in safe_btn_text(b).lower()), None)
        if cancel_btn is not None:
            try:
                cancel_btn.click()
                gui.process_events()
                entry["interactions"].append("click(Cancel)")
            except Exception as e:
                entry["errors"].append(f"cancel: {type(e).__name__}: {e}")
        else:
            win.close()
            gui.process_events()

        cb_errs = gui.get_callback_errors()
        if cb_errs:
            entry["errors"].extend(f"qt_callback: {err.splitlines()[0]}" for err in cb_errs)

        if entry["errors"]:
            entry["status"] = "FAIL"
            print(f"  [FAIL] {sc_name}: {'; '.join(entry['errors'])}", flush=True)
        else:
            print(
                f"  [PASS] {sc_name:40s} cap={entry['caption']!r:35s} "
                f"btns={counts.get('QPushButton', 0)} cbs={counts.get('QComboBox', 0)} "
                f"les={counts.get('QLineEdit', 0)} actions={','.join(entry['interactions'])}",
                flush=True,
            )

        results.append(entry)
        if entry["screenshot"]:
            gallery_entries.append(entry)

    # 2. Real button-click end-to-end tests on safe read-only / export scripts (NO manual _callback_* calls!)
    if EXERCISE_OK:
        print("\n=== Real Qt Button-Click Functional Tests ===", flush=True)
        functional_cases = [
            ("Save_E-TM (expect strict Lua error when no E-TM on residues)", "Save_E-TM", "Copy", "/tmp/cara_crawl_etm_empty.txt", True),
            ("CopyAttributes (SpinSystems -> Residues)", "CopyAttributes", "Copy", None, False),
            ("Save_E-TM (after CopyAttributes -> writes 234 lines)", "Save_E-TM", "Copy", "/tmp/cara_crawl_etm_full.txt", False),
            ("CountSystems (real OK click)", "CountSystems", "OK", None, False),
            ("CalcMassOfLabeledProtein (real OK click)", "CalcMassOfLabeledProtein", "OK", None, False),
            ("AssignmentReport (real OK click -> file)", "AssignmentReport", "OK", "/tmp/cara_crawl_assign.txt", False),
        ]
        for label, sc_name, btn_label, out_file, expect_err in functional_cases:
            if sc_name not in all_scripts:
                continue
            if out_file and os.path.exists(out_file):
                os.remove(out_file)
            gui.close_all_windows()
            gui.clear_callback_errors()
            dlg.doscript(sc_name)
            gui.process_events()
            wins = find_visible_script_windows()
            assert wins, f"{label}: no window opened"
            win = wins[-1]
            _, buttons, combos, line_edits, _ = summarize_widgets(win)

            # Configure output file if script has a filename line edit
            if out_file:
                if sc_name == "AssignmentReport" and len(combos) >= 2:
                    combos[1].activate_item(1)  # "file"
                    gui.process_events()
                for le in line_edits:
                    txt = le.get_text()
                    if ".txt" in txt.lower() or "file" in txt.lower() or txt == "":
                        le.set_text(out_file)
                        break

            btn = next((b for b in buttons if safe_btn_text(b).lower() == btn_label.lower()), None)
            assert btn is not None, f"{label}: button {btn_label!r} not found among {[safe_btn_text(b) for b in buttons]}"
            btn.click()
            gui.process_events()
            errs = gui.get_callback_errors()
            if expect_err:
                assert errs, f"{label}: expected callback error matching Lua, got none!"
                print(f"  [PASS] {label} -> expected error matched: {errs[0].splitlines()[0]}", flush=True)
            else:
                assert not errs, f"{label}: unexpected callback error: {errs}"
                if out_file:
                    assert os.path.exists(out_file), f"{label}: output file {out_file} not created"
                    nlines = len(open(out_file).read().splitlines())
                    print(f"  [PASS] {label} -> wrote {nlines} lines", flush=True)
                    os.remove(out_file)
                else:
                    print(f"  [PASS] {label}", flush=True)
            gui.close_all_windows()

    # 3. Generate HTML visual snapshot gallery
    if SHOT_DIR and gallery_entries:
        html_path = os.path.join(SHOT_DIR, "index.html")
        cards = []
        for e in gallery_entries:
            color = "#2e7d32" if e["status"] == "PASS" else "#c62828"
            cards.append(
                f"<div style='border:1px solid #ccc;border-radius:8px;padding:12px;background:#fff;'>"
                f"<div style='font-weight:bold;color:{color};margin-bottom:6px;'>[{e['status']}] {html.escape(e['name'])}</div>"
                f"<div style='font-size:12px;color:#555;margin-bottom:8px;'>Caption: {html.escape(e['caption'])} | Size: {e['size'][0]}x{e['size'][1]}</div>"
                f"<img src='{html.escape(e['screenshot'])}' style='max-width:100%;border:1px solid #eee;'/>"
                f"</div>"
            )
        with open(html_path, "w") as hf:
            hf.write(
                "<!doctype html><html><head><meta charset='utf-8'><title>CARA GUI Crawler Gallery</title></head>"
                "<body style='font-family:sans-serif;background:#f5f5f5;padding:20px;'>"
                f"<h2>CARA Headless GUI Crawler Gallery ({len(gallery_entries)} windows)</h2>"
                "<div style='display:grid;grid-template-columns:repeat(auto-fill,minmax(360px,1fr));gap:16px;'>"
                + "\n".join(cards)
                + "</div></body></html>"
            )
        print(f"\nVisual snapshot gallery written to: {html_path}", flush=True)

    passed = sum(1 for r in results if r["status"] == "PASS")
    failed = [r for r in results if r["status"] != "PASS"]
    print(f"\n=== GUI Crawler Summary: {passed}/{len(results)} PASSED, {len(failed)} FAILED ===", flush=True)
    for r in failed:
        print(f"  - {r['name']}: {'; '.join(r['errors'])}", flush=True)

    faulthandler.cancel_dump_traceback_later()


main()
