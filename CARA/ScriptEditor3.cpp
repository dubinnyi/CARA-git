/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>).
 */

#include "ScriptEditor3.h"

#include <Gui2/AutoMenu.h>
#include <Root/Application.h>

#include <QFontDialog>
#include <QMessageBox>
#include <QSettings>

using namespace Spec;

ScriptEditor3::ScriptEditor3(QWidget* parent, Py::Engine* e)
    : Py::CodeEditor(parent), d_py(e)
{
    assert(e);

    QSettings set;
    const bool showLineNumbers = set.value("ScriptEditor3/ShowLineNumbers", true).toBool();
    setShowNumbers(showLineNumbers);
    updateBreakpoints();
    setFont(set.value("ScriptEditor3/Font", QVariant::fromValue(font())).value<QFont>());
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &ScriptEditor3::updateCursor);
}

ScriptEditor3::~ScriptEditor3() = default;

void ScriptEditor3::numberAreaDoubleClicked(int line)
{
    const QByteArray n = getName().toUtf8();
    if (d_py->getBreaks(n).contains(static_cast<quint32>(line + 1))) {
        d_py->removeBreak(n, static_cast<quint32>(line + 1));
        removeBreakPoint(line);
    } else {
        d_py->addBreak(n, static_cast<quint32>(line + 1));
        addBreakPoint(line);
    }
}

void ScriptEditor3::installDefaultPopup()
{
    auto* pop = new Gui2::AutoMenu(this, true);
    pop->addCommand("Check Syntax", this, SLOT(handleCheck()));
    pop->addCommand("&Execute", this, SLOT(handleExecute()), tr("CTRL+E"), true);
    pop->addCommand("Continue", this, SLOT(handleContinue()), tr("F5"), true);
    pop->addCommand("Step", this, SLOT(handleSingleStep()), tr("F11"), true);
    pop->addCommand("Terminate", this, SLOT(handleAbort()));
    pop->addCommand("Debugging", this, SLOT(handleSetDebug()));
    pop->addCommand("Break at first line", this, SLOT(handleBreakAtFirst()));
    pop->addCommand("Toggle Breakpoint", this, SLOT(handleBreakpoint()), tr("F9"), true);
    pop->addSeparator();
    pop->addCommand("Undo", this, SLOT(handleEditUndo()), tr("CTRL+Z"), true);
    pop->addCommand("Redo", this, SLOT(handleEditRedo()), tr("CTRL+Y"), true);
    pop->addSeparator();
    pop->addCommand("Cut", this, SLOT(handleEditCut()), tr("CTRL+X"), true);
    pop->addCommand("Copy", this, SLOT(handleEditCopy()), tr("CTRL+C"), true);
    pop->addCommand("Paste", this, SLOT(handleEditPaste()), tr("CTRL+V"), true);
    pop->addCommand("Select all", this, SLOT(handleEditSelectAll()), tr("CTRL+A"), true);
    pop->addSeparator();
    pop->addCommand("Find...", this, SLOT(handleFind()), tr("CTRL+F"), true);
    pop->addCommand("Find again", this, SLOT(handleFindAgain()), tr("F3"), true);
    pop->addCommand("Replace...", this, SLOT(handleReplace()), tr("CTRL+R"), true);
    pop->addCommand("&Goto...", this, SLOT(handleGoto()), tr("CTRL+G"), true);
    pop->addCommand("Show &Linenumbers", this, SLOT(handleShowLinenumbers()));
    pop->addSeparator();
    pop->addCommand("Indent", this, SLOT(handleIndent()));
    pop->addCommand("Unindent", this, SLOT(handleUnindent()));
    pop->addSeparator();
    pop->addCommand("Print...", this, SLOT(handlePrint()));
    pop->addCommand("Export PDF...", this, SLOT(handleExportPdf()));
    pop->addSeparator();
    pop->addCommand("Set &Font...", this, SLOT(handleSetFont()));
}

void ScriptEditor3::updateBreakpoints()
{
    clearBreakPoints();
    const Py::Engine::Breaks& b = d_py->getBreaks(getName().toUtf8());
    for (quint32 l : b)
        addBreakPoint(static_cast<int>(l) - 1);
}

void ScriptEditor3::updateCursor()
{
    int line = 0, col = 0;
    getCursorPosition(&line, &col);
    Root::ReportStatus msg(QString("Line: %1  Column: %2  (Python 3)").arg(line + 1).arg(col + 1).toUtf8());
    msg.sendToQt();
}

void ScriptEditor3::handleCheck()
{
    ENABLED_IF(true);
    if (d_py->checkSyntax(text().toUtf8(), getName().toUtf8())) {
        QMessageBox::information(this, tr("Checking Syntax"), tr("No syntax errors found!"));
    } else {
        QMessageBox::critical(this, tr("Checking Syntax"), QString::fromUtf8(d_py->getLastError()));
    }
}

void ScriptEditor3::handleExecute()
{
    ENABLED_IF(!d_py->isExecuting());
    QByteArray name = getName().isEmpty() ? QByteArray("#Editor") : getName().toUtf8();
    if (d_py->executeCmd(text().toUtf8(), name))
        emit sigCompiled(name);
}

void ScriptEditor3::handleSetFont()
{
    ENABLED_IF(true);
    bool ok = false;
    QFont res = QFontDialog::getFont(&ok, font(), this);
    if (!ok)
        return;
    QSettings set;
    set.setValue("ScriptEditor3/Font", QVariant::fromValue(res));
    set.sync();
    setFont(res);
}

void ScriptEditor3::handleContinue()
{
    ENABLED_IF(d_py->isDebug() && d_py->isExecuting());
    d_py->runToBreakPoint();
}

void ScriptEditor3::handleSingleStep()
{
    ENABLED_IF(d_py->isDebug() && d_py->isExecuting());
    d_py->runToNextLine();
}

void ScriptEditor3::handleAbort()
{
    ENABLED_IF(d_py->isExecuting() && d_py->isDebug());
    d_py->terminate();
}

void ScriptEditor3::handleBreakpoint()
{
    ENABLED_IF(!getName().isEmpty());
    int line = -1;
    getCursorPosition(&line);
    if (line >= 0)
        numberAreaDoubleClicked(line);
}

void ScriptEditor3::handleRemoveAllBreaks()
{
    const QSet<int> bps = getBreakPoints();
    ENABLED_IF(!bps.isEmpty());
    for (int l : bps) {
        d_py->removeBreak(getName().toUtf8(), static_cast<quint32>(l + 1));
        removeBreakPoint(l);
    }
}

void ScriptEditor3::handleSetDebug()
{
    CHECKED_IF(!d_py->isExecuting(), d_py->isDebug());
    d_py->setDebug(!d_py->isDebug());
}

void ScriptEditor3::handleBreakAtFirst()
{
    CHECKED_IF(true, d_py->getDefaultCmd() == Py::Engine::RunToNextLine);
    if (d_py->getDefaultCmd() == Py::Engine::RunToNextLine)
        d_py->setDefaultCmd(Py::Engine::RunToBreakPoint);
    else
        d_py->setDefaultCmd(Py::Engine::RunToNextLine);
}

void ScriptEditor3::handleShowLinenumbers()
{
    CHECKED_IF(true, showNumbers());
    const bool showLineNumbers = !showNumbers();
    QSettings set;
    set.setValue("ScriptEditor3/ShowLineNumbers", showLineNumbers);
    setShowNumbers(showLineNumbers);
}
