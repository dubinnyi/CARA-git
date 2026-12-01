/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 explorer bridge (`cara.explorer` / `cara.gui.explorer` / `cara.selected`).
 */

#ifndef CARA_PYCARAEXPLORER_H
#define CARA_PYCARAEXPLORER_H

class AidaCentralAgent;

namespace Spec
{
class Spectrum;
class SpinSystem;
class Spin;
class SpectrumType;
class ResidueType;
class SystemType;
class Project;
class Residue;
class BioSample;
class PeakList;
class SpinLink;
} // namespace Spec

struct PyCaraExplorer
{
    static void install();
    static void installExplorer(AidaCentralAgent*);
    static void setCurrentSpec(Spec::Spectrum*);
    static void setCurrentSpin(Spec::Spin*);
    static void setCurrentSystem(Spec::SpinSystem*);
    static void setCurrentSpectrumType(Spec::SpectrumType*);
    static void setCurrentResidueType(Spec::ResidueType*);
    static void setCurrentSystemType(Spec::SystemType*);
    static void setCurrentProject(Spec::Project*);
    static void setCurrentResidue(Spec::Residue*);
    static void setCurrentSample(Spec::BioSample*);
    static void setCurrentPeakList(Spec::PeakList*);
    static void setCurrentSpinLink(Spec::SpinLink*);
};

#endif // CARA_PYCARAEXPLORER_H
