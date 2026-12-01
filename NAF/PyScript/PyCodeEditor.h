/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 code editor widget with line numbers, breakpoints, and syntax highlighting.
 */

#ifndef NAF_PYSCRIPT_PYCODEEDITOR_H
#define NAF_PYSCRIPT_PYCODEEDITOR_H

#include <QPlainTextEdit>
#include <QSet>
#include <QString>

namespace Py
{
class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(QWidget* parent = nullptr);
    static QFont defaultFont();

    void paintHandleArea(QPaintEvent* event);
    int handleAreaWidth();
    int lineAt(const QPoint& pt) const;

    void getCursorPosition(int* textLine, int* index = nullptr) const;
    void setCursorPosition(int textLine, int index);
    QString textLine(int i) const;
    void setText(const QString& str) { setPlainText(str); }
    QString text() const { return toPlainText(); }
    QString getText() const { return toPlainText(); }
    void setName(const QString& str) { d_name = str; }
    QString getName() const { return d_name; }
    int lineCount() const;
    void ensureLineVisible(int line);
    void setPositionMarker(int line); // -1 = hidden
    void setSelection(int lineFrom, int indexFrom, int lineTo, int indexTo);
    bool hasSelection() const { return textCursor().hasSelection(); }
    QString selectedText() const { return textCursor().selectedText(); }
    bool isUndoAvailable() const { return d_undoAvail; }
    bool isRedoAvailable() const { return d_redoAvail; }
    bool isCopyAvailable() const { return d_copyAvail; }

    void indent();
    void unindent();
    void setShowNumbers(bool on);
    bool showNumbers() const { return d_showNumbers; }
    bool loadFromFile(const QString& filename);
    void addBreakPoint(int line0);
    void removeBreakPoint(int line0);
    void clearBreakPoints();
    const QSet<int>& getBreakPoints() const { return d_breakPoints; }

public slots:
    void handleEditUndo();
    void handleEditRedo();
    void handleEditCut();
    void handleEditCopy();
    void handleEditPaste();
    void handleEditSelectAll();
    void handleFind();
    void handleFindAgain();
    void handleReplace();
    void handleGoto();
    void handleIndent();
    void handleUnindent();
    void handlePrint();
    void handleExportPdf();

protected:
    friend class HandleArea;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* e) override;
    void find(bool fromTop);
    virtual void numberAreaDoubleClicked(int line0) { Q_UNUSED(line0); }

private slots:
    void updateLineNumberAreaWidth();
    void highlightCurrentLine();
    void updateLineNumberArea(const QRect& rect, int dy);

private:
    QWidget* d_numberArea = nullptr;
    QSet<int> d_breakPoints;
    int d_curPos = -1;
    QString d_find;
    QString d_name;
    bool d_undoAvail = false;
    bool d_redoAvail = false;
    bool d_copyAvail = false;
    bool d_showNumbers = true;
};
} // namespace Py

#endif // NAF_PYSCRIPT_PYCODEEDITOR_H
