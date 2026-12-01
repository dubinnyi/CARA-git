/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 code editor widget with line numbers, breakpoints, and syntax highlighting.
 */

#include <PyScript/PyCodeEditor.h>
#include <PyScript/PySyntaxHighlighter.h>
#include <Root/TextFile.h>
#include <Gui2/AutoMenu.h>

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFontDatabase>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QTextBlock>

namespace Py
{
class HandleArea : public QWidget
{
public:
    explicit HandleArea(CodeEditor* editor) : QWidget(editor), d_editor(editor) {}
    QSize sizeHint() const override { return QSize(d_editor->handleAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent* event) override { d_editor->paintHandleArea(event); }
    void mouseDoubleClickEvent(QMouseEvent* e) override
    {
        int line = d_editor->lineAt(e->pos());
        if (line >= 0)
            d_editor->numberAreaDoubleClicked(line);
    }

private:
    CodeEditor* d_editor;
};

QFont CodeEditor::defaultFont()
{
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (f.pointSize() <= 0)
        f.setPointSize(10);
    return f;
}

CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit(parent)
{
    setFont(defaultFont());
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);

    new SyntaxHighlighter(document());

    d_numberArea = new HandleArea(this);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);
    connect(this, &QPlainTextEdit::undoAvailable, this, [this](bool on) { d_undoAvail = on; });
    connect(this, &QPlainTextEdit::redoAvailable, this, [this](bool on) { d_redoAvail = on; });
    connect(this, &QPlainTextEdit::copyAvailable, this, [this](bool on) { d_copyAvail = on; });

    updateLineNumberAreaWidth();
    highlightCurrentLine();
}

int CodeEditor::handleAreaWidth()
{
    int digits = 1;
    int maxVal = qMax(1, blockCount());
    while (maxVal >= 10) {
        maxVal /= 10;
        ++digits;
    }
    int space = 16; // space for breakpoint dot / execution arrow
    if (d_showNumbers)
        space += fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits) + 8;
    return space;
}

void CodeEditor::updateLineNumberAreaWidth()
{
    setViewportMargins(handleAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy)
{
    if (dy)
        d_numberArea->scroll(0, dy);
    else
        d_numberArea->update(0, rect.y(), d_numberArea->width(), rect.height());
    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth();
}

void CodeEditor::resizeEvent(QResizeEvent* e)
{
    QPlainTextEdit::resizeEvent(e);
    QRect cr = contentsRect();
    d_numberArea->setGeometry(QRect(cr.left(), cr.top(), handleAreaWidth(), cr.height()));
}

int CodeEditor::lineAt(const QPoint& pt) const
{
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    while (block.isValid()) {
        if (block.isVisible() && pt.y() >= top && pt.y() <= bottom)
            return block.blockNumber();
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
    }
    return -1;
}

void CodeEditor::paintHandleArea(QPaintEvent* event)
{
    QPainter painter(d_numberArea);
    painter.fillRect(event->rect(), QColor(242, 242, 242));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int fh = fontMetrics().height();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            if (d_breakPoints.contains(blockNumber)) {
                painter.setBrush(QColor(210, 40, 40));
                painter.setPen(Qt::NoPen);
                int r = qMin(fh - 4, 10);
                painter.drawEllipse(3, top + (fh - r) / 2, r, r);
            }
            if (blockNumber == d_curPos) {
                painter.setBrush(QColor(235, 190, 0));
                painter.setPen(Qt::black);
                QPolygon poly;
                int cy = top + fh / 2;
                poly << QPoint(2, cy - 4) << QPoint(10, cy) << QPoint(2, cy + 4);
                painter.drawPolygon(poly);
            }
            if (d_showNumbers) {
                painter.setPen(Qt::darkGray);
                painter.drawText(14, top, d_numberArea->width() - 18, fh,
                                 Qt::AlignRight, QString::number(blockNumber + 1));
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void CodeEditor::highlightCurrentLine()
{
    QList<QTextEdit::ExtraSelection> extraSelections;
    if (!isReadOnly()) {
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(QColor(255, 255, 224));
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.cursor = textCursor();
        sel.cursor.clearSelection();
        extraSelections.append(sel);
    }
    if (d_curPos >= 0) {
        QTextEdit::ExtraSelection dbgSel;
        dbgSel.format.setBackground(QColor(255, 235, 150));
        dbgSel.format.setProperty(QTextFormat::FullWidthSelection, true);
        QTextBlock blk = document()->findBlockByNumber(d_curPos);
        if (blk.isValid()) {
            dbgSel.cursor = QTextCursor(blk);
            dbgSel.cursor.clearSelection();
            extraSelections.append(dbgSel);
        }
    }
    setExtraSelections(extraSelections);
}

void CodeEditor::keyPressEvent(QKeyEvent* e)
{
    if (!isReadOnly() && e->key() == Qt::Key_Tab && !(e->modifiers() & Qt::ControlModifier)) {
        if (textCursor().hasSelection()) {
            indent();
        } else {
            insertPlainText(QStringLiteral("    "));
        }
        return;
    }
    if (!isReadOnly() && e->key() == Qt::Key_Backtab) {
        unindent();
        return;
    }
    if (!isReadOnly() && (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)) {
        QTextCursor cur = textCursor();
        QString line = cur.block().text();
        QString ws;
        for (QChar ch : line) {
            if (ch == ' ' || ch == '\t')
                ws += ch;
            else
                break;
        }
        if (line.trimmed().endsWith(':'))
            ws += QStringLiteral("    ");
        QPlainTextEdit::keyPressEvent(e);
        insertPlainText(ws);
        return;
    }
    QPlainTextEdit::keyPressEvent(e);
}

void CodeEditor::getCursorPosition(int* textLine, int* index) const
{
    QTextCursor cur = textCursor();
    if (textLine) *textLine = cur.blockNumber();
    if (index) *index = cur.positionInBlock();
}

void CodeEditor::setCursorPosition(int textLine, int index)
{
    QTextBlock blk = document()->findBlockByNumber(qBound(0, textLine, qMax(0, blockCount() - 1)));
    if (!blk.isValid())
        return;
    QTextCursor cur(blk);
    cur.setPosition(blk.position() + qBound(0, index, blk.length() - 1));
    setTextCursor(cur);
    centerCursor();
}

QString CodeEditor::textLine(int i) const
{
    QTextBlock blk = document()->findBlockByNumber(i);
    return blk.isValid() ? blk.text() : QString();
}

int CodeEditor::lineCount() const
{
    return blockCount();
}

void CodeEditor::ensureLineVisible(int line)
{
    setCursorPosition(line, 0);
}

void CodeEditor::setPositionMarker(int line)
{
    d_curPos = line;
    if (line >= 0)
        ensureLineVisible(line);
    highlightCurrentLine();
    d_numberArea->update();
}

void CodeEditor::setSelection(int lineFrom, int indexFrom, int lineTo, int indexTo)
{
    QTextBlock b1 = document()->findBlockByNumber(lineFrom);
    QTextBlock b2 = document()->findBlockByNumber(lineTo);
    if (!b1.isValid() || !b2.isValid())
        return;
    QTextCursor cur(b1);
    cur.setPosition(b1.position() + indexFrom);
    cur.setPosition(b2.position() + indexTo, QTextCursor::KeepAnchor);
    setTextCursor(cur);
}

void CodeEditor::indent()
{
    QTextCursor cur = textCursor();
    int start = cur.selectionStart();
    int end = cur.selectionEnd();
    cur.beginEditBlock();
    cur.setPosition(start);
    int firstBlk = cur.blockNumber();
    cur.setPosition(end);
    int lastBlk = cur.blockNumber();
    for (int b = firstBlk; b <= lastBlk; ++b) {
        QTextBlock blk = document()->findBlockByNumber(b);
        cur.setPosition(blk.position());
        cur.insertText(QStringLiteral("    "));
    }
    cur.endEditBlock();
}

void CodeEditor::unindent()
{
    QTextCursor cur = textCursor();
    int start = cur.selectionStart();
    int end = cur.selectionEnd();
    cur.beginEditBlock();
    cur.setPosition(start);
    int firstBlk = cur.blockNumber();
    cur.setPosition(end);
    int lastBlk = cur.blockNumber();
    for (int b = firstBlk; b <= lastBlk; ++b) {
        QTextBlock blk = document()->findBlockByNumber(b);
        QString txt = blk.text();
        int removeCount = 0;
        if (txt.startsWith('\t')) {
            removeCount = 1;
        } else {
            while (removeCount < 4 && removeCount < txt.size() && txt[removeCount] == ' ')
                ++removeCount;
        }
        if (removeCount > 0) {
            cur.setPosition(blk.position());
            cur.setPosition(blk.position() + removeCount, QTextCursor::KeepAnchor);
            cur.removeSelectedText();
        }
    }
    cur.endEditBlock();
}

void CodeEditor::setShowNumbers(bool on)
{
    d_showNumbers = on;
    updateLineNumberAreaWidth();
    d_numberArea->update();
}

bool CodeEditor::loadFromFile(const QString& filename)
{
    QByteArray data;
    if (!Root::readTextFile(filename, data))
        return false;
    setPlainText(QString::fromUtf8(data));
    document()->setModified(false);
    return true;
}

void CodeEditor::addBreakPoint(int line0)
{
    d_breakPoints.insert(line0);
    d_numberArea->update();
}

void CodeEditor::removeBreakPoint(int line0)
{
    d_breakPoints.remove(line0);
    d_numberArea->update();
}

void CodeEditor::clearBreakPoints()
{
    d_breakPoints.clear();
    d_numberArea->update();
}

void CodeEditor::handleEditUndo() { ENABLED_IF(d_undoAvail && !isReadOnly()); undo(); }
void CodeEditor::handleEditRedo() { ENABLED_IF(d_redoAvail && !isReadOnly()); redo(); }
void CodeEditor::handleEditCut() { ENABLED_IF(d_copyAvail && !isReadOnly()); cut(); }
void CodeEditor::handleEditCopy() { ENABLED_IF(d_copyAvail); copy(); }
void CodeEditor::handleEditPaste()
{
    ENABLED_IF(!isReadOnly() && !QApplication::clipboard()->text().isEmpty());
    paste();
}
void CodeEditor::handleEditSelectAll() { ENABLED_IF(true); selectAll(); }

void CodeEditor::find(bool fromTop)
{
    if (d_find.isEmpty())
        return;
    if (fromTop)
        moveCursor(QTextCursor::Start);
    if (!QPlainTextEdit::find(d_find)) {
        moveCursor(QTextCursor::Start);
        QPlainTextEdit::find(d_find);
    }
}

void CodeEditor::handleFind()
{
    ENABLED_IF(true);
    bool ok = false;
    QString s = QInputDialog::getText(this, tr("Find"), tr("Search text:"), QLineEdit::Normal, d_find, &ok);
    if (ok && !s.isEmpty()) {
        d_find = s;
        find(false);
    }
}

void CodeEditor::handleFindAgain()
{
    ENABLED_IF(!d_find.isEmpty());
    find(false);
}

void CodeEditor::handleReplace()
{
    ENABLED_IF(!isReadOnly());
    bool ok = false;
    QString s = QInputDialog::getText(this, tr("Replace"), tr("Find:"), QLineEdit::Normal, d_find, &ok);
    if (!ok || s.isEmpty())
        return;
    d_find = s;
    QString repl = QInputDialog::getText(this, tr("Replace"), tr("Replace with:"), QLineEdit::Normal, "", &ok);
    if (!ok)
        return;
    QString all = toPlainText();
    all.replace(d_find, repl);
    setPlainText(all);
}

void CodeEditor::handleGoto()
{
    ENABLED_IF(true);
    bool ok = false;
    int line = QInputDialog::getInt(this, tr("Goto Line"), tr("Line number:"), 1, 1, qMax(1, blockCount()), 1, &ok);
    if (ok)
        setCursorPosition(line - 1, 0);
}

void CodeEditor::handleIndent() { ENABLED_IF(!isReadOnly()); indent(); }
void CodeEditor::handleUnindent() { ENABLED_IF(!isReadOnly()); unindent(); }

void CodeEditor::handlePrint()
{
    ENABLED_IF(true);
    QPrinter printer;
    QPrintDialog dlg(&printer, this);
    if (dlg.exec() == QDialog::Accepted)
        print(&printer);
}

void CodeEditor::handleExportPdf()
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

} // namespace Py
