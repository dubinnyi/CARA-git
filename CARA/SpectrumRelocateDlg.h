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

#ifndef CARA_SPECTRUM_RELOCATE_DLG_H
#define CARA_SPECTRUM_RELOCATE_DLG_H

#include <Spec/SpectrumPathManager.h>
#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace Spec
{
class Repository;
}

class SpectrumRelocateDlg : public QDialog
{
    Q_OBJECT
public:
    explicit SpectrumRelocateDlg(Spec::Repository* rep, QWidget* parent = nullptr);

    int appliedCount() const { return d_appliedCount; }

private Q_SLOTS:
    void onScanDirectory();
    void onLocateSelectedFile();
    void onEditGlobalMappings();
    void onApply();

private:
    void refreshTable();
    void updateStatusBanner();

    Spec::Repository* d_rep = nullptr;
    QList<Spec::MissingSpectrumEntry> d_entries;
    QStringList d_searchRoots;
    int d_appliedCount = 0;

    QLabel* d_statusLabel = nullptr;
    QTreeWidget* d_tree = nullptr;
    QComboBox* d_modeCombo = nullptr;
    QPushButton* d_locateBtn = nullptr;
    QPushButton* d_applyBtn = nullptr;
};

class PortableExportDlg : public QDialog
{
    Q_OBJECT
public:
    explicit PortableExportDlg(Spec::Repository* rep, QWidget* parent = nullptr);

private Q_SLOTS:
    void onBrowseDest();
    void updateEstimate();
    void onExport();

private:
    Spec::Repository* d_rep = nullptr;
    QLineEdit* d_destDirEdit = nullptr;
    QLineEdit* d_fileNameEdit = nullptr;
    QCheckBox* d_reprocCheck = nullptr;
    QLabel* d_estimateLabel = nullptr;
    QPushButton* d_exportBtn = nullptr;
};

#endif // CARA_SPECTRUM_RELOCATE_DLG_H
