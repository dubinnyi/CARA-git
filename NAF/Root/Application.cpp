/*
 * Copyright 2000-2015 Rochus Keller <mailto:rkeller@nmr.ch>
 *
 * This file is part of the CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>) NMR Application Framework (NAF) library.
 *
 * The following is the license that applies to this copy of the
 * library. For a license to use the library under conditions
 * other than those described here, please email to rkeller@nmr.ch.
 *
 * GNU General Public License Usage
 * This file may be used under the terms of the GNU General Public
 * License (GPL) versions 2.0 or 3.0 as published by the Free Software
 * Foundation and appearing in the file LICENSE.GPL included in
 * the packaging of this file. Please review the following information
 * to ensure GNU General Public Licensing requirements will be met:
 * http://www.fsf.org/licensing/licenses/info/GPLv2.html and
 * http://www.gnu.org/copyleft/gpl.html.
 */

#include "Application.h"
#include <qapplication.h>
#include <QEvent>
#include <QKeyEvent>
#include <Root/Action.h>
#include <qmessagebox.h> 
#include <QtDebug>
#include <QDateTime>
#include <QDialog>
#include <QGuiApplication>
#include <QMainWindow>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <QWindowStateChangeEvent>
using namespace Root;

QByteArray  AppAgent::d_currentDir = "";
bool AppAgent::d_esc = false;
static AppAgent* s_inst = 0;


AppAgent::AppAgent()
{
	if( qApp == 0 )
		throw Exception( "Qt application object doesn't exist" );
	if( s_inst != 0 )
		throw Exception( "AppAgent object already exists!" );

	s_inst = this;
}

AppAgent::~AppAgent()
{
	s_inst = 0;
}

AppAgent* AppAgent::inst()
{
	return s_inst;
}

void AppAgent::handle(Message& msg )
{
	BEGIN_HANDLER();
	MESSAGE( Action, a, msg )
	{
		if( *a == Action::FileQuit )
		{
			if( a->isUpdate() )
				a->setEnabled();
			else
			{
				AboutToQuit m;
				traverseDown( m );
				if( m.getCount() == 0 )
				{
					QuitNow m2;
					traverseUp( m2 );
				}
			}
		}else
			Agent::handle( msg );
	}MESSAGE( QuitNow, e, msg )
	{
        Q_UNUSED(e)
		qApp->quit();
	}MESSAGE( ReportToUser, e, msg )
	{
		// Letzte Möglichkeit, die Nachricht anzuzeigen.
		QString title = QString::fromLatin1( e->getTitle() );
		if( title.isEmpty() )
			title = QCoreApplication::arguments().value( 0 );
		switch( e->getType() )
		{
		case ReportToUser::Warning:
			QMessageBox::warning( nil, title, QLatin1String(e->getMessage()), 
				QMessageBox::tr("OK") ); 
			break;
		case ReportToUser::Error:
			QMessageBox::critical( nil, title, QLatin1String(e->getMessage()), 
				QMessageBox::tr("OK" )); 
			break;
		case ReportToUser::Information:
			QMessageBox::information( nil, title, QLatin1String(e->getMessage()), 
				QMessageBox::tr("OK") ); 
			break;
        default:
            break;
		}
		msg.consume();
	}HANDLE_ELSE()
		Agent::handle( msg );
	END_HANDLER();
}

int AppAgent::run()
{
#ifdef _DEBUG
	assert( qApp );
#endif
	return qApp->exec();
}

bool AppAgent::begin(int id)
{
	d_esc = false;
	return true;
}

bool AppAgent::yield(int id, float done )
{
#ifdef _DEBUG
	assert( qApp );
#endif
	// qApp->processEvents();
	bool esc = d_esc; 
	d_esc = false;
	return !esc;
}

void AppAgent::escape()
{
	d_esc = true;
}

void AppAgent::commit(int id)
{
	d_esc = false;
}

QStringList AppAgent::arguments()
{
#ifdef _DEBUG
	assert( qApp );
#endif
	return qApp->arguments();
}

namespace
{
	void restoreUnmaximizedGeometry( QMainWindow* mw )
	{
		if( mw == 0 || !mw->isWindow() )
			return;
		if( mw->windowState() & ( Qt::WindowMaximized | Qt::WindowMinimized | Qt::WindowFullScreen ) )
			return;
		const QRect norm = Application::defaultNormalGeometry( mw );
		if( mw->width() < ( norm.width() * 9 ) / 10 || mw->height() < ( norm.height() * 9 ) / 10 )
		{
			if( QGuiApplication::mouseButtons() == Qt::NoButton )
				mw->setGeometry( norm );
			else
				mw->resize( norm.size() );
		}
	}

	class CaraWindowFilter : public QObject
	{
	public:
		explicit CaraWindowFilter( QObject* p = 0 ): QObject( p ) {}

		bool eventFilter( QObject* receiver, QEvent* e ) override
		{
			const QEvent::Type et = e->type();
			if( et == QEvent::WinIdChange || et == QEvent::PlatformSurface ||
				et == QEvent::ShowToParent || et == QEvent::Show )
			{
				if( QDialog* dlg = qobject_cast<QDialog*>( receiver ) )
				{
					if( et == QEvent::Show && dlg->parentWidget() == 0 &&
						!dlg->testAttribute( Qt::WA_Moved ) &&
						!dlg->property( "_cara_centered" ).toBool() )
					{
						dlg->setProperty( "_cara_centered", true );
						const QWidget* aw = QApplication::activeWindow();
						const QRect refRect = ( aw && aw != dlg ) ? aw->frameGeometry() : Application::defaultNormalGeometry( dlg );
						const QSize sz = dlg->size().expandedTo( dlg->sizeHint() );
						dlg->move( refRect.center().x() - sz.width() / 2,
								   refRect.center().y() - sz.height() / 2 );
					}
					Application::prepareMovableDialog( dlg );
				}
			}else if( et == QEvent::MouseButtonPress )
			{
				if( QWidget* modal = QApplication::activeModalWidget() )
				{
					if( QWidget* rw = qobject_cast<QWidget*>( receiver ) )
					{
						QWidget* top = rw->window();
						if( top != modal->window() && !modal->isAncestorOf( rw ) &&
							top->windowType() != Qt::Popup && top->windowType() != Qt::ToolTip )
						{
							QPointer<QWidget> m( modal );
							QTimer::singleShot( 0, modal, [m]() {
								if( m && m->isVisible() )
								{
									m->raise();
									m->activateWindow();
								}
							} );
						}
					}
				}
			}else if( et == QEvent::WindowStateChange )
			{
				if( QMainWindow* mw = qobject_cast<QMainWindow*>( receiver ) )
				{
					if( mw->isWindow() )
					{
						const Qt::WindowStates oldSt = static_cast<QWindowStateChangeEvent*>( e )->oldState();
						if( ( oldSt & Qt::WindowMaximized ) &&
							!( mw->windowState() & ( Qt::WindowMaximized | Qt::WindowMinimized | Qt::WindowFullScreen ) ) &&
							!mw->property( "_cara_unmax_settled" ).toBool() )
						{
							mw->setProperty( "_cara_unmax_settled", true );
							mw->setProperty( "_cara_unmax_guard_ms", QDateTime::currentMSecsSinceEpoch() + 400 );
							QPointer<QMainWindow> guard( mw );
							QTimer::singleShot( 0, mw, [guard]() {
								restoreUnmaximizedGeometry( guard );
							} );
						}
					}
				}
			}else if( et == QEvent::Resize )
			{
				if( QMainWindow* mw = qobject_cast<QMainWindow*>( receiver ) )
				{
					if( mw->isWindow() )
					{
						const qint64 until = mw->property( "_cara_unmax_guard_ms" ).toLongLong();
						if( until > 0 && QDateTime::currentMSecsSinceEpoch() <= until )
						{
							QPointer<QMainWindow> guard( mw );
							QTimer::singleShot( 0, mw, [guard]() {
								restoreUnmaximizedGeometry( guard );
							} );
						}
					}
				}
			}
			return false;
		}
	};

	void ensureCaraWindowFilterInstalled()
	{
		QCoreApplication* app = QCoreApplication::instance();
		if( app == 0 || app->property( "_cara_win_filter" ).toBool() )
			return;
		app->setProperty( "_cara_win_filter", true );
		app->installEventFilter( new CaraWindowFilter( app ) );
	}
}

Application::Application(int & argc, char ** argv, bool gui ):
	QApplication( argc, argv, gui )
{
	setQuitOnLastWindowClosed( true );
	ensureCaraWindowFilterInstalled();
}

QRect Application::defaultNormalGeometry( const QWidget* ref )
{
	QScreen* scr = 0;
	if( const QWidget* aw = QApplication::activeWindow() )
		scr = aw->screen();
	if( scr == 0 && ref != 0 )
		scr = ref->screen();
	if( scr == 0 )
		scr = QGuiApplication::primaryScreen();

	QRect avail = scr ? scr->availableGeometry() : QRect( 0, 0, 1280, 800 );
	if( avail.width() < 240 || avail.height() < 200 )
		avail = QRect( 0, 0, 1280, 800 );

	const int mx = qBound( 24, avail.width() / 28, 64 );
	const int my = qBound( 20, avail.height() / 28, 52 );
	return avail.adjusted( mx, my, -mx, -my );
}

void Application::initMainWindowGeometry( QWidget* win )
{
	ensureCaraWindowFilterInstalled();
	if( win == 0 )
		return;
	const QRect norm = defaultNormalGeometry( win );
	win->setMinimumSize( qMin( 640, norm.width() ), qMin( 440, norm.height() ) );
	win->setGeometry( norm );
}

void Application::prepareMovableDialog( QWidget* widget )
{
	ensureCaraWindowFilterInstalled();
	QDialog* dlg = qobject_cast<QDialog*>( widget );
	if( dlg == 0 || !dlg->isWindow() )
		return;
	const Qt::WindowType wt = dlg->windowType();
	if( wt != Qt::Dialog && wt != Qt::Window )
		return;
	if( QWindow* w = dlg->windowHandle() )
	{
		if( w->transientParent() != 0 )
			w->setTransientParent( 0 );
		if( !w->property( "_cara_tp_hooked" ).toBool() )
		{
			w->setProperty( "_cara_tp_hooked", true );
			QObject::connect( w, &QWindow::transientParentChanged, w, [w]( QWindow* tp ) {
				if( tp != 0 )
					w->setTransientParent( 0 );
			} );
		}
	}
}

bool Application::notify(QObject *receiver, QEvent *e)
{
    if( int(e->type()) == Root::Message::ID )
	{
		// Reiche alle Events an Parent weiter, bis zuoberst oder erledigt.
		QObject* obj = receiver;
		if( obj == 0 )
		{
			obj = QApplication::focusWidget();
			if( obj == 0 )
				obj = QApplication::activeWindow();
		}
		// qDebug( "*** Dispatch Start" ); // TEST
		while( obj )
		{
			// qDebug( "Dispatch to %s", obj->metaObject()->className() ); // TEST
			// obj->e( e ); // Das geht nicht, da eventFilter nicht aufgerufen.
			QApplication::notify( obj, e );
			if( e->isAccepted() )
				return true;
			else
				obj = obj->parent();
		}
		QApplication::notify( qApp, e );
		return true;
	}else if( e->type() == QEvent::KeyPress ) 
	{
		QKeyEvent *k = (QKeyEvent *)e;
		if( k->key() == Qt::Key_Escape )
		{
			// return true;
			AppAgent::escape();
        }
		return QApplication::notify( receiver, e );
	}else
		return QApplication::notify( receiver, e );

}

