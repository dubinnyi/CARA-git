<p align="right">
  <strong>English</strong> | <a href="README.ru.md">Русский</a>
</p>

# CARA (Qt 6 Edition) — Refactored & Fine-Tuned 64-bit Port (Qt 6 / CMake / C++17)

This repository provides a native 64-bit **Qt 6 / CMake / C++17** port and fine-tuned community edition of **CARA** (*Computer Aided Resonance Assignment*) for modern **Linux (`x86_64`)**, **macOS (`arm64` Apple Silicon & `x86_64` Intel)**, and **Windows (`x86_64`)**, with high-speed 2D/3D/4D spectrum I/O, statistical noise floor calibration, and 4D NOESY assignment workflow improvements.

- **Original Author & Upstream Repositories:** CARA and its underlying NMR Application Framework (NAF) were created by **Rochus Keller** (ETH Zürich, GPLv2/GPLv3):
  - Upstream CARA application: [github.com/rochus-keller/CARA](https://github.com/rochus-keller/CARA)
  - Upstream NAF library: [github.com/rochus-keller/NAF](https://github.com/rochus-keller/NAF)
  - Official CARA documentation & archive: http://cara.nmr.ch
- **Academic Citation:** If you use CARA in scientific research, please cite Rochus Keller's original work: *R. L. J. Keller, "The Computer Aided Resonance Assignment Tutorial", CANTINA Verlag, 2004 (ISBN 3-88567-088-8); PhD Dissertation No. 15947, ETH Zürich, 2005.*
- **Compatibility & Versioning:** `.cara` repository files remain **100% compatible** with upstream CARA `1.9.x` / `2.0` builds. Releases of this Qt 6 edition use `v1.9.1.6-qt6.*` tags and are published via **GitHub Releases** below (links inside the archived original README at the bottom point to legacy 32-bit Qt 4 builds).

## Downloads (GitHub Releases)

- **Latest Release:** https://github.com/dubinnyi/CARA-git/releases/latest
- **All Releases:** https://github.com/dubinnyi/CARA-git/releases
- **Source Code (`master` branch):** [ZIP](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.zip) | [TAR.GZ](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.tar.gz)

| Platform | Direct Download (Latest GitHub Release) | CI Builds (Per-commit Artifacts) |
| :--- | :--- | :--- |
| **Linux (`x86_64`)** | [CARA-linux-x86_64.tar.gz](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-linux-x86_64.tar.gz) | [Actions: Build Linux](https://github.com/dubinnyi/CARA-git/actions/workflows/build-linux.yml) |
| **macOS Apple Silicon (`arm64`)** | [CARA-macos-arm64.dmg](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-arm64.dmg) · [CARA-macos-arm64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-arm64.zip) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **macOS Intel (`x86_64`)** | [CARA-macos-x86_64.dmg](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.dmg) · [CARA-macos-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.zip) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **Windows 10/11 (`x86_64`)** | [CARA-windows-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-windows-x86_64.zip) | [Actions: Build Windows](https://github.com/dubinnyi/CARA-git/actions/workflows/build-windows.yml) |

> **macOS note:** Because the app bundles are ad-hoc signed, if macOS Gatekeeper blocks the first launch, run `xattr -cr /Applications/CARA.app` (or right-click → *Open*).

## Building from Source (Qt 6 + CMake + C++17)

Requirements: **CMake ≥ 3.21**, **C++17 compiler** (GCC, Clang, or MinGW-w64 UCRT64), **Qt 6** (`Core`, `Gui`, `Widgets`, `PrintSupport`, `Svg`, `Xml`), and optionally **Ninja**.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

- **Ubuntu / Debian:** `sudo apt install build-essential cmake ninja-build qt6-base-dev libqt6svg6-dev`
- **Fedora:** `sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel qt6-qtsvg-devel`
- **macOS (Homebrew):** `brew install qt cmake ninja` and pass `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`
- **Windows (MSYS2 UCRT64):** `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-svg}`

## Summary of Changes and Fixes

### 1. Refactoring and Port to Qt 6, CMake, and C++17
- **Full Qt 6 migration (zero `Qt3Support` / `Qt5Compat`):** ported all 439 source files (`NAF/Root`, `Xml`, `Star`, `Spec`, `Gui`, `Gui2`, `Lexi`, `Qt`, `SpecView`, `SpecView3`, `Script`, `Script2`, `LuaSpec2`, `Qtl2`, `LuaQt3`, and `CARA`) to native Qt 6 APIs (`QTransform`, `QRegularExpression`, `QPageSize`/`QPageLayout`, `QStringConverter`, `QMetaType`, `QUrlQuery`, `QSvgGenerator`, native `QFrame`/`QScrollArea`/`QStackedWidget`/`QPlainTextEdit`/`QGroupBox`/`QButtonGroup`/`QListWidget`/`QComboBox`/`QMenu`).
- **Native Apple Silicon (`arm64`) support** alongside Linux `x86_64`, macOS Intel `x86_64`, and Windows `x86_64`.
- **Bundled Lua 5.1.5 preserved** together with backward-compatible `gui.*` / `qt.*` / `spec.*` bindings so existing user `.cara` scripts continue to work.
- **New CMake build system (`CMakeLists.txt` + `CARA/MyInfo.plist.in`):** clean modular targets (`cara_thirdparty`, `naf_core`, `naf_gui`, `naf_script`, `CARA`) with `AUTOMOC`/`AUTORCC`/`AUTOUIC`.
- **Fixed `QMultiHash::end()` iterator dereference UB** in `NAF/Root/Mem.cpp` (`removeGuard`, `changeGuard`, `notifyGuard`), preventing startup crashes on Qt 6.

### 2. 64-bit Architecture Port (`x86_64` / `arm64`)
- **Eliminated 64-bit pointer truncation** to 32-bit integers in `NAF/Root/SymbolString.{h,cpp}` (`quintptr` + safe `qHash`), `NAF/Root/Any.{h,cpp}` (`qptrdiff`), `NAF/Script/Engine2.cpp`, `NAF/SpecView/SpinPointView.cpp`, `NAF/SpecView3/SpinPointView3.cpp`, and `NAF/LuaQt3/LuaFrame2.cpp`.
- **Fixed critical limit constant overflow** in `NAF/Root/Units.cpp` (`Math::maxLong`/`minLong`/`maxULong` on LP64 systems).
- **Fixed binary spectrum I/O on 64-bit systems:**
  - `NAF/Spec/BrukerSpectrum.cpp`: 4-byte intensity decoding via `Root::Int32` + `memcpy`.
  - `NAF/Spec/VarianSpectrum.cpp`: fixed-width `Root::Int32`/`Root::Int16` binary headers.
  - `NAF/Spec/MappedFile.cpp`: 64-bit `Root::Int64` offsets/sizes (`fseeko`/`ftello` on POSIX, `GetFileSizeEx`/`CreateFileW` on Windows x64), removing the 2/4 GB spectrum limit and enabling Unicode file paths on Windows.
- **Fixed `sprintf` format mismatches (`size_t` / `%d`)** across `CARA` and `NAF/SpecView*`.

### 3. Vector Export Optimization (SVG / PDF) for Inkscape
- **Native Qt 6 SVG export (`QSvgGenerator`):** added `Lexi::Picture::saveSvg()` in `NAF/Lexi/Printer.{h,cpp}`.
- **Topological contour chaining** in `NAF/SpecView/ContourView.cpp` and `NAF/SpecView3/ContourView3.cpp`: stitches Marching Squares segments into continuous polylines and closed loops (removing duplicates and collinear points). All positive contours are batched into **one `<path>`** and all negative contours into **a second `<path>`** (in Inkscape, *Path → Break Apart* splits them into whole contour rings when needed).
- Disabled the 4-second interactive rendering timeout during vector export and batched 1D slices in `SliceView` / `SliceView3` into single `QPainterPath` objects.

### 4. Cross-Platform File Reading (Windows, macOS, Linux) and macOS File Dialogs
- **Unified cross-OS text normalization (`NAF/Root/TextFile.h`):** all text parsers (`SequenceFile`, `EasyProtonList`, `EasyPeakList`, `ResidueBase`, `EasySpectrum`, `SitarSpectrum`, `BrukerSpectrum`, `StarFile`/`LuaStar`, and Lua script import/execution in `Engine2`, `CodeEditor`, `ScriptView`) normalize Windows (`\r\n`), classic Mac (`\r`), and Unix (`\n`) line endings, strip UTF-8 BOM, and decode UTF-16 LE/BE BOM files without fixed 80-byte line limits.
- **Unicode paths and cross-OS `.cara` projects:** switched path conversions to `QFile::encodeName()` / `QFile::decodeName()` (and `CreateFileW` on Windows) and normalized `\` → `/` separators for relative spectrum paths (`relPath`) in `Serializer`.
- **macOS open dialogs:** added `NAF/Gui/FileDialog.h` (`Gui::getOpenFileName` / `Gui::getOpenFileNames`) with `All Files (*)` filter support.

### 5. 4D NOESY Spin Links & FourDScope Fixes
- **Post-NOESY covalent pathway resolution (`NAF/Spec/SpinPointSpace.{h,cpp}`):** previously `SpinPointSpace::fillLinks` assumed the NOESY transfer (`hops = -1`) was always the final step of the experiment (as in 2D/3D NOESY) and replaced only the single `d_noesy` coordinate inside intra-residue tuples, pairing linked protons of residue B with carbons/nitrogens of residue A in 4D heteronuclear NOESY (`4D NC-NOESY`, `4D CC-NOESY`, `4D NN-NOESY`). `SpinPointSpace` now splits pathways at `hops < 0` into pre-NOESY and post-NOESY covalent sub-pathways resolved in their respective spin systems (including Prolines, perdeuterated amide-only donors, unassigned/unlabeled methyl clusters, and symmetric bidirectional 4D NOESY cross-peaks).
- **Non-involutory 3D/4D rotation of `SpinLink` flags (`NAF/Spec/SpinSpace.cpp`):** fixed `SpinSpace::Element::assign` to permute `L_ij` link flags inversely with `d_point` (`e.isLink(rot[d1], rot[d2])`), eliminating the bug in `FourDScope3` where the 4-cycle Ortho plane rotation `(DimW, DimZ, DimX, DimY)` caused `LinkFilterSpace` to mark all Ortho spin links as hidden unless *Show Hidden Links* was enabled.
- **Ortho plane link actions & color codes (`CARA/FourDScope*.cpp`, `NAF/SpecView*/SpinPointView*.cpp`):** fixed *Delete Spin Links*, *Hide/Show Link*, *Set Link Params...*, *Spin Link Attributes...*, *Use Link Color Codes*, and 4D *Goto* navigation in `FourDScope` when the linked spins span Plane and Ortho dimensions, and fixed stale spin cleanup upon spin removal/deletion.
- **Unified bonded-pair *Propose Spins...* with combined 2D Fit (`NAF/Spec/SpinMatcher.{h,cpp}`, `CARA/Dlg.{h,cpp}`, `CARA/FourDScope*.cpp`):** when Ortho dimensions in `FourDScope` are covalently linked in the experiment procedure (e.g. 1-bond HSQC `HC`–`C` in `4D NC-NOESY` / `4D CC-NOESY` or `HN`–`N` in `4D NN-NOESY`), *Propose Spins...* now filters candidates strictly to covalently bonded intra-system spin pairs, ranks them by combined 2D chemical-shift fitness (`1 - sqrt(0.5 * ((d1/tol1)^2 + (d2/tol2)^2))`), and displays a single unified table with one-click / double-click selection (also fixed 4th-column spin selection in `Dlg::selectSpinQuadruple`).
- ***Show Spin Links* prompt, existing-link highlighting & *Only free* filter (`CARA/Dlg.{h,cpp}`, `CARA/ProposeSpinDlg.{h,cpp}`, `NAF/Gui/ListView.{h,cpp}`, `CARA/*Scope*.cpp`):** invoking any *Propose Spins* action while *Show Spin Links* is turned off prompts to enable spin-link display (*Yes (Recommended)* / *No*), and all spin-link selection dialogs across 2D/3D/4D scopes highlight already-linked candidates in pale pink with a dark indicator dot and `Already linked` status, block selecting duplicate links, auto-select the best free candidate, and provide an `Only free` checkbox filter.
- **Window & popup dialog ergonomics (`NAF/Root/Application.{h,cpp}`, `NAF/SpecView3/GenericScope.cpp`, `NAF/Lexi/MainWindow.cpp`, `CARA/*.cpp`):** main CARA Explorer and all Scope windows initialize and restore from maximized mode to a comfortable normal geometry slightly smaller than the screen's `availableGeometry()` (instead of shrinking to a tiny `~450×180` window), and modal popup dialogs detach their native transient-parent weld so they can be dragged freely anywhere on screen on GNOME/Mutter (Wayland and X11) without covering spectrum peaks.

### 6. High-Speed 2D/3D/4D Spectrum I/O & Statistical Noise Calibration
- **64-bit memory-mapped and whole-tile I/O (`NAF/Spec/FileSpectrum.{h,cpp}`, `NAF/Spec/Stream.h`, `NAF/Spec/TransposedTileSpec.cpp`):** raised the 64-bit `mmap` threshold to 16 GiB (with automatic fallback and `pread` whole-tile block reads across Bruker `2rr`/`3rrr`/`4rrrr`, XEASY, NMRPipe, and Sparky UCSF spectra), persistent active spectrum handles, zero-copy `Overview` buffer sharing, orthogonal-dimension cursor filtering in `SpecProjector`, batched `PointMdl` updates, and `QPixmap` contour layer caching — eliminating UI freezes in `FourDScope` and `PolyScope` on multi-gigabyte 4D datasets.
- **Tail-calibrated nD noise model & $t_1$-band projections (`NAF/Spec/SpecNoise.{h,cpp}`, `NAF/SpecView*/ContourView*.{h,cpp}`, `NAF/SpecView*/SliceView*.{h,cpp}`):** estimates baseline noise and extreme-value contour thresholds from peak-free quiet blocks for both standard FT Gaussian spectra and heavy-tailed NUS reconstructions (`spec_noise_v2` disk cache), detects true edge-to-edge $t_1$/water noise stripes and hyperplanes via segmented lower-quartile statistics without false elevations over crowded peak bands, renders contours inside noisy bands at ~74% transparency, and draws dashed noise bounds on 1D projections.
- **`in sigmas` contour threshold mode (`NAF/SpecView3/ContourParamDlg.{h,cpp}`, `CARA/Dlg.{h,cpp}`):** contour parameter dialogs express `Threshold` in multiples of `sigma` by default (with live conversion to/from raw spectrum intensity units when toggled) and warn before rendering inside the thermal noise floor.

### 7. Automated CI Builds, CTest Suite & Releases via GitHub Actions
- `.github/workflows/build-linux.yml` (Ubuntu 24.04 / Qt 6 / CMake + 2D/3D/4D spin-link `ctest` suite + headless smoke test)
- `.github/workflows/build-macos.yml` (macOS 15 `arm64` & `x86_64` / Homebrew Qt 6 / CMake + `macdeployqt` + `codesign` + DMG/ZIP)
- `.github/workflows/build-windows.yml` (Windows `x86_64` / MSYS2 UCRT64 Qt 6 / CMake + `windeployqt6` + portable ZIP + smoke test)

---

*Below is the original README from the CARA authors (for historical reference; download links there point to legacy `cara.nmr.ch` builds).*

---

# Computer Aided Resonance Assignment (CARA)
CARA is a software application for the analysis of NMR spectra and computer aided resonance assignment which is particularly suited for biomacromolecules. Dedicated tools for backbone assignment, side chain assignment, and peak integration support the entire process of structure determination.
For more information about CARA please refer to the official website at http://cara.nmr.ch.

## Download and Installation
CARA is deployed as a compressed single-file executable for all major platforms. See http://cara.nmr.ch/doku.php/cara_downloads. The executable is built from the source code accessible here. Of course you can build the executable yourself if you want (see below for instructions). Since CARA is a single executable, it can just be downloaded and unpacked. No installation is necessary. You therefore need no special privileges to run CARA on your machine. 

## How to Build CARA

### Preconditions
CARA requires Qt4.x. Our single-file executables are static builds based on Qt 4.4.3. But CARA compiles also well with the Qt 4.8 series. It does not yet compile with Qt 5 due to the missing Qt3 support library still in use by CARA. Please also note that we didn't try yet to do 64 bit compilations. If you intend to try it we're interested in the results.

You can download the Qt 4.4.3 source tree from here: http://download.qt.io/archive/qt/4.4/qt-all-opensource-src-4.4.3.tar.gz

The source tree also includes documentation and build instructions.

If you intend to do static builds on Windows without dependency on C++ runtime libs and manifest complications, follow the recommendations in this post: http://www.archivum.info/qt-interest@trolltech.com/2007-02/00039/Fed-up-with-Windows-runtime-DLLs-and-manifest-files-Here's-a-solution.html

Here is the summary on how to do independent Qt Win32 static builds:
1. in Qt/mkspecs/win32-msvc2005/qmake.conf replace MD with MT and MDd with MTd
2. in Qt/mkspecs/features clear the content of the two embed_manifest_*.prf files (but don't delete the files)
3. run configure -release -static -platform win32-msvc2005

### Build Steps
Follow these steps if you inted to build CARA yourself (don't forget to meet the preconditions before you start):

1. Create a directory; let's call it BUILD_DIR
2. Download the CARA source code from https://github.com/rochus-keller/CARA/archive/master.zip and unpack it to the BUILD_DIR; rename "CARA-Master" to "CARA".
3. Download the NAF source code from https://github.com/rochus-keller/NAF/archive/master.zip and unpack it to the BUILD_DIR; rename "NAF-Master" to "NAF".
4. Create the subdirectory "Lua" in BUILD_DIR; download the modified Lua source from http://cara.nmr-software.org/download/Lua_5.1.5_CARA_modified.tar.gz and unpack it to the subdirectory.
5. Create the subdirectory "Newmat" in BUILD_DIR; download the modified Newmat source from http://cara.nmr-software.org/download/Newmat_10_CARA_modified.tar.gz and unpack it to the subdirectory.
6. Create the subdirectory "Expat" in BUILD_DIR; download the modified Expat source from http://cara.nmr-software.org/download/Expat_2_CARA_modified.tar.gz and unpack it to the subdirectory.
7. Goto the BUILD_DIR/CARA subdirectory and execute `QTDIR/bin/qmake Cara2.pro` (see the Qt documentation concerning QTDIR).
8. Run make; after a couple of minutes you will find the executable in the tmp subdirectory.

Alternatively you can open Cara2.pro using QtCreator and build it there.

## Support
If you need support or would like to post issues or feature requests please use our forum: http://forum.cara.nmr.ch/

Documentation is available under http://cara.nmr.ch/doku.php/cara_documentation.
