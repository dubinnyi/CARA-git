/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Interactive Python 3 REPL terminal widget for CARA.
 */

#include <PyScript/PyTerminal.h>
#include <PyScript/PyCodeEditor.h>
#include <Gui2/AutoMenu.h>

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QFontDialog>
#include <QKeyEvent>
#include <QPrinter>
#include <QSettings>
#include <QTextStream>

namespace Py
{
Terminal::Terminal(QWidget* parent, Engine* eng)
    : QTextEdit(parent), d_py(eng)
{
    setAcceptRichText(false);
    setUndoRedoEnabled(false);

    QSettings set;
    QFont f = set.value("PyTerminal/Font", QVariant::fromValue(CodeEditor::defaultFont())).value<QFont>();
    setFont(f);

    if (d_py) {
        connect(d_py, &Engine::onNotify, this, &Terminal::onNotify);
        printText(QString("CARA %1 interactive console (type 'cara', 'spec', 'dlg', 'gui', 'plot')\n")
                      .arg(QString::fromLatin1(d_py->getVersion())));
    }
    insertPrompt();

    auto* pop = new Gui2::AutoMenu(this, true);
    pop->addCommand("Copy", this, SLOT(handleCopy()), tr("CTRL+C"), true);
    pop->addCommand("Paste", this, SLOT(handlePaste()), tr("CTRL+V"), true);
    pop->addCommand("Select All", this, SLOT(handleSelectAll()), tr("CTRL+A"), true);
    pop->addSeparator();
    pop->addCommand("Clear", this, SLOT(handleClear()));
    pop->addCommand("Save As...", this, SLOT(handleSaveAs()));
    pop->addCommand("Export PDF...", this, SLOT(handleExportPdf()));
    pop->addSeparator();
    pop->addCommand("Set Font...", this, SLOT(handleSetFont()));
}

void Terminal::insertPrompt()
{
    moveCursor(QTextCursor::End);
    QTextCharFormat fmt;
    fmt.setForeground(QColor(0, 90, 160));
    fmt.setFontWeight(QFont::Bold);
    QTextCursor cur = textCursor();
    cur.insertText(d_continuation ? QStringLiteral("... ") : QStringLiteral(">>> "), fmt);
    fmt.setForeground(Qt::black);
    fmt.setFontWeight(QFont::Normal);
    cur.setCharFormat(fmt);
    setTextCursor(cur);
    d_promptPos = cur.position();
    ensureCursorVisible();
}

QString Terminal::currentInput() const
{
    QTextCursor cur = textCursor();
    cur.setPosition(d_promptPos);
    cur.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    return cur.selectedText().replace(QChar(0x2029), '\n');
}

void Terminal::replaceCurrentInput(const QString& text)
{
    QTextCursor cur = textCursor();
    cur.setPosition(d_promptPos);
    cur.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    cur.insertText(text);
    setTextCursor(cur);
}

void Terminal::printText(const QString& text, bool isError)
{
    moveCursor(QTextCursor::End);
    QTextCharFormat fmt;
    fmt.setForeground(isError ? QColor(180, 0, 0) : Qt::black);
    fmt.setFontWeight(QFont::Normal);
    QTextCursor cur = textCursor();
    cur.insertText(text, fmt);
    setTextCursor(cur);
    d_promptPos = cur.position();
    ensureCursorVisible();
}

void Terminal::clearTerminal()
{
    clear();
    d_continuation = false;
    if (d_py)
        d_py->resetInteractive();
    insertPrompt();
}

void Terminal::onNotify(int messageType, QByteArray val1, int)
{
    if (messageType == Engine::Print) {
        printText(QString::fromUtf8(val1), false);
    } else if (messageType == Engine::Error) {
        QString s = QString::fromUtf8(val1);
        if (!s.endsWith('\n'))
            s += '\n';
        printText(s, true);
    }
}

void Terminal::keyPressEvent(QKeyEvent* e)
{
    // Allow copy anywhere
    if (e->matches(QKeySequence::Copy)) {
        copy();
        return;
    }

    // Protect text before prompt
    if (textCursor().position() < d_promptPos) {
        moveCursor(QTextCursor::End);
    }

    if (e->key() == Qt::Key_Backspace) {
        if (textCursor().position() <= d_promptPos && !textCursor().hasSelection())
            return;
        if (textCursor().selectionStart() < d_promptPos)
            return;
    } else if (e->key() == Qt::Key_Home) {
        QTextCursor cur = textCursor();
        cur.setPosition(d_promptPos);
        setTextCursor(cur);
        return;
    } else if (e->key() == Qt::Key_Up) {
        if (!d_history.isEmpty() && d_historyIdx > 0) {
            --d_historyIdx;
            replaceCurrentInput(d_history[d_historyIdx]);
        }
        return;
    } else if (e->key() == Qt::Key_Down) {
        if (!d_history.isEmpty() && d_historyIdx < d_history.size()) {
            ++d_historyIdx;
            replaceCurrentInput(d_historyIdx < d_history.size() ? d_history[d_historyIdx] : QString());
        }
        return;
    } else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        QString line = currentInput();
        moveCursor(QTextCursor::End);
        insertPlainText(QStringLiteral("\n"));
        d_promptPos = textCursor().position();
        if (!line.trimmed().isEmpty()) {
            d_history.append(line);
            d_historyIdx = d_history.size();
        }
        if (d_py) {
            bool ok = true;
            d_continuation = d_py->executeInteractive(line.toUtf8(), &ok);
            if (!ok) {
                d_continuation = false;
                d_py->resetInteractive();
            }
        }
        insertPrompt();
        return;
    }

    QTextEdit::keyPressEvent(e);
}

void Terminal::handleCopy() { ENABLED_IF(textCursor().hasSelection()); copy(); }
void Terminal::handleSelectAll() { ENABLED_IF(true); selectAll(); }
void Terminal::handleClear() { ENABLED_IF(true); clearTerminal(); }

void Terminal::handlePaste()
{
    const QString txt = QApplication::clipboard()->text();
    ENABLED_IF(!txt.isEmpty());
    const QStringList lines = txt.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        moveCursor(QTextCursor::End);
        insertPlainText(lines[i]);
        if (i + 1 < lines.size()) {
            QKeyEvent ke(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            keyPressEvent(&ke);
        }
    }
}

void Terminal::handleSaveAs()
{
    ENABLED_IF(true);
    QString fn = QFileDialog::getSaveFileName(this, tr("Save Terminal Log"), QString(), tr("Text Files (*.txt)"));
    if (fn.isEmpty())
        return;
    QFile f(fn);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&f);
        out << toPlainText();
    }
}

void Terminal::handleExportPdf()
{
    ENABLED_IF(true);
    QString fn = QFileDialog::getSaveFileName(this, tr("Export PDF"), QString(), tr("PDF Files (*.pdf)"));
    if (fn.isEmpty())
        return;
    if (!fn.endsWith(".pdf", Qt::CaseInsensitive))
        fn += ".pdf";
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(fn);
    print(&printer);
}

void Terminal::handleSetFont()
{
    ENABLED_IF(true);
    bool ok = false;
    QFont res = QFontDialog::getFont(&ok, font(), this);
    if (ok) {
        QSettings set;
        set.setValue("PyTerminal/Font", QVariant::fromValue(res));
        setFont(res);
    }
}

} // namespace Py
