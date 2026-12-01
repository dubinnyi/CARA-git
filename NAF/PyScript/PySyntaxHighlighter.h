/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 syntax highlighter for CARA ScriptEditor.
 */

#ifndef NAF_PYSCRIPT_PYSYNTAXHIGHLIGHTER_H
#define NAF_PYSCRIPT_PYSYNTAXHIGHLIGHTER_H

#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QRegularExpression>
#include <QList>

namespace Py
{
class SyntaxHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit SyntaxHighlighter(QTextDocument* parent = nullptr);

protected:
    void highlightBlock(const QString& text) override;

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    QList<Rule> d_rules;
    QTextCharFormat d_stringFormat;
    QTextCharFormat d_commentFormat;

    int highlightMultiline(const QString& text, const QString& delimiter, int inState);
};
} // namespace Py

#endif // NAF_PYSCRIPT_PYSYNTAXHIGHLIGHTER_H
