/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Interactive Python 3 REPL terminal widget for CARA.
 */

#ifndef NAF_PYSCRIPT_PYTERMINAL_H
#define NAF_PYSCRIPT_PYTERMINAL_H

#include <QTextEdit>
#include <QTextCursor>
#include <QStringList>
#include <PyScript/PyEngine.h>

namespace Py
{
class Terminal : public QTextEdit
{
    Q_OBJECT
public:
    explicit Terminal(QWidget* parent, Engine* eng = nullptr);
    ~Terminal() override = default;

    void printText(const QString& text, bool isError = false);
    void clearTerminal();

protected:
    void keyPressEvent(QKeyEvent* e) override;

protected slots:
    void onNotify(int messageType, QByteArray val1 = QByteArray(), int val2 = 0);
    void handlePaste();
    void handleCopy();
    void handleSelectAll();
    void handleClear();
    void handleSaveAs();
    void handleExportPdf();
    void handleSetFont();

private:
    void insertPrompt();
    void replaceCurrentInput(const QString& text);
    QString currentInput() const;

    Engine* d_py = nullptr;
    int d_promptPos = 0;
    bool d_continuation = false;
    QStringList d_history;
    int d_historyIdx = 0;
};
} // namespace Py

#endif // NAF_PYSCRIPT_PYTERMINAL_H
