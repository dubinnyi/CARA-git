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

#include "LuaFrame2.h"
#include <Root/Exception.h>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextOption>
using namespace Lua;

const luaL_reg LuaFrame2::methods[] =
{
	{"getMargin",  LuaFrame2::getMargin },
	{"setMargin",  LuaFrame2::setMargin },
	{0,0}
};

void LuaFrame2::install( lua_State *L )
{
	QtObject<LuaFrame2,QFrame,NotCreatable>::install( L, "Frame", methods );
}

int LuaFrame2::setMargin(lua_State *L)
{
	QFrame* obj = QtObject<QFrame>::check( L, 1 );
	int m = int( luaL_checknumber( L, 2 ) );
	obj->setContentsMargins( m, m, m, m );
	return 0;
}

int LuaFrame2::getMargin(lua_State *L)
{
	QFrame* obj = QtObject<QFrame>::check( L, 1 );
	lua_pushnumber( L, obj->contentsMargins().left() );
	return 1;
}

//////////////////////////////////////////////////////////////////////
const luaL_reg LuaScrollView2::methods[] =
{
	{"center",  LuaScrollView2::center },
	{"ensureVisible",  LuaScrollView2::ensureVisible },
	{"scrollTo",  LuaScrollView2::scrollTo },
	{"scrollBy",  LuaScrollView2::scrollBy },
	{"resizeContents",  LuaScrollView2::resizeContents },
	{"removeChild",  LuaScrollView2::removeChild },
	{"moveChild",  LuaScrollView2::moveChild },
	{"addChild",  LuaScrollView2::addChild },
	{0,0}
};

void LuaScrollView2::install( lua_State *L )
{
	QtObject<LuaScrollView2,QScrollArea,NotCreatable>::install( L, "ScrollView", methods );
}

int LuaScrollView2::addChild(lua_State *L)
{
	QScrollArea* obj = QtObject<QScrollArea>::check( L, 1 );
	QWidget* w = QtObject<QWidget>::check( L, 2 );
	int x = 0;
	int y = 0;
	if( lua_gettop(L) > 2 )
	{
		x = int( luaL_checknumber( L, 3 ) );
		y = int( luaL_checknumber( L, 4 ) );
	}
	if( obj->widget() == 0 && x == 0 && y == 0 )
	{
		obj->setWidget( w );
	}else
	{
		if( obj->widget() == 0 )
		{
			obj->setWidgetResizable( false );
			obj->setWidget( new QWidget() );
		}
		w->setParent( obj->widget() );
		w->move( x, y );
		w->show();
	}
	return 0;
}

int LuaScrollView2::moveChild(lua_State *L)
{
	QtObject<QScrollArea>::check( L, 1 );
	QWidget* w = QtObject<QWidget>::check( L, 2 );
	w->move( int( luaL_checknumber( L, 3 ) ), int( luaL_checknumber( L, 4 ) ) );
	return 0;
}

int LuaScrollView2::removeChild(lua_State *L)
{
	QScrollArea* obj = QtObject<QScrollArea>::check( L, 1 );
	QWidget* w = QtObject<QWidget>::check( L, 2 );
	if( obj->widget() == w )
		obj->takeWidget();
	else
		w->setParent( 0 );
	return 0;
}

int LuaScrollView2::resizeContents(lua_State *L)
{
	QScrollArea* obj = QtObject<QScrollArea>::check( L, 1 );
	obj->setWidgetResizable( false );
	if( obj->widget() == 0 )
		obj->setWidget( new QWidget() );
	obj->widget()->resize( int( luaL_checknumber( L, 2 ) ), int( luaL_checknumber( L, 3 ) ) );
	return 0;
}

int LuaScrollView2::scrollBy(lua_State *L)
{
	QScrollArea* obj = QtObject<QScrollArea>::check( L, 1 );
	obj->horizontalScrollBar()->setValue( obj->horizontalScrollBar()->value() + int( luaL_checknumber( L, 2 ) ) );
	obj->verticalScrollBar()->setValue( obj->verticalScrollBar()->value() + int( luaL_checknumber( L, 3 ) ) );
	return 0;
}

int LuaScrollView2::scrollTo(lua_State *L)
{
	QScrollArea* obj = QtObject<QScrollArea>::check( L, 1 );
	obj->horizontalScrollBar()->setValue( int( luaL_checknumber( L, 2 ) ) );
	obj->verticalScrollBar()->setValue( int( luaL_checknumber( L, 3 ) ) );
	return 0;
}

int LuaScrollView2::ensureVisible(lua_State *L)
{
	QScrollArea* obj = QtObject<QScrollArea>::check( L, 1 );
	obj->ensureVisible( int( luaL_checknumber( L, 2 ) ), int( luaL_checknumber( L, 3 ) ) );
	return 0;
}

int LuaScrollView2::center(lua_State *L)
{
	QScrollArea* obj = QtObject<QScrollArea>::check( L, 1 );
	int x = int( luaL_checknumber( L, 2 ) );
	int y = int( luaL_checknumber( L, 3 ) );
	obj->horizontalScrollBar()->setValue( x - obj->viewport()->width() / 2 );
	obj->verticalScrollBar()->setValue( y - obj->viewport()->height() / 2 );
	return 0;
}

void LuaScrollView2::_scrolled()
{
	_contentsMoving( horizontalScrollBar()->value(), verticalScrollBar()->value() );
}

void LuaScrollView2::_contentsMoving(int x, int y)
{
	if( LuaWidgetCallbacks::pushCallbackAndMe( this, LuaWidget2::Scrolled ) )
	{
		lua_pushnumber( LuaWidgetCallbacks::getLua(), x );
		lua_pushnumber( LuaWidgetCallbacks::getLua(), y );
		LuaWidgetCallbacks::call( 3, 0 );
	}
}

//////////////////////////////////////////////////////////////////////
const luaL_reg LuaTextView2::methods[] =
{
	{"getText",  LuaTextView2::getText },
	{"setText",  LuaTextView2::setText },
	{0,0}
};

void LuaTextView2::install( lua_State *L )
{
	QtObject<LuaTextView2,QTextEdit,NotCreatable>::install( L, "TextView", methods );
}

int LuaTextView2::setText(lua_State *L)
{
	QTextBrowser* obj = QtObject<QTextBrowser>::check( L, 1 );
	obj->setText( QString::fromLatin1( luaL_checkstring( L, 2 ) ) );
	return 0;
}

int LuaTextView2::getText(lua_State *L)
{
	QTextBrowser* obj = QtObject<QTextBrowser>::check( L, 1 );
	lua_pushstring( L, obj->toPlainText().toLatin1().constData() );
	return 1;
}

//////////////////////////////////////////////////////////////////////
const luaL_reg LuaSplitter2::methods[] =
{
	{"getMargin",  LuaSplitter2::getMargin },
	{"setMargin",  LuaSplitter2::setMargin },
	{"setOrientation",  LuaSplitter2::setOrientation },
	{0,0}
};

void LuaSplitter2::install( lua_State *L )
{
	QtObject<QSplitter>::addMethods( L, methods );
}

int LuaSplitter2::setMargin(lua_State *L)
{
	QSplitter* obj = QtObject<QSplitter>::check( L, 1 );
	int m = int( luaL_checknumber( L, 2 ) );
	obj->setContentsMargins( m, m, m, m );
	return 0;
}

int LuaSplitter2::getMargin(lua_State *L)
{
	QSplitter* obj = QtObject<QSplitter>::check( L, 1 );
	lua_pushnumber( L, obj->contentsMargins().left() );
	return 1;
}

int LuaSplitter2::setOrientation(lua_State *L)
{
	QSplitter* obj = QtObject<QSplitter>::check( L, 1 );
	obj->setOrientation( Qt::Orientation( int( luaL_checknumber( L, 2 ) ) ) );
	return 0;
}

//////////////////////////////////////////////////////////////////////
const luaL_reg LuaWidgetStack2::methods[] =
{
	{"setTopWidget",  LuaWidgetStack2::setTopWidget },
	{"getTopWidget",  LuaWidgetStack2::getTopWidget },
	{"addWidget",  LuaWidgetStack2::addWidget },
	{0,0}
};

void LuaWidgetStack2::install( lua_State *L )
{
	QtObject<LuaWidgetStack2,QStackedWidget,NotCreatable>::install( L, "WidgetStack", methods );
}

int LuaWidgetStack2::addWidget(lua_State *L)
{
	QStackedWidget* obj = QtObject<QStackedWidget>::check( L, 1 );
	QWidget* w = QtObject<QWidget>::check( L, 2 );
	obj->addWidget( w );
	return 0;
}

int LuaWidgetStack2::getTopWidget(lua_State *L)
{
	QStackedWidget* obj = QtObject<QStackedWidget>::check( L, 1 );
	QtObject<QWidget>::create( L, obj->currentWidget() );
	return 1;
}

int LuaWidgetStack2::setTopWidget(lua_State *L)
{
	QStackedWidget* obj = QtObject<QStackedWidget>::check( L, 1 );
	QWidget* w = QtObject<QWidget>::check( L, 2 );
	obj->setCurrentWidget( w );
	return 0;
}

//////////////////////////////////////////////////////////////////////
const luaL_reg LuaMultiLineEdit2::methods[] =
{
	{"setReadOnly",  LuaMultiLineEdit2::setReadOnly },
	{"setText",  LuaMultiLineEdit2::setText },
	{"getText",  LuaMultiLineEdit2::getText },
	{"setWordWrap",  LuaMultiLineEdit2::setWordWrap },
	{"isEdited",  LuaMultiLineEdit2::isEdited },
	{"setEdited",  LuaMultiLineEdit2::setEdited },
	{"setAlignment",  LuaMultiLineEdit2::setAlignment },
	{"insertLine",  LuaMultiLineEdit2::insertLine },
	{"getLine",  LuaMultiLineEdit2::getLine },
	{"getLineCount",  LuaMultiLineEdit2::getLineCount },
	{0,0}
};

void LuaMultiLineEdit2::install( lua_State *L )
{
	QtObject<LuaMultiLineEdit2,QPlainTextEdit,NotCreatable>::install( L, "MultiLineEdit", methods );
}

int LuaMultiLineEdit2::getLineCount(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	lua_pushnumber( L, obj->document()->blockCount() );
	return 1;
}

int LuaMultiLineEdit2::getLine(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	int idx = int( luaL_checknumber( L, 2 ) ) - 1;
	QTextBlock blk = obj->document()->findBlockByNumber( idx );
	lua_pushstring( L, blk.isValid() ? blk.text().toLatin1().constData() : "" );
	return 1;
}

int LuaMultiLineEdit2::insertLine(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	QString str = QString::fromLatin1( luaL_checkstring( L, 2 ) );
	int l = -1;
	if( lua_gettop(L) > 2 )
		l = int( luaL_checknumber( L, 3 ) ) - 1;
	if( l < 0 || l >= obj->document()->blockCount() )
	{
		obj->appendPlainText( str );
	}else
	{
		QTextBlock blk = obj->document()->findBlockByNumber( l );
		QTextCursor cur( blk );
		cur.insertText( str + "\n" );
	}
	return 0;
}

int LuaMultiLineEdit2::setAlignment(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	Qt::Alignment f( int( luaL_checkinteger( L, 2 ) ) );
	QTextOption opt = obj->document()->defaultTextOption();
	opt.setAlignment( f );
	obj->document()->setDefaultTextOption( opt );
	return 0;
}

int LuaMultiLineEdit2::setEdited(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	bool b = true;
	if( lua_gettop(L) > 1 && lua_isboolean( L, 2 ) )
		b = lua_toboolean( L, 2 );
	obj->document()->setModified( b );
	return 0;
}

int LuaMultiLineEdit2::isEdited(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	lua_pushboolean( L, obj->document()->isModified() );
	return 1;
}

int LuaMultiLineEdit2::setWordWrap(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	bool b = true;
	if( lua_gettop(L) > 1 && lua_isboolean( L, 2 ) )
		b = lua_toboolean( L, 2 );
	obj->setLineWrapMode( b ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap );
	return 0;
}

int LuaMultiLineEdit2::getText(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	lua_pushstring( L, obj->toPlainText().toLatin1().constData() );
	return 1;
}

int LuaMultiLineEdit2::setText(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	obj->setPlainText( QString::fromLatin1( luaL_checkstring( L, 2 ) ) );
	return 0;
}

int LuaMultiLineEdit2::setReadOnly(lua_State *L)
{
	QPlainTextEdit* obj = QtObject<QPlainTextEdit>::check( L, 1 );
	bool b = true;
	if( lua_gettop(L) > 1 && lua_isboolean( L, 2 ) )
		b = lua_toboolean( L, 2 );
	obj->setReadOnly( b );
	return 0;
}

void LuaMultiLineEdit2::_textChanged()
{
	if( LuaWidgetCallbacks::pushCallbackAndMe( this, LuaWidget2::Changed ) )
	{
		LuaWidgetCallbacks::call( 1, 0 );
	}
}

void LuaMultiLineEdit2::_returnPressed()
{
	if( LuaWidgetCallbacks::pushCallbackAndMe( this, LuaWidget2::Return ) )
	{
		LuaWidgetCallbacks::call( 1, 0 );
	}
}

//////////////////////////////////////////////////////////////////////
const luaL_reg LuaCodeEditor::methods[] =
{
	{"getText",  LuaCodeEditor::getText },
	{"setText",  LuaCodeEditor::setText },
	{0,0}
};

void LuaCodeEditor::install( lua_State *L )
{
	QtObject<CodeEditor,QPlainTextEdit,NotCreatable>::install( L, "LuaEdit", methods );
}

void LuaCodeEditor::create( lua_State *L, QWidget* parent )
{
	QtObject<CodeEditor>::create( L, new CodeEditor( parent ) );
}

int LuaCodeEditor::setText(lua_State *L)
{
	CodeEditor* obj = QtObject<CodeEditor>::check( L, 1 );
	obj->setText( luaL_checkstring( L, 2 ) );
	return 0;
}

int LuaCodeEditor::getText(lua_State *L)
{
	CodeEditor* obj = QtObject<CodeEditor>::check( L, 1 );
	lua_pushstring( L, obj->text().toLatin1().constData() );
	return 1;
}
