/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python call stack viewer for CARA visual debugger.
 */

#ifndef NAF_PYSCRIPT_PYSTACKVIEW_H
#define NAF_PYSCRIPT_PYSTACKVIEW_H

#include <QWidget>
#include <QTreeWidget>
#include <PyScript/PyEngine.h>

namespace Py
{
class StackView : public QWidget
{
    Q_OBJECT
public:
    StackView(Engine* eng, QWidget* parent = nullptr);
    ~StackView() override = default;

    QTreeWidget* getTree() const { return d_tree; }

protected slots:
    void onNotify(int messageType, QByteArray val1 = QByteArray(), int val2 = 0);
    void onItemDoubleClicked(QTreeWidgetItem* item, int column);

private:
    void refreshStack();

    Engine* d_py = nullptr;
    QTreeWidget* d_tree = nullptr;
};
} // namespace Py

#endif // NAF_PYSCRIPT_PYSTACKVIEW_H
