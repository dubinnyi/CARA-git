/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>).
 */

#ifndef CARA_SCRIPTEDITOR3_H
#define CARA_SCRIPTEDITOR3_H

#include <PyScript/PyCodeEditor.h>
#include <PyScript/PyEngine.h>
#include <Spec/Repository.h>

class ScriptEditor3 : public Py::CodeEditor, public Root::Messenger
{
    Q_OBJECT
public:
    ScriptEditor3(QWidget* parent, Py::Engine* eng);
    void installDefaultPopup();
    void updateBreakpoints();

signals:
    void sigCompiled(QByteArray name);

protected:
    ~ScriptEditor3() override;
    void numberAreaDoubleClicked(int line) override;

protected slots:
    void updateCursor();

public slots:
    void handleShowLinenumbers();
    void handleRemoveAllBreaks();
    void handleBreakpoint();
    void handleAbort();
    void handleSingleStep();
    void handleContinue();
    void handleSetFont();
    void handleExecute();
    void handleCheck();
    void handleSetDebug();
    void handleBreakAtFirst();

private:
    Py::Engine* d_py = nullptr;
};

#endif // CARA_SCRIPTEDITOR3_H
