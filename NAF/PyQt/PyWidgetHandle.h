/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Safe QPointer-based widget handles for Python 3 scripting (cara.gui / cara.explorer).
 */

#ifndef NAF_PYQT_PYWIDGETHANDLE_H
#define NAF_PYQT_PYWIDGETHANDLE_H

#include <PyScript/PyCompat.h>
#include <QPointer>
#include <QWidget>
#include <QMenuBar>
#include <QMenu>
#include <cstdint>
#include <stdexcept>

namespace Py
{
// Safe non-owning/QPointer-guarded handle to any QWidget.
// If Qt destroys the underlying widget (e.g. parent window closed),
// dereferencing raises a clean Python RuntimeError instead of crashing.
struct WidgetHandle
{
    QPointer<QWidget> ptr;

    WidgetHandle() = default;
    explicit WidgetHandle(QWidget* w) : ptr(w) {}

    QWidget* check() const
    {
        if (ptr.isNull())
            throw std::runtime_error("Qt widget has already been destroyed");
        return ptr.data();
    }

    template <typename T>
    T* checkAs(const char* typeName) const
    {
        QWidget* w = check();
        T* t = qobject_cast<T*>(w);
        if (!t)
            throw std::runtime_error(std::string("Widget is not a ") + typeName);
        return t;
    }

    std::uintptr_t rawPtr() const
    {
        return reinterpret_cast<std::uintptr_t>(ptr.data());
    }

    bool isValid() const { return !ptr.isNull(); }
};

} // namespace Py

#endif // NAF_PYQT_PYWIDGETHANDLE_H
