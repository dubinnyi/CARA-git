/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * pybind11 bindings for Spec::PeakModel, Spec::Peak::Guess, Spec::Peak,
 * Spec::PeakList, Spec::Conformer, Spec::Structure, and Spec::Project.
 */

#include <PySpec/PySpec.h>

#include <Spec/PeakList.h>
#include <Spec/PeakListPeer.h>
#include <Spec/PeakModel.h>
#include <Spec/BackCalculation.h>
#include <Spec/Factory.h>
#include <Spec/Project.h>
#include <Spec/Repository.h>
#include <Spec/Structure.h>
#include <Spec/Conformer.h>
#include <Spec/Spectrum.h>
#include <Spec/SpectrumPeer.h>
#include <Spec/Residue.h>
#include <Spec/SpinSystem.h>
#include <Spec/SpinMatcher.h>

#include <QFileInfo>
#include <bitset>
#include <set>
#include <stdexcept>
#include <vector>

namespace Py
{
using namespace Spec;

static int checkModelDim1(int d, int dimCount)
{
    if (d < 1 || d > dimCount)
        throw std::out_of_range("Dimension out of range");
    return d - 1;
}

static std::vector<double> extractPointSeq(py::handle obj, int dim, const char* desc)
{
    std::vector<double> out;
    out.reserve(dim);
    if (py::isinstance<py::dict>(obj)) {
        py::dict d = py::reinterpret_borrow<py::dict>(obj);
        for (int i = 1; i <= dim; ++i)
            out.push_back(d[py::int_(i)].cast<double>());
    } else if (py::isinstance<py::sequence>(obj) && !py::isinstance<py::str>(obj)) {
        py::sequence seq = py::reinterpret_borrow<py::sequence>(obj);
        if (int(seq.size()) < dim)
            throw std::invalid_argument(std::string("Sequence too short for ") + desc);
        for (int i = 0; i < dim; ++i)
            out.push_back(seq[i].cast<double>());
    } else {
        throw std::invalid_argument(std::string("Expected list/tuple/dict for ") + desc);
    }
    return out;
}

void bindPeakListAndProject(py::module_& m)
{
    // --- Spec::PeakModel ---
    py::class_<PeakModel, Root::Object, Root::Ref<PeakModel>> pmCls(m, "PeakModel");
    defDual(pmCls, "get_id", "getId", [](const PeakModel& pm) { return int(pm.getId()); });
    defDual(pmCls, "get_dim_count", "getDimCount", [](const PeakModel& pm) { return int(pm.getDimCount()); });
    defDual(pmCls, "get_max_width", "getMaxWidth", [](const PeakModel& pm, int dim) {
        return double(pm.getMaxWidth(checkModelDim1(dim, pm.getDimCount())));
    }, py::arg("dim"));
    defDual(pmCls, "get_amplitude", "getAmplitude",
            [](const PeakModel& pm, py::object pObj, py::object p0Obj, double refAmp) {
        const int dim = pm.getDimCount();
        auto pv = extractPointSeq(pObj, dim, "point");
        auto p0v = extractPointSeq(p0Obj, dim, "ref_point");
        PeakPos p, p0;
        for (int i = 0; i < dim; ++i) {
            p[i] = static_cast<PPM>(pv[i]);
            p0[i] = static_cast<PPM>(p0v[i]);
        }
        return double(pm.getAmplitude(p, p0, static_cast<Amplitude>(refAmp)));
    }, py::arg("point"), py::arg("ref_point"), py::arg("ref_amplitude"));
    defDual(pmCls, "get_gain", "getGain", [](const PeakModel& pm, int dim) {
        return double(pm.getGain(checkModelDim1(dim, pm.getDimCount())));
    }, py::arg("dim"));
    defDual(pmCls, "set_gain", "setGain", [](PeakModel& pm, int dim, double v) {
        if (v < 0.0 || v > 1.0)
            throw std::invalid_argument("Gain must be within 0..1");
        pm.setGain(checkModelDim1(dim, pm.getDimCount()), static_cast<float>(v));
    }, py::arg("dim"), py::arg("gain"));
    defDual(pmCls, "get_balance", "getBalance", [](const PeakModel& pm, int dim) {
        return double(pm.getBalance(checkModelDim1(dim, pm.getDimCount())));
    }, py::arg("dim"));
    defDual(pmCls, "set_balance", "setBalance", [](PeakModel& pm, int dim, double v) {
        if (v < 0.0 || v > 1.0)
            throw std::invalid_argument("Balance must be within 0..1");
        pm.setBalance(checkModelDim1(dim, pm.getDimCount()), static_cast<float>(v));
    }, py::arg("dim"), py::arg("balance"));
    defDual(pmCls, "get_width", "getWidth", [](const PeakModel& pm, int dim) {
        return double(pm.getWidth(checkModelDim1(dim, pm.getDimCount())));
    }, py::arg("dim"));
    defDual(pmCls, "set_width", "setWidth", [](PeakModel& pm, int dim, double v) {
        if (v < 0.0)
            throw std::invalid_argument("Width cannot be negative");
        pm.setWidth(checkModelDim1(dim, pm.getDimCount()), static_cast<PPM>(v));
    }, py::arg("dim"), py::arg("width"));
    defDual(pmCls, "get_tol", "getTol", [](const PeakModel& pm, int dim) {
        return double(pm.getTol(checkModelDim1(dim, pm.getDimCount())));
    }, py::arg("dim"));
    defDual(pmCls, "set_tol", "setTol", [](PeakModel& pm, int dim, double v) {
        if (v < 0.0 || v > 2.0)
            throw std::invalid_argument("Tolerance must be within 0..2");
        pm.setTol(checkModelDim1(dim, pm.getDimCount()), static_cast<float>(v));
    }, py::arg("dim"), py::arg("tol"));

    // --- Spec::Peak::Guess ---
    py::class_<Peak::Guess, Root::Object, Root::Ref<Peak::Guess>> guessCls(m, "Guess");
    defDual(guessCls, "get_id", "getId", [](const Peak::Guess& g) { return int(g.getId()); });
    defDual(guessCls, "get_prob", "getProb", [](const Peak::Guess& g) { return double(g.getProb()); });
    defDual(guessCls, "get_assig", "getAssig", [](const Peak::Guess& g) {
        const Peak::Assig& a = g.getAssig();
        const int dim = g.getOwner()->getOwner()->getDimCount();
        py::tuple t(dim);
        for (int i = 0; i < dim; ++i)
            t[i] = py::int_(int(a[i]));
        return t;
    });

    // --- Spec::Peak ---
    py::class_<Peak, Root::Object, Root::Ref<Peak>> peakCls(m, "Peak");
    defDual(peakCls, "get_id", "getId", [](const Peak& p) { return int(p.getId()); });
    defDual(peakCls, "get_color", "getColor", [](const Peak& p) { return int(p.getColor()); });
    defDual(peakCls, "set_color", "setColor", [](Peak& p, py::object c) {
        p.getOwner()->setColor(&p, static_cast<Root::UInt8>(pyToInt(c)));
    }, py::arg("color"));
    defDual(peakCls, "get_label", "getLabel", [](const Peak& p) { return std::string(p.getTag().data()); });
    defDual(peakCls, "set_label", "setLabel", [](Peak& p, py::object lbl) {
        p.getOwner()->setTag(&p, pyToLatin1(lbl).constData());
    }, py::arg("label") = py::str(""));
    defDual(peakCls, "get_vol", "getVol", [](const Peak& p, Spectrum* spec) {
        return double(p.getVol(spec));
    }, py::arg("spectrum") = py::none());
    defDual(peakCls, "set_vol", "setVol", [](Peak& p, py::object v, Spectrum* spec) {
        p.getOwner()->setVol(&p, static_cast<Amplitude>(pyToDouble(v)), spec);
    }, py::arg("vol") = 0.0, py::arg("spectrum") = py::none());
    defDual(peakCls, "get_amp", "getAmp", [](const Peak& p, Spectrum* spec) {
        return double(p.getAmp(spec));
    }, py::arg("spectrum") = py::none());
    defDual(peakCls, "set_amp", "setAmp", [](Peak& p, py::object a, Spectrum* spec) {
        p.getOwner()->setAmp(&p, static_cast<Amplitude>(pyToDouble(a)), spec);
    }, py::arg("amp") = 0.0, py::arg("spectrum") = py::none());
    defDual(peakCls, "get_pos", "getPos", [](const Peak& p, Spectrum* spec) {
        const PeakPos& a = p.getPos(spec);
        const int dim = p.getDimCount();
        py::tuple t(dim);
        for (int i = 0; i < dim; ++i)
            t[i] = py::float_(double(a[i]));
        return t;
    }, py::arg("spectrum") = py::none());
    defDual(peakCls, "set_pos", "setPos", [](Peak& p, py::args args) {
        const int dim = p.getDimCount();
        PpmPoint pt;
        Spectrum* spec = nullptr;
        if (args.size() >= 1 && (py::isinstance<py::tuple>(args[0]) || py::isinstance<py::list>(args[0]))) {
            py::sequence seq = args[0].cast<py::sequence>();
            if (int(seq.size()) < dim)
                throw std::invalid_argument("Expected at least " + std::to_string(dim) + " coordinates");
            for (int i = 0; i < dim; ++i)
                pt.push_back(static_cast<PPM>(pyToDouble(seq[i])));
            if (args.size() > 1 && !args[1].is_none())
                spec = args[1].cast<Spectrum*>();
        } else {
            if (int(args.size()) < dim)
                throw std::invalid_argument("Expected at least " + std::to_string(dim) + " coordinates");
            for (int i = 0; i < dim; ++i)
                pt.push_back(static_cast<PPM>(pyToDouble(args[i])));
            if (int(args.size()) > dim && !args[dim].is_none())
                spec = args[dim].cast<Spectrum*>();
        }
        p.getOwner()->setPos(&p, pt, spec);
    });
    defDual(peakCls, "get_assig", "getAssig", [](const Peak& p) {
        const Peak::Assig& a = p.getAssig();
        const int dim = p.getDimCount();
        py::tuple t(dim);
        for (int i = 0; i < dim; ++i)
            t[i] = py::int_(int(a[i]));
        return t;
    });
    defDual(peakCls, "set_assig", "setAssig", [](Peak& p, py::args args) {
        const int dim = p.getDimCount();
        Peak::Assig a;
        if (args.size() == 1 && (py::isinstance<py::tuple>(args[0]) || py::isinstance<py::list>(args[0]))) {
            py::sequence seq = args[0].cast<py::sequence>();
            if (int(seq.size()) != dim)
                throw std::invalid_argument("Expected " + std::to_string(dim) + " spin IDs");
            for (int i = 0; i < dim; ++i)
                a[i] = static_cast<Root::Index>(pyToInt(seq[i]));
        } else {
            if (int(args.size()) != dim)
                throw std::invalid_argument("Expected " + std::to_string(dim) + " spin IDs");
            for (int i = 0; i < dim; ++i)
                a[i] = static_cast<Root::Index>(pyToInt(args[i]));
        }
        p.getOwner()->setAssig(&p, a);
    });
    defDual(peakCls, "get_model", "getModel", [](const Peak& p, Spectrum* spec) {
        return Root::Ref<PeakModel>(p.getModel(spec));
    }, py::arg("spectrum") = py::none());
    defDual(peakCls, "set_model", "setModel", [](Peak& p, int modelId, Spectrum* spec) {
        p.getOwner()->setModel(&p, modelId, spec);
    }, py::arg("model_id") = 0, py::arg("spectrum") = py::none());
    defDual(peakCls, "get_guesses", "getGuesses", [](const Peak& p) {
        py::dict d;
        for (const auto& kv : p.getGuesses())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(peakCls, "set_guess", "setGuess", [](Peak& p, Peak::Guess* g, py::args args) {
        if (!g) throw std::invalid_argument("Guess cannot be None");
        float prob = 0.0f;
        Peak::Assig a;
        if (!args.empty()) {
            prob = args[0].cast<float>();
            if (prob < 0.0f || prob > 1.0f)
                throw std::invalid_argument("Invalid probability value");
            for (size_t i = 1; i < args.size(); ++i) {
                if (int(i - 1) >= Peak::Assig::MAX_DIM)
                    throw std::invalid_argument("Invalid number of dimensions");
                a[i - 1] = args[i].cast<Root::Index>();
            }
        }
        p.getOwner()->setGuess(&p, g->getId(), a, prob);
    });

    // --- Spec::PeakList ---
    py::class_<PeakList, Root::Object, Root::Ref<PeakList>> plCls(m, "PeakList");
    defDual(plCls, "get_id", "getId", [](const PeakList& pl) { return int(pl.getId()); });
    defDual(plCls, "get_name", "getName", [](const PeakList& pl) { return std::string(pl.getName().data()); });
    defDual(plCls, "set_name", "setName", [](PeakList& pl, const std::string& name) {
        pl.setName(toLatin1(name).constData());
    }, py::arg("name"));
    defDual(plCls, "get_dim_count", "getDimCount", [](const PeakList& pl) { return int(pl.getDimCount()); });
    defDual(plCls, "get_atom_type", "getAtomType", [](const PeakList& pl, int dim) {
        return std::string(pl.getColors()[checkModelDim1(dim, pl.getDimCount())].getAtomLabel());
    }, py::arg("dim"));
    defDual(plCls, "get_isotope", "getIsotope", [](const PeakList& pl, int dim) {
        return std::string(pl.getColors()[checkModelDim1(dim, pl.getDimCount())].getIsoLabel());
    }, py::arg("dim"));
    defDual(plCls, "get_peaks", "getPeaks", [](const PeakList& pl) {
        py::dict d;
        for (const auto& kv : pl.getPeaks())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(plCls, "get_peak", "getPeak", [](const PeakList& pl, py::object idObj) -> py::object {
        auto it = pl.getPeaks().find(pyToInt(idObj));
        return it == pl.getPeaks().end() ? py::none() : py::cast(it->second);
    }, py::arg("id"));
    defDual(plCls, "create_peak", "createPeak", [](PeakList& pl, py::args args) {
        const int dim = pl.getDimCount();
        Peak::Position pos;
        if (args.size() == 1 && (py::isinstance<py::tuple>(args[0]) || py::isinstance<py::list>(args[0]))) {
            py::sequence seq = args[0].cast<py::sequence>();
            if (int(seq.size()) != dim)
                throw std::invalid_argument("Expected " + std::to_string(dim) + " coordinates");
            for (int i = 0; i < dim; ++i)
                pos.d_pos[i] = static_cast<PPM>(pyToDouble(seq[i]));
        } else {
            if (int(args.size()) != dim)
                throw std::invalid_argument("Expected " + std::to_string(dim) + " coordinates");
            for (int i = 0; i < dim; ++i)
                pos.d_pos[i] = static_cast<PPM>(pyToDouble(args[i]));
        }
        return Root::Ref<Peak>(pl.addPosition(pos));
    });
    defDual(plCls, "remove_peak", "removePeak", [](PeakList& pl, Peak* p) {
        if (p) pl.deletePosition(p);
    }, py::arg("peak"));
    defDual(plCls, "set_vol", "setVol", [](PeakList& pl, Peak* p, py::object v, Spectrum* spec) {
        if (p) pl.setVol(p, static_cast<Amplitude>(pyToDouble(v)), spec);
    }, py::arg("peak"), py::arg("vol") = 0.0, py::arg("spectrum") = py::none());
    defDual(plCls, "set_amp", "setAmp", [](PeakList& pl, Peak* p, py::object a, Spectrum* spec) {
        if (p) pl.setAmp(p, static_cast<Amplitude>(pyToDouble(a)), spec);
    }, py::arg("peak"), py::arg("amp") = 0.0, py::arg("spectrum") = py::none());
    defDual(plCls, "set_color", "setColor", [](PeakList& pl, Peak* p, py::object c) {
        if (p) pl.setColor(p, static_cast<Root::UInt8>(pyToInt(c)));
    }, py::arg("peak"), py::arg("color"));
    defDual(plCls, "set_label", "setLabel", [](PeakList& pl, Peak* p, py::object lbl) {
        if (p) pl.setTag(p, pyToLatin1(lbl).constData());
    }, py::arg("peak"), py::arg("label") = py::str(""));
    defDual(plCls, "set_pos", "setPos", [](PeakList& pl, Peak* p, py::args args) {
        if (!p) throw std::invalid_argument("Peak cannot be None");
        const int dim = pl.getDimCount();
        PpmPoint pt;
        Spectrum* spec = nullptr;
        if (args.size() >= 1 && (py::isinstance<py::tuple>(args[0]) || py::isinstance<py::list>(args[0]))) {
            py::sequence seq = args[0].cast<py::sequence>();
            if (int(seq.size()) < dim)
                throw std::invalid_argument("Expected at least " + std::to_string(dim) + " coordinates");
            for (int i = 0; i < dim; ++i)
                pt.push_back(static_cast<PPM>(pyToDouble(seq[i])));
            if (args.size() > 1 && !args[1].is_none())
                spec = args[1].cast<Spectrum*>();
        } else {
            if (int(args.size()) < dim)
                throw std::invalid_argument("Expected at least " + std::to_string(dim) + " coordinates");
            for (int i = 0; i < dim; ++i)
                pt.push_back(static_cast<PPM>(pyToDouble(args[i])));
            if (int(args.size()) > dim && !args[dim].is_none())
                spec = args[dim].cast<Spectrum*>();
        }
        pl.setPos(p, pt, spec);
    });
    defDual(plCls, "set_assig", "setAssig", [](PeakList& pl, Peak* p, py::args args) {
        if (!p) throw std::invalid_argument("Peak cannot be None");
        const int dim = pl.getDimCount();
        Peak::Assig a;
        if (args.size() == 1 && (py::isinstance<py::tuple>(args[0]) || py::isinstance<py::list>(args[0]))) {
            py::sequence seq = args[0].cast<py::sequence>();
            if (int(seq.size()) != dim)
                throw std::invalid_argument("Expected " + std::to_string(dim) + " spin IDs");
            for (int i = 0; i < dim; ++i)
                a[i] = static_cast<Root::Index>(pyToInt(seq[i]));
        } else {
            if (int(args.size()) != dim)
                throw std::invalid_argument("Expected " + std::to_string(dim) + " spin IDs");
            for (int i = 0; i < dim; ++i)
                a[i] = static_cast<Root::Index>(pyToInt(args[i]));
        }
        pl.setAssig(p, a);
    });
    defDual(plCls, "get_batch_list", "getBatchList", [](const PeakList& pl) {
        py::list out;
        for (int i = 0; i < int(pl.getSpecs().size()); ++i)
            out.append(py::int_(int(pl.getSpecs()[i])));
        return out;
    });
    defDual(plCls, "set_batch_list", "setBatchList", [](PeakList& pl, py::object seqObj) {
        PeakList::SpecList l;
        if (py::isinstance<py::dict>(seqObj)) {
            for (auto item : py::reinterpret_borrow<py::dict>(seqObj))
                l.push_back(item.second.cast<Root::Index>());
        } else {
            for (auto item : py::reinterpret_borrow<py::sequence>(seqObj))
                l.push_back(item.cast<Root::Index>());
        }
        pl.setSpecs(l);
    }, py::arg("spec_ids"));
    defDual(plCls, "create_guess", "createGuess", [](PeakList& pl, Peak* p, py::args args) {
        if (!p) throw std::invalid_argument("Peak cannot be None");
        float prob = 0.0f;
        Peak::Assig a;
        if (!args.empty()) {
            prob = args[0].cast<float>();
            if (prob < 0.0f || prob > 1.0f)
                throw std::invalid_argument("Invalid probability value");
            for (size_t i = 1; i < args.size(); ++i) {
                if (int(i - 1) >= Peak::Assig::MAX_DIM)
                    throw std::invalid_argument("Invalid number of dimensions");
                a[i - 1] = args[i].cast<Root::Index>();
            }
        }
        return Root::Ref<Peak::Guess>(pl.addGuess(p, a, prob));
    });
    defDual(plCls, "remove_guess", "removeGuess", [](PeakList& pl, Peak* p, Peak::Guess* g) {
        if (p && g) pl.deleteGuess(p, g->getId());
    }, py::arg("peak"), py::arg("guess"));
    defDual(plCls, "set_guess", "setGuess", [](PeakList& pl, Peak* p, Peak::Guess* g, py::args args) {
        if (!p || !g) throw std::invalid_argument("Peak and Guess cannot be None");
        float prob = 0.0f;
        Peak::Assig a;
        if (!args.empty()) {
            prob = args[0].cast<float>();
            if (prob < 0.0f || prob > 1.0f)
                throw std::invalid_argument("Invalid probability value");
            for (size_t i = 1; i < args.size(); ++i) {
                if (int(i - 1) >= Peak::Assig::MAX_DIM)
                    throw std::invalid_argument("Invalid number of dimensions");
                a[i - 1] = args[i].cast<Root::Index>();
            }
        }
        pl.setGuess(p, g->getId(), a, prob);
    });
    defDual(plCls, "get_home", "getHome", [](const PeakList& pl) { return int(pl.getHome()); });
    defDual(plCls, "set_home", "setHome", [](PeakList& pl, Spectrum* spec) {
        if (pl.getId() != 0)
            throw std::runtime_error("Cannot change home of peaklists owned by repository");
        if (!spec || !pl.setHome(spec))
            throw std::invalid_argument("Spectrum does not fit peaklist");
    }, py::arg("spectrum"));
    defDual(plCls, "create_model", "createModel", [](PeakList& pl) {
        return Root::Ref<PeakModel>(pl.addModel(""));
    });
    defDual(plCls, "get_model", "getModel", [](const PeakList& pl, int id) {
        return Root::Ref<PeakModel>(pl.getModel(id));
    }, py::arg("id") = 0);
    defDual(plCls, "get_models", "getModels", [](const PeakList& pl) {
        py::dict d;
        for (const auto& kv : pl.getModels())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(plCls, "create_backcalc", "createBackcalc",
            [](PeakList& pl, Spectrum* spec, bool diff, bool exact) {
        if (!spec || spec->getDimCount() != pl.getDimCount())
            throw std::invalid_argument("Spectrum dimensions must match peaklist");
        Root::Ref<BackCalculation> back = new BackCalculation(spec, new PeakListPeer(&pl, spec));
        back->setDiff(diff);
        back->setExact(exact);
        back->open();
        return Root::Ref<Spectrum>(back.deref());
    }, py::arg("spectrum"), py::arg("diff") = false, py::arg("exact") = false);
    plCls.def("rotate", [](PeakList& pl, py::args args) {
        if (pl.getId() != 0)
            throw std::runtime_error("Cannot rotate peaklists owned by repository");
        const int dim = pl.getDimCount();
        if (int(args.size()) != dim)
            throw std::invalid_argument("Invalid number of dimensions");
        std::set<int> used;
        Rotation rot(dim);
        for (int i = 0; i < dim; ++i) {
            int k = args[i].cast<int>() - 1;
            if (k < 0 || k >= dim)
                throw std::out_of_range("Dimension out of range");
            rot[i] = k;
            used.insert(k);
        }
        if (int(used.size()) != dim)
            throw std::invalid_argument("Ambiguous rotation");
        pl.rotateAll(rot);
    });
    defDual(plCls, "save_to_file", "saveToFile", [](PeakList& pl, const std::string& path) {
        QByteArray p = toLatin1(path);
        py::gil_scoped_release release;
        Root::Ref<PointSet> ps = Factory::createEasyPeakList(&pl);
        ps->saveToFile(p.constData());
    }, py::arg("path"));

    // --- Spec::Conformer ---
    py::class_<Conformer, Root::Object, Root::Ref<Conformer>> confCls(m, "Conformer");
    defDual(confCls, "get_id", "getId", [](const Conformer& c) { return int(c.getId()); });
    defDual(confCls, "get_nr", "getNr", [](const Conformer& c) { return int(c.getNr()); });
    defDual(confCls, "set_nr", "setNr", [](Conformer& c, int nr) { c.setNr(nr); }, py::arg("nr"));
    defDual(confCls, "get_coord", "getCoord", [](const Conformer& c, int id) {
        const Location::Position& loc = c.getCoord(id);
        return py::make_tuple(double(loc[DimX]), double(loc[DimY]), double(loc[DimZ]));
    }, py::arg("id"));
    defDual(confCls, "set_coord", "setCoord", [](Conformer& c, int id, double x, double y, double z) {
        Location::Position loc;
        loc[DimX] = x; loc[DimY] = y; loc[DimZ] = z;
        c.setCoord(id, loc);
    }, py::arg("id"), py::arg("x"), py::arg("y"), py::arg("z"));
    defDual(confCls, "get_coords", "getCoords", [](const Conformer& c) {
        py::list out;
        for (const auto& kv : c.getCoords())
            out.append(py::int_(int(kv.first)));
        return out;
    });

    // --- Spec::Structure ---
    py::class_<Structure, Root::Object, Root::Ref<Structure>> structCls(m, "Structure");
    defDual(structCls, "get_id", "getId", [](const Structure& s) { return int(s.getId()); });
    defDual(structCls, "get_name", "getName", [](const Structure& s) { return std::string(s.getName()); });
    defDual(structCls, "set_name", "setName", [](Structure& s, const std::string& n) {
        s.setName(toLatin1(n).constData());
    }, py::arg("name"));
    defDual(structCls, "get_origin", "getOrigin", [](const Structure& s) {
        const Location::Position& o = s.getOrig();
        return py::make_tuple(double(o[DimX]), double(o[DimY]), double(o[DimZ]));
    });
    defDual(structCls, "set_origin", "setOrigin", [](Structure& s, double x, double y, double z) {
        Location::Position o;
        o[DimX] = x; o[DimY] = y; o[DimZ] = z;
        s.setOrig(o);
    }, py::arg("x"), py::arg("y"), py::arg("z"));
    defDual(structCls, "get_coord", "getCoord", [](const Structure& s, int id) {
        const Location& loc = s.getLoc(id);
        return py::make_tuple(double(loc.d_pos[DimX]), double(loc.d_pos[DimY]), double(loc.d_pos[DimZ]), double(loc.d_dev));
    }, py::arg("id"));
    defDual(structCls, "set_coord", "setCoord", [](Structure& s, int id, double x, double y, double z, double r) {
        Location loc;
        loc.d_pos[DimX] = x; loc.d_pos[DimY] = y; loc.d_pos[DimZ] = z; loc.d_dev = r;
        s.setLoc(id, loc);
    }, py::arg("id"), py::arg("x"), py::arg("y"), py::arg("z"), py::arg("dev") = 0.0);
    defDual(structCls, "get_coords", "getCoords", [](const Structure& s) {
        py::list out;
        for (const auto& kv : s.getLocs())
            out.append(py::int_(int(kv.first)));
        return out;
    });
    defDual(structCls, "add_conformer", "addConformer", [](Structure& s) -> py::object {
        Conformer* c = s.addConformer();
        return c ? py::cast(Root::Ref<Conformer>(c)) : py::none();
    });
    defDual(structCls, "get_conformer", "getConformer", [](const Structure& s, int id) -> py::object {
        auto it = s.getConfs().find(id);
        return it == s.getConfs().end() ? py::none() : py::cast(it->second);
    }, py::arg("id"));
    defDual(structCls, "remove_conformer", "removeConformer", [](Structure& s, Conformer* c) {
        if (c) s.removeConformer(c);
    }, py::arg("conformer"));
    defDual(structCls, "get_conformers", "getConformers", [](const Structure& s) {
        py::dict d;
        for (const auto& kv : s.getConfs())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });

    // --- Spec::Project ---
    py::class_<Project, Root::Object, Root::Ref<Project>> projCls(m, "Project");
    defDual(projCls, "get_name", "getName", [](const Project& p) { return std::string(p.getName().data()); });
    defDual(projCls, "get_spectra", "getSpectra", [](const Project& p) {
        py::dict d;
        for (const auto& kv : p.getSpectra()) {
            kv.second->open();
            d[py::int_(int(kv.first))] = py::cast(Root::Ref<Spectrum>(kv.second.deref()));
        }
        return d;
    });
    defDual(projCls, "get_spectrum", "getSpectrum", [](const Project& p, py::object idObj) -> py::object {
        Spectrum* s = p.getSpec(pyToInt(idObj));
        if (!s) return py::none();
        s->open();
        return py::cast(Root::Ref<Spectrum>(s));
    }, py::arg("id"));
    defDual(projCls, "add_spectrum", "addSpectrum",
            [](Project& p, Spectrum* spec, const std::string& specTypeName, py::args rotArgs) {
        if (!spec) throw std::invalid_argument("Spectrum cannot be None");
        SpectrumType* st = p.getRepository()->getTypes()->findSpectrumType(toLatin1(specTypeName).constData());
        if (!st) throw std::invalid_argument("Unknown spectrum type: " + specTypeName);
        SpecRef<SpectrumPeer> sp = new SpectrumPeer(spec);
        sp->setType(st);
        if (!rotArgs.empty()) {
            if (int(rotArgs.size()) != spec->getDimCount())
                throw std::invalid_argument("Rotation has invalid number of dimensions");
            Rotation rot = sp->getRotation();
            std::bitset<32> test;
            for (Dimension d = 0; d < sp->getDimCount(); ++d) {
                int dim = rotArgs[d].cast<int>() - 1;
                if (dim < 0 || dim >= sp->getDimCount())
                    throw std::out_of_range("Dimension out of range");
                if (test.test(dim))
                    throw std::invalid_argument("Ambiguous dimension rotation");
                test.set(dim);
                rot[d] = dim;
            }
            sp->setRotation(rot);
        } else if (!sp->ambiguousDims()) {
            sp->autoRotate(st);
        }
        p.addSpectrum(sp);
        QFileInfo info(QString::fromLocal8Bit(spec->getFilePath()));
        if (p.findSpectrum(info.completeBaseName().toLatin1().constData()))
            sp->setName(QString("%1:%2").arg(info.completeBaseName()).arg(sp->getId()).toLatin1().constData());
        else
            sp->setName(info.completeBaseName().toLatin1().constData());
        return int(sp->getId());
    });
    defDual(projCls, "rename_spectrum", "renameSpectrum",
            [](Project& p, Spectrum* spec, const std::string& name) {
        if (!spec || name.empty())
            throw std::invalid_argument("Invalid spectrum or name");
        QByteArray nb = toLatin1(name);
        bool found = false;
        for (const auto& kv : p.getSpectra()) {
            if (kv.second->getId() == spec->getId())
                found = true;
            if (nb == kv.second->getName())
                throw std::runtime_error("Spectrum name is not unique");
        }
        if (!found)
            throw std::runtime_error("Spectrum is not a member of this project");
        spec->setName(nb.constData());
        p.getRepository()->touch();
    }, py::arg("spectrum"), py::arg("name"));
    defDual(projCls, "calc_levels", "calcLevels", [](Project& p, int id) {
        SpectrumPeer* spec = p.getSpec(id);
        if (!spec) throw std::invalid_argument("Invalid spectrum id");
        {
            py::gil_scoped_release release;
            spec->calcLevels();
        }
        p.getRepository()->touch();
    }, py::arg("spec_id"));
    defDual(projCls, "get_calibration", "getCalibration", [](const Project& p, py::object idObj, py::object dimObj) {
        SpectrumPeer* spec = p.getSpec(pyToInt(idObj));
        if (!spec) throw std::invalid_argument("Invalid spectrum id");
        return double(spec->getScaleAdjust(checkModelDim1(pyToInt(dimObj), spec->getDimCount())));
    }, py::arg("spec_id"), py::arg("dim"));
    defDual(projCls, "set_calibration", "setCalibration", [](Project& p, py::object idObj, py::object dimObj, py::object offObj) {
        SpectrumPeer* spec = p.getSpec(pyToInt(idObj));
        if (!spec) throw std::invalid_argument("Invalid spectrum id");
        int d = checkModelDim1(pyToInt(dimObj), spec->getDimCount());
        spec->setOffset(spec->getRotation()[d], static_cast<PPM>(pyToDouble(offObj)));
    }, py::arg("spec_id"), py::arg("dim"), py::arg("offset"));

    defDual(projCls, "get_sequence", "getSequence", [](const Project& p) {
        py::dict d;
        for (const auto& kv : p.getSequence()->getResi())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(projCls, "get_residue", "getResidue", [](const Project& p, py::object idObj) -> py::object {
        Residue* r = p.getSequence()->getResidue(pyToInt(idObj));
        return r ? py::cast(Root::Ref<Residue>(r)) : py::none();
    }, py::arg("id"));
    defDual(projCls, "add_residue", "addResidue",
            [](Project& p, const std::string& rtId, py::object chainObj, py::object nrObj) {
        ResidueType* rt = p.getRepository()->findResidueType(toLatin1(rtId).constData());
        if (!rt) throw std::invalid_argument("Unknown residue type: " + rtId);
        Root::Ref<Residue> r = new Residue(0, rt);
        if (chainObj.is_none())
            p.getSequence()->addResidue(r);
        else if (nrObj.is_none())
            p.getSequence()->addResidue(r, pyToLatin1(chainObj).constData());
        else
            p.getSequence()->addResidue(r, pyToLatin1(chainObj).constData(), pyToInt(nrObj));
        return r;
    }, py::arg("residue_type"), py::arg("chain") = py::none(), py::arg("nr") = py::none());
    defDual(projCls, "set_value", "setValue",
            [](Project& p, Residue* res, const std::string& atomName, py::object meanObj, py::object devObj) {
        if (!res) throw std::invalid_argument("Residue cannot be None");
        DisPar dp;
        if (!meanObj.is_none() && !devObj.is_none()) {
            dp.d_mean = static_cast<PPM>(pyToDouble(meanObj));
            dp.d_dev = static_cast<PPM>(pyToDouble(devObj));
        }
        p.getSequence()->setDisPar(res, toLatin1(atomName).constData(), dp);
    }, py::arg("residue"), py::arg("atom"), py::arg("mean") = py::none(), py::arg("dev") = py::none());

    defDual(projCls, "get_spins", "getSpins", [](const Project& p) {
        py::dict d;
        for (const auto& kv : p.getSpins()->getSpins())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(projCls, "get_spin", "getSpin", [](const Project& p, py::object idObj) -> py::object {
        Spin* s = p.getSpins()->getSpin(pyToInt(idObj));
        return s ? py::cast(Root::Ref<Spin>(s)) : py::none();
    }, py::arg("id"));
    defDual(projCls, "create_spin", "createSpin",
            [](Project& p, const std::string& atomType, py::object shiftObj, Spectrum* spec) {
        AtomType::Isotope iso = AtomType::parseLabel(toLatin1(atomType).constData());
        if (iso == AtomType::None)
            throw std::invalid_argument("Invalid atom type: " + atomType);
        return Root::Ref<Spin>(p.getSpins()->addSpin(iso, static_cast<PPM>(pyToDouble(shiftObj)), spec));
    }, py::arg("atom_type"), py::arg("shift"), py::arg("spectrum") = py::none());
    defDual(projCls, "remove_spin", "removeSpin", [](Project& p, Spin* s) {
        if (s) p.getSpins()->deleteSpin(s);
    }, py::arg("spin"));
    defDual(projCls, "set_shift", "setShift", [](Project& p, Spin* s, py::object shiftObj, Spectrum* spec) {
        if (s) p.getSpins()->setShift(s, static_cast<PPM>(pyToDouble(shiftObj)), spec);
    }, py::arg("spin"), py::arg("shift"), py::arg("spectrum") = py::none());
    defDual(projCls, "set_label", "setLabel", [](Project& p, Spin* s, py::object labelObj) {
        if (!s) throw std::invalid_argument("Spin cannot be None");
        SpinLabel l;
        if (!labelObj.is_none()) {
            if (!SpinLabel::parse(pyToLatin1(labelObj).constData(), l))
                throw std::invalid_argument("Invalid spin label syntax");
        }
        if (!p.getSpins()->setLabel(s, l))
            throw std::runtime_error("Unacceptable spin label for spin system");
    }, py::arg("spin"), py::arg("label") = py::none());
    defDual(projCls, "set_location", "setLocation",
            [](Project& p, Spin* s, py::object x, py::object y, py::object z, py::object r) {
        if (!s) throw std::invalid_argument("Spin cannot be None");
        if (x.is_none()) {
            p.getSpins()->setLoc(s);
        } else {
            Location loc;
            loc.d_pos[DimX] = pyToDouble(x);
            loc.d_pos[DimY] = pyToDouble(y);
            loc.d_pos[DimZ] = pyToDouble(z);
            if (!r.is_none()) loc.d_dev = pyToDouble(r);
            p.getSpins()->setLoc(s, loc);
        }
    }, py::arg("spin"), py::arg("x") = py::none(), py::arg("y") = py::none(),
       py::arg("z") = py::none(), py::arg("dev") = py::none());

    auto fnGetSystems = [](const Project& p) {
        py::dict d;
        for (const auto& kv : p.getSpins()->getSystems())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    };
    auto fnGetSystem = [](const Project& p, py::object idObj) -> py::object {
        SpinSystem* s = p.getSpins()->getSystem(pyToInt(idObj));
        return s ? py::cast(Root::Ref<SpinSystem>(s)) : py::none();
    };
    defDual(projCls, "get_systems", "getSystems", fnGetSystems);
    defDual(projCls, "get_spin_systems", "getSpinSystems", fnGetSystems);
    defDual(projCls, "get_system", "getSystem", fnGetSystem, py::arg("id"));
    defDual(projCls, "get_spin_system", "getSpinSystem", fnGetSystem, py::arg("id"));
    defDual(projCls, "create_system", "createSystem", [](Project& p) {
        return Root::Ref<SpinSystem>(p.getSpins()->addSystem());
    });
    defDual(projCls, "create_spin_system", "createSpinSystem", [](Project& p) {
        return Root::Ref<SpinSystem>(p.getSpins()->addSystem());
    });
    auto fnRemoveSys = [](Project& p, SpinSystem* sys) {
        if (sys) p.getSpins()->deleteSystem(sys);
    };
    defDual(projCls, "remove_system", "removeSystem", fnRemoveSys, py::arg("system"));
    defDual(projCls, "remove_spin_system", "removeSpinSystem", fnRemoveSys, py::arg("system"));
    defDual(projCls, "assign_spin", "assignSpin", [](Project& p, Spin* s, SpinSystem* sys) {
        if (!s || !sys || !p.getSpins()->assignSpin(sys, s))
            throw std::runtime_error("Cannot assign spin to spin system");
    }, py::arg("spin"), py::arg("system"));
    defDual(projCls, "unassign_spin", "unassignSpin", [](Project& p, Spin* s) {
        if (!s || !s->getSystem())
            throw std::runtime_error("Spin is not assigned");
        p.getSpins()->unassingSpin(s);
    }, py::arg("spin"));
    defDual(projCls, "link_spins", "linkSpins", [](Project& p, Spin* s1, Spin* s2) {
        if (!s1 || !s2 || s1 == s2)
            throw std::invalid_argument("Cannot link spin with itself or None");
        return Root::Ref<SpinLink>(p.getSpins()->link(s1, s2));
    }, py::arg("spin1"), py::arg("spin2"));
    defDual(projCls, "unlink_spins", "unlinkSpins", [](Project& p, Spin* s1, Spin* s2) {
        if (s1 && s2) p.getSpins()->unlink(s1, s2);
    }, py::arg("spin1"), py::arg("spin2"));
    defDual(projCls, "get_spin_links", "getSpinLinks", [](const Project& p) {
        py::list out;
        for (const auto& sl : p.getSpins()->getLinks())
            out.append(py::cast(sl));
        return out;
    });
    defDual(projCls, "set_link_params", "setLinkParams",
            [](Project& p, SpinLink* sl, Spectrum* spec, py::object rateObj, py::object codeObj, bool visible) {
        if (sl) {
            double rate = rateObj.is_none() ? 0.0 : pyToDouble(rateObj);
            int code = codeObj.is_none() ? 0 : pyToInt(codeObj);
            p.getSpins()->setAlias(sl, spec, static_cast<Root::Float>(rate), static_cast<Root::UInt8>(code), visible);
        }
    }, py::arg("link"), py::arg("spectrum") = py::none(),
       py::arg("rating") = 0.0, py::arg("code") = 0, py::arg("visible") = true);

    defDual(projCls, "get_fragment", "getFragment", [](const Project& p, SpinSystem* sys) {
        if (!sys) throw std::invalid_argument("SpinSystem cannot be None");
        SpinSystemString str;
        p.getSpins()->fillString(sys, str);
        py::list out;
        for (size_t i = 0; i < str.size(); ++i)
            out.append(py::cast(Root::Ref<SpinSystem>(str[i])));
        return out;
    }, py::arg("system"));
    defDual(projCls, "get_combined_fragment", "getCombinedFragment",
            [](const Project& p, SpinSystem* s1, SpinSystem* s2) {
        if (!s1 || !s2) throw std::invalid_argument("SpinSystems cannot be None");
        SpinSystemString str;
        p.getSpins()->fillString(s1, s2, str);
        py::list out;
        for (size_t i = 0; i < str.size(); ++i)
            out.append(py::cast(Root::Ref<SpinSystem>(str[i])));
        return out;
    }, py::arg("system1"), py::arg("system2"));
    defDual(projCls, "add_candidate", "addCandidate", [](Project& p, SpinSystem* sys, ResidueType* rt) {
        if (sys && rt) p.getSpins()->addCand(sys, rt);
    }, py::arg("system"), py::arg("residue_type"));
    defDual(projCls, "remove_candidate", "removeCandidate", [](Project& p, SpinSystem* sys, ResidueType* rt) {
        if (sys && rt) p.getSpins()->removeCand(sys, rt);
    }, py::arg("system"), py::arg("residue_type"));
    defDual(projCls, "assign_system", "assignSystem", [](Project& p, SpinSystem* sys, Residue* res) {
        if (!sys || !res) throw std::invalid_argument("SpinSystem and Residue cannot be None");
        p.getSpins()->assignFragment(sys, res);
    }, py::arg("system"), py::arg("residue"));
    defDual(projCls, "unassign_system", "unassignSystem", [](Project& p, SpinSystem* sys) {
        if (!sys || !sys->getAssig())
            throw std::runtime_error("Spin system is not assigned");
        SpinSystemString frag;
        p.getSpins()->fillString(sys, frag);
        for (size_t i = 0; i < frag.size(); ++i)
            p.getSpins()->unassignSystem(frag[i]);
    }, py::arg("system"));
    defDual(projCls, "link_systems", "linkSystems", [](Project& p, SpinSystem* lhs, SpinSystem* rhs) {
        if (!lhs || !rhs) throw std::invalid_argument("SpinSystems cannot be None");
        Residue* predAss = lhs->getAssig();
        Residue* succAss = rhs->getAssig();
        if (predAss == nullptr && succAss != nullptr) {
            predAss = p.getSequence()->getPred(succAss);
            if (predAss) p.getSpins()->assignFragment(lhs, predAss);
        } else if (predAss != nullptr && succAss == nullptr) {
            succAss = p.getSequence()->getSucc(predAss);
            if (succAss) p.getSpins()->assignFragment(rhs, succAss);
        }
        p.getSpins()->link(lhs, rhs);
    }, py::arg("lhs"), py::arg("rhs"));
    defDual(projCls, "unlink_systems", "unlinkSystems", [](Project& p, SpinSystem* lhs, SpinSystem* rhs) {
        if (lhs && rhs) p.getSpins()->unlink(lhs, rhs);
    }, py::arg("lhs"), py::arg("rhs"));
    defDual(projCls, "set_system_type", "setSystemType", [](Project& p, SpinSystem* sys, SystemType* st) {
        if (sys && st) p.getSpins()->classifySystem(sys, st);
    }, py::arg("system"), py::arg("system_type"));

    defDual(projCls, "get_tolerance", "getTolerance", [](const Project& p, const std::string& atomType) {
        AtomType::Isotope iso = AtomType::parseLabel(toLatin1(atomType).constData());
        if (iso == AtomType::None) throw std::invalid_argument("Invalid atom type");
        return double(p.getMatcher()->getTol(iso));
    }, py::arg("atom_type"));
    defDual(projCls, "set_tolerance", "setTolerance", [](Project& p, const std::string& atomType, double tol) {
        AtomType::Isotope iso = AtomType::parseLabel(toLatin1(atomType).constData());
        if (iso == AtomType::None) throw std::invalid_argument("Invalid atom type");
        p.getMatcher()->setTol(iso, static_cast<PPM>(tol));
    }, py::arg("atom_type"), py::arg("tol"));
    defDual(projCls, "match_systems", "matchSystems",
            [](const Project& p, SpinSystem* lhs, SpinSystem* rhs, bool ignoreLabels, Spectrum* spec) {
        SpinMatcher::Fit fit;
        if (ignoreLabels)
            p.getMatcher()->getStripMatchAll(lhs, rhs, fit, spec);
        else
            p.getMatcher()->getStripMatch(lhs, rhs, fit, spec);
        return py::make_tuple(double(fit.d_sum), double(fit.d_weight), double(fit.d_zero));
    }, py::arg("lhs"), py::arg("rhs"), py::arg("ignore_labels") = false,
       py::arg("spectrum") = py::none());
    defDual(projCls, "match_spin", "matchSpin",
            [](const Project& p, Spin* lhs, SpinSystem* rhs, Spectrum* spec) {
        SpinMatcher::Fit fit;
        p.getMatcher()->getStripMatchOne(lhs, rhs, fit, spec);
        return py::make_tuple(double(fit.d_sum), double(fit.d_weight), double(fit.d_zero));
    }, py::arg("spin"), py::arg("system"), py::arg("spectrum") = py::none());
    defDual(projCls, "match_residue", "matchResidue",
            [](const Project& p, SpinSystem* lhs, Residue* rhs, int off, Spectrum* spec) {
        SpinMatcher::Fit fit;
        p.getMatcher()->getSeqMatch(lhs, off, rhs, fit, spec);
        return py::make_tuple(double(fit.d_sum), double(fit.d_weight), double(fit.d_zero),
                              bool(fit.d_excluded), bool(fit.d_assigned));
    }, py::arg("system"), py::arg("residue"), py::arg("offset") = 0,
       py::arg("spectrum") = py::none());

    defDual(projCls, "get_peak_lists", "getPeakLists", [](const Project& p) {
        py::dict d;
        for (const auto& kv : p.getPeakLists())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(projCls, "get_peak_list", "getPeakList", [](const Project& p, py::object idObj) -> py::object {
        auto it = p.getPeakLists().find(pyToInt(idObj));
        return it == p.getPeakLists().end() ? py::none() : py::cast(it->second);
    }, py::arg("id"));
    defDual(projCls, "add_peak_list", "addPeakList", [](Project& p, PeakList* pl) {
        if (!pl) throw std::invalid_argument("PeakList cannot be None");
        int id = int(p.addPeakList(pl));
        pl->clearDirty();
        return id;
    }, py::arg("peak_list"));
    defDual(projCls, "remove_peak_list", "removePeakList", [](Project& p, PeakList* pl) {
        if (!pl || !p.removePeakList(pl))
            throw std::runtime_error("Cannot remove peaklist from project");
    }, py::arg("peak_list"));

    defDual(projCls, "get_origin", "getOrigin", [](const Project& p) {
        const Location::Position& o = p.getSpins()->getOrig();
        return py::make_tuple(double(o[DimX]), double(o[DimY]), double(o[DimZ]));
    });
    defDual(projCls, "set_origin", "setOrigin", [](Project& p, double x, double y, double z) {
        Location::Position o;
        o[DimX] = x; o[DimY] = y; o[DimZ] = z;
        p.getSpins()->setOrig(o);
    }, py::arg("x"), py::arg("y"), py::arg("z"));

    defDual(projCls, "get_structures", "getStructures", [](const Project& p) {
        py::dict d;
        for (const auto& kv : p.getStructs())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(projCls, "get_structure", "getStructure", [](const Project& p, int id) -> py::object {
        Structure* s = p.getStruct(id);
        return s ? py::cast(Root::Ref<Structure>(s)) : py::none();
    }, py::arg("id"));
    defDual(projCls, "add_structure", "addStructure", [](Project& p) -> py::object {
        Structure* s = p.addStruct();
        return s ? py::cast(Root::Ref<Structure>(s)) : py::none();
    });
    defDual(projCls, "remove_structure", "removeStructure", [](Project& p, Structure* s) {
        if (s) p.removeStruct(s);
    }, py::arg("structure"));
}

} // namespace Py
