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

#ifndef NAF_PYSCRIPT_PYENGINE_H
#define NAF_PYSCRIPT_PYENGINE_H

#include <QObject>
#include <QSet>
#include <QMap>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <Root/Subject.h>
#include <functional>
#include <memory>

namespace Spec
{
class Repository;
}

namespace Py
{
class Engine : public QObject, public Root::Subject
{
    Q_OBJECT
public:
    enum MessageType {
        Print,       // stdout output
        Error,       // stderr / traceback output
        LineHit,     // debugger stopped on stepped line
        BreakHit,    // debugger stopped on breakpoint
        BreakPoints, // breakpoint added or removed
        ActiveLevel, // active call stack frame changed
        Started,     // script execution started
        Continued,   // debugger resumed after break
        Finished,    // script execution finished
        Aborted      // script execution aborted
    };

    enum DebugCommand {
        RunToNextLine,
        RunToBreakPoint,
        Abort,
        AbortSilently
    };

    struct FrameInfo {
        QByteArray source;
        QString function;
        int line = 0;
        QList<QPair<QString, QString>> locals;
    };

    typedef QSet<quint32> Breaks;
    typedef QMap<QByteArray, Breaks> BreaksPerScript;

    class DbgShell
    {
    public:
        DbgShell() = default;
        virtual ~DbgShell() = default;
        virtual void handleBreak(Engine*, const QByteArray& source, int line) = 0;
    };

    class Update : public Root::UpdateMessage
    {
    public:
        Update(Engine* m, MessageType t, const QByteArray& val1 = QByteArray(), int val2 = 0)
            : Root::UpdateMessage(m), d_type(t), d_val1(val1), d_val2(val2), d_cancel(false) {}

        MessageType getType() const { return d_type; }
        QByteArray d_val1;
        int d_val2;
        bool d_cancel;
    private:
        MessageType d_type;
    };

    explicit Engine(QObject* parent = nullptr);
    ~Engine() override;

    static Engine* inst();
    static void kill();

    // Runtime paths & virtual environment support
    void setPluginPath(const char* path);
    QByteArray getPluginPath() const { return d_pluginPath; }
    bool addVenv(const QString& venvPath);
    void addModuleSearchPath(const QString& path);

    // Repository integration (used for `import <RepoScript>` and `cara` module)
    void setRepository(Spec::Repository* rep);
    Spec::Repository* getRepository() const { return d_rep; }

    // Execution
    bool checkSyntax(const QByteArray& source, const QByteArray& name = QByteArray());
    bool executeCmd(const QByteArray& source, const QByteArray& name = QByteArray());
    bool executeFile(const QByteArray& path);
    // Feeds a single line to persistent code.InteractiveConsole; returns true if more input is needed (`... `)
    bool executeInteractive(const QByteArray& line, bool* ok = nullptr);
    void resetInteractive();

    // Lua 5.1 -> Python 3 auto-conversion via embedded cara_lua2py
    bool convertLuaToPython(const QByteArray& luaCode, QByteArray& outPyCode, QStringList& outWarnings);
    int convertRepositoryLuaScripts(Spec::Repository* rep, QStringList* outLog = nullptr);

    // Debugger API
    void setDbgShell(DbgShell* ds) { d_dbgShell = ds; }
    void setDebug(bool on);
    bool isDebug() const { return d_debugging; }
    void runToNextLine();
    void runToBreakPoint();
    void setDefaultCmd(DebugCommand c) { d_defaultDbgCmd = c; }
    DebugCommand getDefaultCmd() const { return d_defaultDbgCmd; }
    void terminate(bool silent = false);
    bool isStepping() const { return d_dbgCmd == RunToNextLine; }
    bool isWaiting() const { return d_waitForCommand; }
    bool isBreakHit() const { return d_breakHit; }
    bool isSilent() const { return d_dbgCmd == AbortSilently; }
    bool isExecuting() const { return d_running; }

    void addBreak(const QByteArray& scriptName, quint32 line);
    void removeBreak(const QByteArray& scriptName, quint32 line);
    void removeAllBreaks(const QByteArray& scriptName = QByteArray());
    const Breaks& getBreaks(const QByteArray& scriptName) const;

    int getActiveLevel() const { return d_activeLevel; }
    void setActiveLevel(int level, const QByteArray& script = QByteArray(), int line = -1);
    const QList<FrameInfo>& getFrames() const { return d_frames; }

    // Housekeeping & status
    void collect();
    const QByteArray& getLastError() const { return d_lastError; }
    QByteArray getVersion() const;

    void print(const char* text);
    void error(const char* text);

    // Internal hook called by Python trace callback (returns false to abort)
    bool onTraceLine(const QByteArray& filename, int line, const QList<FrameInfo>& frames);
    // Internal hook called by CaraRepositoryFinder
    bool findRepoScript(const QByteArray& name, QByteArray& outSource, QByteArray& outOrigin);

signals:
    void onNotify(int messageType, QByteArray val1 = QByteArray(), int val2 = 0);

protected:
    void notify(MessageType messageType, const QByteArray& val1 = QByteArray(), int val2 = 0);

private:
    struct Impl;
    std::unique_ptr<Impl> d_impl;

    Spec::Repository* d_rep = nullptr;
    QByteArray d_pluginPath;
    QByteArray d_lastError;
    BreaksPerScript d_breaks;
    QList<FrameInfo> d_frames;
    int d_activeLevel = 0;

    DbgShell* d_dbgShell = nullptr;
    DebugCommand d_dbgCmd = RunToBreakPoint;
    DebugCommand d_defaultDbgCmd = RunToBreakPoint;
    bool d_debugging = false;
    bool d_running = false;
    bool d_waitForCommand = false;
    bool d_breakHit = false;
    bool d_abortRequested = false;

    void bootstrapPython();
    void registerInternalModule();
    void initEmbeddedModules();
};
} // namespace Py

#endif // NAF_PYSCRIPT_PYENGINE_H
