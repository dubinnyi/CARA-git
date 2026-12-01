/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python call stack viewer for CARA visual debugger.
 */

#include <PyScript/PyStackView.h>
#include <QVBoxLayout>
#include <QHeaderView>

namespace Py
{
StackView::StackView(Engine* eng, QWidget* parent)
    : QWidget(parent), d_py(eng)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);

    d_tree = new QTreeWidget(this);
    d_tree->setRootIsDecorated(false);
    d_tree->setAllColumnsShowFocus(true);
    d_tree->setHeaderLabels({ "Level", "Function", "Line", "Source" });
    d_tree->header()->setStretchLastSection(true);
    lay->addWidget(d_tree);

    connect(d_tree, &QTreeWidget::itemDoubleClicked, this, &StackView::onItemDoubleClicked);
    if (d_py) {
        connect(d_py, &Engine::onNotify, this, &StackView::onNotify);
    }
}

void StackView::onNotify(int messageType, QByteArray, int)
{
    switch (messageType) {
    case Engine::LineHit:
    case Engine::BreakHit:
        refreshStack();
        break;
    case Engine::Finished:
    case Engine::Aborted:
    case Engine::Continued:
        d_tree->clear();
        break;
    default:
        break;
    }
}

void StackView::refreshStack()
{
    d_tree->clear();
    if (!d_py)
        return;
    const auto& frames = d_py->getFrames();
    for (int i = 0; i < frames.size(); ++i) {
        const auto& f = frames[i];
        auto* item = new QTreeWidgetItem(d_tree);
        item->setText(0, QString::number(i));
        item->setText(1, f.function);
        item->setText(2, QString::number(f.line));
        item->setText(3, QString::fromUtf8(f.source));
        item->setData(0, Qt::UserRole, i);
    }
}

void StackView::onItemDoubleClicked(QTreeWidgetItem* item, int)
{
    if (!item || !d_py)
        return;
    int level = item->data(0, Qt::UserRole).toInt();
    const auto& frames = d_py->getFrames();
    if (level >= 0 && level < frames.size()) {
        d_py->setActiveLevel(level, frames[level].source, frames[level].line);
    }
}

} // namespace Py
