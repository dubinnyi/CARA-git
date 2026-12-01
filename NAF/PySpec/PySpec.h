/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 (pybind11) bindings for CARA NMR domain (NAF/Spec).
 */

#ifndef NAF_PYSPEC_PYSPEC_H
#define NAF_PYSPEC_PYSPEC_H

#include <PyScript/PyCompat.h>
#include <functional>

namespace Spec
{
class Repository;
}

namespace Py
{
// Optional application-level repository save hook (e.g. AidaApplication::save)
using RepoSaveCallback = std::function<void(Spec::Repository*, const QByteArray&)>;
void setRepositorySaveCallback(RepoSaveCallback cb);
const RepoSaveCallback& getRepositorySaveCallback();

// Sub-registrations called by Py::initSpecModule
void bindObjectAndRepo(py::module_& m);
void bindBufferAndSpectrum(py::module_& m);
void bindResidueAndSpin(py::module_& m);
void bindPeakListAndProject(py::module_& m);
} // namespace Py

#endif // NAF_PYSPEC_PYSPEC_H
