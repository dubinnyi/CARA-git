/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Top-level `cara.spec` module functions and registration entry point.
 */

#include <PySpec/PySpec.h>
#include <PyScript/PyModules.h>

#include <Spec/Repository.h>
#include <Spec/Factory.h>
#include <Spec/EasyProtonList.h>
#include <Spec/CaraSpectrum.h>
#include <Spec/MemSpectrum.h>
#include <Spec/PeakList.h>
#include <Spec/NmrExperiment.h>
#include <Spec/Spectrum.h>
#include <Spec/Buffer.h>
#include <Spec/ResidueType.h>
#include <Spec/SpectrumType.h>

#include <QFileInfo>
#include <stdexcept>

namespace Py
{
using namespace Spec;

static RepoSaveCallback s_repoSaveCb;

void setRepositorySaveCallback(RepoSaveCallback cb)
{
    s_repoSaveCb = std::move(cb);
}

const RepoSaveCallback& getRepositorySaveCallback()
{
    return s_repoSaveCb;
}

static Root::Ref<PeakList> fnOpenPeakList(const std::string& path, Spectrum* spec)
{
    QByteArray p = toLatin1(path);
    QFileInfo info(QString::fromUtf8(path.c_str()));
    Root::Ref<PointSet> ps;
    {
        py::gil_scoped_release release;
        ps = Factory::createEasyPeakList(p.constData());
    }
    ColorMap psClr;
    ps->getColors(psClr);
    Root::Ref<PeakList> pl = new PeakList(psClr, spec);
    pl->append(ps);
    pl->setName(info.completeBaseName().toLatin1().constData());
    return pl;
}

static Root::Ref<PeakList> fnCreatePeakList(py::args args)
{
    if (args.empty())
        throw std::invalid_argument("Expecting at least one atom type or Spectrum argument");
    ColorMap cm;
    Spectrum* spec = nullptr;
    for (py::handle h : args) {
        if (py::isinstance<Spectrum>(h)) {
            spec = h.cast<Spectrum*>();
            if (args.size() == 1)
                spec->getColors(cm);
        } else {
            QByteArray lbl = pyToLatin1(h);
            AtomType::Isotope atom = AtomType::parseLabel(lbl.constData());
            if (atom == AtomType::None)
                throw std::invalid_argument("Invalid atom type: " + std::string(lbl.constData()));
            cm.push_back(atom);
        }
    }
    return Root::Ref<PeakList>(new PeakList(cm, spec));
}

static Root::Ref<Spectrum> fnOpenSpectrum(const std::string& path)
{
    QByteArray p = toLatin1(path);
    Root::Ref<Spectrum> spec;
    {
        py::gil_scoped_release release;
        spec = Factory::createSpectrum(p.constData());
        if (spec)
            spec->open();
    }
    if (!spec)
        throw std::runtime_error("Error opening spectrum: Unknown spectrum format");
    return spec;
}

static py::tuple fnDecomposeLabel(const std::string& s)
{
    SpinLabel l;
    QByteArray b = toLatin1(s);
    if (!SpinLabel::parse(b.constData(), l))
        throw std::invalid_argument(std::string("Invalid spin label argument. Use ") + SpinLabel::s_syntax);
    return py::make_tuple(std::string(l.getTag().data()), int(l.getOffset()), int(l.getState()));
}

static std::string fnComposeLabel(const std::string& tag, int offset, int state)
{
    SpinLabel l;
    QByteArray b = toLatin1(tag);
    if (!SpinLabel::parse(b.constData(), l) || l.isNull() || l.getOffset() != 0 || l.getState() != SpinLabel::Assigned)
        throw std::invalid_argument("Invalid label tag argument");
    l.setOffset(offset);
    if (state < SpinLabel::Draft || state > SpinLabel::Finalized)
        throw std::invalid_argument("Invalid label state argument");
    l.setState(static_cast<SpinLabel::State>(state));
    return std::string(l.data());
}

static Root::Ref<EasyProtonList> fnOpenProtonList(const std::string& path)
{
    QByteArray p = toLatin1(path);
    py::gil_scoped_release release;
    return Root::Ref<EasyProtonList>(new EasyProtonList(p.constData()));
}

static Root::Ref<EasyProtonList> fnCreateProtonList(int count)
{
    if (count <= 0)
        throw std::invalid_argument("Count must be greater than zero");
    return Root::Ref<EasyProtonList>(new EasyProtonList(count));
}

static Root::Ref<NmrExperiment> fnCreateExperiment(
    SpectrumType* st, ResidueType* mid, ResidueType* lhs, ResidueType* rhs,
    const std::string& nterm, const std::string& cterm)
{
    QByteArray n = toLatin1(nterm);
    QByteArray c = toLatin1(cterm);
    return Root::Ref<NmrExperiment>(new NmrExperiment(st, mid, lhs, rhs, n.constData(), c.constData()));
}

static void fnSaveSpectrum(Spectrum* spec, const std::string& path, int kindInt,
                           py::object pMaxObj, py::object nMaxObj)
{
    if (!spec)
        throw std::invalid_argument("Spectrum cannot be None");
    CaraSpectrum::Kind kind = static_cast<CaraSpectrum::Kind>(kindInt);
    QByteArray p = toLatin1(path);
    bool customMax = !pMaxObj.is_none() && !nMaxObj.is_none();
    Amplitude customP = customMax ? pMaxObj.cast<Amplitude>() : 0.0f;
    Amplitude customN = customMax ? nMaxObj.cast<Amplitude>() : 0.0f;
    if (customMax) {
        if (customP < 0.0f)
            throw std::invalid_argument("Positive maximum must be >= 0");
        if (customN > 0.0f)
            throw std::invalid_argument("Negative maximum must be <= 0");
        if (customP == 0.0f && customN == 0.0f)
            throw std::invalid_argument("At least one maximum value must not be zero");
    }
    py::gil_scoped_release release;
    SpecRef<Spectrum> tmp(spec);
    Spectrum::Levels l = spec->getLevels(true);
    Amplitude porig = l.d_pMax, norig = l.d_nMax;
    if (customMax) {
        l.d_pMax = customP;
        l.d_nMax = customN;
    }
    CaraSpectrum::writeToFile(p.constData(), spec, l, porig, norig, kind);
}

static void fnSaveBuffer(const Buffer& buf, const std::string& path, int kindInt,
                         py::object pMaxObj, py::object nMaxObj)
{
    CaraSpectrum::Kind kind = static_cast<CaraSpectrum::Kind>(kindInt);
    QByteArray p = toLatin1(path);
    bool customMax = !pMaxObj.is_none() && !nMaxObj.is_none();
    Amplitude customP = customMax ? pMaxObj.cast<Amplitude>() : 0.0f;
    Amplitude customN = customMax ? nMaxObj.cast<Amplitude>() : 0.0f;
    if (customMax) {
        if (customP < 0.0f)
            throw std::invalid_argument("Positive maximum must be >= 0");
        if (customN > 0.0f)
            throw std::invalid_argument("Negative maximum must be <= 0");
        if (customP == 0.0f && customN == 0.0f)
            throw std::invalid_argument("At least one maximum value must not be zero");
    }
    py::gil_scoped_release release;
    SpecRef<Spectrum> spec = new MemSpectrum(buf);
    Spectrum::Levels l = spec->getLevels(true);
    Amplitude porig = l.d_pMax, norig = l.d_nMax;
    if (customMax) {
        l.d_pMax = customP;
        l.d_nMax = customN;
    }
    CaraSpectrum::writeToFile(p.constData(), spec, l, porig, norig, kind);
}

static Root::Ref<Repository> fnCreateRepository()
{
    return Root::Ref<Repository>(new Repository());
}

void initSpecModule(py::module_& m)
{
    // Register classes in inheritance order (Root::Object first)
    bindObjectAndRepo(m);
    bindBufferAndSpectrum(m);
    bindResidueAndSpin(m);
    bindPeakListAndProject(m);

    // Module-level functions (both snake_case and camelCase)
    defDual(m, "open_peak_list", "openPeakList", &fnOpenPeakList,
            py::arg("path"), py::arg("spectrum") = py::none());
    defDual(m, "create_peak_list", "createPeakList", &fnCreatePeakList);
    defDual(m, "open_spectrum", "openSpectrum", &fnOpenSpectrum, py::arg("path"));
    defDual(m, "decompose_label", "decomposeLabel", &fnDecomposeLabel, py::arg("label"));
    defDual(m, "compose_label", "composeLabel", &fnComposeLabel,
            py::arg("tag"), py::arg("offset") = 0, py::arg("state") = int(SpinLabel::Assigned));
    defDual(m, "open_proton_list", "openProtonList", &fnOpenProtonList, py::arg("path"));
    defDual(m, "create_proton_list", "createProtonList", &fnCreateProtonList, py::arg("count"));
    defDual(m, "create_experiment", "createExperiment", &fnCreateExperiment,
            py::arg("spectrum_type") = py::none(),
            py::arg("mid") = py::none(),
            py::arg("lhs") = py::none(),
            py::arg("rhs") = py::none(),
            py::arg("nterm") = std::string("N"),
            py::arg("cterm") = std::string("C"));
    defDual(m, "save_spectrum", "saveSpectrum", &fnSaveSpectrum,
            py::arg("spectrum"), py::arg("path"),
            py::arg("kind") = int(CaraSpectrum::UncompU16),
            py::arg("pmax") = py::none(), py::arg("nmax") = py::none());
    defDual(m, "save_buffer", "saveBuffer", &fnSaveBuffer,
            py::arg("buffer"), py::arg("path"),
            py::arg("kind") = int(CaraSpectrum::UncompU16),
            py::arg("pmax") = py::none(), py::arg("nmax") = py::none());
    defDual(m, "create_repository", "createRepository", &fnCreateRepository);
}

} // namespace Py
