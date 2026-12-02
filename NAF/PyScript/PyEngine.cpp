/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of the CARA (Computer Aided Resonance Assignment)
 * Python 3 scripting subsystem.
 *
 * GNU General Public License Usage
 * This file may be used under the terms of the GNU General Public
 * License (GPL) versions 2.0 or 3.0 as published by the Free Software
 * Foundation.
 */

#include <PyScript/PyCompat.h>
#include <PyScript/PyEngine.h>
#include <PyScript/PyModules.h>

#include <Root/Resource.h>
#include <Root/TextFile.h>
#include <Root/MessageLog.h>
#include <Spec/Repository.h>

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

#include <cstdio>

namespace Py
{
static Engine* s_engineInst = nullptr;

static QString detectBundledPythonHome()
{
    if (!QCoreApplication::instance())
        return QString();

    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates;
#if defined(Q_OS_MAC)
    // Bundled inside CARA.app/Contents/Frameworks/Python.framework/Versions/Current (or 3.12/3.13)
    candidates << (appDir + "/../Frameworks/Python.framework/Versions/Current");
    candidates << (appDir + "/../Frameworks/Python.framework/Versions/3.12");
    candidates << (appDir + "/../Frameworks/Python.framework/Versions/3.13");
    candidates << (appDir + "/../Resources/python");
#elif defined(Q_OS_WIN)
    candidates << (appDir + "/python");
    candidates << appDir;
#else
    candidates << (appDir + "/python");
#endif
    for (const QString& cand : candidates) {
        QDir d(cand);
        if (!d.exists())
            continue;
        // Check for a stdlib indicator inside candidate home
        bool hasStdlib = false;
        const QString verDir = QString("lib/python%1.%2").arg(PY_MAJOR_VERSION).arg(PY_MINOR_VERSION);
        const QStringList subdirs = { verDir, "lib", "Lib" };
        for (const QString& sd : subdirs) {
            if (QFileInfo::exists(d.filePath(sd + "/os.py")) ||
                QFileInfo::exists(d.filePath(sd + "/encodings/__init__.py"))) {
                hasStdlib = true;
                break;
            }
        }
        if (!hasStdlib) {
            const QStringList zips = d.entryList(QStringList() << "python3*.zip", QDir::Files);
            if (!zips.isEmpty())
                hasStdlib = true;
        }
        if (hasStdlib)
            return QDir::cleanPath(d.absolutePath());
    }
    return QString();
}

static QByteArray readResourceFile(const QString& path, bool* ok = nullptr)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (ok) *ok = false;
        return QByteArray();
    }
    if (ok) *ok = true;
    return f.readAll();
}

PYBIND11_EMBEDDED_MODULE(_cara_core, m)
{
    // Translate Root::Exception -> Python RuntimeError everywhere
    py::register_exception_translator([](std::exception_ptr p) {
        try {
            if (p)
                std::rethrow_exception(p);
        } catch (const Root::Exception& e) {
            PyErr_SetString(PyExc_RuntimeError, e.what() ? e.what() : "CARA Root::Exception");
        }
    });

    py::module_ internal = m.def_submodule("_internal", "Internal CARA engine hooks");

    internal.def("write_stdout", [](const std::string& s) {
        if (s_engineInst)
            s_engineInst->print(s.c_str());
        else
            std::fwrite(s.data(), 1, s.size(), stdout);
    });

    internal.def("write_stderr", [](const std::string& s) {
        if (s_engineInst)
            s_engineInst->error(s.c_str());
        else
            std::fwrite(s.data(), 1, s.size(), stderr);
    });

    internal.def("qrc_exists", [](const std::string& path) -> bool {
        return QFile::exists(QString::fromUtf8(path.c_str()));
    });

    internal.def("read_qrc_file", [](const std::string& path) -> py::object {
        bool ok = false;
        QByteArray data = readResourceFile(QString::fromUtf8(path.c_str()), &ok);
        if (!ok)
            return py::none();
        return py::str(std::string(data.constData(), static_cast<size_t>(data.size())));
    });

    internal.def("find_repo_script", [](const std::string& name) -> py::object {
        if (!s_engineInst)
            return py::none();
        QByteArray src, origin;
        if (!s_engineInst->findRepoScript(QByteArray(name.c_str()), src, origin))
            return py::none();
        return py::make_tuple(
            std::string(src.constData(), static_cast<size_t>(src.size())),
            std::string(origin.constData(), static_cast<size_t>(origin.size()))
        );
    });

    internal.def("on_trace_line", [](const std::string& filename, int line, const py::list& pyFrames) -> bool {
        if (!s_engineInst)
            return true;
        QList<Engine::FrameInfo> frames;
        frames.reserve(static_cast<int>(pyFrames.size()));
        for (py::handle item : pyFrames) {
            py::tuple t = py::reinterpret_borrow<py::tuple>(item);
            Engine::FrameInfo fi;
            fi.source = QByteArray(t[0].cast<std::string>().c_str());
            fi.function = QString::fromUtf8(t[1].cast<std::string>().c_str());
            fi.line = t[2].cast<int>();
            py::list locs = t[3].cast<py::list>();
            for (py::handle lh : locs) {
                py::tuple lt = py::reinterpret_borrow<py::tuple>(lh);
                fi.locals.append(qMakePair(
                    QString::fromUtf8(lt[0].cast<std::string>().c_str()),
                    QString::fromUtf8(lt[1].cast<std::string>().c_str())
                ));
            }
            frames.append(fi);
        }
        return s_engineInst->onTraceLine(QByteArray(filename.c_str()), line, frames);
    });

    py::module_ specMod = m.def_submodule("spec", "CARA NMR domain API");
    py::module_ starMod = m.def_submodule("star", "CARA NMR-STAR / BMRB parser");
    py::module_ dlgMod  = m.def_submodule("dlg",  "CARA standard and declarative dialogs");
    py::module_ guiMod  = m.def_submodule("gui",  "CARA Qt 6 scripting widgets");
    py::module_ plotMod = m.def_submodule("plot", "CARA native C++ spectrum plotting and SVG export");

    initSpecModule(specMod);
    initStarModule(starMod);
    initDlgModule(dlgMod);
    initGuiModule(guiMod);
    initPlotModule(plotMod);
}

struct Engine::Impl
{
    bool ownsInterpreter = false;
    py::module_ bootstrapMod;

    Impl()
    {
        if (!Py_IsInitialized()) {
            const QString bundledHome = detectBundledPythonHome();
            if (!bundledHome.isEmpty()) {
                PyConfig config;
                PyConfig_InitPythonConfig(&config);
                config.install_signal_handlers = 0;
                std::wstring wHome = QDir::toNativeSeparators(bundledHome).toStdWString();
                PyConfig_SetString(&config, &config.home, wHome.c_str());
                py::initialize_interpreter(&config, 0, nullptr, false);
                PyConfig_Clear(&config);
            } else {
                py::initialize_interpreter(false, 0, nullptr, false);
            }
            ownsInterpreter = true;
        }
    }

    ~Impl()
    {
        try {
            bootstrapMod = py::module_();
            if (ownsInterpreter && Py_IsInitialized()) {
                // Release references to CARA objects before finalizing CPython
                py::module_::import("cara").attr("repository") = py::none();
                py::module_::import("cara").attr("explorer") = py::none();
                py::module_::import("gc").attr("collect")();
                py::finalize_interpreter();
            }
        } catch (...) {
        }
    }
};

Engine::Engine(QObject* parent)
    : QObject(parent)
{
    s_engineInst = this;
    d_impl = std::make_unique<Impl>();
    bootstrapPython();
}

Engine::~Engine()
{
    d_rep = nullptr;
    d_impl.reset();
    if (s_engineInst == this)
        s_engineInst = nullptr;
}

Engine* Engine::inst()
{
    if (!s_engineInst)
        s_engineInst = new Engine();
    return s_engineInst;
}

void Engine::kill()
{
    if (s_engineInst) {
        Engine* e = s_engineInst;
        s_engineInst = nullptr;
        delete e;
    }
}

void Engine::bootstrapPython()
{
    try {
        bool ok = false;
        QByteArray code = readResourceFile(":/PyScript/python/cara_bootstrap.py", &ok);
        if (!ok || code.isEmpty()) {
            d_lastError = "Failed to load :/PyScript/python/cara_bootstrap.py from Qt resources";
            return;
        }
        py::module_ typesMod = py::module_::import("types");
        py::module_ sysMod = py::module_::import("sys");
        py::object mod = typesMod.attr("ModuleType")("_cara_bootstrap");
        py::dict modDict = mod.attr("__dict__");
        modDict["__file__"] = "<cara:bootstrap>";
        py::exec(std::string(code.constData(), static_cast<size_t>(code.size())), modDict);
        sysMod.attr("modules")["_cara_bootstrap"] = mod;
        d_impl->bootstrapMod = mod.cast<py::module_>();
    } catch (const py::error_already_set& e) {
        d_lastError = QByteArray(e.what());
        std::fprintf(stderr, "CARA Python bootstrap failed: %s\n", e.what());
    }
}

void Engine::setPluginPath(const char* path)
{
    if (!path || !*path)
        return;
    d_pluginPath = QByteArray(path);
    addModuleSearchPath(QString::fromLocal8Bit(path));
}

void Engine::addModuleSearchPath(const QString& path)
{
    if (path.isEmpty())
        return;
    try {
        py::list sysPath = py::module_::import("sys").attr("path");
        std::string s = toStdUtf8(QDir::cleanPath(path));
        for (py::handle item : sysPath) {
            if (py::str(item).cast<std::string>() == s)
                return;
        }
        sysPath.insert(0, py::str(s));
    } catch (const py::error_already_set& e) {
        d_lastError = QByteArray(e.what());
    }
}

bool Engine::addVenv(const QString& venvPath)
{
    QDir root(venvPath);
    if (!root.exists())
        return false;

    QStringList candidates;
#if defined(Q_OS_WIN)
    candidates << root.filePath("Lib/site-packages");
#else
    QDir libDir(root.filePath("lib"));
    if (libDir.exists()) {
        const QStringList pydirs = libDir.entryList(QStringList() << "python3*", QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& pd : pydirs) {
            candidates << libDir.filePath(pd + "/site-packages");
        }
    }
    QDir lib64Dir(root.filePath("lib64"));
    if (lib64Dir.exists()) {
        const QStringList pydirs = lib64Dir.entryList(QStringList() << "python3*", QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& pd : pydirs) {
            candidates << lib64Dir.filePath(pd + "/site-packages");
        }
    }
#endif
    bool added = false;
    for (const QString& sp : candidates) {
        if (QDir(sp).exists()) {
            addModuleSearchPath(sp);
            added = true;
        }
    }
    return added;
}

void Engine::setRepository(Spec::Repository* rep)
{
    d_rep = rep;
    try {
        py::module_ caraMod = py::module_::import("cara");
        if (rep) {
            caraMod.attr("repository") = py::cast(Root::Ref<Spec::Repository>(rep));
        } else {
            caraMod.attr("repository") = py::none();
        }
    } catch (const py::error_already_set& e) {
        d_lastError = QByteArray(e.what());
    }
}

bool Engine::findRepoScript(const QByteArray& name, QByteArray& outSource, QByteArray& outOrigin)
{
    if (!d_rep)
        return false;
    Spec::Script* s = d_rep->getScript(name.constData());
    if (!s)
        return false;
    outOrigin = ":" + s->getName();
    if (s->getLang() == Spec::Script::Lua) {
        QByteArray converted;
        QStringList warnings;
        if (convertLuaToPython(QByteArray(s->getCode()), converted, warnings)) {
            s->setLang(Spec::Script::Python);
            s->setCode(converted.constData());
            outSource = converted;
            return true;
        }
    }
    outSource = QByteArray(s->getCode());
    return true;
}

bool Engine::convertLuaToPython(const QByteArray& luaCode, QByteArray& outPyCode, QStringList& outWarnings)
{
    outWarnings.clear();
    try {
        py::module_ conv = py::module_::import("cara_lua2py");
        py::tuple res = conv.attr("convert_with_warnings")(
            std::string(luaCode.constData(), static_cast<size_t>(luaCode.size()))
        ).cast<py::tuple>();
        std::string pySrc = res[0].cast<std::string>();
        py::list warns = res[1].cast<py::list>();
        outPyCode = QByteArray(pySrc.data(), static_cast<int>(pySrc.size()));
        for (py::handle w : warns) {
            outWarnings.append(QString::fromUtf8(py::str(w).cast<std::string>().c_str()));
        }
        return true;
    } catch (const py::error_already_set& e) {
        d_lastError = QByteArray(e.what());
        outWarnings.append(QString::fromUtf8(e.what()));
        return false;
    }
}

int Engine::convertRepositoryLuaScripts(Spec::Repository* rep, QStringList* outLog)
{
    if (!rep)
        return 0;
    int convertedCount = 0;
    const Spec::Repository::ScriptMap& scripts = rep->getScripts();
    for (auto it = scripts.begin(); it != scripts.end(); ++it) {
        Spec::Script* s = it->second;
        if (!s || s->getLang() != Spec::Script::Lua)
            continue;
        QByteArray pyCode;
        QStringList warnings;
        if (convertLuaToPython(QByteArray(s->getCode()), pyCode, warnings)) {
            s->setLang(Spec::Script::Python);
            s->setCode(pyCode.constData());
            ++convertedCount;
            QString msg = QString("Converted Lua script '%1' to Python 3").arg(QString::fromLatin1(s->getName()));
            if (!warnings.isEmpty()) {
                msg += QString(" (%1 warning(s): %2)").arg(warnings.size()).arg(warnings.join("; "));
                Root::MessageLog::inst()->warning("Lua->Python", msg.toUtf8().constData());
            } else {
                Root::MessageLog::inst()->info("Lua->Python", msg.toUtf8().constData());
            }
            if (outLog)
                outLog->append(msg);
        } else {
            QString msg = QString("Failed to convert Lua script '%1': %2")
                .arg(QString::fromLatin1(s->getName()))
                .arg(warnings.join("; "));
            Root::MessageLog::inst()->error("Lua->Python", msg.toUtf8().constData());
            if (outLog)
                outLog->append(msg);
        }
    }
    return convertedCount;
}

bool Engine::checkSyntax(const QByteArray& source, const QByteArray& name)
{
    d_lastError.clear();
    const std::string filename = name.isEmpty() ? "<string>" : std::string(name.constData(), static_cast<size_t>(name.size()));
    const std::string srcStr(source.constData(), static_cast<size_t>(source.size()));
    try {
        py::object builtins = py::module_::import("builtins");
        builtins.attr("compile")(srcStr, filename, "exec");
        return true;
    } catch (const py::error_already_set& e) {
        d_lastError = QByteArray(e.what());
        return false;
    } catch (const std::exception& e) {
        d_lastError = QByteArray(e.what());
        return false;
    }
}

bool Engine::executeCmd(const QByteArray& source, const QByteArray& name)
{
    if (d_running) {
        d_lastError = "Python script is already executing";
        error(d_lastError.constData());
        return false;
    }

    d_lastError.clear();
    d_running = true;
    d_abortRequested = false;
    d_breakHit = false;
    d_frames.clear();
    d_activeLevel = 0;
    d_dbgCmd = d_defaultDbgCmd;

    notify(Started);

    const std::string filename = name.isEmpty() ? "<string>" : std::string(name.constData(), static_cast<size_t>(name.size()));
    const std::string srcStr(source.constData(), static_cast<size_t>(source.size()));

    bool ok = true;
    bool aborted = false;

    try {
        if (d_debugging)
            d_impl->bootstrapMod.attr("_set_tracing")(true);

        py::object builtins = py::module_::import("builtins");
        py::object codeObj = builtins.attr("compile")(srcStr, filename, "exec");
        py::dict mainGlobals = py::module_::import("__main__").attr("__dict__");
        builtins.attr("exec")(codeObj, mainGlobals, mainGlobals);
    } catch (const py::error_already_set& e) {
        py::object abortCls = d_impl->bootstrapMod.attr("_CaraAbortExecution");
        if (e.matches(abortCls)) {
            aborted = true;
            ok = false;
        } else {
            ok = false;
            d_lastError = QByteArray(e.what());
            error(d_lastError.constData());
        }
    } catch (const std::exception& e) {
        ok = false;
        d_lastError = QByteArray(e.what());
        error(d_lastError.constData());
    }

    try {
        if (d_debugging)
            d_impl->bootstrapMod.attr("_set_tracing")(false);
    } catch (...) {
    }

    d_running = false;
    d_waitForCommand = false;
    d_breakHit = false;
    d_frames.clear();

    notify(aborted ? Aborted : Finished);
    return ok;
}

bool Engine::executeFile(const QByteArray& path)
{
    QString qPath = QString::fromLocal8Bit(path);
    QByteArray content;
    if (!Root::readTextFile(qPath, content)) {
        d_lastError = ("Cannot open file for reading: " + qPath).toUtf8();
        error(d_lastError.constData());
        return false;
    }
    // Auto-convert .lua files if passed directly on CLI or imported
    if (qPath.endsWith(".lua", Qt::CaseInsensitive)) {
        QByteArray pyCode;
        QStringList warnings;
        if (convertLuaToPython(content, pyCode, warnings)) {
            content = pyCode;
            if (!warnings.isEmpty()) {
                QString wmsg = QString("Lua->Python warnings for %1: %2").arg(qPath, warnings.join("; "));
                print((wmsg + "\n").toUtf8().constData());
            }
        } else {
            error(d_lastError.constData());
            return false;
        }
    }
    QByteArray origin = "@" + path;
    return executeCmd(content, origin);
}

bool Engine::executeInteractive(const QByteArray& line, bool* ok)
{
    if (ok) *ok = true;
    d_lastError.clear();
    bool needMore = false;
    try {
        needMore = d_impl->bootstrapMod.attr("_push_interactive_line")(
            std::string(line.constData(), static_cast<size_t>(line.size()))
        ).cast<bool>();
    } catch (const py::error_already_set& e) {
        if (ok) *ok = false;
        d_lastError = QByteArray(e.what());
        error(d_lastError.constData());
    }
    return needMore;
}

void Engine::resetInteractive()
{
    try {
        d_impl->bootstrapMod.attr("_reset_console")();
    } catch (...) {
    }
}

void Engine::setDebug(bool on)
{
    d_debugging = on;
    if (!on) {
        d_waitForCommand = false;
        d_breakHit = false;
    }
}

void Engine::runToNextLine()
{
    d_dbgCmd = RunToNextLine;
    d_waitForCommand = false;
    notify(Continued);
}

void Engine::runToBreakPoint()
{
    d_dbgCmd = RunToBreakPoint;
    d_waitForCommand = false;
    notify(Continued);
}

void Engine::terminate(bool silent)
{
    d_dbgCmd = silent ? AbortSilently : Abort;
    d_abortRequested = true;
    d_waitForCommand = false;
    PyErr_SetInterrupt();
}

void Engine::addBreak(const QByteArray& scriptName, quint32 line)
{
    d_breaks[scriptName].insert(line);
    notify(BreakPoints, scriptName, static_cast<int>(line));
}

void Engine::removeBreak(const QByteArray& scriptName, quint32 line)
{
    auto it = d_breaks.find(scriptName);
    if (it != d_breaks.end()) {
        it.value().remove(line);
        if (it.value().isEmpty())
            d_breaks.erase(it);
    }
    notify(BreakPoints, scriptName, static_cast<int>(line));
}

void Engine::removeAllBreaks(const QByteArray& scriptName)
{
    if (scriptName.isEmpty())
        d_breaks.clear();
    else
        d_breaks.remove(scriptName);
    notify(BreakPoints, scriptName, 0);
}

const Engine::Breaks& Engine::getBreaks(const QByteArray& scriptName) const
{
    static const Breaks s_empty;
    auto it = d_breaks.find(scriptName);
    return (it != d_breaks.end()) ? it.value() : s_empty;
}

void Engine::setActiveLevel(int level, const QByteArray& script, int line)
{
    d_activeLevel = level;
    notify(ActiveLevel, script, line);
}

bool Engine::onTraceLine(const QByteArray& filename, int line, const QList<FrameInfo>& frames)
{
    if (d_abortRequested || d_dbgCmd == Abort || d_dbgCmd == AbortSilently)
        return false;

    const bool hitBreak = d_breaks.contains(filename) && d_breaks.value(filename).contains(static_cast<quint32>(line));
    const bool hitStep = (d_dbgCmd == RunToNextLine);

    if (!hitBreak && !hitStep)
        return true;

    d_frames = frames;
    d_activeLevel = 0;
    d_breakHit = hitBreak;
    d_waitForCommand = true;

    notify(hitBreak ? BreakHit : LineHit, filename, line);

    if (d_dbgShell) {
        d_dbgShell->handleBreak(this, filename, line);
    } else if (QCoreApplication::instance()) {
        QEventLoop loop;
        QTimer timer;
        timer.setInterval(20);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&]() {
            if (!d_waitForCommand || d_abortRequested)
                loop.quit();
        });
        timer.start();
        loop.exec();
    }

    d_waitForCommand = false;
    return !(d_abortRequested || d_dbgCmd == Abort || d_dbgCmd == AbortSilently);
}

void Engine::collect()
{
    try {
        py::module_::import("gc").attr("collect")();
    } catch (...) {
    }
    Root::Resource::flushDeferreds();
}

QByteArray Engine::getVersion() const
{
    return QByteArray("Python ") + QByteArray(Py_GetVersion()).split(' ').first();
}

void Engine::print(const char* text)
{
    if (text && *text)
        notify(Print, QByteArray(text));
}

void Engine::error(const char* text)
{
    if (text && *text)
        notify(Error, QByteArray(text));
}

void Engine::notify(MessageType messageType, const QByteArray& val1, int val2)
{
    emit onNotify(static_cast<int>(messageType), val1, val2);
    Update msg(this, messageType, val1, val2);
    notifyObservers(msg);
}

} // namespace Py
