/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * pybind11 bindings for Spec::Atom, Spec::AtomGroup, Spec::ResidueType,
 * Spec::Residue, Spec::SystemType, Spec::SpinLink, Spec::Spin, Spec::SpinSystem.
 */

#include <PySpec/PySpec.h>

#include <Spec/Residue.h>
#include <Spec/ResidueType.h>
#include <Spec/SpinSystem.h>
#include <Spec/Spectrum.h>

#include <stdexcept>

namespace Py
{
using namespace Spec;

void bindResidueAndSpin(py::module_& m)
{
    // --- Spec::SystemType ---
    py::class_<SystemType, Root::Object, Root::Ref<SystemType>> sysTypeCls(m, "SystemType");
    defDual(sysTypeCls, "get_id", "getId", [](const SystemType& st) { return int(st.getId()); });
    defDual(sysTypeCls, "get_name", "getName", [](const SystemType& st) {
        return std::string(st.getName().data());
    });

    // --- Spec::Atom ---
    py::class_<Atom, Root::Object, Root::Ref<Atom>> atomCls(m, "Atom");
    defDual(atomCls, "get_name", "getName", [](const Atom& a) { return std::string(a.getName().data()); });
    defDual(atomCls, "get_atom_type", "getAtomType", [](const Atom& a, int schema) {
        return std::string(a.getType(schema).getAtomLabel());
    }, py::arg("schema") = 0);
    defDual(atomCls, "get_isotope", "getIsotope", [](const Atom& a, int schema) {
        return std::string(a.getType(schema).getIsoLabel());
    }, py::arg("schema") = 0);
    defDual(atomCls, "get_neighbours", "getNeighbours", [](const Atom& a) {
        py::dict d;
        for (Atom* nb : a.getNeighbours())
            d[py::str(nb->getName().data())] = py::cast(Root::Ref<Atom>(nb));
        return d;
    });
    defDual(atomCls, "get_value", "getValue", [](const Atom& a) -> py::object {
        DisPar dp = a.getDisPar();
        if (dp.isValid())
            return py::make_tuple(py::float_(double(dp.d_mean)), py::float_(double(dp.d_dev)));
        return py::none();
    });
    defDual(atomCls, "set_value", "setValue", [](Atom& a, py::object meanObj, py::object devObj) {
        DisPar dp;
        if (!meanObj.is_none() && !devObj.is_none()) {
            dp.d_mean = static_cast<PPM>(pyToDouble(meanObj));
            dp.d_dev = static_cast<PPM>(pyToDouble(devObj));
        }
        a.getOwner()->setDisPar(&a, dp);
    }, py::arg("mean") = py::none(), py::arg("dev") = py::none());
    defDual(atomCls, "get_group", "getGroup", [](const Atom& a) -> py::object {
        return a.getGroup() ? py::cast(Root::Ref<AtomGroup>(a.getGroup())) : py::none();
    });
    defDual(atomCls, "get_magnitude", "getMagnitude", [](const Atom& a) { return int(a.getNum()); });
    defDual(atomCls, "set_magnitude", "setMagnitude", [](Atom& a, py::object vObj) {
        int v = pyToInt(vObj);
        if (v < 0)
            throw std::invalid_argument("Expected magnitude >= 0");
        a.getOwner()->setNum(&a, v);
    }, py::arg("magnitude"));
    defDual(atomCls, "add_isotope", "addIsotope", [](Atom& a, int schema, const std::string& isoStr) {
        QByteArray b = toLatin1(isoStr);
        AtomType::Isotope iso = AtomType::parseLabel(b.constData());
        if (iso == AtomType::None)
            throw std::invalid_argument("Invalid isotope: " + isoStr);
        return a.getOwner()->addAtomType(&a, schema, iso);
    }, py::arg("schema"), py::arg("isotope"));
    defDual(atomCls, "remove_isotope", "removeIsotope", [](Atom& a, int schema) {
        return a.getOwner()->removeAtomType(&a, schema);
    }, py::arg("schema"));

    // --- Spec::AtomGroup ---
    py::class_<AtomGroup, Root::Object, Root::Ref<AtomGroup>> agCls(m, "AtomGroup");
    defDual(agCls, "get_name", "getName", [](const AtomGroup& g) { return std::string(g.getName().data()); });
    defDual(agCls, "get_atoms", "getAtoms", [](const AtomGroup& g) {
        py::dict d;
        for (Atom* a : g.getAtoms())
            d[py::str(a->getName().data())] = py::cast(Root::Ref<Atom>(a));
        return d;
    });

    // --- Spec::ResidueType ---
    py::class_<ResidueType, Root::Object, Root::Ref<ResidueType>> rtCls(m, "ResidueType");
    defDual(rtCls, "get_id", "getId", [](const ResidueType& rt) { return std::string(rt.getId().data()); });
    defDual(rtCls, "get_name", "getName", [](const ResidueType& rt) { return std::string(rt.getName().data()); });
    defDual(rtCls, "get_short", "getShort", [](const ResidueType& rt) { return std::string(rt.getShort().data()); });
    defDual(rtCls, "get_letter", "getLetter", [](const ResidueType& rt) { return std::string(rt.getLetter().data()); });
    defDual(rtCls, "get_atoms", "getAtoms", [](const ResidueType& rt) {
        py::dict d;
        for (const auto& kv : rt.getAtoms())
            d[py::str(kv.first.data())] = py::cast(kv.second);
        return d;
    });
    defDual(rtCls, "get_atom_groups", "getAtomGroups", [](const ResidueType& rt) {
        py::dict d;
        for (const auto& kv : rt.getGroups())
            d[py::str(kv.first.data())] = py::cast(kv.second);
        return d;
    });
    defDual(rtCls, "get_atom", "getAtom", [](const ResidueType& rt, const std::string& name) -> py::object {
        QByteArray b = toLatin1(name);
        Atom* a = rt.getAtom(b.constData());
        return a ? py::cast(Root::Ref<Atom>(a)) : py::none();
    }, py::arg("name"));
    defDual(rtCls, "get_atom_group", "getAtomGroup", [](const ResidueType& rt, const std::string& name) -> py::object {
        QByteArray b = toLatin1(name);
        AtomGroup* g = rt.getGroup(b.constData());
        return g ? py::cast(Root::Ref<AtomGroup>(g)) : py::none();
    }, py::arg("name"));
    defDual(rtCls, "get_system_type", "getSystemType", [](const ResidueType& rt) -> py::object {
        return rt.getSysType() ? py::cast(Root::Ref<SystemType>(rt.getSysType())) : py::none();
    });
    defDual(rtCls, "set_value", "setValue",
            [](ResidueType& rt, Atom* atom, py::object meanObj, py::object devObj) {
        if (!atom)
            throw std::invalid_argument("Atom cannot be None");
        DisPar dp;
        if (!meanObj.is_none() && !devObj.is_none()) {
            dp.d_mean = static_cast<PPM>(pyToDouble(meanObj));
            dp.d_dev = static_cast<PPM>(pyToDouble(devObj));
        }
        rt.setDisPar(atom, dp);
    }, py::arg("atom"), py::arg("mean") = py::none(), py::arg("dev") = py::none());
    defDual(rtCls, "create_atom", "createAtom",
            [](ResidueType& rt, const std::string& name, const std::string& isoStr, int num, AtomGroup* grp) {
        QByteArray nb = toLatin1(name);
        QByteArray ib = toLatin1(isoStr);
        AtomType::Isotope iso = AtomType::parseLabel(ib.constData());
        if (iso == AtomType::None)
            throw std::invalid_argument("Invalid isotope type symbol: " + isoStr);
        if (num < 0 || num > 0xfff)
            throw std::invalid_argument("Invalid number of atoms");
        Atom* a = rt.addAtom(nb.constData(), iso, num, grp);
        if (!a)
            throw std::runtime_error("Could not create Atom with given arguments");
        return Root::Ref<Atom>(a);
    }, py::arg("name"), py::arg("isotope"), py::arg("num") = 1, py::arg("group") = py::none());
    defDual(rtCls, "create_atom_group", "createAtomGroup", [](ResidueType& rt, const std::string& name) {
        QByteArray nb = toLatin1(name);
        AtomGroup* g = rt.addGroup(nb.constData());
        if (!g)
            throw std::runtime_error("Could not create AtomGroup with given arguments");
        return Root::Ref<AtomGroup>(g);
    }, py::arg("name"));
    defDual(rtCls, "remove_atom", "removeAtom", [](ResidueType& rt, Atom* a) {
        if (a) rt.removeAtom(a->getName());
    }, py::arg("atom"));
    defDual(rtCls, "remove_atom_group", "removeAtomGroup", [](ResidueType& rt, AtomGroup* g) {
        if (g) rt.removeGroup(g->getName());
    }, py::arg("group"));
    defDual(rtCls, "link_atoms", "linkAtoms", [](ResidueType& rt, Atom* a1, Atom* a2) {
        if (a1 && a2) rt.link(a1, a2);
    }, py::arg("atom1"), py::arg("atom2"));
    defDual(rtCls, "unlink_atoms", "unlinkAtoms", [](ResidueType& rt, Atom* a1, Atom* a2) {
        if (a1 && a2) rt.unlink(a1, a2);
    }, py::arg("atom1"), py::arg("atom2"));

    // --- Spec::Residue ---
    py::class_<Residue, Root::Object, Root::Ref<Residue>> resCls(m, "Residue");
    defDual(resCls, "get_id", "getId", [](const Residue& r) { return int(r.getId()); });
    defDual(resCls, "get_nr", "getNr", [](const Residue& r) { return int(r.getNr()); });
    defDual(resCls, "get_chain", "getChain", [](const Residue& r) { return std::string(r.getChain().data()); });
    defDual(resCls, "get_type", "getType", [](const Residue& r) -> py::object {
        return r.getType() ? py::cast(Root::Ref<ResidueType>(r.getType())) : py::none();
    });
    defDual(resCls, "get_system", "getSystem", [](const Residue& r) -> py::object {
        return r.getSystem() ? py::cast(Root::Ref<SpinSystem>(r.getSystem())) : py::none();
    });
    defDual(resCls, "get_pred", "getPred", [](const Residue& r) -> py::object {
        return r.getPred() ? py::cast(Root::Ref<Residue>(r.getPred())) : py::none();
    });
    defDual(resCls, "get_succ", "getSucc", [](const Residue& r) -> py::object {
        return r.getSucc() ? py::cast(Root::Ref<Residue>(r.getSucc())) : py::none();
    });
    defDual(resCls, "get_value", "getValue", [](const Residue& r, const std::string& atomName) -> py::object {
        QByteArray b = toLatin1(atomName);
        DisPar dp = r.getDisPar(b.constData());
        if (dp.isValid())
            return py::make_tuple(py::float_(double(dp.d_mean)), py::float_(double(dp.d_dev)));
        return py::none();
    }, py::arg("atom"));

    // --- Spec::SpinLink ---
    py::class_<SpinLink, Root::Object, Root::Ref<SpinLink>> slCls(m, "SpinLink");
    defDual(slCls, "get_left", "getLeft", [](const SpinLink& sl) { return int(sl.getLhs()); });
    defDual(slCls, "get_right", "getRight", [](const SpinLink& sl) { return int(sl.getRhs()); });
    defDual(slCls, "get_rating", "getRating", [](const SpinLink& sl, Spectrum* spec) {
        return double(sl.getRating(spec));
    }, py::arg("spectrum") = py::none());
    defDual(slCls, "get_code", "getCode", [](const SpinLink& sl, Spectrum* spec) {
        return int(sl.getCode(spec));
    }, py::arg("spectrum") = py::none());
    defDual(slCls, "is_visible", "isVisible", [](const SpinLink& sl, Spectrum* spec) {
        return sl.isVisible(spec);
    }, py::arg("spectrum") = py::none());
    defDual(slCls, "get_params", "getParams", [](const SpinLink& sl, Spectrum* spec) {
        const SpinLink::Alias& ali = sl.getAlias(spec);
        return py::make_tuple(double(ali.d_rating), int(ali.d_code), bool(ali.d_visible));
    }, py::arg("spectrum") = py::none());

    // --- Spec::Spin ---
    py::class_<Spin, Root::Object, Root::Ref<Spin>> spinCls(m, "Spin");
    defDual(spinCls, "get_id", "getId", [](const Spin& s) { return int(s.getId()); });
    defDual(spinCls, "get_atom_type", "getAtomType", [](const Spin& s) {
        return std::string(s.getAtom().getAtomLabel());
    });
    defDual(spinCls, "get_isotope", "getIsotope", [](const Spin& s) {
        return std::string(s.getAtom().getIsoLabel());
    });
    defDual(spinCls, "get_label", "getLabel", [](const Spin& s) {
        return std::string(s.getLabel().data());
    });
    defDual(spinCls, "get_shift", "getShift", [](const Spin& s, Spectrum* spec) {
        return double(s.getShift(spec));
    }, py::arg("spectrum") = py::none());
    defDual(spinCls, "get_shifts", "getShifts", [](const Spin& s) {
        py::dict d;
        for (const auto& kv : s.getShifts())
            d[py::int_(int(kv.first))] = py::float_(double(kv.second));
        return d;
    });
    defDual(spinCls, "get_system", "getSystem", [](const Spin& s) -> py::object {
        return s.getSystem() ? py::cast(Root::Ref<SpinSystem>(s.getSystem())) : py::none();
    });
    defDual(spinCls, "get_links", "getLinks", [](const Spin& s) {
        py::list out;
        for (SpinLink* sl : s.getLinks())
            out.append(py::cast(Root::Ref<SpinLink>(sl)));
        return out;
    });
    defDual(spinCls, "get_link", "getLink", [](const Spin& s, Spin* other) -> py::object {
        if (!other)
            return py::none();
        SpinLink* sl = s.findLink(other);
        return sl ? py::cast(Root::Ref<SpinLink>(sl)) : py::none();
    }, py::arg("other"));
    defDual(spinCls, "get_location", "getLocation", [](const Spin& s) -> py::object {
        const Location* loc = s.getLoc();
        if (loc)
            return py::make_tuple(py::float_(double(loc->d_pos[DimX])),
                                  py::float_(double(loc->d_pos[DimY])),
                                  py::float_(double(loc->d_pos[DimZ])),
                                  py::float_(double(loc->d_dev)));
        return py::none();
    });

    // --- Spec::SpinSystem ---
    py::class_<SpinSystem, Root::Object, Root::Ref<SpinSystem>> ssCls(m, "SpinSystem");
    defDual(ssCls, "get_id", "getId", [](const SpinSystem& ss) { return int(ss.getId()); });
    defDual(ssCls, "get_system_type", "getSystemType", [](const SpinSystem& ss) -> py::object {
        return ss.getSysType() ? py::cast(Root::Ref<SystemType>(ss.getSysType())) : py::none();
    });
    defDual(ssCls, "get_pred", "getPred", [](const SpinSystem& ss) -> py::object {
        return ss.getPred() ? py::cast(Root::Ref<SpinSystem>(ss.getPred())) : py::none();
    });
    defDual(ssCls, "get_succ", "getSucc", [](const SpinSystem& ss) -> py::object {
        return ss.getSucc() ? py::cast(Root::Ref<SpinSystem>(ss.getSucc())) : py::none();
    });
    defDual(ssCls, "get_residue", "getResidue", [](const SpinSystem& ss) -> py::object {
        return ss.getAssig() ? py::cast(Root::Ref<Residue>(ss.getAssig())) : py::none();
    });
    defDual(ssCls, "get_spins", "getSpins", [](const SpinSystem& ss) {
        py::dict d;
        for (const auto& sp : ss.getSpins())
            d[py::int_(int(sp->getId()))] = py::cast(sp);
        return d;
    });
    defDual(ssCls, "is_acceptable", "isAcceptable", [](const SpinSystem& ss, py::object labelObj) {
        SpinLabel l;
        if (!labelObj.is_none()) {
            QByteArray b = pyToLatin1(labelObj);
            if (!SpinLabel::parse(b.constData(), l))
                throw std::invalid_argument("Invalid spin label syntax");
        }
        return ss.isAcceptable(l);
    }, py::arg("label") = py::none());
    defDual(ssCls, "get_candidates", "getCandidates", [](const SpinSystem& ss) {
        py::list out;
        for (const auto& rt : ss.getCands())
            out.append(py::cast(rt));
        return out;
    });
}

} // namespace Py
