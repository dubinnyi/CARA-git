/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 explorer bridge (`cara.explorer` / `cara.gui.explorer` / `cara.selected`).
 */

#include <PyScript/PyCompat.h>
#include <PyScript/PyEngine.h>
#include <PyQt/PyWidgetHandle.h>

#include "PyCaraExplorer.h"
#include "AidaCentralAgent.h"
#include "AidaCentral.h"
#include "SpectrumRelocateDlg.h"

#include <Spec/Spectrum.h>
#include <Spec/SpinSystem.h>
#include <Spec/SpectrumType.h>
#include <Spec/ResidueType.h>
#include <Spec/Project.h>
#include <Spec/Residue.h>
#include <Spec/BioSample.h>
#include <Spec/PeakList.h>

#include <QMainWindow>
#include <QMenuBar>
#include <QMenu>
#include <QPointer>
#include <cstdint>
#include <stdexcept>

namespace py = pybind11;

namespace
{
struct ExplorerHandle
{
    QPointer<AidaCentralAgent> ptr;

    ExplorerHandle() = default;
    explicit ExplorerHandle(AidaCentralAgent* a) : ptr(a) {}

    AidaCentralAgent* check() const
    {
        if (ptr.isNull())
            throw std::runtime_error("CARA Explorer is no longer available");
        return ptr.data();
    }
};

bool s_explorerInstalled = false;

template <class T>
void setCurrentObj(T* obj)
{
    if (!Py_IsInitialized())
        return;
    try {
        py::gil_scoped_acquire gil;
        py::object val = obj ? py::cast(Root::Ref<T>(obj)) : py::none();
        py::module_ caraMod = py::module_::import("cara");
        caraMod.attr("selected") = val;
        caraMod.attr("gui").attr("selected") = val;
    } catch (...) {
    }
}
} // namespace

void PyCaraExplorer::install()
{
    if (s_explorerInstalled || !Py_IsInitialized())
        return;
    try {
        py::gil_scoped_acquire gil;
        py::module_ guiMod = py::module_::import("cara.gui");
        py::class_<ExplorerHandle> expCls(guiMod, "Explorer");
        Py::defDual(expCls, "get_menu_bar", "getMenuBar", [](const ExplorerHandle& h) {
            return Py::WidgetHandle(h.check()->getParent()->getQt()->menuBar());
        });
        Py::defDual(expCls, "get_navi_popup", "getNaviPopup", [](const ExplorerHandle& h) {
            return Py::WidgetHandle(h.check()->getPopup());
        });
        Py::defDual(expCls, "get_popup", "getPopup", [](const ExplorerHandle& h, py::object nameObj) {
            QMenu* m = nameObj.is_none()
                ? h.check()->getPopup()
                : h.check()->getPopup(Py::pyToLatin1(nameObj).constData());
            return Py::WidgetHandle(m);
        }, py::arg("name") = py::none());
        Py::defDual(expCls, "widget_ptr", "widgetPtr", [](const ExplorerHandle& h) -> std::uintptr_t {
            return reinterpret_cast<std::uintptr_t>(h.ptr.data());
        });
        Py::defDual(expCls, "create_relocate_dialog", "createRelocateDialog", [](const ExplorerHandle& h) {
            AidaCentral* central = h.check()->getParent();
            auto* dlg = new SpectrumRelocateDlg(central->getRep(), central->getQt());
            dlg->setAttribute(Qt::WA_DeleteOnClose, true);
            return Py::WidgetHandle(dlg);
        });
        Py::defDual(expCls, "create_portable_export_dialog", "createPortableExportDialog", [](const ExplorerHandle& h) {
            AidaCentral* central = h.check()->getParent();
            auto* dlg = new PortableExportDlg(central->getRep(), central->getQt());
            dlg->setAttribute(Qt::WA_DeleteOnClose, true);
            return Py::WidgetHandle(dlg);
        });
        s_explorerInstalled = true;
    } catch (const py::error_already_set& e) {
        if (Py::Engine::inst())
            Py::Engine::inst()->error(e.what());
    }
}

void PyCaraExplorer::installExplorer(AidaCentralAgent* a)
{
    if (!a || !Py_IsInitialized())
        return;
    install();
    try {
        py::gil_scoped_acquire gil;
        py::object expObj = py::cast(ExplorerHandle(a));
        py::module_ caraMod = py::module_::import("cara");
        caraMod.attr("explorer") = expObj;
        caraMod.attr("gui").attr("explorer") = expObj;
    } catch (const py::error_already_set& e) {
        if (Py::Engine::inst())
            Py::Engine::inst()->error(e.what());
    }
}

void PyCaraExplorer::setCurrentSpec(Spec::Spectrum* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentSpin(Spec::Spin* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentSystem(Spec::SpinSystem* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentSpectrumType(Spec::SpectrumType* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentResidueType(Spec::ResidueType* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentSystemType(Spec::SystemType* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentProject(Spec::Project* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentResidue(Spec::Residue* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentSample(Spec::BioSample* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentPeakList(Spec::PeakList* s) { setCurrentObj(s); }
void PyCaraExplorer::setCurrentSpinLink(Spec::SpinLink* s) { setCurrentObj(s); }
