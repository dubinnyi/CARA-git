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

#if !defined(_LuaQt3_LuaBox2)
#define _LuaQt3_LuaBox2

#include <LuaQt3/LuaFrame2.h>
#include <QFrame>
#include <QGroupBox>
#include <QButtonGroup>
#include <QAbstractButton>
#include <QBoxLayout>
#include <QGridLayout>
#include <QChildEvent>
#include <QLabel>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QMap>

namespace Lua
{
	class LuaBox2
	{
	public:
		static void install( lua_State *L );
	};

	class LuaHBox2 : public QFrame
	{
	public:
		LuaHBox2( QWidget* p = 0, bool vertical = false );
		static int getMargin(lua_State *L);
		static int setMargin(lua_State *L);
		static int setSpacing(lua_State *L);
	protected:
		void childEvent( QChildEvent* e ) override;
		QBoxLayout* d_layout;
	};

	class LuaVBox2 : public LuaHBox2
	{
	public:
		LuaVBox2( QWidget* p = 0 ) : LuaHBox2( p, true ) {}
	};

	class LuaGrid2 : public QFrame
	{
	public:
		LuaGrid2( int n = 1, Qt::Orientation ori = Qt::Horizontal, QWidget* p = 0 );
		static int getMargin(lua_State *L);
		static int setMargin(lua_State *L);
		static int setSpacing(lua_State *L);
	protected:
		void childEvent( QChildEvent* e ) override;
		QGridLayout* d_layout;
		int d_n;
		Qt::Orientation d_ori;
		int d_count;
	};

	class LuaGroupBox2 : public QGroupBox
	{
	public:
		LuaGroupBox2( QWidget* p = 0 );
		LuaGroupBox2( int strips, Qt::Orientation ori, const QString& title, QWidget* p = 0 );
		void setColumns( int n );
		void setOrientation( Qt::Orientation ori );
		void addSpace( int size );

		static int getMargin(lua_State *L);
		static int setMargin(lua_State *L);
		static int addSpace(lua_State *L);
		static int setOrientation(lua_State *L);
		static int setColumns(lua_State *L);
		static int setAlignment(lua_State *L);
		static int setTitle(lua_State *L);
	protected:
		void childEvent( QChildEvent* e ) override;
		void relayout();
		QGridLayout* d_layout;
		int d_strips;
		Qt::Orientation d_ori;
		QList<QWidget*> d_children;
	};

	class LuaButtonGroup2 : public LuaGroupBox2
	{
		Q_OBJECT
	public:
		static int addButton(lua_State *L);
		static int setExclusive(lua_State *L);
		LuaButtonGroup2(QWidget* p = 0);
		QButtonGroup* group() const { return d_bg; }
		int insertButton( QAbstractButton* b, int id = -1 );
	protected:
		void childEvent( QChildEvent* e ) override;
	protected slots:
		void _clicked( int id );
	private:
		QButtonGroup* d_bg;
		int d_nextId;
	};

	class LuaLabel2 : public QLabel
	{
	public:
		LuaLabel2( const char* str, QWidget* p ):QLabel( QString::fromLatin1(str), p ) {}

		static int getMargin(lua_State *L);
		static int setMargin(lua_State *L);
		static int setBuddy(lua_State *L);
		static int setIndent(lua_State *L);
		static int setAlignment(lua_State *L);
		static int setText(lua_State *L);
	};

	class LuaMenuBar2 : public QMenuBar
	{
		Q_OBJECT
	public:
		static int isEnabled(lua_State *L);
		static int setEnabled(lua_State *L);
		static int removeMenu(lua_State *L);
		int registerAction( QAction* a, int id = -1 );
		QAction* findAction( int id ) const;
		void removeActionById( int id );
		LuaMenuBar2(QWidget* p = 0):QMenuBar(p), d_nextId(1)
		{
			connect( this, SIGNAL( triggered( QAction* ) ),
				this, SLOT( _triggered( QAction* ) ) );
		}
	protected slots:
		void _triggered( QAction* a );
		void _activated( int itemId );
	private:
		QMap<int, QAction*> d_actions;
		int d_nextId;
	};

	class LuaPopupMenu2 : public QMenu
	{
		Q_OBJECT
	public:
		static int setIcon(lua_State *L);
		static int getText(lua_State *L);
		static int insertSubmenu(lua_State * L);
		static int setAccel(lua_State *L);
		static int isChecked(lua_State *L);
		static int setChecked(lua_State *L);
		static int isEnabled(lua_State *L);
		static int setEnabled(lua_State *L);
		static int setWhatsThis(lua_State *L);
		static int setText(lua_State *L);
		static int removeItem(lua_State *L);
		static int insertItem(lua_State *L);
		int registerAction( QAction* a, int id = -1 );
		QAction* findAction( int id ) const;
		void removeActionById( int id );
		LuaPopupMenu2(QWidget* p = 0):QMenu( p ), d_nextId(1)
		{
			connect( this, SIGNAL( triggered( QAction* ) ), this, SLOT( _triggered( QAction* ) ) );
			connect( this, SIGNAL( aboutToShow() ), this, SLOT( _aboutToShow() ) );
		}
	protected slots:
		void _triggered( QAction* a );
		void _activated( int itemId );
		void _aboutToShow();
	private:
		QMap<int, QAction*> d_actions;
		int d_nextId;
	};
}

#endif
