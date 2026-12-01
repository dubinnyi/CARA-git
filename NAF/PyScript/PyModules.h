/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Declarations of embedded C++ pybind11 submodule initializers.
 */

#ifndef NAF_PYSCRIPT_PYMODULES_H
#define NAF_PYSCRIPT_PYMODULES_H

#include <PyScript/PyCompat.h>

namespace Py
{
void initSpecModule(py::module_& m);
void initStarModule(py::module_& m);
void initDlgModule(py::module_& m);
void initGuiModule(py::module_& m);
void initPlotModule(py::module_& m);
} // namespace Py

#endif // NAF_PYSCRIPT_PYMODULES_H
