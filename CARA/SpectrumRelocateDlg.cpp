/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of CARA (Computer Aided Resonance Assignment).
 *
 * GNU General Public License Usage
 * This file may be used under the terms of the GNU General Public
 * License (GPL) versions 2.0 or 3.0 as published by the Free Software
 * Foundation.
 */

#include "SpectrumRelocateDlg.h"

#include <Root/Application.h>
#include <Spec/Factory.h>
#include <Spec/Repository.h>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

using namespace Spec;

static QString formatByteSize(qint64 bytes)
{
    if (bytes < 1024)
        return QString("%1 B").arg(bytes);
    if (bytes < 1024LL * 1024LL)
        return QString("%1 KB").arg(double(bytes) / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024LL * 1024LL)
        return QString("%1 MB").arg(double(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
    return QString("%1 GB").arg(double(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

// Small helper dialog to view/remove/add global prefix mappings (`path_maps.json`)
class GlobalPathMappingsDlg : public QDialog
{
public:
    explicit GlobalPathMappingsDlg(QWidget* parent = nullptr)
        : QDialog(parent)
    {
        setWindowTitle(tr("Global Spectrum Path Mappings (This Computer)"));
        resize(720, 380);

        auto* vbox = new QVBoxLayout(this);
        auto* info = new QLabel(
            tr("Prefix mappings translate spectrum paths from other computers/OSes (e.g. <b>H:/data</b> -> "
               "<b>/mnt/nmr/data</b>) automatically without modifying the <code>.cara</code> file.<br>"
               "Config file: <code>%1</code>").arg(SpectrumPathManager::globalConfigFilePath()),
            this);
        info->setWordWrap(true);
        vbox->addWidget(info);

        d_tree = new QTreeWidget(this);
        d_tree->setColumnCount(2);
        d_tree->setHeaderLabels({tr("Stored Prefix (From)"), tr("Local Prefix (To)")});
        d_tree->setRootIsDecorated(false);
        d_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        d_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        vbox->addWidget(d_tree, 1);

        auto* addRow = new QHBoxLayout();
        d_fromEdit = new QLineEdit(this);
        d_fromEdit->setPlaceholderText(tr("e.g. H:/data"));
        d_toEdit = new QLineEdit(this);
        d_toEdit->setPlaceholderText(tr("e.g. /home/user/nmr_data"));
        auto* browseBtn = new QPushButton(tr("Browse..."), this);
        auto* addBtn = new QPushButton(tr("Add / Update"), this);
        auto* removeBtn = new QPushButton(tr("Remove Selected"), this);
        addRow->addWidget(d_fromEdit, 1);
        addRow->addWidget(new QLabel("->", this));
        addRow->addWidget(d_toEdit, 1);
        addRow->addWidget(browseBtn);
        addRow->addWidget(addBtn);
        addRow->addWidget(removeBtn);
        vbox->addLayout(addRow);

        d_preserveCheck = new QCheckBox(
            tr("Preserve original paths inside .cara when saving (recommended for cross-OS collaboration)"),
            this);
        vbox->addWidget(d_preserveCheck);

        bool preserve = true;
        const QList<PathMappingRule> rules = SpectrumPathManager::loadGlobalMappings(&preserve);
        d_preserveCheck->setChecked(preserve);
        for (const PathMappingRule& r : rules) {
            auto* it = new QTreeWidgetItem(d_tree);
            it->setText(0, r.fromPrefix);
            it->setText(1, r.toPrefix);
        }

        connect(browseBtn, &QPushButton::clicked, this, [this]() {
            const QString dir = QFileDialog::getExistingDirectory(this, tr("Select Local Spectrum Root Directory"));
            if (!dir.isEmpty())
                d_toEdit->setText(SpectrumPathManager::normalizeSlashes(dir));
        });
        connect(addBtn, &QPushButton::clicked, this, [this]() {
            const QString from = SpectrumPathManager::normalizeSlashes(d_fromEdit->text());
            const QString to = SpectrumPathManager::normalizeSlashes(d_toEdit->text());
            if (from.isEmpty() || to.isEmpty())
                return;
            for (int i = 0; i < d_tree->topLevelItemCount(); ++i) {
                QTreeWidgetItem* it = d_tree->topLevelItem(i);
                if (it->text(0).compare(from, Qt::CaseInsensitive) == 0) {
                    it->setText(1, to);
                    d_fromEdit->clear();
                    d_toEdit->clear();
                    return;
                }
            }
            auto* it = new QTreeWidgetItem(d_tree);
            it->setText(0, from);
            it->setText(1, to);
            d_fromEdit->clear();
            d_toEdit->clear();
        });
        connect(removeBtn, &QPushButton::clicked, this, [this]() {
            delete d_tree->currentItem();
        });

        auto* box = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        connect(box, &QDialogButtonBox::accepted, this, [this]() {
            QList<PathMappingRule> out;
            for (int i = 0; i < d_tree->topLevelItemCount(); ++i) {
                QTreeWidgetItem* it = d_tree->topLevelItem(i);
                out.append({it->text(0), it->text(1)});
            }
            SpectrumPathManager::saveGlobalMappings(out, d_preserveCheck->isChecked());
            accept();
        });
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        vbox->addWidget(box);
    }

private:
    QTreeWidget* d_tree = nullptr;
    QLineEdit* d_fromEdit = nullptr;
    QLineEdit* d_toEdit = nullptr;
    QCheckBox* d_preserveCheck = nullptr;
};

// ============================================================================
// SpectrumRelocateDlg
// ============================================================================

SpectrumRelocateDlg::SpectrumRelocateDlg(Repository* rep, QWidget* parent)
    : QDialog(parent), d_rep(rep)
{
    setWindowTitle(tr("Relocate Missing Spectra"));
    resize(980, 520);

    auto* vbox = new QVBoxLayout(this);

    d_statusLabel = new QLabel(this);
    d_statusLabel->setWordWrap(true);
    vbox->addWidget(d_statusLabel);

    auto* toolRow = new QHBoxLayout();
    auto* scanBtn = new QPushButton(tr("Scan Directory for Spectra..."), this);
    d_locateBtn = new QPushButton(tr("Locate Selected Spectrum..."), this);
    auto* mappingsBtn = new QPushButton(tr("Global Path Mappings..."), this);
    toolRow->addWidget(scanBtn);
    toolRow->addWidget(d_locateBtn);
    toolRow->addStretch(1);
    toolRow->addWidget(mappingsBtn);
    vbox->addLayout(toolRow);

    d_tree = new QTreeWidget(this);
    d_tree->setColumnCount(5);
    d_tree->setHeaderLabels({
        tr("Project / ID"),
        tr("Spectrum"),
        tr("Stored Path in .cara"),
        tr("Proposed Local File"),
        tr("Fingerprint Verification")
    });
    d_tree->setRootIsDecorated(false);
    d_tree->setAlternatingRowColors(true);
    d_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    d_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    d_tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    d_tree->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    d_tree->header()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    vbox->addWidget(d_tree, 1);

    auto* modeRow = new QHBoxLayout();
    modeRow->addWidget(new QLabel(tr("Persistence mode:"), this));
    d_modeCombo = new QComboBox(this);
    d_modeCombo->addItem(tr("Remember prefix rule on this computer (path_maps.json) & keep original .cara paths"),
                         int(SpectrumPathManager::ApplyAndSaveGlobalMapping));
    d_modeCombo->addItem(tr("Save sidecar (<project>.cara.paths.json) & keep original .cara paths"),
                         int(SpectrumPathManager::ApplyAndSaveSidecarMapping));
    d_modeCombo->addItem(tr("Rewrite spectrum paths directly inside .cara repository"),
                         int(SpectrumPathManager::ApplyAndRewriteCaraPaths));
    modeRow->addWidget(d_modeCombo, 1);
    vbox->addLayout(modeRow);

    auto* btnRow = new QHBoxLayout();
    auto* offlineBtn = new QPushButton(tr("Work Offline (Ignore)"), this);
    d_applyBtn = new QPushButton(tr("Apply Relocations"), this);
    d_applyBtn->setDefault(true);
    btnRow->addWidget(offlineBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(d_applyBtn);
    vbox->addLayout(btnRow);

    connect(scanBtn, &QPushButton::clicked, this, &SpectrumRelocateDlg::onScanDirectory);
    connect(d_locateBtn, &QPushButton::clicked, this, &SpectrumRelocateDlg::onLocateSelectedFile);
    connect(d_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem*, int) {
        onLocateSelectedFile();
    });
    connect(mappingsBtn, &QPushButton::clicked, this, &SpectrumRelocateDlg::onEditGlobalMappings);
    connect(offlineBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(d_applyBtn, &QPushButton::clicked, this, &SpectrumRelocateDlg::onApply);

    // Populate entries and automatically scan the .cara repository's own directory + effective rules
    d_entries = SpectrumPathManager::collectMissingSpectra(d_rep);
    const QString repoPath = d_rep ? QFile::decodeName(d_rep->getFilePath()) : QString();
    if (!repoPath.isEmpty()) {
        const QFileInfo rfi(repoPath);
        if (rfi.absoluteDir().exists())
            d_searchRoots << rfi.absolutePath();
    }
    const QList<PathMappingRule> rules = SpectrumPathManager::effectiveMappings(repoPath);
    if (!d_entries.isEmpty())
        SpectrumPathManager::proposeRelocations(d_entries, d_searchRoots, rules);

    refreshTable();
}

void SpectrumRelocateDlg::refreshTable()
{
    d_tree->clear();
    int matchedCount = 0;

    for (int i = 0; i < d_entries.size(); ++i) {
        const MissingSpectrumEntry& e = d_entries[i];
        auto* it = new QTreeWidgetItem(d_tree);
        it->setData(0, Qt::UserRole, i);
        it->setText(0, QString("%1 #%2").arg(e.projectName).arg(int(e.spectrumId)));
        it->setText(1, QString("%1 (%2)").arg(e.spectrumName, e.spectrumTypeName));
        it->setText(2, e.storedPath);
        it->setToolTip(2, e.storedPath);

        if (!e.proposedPath.isEmpty() && e.verification.status != CandidateVerification::Incompatible) {
            ++matchedCount;
            it->setText(3, e.proposedPath);
            it->setToolTip(3, e.proposedPath);
            it->setText(4, e.verification.summary);
            const QColor clr = (e.verification.status == CandidateVerification::ExactFingerprint)
                ? QColor(30, 125, 50)
                : QColor(175, 110, 0);
            it->setForeground(3, clr);
            it->setForeground(4, clr);
        } else {
            it->setText(3, tr("<not located>"));
            it->setText(4, e.verification.summary.isEmpty() ? tr("Offline") : e.verification.summary);
            it->setForeground(3, QColor(Qt::gray));
            it->setForeground(4, QColor(Qt::gray));
        }
    }

    if (d_tree->topLevelItemCount() > 0 && !d_tree->currentItem())
        d_tree->setCurrentItem(d_tree->topLevelItem(0));

    d_locateBtn->setEnabled(!d_entries.isEmpty());
    d_applyBtn->setEnabled(matchedCount > 0);
    updateStatusBanner();
}

void SpectrumRelocateDlg::updateStatusBanner()
{
    if (d_entries.isEmpty()) {
        d_statusLabel->setText(tr("<b>All spectra in this repository are online.</b> "
                                  "You can manage computer-wide prefix rules via <i>Global Path Mappings...</i>"));
        return;
    }
    int verified = 0;
    for (const MissingSpectrumEntry& e : d_entries) {
        if (!e.proposedPath.isEmpty() && e.verification.status != CandidateVerification::Incompatible)
            ++verified;
    }
    d_statusLabel->setText(
        tr("<b>%1 spectrum(s) could not be found at their stored paths.</b> "
           "Automatically matched and header-verified: <b>%2 / %1</b>. "
           "Select a base folder via <i>Scan Directory...</i> (or double-click a row) to link remaining spectra, "
           "or click <i>Work Offline</i> to continue without spectrum contours.")
            .arg(d_entries.size())
            .arg(verified));
}

void SpectrumRelocateDlg::onScanDirectory()
{
    const QString startDir = !d_searchRoots.isEmpty()
        ? d_searchRoots.last()
        : QString::fromLocal8Bit(Root::AppAgent::getCurrentDir());
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Base Directory Containing Spectra"), startDir);
    if (dir.isEmpty())
        return;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (!d_searchRoots.contains(dir))
        d_searchRoots.prepend(dir);
    const QString repoPath = d_rep ? QFile::decodeName(d_rep->getFilePath()) : QString();
    SpectrumPathManager::proposeRelocations(
        d_entries, d_searchRoots, SpectrumPathManager::effectiveMappings(repoPath));
    QApplication::restoreOverrideCursor();
    refreshTable();
}

void SpectrumRelocateDlg::onLocateSelectedFile()
{
    QTreeWidgetItem* cur = d_tree->currentItem();
    if (!cur)
        return;
    const int idx = cur->data(0, Qt::UserRole).toInt();
    if (idx < 0 || idx >= d_entries.size())
        return;

    MissingSpectrumEntry& target = d_entries[idx];
    const QString startDir = !d_searchRoots.isEmpty()
        ? d_searchRoots.first()
        : QString::fromLocal8Bit(Root::AppAgent::getCurrentDir());
    const QString fn = QFileDialog::getOpenFileName(
        this,
        tr("Locate Spectrum '%1' (%2)").arg(target.spectrumName, target.spectrumTypeName),
        startDir,
        Spectrum::s_fileFilter);
    if (fn.isEmpty())
        return;

    const CandidateVerification v = SpectrumPathManager::verifyCandidate(target.peer, fn);
    if (v.status == CandidateVerification::Incompatible) {
        QMessageBox::warning(this, tr("Incompatible Spectrum"),
                             tr("Selected file does not match '%1':\n%2").arg(target.spectrumName, v.summary));
        return;
    }

    target.proposedPath = QFileInfo(fn).absoluteFilePath();
    target.verification = v;
    QList<PathMappingRule> extra;
    if (SpectrumPathManager::inferPrefixMapping(
            target.storedPath, target.proposedPath, target.inferredFromPrefix, target.inferredToPrefix)) {
        extra.append({target.inferredFromPrefix, target.inferredToPrefix});
        if (!d_searchRoots.contains(target.inferredToPrefix))
            d_searchRoots.prepend(target.inferredToPrefix);
    } else {
        const QString parentDir = QFileInfo(fn).absolutePath();
        if (!d_searchRoots.contains(parentDir))
            d_searchRoots.prepend(parentDir);
    }

    // Automatically propagate inferred rule / directory to all other missing spectra!
    QApplication::setOverrideCursor(Qt::WaitCursor);
    SpectrumPathManager::proposeRelocations(d_entries, d_searchRoots, extra);
    QApplication::restoreOverrideCursor();
    refreshTable();
}

void SpectrumRelocateDlg::onEditGlobalMappings()
{
    GlobalPathMappingsDlg dlg(this);
    if (dlg.exec() == QDialog::Accepted && !d_entries.isEmpty()) {
        const QString repoPath = d_rep ? QFile::decodeName(d_rep->getFilePath()) : QString();
        SpectrumPathManager::proposeRelocations(
            d_entries, d_searchRoots, SpectrumPathManager::effectiveMappings(repoPath));
        refreshTable();
    }
}

void SpectrumRelocateDlg::onApply()
{
    const auto mode = static_cast<SpectrumPathManager::ApplyMode>(d_modeCombo->currentData().toInt());
    QStringList errors;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    d_appliedCount = SpectrumPathManager::applyRelocations(d_rep, d_entries, mode, &errors);
    QApplication::restoreOverrideCursor();

    if (!errors.isEmpty()) {
        QMessageBox::warning(this, tr("Relocate Spectra"),
                             tr("Relocated %1 spectrum(s), with warnings:\n%2")
                                 .arg(d_appliedCount)
                                 .arg(errors.join("\n")));
    }

    // Refresh remaining missing list; close automatically if all were resolved
    d_entries = SpectrumPathManager::collectMissingSpectra(d_rep);
    if (d_entries.isEmpty()) {
        accept();
    } else {
        refreshTable();
    }
}

// ============================================================================
// PortableExportDlg
// ============================================================================

PortableExportDlg::PortableExportDlg(Repository* rep, QWidget* parent)
    : QDialog(parent), d_rep(rep)
{
    setWindowTitle(tr("Export Portable CARA Project"));
    resize(660, 320);

    auto* vbox = new QVBoxLayout(this);

    auto* intro = new QLabel(
        tr("Creates a self-contained, cross-platform project folder containing the <code>.cara</code> "
           "repository and its spectra under <code>spectra/</code> using clean relative paths "
           "(ready for Linux, macOS, and Windows)."),
        this);
    intro->setWordWrap(true);
    vbox->addWidget(intro);

    auto* form = new QFormLayout();

    auto* dirRow = new QHBoxLayout();
    d_destDirEdit = new QLineEdit(this);
    d_destDirEdit->setPlaceholderText(tr("Select empty target folder..."));
    auto* browseBtn = new QPushButton(tr("Browse..."), this);
    dirRow->addWidget(d_destDirEdit, 1);
    dirRow->addWidget(browseBtn);
    form->addRow(tr("Destination folder:"), dirRow);

    d_fileNameEdit = new QLineEdit(this);
    const QString curPath = d_rep ? QFile::decodeName(d_rep->getFilePath()) : QString();
    const QString defaultName = curPath.isEmpty() ? QString("project.cara") : QFileInfo(curPath).fileName();
    d_fileNameEdit->setText(defaultName);
    form->addRow(tr("Repository filename:"), d_fileNameEdit);

    vbox->addLayout(form);

    d_reprocCheck = new QCheckBox(
        tr("Include raw FID/SER and files required for reprocessing"),
        this);
    d_reprocCheck->setChecked(false);
    vbox->addWidget(d_reprocCheck);

    auto* reprocHint = new QLabel(
        tr("<small>When unchecked (compact): copies processed matrices (<code>2rr</code>/<code>3rrr</code>/<code>4rrrr</code>, "
           "<code>.param</code>/<code>.16</code>, <code>.nmr</code>, <code>.ucsf</code>, <code>.ft*</code>) plus "
           "acquisition/processing headers.<br>"
           "When checked: also bundles time-domain <code>fid</code>/<code>ser</code>, <code>pulseprogram</code>, "
           "shaped pulses/gradients (<code>spnam*</code>, <code>gpnam*</code>, <code>cpdprg*</code>, <code>lists/</code>), "
           "NUS/delay lists (<code>nuslist</code>, <code>vdlist</code>, <code>vclist</code>), imaginary components, "
           "and processing scripts (<code>*.com</code>).</small>"),
        this);
    reprocHint->setWordWrap(true);
    vbox->addWidget(reprocHint);

    d_estimateLabel = new QLabel(this);
    d_estimateLabel->setWordWrap(true);
    vbox->addWidget(d_estimateLabel);
    vbox->addStretch(1);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    d_exportBtn = box->addButton(tr("Export Project"), QDialogButtonBox::AcceptRole);
    d_exportBtn->setDefault(true);
    vbox->addWidget(box);

    connect(browseBtn, &QPushButton::clicked, this, &PortableExportDlg::onBrowseDest);
    connect(d_reprocCheck, &QCheckBox::toggled, this, &PortableExportDlg::updateEstimate);
    connect(d_exportBtn, &QPushButton::clicked, this, &PortableExportDlg::onExport);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateEstimate();
}

void PortableExportDlg::onBrowseDest()
{
    const QString startDir = QString::fromLocal8Bit(Root::AppAgent::getCurrentDir());
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Destination Folder for Portable Project"), startDir);
    if (!dir.isEmpty())
        d_destDirEdit->setText(dir);
}

void PortableExportDlg::updateEstimate()
{
    const PortableExportPlan plan = SpectrumPathManager::buildPortableExportPlan(
        d_rep, d_reprocCheck->isChecked());
    QString msg = tr("<b>Bundle summary:</b> %1 online spectrum(s), %2 files, total size <b>%3</b>")
                      .arg(plan.onlineSpectra)
                      .arg(plan.filesToCopy.size())
                      .arg(formatByteSize(plan.totalBytes));
    if (plan.offlineSpectra > 0) {
        msg += tr(" <span style='color:#b26a00;'>(%1 offline spectrum(s) will keep their stored path metadata)</span>")
                   .arg(plan.offlineSpectra);
    }
    d_estimateLabel->setText(msg);
}

void PortableExportDlg::onExport()
{
    const QString destDir = d_destDirEdit->text().trimmed();
    if (destDir.isEmpty()) {
        QMessageBox::warning(this, tr("Export Portable Project"),
                             tr("Please choose a destination folder."));
        return;
    }

    const PortableExportPlan plan = SpectrumPathManager::buildPortableExportPlan(
        d_rep, d_reprocCheck->isChecked());

    QProgressDialog progress(tr("Exporting portable CARA project..."), tr("Cancel"), 0, 1000, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(200);

    QString errMsg;
    const bool ok = SpectrumPathManager::exportPortableProject(
        d_rep,
        destDir,
        d_fileNameEdit->text().trimmed(),
        d_reprocCheck->isChecked(),
        &errMsg,
        [&progress](qint64 copied, qint64 total, const QString& relFile) -> bool {
            if (total > 0)
                progress.setValue(int((copied * 1000LL) / total));
            progress.setLabelText(QObject::tr("Copying %1 (%2 / %3)")
                                      .arg(relFile, formatByteSize(copied), formatByteSize(total)));
            QApplication::processEvents();
            return !progress.wasCanceled();
        });

    progress.setValue(1000);
    if (!ok) {
        QMessageBox::critical(this, tr("Export Failed"), errMsg);
        return;
    }

    QMessageBox::information(
        this,
        tr("Export Complete"),
        tr("Portable project exported to:\n%1\n\nCopied %2 files (%3).")
            .arg(QDir::toNativeSeparators(destDir))
            .arg(plan.filesToCopy.size())
            .arg(formatByteSize(plan.totalBytes)));
    accept();
}
