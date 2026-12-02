/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * pybind11 bindings for Root::Object, Spec::Record, Spec::Repository,
 * Spec::NmrExperiment, and Spec::EasyProtonList.
 */

#include <PySpec/PySpec.h>
#include <PyScript/PyEngine.h>

#include <Root/Object.h>
#include <Spec/ObjectBase.h>
#include <Spec/Repository.h>
#include <Spec/Project.h>
#include <Spec/SpectrumType.h>
#include <Spec/ResidueType.h>
#include <Spec/SpinSystem.h>
#include <Spec/NmrExperiment.h>
#include <Spec/EasyProtonList.h>

#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>

namespace Py
{
using namespace Spec;

static py::object fieldValueToPy(const Root::Any& v)
{
    if (v.isNull())
        return py::none();
    if (v.isString())
        return py::str(v.getCStr() ? v.getCStr() : "");
    if (v.getType() == Root::Any::Char || v.getType() == Root::Any::UChar) {
        char buf[2] = { v.getChar(), '\0' };
        return py::str(buf);
    }
    if (v.isBoolean())
        return py::bool_(v.getBoolean());
    if (v.isInteger())
        return py::int_(v.getLong());
    if (v.isReal())
        return py::float_(v.getDouble());
    if (v.isOid()) {
        Repository* rep = Engine::inst() ? Engine::inst()->getRepository() : nullptr;
        if (rep) {
            Record* o = rep->getBase()->getObject(v.getOid());
            if (o)
                return py::cast(Root::Ref<Record>(o));
        }
        return py::none();
    }
    return py::str(v.getCStr() ? v.getCStr() : "");
}

static void setObjectAttr(Root::Object& obj, const std::string& field, py::object val)
{
    QByteArray fb = toLatin1(field);
    Root::SymbolString fld(fb.constData());
    if (obj.getFieldInfo(fld) == Root::Object::ReadOnlyField)
        throw std::runtime_error("Try to write read only field: " + field);
    Root::Any v;
    if (!val.is_none()) {
        if (py::isinstance<py::bool_>(val)) {
            v.setBoolean(val.cast<bool>());
        } else if (py::isinstance<py::int_>(val)) {
            v.setLong(static_cast<Root::Long>(val.cast<long long>()));
        } else if (py::isinstance<py::float_>(val)) {
            double n = val.cast<double>();
            double t = 0.0;
            if (std::modf(n, &t) == 0.0)
                v.setLong(static_cast<Root::Long>(n));
            else if (static_cast<double>(static_cast<float>(n)) == n)
                v.setFloat(static_cast<float>(n));
            else
                v.setDouble(n);
        } else if (py::isinstance<py::str>(val)) {
            QByteArray sb = pyToLatin1(val);
            if (sb.contains('\n'))
                v.setMemo(sb.constData());
            else if (sb.size() == 1)
                v.setChar(sb[0]);
            else
                v.setCStr(sb.constData());
        } else if (py::isinstance<Record>(val)) {
            Record* rec = val.cast<Record*>();
            if (rec)
                v.setOid(rec->getId());
        } else {
            throw std::invalid_argument("Value cannot be used as CARA attribute");
        }
    }
    obj.setFieldValue(fld, v);
}

void bindObjectAndRepo(py::module_& m)
{
    // --- Root::Object ---
    py::class_<Root::Object, Root::Ref<Root::Object>> objCls(m, "Object");
    defDual(objCls, "get_instance_name", "getInstanceName", [](const Root::Object& o) {
        return std::string(o.getInstanceName().constData());
    });
    defDual(objCls, "set_attr", "setAttr", &setObjectAttr,
            py::arg("name"), py::arg("value") = py::none());
    defDual(objCls, "get_attr", "getAttr", [](const Root::Object& o, const std::string& field) {
        QByteArray fb = toLatin1(field);
        return fieldValueToPy(o.getFieldValues().getFieldValue(Root::SymbolString(fb.constData())));
    }, py::arg("name"));
    defDual(objCls, "get_attrs", "getAttrs", [](const Root::Object& o) {
        py::dict d;
        Root::Object::FieldValues fv = o.getFieldValues();
        for (auto it = fv.begin(); it != fv.end(); ++it) {
            d[py::str(it->first.data())] = fieldValueToPy(it->second);
        }
        return d;
    });
    // Pythonic dict-like attribute access
    objCls.def("__getitem__", [](const Root::Object& o, const std::string& field) {
        QByteArray fb = toLatin1(field);
        return fieldValueToPy(o.getFieldValues().getFieldValue(Root::SymbolString(fb.constData())));
    });
    objCls.def("__setitem__", &setObjectAttr);
    objCls.def("__repr__", [](const Root::Object& o) {
        return std::string("<cara.") + o.getInstanceName().constData() + ">";
    });

    // --- Spec::Record ---
    py::class_<Record, Root::Object, Root::Ref<Record>> recCls(m, "Record");
    defDual(recCls, "get_id", "getId", [](const Record& r) { return int(r.getId()); });

    // --- Spec::Repository ---
    py::class_<Repository, Root::Object, Root::Ref<Repository>> repoCls(m, "Repository");
    defDual(repoCls, "get_author", "getAuthor", [](const Repository& r) {
        return std::string(r.getAuthor() ? r.getAuthor() : "");
    });
    defDual(repoCls, "get_file_path", "getFilePath", [](const Repository& r) {
        return std::string(r.getFilePath() ? r.getFilePath() : "");
    });
    defDual(repoCls, "get_script", "getScript", [](const Repository& r, const std::string& name) -> py::object {
        QByteArray nb = toLatin1(name);
        Script* s = r.getScript(nb.constData());
        if (!s)
            return py::none();
        return py::str(s->getCode() ? s->getCode() : "");
    }, py::arg("name"));
    defDual(repoCls, "get_script_names", "getScriptNames", [](const Repository& r) {
        py::list out;
        for (const auto& kv : r.getScripts())
            out.append(py::str(kv.first.data()));
        return out;
    });
    defDual(repoCls, "get_projects", "getProjects", [](const Repository& r) {
        py::dict d;
        for (const auto& kv : r.getProjects())
            d[py::str(kv.first.data())] = py::cast(kv.second);
        return d;
    });
    defDual(repoCls, "get_project", "getProject", [](const Repository& r, py::object nameObj) -> py::object {
        if (nameObj.is_none()) {
            if (r.getProjects().size() == 1)
                return py::cast(r.getProjects().begin()->second);
            return py::none();
        }
        QByteArray nb = pyToLatin1(nameObj);
        auto it = r.getProjects().find(nb.constData());
        if (it == r.getProjects().end())
            return py::none();
        return py::cast(it->second);
    }, py::arg("name") = py::none());
    defDual(repoCls, "create_project", "createProject", [](Repository& r, const std::string& name) {
        QByteArray nb = toLatin1(name);
        Root::Ref<Project> pro = new Project(&r, nb.constData());
        r.addProject(pro);
        return pro;
    }, py::arg("name"));
    defDual(repoCls, "get_residue_types", "getResidueTypes", [](const Repository& r) {
        py::dict d;
        for (const auto& kv : r.getResidueTypes())
            d[py::str(kv.first.data())] = py::cast(kv.second);
        return d;
    });
    defDual(repoCls, "get_residue_type", "getResidueType", [](const Repository& r, const std::string& name) -> py::object {
        QByteArray nb = toLatin1(name);
        auto it = r.getResidueTypes().find(nb.constData());
        if (it == r.getResidueTypes().end())
            return py::none();
        return py::cast(it->second);
    }, py::arg("name"));
    defDual(repoCls, "create_residue_type", "createResidueType",
            [](Repository& r, const std::string& fullName, const std::string& shortName, const std::string& letter) {
        QByteArray fn = toLatin1(fullName), sn = toLatin1(shortName), lt = toLatin1(letter);
        Root::Ref<ResidueType> rt = r.addResidueType(fn.constData(), sn.constData(), lt.constData());
        if (rt.isNull())
            throw std::invalid_argument("Invalid arguments (empty or not unique)");
        return rt;
    }, py::arg("name"), py::arg("short_name"), py::arg("letter"));
    defDual(repoCls, "remove_residue_type", "removeResidueType", [](Repository& r, ResidueType* rt) {
        if (!rt || !r.remove(rt))
            throw std::runtime_error("Cannot remove residue type since it is in use");
    }, py::arg("residue_type"));
    defDual(repoCls, "get_spectrum_types", "getSpectrumTypes", [](const Repository& r) {
        py::dict d;
        for (const auto& kv : r.getSpecTypes())
            d[py::str(kv.first.data())] = py::cast(kv.second);
        return d;
    });
    defDual(repoCls, "get_spectrum_type", "getSpectrumType", [](const Repository& r, const std::string& name) -> py::object {
        QByteArray nb = toLatin1(name);
        auto it = r.getSpecTypes().find(nb.constData());
        if (it == r.getSpecTypes().end())
            return py::none();
        return py::cast(it->second);
    }, py::arg("name"));
    defDual(repoCls, "get_system_types", "getSystemTypes", [](const Repository& r) {
        py::dict d;
        for (const auto& kv : r.getSystemTypes())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(repoCls, "create_record", "createRecord", [](Repository& r) {
        return Root::Ref<Record>(r.getBase()->createObject());
    });
    defDual(repoCls, "get_record", "getRecord", [](const Repository& r, int oid) -> py::object {
        Record* o = r.getBase()->getObject(oid);
        return o ? py::cast(Root::Ref<Record>(o)) : py::none();
    }, py::arg("id"));
    defDual(repoCls, "remove_record", "removeRecord", [](Repository& r, Record* rec) {
        if (rec)
            r.getBase()->removeObject(rec);
    }, py::arg("record"));
    defDual(repoCls, "get_records", "getRecords", [](const Repository& r) {
        py::dict d;
        for (const auto& kv : r.getBase()->getBase())
            d[py::int_(int(kv.first))] = py::cast(kv.second);
        return d;
    });
    defDual(repoCls, "get_experiment", "getExperiment",
            [](const Repository& r, SpectrumType* st, ResidueType* rt) {
        return Root::Ref<NmrExperiment>(r.getTypes()->inferExperiment4(st, rt));
    }, py::arg("spectrum_type") = py::none(),
       py::arg("residue_type") = py::none());
    repoCls.def("touch", [](Repository& r) { r.touch(); });
    repoCls.def("save", [](Repository& r, py::object pathObj) {
        QByteArray fn = pathObj.is_none() ? QByteArray(r.getFilePath()) : pyToLatin1(pathObj);
        if (fn.isEmpty())
            throw std::runtime_error("Don't know where to save the repository");
        const auto& cb = getRepositorySaveCallback();
        if (cb) {
            cb(&r, fn);
        } else {
            py::gil_scoped_release release;
            r.saveToFile(fn.constData());
        }
    }, py::arg("path") = py::none());
    repoCls.def("open", [](Repository& r, const std::string& path) {
        QByteArray fn = toLatin1(path);
        if (fn.isEmpty())
            throw std::invalid_argument("Invalid file name");
        {
            py::gil_scoped_release release;
            r.reload(fn.constData(), false);
        }
        if (Engine::inst())
            Engine::inst()->convertRepositoryLuaScripts(&r);
    }, py::arg("path"));
    defDual(repoCls, "new_repository", "new", [](Repository& r, py::object tplObj) {
        if (tplObj.is_none()) {
            r.reloadEmpty();
        } else {
            QByteArray fn = pyToLatin1(tplObj);
            if (fn.isEmpty())
                throw std::invalid_argument("Invalid template name");
            {
                py::gil_scoped_release release;
                r.reload(fn.constData(), true);
            }
            if (Engine::inst())
                Engine::inst()->convertRepositoryLuaScripts(&r);
        }
    }, py::arg("template_path") = py::none());

    // --- Spec::NmrExperiment ---
    py::class_<NmrExperiment, Root::Object, Root::Ref<NmrExperiment>> expCls(m, "Experiment");
    defDual(expCls, "to_string", "toString", [](const NmrExperiment& e) {
        std::ostringstream out;
        e.printTable(out);
        return out.str();
    });
    expCls.def("__str__", [](const NmrExperiment& e) {
        std::ostringstream out;
        e.printTable(out);
        return out.str();
    });
    defDual(expCls, "get_count", "getCount", [](const NmrExperiment& e) {
        return int(e.getTable().size());
    });
    expCls.def("__len__", [](const NmrExperiment& e) { return int(e.getTable().size()); });
    defDual(expCls, "get_path", "getPath", [](const NmrExperiment& e, int idx1) {
        int id = idx1 - 1;
        if (id < 0 || id >= int(e.getTable().size()))
            throw std::out_of_range("Index out of valid range");
        auto it = e.getTable().d_table.begin();
        std::advance(it, id);
        py::list out;
        for (int j = 0; j < e.getTable().getDimCount(); ++j)
            out.append(py::str((*it)[j].data()));
        return out;
    }, py::arg("index"));
    defDual(expCls, "set_residue_type", "setResidueType", [](NmrExperiment& e, ResidueType* rt) {
        if (e.fromPool())
            throw std::runtime_error("Cannot change pooled object");
        e.setResiType(rt);
    }, py::arg("residue_type"));
    defDual(expCls, "set_spectrum_type", "setSpectrumType", [](NmrExperiment& e, SpectrumType* st) {
        if (e.fromPool())
            throw std::runtime_error("Cannot change pooled object");
        e.setSpecType(st);
    }, py::arg("spectrum_type"));
    defDual(expCls, "get_residue_type", "getResidueType", [](const NmrExperiment& e) -> py::object {
        return e.getResiType() ? py::cast(Root::Ref<ResidueType>(e.getResiType())) : py::none();
    });
    defDual(expCls, "get_spectrum_type", "getSpectrumType", [](const NmrExperiment& e) -> py::object {
        return e.getSpecType() ? py::cast(Root::Ref<SpectrumType>(e.getSpecType())) : py::none();
    });

    // --- Spec::EasyProtonList ---
    py::class_<EasyProtonList, Root::Object, Root::Ref<EasyProtonList>> plCls(m, "ProtonList");
    defDual(plCls, "get_count", "getCount", [](const EasyProtonList& pl) { return int(pl.getCount()); });
    plCls.def("__len__", [](const EasyProtonList& pl) { return int(pl.getCount()); });
    defDual(plCls, "is_valid", "isValid", [](const EasyProtonList& pl, py::object idx1Obj) {
        int i = pyToInt(idx1Obj) - 1;
        if (i < 0 || i >= int(pl.getCount()))
            throw std::out_of_range("Index out of valid range");
        return pl.getAtom(i).isValid();
    }, py::arg("index"));
    defDual(plCls, "get_atom", "getAtom", [](const EasyProtonList& pl, py::object idx1Obj) {
        int i = pyToInt(idx1Obj) - 1;
        if (i < 0 || i >= int(pl.getCount()))
            throw std::out_of_range("Index out of valid range");
        const EasyProtonList::Atom& a = pl.getAtom(i);
        return py::make_tuple(int(a.d_spin), double(a.d_shift), std::string(a.d_label.data()), int(a.d_sys));
    }, py::arg("index"));
    defDual(plCls, "set_atom", "setAtom", [](EasyProtonList& pl, py::object idx1Obj, py::object spinIdObj, py::object shiftObj,
                                             py::object labelObj, py::object sysIdObj) {
        int i = pyToInt(idx1Obj) - 1;
        if (i < 0 || i >= int(pl.getCount()))
            throw std::out_of_range("Index out of valid range");
        EasyProtonList::Atom a;
        a.d_spin = pyToInt(spinIdObj);
        a.d_shift = static_cast<PPM>(pyToDouble(shiftObj));
        a.d_label = pyToLatin1(labelObj).constData();
        a.d_sys = pyToInt(sysIdObj);
        pl.setAtom(i, a);
    }, py::arg("index"), py::arg("spin_id"), py::arg("shift"), py::arg("label"), py::arg("sys_id"));
    defDual(plCls, "save_to_file", "saveToFile", [](EasyProtonList& pl, const std::string& path) {
        QByteArray p = toLatin1(path);
        py::gil_scoped_release release;
        pl.writeToFile(p.constData());
    }, py::arg("path"));
}

} // namespace Py
