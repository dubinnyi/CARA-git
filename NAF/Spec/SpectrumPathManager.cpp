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

#include <Spec/SpectrumPathManager.h>

#include <Root/Exception.h>
#include <Root/MessageLog.h>
#include <Spec/Factory.h>
#include <Spec/Project.h>
#include <Spec/Repository.h>
#include <Spec/Serializer.h>
#include <Spec/SpectrumPeer.h>
#include <Spec/SpectrumType.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace Spec
{

QString SpectrumPathManager::normalizeSlashes(const QString& path)
{
    QString out = path.trimmed();
    out.replace('\\', '/');
    while (out.length() > 1 && out.endsWith('/')) {
        // Keep root "/" or Windows drive root "C:/"
        if (out.length() == 3 && out[1] == ':')
            break;
        out.chop(1);
    }
    return out;
}

static bool hasWindowsDrivePrefix(const QString& p)
{
    return p.size() >= 2 && p[0].isLetter() && p[1] == ':';
}

// Prefix match supporting case-insensitive Windows drive letters (e.g. "h:/data" matches "H:/data/...")
static bool matchPathPrefix(const QString& fullPath, const QString& prefix, QString& outRemainder)
{
    const QString normFull = SpectrumPathManager::normalizeSlashes(fullPath);
    const QString normPref = SpectrumPathManager::normalizeSlashes(prefix);
    if (normPref.isEmpty() || normFull.size() < normPref.size())
        return false;

    const Qt::CaseSensitivity cs = (hasWindowsDrivePrefix(normPref) || hasWindowsDrivePrefix(normFull))
        ? Qt::CaseInsensitive
        : Qt::CaseSensitive;

    if (!normFull.startsWith(normPref, cs))
        return false;

    if (normFull.size() == normPref.size()) {
        outRemainder.clear();
        return true;
    }
    if (normPref.endsWith('/')) {
        outRemainder = normFull.mid(normPref.size());
        return true;
    }
    if (normFull[normPref.size()] == '/') {
        outRemainder = normFull.mid(normPref.size() + 1);
        return true;
    }
    return false;
}

bool SpectrumPathManager::isBrukerMatrixFileName(const QString& fileName)
{
    static const QRegularExpression rx("^[1-9][riRI]+$");
    return rx.match(fileName).hasMatch();
}

static bool isCandidateSpectrumFile(const QFileInfo& fi)
{
    if (!fi.isFile())
        return false;
    const QString fn = fi.fileName();
    if (SpectrumPathManager::isBrukerMatrixFileName(fn))
        return true;
    const QString suf = fi.suffix().toUpper();
    if (suf == "PARAM" || suf == "NMR" || suf == "UCSF" || suf == "PIPE" ||
        suf == "FT1" || suf == "FT2" || suf == "FT3" || suf == "FT4" ||
        suf == "FELIX" || suf == "MAT" || suf == "SITAR")
        return true;
    return SpectrumPathManager::isBrukerMatrixFileName(fi.suffix());
}

QString SpectrumPathManager::globalConfigFilePath()
{
    const QByteArray envOverride = qgetenv("CARA_PATH_MAPS_FILE");
    if (!envOverride.isEmpty())
        return QString::fromLocal8Bit(envOverride);

    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + "/.config/CARA";
    return QDir(dir).filePath("path_maps.json");
}

QString SpectrumPathManager::sidecarFilePath(const QString& repoFilePath)
{
    if (repoFilePath.trimmed().isEmpty())
        return QString();
    return QFileInfo(repoFilePath).absoluteFilePath() + ".paths.json";
}

static QList<PathMappingRule> loadMappingsFromJsonFile(const QString& jsonPath, bool* outPreserveStored)
{
    if (outPreserveStored)
        *outPreserveStored = true;
    QList<PathMappingRule> out;
    if (jsonPath.isEmpty() || !QFileInfo::exists(jsonPath))
        return out;

    QFile f(jsonPath);
    if (!f.open(QIODevice::ReadOnly))
        return out;

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return out;

    const QJsonObject obj = doc.object();
    if (outPreserveStored && obj.contains("preserve_stored_paths"))
        *outPreserveStored = obj.value("preserve_stored_paths").toBool(true);

    const QJsonArray arr = obj.value("mappings").toArray();
    for (const QJsonValue& val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject item = val.toObject();
        const QString from = SpectrumPathManager::normalizeSlashes(item.value("from").toString());
        const QString to = SpectrumPathManager::normalizeSlashes(item.value("to").toString());
        if (!from.isEmpty() && !to.isEmpty())
            out.append({from, to});
    }
    return out;
}

static bool saveMappingsToJsonFile(const QString& jsonPath,
                                   const QList<PathMappingRule>& rules,
                                   bool preserveStored)
{
    if (jsonPath.isEmpty())
        return false;
    QFileInfo fi(jsonPath);
    QDir().mkpath(fi.absolutePath());

    QJsonArray arr;
    for (const PathMappingRule& r : rules) {
        const QString from = SpectrumPathManager::normalizeSlashes(r.fromPrefix);
        const QString to = SpectrumPathManager::normalizeSlashes(r.toPrefix);
        if (from.isEmpty() || to.isEmpty())
            continue;
        QJsonObject item;
        item.insert("from", from);
        item.insert("to", to);
        arr.append(item);
    }

    QJsonObject root;
    root.insert("version", 1);
    root.insert("preserve_stored_paths", preserveStored);
    root.insert("mappings", arr);

    QFile f(jsonPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return true;
}

QList<PathMappingRule> SpectrumPathManager::loadGlobalMappings(bool* outPreserveStored)
{
    return loadMappingsFromJsonFile(globalConfigFilePath(), outPreserveStored);
}

bool SpectrumPathManager::saveGlobalMappings(const QList<PathMappingRule>& rules, bool preserveStored)
{
    return saveMappingsToJsonFile(globalConfigFilePath(), rules, preserveStored);
}

QList<PathMappingRule> SpectrumPathManager::loadSidecarMappings(const QString& repoFilePath, bool* outPreserveStored)
{
    return loadMappingsFromJsonFile(sidecarFilePath(repoFilePath), outPreserveStored);
}

bool SpectrumPathManager::saveSidecarMappings(const QString& repoFilePath,
                                              const QList<PathMappingRule>& rules,
                                              bool preserveStored)
{
    return saveMappingsToJsonFile(sidecarFilePath(repoFilePath), rules, preserveStored);
}

void SpectrumPathManager::mergeMappingRule(QList<PathMappingRule>& rules,
                                           const QString& fromPrefix,
                                           const QString& toPrefix)
{
    const QString normFrom = normalizeSlashes(fromPrefix);
    const QString normTo = normalizeSlashes(toPrefix);
    if (normFrom.isEmpty() || normTo.isEmpty() || normFrom == normTo)
        return;

    const Qt::CaseSensitivity cs = hasWindowsDrivePrefix(normFrom)
        ? Qt::CaseInsensitive
        : Qt::CaseSensitive;

    for (PathMappingRule& r : rules) {
        if (r.fromPrefix.compare(normFrom, cs) == 0) {
            r.toPrefix = normTo;
            return;
        }
    }
    rules.append({normFrom, normTo});
}

QList<PathMappingRule> SpectrumPathManager::effectiveMappings(const QString& repoFilePath,
                                                              bool* outPreserveStored)
{
    bool globalPreserve = true;
    bool sidecarPreserve = true;
    QList<PathMappingRule> globalRules = loadGlobalMappings(&globalPreserve);
    QList<PathMappingRule> sidecarRules;
    const QString scPath = sidecarFilePath(repoFilePath);
    const bool hasSidecar = !scPath.isEmpty() && QFileInfo::exists(scPath);
    if (hasSidecar)
        sidecarRules = loadSidecarMappings(repoFilePath, &sidecarPreserve);

    if (outPreserveStored)
        *outPreserveStored = hasSidecar ? sidecarPreserve : globalPreserve;

    // Sidecar rules take precedence over global rules; longer fromPrefix takes precedence within each tier
    auto sortLongestFirst = [](QList<PathMappingRule>& list) {
        std::stable_sort(list.begin(), list.end(), [](const PathMappingRule& a, const PathMappingRule& b) {
            return a.fromPrefix.size() > b.fromPrefix.size();
        });
    };
    sortLongestFirst(sidecarRules);
    sortLongestFirst(globalRules);

    QList<PathMappingRule> combined = sidecarRules;
    combined.append(globalRules);
    return combined;
}

QString SpectrumPathManager::resolveSpectrumPath(const QString& repoFilePath,
                                                 const QString& rawPath,
                                                 const QString& rawRelPath,
                                                 bool* outUsedMapping,
                                                 bool* outPreserveStored)
{
    if (outUsedMapping)
        *outUsedMapping = false;
    if (outPreserveStored)
        *outPreserveStored = false;

    const QString normPath = normalizeSlashes(rawPath);
    const QString normRel = normalizeSlashes(rawRelPath);
    const QDir repoDir = repoFilePath.isEmpty()
        ? QDir::current()
        : QFileInfo(repoFilePath).absoluteDir();

    // 1) Direct path (only check as absolute or relative to repoDir, never against arbitrary process cwd
    //    when rawPath starts with a foreign Windows drive like "H:/..." on Unix!)
    if (!normPath.isEmpty()) {
#ifndef Q_OS_WIN
        const bool foreignWinDrive = hasWindowsDrivePrefix(normPath);
#else
        const bool foreignWinDrive = false;
#endif
        if (!foreignWinDrive) {
            QFileInfo fi(QDir::isRelativePath(normPath) ? repoDir.filePath(normPath) : normPath);
            if (fi.exists() && fi.isFile())
                return fi.absoluteFilePath();
        }
    }

    // 2) Relative path anchored strictly to the .cara repository's own directory
    if (!normRel.isEmpty() && !hasWindowsDrivePrefix(normRel)) {
        QFileInfo fi(repoDir.filePath(normRel));
        if (fi.exists() && fi.isFile())
            return fi.absoluteFilePath();
    }

    // 3) Sidecar & global prefix mapping rules
    bool preserve = true;
    const QList<PathMappingRule> rules = effectiveMappings(repoFilePath, &preserve);
    for (const PathMappingRule& rule : rules) {
        QString rem;
        if (matchPathPrefix(normPath, rule.fromPrefix, rem)) {
            const QString mappedBase = QDir::isRelativePath(rule.toPrefix) && !hasWindowsDrivePrefix(rule.toPrefix)
                ? repoDir.filePath(rule.toPrefix)
                : rule.toPrefix;
            const QString cand = rem.isEmpty() ? mappedBase : (normalizeSlashes(mappedBase) + "/" + rem);
            QFileInfo fi(cand);
            if (fi.exists() && fi.isFile()) {
                if (outUsedMapping)
                    *outUsedMapping = true;
                if (outPreserveStored)
                    *outPreserveStored = preserve;
                return fi.absoluteFilePath();
            }
        }
    }

    return QString();
}

int SpectrumPathManager::countMissingSpectra(Repository* rep)
{
    if (!rep)
        return 0;
    int count = 0;
    const Repository::ProjectMap& projs = rep->getProjects();
    for (auto pit = projs.begin(); pit != projs.end(); ++pit) {
        Project* pro = pit->second;
        if (!pro)
            continue;
        const Project::SpectrumMap& specs = pro->getSpectra();
        for (auto sit = specs.begin(); sit != specs.end(); ++sit) {
            SpectrumPeer* sp = sit->second;
            if (sp && sp->isDummy())
                ++count;
        }
    }
    return count;
}

QList<MissingSpectrumEntry> SpectrumPathManager::collectMissingSpectra(Repository* rep)
{
    QList<MissingSpectrumEntry> list;
    if (!rep)
        return list;

    const Repository::ProjectMap& projs = rep->getProjects();
    for (auto pit = projs.begin(); pit != projs.end(); ++pit) {
        Project* pro = pit->second;
        if (!pro)
            continue;
        const Project::SpectrumMap& specs = pro->getSpectra();
        for (auto sit = specs.begin(); sit != specs.end(); ++sit) {
            SpectrumPeer* sp = sit->second;
            if (!sp || !sp->isDummy())
                continue;

            MissingSpectrumEntry e;
            e.project = pro;
            e.projectName = QString::fromLatin1(pro->getName().data());
            e.peer = sp;
            e.spectrumId = sp->getId();
            e.spectrumName = QString::fromLatin1(sp->getName());
            e.spectrumTypeName = sp->getType() ? QString::fromLatin1(sp->getType()->getName().data()) : QString();
            e.dimCount = sp->getDimCount();
            e.storedPath = !sp->getStoredPath().isEmpty()
                ? QFile::decodeName(sp->getStoredPath())
                : QFile::decodeName(sp->getFilePath());
            e.storedRelPath = QFile::decodeName(sp->getStoredRelPath());
            list.append(e);
        }
    }
    return list;
}

CandidateVerification SpectrumPathManager::verifyCandidate(const SpectrumPeer* peer, const QString& candidateFile)
{
    CandidateVerification res;
    if (!peer || candidateFile.isEmpty()) {
        res.summary = "Invalid peer or empty path";
        return res;
    }

    QFileInfo fi(candidateFile);
    if (!fi.exists() || !fi.isFile()) {
        res.summary = "File does not exist";
        return res;
    }

    Root::Ref<Spectrum> cand;
    try {
        cand = Factory::createSpectrum(QFile::encodeName(fi.absoluteFilePath()).constData());
    } catch (const Root::Exception& e) {
        res.summary = QString("Header error: %1").arg(QString::fromLatin1(e.what()));
        return res;
    } catch (...) {
        res.summary = "Failed to read spectrum header";
        return res;
    }

    if (cand.isNull()) {
        res.summary = "Unrecognized spectrum format";
        return res;
    }

    const Dimension dims = peer->getDimCount();
    if (cand->getDimCount() != dims) {
        res.summary = QString("Dimension mismatch (expected %1D, file is %2D)")
                          .arg(int(dims))
                          .arg(int(cand->getDimCount()));
        return res;
    }

    const Spectrum* storedSpec = peer->getSpectrum();
    double maxDelta = 0.0;
    bool hadSavedRanges = false;
    QStringList axisLabels;

    for (Dimension d = 0; d < dims; ++d) {
        const Scale& candScale = cand->getScale(d);
        const AtomType candAtom = candScale.getColor();
        AtomType expAtom = storedSpec ? storedSpec->getScale(d).getColor() : AtomType();

        if (!candAtom.isNone() && !expAtom.isNone() && candAtom.getAtom() != expAtom.getAtom()) {
            res.summary = QString("Axis %1 nucleus mismatch (expected %2, file has %3)")
                              .arg(int(d + 1))
                              .arg(expAtom.getIsoLabel(), candAtom.getIsoLabel());
            return res;
        }

        const AtomType dispAtom = !expAtom.isNone() ? expAtom : candAtom;
        axisLabels << (dispAtom.isNone() ? QString("?") : QString::fromLatin1(dispAtom.getIsoLabel()));

        if (storedSpec) {
            const PpmRange expRange = storedSpec->getScale(d).getRange();
            if (std::fabs(expRange.first) > 1e-5 || std::fabs(expRange.second) > 1e-5) {
                hadSavedRanges = true;
                const PPM off = peer->getOffset(d);
                const double c1 = candScale.getRange().first + off;
                const double c2 = candScale.getRange().second + off;
                const double d1 = std::fabs(c1 - expRange.first);
                const double d2 = std::fabs(c2 - expRange.second);
                maxDelta = std::max(maxDelta, std::max(d1, d2));
            }
        }
    }

    res.maxDeltaPpm = maxDelta;
    const QString axesStr = axisLabels.join("/");
    if (!hadSavedRanges || maxDelta <= 0.15) {
        res.status = CandidateVerification::ExactFingerprint;
        res.summary = hadSavedRanges
            ? QString("Verified %1D (%2, max dPPM=%3)").arg(int(dims)).arg(axesStr).arg(maxDelta, 0, 'f', 3)
            : QString("Verified %1D (%2)").arg(int(dims)).arg(axesStr);
    } else {
        res.status = CandidateVerification::DimAndNucleiMatch;
        res.summary = QString("Matches %1D (%2), shifted SW/offset (dPPM=%3)")
                          .arg(int(dims))
                          .arg(axesStr)
                          .arg(maxDelta, 0, 'f', 2);
    }
    return res;
}

bool SpectrumPathManager::inferPrefixMapping(const QString& oldPath,
                                             const QString& newPath,
                                             QString& outFromPrefix,
                                             QString& outToPrefix)
{
    const QStringList oldSegs = normalizeSlashes(oldPath).split('/', Qt::SkipEmptyParts);
    const QStringList newSegs = normalizeSlashes(newPath).split('/', Qt::SkipEmptyParts);
    const bool newAbsUnix = normalizeSlashes(newPath).startsWith('/');
    const bool oldAbsUnix = normalizeSlashes(oldPath).startsWith('/');

    if (oldSegs.isEmpty() || newSegs.isEmpty())
        return false;

    int commonTail = 0;
    while (commonTail < oldSegs.size() && commonTail < newSegs.size()) {
        const QString& os = oldSegs[oldSegs.size() - 1 - commonTail];
        const QString& ns = newSegs[newSegs.size() - 1 - commonTail];
        if (os.compare(ns, Qt::CaseInsensitive) != 0)
            break;
        ++commonTail;
    }

    // For Bruker matrices (`2rr`, `4rrrr`), require at least `<expno>/pdata/<procno>/<matrix>` (4 segments)
    // to infer a clean dataset prefix, preventing bogus prefix pairs from bare `pdata/1/2rr`!
    const int minTail = isBrukerMatrixFileName(oldSegs.last()) ? 4 : 1;
    if (commonTail < minTail)
        return false;

    const QStringList fromHead = oldSegs.mid(0, oldSegs.size() - commonTail);
    const QStringList toHead = newSegs.mid(0, newSegs.size() - commonTail);
    if (fromHead.isEmpty() || toHead.isEmpty())
        return false;

    outFromPrefix = (oldAbsUnix ? "/" : "") + fromHead.join('/');
    outToPrefix = (newAbsUnix ? "/" : "") + toHead.join('/');
    return outFromPrefix != outToPrefix;
}

// Walk searchRoots up to maxDepth=5 and collect all spectrum candidate files
static QStringList indexCandidateFiles(const QStringList& searchRoots, int maxDepth = 5)
{
    QStringList found;
    QSet<QString> seen;

    std::function<void(const QDir&, int)> walk = [&](const QDir& dir, int depth) {
        if (!dir.exists() || depth > maxDepth)
            return;
        const QFileInfoList entries = dir.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
        for (const QFileInfo& fi : entries) {
            if (fi.isFile()) {
                if (isCandidateSpectrumFile(fi)) {
                    const QString abs = fi.absoluteFilePath();
                    if (!seen.contains(abs)) {
                        seen.insert(abs);
                        found.append(abs);
                    }
                }
            } else if (fi.isDir() && depth < maxDepth) {
                const QString dn = fi.fileName();
                // Skip temporary TopSpin 1D projection scratch dir `pdata/999` or hidden dirs
                if (dn.startsWith('.') || dn == "999" || dn == "lists")
                    continue;
                walk(QDir(fi.absoluteFilePath()), depth + 1);
            }
        }
    };

    for (const QString& root : searchRoots) {
        if (root.trimmed().isEmpty())
            continue;
        walk(QDir(root), 0);
    }
    return found;
}

void SpectrumPathManager::proposeRelocations(QList<MissingSpectrumEntry>& entries,
                                             const QStringList& searchRoots,
                                             const QList<PathMappingRule>& extraRules)
{
    if (entries.isEmpty())
        return;

    QList<PathMappingRule> workingRules = extraRules;
    const QStringList indexedFiles = indexCandidateFiles(searchRoots, 5);

    auto tryAssign = [&](MissingSpectrumEntry& e, const QString& candPath) -> bool {
        const CandidateVerification v = verifyCandidate(e.peer, candPath);
        if (v.status == CandidateVerification::Incompatible)
            return false;
        e.proposedPath = QFileInfo(candPath).absoluteFilePath();
        e.verification = v;
        QString fp, tp;
        if (inferPrefixMapping(e.storedPath, e.proposedPath, fp, tp)) {
            e.inferredFromPrefix = fp;
            e.inferredToPrefix = tp;
            mergeMappingRule(workingRules, fp, tp);
        }
        return true;
    };

    // Pass 1: Prefix rules + structural suffix matching inside searchRoots / indexedFiles
    for (MissingSpectrumEntry& e : entries) {
        if (!e.proposedPath.isEmpty() && e.verification.status != CandidateVerification::Incompatible)
            continue;

        const QString normOld = normalizeSlashes(e.storedPath);
        const QStringList oldSegs = normOld.split('/', Qt::SkipEmptyParts);
        if (oldSegs.isEmpty())
            continue;

        // 1a) Try known/inferred prefix rules first
        bool matched = false;
        for (const PathMappingRule& rule : workingRules) {
            QString rem;
            if (matchPathPrefix(normOld, rule.fromPrefix, rem)) {
                const QString cand = rem.isEmpty() ? rule.toPrefix : (normalizeSlashes(rule.toPrefix) + "/" + rem);
                if (QFileInfo::exists(cand) && tryAssign(e, cand)) {
                    matched = true;
                    break;
                }
            }
        }
        if (matched)
            continue;

        // 1b) Structural tail matching against indexedFiles (longest suffix wins).
        //     For Bruker matrices (`2rr`/`3rrr`/`4rrrr`), require >= 4 tail segments (`<expno>/pdata/<procno>/<file>`).
        const int minTailSegs = isBrukerMatrixFileName(oldSegs.last()) ? std::min(4, int(oldSegs.size())) : 1;
        QString bestCand;
        int bestTailLen = 0;
        CandidateVerification bestVer;

        for (const QString& cand : indexedFiles) {
            const QStringList candSegs = normalizeSlashes(cand).split('/', Qt::SkipEmptyParts);
            int tail = 0;
            while (tail < oldSegs.size() && tail < candSegs.size()) {
                if (oldSegs[oldSegs.size() - 1 - tail].compare(
                        candSegs[candSegs.size() - 1 - tail], Qt::CaseInsensitive) != 0)
                    break;
                ++tail;
            }
            if (tail < minTailSegs || tail < bestTailLen)
                continue;
            const CandidateVerification v = verifyCandidate(e.peer, cand);
            if (v.status == CandidateVerification::Incompatible)
                continue;
            if (tail > bestTailLen ||
                (tail == bestTailLen && v.status == CandidateVerification::ExactFingerprint &&
                 bestVer.status != CandidateVerification::ExactFingerprint)) {
                bestTailLen = tail;
                bestCand = cand;
                bestVer = v;
            }
        }

        if (!bestCand.isEmpty()) {
            tryAssign(e, bestCand);
        }
    }

    // Pass 2: Re-run newly inferred prefix rules on any still-unmatched siblings,
    //         then fall back to a unique ExactFingerprint match if a folder was renamed.
    QSet<QString> claimedPaths;
    for (const MissingSpectrumEntry& e : entries) {
        if (!e.proposedPath.isEmpty())
            claimedPaths.insert(e.proposedPath);
    }

    for (MissingSpectrumEntry& e : entries) {
        if (!e.proposedPath.isEmpty())
            continue;

        const QString normOld = normalizeSlashes(e.storedPath);
        for (const PathMappingRule& rule : workingRules) {
            QString rem;
            if (matchPathPrefix(normOld, rule.fromPrefix, rem)) {
                const QString cand = rem.isEmpty() ? rule.toPrefix : (normalizeSlashes(rule.toPrefix) + "/" + rem);
                if (QFileInfo::exists(cand) && tryAssign(e, cand)) {
                    claimedPaths.insert(e.proposedPath);
                    break;
                }
            }
        }
        if (!e.proposedPath.isEmpty())
            continue;

        // Unique forensic fingerprint fallback (only when an unclaimed file has ExactFingerprint with dPPM <= 0.05)
        QStringList exactMatches;
        for (const QString& cand : indexedFiles) {
            if (claimedPaths.contains(cand))
                continue;
            const CandidateVerification v = verifyCandidate(e.peer, cand);
            if (v.status == CandidateVerification::ExactFingerprint && v.maxDeltaPpm <= 0.05)
                exactMatches.append(cand);
        }
        if (exactMatches.size() == 1) {
            if (tryAssign(e, exactMatches.first()))
                claimedPaths.insert(e.proposedPath);
        }
    }
}

int SpectrumPathManager::applyRelocations(Repository* rep,
                                          const QList<MissingSpectrumEntry>& entries,
                                          ApplyMode mode,
                                          QStringList* outErrors)
{
    if (!rep)
        return 0;

    int applied = 0;
    QList<PathMappingRule> newRules;

    for (const MissingSpectrumEntry& e : entries) {
        if (!e.peer || e.proposedPath.trimmed().isEmpty())
            continue;

        const QString absCand = QFileInfo(e.proposedPath).absoluteFilePath();
        Root::Ref<Spectrum> realSpec;
        try {
            realSpec = Factory::createSpectrum(QFile::encodeName(absCand).constData());
            if (realSpec.isNull())
                throw Root::Exception("Unrecognized spectrum format");

            // Preserve folding flags stored on the DummySpectrum from <cal fold='...'/>
            if (Spectrum* oldDummy = e.peer->getSpectrum()) {
                for (Dimension d = 0; d < oldDummy->getDimCount() && d < realSpec->getDimCount(); ++d)
                    realSpec->setFolding(d, oldDummy->getScale(d).getFolding());
            }

            const QByteArray origStored = !e.peer->getStoredPath().isEmpty()
                ? e.peer->getStoredPath()
                : QByteArray(e.peer->getFilePath());
            const QByteArray origRel = e.peer->getStoredRelPath();

            e.peer->replaceSpectrum(realSpec);

            if (mode == ApplyAndRewriteCaraPaths) {
                e.peer->clearStoredPaths();
            } else {
                e.peer->setStoredPaths(origStored, origRel, true);
            }

            QString fp = e.inferredFromPrefix;
            QString tp = e.inferredToPrefix;
            if (fp.isEmpty() || tp.isEmpty())
                inferPrefixMapping(e.storedPath, absCand, fp, tp);
            if (!fp.isEmpty() && !tp.isEmpty())
                mergeMappingRule(newRules, fp, tp);

            ++applied;
        } catch (const Root::Exception& ex) {
            if (outErrors)
                outErrors->append(QString("%1: %2").arg(e.spectrumName, QString::fromLatin1(ex.what())));
        } catch (...) {
            if (outErrors)
                outErrors->append(QString("%1: unknown error opening spectrum").arg(e.spectrumName));
        }
    }

    if (applied > 0) {
        const QString repoPath = QFile::decodeName(rep->getFilePath());
        if (mode == ApplyAndSaveGlobalMapping && !newRules.isEmpty()) {
            bool preserve = true;
            QList<PathMappingRule> rules = loadGlobalMappings(&preserve);
            for (const PathMappingRule& r : newRules)
                mergeMappingRule(rules, r.fromPrefix, r.toPrefix);
            saveGlobalMappings(rules, true);
        } else if (mode == ApplyAndSaveSidecarMapping && !repoPath.isEmpty() && !newRules.isEmpty()) {
            bool preserve = true;
            QList<PathMappingRule> rules = loadSidecarMappings(repoPath, &preserve);
            for (const PathMappingRule& r : newRules)
                mergeMappingRule(rules, r.fromPrefix, r.toPrefix);
            saveSidecarMappings(repoPath, rules, true);
        } else if (mode == ApplyAndRewriteCaraPaths) {
            rep->touch();
        }
    }

    return applied;
}

// --- Level 3: Portable Project Exporter ---

static QString sanitizePathSegment(const QString& s)
{
    QString out;
    out.reserve(s.size());
    for (QChar ch : s) {
        if (ch.isLetterOrNumber() || ch == '_' || ch == '-' || ch == '.')
            out.append(ch);
        else
            out.append('_');
    }
    while (out.contains("__"))
        out.replace("__", "_");
    return out.trimmed().isEmpty() ? QString("spec") : out;
}

static bool isBrukerCompactAcqMeta(const QString& fn)
{
    static const QRegularExpression rx(
        "^(acqu[0-9]*s?|uxnmr\\..*|format\\..*|audita\\.txt|scon[0-9]*|shimvalues|specpar)$",
        QRegularExpression::CaseInsensitiveOption);
    return rx.match(fn).hasMatch();
}

static bool isBrukerCompactPdataFile(const QString& fn, const QString& primaryMatrixName)
{
    if (fn.compare(primaryMatrixName, Qt::CaseInsensitive) == 0)
        return true;
    static const QRegularExpression rx(
        "^(proc[0-9]*s?|title|outd|clevels|assocs|auditp\\.txt|peaklist\\.xml|dcon.*)$",
        QRegularExpression::CaseInsensitiveOption);
    return rx.match(fn).hasMatch();
}

PortableExportPlan SpectrumPathManager::buildPortableExportPlan(Repository* rep,
                                                                bool includeReprocessingData)
{
    PortableExportPlan plan;
    if (!rep)
        return plan;

    QSet<QString> scheduledSources; // canonical/absolute sourcePath -> avoid copying shared files twice
    QMap<QString, QString> brukerExpDestMap; // canonical expDir -> relative folder under "spectra/"
    QSet<QString> usedExpDestFolders;

    auto scheduleFile = [&](const QString& srcFile, const QString& relDest) {
        QFileInfo fi(srcFile);
        if (!fi.exists() || !fi.isFile())
            return;
        const QString key = fi.canonicalFilePath().isEmpty() ? fi.absoluteFilePath() : fi.canonicalFilePath();
        if (scheduledSources.contains(key))
            return;
        scheduledSources.insert(key);
        PortableCopyItem item;
        item.sourcePath = fi.absoluteFilePath();
        item.relativeDestPath = normalizeSlashes(relDest);
        item.sizeBytes = fi.size();
        plan.filesToCopy.append(item);
        plan.totalBytes += item.sizeBytes;
    };

    std::function<void(const QDir&, const QString&)> scheduleDirRecursive =
        [&](const QDir& dir, const QString& relDestDir) {
            if (!dir.exists())
                return;
            const QFileInfoList list = dir.entryInfoList(
                QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
            for (const QFileInfo& fi : list) {
                const QString name = fi.fileName();
                if (fi.isFile()) {
                    if (name.compare("thumb.png", Qt::CaseInsensitive) == 0)
                        continue;
                    scheduleFile(fi.absoluteFilePath(), relDestDir + "/" + name);
                } else if (fi.isDir()) {
                    scheduleDirRecursive(QDir(fi.absoluteFilePath()), relDestDir + "/" + name);
                }
            }
        };

    const Repository::ProjectMap& projs = rep->getProjects();
    for (auto pit = projs.begin(); pit != projs.end(); ++pit) {
        Project* pro = pit->second;
        if (!pro)
            continue;
        const Project::SpectrumMap& specs = pro->getSpectra();
        for (auto sit = specs.begin(); sit != specs.end(); ++sit) {
            SpectrumPeer* sp = sit->second;
            if (!sp)
                continue;
            if (sp->isDummy()) {
                ++plan.offlineSpectra;
                continue;
            }

            const QFileInfo specFi(QFile::decodeName(sp->getFilePath()));
            if (!specFi.exists() || !specFi.isFile()) {
                ++plan.offlineSpectra;
                continue;
            }
            ++plan.onlineSpectra;

            const QString matrixName = specFi.fileName();
            const QDir procDir(QDir::cleanPath(specFi.absolutePath()));
            const QDir pdataDir(QDir::cleanPath(procDir.filePath("..")));
            const bool isBrukerLayout = isBrukerMatrixFileName(matrixName) &&
                pdataDir.dirName().compare("pdata", Qt::CaseInsensitive) == 0;

            if (isBrukerLayout) {
                const QDir expDir(QDir::cleanPath(pdataDir.filePath("..")));
                const QString procNo = procDir.dirName();
                const QString expNo = expDir.dirName();
                const QString expCanon = QFileInfo(expDir.absolutePath()).canonicalFilePath();

                QString expRelFolder = brukerExpDestMap.value(expCanon);
                if (expRelFolder.isEmpty()) {
                    QString candFolder = "spectra/" + sanitizePathSegment(expNo);
                    if (usedExpDestFolders.contains(candFolder)) {
                        const QString datasetName = QDir(QDir::cleanPath(expDir.filePath(".."))).dirName();
                        candFolder = "spectra/" + sanitizePathSegment(datasetName + "_" + expNo);
                    }
                    int suffix = 2;
                    QString uniqueFolder = candFolder;
                    while (usedExpDestFolders.contains(uniqueFolder))
                        uniqueFolder = candFolder + "_" + QString::number(suffix++);
                    usedExpDestFolders.insert(uniqueFolder);
                    brukerExpDestMap.insert(expCanon, uniqueFolder);
                    expRelFolder = uniqueFolder;

                    // Schedule experiment-level files once per Bruker <expno> directory
                    const QFileInfoList expEntries = expDir.entryInfoList(
                        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
                    for (const QFileInfo& efi : expEntries) {
                        const QString fn = efi.fileName();
                        if (fn.compare("pdata", Qt::CaseInsensitive) == 0)
                            continue; // pdata/<procno> handled below
                        if (includeReprocessingData) {
                            // Copy full raw FID/SER, pulseprogram, shaped pulses, gradients, NUS schedules, lists/, etc.
                            if (efi.isFile()) {
                                if (fn.compare("thumb.png", Qt::CaseInsensitive) != 0)
                                    scheduleFile(efi.absoluteFilePath(), expRelFolder + "/" + fn);
                            } else if (efi.isDir()) {
                                scheduleDirRecursive(QDir(efi.absoluteFilePath()), expRelFolder + "/" + fn);
                            }
                        } else {
                            // Compact mode: copy only lightweight acquisition header metadata (skip fid/ser/lists)
                            if (efi.isFile() && isBrukerCompactAcqMeta(fn))
                                scheduleFile(efi.absoluteFilePath(), expRelFolder + "/" + fn);
                        }
                    }

                    // If reprocessing is requested, also include top-level processing scripts (*.com/*.mac) in parent dataset dir
                    if (includeReprocessingData) {
                        const QDir datasetDir(QDir::cleanPath(expDir.filePath("..")));
                        const QFileInfoList dsFiles = datasetDir.entryInfoList(
                            QStringList() << "*.com" << "*.mac" << "nuslist*",
                            QDir::Files | QDir::Readable);
                        for (const QFileInfo& dfi : dsFiles)
                            scheduleFile(dfi.absoluteFilePath(), QDir::cleanPath(expRelFolder + "/../" + dfi.fileName()));
                    }
                }

                // Schedule target pdata/<procno>/ files
                const QString procRelFolder = expRelFolder + "/pdata/" + sanitizePathSegment(procNo);
                const QFileInfoList procEntries = procDir.entryInfoList(
                    QDir::Files | QDir::NoDotAndDotDot | QDir::Readable);
                for (const QFileInfo& pfi : procEntries) {
                    const QString pfn = pfi.fileName();
                    if (pfn.compare("thumb.png", Qt::CaseInsensitive) == 0)
                        continue;
                    if (includeReprocessingData || isBrukerCompactPdataFile(pfn, matrixName))
                        scheduleFile(pfi.absoluteFilePath(), procRelFolder + "/" + pfn);
                }

                const QString newRel = procRelFolder + "/" + matrixName;
                plan.rewrites.append({pro, sp->getId(), newRel});
                continue;
            }

            // Non-Bruker formats (XEASY .param/.16, CARA .nmr, Sparky .ucsf, NMRPipe .ft*/.pipe, Felix .mat)
            const QString folderName = QString("spectra/%1_%2")
                                           .arg(int(sp->getId()))
                                           .arg(sanitizePathSegment(QString::fromLatin1(sp->getName())));
            const QString newRel = folderName + "/" + matrixName;
            scheduleFile(specFi.absoluteFilePath(), newRel);

            const QString suf = specFi.suffix().toUpper();
            if (suf == "PARAM") {
                // XEASY binary companion (.16 or .32)
                const QString base = specFi.absolutePath() + "/" + specFi.completeBaseName();
                for (const QString& ext : {QString(".16"), QString(".32")}) {
                    if (QFileInfo::exists(base + ext))
                        scheduleFile(base + ext, folderName + "/" + specFi.completeBaseName() + ext);
                }
            } else if (suf == "PIPE" || suf.startsWith("FT")) {
                // NMRPipe: include plane series if split across files + optional FID & *.com scripts
                if (includeReprocessingData) {
                    const QFileInfoList pipeCompanions = procDir.entryInfoList(
                        QStringList() << "*.fid" << "*.com" << "*.sh",
                        QDir::Files | QDir::Readable);
                    for (const QFileInfo& cfi : pipeCompanions)
                        scheduleFile(cfi.absoluteFilePath(), folderName + "/" + cfi.fileName());
                    const QDir fidSubdir(procDir.filePath("fid"));
                    if (fidSubdir.exists())
                        scheduleDirRecursive(fidSubdir, folderName + "/fid");
                }
            }

            plan.rewrites.append({pro, sp->getId(), newRel});
        }
    }

    return plan;
}

static bool streamCopyFile(const QString& srcPath,
                           const QString& dstPath,
                           qint64& ioCopiedBytes,
                           qint64 totalBytes,
                           const QString& relLabel,
                           const SpectrumPathManager::ProgressCallback& progressCb,
                           QString* outError)
{
    QFileInfo dstFi(dstPath);
    QDir().mkpath(dstFi.absolutePath());

    QFile in(srcPath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (outError)
            *outError = QString("Cannot read source file: %1").arg(srcPath);
        return false;
    }
    QFile out(dstPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outError)
            *outError = QString("Cannot write destination file: %1").arg(dstPath);
        return false;
    }

    constexpr qint64 kChunkSize = 4 * 1024 * 1024; // 4 MiB streaming buffer (safe for multi-GB 4D spectra)
    QByteArray buffer(int(kChunkSize), Qt::Uninitialized);
    while (!in.atEnd()) {
        const qint64 n = in.read(buffer.data(), kChunkSize);
        if (n < 0) {
            if (outError)
                *outError = QString("Read error on: %1").arg(srcPath);
            return false;
        }
        if (n == 0)
            break;
        if (out.write(buffer.constData(), n) != n) {
            if (outError)
                *outError = QString("Write error on: %1 (disk full?)").arg(dstPath);
            return false;
        }
        ioCopiedBytes += n;
        if (progressCb && !progressCb(ioCopiedBytes, totalBytes, relLabel)) {
            if (outError)
                *outError = "Export canceled by user";
            return false;
        }
    }
    out.flush();
    return true;
}

bool SpectrumPathManager::exportPortableProject(Repository* rep,
                                                const QString& destDir,
                                                const QString& caraFileName,
                                                bool includeReprocessingData,
                                                QString* outError,
                                                ProgressCallback progressCb)
{
    if (!rep) {
        if (outError)
            *outError = "No active repository";
        return false;
    }
    if (destDir.trimmed().isEmpty()) {
        if (outError)
            *outError = "Destination directory is empty";
        return false;
    }

    QDir rootDir(destDir);
    if (!QDir().mkpath(rootDir.absolutePath())) {
        if (outError)
            *outError = QString("Cannot create destination directory: %1").arg(destDir);
        return false;
    }

    QString outName = caraFileName.trimmed();
    if (outName.isEmpty()) {
        const QString orig = QFileInfo(QFile::decodeName(rep->getFilePath())).fileName();
        outName = orig.isEmpty() ? QString("project.cara") : orig;
    }
    if (!outName.endsWith(".cara", Qt::CaseInsensitive))
        outName += ".cara";

    const PortableExportPlan plan = buildPortableExportPlan(rep, includeReprocessingData);

    // 1) Stream-copy all scheduled spectrum & parameter files
    qint64 copiedBytes = 0;
    for (const PortableCopyItem& item : plan.filesToCopy) {
        const QString dstPath = QDir::cleanPath(rootDir.filePath(item.relativeDestPath));
        if (progressCb && !progressCb(copiedBytes, plan.totalBytes, item.relativeDestPath)) {
            if (outError)
                *outError = "Export canceled by user";
            return false;
        }
        if (!streamCopyFile(item.sourcePath, dstPath, copiedBytes, plan.totalBytes,
                            item.relativeDestPath, progressCb, outError)) {
            return false;
        }
    }

    // 2) Serialize portable .cara with clean relative paths (restoring live SpectrumPeers via RAII!)
    struct SavedPeerState
    {
        SpectrumPeer* peer;
        QByteArray storedPath;
        QByteArray storedRelPath;
        bool preserve;
    };
    QList<SavedPeerState> savedStates;

    for (const PortableExportPlan::SpectrumRewrite& rw : plan.rewrites) {
        if (!rw.project)
            continue;
        const auto& specMap = rw.project->getSpectra();
        const auto sit = specMap.find(rw.spectrumId);
        SpectrumPeer* sp = (sit != specMap.end()) ? sit->second : nullptr;
        if (!sp)
            continue;
        savedStates.append({sp, sp->getStoredPath(), sp->getStoredRelPath(), sp->preserveStoredPaths()});
        const QByteArray relBytes = rw.newRelPath.toLatin1();
        sp->setStoredPaths(relBytes, relBytes, true);
    }

    auto restoreGuard = [&]() {
        for (const SavedPeerState& st : savedStates)
            st.peer->setStoredPaths(st.storedPath, st.storedRelPath, st.preserve);
    };

    const QString destCaraPath = rootDir.filePath(outName);
    try {
        Serializer ser(rep);
        ser.serialize(QFile::encodeName(destCaraPath).constData(), "CARA Portable Project");
    } catch (const Root::Exception& e) {
        restoreGuard();
        if (outError)
            *outError = QString::fromLatin1(e.what());
        return false;
    } catch (...) {
        restoreGuard();
        if (outError)
            *outError = "Failed to serialize portable .cara file";
        return false;
    }

    restoreGuard();
    return true;
}

} // namespace Spec
