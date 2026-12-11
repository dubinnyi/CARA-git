<p align="right">
  <a href="README.md">English</a> | <strong>Русский</strong>
</p>

# CARA (Qt 6 Edition) — переработанный и оптимизированный 64-битный порт (Qt 6 / CMake / C++17)

В этом репозитории развивается нативный 64-битный порт и оптимизированная сборка **CARA** (*Computer Aided Resonance Assignment*) на базе **Qt 6 / CMake / C++17** для современных систем **Linux (`x86_64`)**, **macOS (`arm64` Apple Silicon и `x86_64` Intel)** и **Windows (`x86_64`)** — с ускоренным доступом к большим 2D/3D/4D спектрам, статистической калибровкой уровня шума и доработками для 4D NOESY.

- **Оригинальный автор и базовые репозитории (Upstream):** система CARA и библиотека NMR Application Framework (NAF) созданы **Рохусом Келлером (Rochus Keller, ETH Zürich)** под лицензией GPLv2/GPLv3:
  - Оригинальный репозиторий приложения CARA: [github.com/rochus-keller/CARA](https://github.com/rochus-keller/CARA)
  - Оригинальный репозиторий фреймворка NAF: [github.com/rochus-keller/NAF](https://github.com/rochus-keller/NAF)
  - Официальная документация и архив проекта: http://cara.nmr.ch
- **Цитирование в научных публикациях:** при использовании CARA в научной работе, пожалуйста, цитируйте оригинальную работу Рохуса Келлера: *R. L. J. Keller, "The Computer Aided Resonance Assignment Tutorial", CANTINA Verlag, 2004 (ISBN 3-88567-088-8); PhD Dissertation No. 15947, ETH Zürich, 2005.*
- **Совместимость и нумерация релизов:** файлы проектов `.cara` сохраняют **100% совместимость** с оригинальными сборками CARA `1.9.x` / `2.0`. Релизы данной редакции на Qt 6 маркируются тегами `v1.9.1.6-qt6.*` и публикуются в разделе **GitHub Releases** ниже (ссылки в архивном оригинальном README внизу страницы ведут на старые 32-битные сборки Qt 4).

## Скачивание готовых сборок (GitHub Releases)

- **Последний релиз:** https://github.com/dubinnyi/CARA-git/releases/latest
- **Все релизы:** https://github.com/dubinnyi/CARA-git/releases
- **Исходный код ветки `master`:** [ZIP](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.zip) | [TAR.GZ](https://github.com/dubinnyi/CARA-git/archive/refs/heads/master.tar.gz)

| Платформа | Прямая ссылка (последний релиз GitHub) | Сборки CI (Artifacts на каждый коммит) |
| :--- | :--- | :--- |
| **Linux (`x86_64`)** | [CARA-linux-x86_64.tar.gz](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-linux-x86_64.tar.gz) | [Actions: Build Linux](https://github.com/dubinnyi/CARA-git/actions/workflows/build-linux.yml) |
| **macOS Apple Silicon (`arm64`)** | [CARA-macos-arm64.dmg](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-arm64.dmg) · [CARA-macos-arm64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-arm64.zip) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **macOS Intel (`x86_64`)** | [CARA-macos-x86_64.dmg](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.dmg) · [CARA-macos-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-macos-x86_64.zip) | [Actions: Build macOS](https://github.com/dubinnyi/CARA-git/actions/workflows/build-macos.yml) |
| **Windows 10/11 (`x86_64`)** | [CARA-windows-x86_64.zip](https://github.com/dubinnyi/CARA-git/releases/latest/download/CARA-windows-x86_64.zip) | [Actions: Build Windows](https://github.com/dubinnyi/CARA-git/actions/workflows/build-windows.yml) |

> **Примечание для macOS:** Сборки подписаны локальной подписью (`ad-hoc`). Если при первом запуске macOS Gatekeeper блокирует приложение, выполните `xattr -cr /Applications/CARA.app` (или откройте через правый клик → *Открыть*).

## Сборка из исходного кода (Qt 6 + CMake + C++17)

Требования: **CMake ≥ 3.21**, компилятор с поддержкой **C++17** (GCC, Clang или MinGW-w64 UCRT64), **Qt 6** (`Core`, `Gui`, `Widgets`, `PrintSupport`, `Svg`, `Xml`) и (опционально) **Ninja**.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

- **Ubuntu / Debian:** `sudo apt install build-essential cmake ninja-build qt6-base-dev libqt6svg6-dev`
- **Fedora:** `sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel qt6-qtsvg-devel`
- **macOS (Homebrew):** `brew install qt cmake ninja` и передать `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`
- **Windows (MSYS2 UCRT64):** `pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-svg}`

## Что было изменено и какие проблемы решены

### 1. Рефакторинг и перенос на Qt 6, CMake и C++17
- **Полный перенос на Qt 6 (без `Qt3Support` и `Qt5Compat`):** портированы все 439 файлов исходного кода (`NAF/Root`, `Xml`, `Star`, `Spec`, `Gui`, `Gui2`, `Lexi`, `Qt`, `SpecView`, `SpecView3`, `Script`, `Script2`, `LuaSpec2`, `Qtl2`, `LuaQt3` и `CARA`) на нативные API Qt 6 (`QTransform`, `QRegularExpression`, `QPageSize`/`QPageLayout`, `QStringConverter`, `QMetaType`, `QUrlQuery`, `QSvgGenerator`, нативные `QFrame`/`QScrollArea`/`QStackedWidget`/`QPlainTextEdit`/`QGroupBox`/`QButtonGroup`/`QListWidget`/`QComboBox`/`QMenu`).
- **Нативная поддержка Apple Silicon (`arm64`)** наряду с Linux `x86_64`, macOS Intel `x86_64` и Windows `x86_64`.
- **Сохранён встроенный Lua 5.1.5** и обратная совместимость Lua API (`gui.*`, `qt.*`, `spec.*`), чтобы все пользовательские `.cara`-скрипты продолжали работать.
- **Новая система сборки на CMake (`CMakeLists.txt` + `CARA/MyInfo.plist.in`):** модульные цели (`cara_thirdparty`, `naf_core`, `naf_gui`, `naf_script`, `CARA`) с `AUTOMOC`/`AUTORCC`/`AUTOUIC`.
- **Исправлен баг разыменования итератора `QMultiHash::end()`** в `NAF/Root/Mem.cpp` (`removeGuard`, `changeGuard`, `notifyGuard`), вызывавший падение при запуске на Qt 6.

### 2. Портирование на 64-битную архитектуру (`x86_64` / `arm64`)
- **Устранено усечение 64-битных указателей** до 32-битных целых в `NAF/Root/SymbolString.{h,cpp}` (`quintptr` + безопасный `qHash`), `NAF/Root/Any.{h,cpp}` (`qptrdiff`), `NAF/Script/Engine2.cpp`, `NAF/SpecView/SpinPointView.cpp`, `NAF/SpecView3/SpinPointView3.cpp` и `NAF/LuaQt3/LuaFrame2.cpp`.
- **Исправлено критическое переполнение констант пределов** в `NAF/Root/Units.cpp` (`Math::maxLong`/`minLong`/`maxULong` на LP64).
- **Исправлено бинарное чтение спектров на 64-битных системах:**
  - `NAF/Spec/BrukerSpectrum.cpp`: чтение 4-байтовых интенсивностей переведено на `Root::Int32` через `memcpy`.
  - `NAF/Spec/VarianSpectrum.cpp`: поля бинарных заголовков переведены на фиксированные `Root::Int32`/`Root::Int16`.
  - `NAF/Spec/MappedFile.cpp`: смещения и размеры файлов переведены на 64-битный `Root::Int64` (`fseeko`/`ftello` на POSIX и `GetFileSizeEx`/`CreateFileW` на Windows x64), снято ограничение в 2/4 ГБ и добавлена поддержка Unicode-путей на Windows.
- **Устранены несоответствия форматов `sprintf` (`size_t` / `%d`)** в `CARA` и `NAF/SpecView*`.

### 3. Оптимизация векторного экспорта спектров (SVG / PDF) для Inkscape
- **Нативный векторный SVG-экспорт в Qt 6 (`QSvgGenerator`):** добавлен `Lexi::Picture::saveSvg()` в `NAF/Lexi/Printer.{h,cpp}`.
- **Топологическая сшивка контуров** в `NAF/SpecView/ContourView.cpp` и `NAF/SpecView3/ContourView3.cpp`: смежные отрезки Marching Squares объединяются в непрерывные полилинии и замкнутые контурные кольца с удалением дубликатов и коллинеарных точек. Все положительные контуры объединяются в **один `<path>`**, все отрицательные — во **второй `<path>`** (в Inkscape команда *Path → Break Apart* при необходимости разбивает их на цельные контурные кольца).
- При векторном экспорте отключён 4-секундный интерактивный таймаут, а 1D-срезы в `SliceView` / `SliceView3` выводятся единым `QPainterPath`.

### 4. Кроссплатформенное чтение файлов (Windows, macOS, Linux) и диалоги macOS
- **Единая нормализация текстовых файлов (`NAF/Root/TextFile.h`):** все текстовые парсеры (`SequenceFile`, `EasyProtonList`, `EasyPeakList`, `ResidueBase`, `EasySpectrum`, `SitarSpectrum`, `BrukerSpectrum`, `StarFile`/`LuaStar`, а также импорт и выполнение Lua-скриптов в `Engine2`, `CodeEditor`, `ScriptView`) автоматически нормализуют переводы строк Windows (`\r\n`), classic Mac (`\r`) и Unix (`\n`), снимают UTF-8 BOM и декодируют UTF-16 LE/BE BOM без фиксированного ограничения в 80 байт на строку.
- **Unicode-пути и кросс-ОС проекты `.cara`:** передача путей переведена на `QFile::encodeName()` / `QFile::decodeName()` (и `CreateFileW` на Windows), а в `Serializer` нормализуются разделители `\` → `/` для относительных путей спектров `relPath`.
- **Диалоги выбора файлов на macOS:** добавлен `NAF/Gui/FileDialog.h` (`Gui::getOpenFileName` / `Gui::getOpenFileNames`) с фильтром `All Files (*)`.

### 5. Исправление спин-линков в 4D NOESY и работы FourDScope
- **Разрешение ковалентного пути после шага NOESY (`NAF/Spec/SpinPointSpace.{h,cpp}`):** ранее `SpinPointSpace::fillLinks` предполагал, что шаг NOESY (`hops = -1`) всегда является конечным (как в 2D/3D NOESY), и подменял во внутриостаточных кортежах только одну координату `d_noesy`, из-за чего в 4D гетероядерных NOESY (`4D NC-NOESY`, `4D CC-NOESY`, `4D NN-NOESY`) протоны связанного остатка B комбинировались с углеродами/азотами текущего остатка A. Теперь процедура разбивается на границе `hops < 0` на до-NOESY и после-NOESY ковалентные подпути, каждый из которых вычисляется в своей спиновой системе (включая пролины, пердейтерированные амидные доноры без собственных `HC/C`, неназначенные метильные кластеры и симметричные двунаправленные 4D кросс-пики).
- **Поворот флагов `SpinLink` для несамообратных 3D/4D перестановок (`NAF/Spec/SpinSpace.cpp`):** исправлен `SpinSpace::Element::assign` (`e.isLink(rot[d1], rot[d2])`), благодаря чему 4-цикл орто-плоскости `(DimW, DimZ, DimX, DimY)` в `FourDScope3` больше не приводит к ложному скрытию всех спин-линков фильтром `LinkFilterSpace` — `Show Spin Links` работает сразу без включения `Show Hidden Links`.
- **Команды управления линками и цветовые коды в `FourDScope` (`CARA/FourDScope*.cpp`, `NAF/SpecView*/SpinPointView*.cpp`):** исправлены `Delete Spin Links`, `Hide/Show Link`, `Set Link Params...`, `Spin Link Attributes...`, `Use Link Color Codes` и 4D-навигация `Goto` на орто-плоскости, а также очистка 3D/4D точек при удалении несвязанных якорных спинов.
- **Единый список ковалентно связанных пар в `Propose Spins...` с общим 2D Fit (`NAF/Spec/SpinMatcher.{h,cpp}`, `CARA/Dlg.{h,cpp}`, `CARA/FourDScope*.cpp`):** когда измерения орто-плоскости `FourDScope` связаны химической связью по процедуре эксперимента (например, 1-связевой HSQC-перенос `HC`–`C` в `4D NC-NOESY` / `4D CC-NOESY` или `HN`–`N` в `4D NN-NOESY`), `Propose Spins...` предлагает единую таблицу только ковалентно связанных пар спинов одной спиновой системы, ранжированных по общему 2D Fit по обоим химсдвигам (`1 - sqrt(0.5 * ((d1/tol1)^2 + (d2/tol2)^2))`), с выбором двойным кликом или `Enter` (также исправлена выборка 4-го измерения в `Dlg::selectSpinQuadruple`).
- **Автозапрос `Show Spin Links`, подсветка существующих линков и фильтр `Only free` (`CARA/Dlg.{h,cpp}`, `CARA/ProposeSpinDlg.{h,cpp}`, `NAF/Gui/ListView.{h,cpp}`, `CARA/*Scope*.cpp`):** при вызове команд `Propose Spins` с выключенным отображением спин-линков выводится запрос на включение `Show Spin Links` (`Yes (Recommended)` / `No`), а во всех диалогах выбора спин-линков (2D/3D/4D скопы) уже существующие линки подсвечиваются бледно-розовым фоном с тёмным кружком-меткой и статусом `Already linked`, блокируются от повторного выбора и могут скрываться чекбоксом `Only free`.
- **Геометрия окон и свободное перемещение всплывающих диалогов (`NAF/Root/Application.{h,cpp}`, `NAF/SpecView3/GenericScope.cpp`, `NAF/Lexi/MainWindow.cpp`, `CARA/*.cpp`):** основное окно CARA Explorer и все окна скопов при выходе из полноэкранного/максимизированного режима принимают удобный размер чуть меньше рабочей области экрана с небольшим отступом со всех сторон (вместо схлопывания в крошечное окно), а всплывающие модальные диалоги отвязываются от жёсткой привязки к центру родительского окна в GNOME/Mutter (Wayland и X11) и свободно перемещаются мышью по экрану.

### 6. Быстрый ввод-вывод 2D/3D/4D спектров и статистическая оценка шума
- **64-битный `mmap` и блочное чтение тайлов (`NAF/Spec/FileSpectrum.{h,cpp}`, `NAF/Spec/Stream.h`, `NAF/Spec/TransposedTileSpec.cpp`):** порог 64-битного `mmap` увеличен до 16 ГиБ (с автоматическим откатом и чтением целых тайлов через `pread` для Bruker `2rr`/`3rrr`/`4rrrr`, XEASY, NMRPipe и Sparky UCSF), добавлены постоянные дескрипторы активных спектров, разделение буфера `Overview` без повторного чтения, фильтрация ортогональных координат в `SpecProjector`, пакетное обновление `PointMdl` и кэширование контуров в `QPixmap`.
- **Хвостовая калибровка шума nD-спектров и проекции $t_1$-полос (`NAF/Spec/SpecNoise.{h,cpp}`, `NAF/SpecView*/ContourView*.{h,cpp}`, `NAF/SpecView*/SliceView*.{h,cpp}`):** автоматическая оценка базового уровня контуров по чистым фоновым блокам как для стандартных FT-спектров, так и для NUS-реконструкций с тяжёлыми хвостами (с дисковым кэшем `spec_noise_v2`), сегментированное выделение сквозных полос и плоскостей $t_1$-шума без ложных «гор» на скоплениях пиков, полупрозрачная (~74%) отрисовка контуров в шумовых полосах и пунктирные границы шума на 1D-срезах.
- **Задание порога контуров в единицах `sigma` (`in sigmas`) (`NAF/SpecView3/ContourParamDlg.{h,cpp}`, `CARA/Dlg.{h,cpp}`):** по умолчанию порог `Threshold` задаётся в кратных значениях `sigma` с мгновенным пересчётом в интенсивность спектра при снятии галочки `in sigmas` и предупреждением при уходе ниже базового шума.

### 7. Автоматические сборки, тесты CTest и релизы через GitHub Actions
- `.github/workflows/build-linux.yml` (Ubuntu 24.04 / Qt 6 / CMake + модульные тесты `ctest` для 2D/3D/4D спин-линков + дымовой тест)
- `.github/workflows/build-macos.yml` (macOS 15 `arm64` и `x86_64` / Homebrew Qt 6 / CMake + `macdeployqt` + `codesign` + DMG/ZIP)
- `.github/workflows/build-windows.yml` (Windows `x86_64` / MSYS2 UCRT64 Qt 6 / CMake + `windeployqt6` + переносимый ZIP + дымовой тест)

---

*Ниже приведён перевод оригинального README от создателей CARA (для исторической справки; ссылки на скачивание в нём ведут на старые сборки на сайте `cara.nmr.ch`).*

---

# Computer Aided Resonance Assignment (CARA)
CARA — это программное обеспечение для анализа спектров ЯМР и автоматизированного отнесения резонансов, особенно хорошо подходящее для биомакромолекул. Специализированные инструменты для отнесения основной цепи, боковых цепей и интегрирования пиков поддерживают весь процесс определения пространственной структуры.
Подробнее о CARA можно узнать на официальном сайте: http://cara.nmr.ch.

## Скачивание и установка
CARA распространяется в виде сжатого автономного исполняемого файла для всех основных платформ: http://cara.nmr.ch/doku.php/cara_downloads. Исполняемый файл собирается из исходного кода, доступного здесь; при желании вы можете собрать его самостоятельно (см. инструкцию ниже). Поскольку CARA представляет собой единый исполняемый файл, его достаточно скачать и распаковать — установка и права администратора не требуются.

## Как собрать CARA

### Требования
Для сборки CARA требуется Qt 4.x. Официальные автономные сборки выполнялись статически на базе Qt 4.4.3, но CARA также хорошо компилируется с серией Qt 4.8. Сборка под Qt 5 не поддерживается из-за отсутствия библиотеки Qt3Support, которую CARA продолжает использовать. *(Примечание: в данном форке CARA полностью портирована на Qt 6 + CMake + C++17 и 64-битные архитектуры `x86_64`/`arm64`, см. раздел выше.)*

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
