/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * pybind11 bindings for Spec::Buffer (with zero-copy NumPy buffer protocol),
 * Spec::SpectrumType, Spec::BioSample, and Spec::Spectrum.
 */

#include <PySpec/PySpec.h>

#include <Spec/Buffer.h>
#include <Spec/Scale.h>
#include <Spec/MemSpectrum.h>
#include <Spec/CaraSpectrum.h>
#include <Spec/EasySpectrum.h>
#include <Spec/EasyNumber.h>
#include <Spec/Spectrum.h>
#include <Spec/SpectrumPeer.h>
#include <Spec/SpectrumType.h>
#include <Spec/BioSample.h>
#include <Spec/SpecRotator.h>
#include <Spec/SpecProjector.h>

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace Py
{
using namespace Spec;

static int checkDim1(int d, int dimCount)
{
    if (d < 1 || d > dimCount)
        throw std::out_of_range("Dimension out of range");
    return d - 1;
}

static const char* s_caraKinds[] = {
    "Comp8",
    "Uncomp8",
    "Uncomp16",
    "Uncomp32",
    "Comp8Gauss",
    "Comp8Adapt"
};

static int nameToCaraKind(const std::string& kind)
{
    for (int i = 0; i <= int(CaraSpectrum::CompU8Adapt); ++i) {
        if (kind == s_caraKinds[i])
            return i;
    }
    return -1;
}

// Helper to extract a 1-based or 0-based numeric list/dict (Lua tables are 1-based dicts or Python lists)
static std::vector<double> extractNumberSeq(py::handle obj, int expectedLen, const char* argDesc)
{
    std::vector<double> out;
    out.reserve(expectedLen);
    if (py::isinstance<py::dict>(obj)) {
        py::dict d = py::reinterpret_borrow<py::dict>(obj);
        for (int i = 1; i <= expectedLen; ++i) {
            py::int_ k(i);
            if (!d.contains(k))
                throw std::invalid_argument(std::string("Missing key ") + std::to_string(i) + " in " + argDesc);
            out.push_back(d[k].cast<double>());
        }
    } else if (py::isinstance<py::sequence>(obj) && !py::isinstance<py::str>(obj)) {
        py::sequence seq = py::reinterpret_borrow<py::sequence>(obj);
        if (int(seq.size()) < expectedLen)
            throw std::invalid_argument(std::string("Sequence too short for ") + argDesc);
        for (int i = 0; i < expectedLen; ++i)
            out.push_back(seq[i].cast<double>());
    } else {
        throw std::invalid_argument(std::string("Expected list/tuple/dict for ") + argDesc);
    }
    return out;
}

void bindBufferAndSpectrum(py::module_& m)
{
    // --- Spec::Buffer (value type with zero-copy PEP 3118 buffer protocol!) ---
    py::class_<Buffer> bufCls(m, "Buffer", py::buffer_protocol());

    bufCls.def(py::init<>());
    defDual(m, "create_buffer_1d", "createBuffer1d",
            [](int nx, double ppm0, double ppmN, const std::string& iso) {
        AtomType::Isotope at = AtomType::parseLabel(toLatin1(iso).constData());
        if (at == AtomType::None)
            throw std::invalid_argument("Invalid isotope: " + iso);
        Buffer b;
        ScaleVector sv(1);
        sv[0] = Scale(static_cast<PPM>(ppm0), static_cast<PPM>(ppmN), AtomType(at), Scale::Unfolded, nx);
        b.resize(sv);
        return b;
    }, py::arg("nx"), py::arg("ppm0"), py::arg("ppmN"), py::arg("isotope") = std::string("1H"));
    defDual(m, "create_buffer_2d", "createBuffer2d",
            [](int nx, int ny,
               double ppmX0, double ppmXN, const std::string& isoX,
               double ppmY0, double ppmYN, const std::string& isoY) {
        AtomType::Isotope ax = AtomType::parseLabel(toLatin1(isoX).constData());
        AtomType::Isotope ay = AtomType::parseLabel(toLatin1(isoY).constData());
        if (ax == AtomType::None || ay == AtomType::None)
            throw std::invalid_argument("Invalid isotope");
        Buffer b;
        ScaleVector sv(2);
        sv[0] = Scale(static_cast<PPM>(ppmX0), static_cast<PPM>(ppmXN), AtomType(ax), Scale::Unfolded, nx);
        sv[1] = Scale(static_cast<PPM>(ppmY0), static_cast<PPM>(ppmYN), AtomType(ay), Scale::Unfolded, ny);
        b.resize(sv);
        return b;
    }, py::arg("nx"), py::arg("ny"),
       py::arg("ppm_x0"), py::arg("ppm_xn"), py::arg("iso_x") = std::string("1H"),
       py::arg("ppm_y0"), py::arg("ppm_yn"), py::arg("iso_y") = std::string("15N"));

    // Zero-copy NumPy / memoryview buffer protocol directly over Buffer's float array
    bufCls.def_buffer([](Buffer& b) -> py::buffer_info {
        const int ndim = b.getDimCount();
        std::vector<py::ssize_t> shape(ndim);
        std::vector<py::ssize_t> strides(ndim);
        py::ssize_t stride = static_cast<py::ssize_t>(sizeof(Amplitude));
        for (int d = 0; d < ndim; ++d) {
            shape[d] = static_cast<py::ssize_t>(b.getExtension()[d]);
            strides[d] = stride;
            stride *= shape[d];
        }
        Amplitude* ptr = b.getCellCount() > 0 ? const_cast<Amplitude*>(b.getRawData().data()) : nullptr;
        return py::buffer_info(
            ptr,
            sizeof(Amplitude),
            py::format_descriptor<Amplitude>::format(),
            ndim,
            shape,
            strides
        );
    });

    bufCls.def("clone", [](const Buffer& b) { return Buffer(b); });
    defDual(bufCls, "get_dim_count", "getDimCount", [](const Buffer& b) { return int(b.getDimCount()); });
    defDual(bufCls, "get_atom_type", "getAtomType", [](const Buffer& b, int dim) {
        return std::string(b.getScale(checkDim1(dim, b.getDimCount())).getColor().getAtomLabel());
    }, py::arg("dim"));
    defDual(bufCls, "get_isotope", "getIsotope", [](const Buffer& b, int dim) {
        return std::string(b.getScale(checkDim1(dim, b.getDimCount())).getColor().getIsoLabel());
    }, py::arg("dim"));
    defDual(bufCls, "get_ppm_range", "getPpmRange", [](const Buffer& b, int dim) {
        const Scale& s = b.getScale(checkDim1(dim, b.getDimCount()));
        return py::make_tuple(double(s.getIdx0()), double(s.getIdxN()));
    }, py::arg("dim"));
    defDual(bufCls, "get_folding", "getFolding", [](const Buffer& b, int dim) {
        return std::string(Scale::getFoldingName(b.getScale(checkDim1(dim, b.getDimCount())).getFolding()));
    }, py::arg("dim"));
    defDual(bufCls, "get_sample_count", "getSampleCount", [](const Buffer& b, int dim) {
        return int(b.getScale(checkDim1(dim, b.getDimCount())).getSampleCount());
    }, py::arg("dim"));
    defDual(bufCls, "get_index", "getIndex", [](const Buffer& b, py::object dimObj, py::object ppmObj) {
        return int(b.getScale(checkDim1(pyToInt(dimObj), b.getDimCount())).getIndex(static_cast<PPM>(pyToDouble(ppmObj)))) + 1;
    }, py::arg("dim"), py::arg("ppm"));
    defDual(bufCls, "get_freq", "getFreq", [](const Buffer& b, py::object dimObj, py::object idx1Obj) {
        return double(b.getScale(checkDim1(pyToInt(dimObj), b.getDimCount())).getFreq(static_cast<float>(pyToDouble(idx1Obj) - 1.0)));
    }, py::arg("dim"), py::arg("index"));
    defDual(bufCls, "get_at", "getAt", [](const Buffer& b, py::args args) {
        const int dim = b.getDimCount();
        if (int(args.size()) != dim)
            throw std::invalid_argument("Expected " + std::to_string(dim) + " index arguments");
        Point p;
        p.assign(dim, 0);
        for (int d = 0; d < dim; ++d)
            p[d] = pyToInt(args[d]) - 1;
        return double(b.getAt(p));
    });
    defDual(bufCls, "set_at", "setAt", [](Buffer& b, py::args args) {
        const int dim = b.getDimCount();
        if (int(args.size()) != dim + 1)
            throw std::invalid_argument("Expected " + std::to_string(dim + 1) + " arguments");
        Point p;
        p.assign(dim, 0);
        for (int d = 0; d < dim; ++d)
            p[d] = pyToInt(args[d]) - 1;
        b.setAt(p, static_cast<Amplitude>(pyToDouble(args[dim])));
    });
    defDual(bufCls, "get_at_ppm", "getAtPpm", [](const Buffer& b, py::args args) {
        const int dim = b.getDimCount();
        if (int(args.size()) != dim)
            throw std::invalid_argument("Expected " + std::to_string(dim) + " ppm arguments");
        if (dim == 2)
            return double(b.getAtPpm(static_cast<PPM>(pyToDouble(args[0])), static_cast<PPM>(pyToDouble(args[1]))));
        if (dim == 1)
            return double(b.getAtPpm(static_cast<PPM>(pyToDouble(args[0]))));
        throw std::runtime_error("Only 1D or 2D buffers support get_at_ppm");
    });
    bufCls.def("resample", [](Buffer& b, int nx, int ny) {
        py::gil_scoped_release release;
        Extension e(nx, ny);
        b.resample(e);
    }, py::arg("nx"), py::arg("ny"));
    defDual(bufCls, "get_correlation", "getCorrelation", [](const Buffer& a, const Buffer& b) {
        if (a.getDimCount() > 2 || b.getDimCount() != a.getDimCount())
            throw std::invalid_argument("Buffers must be 1D/2D with matching dimensions");
        Buffer res;
        {
            py::gil_scoped_release release;
            Buffer::calculate(Buffer::Correlate, res, a, b);
        }
        return res;
    }, py::arg("other"));
    defDual(bufCls, "get_convolution", "getConvolution", [](const Buffer& a, const Buffer& b) {
        if (a.getDimCount() > 2 || b.getDimCount() != a.getDimCount())
            throw std::invalid_argument("Buffers must be 1D/2D with matching dimensions");
        Buffer res;
        {
            py::gil_scoped_release release;
            Buffer::calculate(Buffer::Convolute, res, a, b);
        }
        return res;
    }, py::arg("other"));
    bufCls.def("calculate", [](const Buffer& a, const Buffer& b, int op) {
        Buffer res;
        {
            py::gil_scoped_release release;
            Buffer::calculate(static_cast<Buffer::Operation>(op), res, a, b);
        }
        return res;
    }, py::arg("other"), py::arg("op"));
    defDual(bufCls, "save_to_file", "saveToFile",
            [](const Buffer& b, const std::string& name, const std::string& kind,
               py::object pMaxObj, py::object nMaxObj) {
        bool customMax = !pMaxObj.is_none() && !nMaxObj.is_none();
        Amplitude cp = customMax ? pMaxObj.cast<Amplitude>() : 0.0f;
        Amplitude cn = customMax ? nMaxObj.cast<Amplitude>() : 0.0f;
        QString qName = QString::fromUtf8(name.c_str());
        int kindIdx = nameToCaraKind(kind);

        py::gil_scoped_release release;
        Root::Ref<MemSpectrum> spec = new MemSpectrum(b);
        Spectrum::Levels l = spec->getLevels(false);
        if (kindIdx != -1) {
            Amplitude porig = l.d_pMax, norig = l.d_nMax;
            if (customMax) {
                l.d_pMax = cp;
                l.d_nMax = cn;
            }
            if (!qName.endsWith(".nmr"))
                qName += ".nmr";
            CaraSpectrum::writeToFile(qName.toLocal8Bit().constData(), spec, l, porig, norig,
                                      static_cast<CaraSpectrum::Kind>(kindIdx));
        } else if (kind == "XEASY") {
            double amax = std::max(double(l.d_pMax), double(-l.d_nMax));
            double factor = (amax > EasyNumber::s_max) ? (double(EasyNumber::s_max) / amax) : 1.0;
            Root::Extension ext;
            ext.assign(spec->getDimCount(), 1);
            for (int i = 0; i < ext.size(); ++i) {
                double lv = std::log(double(spec->getScale(i).getSampleCount())) / std::log(2.0);
                ext[i] = static_cast<Root::Index>(std::pow(2.0, std::floor(std::log(lv) / std::log(2.0))));
            }
            if (!qName.endsWith(".param"))
                qName += ".param";
            EasySpectrum::writeParamFile(qName.toLocal8Bit().constData(), spec, ext);
            qName = qName.left(qName.lastIndexOf("PARAM", -1, Qt::CaseInsensitive)) + "16";
            EasySpectrum::writeToFile(qName.toLocal8Bit().constData(), spec, factor, ext);
        } else {
            throw std::invalid_argument("Invalid spectrum format: " + kind);
        }
    }, py::arg("path"), py::arg("kind") = std::string("XEASY"),
       py::arg("pmax") = py::none(), py::arg("nmax") = py::none());

    // --- Spec::SpectrumType ---
    py::class_<SpectrumType, Root::Object, Root::Ref<SpectrumType>> stCls(m, "SpectrumType");
    defDual(stCls, "get_name", "getName", [](const SpectrumType& st) {
        return std::string(st.getName().data());
    });
    defDual(stCls, "get_dim_count", "getDimCount", [](const SpectrumType& st) {
        return int(st.getDimCount());
    });
    defDual(stCls, "get_dim_name", "getDimName", [](const SpectrumType& st, int dim) {
        return std::string(st.getName(checkDim1(dim, st.getDimCount())).data());
    }, py::arg("dim"));
    defDual(stCls, "get_atom_type", "getAtomType", [](const SpectrumType& st, int dim) {
        return std::string(st.getColor(checkDim1(dim, st.getDimCount())).getAtomLabel());
    }, py::arg("dim"));
    defDual(stCls, "get_isotope", "getIsotope", [](const SpectrumType& st, int dim) {
        return std::string(st.getColor(checkDim1(dim, st.getDimCount())).getIsoLabel());
    }, py::arg("dim"));
    defDual(stCls, "get_key_label", "getKeyLabel", [](const SpectrumType& st, int dim) {
        return std::string(st.getKeyLabel(checkDim1(dim, st.getDimCount())).data());
    }, py::arg("dim"));
    defDual(stCls, "get_labels", "getLabels", [](const SpectrumType& st, int dim) {
        const SpinLabelSet& sm = st.getLabels(checkDim1(dim, st.getDimCount()));
        py::list out;
        for (const auto& lbl : sm)
            out.append(py::str(lbl.data()));
        return out;
    }, py::arg("dim"));
    defDual(stCls, "is_noesy", "isNoesy", [](const SpectrumType& st, py::object d1, py::object d2) {
        if (d1.is_none())
            return st.hasNoesy();
        int x = checkDim1(d1.cast<int>(), st.getDimCount());
        if (d2.is_none())
            return st.isNoesy(x);
        int y = checkDim1(d2.cast<int>(), st.getDimCount());
        return st.isNoesy(x, y);
    }, py::arg("dim1") = py::none(), py::arg("dim2") = py::none());
    defDual(stCls, "get_step_count", "getStepCount", [](const SpectrumType& st) {
        return int(st.getProc().size());
    });
    defDual(stCls, "get_step_nr", "getStepNr", [](const SpectrumType& st, int dim) {
        return int(st.getStepNr(checkDim1(dim, st.getDimCount()))) + 1;
    }, py::arg("dim"));
    defDual(stCls, "get_step", "getStep", [](const SpectrumType& st, int idx1) {
        int i = idx1 - 1;
        if (i < 0 || i >= int(st.getProc().size()))
            throw std::out_of_range("Step index out of range");
        const SpectrumType::Step& s = st.getProc()[i];
        py::dict d;
        d["atom"] = py::str(s.d_atom.getIsoLabel());
        d["hops"] = py::int_(int(s.d_hops));
        d["repeat"] = py::bool_(s.d_repeat);
        if (s.d_range.isValid()) {
            d["mean"] = py::float_(double(s.d_range.d_mean));
            d["dev"] = py::float_(double(s.d_range.d_dev));
        } else {
            d["mean"] = py::none();
            d["dev"] = py::none();
        }
        d["dim"] = (s.d_dim >= 0) ? py::object(py::int_(int(s.d_dim) + 1)) : py::none();
        d["name"] = py::str(s.d_text.data());
        return d;
    }, py::arg("index"));

    // --- Spec::BioSample ---
    py::class_<BioSample, Root::Object, Root::Ref<BioSample>> sampCls(m, "BioSample");
    m.attr("Sample") = sampCls;
    defDual(sampCls, "get_name", "getName", [](const BioSample& s) {
        return std::string(s.getName() ? s.getName() : "");
    });
    defDual(sampCls, "get_id", "getId", [](const BioSample& s) { return int(s.getId()); });
    defDual(sampCls, "get_schema", "getSchema", [](const BioSample& s, int pos) {
        return int(s.getSchema(pos));
    }, py::arg("pos"));
    defDual(sampCls, "get_ranges", "getRanges", [](const BioSample& s) {
        py::dict d;
        for (const auto& r : s.getRanges())
            d[py::int_(int(r.d_start))] = py::int_(int(r.d_end));
        return d;
    });
    defDual(sampCls, "get_end", "getEnd", [](const BioSample& s, int start) {
        auto it = s.getRanges().find(start);
        if (it == s.getRanges().end())
            throw std::out_of_range("Range with given start position does not exist");
        return int((*it).d_end);
    }, py::arg("start"));

    // --- Spec::Spectrum ---
    py::class_<Spectrum, Root::Object, Root::Ref<Spectrum>> specCls(m, "Spectrum");
    defDual(specCls, "get_name", "getName", [](const Spectrum& s) {
        return std::string(s.getName() ? s.getName() : "");
    });
    defDual(specCls, "get_id", "getId", [](const Spectrum& s) { return int(s.getId()); });
    defDual(specCls, "get_dim_count", "getDimCount", [](const Spectrum& s) { return int(s.getDimCount()); });
    defDual(specCls, "get_file_path", "getFilePath", [](const Spectrum& s) {
        return std::string(s.getFilePath() ? s.getFilePath() : "");
    });
    defDual(specCls, "is_dummy", "isDummy", [](const Spectrum& s) {
        return s.isDummy();
    });
    defDual(specCls, "is_offline", "isOffline", [](const Spectrum& s) {
        return s.isDummy();
    });
    defDual(specCls, "get_stored_path", "getStoredPath", [](const Spectrum& s) {
        if (const auto* sp = dynamic_cast<const SpectrumPeer*>(&s))
            return std::string(sp->getStoredPath().constData());
        return std::string(s.getFilePath() ? s.getFilePath() : "");
    });
    defDual(specCls, "get_stored_rel_path", "getStoredRelPath", [](const Spectrum& s) {
        if (const auto* sp = dynamic_cast<const SpectrumPeer*>(&s))
            return std::string(sp->getStoredRelPath().constData());
        return std::string();
    });
    defDual(specCls, "get_type", "getType", [](const Spectrum& s) -> py::object {
        return s.getType() ? py::cast(Root::Ref<SpectrumType>(s.getType())) : py::none();
    });
    defDual(specCls, "get_sample", "getSample", [](const Spectrum& s) -> py::object {
        return s.getSample() ? py::cast(Root::Ref<BioSample>(s.getSample())) : py::none();
    });
    defDual(specCls, "get_bio_sample", "getBioSample", [](const Spectrum& s) -> py::object {
        return s.getSample() ? py::cast(Root::Ref<BioSample>(s.getSample())) : py::none();
    });
    defDual(specCls, "get_atom_type", "getAtomType", [](const Spectrum& s, int dim) {
        return std::string(s.getColor(checkDim1(dim, s.getDimCount())).getAtomLabel());
    }, py::arg("dim"));
    defDual(specCls, "get_isotope", "getIsotope", [](const Spectrum& s, int dim) {
        return std::string(s.getColor(checkDim1(dim, s.getDimCount())).getIsoLabel());
    }, py::arg("dim"));
    defDual(specCls, "get_peak_width", "getPeakWidth", [](const Spectrum& s, int dim) {
        return double(s.getPeakWidth(checkDim1(dim, s.getDimCount())));
    }, py::arg("dim"));
    defDual(specCls, "set_peak_width", "setPeakWidth", [](Spectrum& s, int dim, double w) {
        if (w < 0.0)
            throw std::invalid_argument("Invalid peak width < 0.0");
        s.setPeakWidth(checkDim1(dim, s.getDimCount()), static_cast<PPM>(w));
    }, py::arg("dim"), py::arg("width"));
    defDual(specCls, "get_threshold", "getThreshold", [](const Spectrum& s) {
        return double(s.getThreshold());
    });
    defDual(specCls, "set_threshold", "setThreshold", [](Spectrum& s, double w) {
        if (w < 0.0)
            throw std::invalid_argument("Invalid threshold < 0.0");
        s.setThreshold(static_cast<Amplitude>(w));
    }, py::arg("threshold"));
    defDual(specCls, "get_ppm_range", "getPpmRange", [](const Spectrum& s, int dim) {
        const Scale& sc = s.getScale(checkDim1(dim, s.getDimCount()));
        return py::make_tuple(double(sc.getIdx0()), double(sc.getIdxN()));
    }, py::arg("dim"));
    defDual(specCls, "get_rf_freq", "getRfFreq", [](const Spectrum& s, int dim) {
        return double(s.getRfFreq(checkDim1(dim, s.getDimCount())));
    }, py::arg("dim"));
    defDual(specCls, "get_folding", "getFolding", [](const Spectrum& s, int dim) {
        return std::string(Scale::getFoldingName(s.getScale(checkDim1(dim, s.getDimCount())).getFolding()));
    }, py::arg("dim"));
    defDual(specCls, "get_label", "getLabel", [](const Spectrum& s, int dim) {
        const char* lbl = s.getLabel(checkDim1(dim, s.getDimCount()));
        return std::string(lbl ? lbl : "");
    }, py::arg("dim"));
    defDual(specCls, "get_sample_count", "getSampleCount", [](const Spectrum& s, py::object dimObj) {
        return int(s.getScale(checkDim1(pyToInt(dimObj), s.getDimCount())).getSampleCount());
    }, py::arg("dim"));
    defDual(specCls, "get_index", "getIndex", [](const Spectrum& s, py::object dimObj, py::object ppmObj) {
        return int(s.getScale(checkDim1(pyToInt(dimObj), s.getDimCount())).getIndex(static_cast<PPM>(pyToDouble(ppmObj)))) + 1;
    }, py::arg("dim"), py::arg("ppm"));
    defDual(specCls, "get_freq", "getFreq", [](const Spectrum& s, py::object dimObj, py::object idx1Obj) {
        return double(s.getScale(checkDim1(pyToInt(dimObj), s.getDimCount())).getFreq(static_cast<float>(pyToDouble(idx1Obj) - 1.0)));
    }, py::arg("dim"), py::arg("index"));
    defDual(specCls, "get_at", "getAt", [](Spectrum& s, py::args args) {
        const int dim = s.getDimCount();
        if (int(args.size()) < dim)
            throw std::invalid_argument("Expected at least " + std::to_string(dim) + " arguments");
        Point p;
        p.assign(dim, 0);
        for (int d = 0; d < dim; ++d)
            p[d] = pyToInt(args[d]) - 1;
        py::gil_scoped_release release;
        return double(s.getAt(p));
    });
    defDual(specCls, "get_at_ppm", "getAtPpm", [](Spectrum& s, py::args args) {
        const int dim = s.getDimCount();
        if (int(args.size()) != dim)
            throw std::invalid_argument("Expected " + std::to_string(dim) + " ppm arguments");
        PpmPoint p;
        p.assign(dim, 0);
        for (int d = 0; d < dim; ++d)
            p[d] = static_cast<PPM>(pyToDouble(args[d]));
        py::gil_scoped_release release;
        return double(s.getAt(p, true, true));
    });
    defDual(specCls, "get_at_point", "getAtPoint", [](Spectrum& s, py::object ptObj, bool fold) {
        const int dim = s.getDimCount();
        std::vector<double> vals = extractNumberSeq(ptObj, dim, "point");
        PpmPoint p;
        p.assign(dim, 0);
        for (int d = 0; d < dim; ++d)
            p[d] = static_cast<PPM>(vals[d]);
        py::gil_scoped_release release;
        return double(s.getAt(p, true, fold));
    }, py::arg("point"), py::arg("fold") = false);
    defDual(specCls, "get_plane_ppm", "getPlanePpm", [](Spectrum& s, int x, int y, py::args args) {
        const int dim = s.getDimCount();
        int dx = checkDim1(x, dim);
        int dy = checkDim1(y, dim);
        if (dx == dy)
            throw std::invalid_argument("Dimensions must be disjoint");
        if (int(args.size()) != 2 * dim)
            throw std::invalid_argument("Expected " + std::to_string(2 * dim) + " ppm bounds");
        PpmCube p;
        p.assign(dim, PpmRange());
        for (int d = 0; d < dim; ++d) {
            p[d].first = args[2 * d].cast<PPM>();
            p[d].second = args[2 * d + 1].cast<PPM>();
        }
        Buffer buf;
        {
            py::gil_scoped_release release;
            s.fillPlane(buf, dx, dy, p, true, true);
        }
        return buf;
    });
    defDual(specCls, "get_slice_ppm", "getSlicePpm", [](Spectrum& s, int x, py::args args) {
        const int dim = s.getDimCount();
        int dx = checkDim1(x, dim);
        if (int(args.size()) != 2 * dim)
            throw std::invalid_argument("Expected " + std::to_string(2 * dim) + " ppm bounds");
        PpmCube p;
        p.assign(dim, PpmRange());
        for (int d = 0; d < dim; ++d) {
            p[d].first = args[2 * d].cast<PPM>();
            p[d].second = args[2 * d + 1].cast<PPM>();
        }
        Buffer buf;
        {
            py::gil_scoped_release release;
            s.fillSlice(buf, dx, p, true, true);
        }
        return buf;
    });
    defDual(specCls, "get_plane_range", "getPlaneRange",
            [](Spectrum& s, int x, int y, py::object lhsObj, py::object rhsObj,
               bool fold, int nsx, int nsy) {
        const int dim = s.getDimCount();
        int dx = checkDim1(x, dim);
        int dy = checkDim1(y, dim);
        if (dx == dy)
            throw std::invalid_argument("Dimensions must be disjoint");
        if (nsx < 0 || nsy < 0)
            throw std::invalid_argument("Number of samples cannot be negative");
        auto lhs = extractNumberSeq(lhsObj, dim, "lhs");
        auto rhs = extractNumberSeq(rhsObj, dim, "rhs");
        PpmCube p;
        p.assign(dim, PpmRange());
        for (int d = 0; d < dim; ++d) {
            p[d].first = static_cast<PPM>(lhs[d]);
            p[d].second = static_cast<PPM>(rhs[d]);
        }
        Buffer buf;
        {
            py::gil_scoped_release release;
            s.fillPlane(buf, dx, dy, p, true, fold, nsx, nsy);
        }
        return buf;
    }, py::arg("x"), py::arg("y"), py::arg("lhs"), py::arg("rhs"),
       py::arg("fold") = false, py::arg("nsx") = 0, py::arg("nsy") = 0);
    defDual(specCls, "get_slice_range", "getSliceRange",
            [](Spectrum& s, int x, py::object lhsObj, py::object rhsObj, bool fold, int nsx) {
        const int dim = s.getDimCount();
        int dx = checkDim1(x, dim);
        if (nsx < 0)
            throw std::invalid_argument("Number of samples cannot be negative");
        auto lhs = extractNumberSeq(lhsObj, dim, "lhs");
        auto rhs = extractNumberSeq(rhsObj, dim, "rhs");
        PpmCube p;
        p.assign(dim, PpmRange());
        for (int d = 0; d < dim; ++d) {
            p[d].first = static_cast<PPM>(lhs[d]);
            p[d].second = static_cast<PPM>(rhs[d]);
        }
        Buffer buf;
        {
            py::gil_scoped_release release;
            s.fillSlice(buf, dx, p, true, fold, nsx);
        }
        return buf;
    }, py::arg("x"), py::arg("lhs"), py::arg("rhs"), py::arg("fold") = false, py::arg("nsx") = 0);
    defDual(specCls, "get_levels", "getLevels", [](Spectrum& s, bool force) {
        Spectrum::Levels l;
        {
            py::gil_scoped_release release;
            l = s.getLevels(force);
        }
        return py::make_tuple(double(l.d_pMax), double(l.d_pNoise), double(l.d_nMax), double(l.d_nNoise));
    }, py::arg("force") = false);
    defDual(specCls, "get_histo", "getHisto",
            [](Spectrum& s, int posBins, int negBins, py::object pMaxObj, py::object nMaxObj) {
        Spectrum::Histo h;
        h.d_pos.assign(posBins, 0);
        h.d_neg.assign(negBins, 0);
        if (!pMaxObj.is_none()) h.d_pMax = pMaxObj.cast<Amplitude>();
        if (!nMaxObj.is_none()) h.d_nMax = nMaxObj.cast<Amplitude>();
        if (h.d_nMax > 0.0f || h.d_pMax < 0.0f)
            throw std::invalid_argument("Sign mismatch for pmax or nmax");
        bool ok = false;
        {
            py::gil_scoped_release release;
            ok = s.fillHisto(h);
        }
        if (!ok)
            throw std::runtime_error("Histogram function not available for this spectrum");
        py::list posList, negList;
        for (int i = 0; i < int(h.d_pos.size()); ++i)
            posList.append(py::int_(int(h.d_pos[i])));
        for (int i = 0; i < int(h.d_neg.size()); ++i)
            negList.append(py::int_(int(h.d_neg[i])));
        return py::make_tuple(posList, negList);
    }, py::arg("pos_bins"), py::arg("neg_bins"),
       py::arg("pmax") = py::none(), py::arg("nmax") = py::none());
    defDual(specCls, "create_rotation", "createRotation", [](Spectrum& s, py::object rotObj) {
        const int dim = s.getDimCount();
        auto vals = extractNumberSeq(rotObj, dim, "rotation");
        Rotation rot(dim);
        for (int i = 0; i < dim; ++i)
            rot[i] = static_cast<Dimension>(int(vals[i]) - 1);
        if (!rot.isValid())
            throw std::invalid_argument("Given rotation is invalid");
        Root::Ref<Spectrum> sp = new SpecRotator(&s, rot);
        sp->open();
        return sp;
    }, py::arg("rotation"));
    defDual(specCls, "create_1d_projection", "create1dProjection",
            [](Spectrum& s, int dimX, py::object origObj) {
        const int dim = s.getDimCount();
        int dx = checkDim1(dimX, dim);
        PpmPoint orig;
        orig.assign(dim);
        if (!origObj.is_none()) {
            auto vals = extractNumberSeq(origObj, dim, "origin");
            for (int i = 0; i < dim; ++i)
                orig[i] = static_cast<PPM>(vals[i]);
        }
        Root::Ref<Spectrum> sp = new SpecProjector(&s, dx, orig);
        sp->open();
        return sp;
    }, py::arg("dim_x"), py::arg("origin") = py::none());
    defDual(specCls, "create_2d_projection", "create2dProjection",
            [](Spectrum& s, int dimX, int dimY, py::object origObj) {
        const int dim = s.getDimCount();
        int dx = checkDim1(dimX, dim);
        int dy = checkDim1(dimY, dim);
        PpmPoint orig;
        orig.assign(dim);
        if (!origObj.is_none()) {
            auto vals = extractNumberSeq(origObj, dim, "origin");
            for (int i = 0; i < dim; ++i)
                orig[i] = static_cast<PPM>(vals[i]);
        }
        Root::Ref<Spectrum> sp = new SpecProjector(&s, dx, dy, orig);
        sp->open();
        return sp;
    }, py::arg("dim_x"), py::arg("dim_y"), py::arg("origin") = py::none());
}

} // namespace Py
