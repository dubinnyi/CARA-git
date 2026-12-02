/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>).
 */

#include "AidaApplication.h"

#include <PyScript/PyEngine.h>
#include <PySpec/PySpec.h>
#include <Spec/Serializer.h>
#include <Root/MessageLog.h>

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>

#include <cstdio>
#include <string>

using namespace Spec;

const char* AidaApplication::s_release = "1.9.1.6-py3";
const char* AidaApplication::s_relDate = "2026-04-01";
const char* AidaApplication::s_copyRightYear = "2026";
const char* AidaApplication::s_appName = "CARA";
const char* AidaApplication::s_help =
"cara [options] [files]\n"
"Options:\n"
"-req, -r <script>......execute the script which is part of the repository\n"
"-py, -p <statement>....execute given Python statement\n"
"-lua, -a <statement>...execute legacy Lua statement (auto-converted to Python)\n"
"-venv <path>...........add a Python virtual environment's site-packages to sys.path\n"
"-plugindir, -pd <dir>..add a plugin directory to sys.path\n"
"-log, -g <file path>...write output to logfile (useful on Windows)\n"
"-batch, -b.............start CARA without GUI, execute scripts and quit\n"
"-cons, -c..............like -batch, but remain in interactive Python console mode\n"
"-silent, -s............GUI mode without CARA explorer, quit with sys.exit()\n"
"-help, -h..............display this message\n"
"Files:\n"
"*.cara.................the repository file to be opened\n"
"*.py, *.lua............one or more script files to be executed (.lua auto-converted)\n"
"Order of execution: -req, *.py/*.lua, -py/-lua\n"
"Files only in GUI mode:\n"
"*.param, *.nmr.........open one or more spectra in MonoScopes\n";

static FILE* s_log = nullptr;

static void print_info(const char* msg)
{
    std::fprintf(stdout, "%s", msg);
    std::fflush(stdout);
    if (s_log) {
        std::fprintf(s_log, "%s", msg);
        std::fflush(s_log);
    }
}

static void print_error(const char* msg)
{
    std::fprintf(stderr, "%s\n", msg);
    std::fflush(stderr);
    if (s_log) {
        std::fprintf(s_log, "%s\n", msg);
        std::fflush(s_log);
    }
}

#ifndef _DEBUG
static void myMessageOutput(QtMsgType, const QMessageLogContext&, const QString&)
{
}
#endif

extern bool g_useXeasyN;
const char* s_ext_delta = "#ext-delta#";

AidaApplication::AidaApplication()
    : d_batch(false), d_console(false), d_silent(false)
{
#ifndef _DEBUG
    qInstallMessageHandler(myMessageOutput);
#endif

    // Initialize embedded Python 3 engine
    Py::Engine* eng = Py::Engine::inst();
    const QString appPath = QApplication::applicationDirPath();
    eng->setPluginPath(QString("%1/plugins").arg(appPath).toLocal8Bit().constData());

    // Register repository save callback so cara.save() uses AidaApplication::save()
    Py::setRepositorySaveCallback([](Spec::Repository* rep, const QByteArray& path) {
        AidaApplication::save(rep, path.constData());
    });

    QString arg;
    QString rep;
    QByteArray log_name;
    bool show_help = false;
    QStringList args = arguments();
    for (int i = 1; i < args.size(); ++i) {
        arg = args[i];
        if (!arg.startsWith('-')) {
            QFileInfo info(arg);
            const QString suf = info.suffix().toUpper();
            if (suf == "CARA") {
                arg = info.absoluteFilePath();
                print_error(QString("Opening %1").arg(arg).toUtf8().constData());
                setCurrentDir(info.absolutePath());
                rep = arg;
            } else if (suf == "PY" || suf == "LUA") {
                setCurrentDir(info.absolutePath());
                d_scripts.push_back(QFile::encodeName(arg));
            }
        } else {
            QString opt = arg.mid(1).toUpper();
            if (opt == "BATCH" || opt == "B") {
                d_batch = true;
            } else if (opt == "CONS" || opt == "C" || opt == "CONSOLE") {
                d_console = true;
            } else if (opt == "SILENT" || opt == "S") {
                d_silent = true;
            } else if (opt == "HELP" || opt == "H" || opt == "-HELP") {
                show_help = true;
                break;
            } else if (opt == "-L" || opt == "-LOAD" || opt == "-INI" || opt == "-INITIAL" ||
                       opt == "-D" || opt == "-DEFAULT" || opt == "-T" || opt == "-TEXT") {
                // XEASY absorbed options
            } else if (opt == "PY" || opt == "P") {
                if (i + 1 >= args.size())
                    Root::MessageLog::inst()->error("Command Line", "Missing Python statement after -py/-p");
                else
                    d_commands.push_back(args[++i].toUtf8());
            } else if (opt == "LUA" || opt == "A") {
                if (i + 1 >= args.size()) {
                    Root::MessageLog::inst()->error("Command Line", "Missing Lua statement after -lua/-a");
                } else {
                    QByteArray luaStmt = args[++i].toUtf8();
                    QByteArray pyStmt;
                    QStringList warns;
                    if (eng->convertLuaToPython(luaStmt, pyStmt, warns))
                        d_commands.push_back(pyStmt);
                    else
                        Root::MessageLog::inst()->error("Command Line", ("Failed to convert Lua statement: " + warns.join("; ")).toUtf8().constData());
                }
            } else if (opt == "VENV") {
                if (i + 1 >= args.size()) {
                    Root::MessageLog::inst()->error("Command Line", "Missing path after -venv");
                } else {
                    QString vp = args[++i];
                    if (!eng->addVenv(vp))
                        Root::MessageLog::inst()->warning("Command Line", ("No site-packages found in venv: " + vp).toUtf8().constData());
                }
            } else if (opt == "LOG" || opt == "G") {
                if (i + 1 >= args.size())
                    Root::MessageLog::inst()->error("Command Line", "Invalid logfile name");
                else
                    log_name = QFile::encodeName(args[++i]);
            } else if (opt == "REQ" || opt == "R") {
                if (i + 1 >= args.size())
                    Root::MessageLog::inst()->error("Command Line", "Invalid script name");
                else
                    d_requires.push_back(args[++i].toLatin1());
            } else if (opt == "PLUGINDIR" || opt == "PD") {
                if (i + 1 < args.size()) {
                    QDir path(args[++i]);
                    if (path.isRelative())
                        path = QApplication::applicationDirPath() + "/" + path.path();
                    eng->setPluginPath(path.absolutePath().toLocal8Bit().constData());
                }
            } else {
                QString msg = "Invalid option -" + opt.toLower();
                Root::MessageLog::inst()->error("Command Line", msg.toUtf8().constData());
                show_help = true;
                break;
            }
        }
    }

    if (show_help) {
#ifndef _WIN32
        print_error(s_help);
#else
        QMessageBox::information(nullptr, QString("%1 %2").arg(s_appName, s_release), s_help);
#endif
        d_batch = true;
        d_silent = false;
        d_requires.clear();
        d_commands.clear();
        d_scripts.clear();
    }

    if (!hasGui() && d_silent) {
        print_error("Silent mode not supported in batch or terminal mode!");
        d_silent = false;
    }

    Spec::Serializer::s_interactive = hasGui();

    if (!rep.isEmpty()) {
        try {
            Root::MessageLog::inst()->info("Repository", ("Loading " + rep).toUtf8().constData());
            d_rep = new Repository();
            d_rep->load(QFile::encodeName(rep).constData());
            reloadSpecs();
        } catch (Root::Exception& e) {
            Root::MessageLog::inst()->error("Repository", e.what());
            d_rep = nullptr;
        }
    }
    if (d_rep.isNull()) {
        d_rep = new Repository();
        d_rep->reloadEmpty();
        reloadSpecs();
    }
    d_rep->addObserver(this);

    if (isSilent() || !hasGui())
        Root::MessageLog::inst()->addObserver(this);

    eng->setRepository(d_rep);
    eng->convertRepositoryLuaScripts(d_rep);
    eng->addObserver(this);

    if (!log_name.isEmpty()) {
        if (s_log) {
            std::fclose(s_log);
            s_log = nullptr;
        }
        s_log = std::fopen(log_name.constData(), "w");
        if (!s_log)
            Root::MessageLog::inst()->error("Command Line", "Cannot open logfile for writing");
    }
}

void AidaApplication::reloadSpecs()
{
    Root::Any v(true);
    if (d_rep->getFieldInfo(s_ext_delta) != Root::Object::UnknownField)
        d_rep->getDynValue(s_ext_delta, v);
    const bool old = g_useXeasyN;
    g_useXeasyN = v.getBoolean();
    if (g_useXeasyN != old)
        d_rep->reloadSpecs();
}

AidaApplication::~AidaApplication()
{
    if (d_rep)
        d_rep->removeObserver(this);
    d_rep = nullptr;
    if (Py::Engine* eng = Py::Engine::inst()) {
        eng->setRepository(nullptr);
        eng->removeObserver(this);
    }
    Root::MessageLog::inst()->removeObserver(this);
    if (s_log) {
        std::fclose(s_log);
        s_log = nullptr;
    }
}

void AidaApplication::handle(Root::Message& m)
{
    BEGIN_HANDLER();
    MESSAGE(Repository::Changed, e, m)
    {
        Q_UNUSED(e)
        traverseChildren(m, true);
        m.consume();
    }
    MESSAGE(Root::MessageLog::Update, e, m)
    {
        if (e->getType() == Root::MessageLog::Update::Add &&
            e->getNr() >= 0 && e->getNr() < Root::MessageLog::inst()->getCount()) {
            const Root::MessageLog::Entry& t = Root::MessageLog::inst()->getEntry(e->getNr());
            QString str = QString("%1 from %2: %3")
                              .arg(Root::MessageLog::s_pretty[t.d_kind])
                              .arg(t.d_src.data())
                              .arg(t.d_msg.data());
            print_error(str.toUtf8().constData());
        }
        m.consume();
    }
    MESSAGE(Py::Engine::Update, a, m)
    {
        if (isSilent() || !hasGui()) {
            switch (a->getType()) {
            case Py::Engine::Print:
                print_info(a->d_val1.constData());
                break;
            case Py::Engine::Error:
                print_error(a->d_val1.constData());
                break;
            default:
                break;
            }
            m.consume();
        }
    }
    HANDLE_ELSE()
        AppAgent::handle(m);
    END_HANDLER();
}

void AidaApplication::openRepository(const char* path)
{
    Root::Ref<Repository> r = new Repository();
    r->load(path);
    d_rep->removeObserver(this);
    sendClosing();
    d_rep = r;
    d_rep->addObserver(this);
    Py::Engine::inst()->setRepository(d_rep);
    Py::Engine::inst()->convertRepositoryLuaScripts(d_rep);
    sendReady();
}

void AidaApplication::newRepository()
{
    d_rep->removeObserver(this);
    sendClosing();
    d_rep = new Repository();
    d_rep->reloadEmpty();
    d_rep->addObserver(this);
    Py::Engine::inst()->setRepository(d_rep);
    sendReady();
}

void AidaApplication::newFromTemplate(const char* path)
{
    Root::Ref<Repository> temp = new Repository();
    temp->load(path, true);
    Root::Ref<Repository> r = new Repository();
    r->copyFrom(*temp);
    d_rep->removeObserver(this);
    sendClosing();
    d_rep = r;
    d_rep->addObserver(this);
    Py::Engine::inst()->setRepository(d_rep);
    Py::Engine::inst()->convertRepositoryLuaScripts(d_rep);
    sendReady();
}

void AidaApplication::sendReady()
{
    Repository::Changed m(d_rep, Repository::Ready);
    traverseChildren(m, true);
}

void AidaApplication::sendClosing()
{
    Repository::Changed m(d_rep, Repository::Closing);
    traverseChildren(m, true);
    if (Py::Engine* eng = Py::Engine::inst()) {
        eng->setRepository(nullptr);
        eng->collect();
    }
    d_rep = nullptr;
}

bool AidaApplication::runScripts()
{
    Py::Engine* eng = Py::Engine::inst();
    for (size_t k = 0; k < d_requires.size(); ++k) {
        auto it = d_rep->getScripts().find(d_requires[k].data());
        if (it == d_rep->getScripts().end()) {
            QString msg = "Cannot find script " + QString::fromLatin1(d_requires[k].data());
            Root::MessageLog::inst()->error("Command Line", msg.toUtf8().constData());
            return false;
        }
        Script* s = it->second;
        if (!eng->executeCmd(QByteArray(s->getCode()), ":" + s->getName()))
            return false;
    }
    for (size_t i = 0; i < d_scripts.size(); ++i) {
        print_error(QString("Running script %1").arg(QString::fromLocal8Bit(d_scripts[i].data())).toUtf8().constData());
        if (!eng->executeFile(QByteArray(d_scripts[i].data())))
            return false;
    }
    for (size_t j = 0; j < d_commands.size(); ++j) {
        if (!eng->executeCmd(QByteArray(d_commands[j].data()), "#Command Line"))
            return false;
    }

    d_scripts.clear();
    d_commands.clear();
    d_requires.clear();
    return true;
}

void AidaApplication::saveRepository(const char* path)
{
    d_rep->setFieldValue(s_ext_delta, g_useXeasyN);
    save(d_rep, path);
}

void AidaApplication::save(Repository* rep, const char* path)
{
    assert(rep);
    QString str = QString("%1 %2").arg(s_appName, s_release);
    rep->saveToFile(path, str.toLatin1().constData());
}

static void runInteractiveStdinConsole()
{
    Py::Engine* eng = Py::Engine::inst();
    bool continuation = false;
    char buffer[4096];
    for (;;) {
        std::fprintf(stdout, "%s", continuation ? "... " : ">>> ");
        std::fflush(stdout);
        if (!std::fgets(buffer, sizeof(buffer), stdin))
            break;
        QByteArray line(buffer);
        while (line.endsWith('\n') || line.endsWith('\r'))
            line.chop(1);
        bool ok = true;
        continuation = eng->executeInteractive(line, &ok);
        if (!ok) {
            continuation = false;
            eng->resetInteractive();
        }
    }
}

int AidaApplication::runTerminal()
{
    print_error(QString("%1 Console %2").arg(s_appName, s_release).toUtf8().constData());
    print_error(QString("Copyright (c) 2000-%1 by Rochus Keller and CARA contributors").arg(s_copyRightYear).toUtf8().constData());
    print_error(Py::Engine::inst()->getVersion().constData());

    for (int i = 0; i < Root::MessageLog::inst()->getCount(); ++i) {
        const Root::MessageLog::Entry& t = Root::MessageLog::inst()->getEntry(i);
        QString str = QString("%1 from %2: %3")
                          .arg(Root::MessageLog::s_pretty[t.d_kind])
                          .arg(t.d_src.data())
                          .arg(t.d_msg.data());
        print_error(str.toUtf8().constData());
    }
    Root::MessageLog::inst()->clearLog();

    if (!runScripts())
        return -1;

    if (d_console) {
#ifndef _WIN32
        runInteractiveStdinConsole();
#else
        QMessageBox::information(nullptr, QString("%1 Console %2").arg(s_appName, s_release),
                                 tr("CARA doesn't support interactive console mode on Windows; use -batch or -silent mode instead."));
#endif
    }
    return 0;
}

int AidaApplication::run()
{
    if (!runScripts() && isSilent())
        return -1;
    return AppAgent::run();
}

void AidaApplication::flushRepository()
{
    d_rep->removeObserver(this);
    sendClosing();
    d_rep = new Repository();
}
