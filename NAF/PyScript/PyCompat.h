/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of the CARA (Computer Aided Resonance Assignment)
 * Python 3 scripting subsystem.
 *
 * GNU General Public License Usage
 * This file may be used under the terms of the GNU General Public
 * License (GPL) versions 2.0 or 3.0 as published by the Free Software
 * Foundation.
 */

#ifndef NAF_PYSCRIPT_PYCOMPAT_H
#define NAF_PYSCRIPT_PYCOMPAT_H

// Protect against Qt's `slots` keyword macro colliding with Python's PyType_Slot *slots.
#pragma push_macro("slots")
#undef slots
#include <pybind11/pybind11.h>
#include <pybind11/embed.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/operators.h>
#pragma pop_macro("slots")

#include <Root/Resource.h>
#include <Root/Any.h>
#include <Root/Exception.h>
#include <QByteArray>
#include <QString>
#include <string>

// Intrusive reference-counted smart pointer holder for all Root::Resource subclasses.
// always_construct_holder = true ensures raw T* returned by C++ methods safely
// increment Root::Resource's intrusive refcount without double-freeing.
PYBIND11_DECLARE_HOLDER_TYPE(T, Root::Ref<T>, true);

namespace pybind11 {
namespace detail {
template <typename T>
struct holder_helper<Root::Ref<T>> {
    static const T* get(const Root::Ref<T>& p) { return p.deref(); }
};
} // namespace detail
} // namespace pybind11

namespace Py
{
namespace py = pybind11;

inline std::string toStdUtf8(const QString& s)
{
    QByteArray b = s.toUtf8();
    return std::string(b.constData(), static_cast<size_t>(b.size()));
}

inline std::string toStdLatin1(const QByteArray& b)
{
    return std::string(b.constData(), static_cast<size_t>(b.size()));
}

inline QString toQString(const std::string& s)
{
    return QString::fromUtf8(s.data(), static_cast<int>(s.size()));
}

inline QByteArray toLatin1(const std::string& s)
{
    return QString::fromUtf8(s.data(), static_cast<int>(s.size())).toLatin1();
}

inline QByteArray pyToLatin1(py::handle h)
{
    if (h.is_none())
        return QByteArray();
    std::string s = py::str(h).cast<std::string>();
    return toLatin1(s);
}

inline QString pyToQString(py::handle h)
{
    if (h.is_none())
        return QString();
    std::string s = py::str(h).cast<std::string>();
    return toQString(s);
}

inline double pyToDouble(py::handle h)
{
    if (py::isinstance<py::float_>(h) || py::isinstance<py::int_>(h))
        return h.cast<double>();
    py::object f = py::float_(py::reinterpret_borrow<py::object>(h));
    return f.cast<double>();
}

inline int pyToInt(py::handle h)
{
    if (py::isinstance<py::int_>(h) && !py::isinstance<py::bool_>(h))
        return h.cast<int>();
    return static_cast<int>(pyToDouble(h));
}

inline py::object anyToPy(const Root::Any& a)
{
    switch (a.getType()) {
    case Root::Any::Null:
        return py::none();
    case Root::Any::Boolean:
        return py::bool_(a.getBoolean());
    case Root::Any::Char:
    case Root::Any::UChar:
        return py::int_(a.getLong());
    case Root::Any::Short:
    case Root::Any::UShort:
    case Root::Any::Long:
        return py::int_(a.getLong());
    case Root::Any::ULong:
        return py::int_(a.getULong());
    case Root::Any::Float:
        return py::float_(static_cast<double>(a.getFloat()));
    case Root::Any::Double:
        return py::float_(a.getDouble());
    case Root::Any::CStr:
    case Root::Any::Memo:
        return py::str(a.getCStr() ? a.getCStr() : "");
    case Root::Any::Date:
        return py::str(a.getDate().getString().constData());
    case Root::Any::Time:
        return py::str(a.getTime().getString().constData());
    case Root::Any::DateTime:
        return py::str(a.getDateTime().getString().constData());
    default:
        return py::str(a.getCStr() ? a.getCStr() : "");
    }
}

inline Root::Any pyToAny(py::handle h)
{
    Root::Any a;
    if (!h || h.is_none()) {
        a.setNull();
    } else if (py::isinstance<py::bool_>(h)) {
        a.setBoolean(h.cast<bool>());
    } else if (py::isinstance<py::int_>(h)) {
        a.setLong(static_cast<Root::Long>(h.cast<long long>()));
    } else if (py::isinstance<py::float_>(h)) {
        a.setDouble(h.cast<double>());
    } else if (py::isinstance<py::str>(h)) {
        QByteArray b = pyToLatin1(h);
        a.setCStr(b.constData());
    } else {
        QByteArray b = pyToLatin1(h);
        a.setCStr(b.constData());
    }
    return a;
}

// Helper to bind a method under both Pythonic snake_case and legacy camelCase names.
template <typename Cls, typename Func, typename... Extra>
void defDual(Cls& cls, const char* snakeName, const char* camelName, Func&& fn, const Extra&... extra)
{
    cls.def(snakeName, fn, extra...);
    if (camelName && std::string(snakeName) != std::string(camelName)) {
        cls.def(camelName, std::forward<Func>(fn), extra...);
    }
}

} // namespace Py

#endif // NAF_PYSCRIPT_PYCOMPAT_H
