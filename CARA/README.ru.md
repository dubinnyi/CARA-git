<p align="right">
  <a href="README.md">English</a> | <strong>Русский</strong>
</p>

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
- **Совместимость с современными компиляторами (GCC 14/15, MinGW-w64 C++14, Apple Clang / `libc++`):**
  - Убран устаревший 32-битный флаг `CONFIG += x86` для `macx` в `CARA/Cara2.pro`, добавлена совместимость ресурсного файла `CARA/Cara2.rc` с MinGW-w64 (`<winresrc.h>` вместо MFC `afxres.h`).
  - В `NAF/Script2/ValueBinding.h` (`CheckTypeCompatibility`) и `NAF/Root/Units.h` (`Root::Conversion`) проверка типов переведена на `const U&` / `const T&` вместо передачи по значению (устранена ошибка удалённого конструктора копирования `QPrinter` в C++11/14).
  - В `NAF/Root/SymbolString.h` убран лишний квалификатор `const` у возвращаемых типов `operator QByteArray()` и `operator QString()` для совместимости с `std::map` в Apple Clang `libc++`.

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

*Ниже приведён перевод оригинального README от создателей CARA (оригинальный текст на английском доступен в [README.md](README.md)).*

---

# Computer Aided Resonance Assignment (CARA)
CARA — это программное обеспечение для анализа спектров ЯМР и автоматизированного отнесения резонансов, особенно хорошо подходящее для биомакромолекул. Специализированные инструменты для отнесения основной цепи, боковых цепей и интегрирования пиков поддерживают весь процесс определения пространственной структуры.
Подробнее о CARA можно узнать на официальном сайте: http://cara.nmr.ch.

## Скачивание и установка
CARA распространяется в виде сжатого автономного исполняемого файла для всех основных платформ: http://cara.nmr.ch/doku.php/cara_downloads. Исполняемый файл собирается из исходного кода, доступного здесь; при желании вы можете собрать его самостоятельно (см. инструкцию ниже). Поскольку CARA представляет собой единый исполняемый файл, его достаточно скачать и распаковать — установка и права администратора не требуются.

## Как собрать CARA

### Требования
Для сборки CARA требуется Qt 4.x. Официальные автономные сборки выполнялись статически на базе Qt 4.4.3, но CARA также хорошо компилируется с серией Qt 4.8. Сборка под Qt 5 не поддерживается из-за отсутствия библиотеки Qt3Support, которую CARA продолжает использовать. *(Примечание: в оригинальном README отмечалось, что 64-битные сборки авторами не проверялись — в данном форке 64-битная поддержка реализована, см. раздел выше.)*

Архив исходного кода Qt 4.4.3 доступен по адресу: http://download.qt.io/archive/qt/4.4/qt-all-opensource-src-4.4.3.tar.gz

В дереве исходников также содержатся документация и инструкции по сборке.

Если вы планируете делать статическую сборку под Windows без зависимости от библиотек C++ runtime и проблем с манифестами, авторы рекомендовали следующую инструкцию (http://www.archivum.info/qt-interest@trolltech.com/2007-02/00039/Fed-up-with-Windows-runtime-DLLs-and-manifest-files-Here's-a-solution.html):
1. В `Qt/mkspecs/win32-msvc2005/qmake.conf` заменить `MD` на `MT` и `MDd` на `MTd`.
2. В `Qt/mkspecs/features` очистить содержимое двух файлов `embed_manifest_*.prf` (не удаляя сами файлы).
3. Выполнить `configure -release -static -platform win32-msvc2005`.

### Шаги сборки
Если вы хотите собрать CARA самостоятельно (убедитесь, что выполнены все требования выше):

1. Создайте рабочий каталог, например `BUILD_DIR`.
2. Скачайте исходный код CARA с https://github.com/rochus-keller/CARA/archive/master.zip, распакуйте в `BUILD_DIR` и переименуйте `CARA-Master` в `CARA`.
3. Скачайте исходный код NAF с https://github.com/rochus-keller/NAF/archive/master.zip, распакуйте в `BUILD_DIR` и переименуйте `NAF-Master` в `NAF`.
4. Создайте подкаталог `Lua` в `BUILD_DIR`; скачайте модифицированные исходники Lua с http://cara.nmr-software.org/download/Lua_5.1.5_CARA_modified.tar.gz и распакуйте их туда.
5. Создайте подкаталог `Newmat` в `BUILD_DIR`; скачайте модифицированные исходники Newmat с http://cara.nmr-software.org/download/Newmat_10_CARA_modified.tar.gz и распакуйте их туда.
6. Создайте подкаталог `Expat` в `BUILD_DIR`; скачайте модифицированные исходники Expat с http://cara.nmr-software.org/download/Expat_2_CARA_modified.tar.gz и распакуйте их туда.
7. Перейдите в подкаталог `BUILD_DIR/CARA` и выполните `QTDIR/bin/qmake Cara2.pro` (см. документацию Qt по переменной `QTDIR`).
8. Запустите `make`; через несколько минут исполняемый файл появится в подкаталоге `tmp`.

В качестве альтернативы можно открыть `Cara2.pro` в Qt Creator и выполнить сборку там.

## Поддержка
Для вопросов, сообщений об ошибках и предложений используйте форум: http://forum.cara.nmr.ch/

Документация доступна по адресу: http://cara.nmr.ch/doku.php/cara_documentation.
