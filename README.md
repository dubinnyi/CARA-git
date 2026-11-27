> **Примечание:** Исходный код данного форка CARA был отредактирован с помощью **Gemini 4 Neon (High)**.

## Что было изменено и какие проблемы решены

### 1. Портирование на 64-битную архитектуру (`x86_64` — Linux, macOS, Windows)
- **Устранено усечение 64-битных указателей** до 32-битных целых в `NAF/Root/SymbolString.{h,cpp}` (`quintptr` + безопасный `qHash`), `NAF/Root/Any.{h,cpp}` (`qptrdiff`), `NAF/Script/Engine2.cpp`, `NAF/SpecView/SpinPointView.cpp`, `NAF/SpecView3/SpinPointView3.cpp` и `NAF/LuaQt3/LuaFrame2.cpp`.
- **Исправлено критическое переполнение констант пределов** в `NAF/Root/Units.cpp`: ранее `Math::maxLong`/`minLong`/`maxULong` инициализировались из 64-битных `LONG_MAX`/`LONG_MIN`/`ULONG_MAX` в 32-битные типы (`Int32`/`UInt32`), превращаясь на LP64 в `-1` и `0`.
- **Исправлено бинарное чтение спектров на 64-битных системах:**
  - `NAF/Spec/BrukerSpectrum.cpp`: чтение 4-байтовых интенсивностей переведено с `long` (8 байт на Linux/macOS `x86_64`) на `Root::Int32` через `memcpy`.
  - `NAF/Spec/VarianSpectrum.cpp`: поля бинарных заголовков (`datafilehead`, `datablockhead`, `hypercmplxbhead`) переведены с `long`/`short` на фиксированные `Root::Int32`/`Root::Int16`.
  - `NAF/Spec/MappedFile.cpp`: смещения и размеры файлов переведены на 64-битный `Root::Int64` (`fseeko`/`ftello` на POSIX и `GetFileSizeEx`/`CreateFileW` на Windows x64), что снимает ограничение в 2/4 ГБ для больших 3D/4D-спектров и добавляет поддержку Unicode-путей под Windows.
- **Устранены несоответствия форматов `sprintf` (`size_t` / `%d`)** в `CARA` и `NAF/SpecView*`.
- **Совместимость сборки:** убран устаревший 32-битный флаг `CONFIG += x86` для `macx` в `CARA/Cara2.pro`, добавлена совместимость ресурсного файла `CARA/Cara2.rc` с MinGW-w64 (`<winresrc.h>` вместо MFC `afxres.h`).

### 2. Оптимизация векторного экспорта спектров (SVG / PDF / PostScript) для Inkscape
- **Проблема:** раньше каждый маленький отрезок Marching Squares сохранялся отдельным элементом `<line>`, из-за чего 2D ЯМР-спектр состоял из десятков и сотен тысяч отдельных объектов и намертво вешал Inkscape.
- **Решение:**
  - В `NAF/Lexi/Canvas.{h,cpp}` добавлена отрисовка составных путей `Canvas::drawPath(const QPainterPath&, ...)` с явным `Qt::NoBrush`.
  - В `NAF/SpecView/ContourView.cpp` и `NAF/SpecView3/ContourView3.cpp` реализована топологическая сшивка смежных отрезков Marching Squares по общим рёбрам сетки в непрерывные полилинии и замкнутые контурные кольца с удалением дубликатов и коллинеарных точек. Все положительные контуры спектра объединяются в **один `<path>`**, все отрицательные — во **второй `<path>`** (при необходимости в Inkscape команда *Path → Break Apart* разбивает его на цельные контурные кольца).
  - При векторном экспорте отключён 4-секундный интерактивный таймаут.
  - 1D-срезы в `NAF/SpecView/SliceView.cpp` и `NAF/SpecView3/SliceView3.cpp` также выводятся единым `QPainterPath`.

### 3. Кроссплатформенное чтение файлов (Windows, macOS, Linux) и диалоги macOS
- **Диалоги выбора файлов на macOS:** добавлен `NAF/Gui/FileDialog.h` (`Gui::getOpenFileName` / `Gui::getOpenFileNames`), который на macOS включает `QFileDialog::DontUseNativeDialog` (устраняя баг Qt 4 `NSOpenPanel`, из-за которого файлы `.seq`, `.prot`, `.peaks`, `.bmrb`, `.cara` отображались серыми) и добавляет фильтр `All Files (*)` во всех диалогах открытия.
- **Единая нормализация текстовых файлов (`NAF/Root/TextFile.h`):** все текстовые парсеры (`SequenceFile`, `EasyProtonList`, `EasyPeakList`, `ResidueBase`, `EasySpectrum`, `SitarSpectrum`, `BrukerSpectrum`, `StarFile`/`LuaStar`, а также импорт/выполнение Lua-скриптов в `Engine2`, `CodeEditor`, `ScriptView`) теперь корректно открывают файлы, созданные или отредактированные в других ОС:
  - нормализуются переводы строк **Windows (`\r\n`)**, **classic Mac (`\r`)**, **Unix (`\n`)** и смешанные;
  - автоматически снимается **UTF-8 BOM** и декодируются **UTF-16 LE / BE BOM** (формат «Unicode» Блокнота Windows / Excel);
  - убраны небезопасные буферы `fscanf`/`fgets` и ограничение длины строки 80 байт.
- **Unicode-пути и кросс-ОС проекты `.cara`:** передача путей во всех модулях CARA/NAF переведена на `QFile::encodeName()` / `QFile::decodeName()` (и `CreateFileW` на Windows), а в `Serializer` нормализуются разделители `\` → `/` для относительных путей спектров `relPath` между Windows и Linux/macOS.

### 4. Автоматическая сборка через GitHub Actions (Linux, macOS, Windows)
- Добавлены workflow-файлы `.github/workflows/build-linux.yml`, `build-macos.yml`, `build-windows.yml` и `.gitignore`.

---

## Скачивание сборок и исходников

### Готовые бинарные сборки (после публикации релиза с тегом `v*`)

| Платформа | Прямая ссылка (последний релиз) | Сборки CI (Artifacts на каждый коммит) |
| :--- | :--- | :--- |
| **Linux (x86_64)** | [CARA-linux-x86_64.tar.gz](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-linux-x86_64.tar.gz) | [Actions: Build Linux](https://github.com/dubinnyi/CARA-git/actions/workflows/build-linux.yml) |
| **macOS (x86_64, DMG)** | [CARA-macos-x86_64.dmg](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.dmg) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **macOS (x86_64, ZIP)** | [CARA-macos-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.zip) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **Windows 10/11 (x86_64, ZIP)** | [CARA-windows-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-windows-x86_64.zip) | [Actions: Build Windows](https://github.com/dubinnyi/CARA-git/actions/workflows/build-windows.yml) |

- Все релизы: https://github.com/dubinnyi/CARA-git/releases
- Исходный код ветки `master`: [ZIP](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.zip) | [TAR.GZ](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.tar.gz)

---

*Ниже приведён оригинальный README от создателей CARA.*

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
