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

#ifndef NAF_ROOT_TEXTFILE_H
#define NAF_ROOT_TEXTFILE_H

#include <QByteArray>
#include <QFile>
#include <QString>

namespace Root
{
	// Normalize text data loaded from any OS (Windows/macOS/Linux):
	// - Decode UTF-16 LE/BE BOM (e.g. Windows Notepad "Unicode" / Excel "Unicode Text") to UTF-8
	// - Strip UTF-8 BOM (EF BB BF)
	// - Normalize Windows CRLF (\r\n) and classic Mac CR (\r) line endings to LF (\n)
	inline void normalizeTextData( QByteArray& data )
	{
		if( data.size() >= 2 )
		{
			const unsigned char b0 = static_cast<unsigned char>( data[0] );
			const unsigned char b1 = static_cast<unsigned char>( data[1] );
			if( ( b0 == 0xFF && b1 == 0xFE ) || ( b0 == 0xFE && b1 == 0xFF ) )
			{
				const bool le = ( b0 == 0xFF );
				QString u16;
				const int pairs = ( data.size() - 2 ) / 2;
				u16.reserve( pairs );
				for( int i = 2; i + 1 < data.size(); i += 2 )
				{
					const unsigned char c0 = static_cast<unsigned char>( data[i] );
					const unsigned char c1 = static_cast<unsigned char>( data[i + 1] );
					const ushort code = le ? ushort( ushort( c0 ) | ( ushort( c1 ) << 8 ) )
					                       : ushort( ( ushort( c0 ) << 8 ) | ushort( c1 ) );
					u16.append( QChar( code ) );
				}
				data = u16.toUtf8();
			}
		}
		if( data.size() >= 3 &&
			static_cast<unsigned char>( data[0] ) == 0xEF &&
			static_cast<unsigned char>( data[1] ) == 0xBB &&
			static_cast<unsigned char>( data[2] ) == 0xBF )
		{
			data.remove( 0, 3 );
		}
		data.replace( "\r\n", "\n" );
		data.replace( '\r', '\n' );
	}

	inline bool readTextFile( const QString& path, QByteArray& out )
	{
		QFile file( path );
		if( !file.open( QIODevice::ReadOnly ) )
			return false;
		out = file.readAll();
		file.close();
		normalizeTextData( out );
		return true;
	}

	inline bool readTextFile( const char* encodedPath, QByteArray& out )
	{
		if( encodedPath == 0 )
			return false;
		return readTextFile( QFile::decodeName( encodedPath ), out );
	}
}

#endif // NAF_ROOT_TEXTFILE_H
