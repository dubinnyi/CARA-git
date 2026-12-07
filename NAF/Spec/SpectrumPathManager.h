/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of the CARA (Computer Aided Resonance Assignment)
 * NMR Application Framework (NAF) library.
 *
 * GNU General Public License Usage
 * This file may be used under the terms of the GNU General Public
 * License (GPL) versions 2.0 or 3.0 as published by the Free Software
 * Foundation.
 */

#ifndef SPEC_SPECTRUM_PATH_MANAGER_H
#define SPEC_SPECTRUM_PATH_MANAGER_H

#include <Spec/Units.h>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace Spec
{
class Project;
class Repository;
class SpectrumPeer;

struct PathMappingRule
{
    QString fromPrefix;
    QString toPrefix;
};

struct CandidateVerification
{
    enum Status {
        Incompatible = 0,
        ExactFingerprint = 1,
        DimAndNucleiMatch = 2
    };

    Status status = Incompatible;
    double maxDeltaPpm = 0.0;
    QString summary;
};

struct MissingSpectrumEntry
{
    Project* project = nullptr;
    QString projectName;
    SpectrumPeer* peer = nullptr;
    Root::Index spectrumId = 0;
    QString spectrumName;
    QString spectrumTypeName;
    Dimension dimCount = 0;
    QString storedPath;
    QString storedRelPath;

    // Proposed relocation candidate (populated by proposeRelocations)
    QString proposedPath;
    CandidateVerification verification;
    QString inferredFromPrefix;
    QString inferredToPrefix;
};

struct PortableCopyItem
{
    QString sourcePath;
    QString relativeDestPath; // relative to export root directory, forward slashes
    qint64 sizeBytes = 0;
};

struct PortableExportPlan
{
    struct SpectrumRewrite
    {
        Project* project = nullptr;
        Root::Index spectrumId = 0;
        QString newRelPath;
    };

    QList<PortableCopyItem> filesToCopy;
    QList<SpectrumRewrite> rewrites;
    qint64 totalBytes = 0;
    int onlineSpectra = 0;
    int offlineSpectra = 0;
};

class SpectrumPathManager
{
public:
    // --- Path normalization helpers ---
    static QString normalizeSlashes(const QString& path);
    static bool isBrukerMatrixFileName(const QString& fileName);

    // --- Level 1: Global & sidecar prefix mapping tables ---
    static QString globalConfigFilePath();
    static QString sidecarFilePath(const QString& repoFilePath);

    static QList<PathMappingRule> loadGlobalMappings(bool* outPreserveStored = nullptr);
    static bool saveGlobalMappings(const QList<PathMappingRule>& rules, bool preserveStored = true);

    static QList<PathMappingRule> loadSidecarMappings(const QString& repoFilePath, bool* outPreserveStored = nullptr);
    static bool saveSidecarMappings(const QString& repoFilePath, const QList<PathMappingRule>& rules, bool preserveStored = true);

    static QList<PathMappingRule> effectiveMappings(const QString& repoFilePath, bool* outPreserveStored = nullptr);
    static void mergeMappingRule(QList<PathMappingRule>& rules, const QString& fromPrefix, const QString& toPrefix);

    // Resolve a spectrum path on load:
    //   1) direct path
    //   2) relPath relative to repoFilePath's directory
    //   3) sidecar (<repo>.paths.json) & global (path_maps.json) prefix rules
    // Returns empty QString if not found on disk.
    static QString resolveSpectrumPath(const QString& repoFilePath,
                                       const QString& rawPath,
                                       const QString& rawRelPath,
                                       bool* outUsedMapping = nullptr,
                                       bool* outPreserveStored = nullptr);

    // --- Level 2: Missing spectrum discovery, Bruker-aware suffix matching & fingerprint verification ---
    static int countMissingSpectra(Repository* rep);
    static QList<MissingSpectrumEntry> collectMissingSpectra(Repository* rep);

    static CandidateVerification verifyCandidate(const SpectrumPeer* peer, const QString& candidateFile);

    // Infer clean directory prefix mapping (fromPrefix -> toPrefix) from an old path and a located path
    static bool inferPrefixMapping(const QString& oldPath, const QString& newPath,
                                   QString& outFromPrefix, QString& outToPrefix);

    // Automatically search candidate directories (bounded depth, Bruker-structure-aware + fingerprint check)
    static void proposeRelocations(QList<MissingSpectrumEntry>& entries,
                                   const QStringList& searchRoots,
                                   const QList<PathMappingRule>& extraRules = QList<PathMappingRule>());

    enum ApplyMode {
        ApplyAndSaveGlobalMapping = 0,   // Save prefix rules globally, keep original paths inside .cara
        ApplyAndSaveSidecarMapping = 1,  // Save prefix rules to <repo>.paths.json, keep original paths inside .cara
        ApplyAndRewriteCaraPaths = 2     // Rewrite paths directly inside .cara (marks repository dirty)
    };

    // Apply verified/selected relocations to live SpectrumPeers in memory and optionally persist rules
    static int applyRelocations(Repository* rep,
                                const QList<MissingSpectrumEntry>& entries,
                                ApplyMode mode,
                                QStringList* outErrors = nullptr);

    // --- Level 3: Portable Project Bundle Exporter ---
    static PortableExportPlan buildPortableExportPlan(Repository* rep,
                                                      bool includeReprocessingData);

    // Progress callback: (copiedBytes, totalBytes, currentRelFile) -> return false to cancel
    using ProgressCallback = std::function<bool(qint64, qint64, const QString&)>;

    static bool exportPortableProject(Repository* rep,
                                      const QString& destDir,
                                      const QString& caraFileName,
                                      bool includeReprocessingData,
                                      QString* outError = nullptr,
                                      ProgressCallback progressCb = nullptr);
};

} // namespace Spec

#endif // SPEC_SPECTRUM_PATH_MANAGER_H
