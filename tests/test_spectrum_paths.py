#!/usr/bin/env python3
"""End-to-end automated test suite for CARA's 3-Level Cross-Platform Spectrum Path Architecture.

Tests against the real reference 4D dataset (`/home/maxim/AI/Cara/Example-projects/ubiquitin_4D`):
  1. Non-blocking offline load of `.cara` with broken Windows paths (`H:/data/...`) + exact preservation
     of original Windows paths on save (regression test for legacy path-mangling bug).
  2. Bruker-aware structural tail matching (`<expno>/pdata/<procno>/<2rr|4rrrr>`), negative nucleus-mismatch
     rejection (`C13` vs `N15` decoy), forensic 2D/4D PPM-calibration fingerprint verification, and
     automatic prefix rule inference (`H:/data/20261110_4DHMQC` & `H:/data/20261203 ubiq4d`).
  3. Level 1 transparent zero-touch cross-platform load via `CARA_PATH_MAPS_FILE` while preserving
     colleague's Windows paths inside `.cara` on save (`preserve_stored_paths = true`).
  4. Level 3 Portable Project Exporter (`export_portable_project`):
     - Full 4D dry-run manifest check (`include_reprocessing=False` vs `include_reprocessing=True`)
     - Real file-streaming bundle export in both modes (Compact vs With raw `fid`/`ser`, `pulseprogram`,
       shaped pulses `spnam*`, `cpdprg*`, `lists/*`), followed by opening the exported bundles from an
       isolated working directory with zero path mappings.
  5. Headless offscreen Qt 6 GUI verification of `SpectrumRelocateDlg` and `PortableExportDlg`
     (including live byte-estimate updates when toggling the FID/SER reprocessing checkbox).
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
CARA_BIN = Path(os.environ.get("CARA_BIN", str(REPO_ROOT / "build-py3" / "CARA")))
UBIQ_DIR = Path(os.environ.get("CARA_UBIQ4D_DIR", "/home/maxim/AI/Cara/Example-projects/ubiquitin_4D"))
UBIQ_CARA = UBIQ_DIR / "ubiquitin4D.cara"

WIN_SPECS = {
    "1": (
        "H:/data/20261110_4DHMQC/2/pdata/1/2rr",
        "../../../data/20261110_4DHMQC/2/pdata/1/2rr",
    ),
    "2": (
        "H:/data/20261110_4DHMQC/202/pdata/1/2rr",
        "../../../data/20261110_4DHMQC/202/pdata/1/2rr",
    ),
    "15": (
        "H:/data/20261203 ubiq4d/201/pdata/1/4rrrr",
        "../../../data/20261203 ubiq4d/201/pdata/1/4rrrr",
    ),
}


def make_windows_path_cara(src_cara: Path, dst_cara: Path, drop_spec_ids=()):
    """Rewrite <spectrum ...> path/relPath attributes back to Kostya's Windows paths."""
    raw = src_cara.read_bytes().decode("latin1")

    if drop_spec_ids:
        for sid in drop_spec_ids:
            pat = re.compile(
                rf"<spectrum\b[^>]*\bid='{re.escape(str(sid))}'[^>]*>.*?</spectrum>\s*",
                re.DOTALL,
            )
            raw, n = pat.subn("", raw)
            assert n == 1, f"Expected to remove spectrum id={sid}, removed {n}"

    def repl(match):
        tag = match.group(0)
        id_m = re.search(r"\bid='(\d+)'", tag)
        if not id_m or id_m.group(1) not in WIN_SPECS:
            return tag
        sid = id_m.group(1)
        wpath, wrel = WIN_SPECS[sid]
        tag = re.sub(r"\bpath='[^']*'", f"path='{wpath}'", tag)
        if "relPath='" in tag:
            tag = re.sub(r"\brelPath='[^']*'", f"relPath='{wrel}'", tag)
        else:
            tag = tag[:-1] + f" relPath='{wrel}'>"
        return tag

    patched = re.sub(r"<spectrum\b[^>]*>", repl, raw)
    dst_cara.write_bytes(patched.encode("latin1"))


def run_cara_batch(py_code: str, env_extra: dict, cwd: Path, timeout: int = 45) -> dict:
    """Execute a Python snippet inside `CARA -b` and return parsed JSON from `RESULT_JSON:` line."""
    with tempfile.NamedTemporaryFile("w", suffix=".py", delete=False, encoding="utf-8") as tf:
        script_path = Path(tf.name)
        tf.write(
            "import faulthandler, json, sys\n"
            f"faulthandler.dump_traceback_later({timeout - 5}, file=sys.__stderr__, exit=True)\n"
            + py_code
        )

    env = os.environ.copy()
    env["QT_QPA_PLATFORM"] = "offscreen"
    env.update(env_extra)

    try:
        proc = subprocess.run(
            [str(CARA_BIN), "-b", str(script_path)],
            cwd=str(cwd),
            env=env,
            capture_output=True,
            text=True,
            timeout=timeout,
        )
    finally:
        script_path.unlink(missing_ok=True)

    if proc.returncode != 0:
        raise AssertionError(
            f"CARA -b exited with {proc.returncode}\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )

    for line in reversed(proc.stdout.splitlines()):
        if line.startswith("RESULT_JSON:"):
            return json.loads(line[len("RESULT_JSON:"):])
    raise AssertionError(f"Missing RESULT_JSON in stdout:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")


def main():
    assert CARA_BIN.exists(), f"CARA binary not found: {CARA_BIN}"
    assert UBIQ_CARA.exists(), f"Reference dataset not found: {UBIQ_CARA}"

    with tempfile.TemporaryDirectory(prefix="cara_path_suite_") as tmp:
        tmp_dir = Path(tmp)
        work_cwd = tmp_dir / "unrelated_cwd"
        work_cwd.mkdir()

        path_maps_file = tmp_dir / "path_maps.json"
        win_cara = tmp_dir / "win_project" / "ubiquitin4D_win.cara"
        win_cara.parent.mkdir()
        make_windows_path_cara(UBIQ_CARA, win_cara)

        # ------------------------------------------------------------------
        # TEST 1: Non-blocking offline load + Windows path preservation
        # ------------------------------------------------------------------
        print("[1/5] Testing non-blocking offline load & Windows path preservation on save...")
        saved_offline = tmp_dir / "saved_while_offline.cara"
        res1 = run_cara_batch(
            f"""
import cara
cara.open({str(win_cara)!r})
pro = cara.get_project()
specs = pro.get_spectra()
missing = cara.get_missing_spectra()
cara.save({str(saved_offline)!r})
print("RESULT_JSON:" + json.dumps({{
    "missing_count": cara.count_missing_spectra(),
    "missing_entries": missing,
    "spins": len(pro.get_spins()),
    "systems": len(pro.get_systems()),
    "seq": len(pro.get_sequence()),
    "offline_flags": {{str(k): bool(v.is_offline()) for k, v in specs.items()}},
    "stored_paths": {{str(k): v.get_stored_path() for k, v in specs.items()}},
}}), flush=True)
""",
            env_extra={"CARA_PATH_MAPS_FILE": str(path_maps_file)},
            cwd=work_cwd,
        )
        assert res1["missing_count"] == 3, res1
        assert res1["spins"] == 1002 and res1["systems"] == 76 and res1["seq"] == 76, res1
        assert res1["offline_flags"] == {"1": True, "2": True, "15": True}, res1
        for sid, (expected_win_path, _) in WIN_SPECS.items():
            assert res1["stored_paths"][sid] == expected_win_path, res1["stored_paths"]

        offline_xml = saved_offline.read_bytes().decode("latin1")
        for sid, (expected_win_path, expected_win_rel) in WIN_SPECS.items():
            assert f"path='{expected_win_path}'" in offline_xml, f"Corrupted path for id={sid}!"
            assert f"relPath='{expected_win_rel}'" in offline_xml, f"Corrupted relPath for id={sid}!"
        print("      OK: 3 offline spectra loaded instantly without popups; Windows H:/... paths preserved verbatim.")

        # ------------------------------------------------------------------
        # TEST 2: Negative decoy rejection + Bruker-aware relocation + 4D fingerprint
        # ------------------------------------------------------------------
        print("[2/5] Testing decoy nucleus-mismatch rejection & Bruker-aware 2D/4D relocation...")
        # Place a decoy `2/pdata/1/2rr` that actually contains the 1H-15N TROSY (`202`) instead of 1H-13C HSQC!
        decoy_dir = tmp_dir / "decoy_root" / "2" / "pdata" / "1"
        shutil.copytree(UBIQ_DIR / "202" / "pdata" / "1", decoy_dir)
        for meta in ("acqus", "acqu2s"):
            if (UBIQ_DIR / "202" / meta).exists():
                shutil.copy2(UBIQ_DIR / "202" / meta, tmp_dir / "decoy_root" / "2" / meta)

        res2 = run_cara_batch(
            f"""
import cara
cara.open({str(win_cara)!r})
# First scan decoy_root: spectrum 1 expects 1H/13C in `2/pdata/1/2rr`, decoy has 1H/15N -> MUST reject!
decoy_res = cara.relocate_spectra(search_dirs=[{str(tmp_dir / "decoy_root")!r}], mode="global", apply=False)
# Now scan the real ubiquitin_4D root and apply to global path_maps.json:
real_res = cara.relocate_spectra(search_dirs=[{str(UBIQ_DIR)!r}], mode="global", apply=True)
pro = cara.get_project()
specs = pro.get_spectra()
voxels = {{
    "1": round(specs[1].get_at_ppm(1.0, 20.0), 4),
    "2": round(specs[2].get_at_ppm(8.0, 120.0), 4),
    "15": round(specs[15].get_at_ppm(8.2, 120.0, 0.8, 18.0), 2),
}}
print("RESULT_JSON:" + json.dumps({{
    "decoy_matched": decoy_res["matched"],
    "real_res": real_res,
    "voxels": voxels,
    "mappings": cara.get_path_mappings("global"),
}}), flush=True)
""",
            env_extra={"CARA_PATH_MAPS_FILE": str(path_maps_file)},
            cwd=work_cwd,
        )
        decoy_entries = {str(e["id"]): e for e in run_cara_batch(
            f"""
import cara
cara.clear_path_mappings("global")
cara.open({str(win_cara)!r})
r = cara.relocate_spectra(search_dirs=[{str(tmp_dir / "decoy_root")!r}], mode="global", apply=False)
# Restore real mappings right after:
cara.relocate_spectra(search_dirs=[{str(UBIQ_DIR)!r}], mode="global", apply=True)
print("RESULT_JSON:" + json.dumps(r), flush=True)
""",
            env_extra={"CARA_PATH_MAPS_FILE": str(path_maps_file)},
            cwd=work_cwd,
        )["entries"]}
        assert decoy_entries["1"]["status"] == "unmatched", f"Decoy 15N matched 13C HSQC! {decoy_entries['1']}"

        real_res = res2["real_res"]
        assert real_res["matched"] == 3 and real_res["applied"] == 3 and real_res["missing_after"] == 0, real_res
        assert real_res["errors"] == [], real_res["errors"]
        for e in real_res["entries"]:
            assert e["status"] == "exact" and e["max_delta_ppm"] < 0.05, e
        assert abs(res2["voxels"]["1"] - 319.8312) < 0.01, res2["voxels"]
        assert abs(res2["voxels"]["2"] - 40.9485) < 0.01, res2["voxels"]
        assert abs(res2["voxels"]["15"] - 18713.60) < 1.0, res2["voxels"]

        from_prefixes = {m["from_prefix"] for m in res2["mappings"]}
        assert "H:/data/20261110_4DHMQC" in from_prefixes, res2["mappings"]
        assert "H:/data/20261203 ubiq4d" in from_prefixes, res2["mappings"]
        print("      OK: 13C/15N decoy rejected; all 3 spectra (2D + 1.7 GB 4D) verified by PPM fingerprint & relocated.")

        # ------------------------------------------------------------------
        # TEST 3: Level 1 zero-touch auto-resolution on load + non-destructive save
        # ------------------------------------------------------------------
        print("[3/5] Testing Level 1 automatic path-map resolution on fresh load...")
        saved_mapped = tmp_dir / "saved_with_level1_mapping.cara"
        res3 = run_cara_batch(
            f"""
import cara
cara.open({str(win_cara)!r})
pro = cara.get_project()
specs = pro.get_spectra()
cara.save({str(saved_mapped)!r})
print("RESULT_JSON:" + json.dumps({{
    "missing": cara.count_missing_spectra(),
    "offline_flags": {{str(k): bool(v.is_offline()) for k, v in specs.items()}},
    "v4d": round(specs[15].get_at_ppm(8.2, 120.0, 0.8, 18.0), 2),
}}), flush=True)
""",
            env_extra={"CARA_PATH_MAPS_FILE": str(path_maps_file)},
            cwd=work_cwd,
        )
        assert res3["missing"] == 0, res3
        assert res3["offline_flags"] == {"1": False, "2": False, "15": False}, res3
        assert abs(res3["v4d"] - 18713.60) < 1.0, res3
        mapped_xml = saved_mapped.read_bytes().decode("latin1")
        for sid, (expected_win_path, _) in WIN_SPECS.items():
            assert f"path='{expected_win_path}'" in mapped_xml, f"Level 1 overwrote stored path for id={sid}!"
        print("      OK: Fresh CARA session auto-resolved all 3 Windows H:/... paths and preserved them on save.")

        # ------------------------------------------------------------------
        # TEST 4: Level 3 Portable Project Export (Compact vs Reprocessing FID/SER)
        # ------------------------------------------------------------------
        print("[4/5] Testing Level 3 Portable Project Export (compact vs raw FID/SER reprocessing)...")
        dry4d = run_cara_batch(
            f"""
import cara
cara.open({str(UBIQ_CARA)!r})
compact = cara.export_portable_project({str(tmp_dir / "dry_c")!r}, include_reprocessing=False, dry_run=True)
reproc = cara.export_portable_project({str(tmp_dir / "dry_r")!r}, include_reprocessing=True, dry_run=True)
print("RESULT_JSON:" + json.dumps({{"compact": compact, "reproc": reproc}}), flush=True)
""",
            env_extra={"CARA_PATH_MAPS_FILE": str(tmp_dir / "empty_maps.json")},
            cwd=work_cwd,
        )
        c_files = set(dry4d["compact"]["files"])
        r_files = set(dry4d["reproc"]["files"])
        assert dry4d["compact"]["online_spectra"] == 3 and dry4d["reproc"]["online_spectra"] == 3
        assert "spectra/2/pdata/1/2rr" in c_files and "spectra/201/pdata/1/4rrrr" in c_files
        assert "spectra/2/ser" not in c_files
        assert "spectra/2/pulseprogram" not in c_files
        assert "spectra/201/lists/pp/sf_mehmqcnoesyhmqchcnh4d" not in c_files
        assert "spectra/2/ser" in r_files
        assert "spectra/2/pulseprogram" in r_files
        assert "spectra/2/spnam22" in r_files
        assert "spectra/202/ser" in r_files
        assert "spectra/201/lists/pp/sf_mehmqcnoesyhmqchcnh4d" in r_files
        assert dry4d["reproc"]["total_bytes"] > dry4d["compact"]["total_bytes"]
        assert dry4d["reproc"]["file_count"] > dry4d["compact"]["file_count"]

        # Execute actual streaming export on 2-spectrum subset (`2/` + `202/`, ~16 MB) in both modes
        win_2d_cara = tmp_dir / "win_project" / "ubiq2d_win.cara"
        make_windows_path_cara(UBIQ_CARA, win_2d_cara, drop_spec_ids=("15",))
        bundle_compact = tmp_dir / "bundle_compact"
        bundle_reproc = tmp_dir / "bundle_reproc"

        exp2d = run_cara_batch(
            f"""
import cara
cara.open({str(win_2d_cara)!r})
assert cara.count_missing_spectra() == 0
c = cara.export_portable_project({str(bundle_compact)!r}, cara_filename="portable_compact.cara", include_reprocessing=False)
r = cara.export_portable_project({str(bundle_reproc)!r}, cara_filename="portable_reproc.cara", include_reprocessing=True)
print("RESULT_JSON:" + json.dumps({{"c": c, "r": r}}), flush=True)
""",
            env_extra={"CARA_PATH_MAPS_FILE": str(path_maps_file)},
            cwd=work_cwd,
        )
        assert (bundle_compact / "portable_compact.cara").exists()
        assert (bundle_compact / "spectra/2/pdata/1/2rr").exists()
        assert (bundle_compact / "spectra/2/acqus").exists()
        assert not (bundle_compact / "spectra/2/ser").exists()
        assert not (bundle_compact / "spectra/2/pulseprogram").exists()

        assert (bundle_reproc / "portable_reproc.cara").exists()
        assert (bundle_reproc / "spectra/2/ser").exists()
        assert (bundle_reproc / "spectra/2/pulseprogram").exists()
        assert (bundle_reproc / "spectra/2/spnam22").exists()
        assert (bundle_reproc / "spectra/2/cpdprg2").exists()
        assert (bundle_reproc / "spectra/202/ser").exists()
        assert (bundle_reproc / "spectra/2/ser").stat().st_size == (UBIQ_DIR / "2/ser").stat().st_size

        # Move bundle_reproc to a brand-new folder and open with NO path_maps.json!
        moved_bundle = tmp_dir / "usb_stick_simulation" / "ubiq_shared"
        shutil.move(str(bundle_reproc), str(moved_bundle))
        verify_moved = run_cara_batch(
            f"""
import cara
cara.open({str(moved_bundle / "portable_reproc.cara")!r})
specs = cara.get_project().get_spectra()
print("RESULT_JSON:" + json.dumps({{
    "missing": cara.count_missing_spectra(),
    "v1": round(specs[1].get_at_ppm(1.0, 20.0), 4),
    "v2": round(specs[2].get_at_ppm(8.0, 120.0), 4),
}}), flush=True)
""",
            env_extra={"CARA_PATH_MAPS_FILE": str(tmp_dir / "nonexistent_maps.json")},
            cwd=work_cwd,
        )
        assert verify_moved["missing"] == 0, verify_moved
        assert abs(verify_moved["v1"] - 319.8312) < 0.01 and abs(verify_moved["v2"] - 40.9485) < 0.01
        print("      OK: Compact & FID/SER reprocessing bundles exported, moved, and opened with 0 missing spectra.")

        # ------------------------------------------------------------------
        # TEST 5: Headless Qt 6 GUI verification of SpectrumRelocateDlg & PortableExportDlg
        # ------------------------------------------------------------------
        print("[5/5] Testing SpectrumRelocateDlg & PortableExportDlg in offscreen Qt 6 GUI...")
        gui_driver = tmp_dir / "gui_dialog_driver.py"
        gui_json_out = tmp_dir / "gui_result.json"
        shot_reloc = tmp_dir / "relocate_dlg.png"
        shot_export = tmp_dir / "export_dlg.png"
        gui_driver.write_text(
            f"""
import faulthandler, json, os, sys, traceback
faulthandler.dump_traceback_later(25, file=sys.__stderr__, exit=True)
try:
    import cara
    from cara import gui

    assert cara.explorer is not None, "cara.explorer not initialized"

    # 1) Instantiate SpectrumRelocateDlg on Windows-path repository
    d1 = cara.explorer.create_relocate_dialog()
    d1.show()
    gui.process_events()
    assert d1.grab({str(shot_reloc)!r}), "Failed to grab relocate dialog screenshot"
    labels1 = [w.get_text() for w in d1.find_children() if w.class_name() == "QLabel" and w.get_text()]
    d1.close()
    gui.process_events()

    # 2) Open live ubiquitin4D.cara and instantiate PortableExportDlg, toggling reprocessing checkbox
    cara.open({str(UBIQ_CARA)!r})
    d2 = cara.explorer.create_portable_export_dialog()
    d2.show()
    gui.process_events()
    checks = [w for w in d2.find_children() if w.class_name() == "QCheckBox"]
    assert len(checks) == 1, f"Expected 1 QCheckBox, got {{len(checks)}}"
    est_before = [w.get_text() for w in d2.find_children() if w.class_name() == "QLabel" and "Bundle summary:" in w.get_text()][0]
    checks[0].click()
    gui.process_events()
    est_after = [w.get_text() for w in d2.find_children() if w.class_name() == "QLabel" and "Bundle summary:" in w.get_text()][0]
    assert d2.grab({str(shot_export)!r}), "Failed to grab export dialog screenshot"
    d2.close()
    gui.process_events()

    with open({str(gui_json_out)!r}, "w", encoding="utf-8") as f:
        json.dump({{
            "labels1": labels1,
            "est_before": est_before,
            "est_after": est_after,
        }}, f)
    sys.__stdout__.flush()
    sys.__stderr__.flush()
    os._exit(0)
except BaseException:
    traceback.print_exc(file=sys.__stderr__)
    sys.__stderr__.flush()
    os._exit(1)
""",
            encoding="utf-8",
        )

        env_gui = os.environ.copy()
        env_gui["QT_QPA_PLATFORM"] = "offscreen"
        env_gui["CARA_NO_AUTO_RELOCATE"] = "1"
        env_gui["CARA_PATH_MAPS_FILE"] = str(tmp_dir / "empty_gui_maps.json")
        proc_gui = subprocess.run(
            [str(CARA_BIN), str(win_cara), str(gui_driver)],
            cwd=str(work_cwd),
            env=env_gui,
            capture_output=True,
            text=True,
            timeout=35,
        )
        if proc_gui.returncode != 0:
            raise AssertionError(
                f"GUI CARA exited with {proc_gui.returncode}\nSTDOUT:\n{proc_gui.stdout}\nSTDERR:\n{proc_gui.stderr}"
            )
        assert gui_json_out.exists(), f"Missing {gui_json_out}:\n{proc_gui.stdout}\n{proc_gui.stderr}"
        gui_res = json.loads(gui_json_out.read_text(encoding="utf-8"))
        assert gui_res["est_before"] != gui_res["est_after"], f"Estimate did not update on FID/SER toggle: {gui_res}"
        assert shot_reloc.exists() and shot_reloc.stat().st_size > 5000
        assert shot_export.exists() and shot_export.stat().st_size > 5000
        print(f"      OK: Qt 6 dialogs rendered & interactive! ({gui_res['est_before']} -> {gui_res['est_after']})")

    print("\nALL 5 SPECTRUM PATH ARCHITECTURE TESTS PASSED!")


if __name__ == "__main__":
    main()
