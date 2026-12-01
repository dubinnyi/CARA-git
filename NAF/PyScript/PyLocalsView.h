/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python local variables inspector for CARA visual debugger.
 */

#ifndef NAF_PYSCRIPT_PYLOCALSVIEW_H
#define NAF_PYSCRIPT_PYLOCALSVIEW_H

#include <QWidget>
#include <QTreeWidget>
#include <PyScript/PyEngine.h>

namespace Py
{
class LocalsView : public QWidget
{
    Q_OBJECT
public:
    explicit LocalsView(Engine* eng, QWidget* parent = nullptr);
    ~LocalsView() override = default;

protected slots:
    void onNotify(int messageType, QByteArray val1 = QByteArray(), int val2 = 0);

private:
    void fillLocals();

    Engine* d_py = nullptr;
    QTreeWidget* d_list = nullptr;
};
} // namespace Py

#endif // NAF_PYSCRIPT_PYLOCALSVIEW_H
