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

#if !defined(LuaQt2_Frame2)
#define LuaQt2_Frame2

#include <LuaQt3/LuaWidget2.h>
#include <QFrame>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextBrowser>
#include <QSplitter>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QKeyEvent>
#include <Script/CodeEditor.h>

class _LuaListItem;

namespace Lua
{
	class LuaFrame2 : public QFrame
	{
	public:
		LuaFrame2( QWidget* p = 0 ) : QFrame( p ) {}
		static const luaL_reg methods[];
		static void install( lua_State *L );

		static int getMargin(lua_State *L);
		static int setMargin(lua_State *L);
	};

	class LuaScrollView2 : public QScrollArea
	{
		Q_OBJECT
	public:
		static const luaL_reg methods[];
		static void install( lua_State *L );

		static int center(lua_State *L);
		static int ensureVisible(lua_State *L);
		static int scrollTo(lua_State *L);
		static int scrollBy(lua_State *L);
		static int resizeContents(lua_State *L);
		static int removeChild(lua_State *L);
		static int moveChild(lua_State *L);
		static int addChild(lua_State *L);
		LuaScrollView2(QWidget* p = 0 ):QScrollArea(p)
		{
			setWidgetResizable( true );
			connect( horizontalScrollBar(), SIGNAL( valueChanged( int ) ),
				this, SLOT( _scrolled() ) );
			connect( verticalScrollBar(), SIGNAL( valueChanged( int ) ),
				this, SLOT( _scrolled() ) );
		}
	protected slots:
		void _scrolled();
		void _contentsMoving( int x, int y );
	};

	class LuaTextView2 : public QTextBrowser
	{
	public:
		LuaTextView2( QWidget* p = 0 ) : QTextBrowser( p ) {}
		static const luaL_reg methods[];
		static void install( lua_State *L );

		static int getText(lua_State *L);
		static int setText(lua_State *L);
	};

	class LuaSplitter2 : public QSplitter
	{
	public:
		static const luaL_reg methods[];
		static void install( lua_State *L );

		static int getMargin(lua_State *L);
		static int setMargin(lua_State *L);
		static int setOrientation(lua_State *L);
	};

	class LuaWidgetStack2 : public QStackedWidget
	{
	public:
		LuaWidgetStack2( QWidget* p = 0 ) : QStackedWidget( p ) {}
		static const luaL_reg methods[];
		static void install( lua_State *L );

		static int setTopWidget(lua_State *L);
		static int getTopWidget(lua_State *L);
		static int addWidget(lua_State *L);
	};

	class LuaMultiLineEdit2 : public QPlainTextEdit
	{
		Q_OBJECT
	public:
		static const luaL_reg methods[];
		static void install( lua_State *L );

		static int setReadOnly(lua_State *L);
		static int setText(lua_State *L);
		static int getText(lua_State *L);
		static int setWordWrap(lua_State *L);
		static int isEdited(lua_State *L);
		static int setEdited(lua_State *L);
		static int setAlignment(lua_State *L);
		static int insertLine(lua_State *L);
		static int getLine(lua_State *L);
		static int getLineCount(lua_State *L);
		LuaMultiLineEdit2(QWidget* p = 0):QPlainTextEdit( p )
		{
			connect( this, SIGNAL( textChanged() ), this, SLOT( _textChanged() ) );
		}
	protected:
		void keyPressEvent( QKeyEvent* e ) override
		{
			QPlainTextEdit::keyPressEvent( e );
			if( e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter )
				_returnPressed();
		}
	protected slots:
		void _textChanged();
		void _returnPressed();
	};

	class LuaCodeEditor : public Lua::CodeEditor
	{
	public:
		static const luaL_reg methods[];
		static void install( lua_State *L );
		static void create(lua_State *L, QWidget* parent );

		static int getText(lua_State *L);
		static int setText(lua_State *L);
	};
}

#endif
