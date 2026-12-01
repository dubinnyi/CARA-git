/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python local variables inspector for CARA visual debugger.
 */

#include <PyScript/PyLocalsView.h>
#include <QVBoxLayout>
#include <QHeaderView>

namespace Py
{
LocalsView::LocalsView(Engine* eng, QWidget* parent)
    : QWidget(parent), d_py(eng)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);

    d_list = new QTreeWidget(this);
    d_list->setRootIsDecorated(false);
    d_list->setAllColumnsShowFocus(true);
    d_list->setHeaderLabels({ "Name", "Value" });
    d_list->header()->setStretchLastSection(true);
    lay->addWidget(d_list);

    if (d_py) {
        connect(d_py, &Engine::onNotify, this, &LocalsView::onNotify);
    }
}

void LocalsView::onNotify(int messageType, QByteArray, int)
{
    switch (messageType) {
    case Engine::LineHit:
    case Engine::BreakHit:
    case Engine::ActiveLevel:
        fillLocals();
        break;
    case Engine::Finished:
    case Engine::Aborted:
    case Engine::Continued:
        d_list->clear();
        break;
    default:
        break;
    }
}

void LocalsView::fillLocals()
{
    d_list->clear();
    if (!d_py)
        return;
    const auto& frames = d_py->getFrames();
    const int lvl = d_py->getActiveLevel();
    if (lvl < 0 || lvl >= frames.size())
        return;
    for (const auto& kv : frames[lvl].locals) {
        auto* item = new QTreeWidgetItem(d_list);
        item->setText(0, kv.first);
        item->setText(1, kv.second);
    }
}

} // namespace Py
