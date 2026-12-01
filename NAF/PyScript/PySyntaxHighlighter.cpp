/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 syntax highlighter for CARA ScriptEditor.
 */

#include <PyScript/PySyntaxHighlighter.h>
#include <QColor>

namespace Py
{
SyntaxHighlighter::SyntaxHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent)
{
    QTextCharFormat kwFmt;
    kwFmt.setForeground(QColor(0, 0, 180));
    kwFmt.setFontWeight(QFont::Bold);

    const QStringList keywords = {
        "False", "None", "True", "and", "as", "assert", "async", "await",
        "break", "class", "continue", "def", "del", "elif", "else", "except",
        "finally", "for", "from", "global", "if", "import", "in", "is",
        "lambda", "nonlocal", "not", "or", "pass", "raise", "return", "try",
        "while", "with", "yield", "match", "case"
    };
    for (const QString& kw : keywords) {
        d_rules.append({ QRegularExpression(QStringLiteral("\\b%1\\b").arg(kw)), kwFmt });
    }

    QTextCharFormat builtinFmt;
    builtinFmt.setForeground(QColor(110, 0, 140));
    const QStringList builtins = {
        "abs", "all", "any", "bool", "bytes", "callable", "chr", "dict", "dir",
        "enumerate", "eval", "exec", "filter", "float", "format", "getattr",
        "hasattr", "id", "input", "int", "isinstance", "len", "list", "map",
        "max", "min", "next", "open", "ord", "pow", "print", "range", "repr",
        "reversed", "round", "set", "setattr", "slice", "sorted", "str", "sum",
        "super", "tuple", "type", "zip", "cara", "spec", "dlg", "gui", "plot", "star"
    };
    for (const QString& b : builtins) {
        d_rules.append({ QRegularExpression(QStringLiteral("\\b%1\\b").arg(b)), builtinFmt });
    }

    QTextCharFormat decoratorFmt;
    decoratorFmt.setForeground(QColor(140, 90, 0));
    d_rules.append({ QRegularExpression(QStringLiteral("@[A-Za-z_][A-Za-z0-9_\\.]*")), decoratorFmt });

    QTextCharFormat numFmt;
    numFmt.setForeground(QColor(0, 110, 110));
    d_rules.append({ QRegularExpression(QStringLiteral("\\b(?:0[xXbBoO][0-9A-Fa-f_]+|\\d+(?:\\.\\d*)?(?:[eE][+-]?\\d+)?)\\b")), numFmt });

    d_stringFormat.setForeground(QColor(163, 21, 21));
    d_rules.append({ QRegularExpression(QStringLiteral("(?:[rRfFbBuU]{0,2})\"(?:[^\"\\\\]|\\\\.)*\"")), d_stringFormat });
    d_rules.append({ QRegularExpression(QStringLiteral("(?:[rRfFbBuU]{0,2})'(?:[^'\\\\]|\\\\.)*'")), d_stringFormat });

    d_commentFormat.setForeground(QColor(0, 128, 0));
    d_commentFormat.setFontItalic(true);
    d_rules.append({ QRegularExpression(QStringLiteral("#[^\n]*")), d_commentFormat });
}

int SyntaxHighlighter::highlightMultiline(const QString& text, const QString& delimiter, int inState)
{
    int start = 0;
    int add = 0;
    if (previousBlockState() == inState) {
        start = 0;
        add = 0;
    } else {
        start = text.indexOf(delimiter);
        add = delimiter.length();
    }

    while (start >= 0) {
        int end = text.indexOf(delimiter, start + add);
        int length = 0;
        if (end >= add) {
            length = end - start + delimiter.length();
            setCurrentBlockState(0);
        } else {
            setCurrentBlockState(inState);
            length = text.length() - start;
        }
        setFormat(start, length, d_stringFormat);
        start = text.indexOf(delimiter, start + length);
        add = delimiter.length();
    }
    return currentBlockState();
}

void SyntaxHighlighter::highlightBlock(const QString& text)
{
    for (const Rule& rule : d_rules) {
        auto it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            auto match = it.next();
            setFormat(match.capturedStart(), match.capturedLength(), rule.format);
        }
    }

    setCurrentBlockState(0);
    if (highlightMultiline(text, QStringLiteral("\"\"\""), 1) == 0) {
        highlightMultiline(text, QStringLiteral("'''"), 2);
    }
}

} // namespace Py
