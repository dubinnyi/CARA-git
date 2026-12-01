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

#include "LuaBox2.h"
#include <QKeySequence>
#include <QIcon>
#include <QSpacerItem>
#include <Qtl2/Variant.h>
#include <LuaQt3/LuaButton2.h>
#include <Script2/QtValue.h>
using namespace Lua;
using namespace Qtl;

LuaHBox2::LuaHBox2( QWidget* p, bool vertical ) : QFrame( p )
{
	d_layout = vertical ? static_cast<QBoxLayout*>( new QVBoxLayout( this ) )
	                    : static_cast<QBoxLayout*>( new QHBoxLayout( this ) );
	d_layout->setContentsMargins( 0, 0, 0, 0 );
}

void LuaHBox2::childEvent( QChildEvent* e )
{
	QFrame::childEvent( e );
	if( e->added() && e->child()->isWidgetType() )
	{
		QWidget* w = static_cast<QWidget*>( e->child() );
		if( d_layout->indexOf( w ) == -1 )
			d_layout->addWidget( w );
	}
}

static const luaL_reg LuaHBox2_methods[] =
{
	{"getMargin",  LuaHBox2::getMargin },
	{"setMargin",  LuaHBox2::setMargin },
	{"setSpacing",  LuaHBox2::setSpacing },
	{0,0}
};

int LuaHBox2::setMargin(lua_State *L)
{
	LuaHBox2* obj = QtObject<LuaHBox2>::check( L, 1 );
	int m = int( luaL_checknumber( L, 2 ) );
	obj->d_layout->setContentsMargins( m, m, m, m );
	return 0;
}

int LuaHBox2::getMargin(lua_State *L)
{
	LuaHBox2* obj = QtObject<LuaHBox2>::check( L, 1 );
	lua_pushnumber( L, obj->d_layout->contentsMargins().left() );
	return 1;
}

int LuaHBox2::setSpacing(lua_State *L)
{
	LuaHBox2* obj = QtObject<LuaHBox2>::check( L, 1 );
	obj->d_layout->setSpacing( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

LuaGrid2::LuaGrid2( int n, Qt::Orientation ori, QWidget* p )
	: QFrame( p ), d_n( n > 0 ? n : 1 ), d_ori( ori ), d_count( 0 )
{
	d_layout = new QGridLayout( this );
	d_layout->setContentsMargins( 0, 0, 0, 0 );
}

void LuaGrid2::childEvent( QChildEvent* e )
{
	QFrame::childEvent( e );
	if( e->added() && e->child()->isWidgetType() )
	{
		QWidget* w = static_cast<QWidget*>( e->child() );
		if( d_layout->indexOf( w ) == -1 )
		{
			int row = ( d_ori == Qt::Horizontal ) ? ( d_count / d_n ) : ( d_count % d_n );
			int col = ( d_ori == Qt::Horizontal ) ? ( d_count % d_n ) : ( d_count / d_n );
			d_layout->addWidget( w, row, col );
			d_count++;
		}
	}
}

static const luaL_reg LuaGrid2_methods[] =
{
	{"getMargin",  LuaGrid2::getMargin },
	{"setMargin",  LuaGrid2::setMargin },
	{"setSpacing",  LuaGrid2::setSpacing },
	{0,0}
};

int LuaGrid2::setMargin(lua_State *L)
{
	LuaGrid2* obj = QtObject<LuaGrid2>::check( L, 1 );
	int m = int( luaL_checknumber( L, 2 ) );
	obj->d_layout->setContentsMargins( m, m, m, m );
	return 0;
}

int LuaGrid2::getMargin(lua_State *L)
{
	LuaGrid2* obj = QtObject<LuaGrid2>::check( L, 1 );
	lua_pushnumber( L, obj->d_layout->contentsMargins().left() );
	return 1;
}

int LuaGrid2::setSpacing(lua_State *L)
{
	LuaGrid2* obj = QtObject<LuaGrid2>::check( L, 1 );
	obj->d_layout->setSpacing( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

LuaGroupBox2::LuaGroupBox2( QWidget* p )
	: QGroupBox( p ), d_strips( 1 ), d_ori( Qt::Horizontal )
{
	d_layout = new QGridLayout( this );
}

LuaGroupBox2::LuaGroupBox2( int strips, Qt::Orientation ori, const QString& title, QWidget* p )
	: QGroupBox( title, p ), d_strips( strips > 0 ? strips : 1 ), d_ori( ori )
{
	d_layout = new QGridLayout( this );
}

void LuaGroupBox2::setColumns( int n )
{
	d_strips = ( n > 0 ) ? n : 1;
	relayout();
}

void LuaGroupBox2::setOrientation( Qt::Orientation ori )
{
	d_ori = ori;
	relayout();
}

void LuaGroupBox2::addSpace( int size )
{
	QWidget* sp = new QWidget( this );
	if( d_ori == Qt::Horizontal )
		sp->setFixedWidth( size );
	else
		sp->setFixedHeight( size );
}

void LuaGroupBox2::relayout()
{
	for( int i = 0; i < d_children.size(); ++i )
		d_layout->removeWidget( d_children[i] );
	for( int i = 0; i < d_children.size(); ++i )
	{
		int row = ( d_ori == Qt::Horizontal ) ? ( i / d_strips ) : ( i % d_strips );
		int col = ( d_ori == Qt::Horizontal ) ? ( i % d_strips ) : ( i / d_strips );
		d_layout->addWidget( d_children[i], row, col );
	}
}

void LuaGroupBox2::childEvent( QChildEvent* e )
{
	QGroupBox::childEvent( e );
	if( e->added() && e->child()->isWidgetType() )
	{
		QWidget* w = static_cast<QWidget*>( e->child() );
		if( !d_children.contains( w ) )
		{
			int i = d_children.size();
			d_children.append( w );
			int row = ( d_ori == Qt::Horizontal ) ? ( i / d_strips ) : ( i % d_strips );
			int col = ( d_ori == Qt::Horizontal ) ? ( i % d_strips ) : ( i / d_strips );
			d_layout->addWidget( w, row, col );
		}
	}else if( e->removed() && e->child()->isWidgetType() )
	{
		d_children.removeAll( static_cast<QWidget*>( e->child() ) );
	}
}

static const luaL_reg LuaGroupBox2_methods[] =
{
	{"getMargin",  LuaGroupBox2::getMargin },
	{"setMargin",  LuaGroupBox2::setMargin },
	{"addSpace",  LuaGroupBox2::addSpace },
	{"setOrientation",  LuaGroupBox2::setOrientation },
	{"setColumns",  LuaGroupBox2::setColumns },
	{"setAlignment",  LuaGroupBox2::setAlignment },
	{"setTitle",  LuaGroupBox2::setTitle },
	{0,0}
};

int LuaGroupBox2::setMargin(lua_State *L)
{
	LuaGroupBox2* obj = QtObject<LuaGroupBox2>::check( L, 1 );
	int m = int( luaL_checknumber( L, 2 ) );
	obj->d_layout->setContentsMargins( m, m, m, m );
	return 0;
}

int LuaGroupBox2::getMargin(lua_State *L)
{
	LuaGroupBox2* obj = QtObject<LuaGroupBox2>::check( L, 1 );
	lua_pushnumber( L, obj->d_layout->contentsMargins().left() );
	return 1;
}

int LuaGroupBox2::setTitle(lua_State *L)
{
	LuaGroupBox2* obj = QtObject<LuaGroupBox2>::check( L, 1 );
	obj->QGroupBox::setTitle( QString::fromLatin1( luaL_checkstring( L, 2 ) ) );
	return 0;
}

int LuaGroupBox2::setAlignment(lua_State *L)
{
	LuaGroupBox2* obj = QtObject<LuaGroupBox2>::check( L, 1 );
	obj->QGroupBox::setAlignment( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

int LuaGroupBox2::setColumns(lua_State *L)
{
	LuaGroupBox2* obj = QtObject<LuaGroupBox2>::check( L, 1 );
	obj->setColumns( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

int LuaGroupBox2::setOrientation(lua_State *L)
{
	LuaGroupBox2* obj = QtObject<LuaGroupBox2>::check( L, 1 );
	obj->setOrientation( Qt::Orientation( luaL_checkinteger( L, 2 ) ) );
	return 0;
}

int LuaGroupBox2::addSpace(lua_State *L)
{
	LuaGroupBox2* obj = QtObject<LuaGroupBox2>::check( L, 1 );
	obj->addSpace( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

static const luaL_reg LuaLabel2_methods[] =
{
	{"getMargin",  LuaLabel2::getMargin },
	{"setMargin",  LuaLabel2::setMargin },
	{"setBuddy",  LuaLabel2::setBuddy },
	{"setIndent",  LuaLabel2::setIndent },
	{"setAlignment",  LuaLabel2::setAlignment },
	{"setText", LuaLabel2::setText },
	{0,0}
};

int LuaLabel2::setMargin(lua_State *L)
{
	QLabel* obj = QtObject<QLabel>::check( L, 1 );
	obj->setMargin( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

int LuaLabel2::getMargin(lua_State *L)
{
	QLabel* obj = QtObject<QLabel>::check( L, 1 );
	lua_pushnumber( L, obj->margin() );
	return 1;
}

int LuaLabel2::setText(lua_State *L)
{
	QLabel* obj = QtObject<QLabel>::check( L, 1 );
	obj->setText( QString::fromLatin1( luaL_checkstring( L, 2 ) ) );
	return 0;
}

int LuaLabel2::setAlignment(lua_State *L)
{
	QLabel* obj = QtObject<QLabel>::check( L, 1 );
	int hori = Qt::AlignLeft;
	int verti = Qt::AlignTop;
	if( lua_gettop(L) > 1 )
		hori = int( luaL_checknumber( L, 2 ) );
	if( lua_gettop(L) > 2 )
		verti = int( luaL_checknumber( L, 3 ) );
	if( verti == Qt::AlignHCenter )
		verti = Qt::AlignVCenter;
	int rest = 0;
	if( lua_gettop(L) > 3 && lua_isboolean( L, 4 ) && lua_toboolean( L, 4 ) )
		rest |= Qt::TextExpandTabs;
	if( lua_gettop(L) > 4 && lua_isboolean( L, 5 ) && lua_toboolean( L, 5 ) )
		obj->setWordWrap( true );
	obj->setAlignment( Qt::Alignment( hori | verti ) );
	Q_UNUSED( rest );
	return 0;
}

int LuaLabel2::setIndent(lua_State *L)
{
	QLabel* obj = QtObject<QLabel>::check( L, 1 );
	obj->setIndent( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

int LuaLabel2::setBuddy(lua_State *L)
{
	QLabel* obj = QtObject<QLabel>::check( L, 1 );
	QWidget* w = QtObject<QWidget>::check( L, 2 );
	obj->setBuddy( w );
	return 0;
}

int LuaMenuBar2::registerAction( QAction* a, int id )
{
	if( id < 0 )
		id = d_nextId++;
	else if( id >= d_nextId )
		d_nextId = id + 1;
	a->setData( id );
	d_actions[id] = a;
	return id;
}

QAction* LuaMenuBar2::findAction( int id ) const
{
	return d_actions.value( id, 0 );
}

void LuaMenuBar2::removeActionById( int id )
{
	if( QAction* a = d_actions.take( id ) )
		removeAction( a );
}

void LuaMenuBar2::_triggered( QAction* a )
{
	if( a )
		_activated( a->data().toInt() );
}

static const luaL_reg LuaMenuBar2_methods[] =
{
	{"removeMenu",  LuaMenuBar2::removeMenu },
	{"setEnabled",  LuaMenuBar2::setEnabled },
	{"isEnabled",  LuaMenuBar2::isEnabled },
	{0,0}
};

int LuaMenuBar2::removeMenu(lua_State *L)
{
	LuaMenuBar2* obj = QtObject<LuaMenuBar2>::check( L, 1 );
	obj->removeActionById( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

int LuaMenuBar2::setEnabled(lua_State *L)
{
	LuaMenuBar2* obj = QtObject<LuaMenuBar2>::check( L, 1 );
	bool en = true;
	if( lua_gettop(L) > 2 && lua_isboolean( L, 3 ) )
		en = lua_toboolean( L, 3 );
	if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
		a->setEnabled( en );
	return 0;
}

int LuaMenuBar2::isEnabled(lua_State *L)
{
	LuaMenuBar2* obj = QtObject<LuaMenuBar2>::check( L, 1 );
	QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) );
	lua_pushboolean( L, a ? a->isEnabled() : false );
	return 1;
}

int LuaPopupMenu2::registerAction( QAction* a, int id )
{
	if( id < 0 )
		id = d_nextId++;
	else if( id >= d_nextId )
		d_nextId = id + 1;
	a->setData( id );
	d_actions[id] = a;
	return id;
}

QAction* LuaPopupMenu2::findAction( int id ) const
{
	return d_actions.value( id, 0 );
}

void LuaPopupMenu2::removeActionById( int id )
{
	if( QAction* a = d_actions.take( id ) )
		removeAction( a );
}

void LuaPopupMenu2::_triggered( QAction* a )
{
	if( a )
		_activated( a->data().toInt() );
}

static const luaL_reg LuaPopupMenu2_methods[] =
{
	{"getText",  LuaPopupMenu2::getText },
	{"insertSubmenu",  LuaPopupMenu2::insertSubmenu },
	{"setAccel",  LuaPopupMenu2::setAccel },
	{"isChecked",  LuaPopupMenu2::isChecked },
	{"setChecked",  LuaPopupMenu2::setChecked },
	{"isEnabled",  LuaPopupMenu2::isEnabled },
	{"setEnabled",  LuaPopupMenu2::setEnabled },
	{"setWhatsThis",  LuaPopupMenu2::setWhatsThis },
	{"setText",  LuaPopupMenu2::setText },
	{"setIcon",  LuaPopupMenu2::setIcon },
	{"removeItem",  LuaPopupMenu2::removeItem },
	{"insertItem",  LuaPopupMenu2::insertItem },
	{0,0}
};

int LuaPopupMenu2::insertItem(lua_State *L)
{
	LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) );
	QMenu* menu = QtObject<QMenu>::check( L, 1 );
	const char* str = luaL_checkstring( L, 2 );
	int id = -1;
	if( lua_gettop(L) > 2 )
		id = int( luaL_checknumber( L, 3 ) );
	int index = -1;
	if( lua_gettop(L) > 3 )
		index = int( luaL_checknumber( L, 4 ) ) - 1;
	QAction* a = new QAction( QString::fromLatin1( str ), menu );
	QList<QAction*> acts = menu->actions();
	if( index >= 0 && index < acts.size() )
		menu->insertAction( acts[index], a );
	else
		menu->addAction( a );
	if( obj )
		id = obj->registerAction( a, id );
	lua_pushnumber( L, id );
	return 1;
}

int LuaPopupMenu2::removeItem(lua_State *L)
{
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		obj->removeActionById( int( luaL_checknumber( L, 2 ) ) );
	return 0;
}

int LuaPopupMenu2::setText(lua_State *L)
{
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			a->setText( QString::fromLatin1( luaL_checkstring( L, 3 ) ) );
	return 0;
}

int LuaPopupMenu2::setWhatsThis(lua_State *L)
{
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			a->setWhatsThis( QString::fromLatin1( luaL_checkstring( L, 3 ) ) );
	return 0;
}

int LuaPopupMenu2::setEnabled(lua_State *L)
{
	bool en = true;
	if( lua_gettop(L) > 2 && lua_isboolean( L, 3 ) )
		en = lua_toboolean( L, 3 );
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			a->setEnabled( en );
	return 0;
}

int LuaPopupMenu2::isEnabled(lua_State *L)
{
	bool res = false;
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			res = a->isEnabled();
	lua_pushboolean( L, res );
	return 1;
}

int LuaPopupMenu2::setChecked(lua_State *L)
{
	bool en = true;
	if( lua_gettop(L) > 2 && lua_isboolean( L, 3 ) )
		en = lua_toboolean( L, 3 );
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
		{
			a->setCheckable( true );
			a->setChecked( en );
		}
	return 0;
}

int LuaPopupMenu2::isChecked(lua_State *L)
{
	bool res = false;
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			res = a->isChecked();
	lua_pushboolean( L, res );
	return 1;
}

int LuaPopupMenu2::setAccel(lua_State *L)
{
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			a->setShortcut( QKeySequence( QString::fromLatin1( luaL_checkstring( L, 3 ) ) ) );
	return 0;
}

int LuaPopupMenu2::insertSubmenu(lua_State *L)
{
	QMenu* menu = QtObject<QMenu>::check( L, 1 );
	LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( menu );
	QMenu* p = QtObject<QMenu>::check( L, 2 );
	const char* str = luaL_checkstring( L, 3 );
	int id = -1;
	if( lua_gettop(L) > 3 )
		id = int( luaL_checknumber( L, 4 ) );
	int index = -1;
	if( lua_gettop(L) > 4 )
		index = int( luaL_checknumber( L, 5 ) ) - 1;
	p->setTitle( QString::fromLatin1( str ) );
	QList<QAction*> acts = menu->actions();
	QAction* a = ( index >= 0 && index < acts.size() ) ? menu->insertMenu( acts[index], p ) : menu->addMenu( p );
	if( obj )
		id = obj->registerAction( a, id );
	lua_pushnumber( L, id );
	return 1;
}

int LuaPopupMenu2::getText(lua_State *L)
{
	QString s;
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			s = a->text();
	lua_pushstring( L, s.toLatin1().constData() );
	return 1;
}

void LuaMenuBar2::_activated(int itemId)
{
	if( LuaWidgetCallbacks::pushCallbackAndMe( this, LuaWidget2::Activated ) )
	{
		lua_pushnumber( LuaWidgetCallbacks::getLua(), itemId );
		LuaWidgetCallbacks::call( 2, 0 );
	}
}

void LuaPopupMenu2::_activated(int itemId)
{
	if( LuaWidgetCallbacks::pushCallbackAndMe( this, LuaWidget2::Activated ) )
	{
		lua_pushnumber( LuaWidgetCallbacks::getLua(), itemId );
		LuaWidgetCallbacks::call( 2, 0 );
	}
}

void LuaPopupMenu2::_aboutToShow()
{
	if( LuaWidgetCallbacks::pushCallbackAndMe( this, LuaWidget2::Showing ) )
	{
		LuaWidgetCallbacks::call( 1, 0 );
	}
}

int LuaPopupMenu2::setIcon(lua_State *L)
{
	QPixmap* img = QtValue<QPixmap>::check( L, 3 );
	if( LuaPopupMenu2* obj = dynamic_cast<LuaPopupMenu2*>( QtObject<QMenu>::check( L, 1 ) ) )
		if( QAction* a = obj->findAction( int( luaL_checknumber( L, 2 ) ) ) )
			a->setIcon( QIcon( *img ) );
	return 0;
}

LuaButtonGroup2::LuaButtonGroup2(QWidget* p) : LuaGroupBox2( p ), d_nextId( 0 )
{
	d_bg = new QButtonGroup( this );
	connect( d_bg, SIGNAL( idClicked( int ) ), this, SLOT( _clicked( int ) ) );
}

int LuaButtonGroup2::insertButton( QAbstractButton* b, int id )
{
	if( id < 0 )
		id = d_nextId++;
	else if( id >= d_nextId )
		d_nextId = id + 1;
	d_bg->addButton( b, id );
	return id;
}

void LuaButtonGroup2::childEvent( QChildEvent* e )
{
	LuaGroupBox2::childEvent( e );
	if( e->added() )
	{
		if( QAbstractButton* b = qobject_cast<QAbstractButton*>( e->child() ) )
		{
			if( d_bg->id( b ) == -1 )
				insertButton( b );
		}
	}
}

static const luaL_reg LuaButtonGroup2_methods[] =
{
	{"setExclusive",  &LuaButtonGroup2::setExclusive },
	{"addButton",  &LuaButtonGroup2::addButton },
	{0,0}
};

int LuaButtonGroup2::setExclusive(lua_State *L)
{
	LuaButtonGroup2* obj = QtObject<LuaButtonGroup2>::check( L, 1 );
	bool b = true;
	if( lua_gettop(L) > 1 && lua_isboolean( L, 2 ) )
		b = lua_toboolean( L, 2 );
	obj->group()->setExclusive( b );
	return 0;
}

int LuaButtonGroup2::addButton(lua_State *L)
{
	LuaButtonGroup2* obj = QtObject<LuaButtonGroup2>::check( L, 1 );
	QAbstractButton* b = QtObject<QAbstractButton>::check( L, 2 );
	int id = -1;
	if( lua_gettop(L) > 2 )
		id = int( luaL_checknumber( L, 3 ) );
	lua_pushnumber( L, obj->insertButton( b, id ) );
	return 1;
}

void LuaButtonGroup2::_clicked(int id)
{
	if( LuaWidgetCallbacks::pushCallbackAndMe( this, LuaWidget2::Clicked ) )
	{
		lua_pushnumber( LuaWidgetCallbacks::getLua(), id );
		LuaWidgetCallbacks::call( 2, 0 );
	}
}

void LuaBox2::install( lua_State *L )
{
	QtObject<LuaHBox2,QFrame,NotCreatable>::install( L, "HBox", LuaHBox2_methods );
	QtObject<LuaVBox2,LuaHBox2,NotCreatable>::install( L, "VBox" );
	QtObject<LuaGrid2,QFrame,NotCreatable>::install( L, "Grid", LuaGrid2_methods );
	QtObject<LuaGroupBox2,QGroupBox,NotCreatable>::install( L, "GroupBox", LuaGroupBox2_methods );
	QtObject<LuaButtonGroup2,LuaGroupBox2,NotCreatable>::install( L, "ButtonGroup", LuaButtonGroup2_methods );
	QtObject<LuaLabel2,QLabel,NotCreatable>::install( L, "Label", LuaLabel2_methods );
	QtObject<LuaMenuBar2,QMenuBar,NotCreatable>::install( L, "MenuBar", LuaMenuBar2_methods );
	QtObject<LuaPopupMenu2,QMenu,NotCreatable>::install( L, "PopupMenu", LuaPopupMenu2_methods );
}
