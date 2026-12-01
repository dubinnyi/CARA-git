/*
 * Copyright 2000-2015 Rochus Keller <mailto:rkeller@nmr.ch>
 *
 * This file is part of the CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>) NMR Application Framework (NAF) library.
 *
 * GNU General Public License Usage
 * This file may be used under the terms of the GNU General Public
 * License (GPL) versions 2.0 or 3.0 as published by the Free Software
 * Foundation and appearing in the file LICENSE.GPL included in
 * the packaging of this file.
 */

#ifndef _NAF_GUI_FILEDIALOG_H
#define _NAF_GUI_FILEDIALOG_H

#include <QFileDialog>
#include <QString>
#include <QStringList>

namespace Gui
{
	inline QFileDialog::Options openDialogOptions( QFileDialog::Options opts = QFileDialog::Options() )
	{
#if defined(Q_WS_MAC) || defined(Q_OS_MAC)
		// Qt 4 native NSOpenPanel on macOS greys out files with unregistered
		// extensions (e.g. .seq, .prot, .peaks, .bmrb, .cara) and ignores
		// filter switching; use the non-native Qt dialog on macOS.
		opts |= QFileDialog::DontUseNativeDialog;
#endif
		return opts;
	}

	inline QString ensureAllFilesFilter( const QString& filter )
	{
		if( filter.isEmpty() )
			return filter;
		if( filter.contains( "(*)" ) || filter.contains( "(* *.*)" ) || filter.contains( "(*.*)" ) )
			return filter;
		return filter + ";;All Files (*)";
	}

	inline QString getOpenFileName( QWidget* parent, const QString& caption,
		const QString& dir, const QString& filter,
		QString* selectedFilter = 0, QFileDialog::Options options = QFileDialog::Options() )
	{
		return QFileDialog::getOpenFileName( parent, caption, dir,
			ensureAllFilesFilter( filter ), selectedFilter, openDialogOptions( options ) );
	}

	inline QStringList getOpenFileNames( QWidget* parent, const QString& caption,
		const QString& dir, const QString& filter,
		QString* selectedFilter = 0, QFileDialog::Options options = QFileDialog::Options() )
	{
		return QFileDialog::getOpenFileNames( parent, caption, dir,
			ensureAllFilesFilter( filter ), selectedFilter, openDialogOptions( options ) );
	}
}

#endif // _NAF_GUI_FILEDIALOG_H
