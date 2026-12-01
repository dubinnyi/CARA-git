/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>).
 */

#include <PyScript/PyCompat.h>
#include <PyScript/PyEngine.h>

#include "ProposeSpinDlg.h"
#include "Dlg.h"

#include <Gui/ListView.h>
#include <Spec/Repository.h>
#include <Spec/Project.h>
#include <Spec/Spectrum.h>
#include <Spec/SpinSystem.h>

#include <QComboBox>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

#include <set>
#include <stdexcept>

using namespace Spec;
namespace py = pybind11;

static QByteArray s_script = "";
static bool s_inited = false;

namespace
{
struct ProposeDlgHandle
{
    QPointer<ProposeSpinDlg> ptr;

    ProposeDlgHandle() = default;
    explicit ProposeDlgHandle(ProposeSpinDlg* d) : ptr(d) {}

    ProposeSpinDlg* check() const
    {
        if (ptr.isNull())
            throw std::runtime_error("ProposeSpinDlg is no longer valid");
        return ptr.data();
    }
};

void installProposeSpinDlgClass()
{
    if (s_inited || !Py_IsInitialized())
        return;
    try {
        py::gil_scoped_acquire gil;
        py::module_ guiMod = py::module_::import("cara.gui");
        py::class_<ProposeDlgHandle> cls(guiMod, "ProposeSpinDlg");
        Py::defDual(cls, "get_shift", "getShift", [](const ProposeDlgHandle& h) {
            return double(h.check()->getShift());
        });
        Py::defDual(cls, "get_atom_type", "getAtomType", [](const ProposeDlgHandle& h) {
            return std::string(h.check()->getAtom().getAtomLabel());
        });
        Py::defDual(cls, "get_isotope", "getIsotope", [](const ProposeDlgHandle& h) {
            return std::string(h.check()->getAtom().getIsoLabel());
        });
        Py::defDual(cls, "get_spectrum", "getSpectrum", [](const ProposeDlgHandle& h) -> py::object {
            Spectrum* s = h.check()->getSpec();
            if (!s) return py::none();
            s->open();
            return py::cast(Root::Ref<Spectrum>(s));
        });
        Py::defDual(cls, "get_project", "getProject", [](const ProposeDlgHandle& h) {
            return Root::Ref<Project>(h.check()->getPro());
        });
        Py::defDual(cls, "add_spin", "addSpin", [](const ProposeDlgHandle& h, Spin* s, double fit) {
            if (!s) throw std::invalid_argument("Spin cannot be None");
            new Dlg::SpinItem(h.check()->getList(), s, static_cast<Fitness>(fit));
        }, py::arg("spin"), py::arg("fitness") = 0.0);
        Py::defDual(cls, "find_matching_spins", "findMatchingSpins", [](const ProposeDlgHandle& h) {
            ProposeSpinDlg* d = h.check();
            SpinMatcher::Result spins = d->getPro()->getMatcher()->findMatchingSpins(
                d->getPro()->getSpins(), d->getAtom(), d->getShift(), d->getSpec());
            py::list out;
            for (const auto& pair : spins) {
                py::dict item;
                item["spin"] = py::cast(Root::Ref<Spin>(pair.first));
                item["fit"] = py::float_(double(pair.second));
                out.append(item);
            }
            return out;
        });
        Py::defDual(cls, "get_anchor", "getAnchor", [](const ProposeDlgHandle& h, int dim1) -> py::object {
            int d = dim1 - 1;
            if (d < 0 || d >= SpinPoint::MAX_DIM)
                return py::none();
            Spin* s = h.check()->getAnchor(static_cast<Dimension>(d));
            return s ? py::cast(Root::Ref<Spin>(s)) : py::none();
        }, py::arg("dim"));
        Py::defDual(cls, "enable_ok_hook", "enableOkHook", [](const ProposeDlgHandle& h) {
            h.check()->enableOkHook();
        });
        Py::defDual(cls, "get_spin", "getSpin", [](const ProposeDlgHandle& h) -> py::object {
            Spin* s = h.check()->getSpin();
            return s ? py::cast(Root::Ref<Spin>(s)) : py::none();
        });
        s_inited = true;
    } catch (...) {
    }
}
} // namespace

ProposeSpinDlg::ProposeSpinDlg(QWidget* p, Spec::Project* pro, Spec::AtomType t,
                               Spec::PPM shift, Spec::Spectrum* spec, const QString& title)
    : QDialog(p), d_pro(pro), d_spec(spec), d_atom(t), d_shift(shift), d_okHook(false)
{
    assert(pro);

    installProposeSpinDlgClass();

    setWindowTitle(title.isEmpty() ? "Select Spin" : title);
    setModal(true);

    auto* top = new QVBoxLayout(this);
    top->setContentsMargins(10, 10, 10, 10);
    auto* buttons = new QHBoxLayout();

    d_lv = new Gui::ListView(this);
    d_lv->setAllColumnsShowFocus(true);
    d_lv->setShowSortIndicator(true);
    d_lv->addColumn("Fit");
    d_lv->addColumn("Shift");
    d_lv->addColumn("Spin");
    d_lv->addColumn("Sys.");

    d_cbo = new QComboBox(this);
    d_cbo->addItem("");
    std::set<QByteArray> sort;
    for (const auto& kv : d_pro->getRepository()->getScripts())
        sort.insert(kv.first.data());
    for (const QByteArray& nm : sort)
        d_cbo->addItem(nm.data());
    top->addWidget(d_cbo);

    connect(d_cbo, SIGNAL(currentIndexChanged(int)), this, SLOT(currentIndexChanged(int)));

    top->addWidget(d_lv);
    connect(d_lv, SIGNAL(doubleClicked(Gui::ListViewItem*)), this, SLOT(accept()));

    auto* ok = new QPushButton("&OK", this);
    connect(ok, SIGNAL(clicked()), this, SLOT(accept()));
    buttons->addWidget(ok);
    ok->setDefault(true);

    auto* cancel = new QPushButton("&Cancel", this);
    connect(cancel, SIGNAL(clicked()), this, SLOT(reject()));
    buttons->addWidget(cancel);

    top->addLayout(buttons);
}

int ProposeSpinDlg::exec()
{
    d_okHook = false;
    const int cur = d_cbo->findText(s_script.data());
    if (cur <= 0) {
        d_cbo->setCurrentIndex(0);
        currentIndexChanged(0);
    } else {
        d_cbo->setCurrentIndex(cur);
    }
    if (QDialog::exec() != QDialog::Accepted)
        return false;

    if (d_okHook && d_lv->selectedItem() != nullptr) {
        runSpinFilter(true);
    }

    return d_lv->selectedItem() != nullptr;
}

void ProposeSpinDlg::runSpinFilter(bool okHook)
{
    const auto& scripts = d_pro->getRepository()->getScripts();
    auto it = scripts.find(s_script.data());
    if (it == scripts.end())
        return;

    installProposeSpinDlgClass();

    Py::Engine* eng = Py::Engine::inst();
    if (!eng)
        return;

    Spec::Script* scr = it->second;
    QByteArray code(scr->getCode());
    if (scr->getLang() == Spec::Script::Lua) {
        QByteArray converted;
        QStringList warns;
        if (eng->convertLuaToPython(code, converted, warns)) {
            scr->setLang(Spec::Script::Python);
            scr->setCode(converted.constData());
            code = converted;
        }
    }

    try {
        py::gil_scoped_acquire gil;
        py::dict globals = py::module_::import("__main__").attr("__dict__");
        py::dict locals;
        py::object dlgObj = py::cast(ProposeDlgHandle(this));
        locals["propose_dlg"] = dlgObj;
        locals["spin_dlg"] = dlgObj;
        locals["ok_hook"] = py::bool_(okHook);
        locals["arg"] = py::make_tuple(dlgObj, py::bool_(okHook));

        py::object builtins = py::module_::import("builtins");
        py::object codeObj = builtins.attr("compile")(
            std::string(code.constData(), size_t(code.size())),
            ":" + std::string(scr->getName().constData()), "exec");
        builtins.attr("exec")(codeObj, globals, locals);

        // If the script defines a callable filter_spins(dlg, ok_hook), invoke it
        if (locals.contains("filter_spins") && PyCallable_Check(locals["filter_spins"].ptr())) {
            locals["filter_spins"](dlgObj, py::bool_(okHook));
        }
    } catch (const py::error_already_set& e) {
        QMessageBox::critical(this, "Executing Spin Filter", QString::fromUtf8(e.what()));
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Executing Spin Filter", QString::fromUtf8(e.what()));
    }
}

Spin* ProposeSpinDlg::getSpin() const
{
    auto* item = static_cast<Dlg::SpinItem*>(d_lv->selectedItem());
    return item ? item->getSpin() : nullptr;
}

void ProposeSpinDlg::currentIndexChanged(int i)
{
    d_lv->clear();
    if (i < 0)
        return;
    if (i == 0) {
        SpinMatcher::Result spins = d_pro->getMatcher()->findMatchingSpins(
            d_pro->getSpins(), d_atom, d_shift, d_spec);
        for (const auto& pair : spins)
            new Dlg::SpinItem(d_lv, pair.first, pair.second);
        s_script = "";
    } else {
        s_script = d_cbo->itemText(i).toLatin1();
        runSpinFilter(false);
    }
    d_lv->setSorting(0, false);
    d_lv->resizeAllColumnsToContents();
}

void ProposeSpinDlg::setAnchor(Dimension d, Spin* s)
{
    d_spins[d] = s;
}
