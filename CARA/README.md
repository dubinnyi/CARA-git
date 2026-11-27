<p align="right">
  <strong>English</strong> | <a href="README.ru.md">Русский</a>
</p>

> **Note:** The source code of this CARA fork was edited with **Gemini 4 Neon (High)**.

## Summary of Changes and Fixes

### 1. 64-bit Architecture Port (`x86_64` — Linux, macOS, Windows)
- **Eliminated 64-bit pointer truncation** to 32-bit integers in `NAF/Root/SymbolString.{h,cpp}` (`quintptr` + safe `qHash`), `NAF/Root/Any.{h,cpp}` (`qptrdiff`), `NAF/Script/Engine2.cpp`, `NAF/SpecView/SpinPointView.cpp`, `NAF/SpecView3/SpinPointView3.cpp`, and `NAF/LuaQt3/LuaFrame2.cpp`.
- **Fixed critical limit constant overflow** in `NAF/Root/Units.cpp`: previously `Math::maxLong`/`minLong`/`maxULong` initialized 32-bit types (`Int32`/`UInt32`) from 64-bit `LONG_MAX`/`LONG_MIN`/`ULONG_MAX`, wrapping to `-1` and `0` on LP64 systems.
- **Fixed binary spectrum I/O on 64-bit systems:**
  - `NAF/Spec/BrukerSpectrum.cpp`: switched 4-byte intensity decoding from `long` (8 bytes on Linux/macOS `x86_64`) to `Root::Int32` via `memcpy`.
  - `NAF/Spec/VarianSpectrum.cpp`: changed binary header fields (`datafilehead`, `datablockhead`, `hypercmplxbhead`) from `long`/`short` to fixed-width `Root::Int32`/`Root::Int16`.
  - `NAF/Spec/MappedFile.cpp`: switched file offsets and sizes to 64-bit `Root::Int64` (`fseeko`/`ftello` on POSIX and `GetFileSizeEx`/`CreateFileW` on Windows x64), removing the 2/4 GB limit for large 3D/4D spectra and enabling Unicode file paths on Windows.
- **Fixed `sprintf` format mismatches (`size_t` / `%d`)** in `CARA` and `NAF/SpecView*`.
- **Modern compiler compatibility (GCC 14/15, MinGW-w64 C++14, Apple Clang / `libc++`):**
  - Removed obsolete 32-bit `CONFIG += x86` for `macx` in `CARA/Cara2.pro` and added `<winresrc.h>` support for MinGW-w64 in `CARA/Cara2.rc`.
  - Fixed `CheckTypeCompatibility` (`NAF/Script2/ValueBinding.h`) and `Root::Conversion` (`NAF/Root/Units.h`) to test `const U&` / `const T&` instead of passing by value (preventing deleted copy-constructor errors on `QPrinter` in C++11/14).
  - Removed redundant top-level `const` return qualifiers on `SymbolString::operator QByteArray()` / `operator QString()` (`NAF/Root/SymbolString.h`) for Apple Clang `libc++` `std::map` compatibility.

### 2. Vector Export Optimization (SVG / PDF / PostScript) for Inkscape
- **Problem:** previously every Marching Squares segment was exported as an individual `<line>` element, turning a 2D NMR spectrum into tens or hundreds of thousands of objects and freezing Inkscape.
- **Solution:**
  - Added compound path drawing `Canvas::drawPath(const QPainterPath&, ...)` with explicit `Qt::NoBrush` in `NAF/Lexi/Canvas.{h,cpp}`.
  - Implemented topological contour chaining in `NAF/SpecView/ContourView.cpp` and `NAF/SpecView3/ContourView3.cpp` to stitch adjacent Marching Squares segments across shared grid edges into continuous polylines and closed loops (removing duplicates and collinear points). All positive contours are batched into **one `<path>`** and all negative contours into **a second `<path>`** (in Inkscape, *Path → Break Apart* splits them into whole contour rings when needed).
  - Disabled the 4-second interactive rendering timeout during vector export.
  - Batched 1D slices in `NAF/SpecView/SliceView.cpp` and `NAF/SpecView3/SliceView3.cpp` into single `QPainterPath` objects.

### 3. Cross-Platform File Reading (Windows, macOS, Linux) and macOS File Dialogs
- **macOS open dialogs:** added `NAF/Gui/FileDialog.h` (`Gui::getOpenFileName` / `Gui::getOpenFileNames`) enabling `QFileDialog::DontUseNativeDialog` on macOS (fixing the Qt 4 `NSOpenPanel` bug that greyed out `.seq`, `.prot`, `.peaks`, `.bmrb`, and `.cara` files) and adding an `All Files (*)` filter.
- **Unified cross-OS text normalization (`NAF/Root/TextFile.h`):** all text parsers (`SequenceFile`, `EasyProtonList`, `EasyPeakList`, `ResidueBase`, `EasySpectrum`, `SitarSpectrum`, `BrukerSpectrum`, `StarFile`/`LuaStar`, and Lua script import/execution in `Engine2`, `CodeEditor`, `ScriptView`) now reliably open files created or edited on any OS:
  - normalizes **Windows (`\r\n`)**, **classic Mac (`\r`)**, **Unix (`\n`)**, and mixed line endings;
  - automatically strips **UTF-8 BOM** and decodes **UTF-16 LE / BE BOM** (Windows Notepad "Unicode" / Excel "Unicode Text");
  - removes unsafe fixed-size `fscanf`/`fgets` buffers and 80-byte line length limits.
- **Unicode paths and cross-OS `.cara` projects:** switched path conversions across CARA/NAF to `QFile::encodeName()` / `QFile::decodeName()` (and `CreateFileW` on Windows), and normalized `\` → `/` separators for relative spectrum paths (`relPath`) in `Serializer`.

### 4. Automated Builds via GitHub Actions (Linux, macOS, Windows)
- Added `.github/workflows/build-linux.yml`, `build-macos.yml`, `build-windows.yml`, and `.gitignore`.

---

## Downloads (Binaries & Source Code)

### Pre-built Binaries (published on `v*` release tags)

| Platform | Direct Download (Latest Release) | CI Builds (Per-commit Artifacts) |
| :--- | :--- | :--- |
| **Linux (x86_64)** | [CARA-linux-x86_64.tar.gz](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-linux-x86_64.tar.gz) | [Actions: Build Linux](https://github.com/dubinnyi/CARA-git/actions/workflows/build-linux.yml) |
| **macOS (x86_64, DMG)** | [CARA-macos-x86_64.dmg](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.dmg) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **macOS (x86_64, ZIP)** | [CARA-macos-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.zip) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **Windows 10/11 (x86_64, ZIP)** | [CARA-windows-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-windows-x86_64.zip) | [Actions: Build Windows](https://github.com/dubinnyi/CARA-git/actions/workflows/build-windows.yml) |

- All releases: https://github.com/dubinnyi/CARA-git/releases
- Source code (`master` branch): [ZIP](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.zip) | [TAR.GZ](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.tar.gz)

---

*Below is the original README from the CARA authors.*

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
