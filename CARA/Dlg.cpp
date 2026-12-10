#include <Spec/SpecNoise.h>
#include <cmath>
#include <map>
/*
 * Copyright 2000-2015 Rochus Keller <mailto:rkeller@nmr.ch>
 *
 * This file is part of CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>).
 *
 * CARA is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License (GPL) as
 * published by the Free Software Foundation, either version 2 of
 * the License, or (at your option) any later version.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Dlg.h"
#include <qdialog.h>
#include <qpushbutton.h>
#include <qlabel.h>
#include <qradiobutton.h> 
#include <QGroupBox>
#include <QButtonGroup>
#include <qradiobutton.h>
#include <qmessagebox.h> 
#include <qlineedit.h> 
#include <qvalidator.h>
#include <qlayout.h>
#include <qcombobox.h>
#include <qcheckbox.h> 
#include <QTextBrowser>
#include <QListWidget>
#include <QWidget>
#include <Gui/ListView.h>
//Added by qt3to4:
#include <QHBoxLayout>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QComboBox>
#include <QImage>
#include <QItemSelectionModel>
#include <QPainter>
#include <stdio.h>
#include <Spec/Project.h>
#include <Spec/Repository.h>
#include <Spec/SpinPointSpace.h>
using namespace Spec;
using namespace Root;

static bool s_draft = false;
static char s_buf[ 64 ];

struct _TupleItem : public Gui::ListViewItem
{
	enum { COUNT = 3 };

	_TupleItem( Gui::ListView * parent, const SpinPoint& t ):
		Gui::ListViewItem( parent ), d_t( t ) {}
	SpinPoint d_t; // RISK: msste eigentlich ExRef sein.

	QString text( int f ) const
	{
		Spin* s = d_t[ f / COUNT ];
		f = f % COUNT;
		*s_buf = 0;
		assert( s );
		switch( f )
		{
		case 0:
			::sprintf( s_buf, "%.3f", s->getShift() ); 
			return s_buf;
		case 1:
			if( s->getLabel().isNull() )
				::sprintf( s_buf, "? %d", s->getId() );
			else
				s->getLabel().format( s_buf, sizeof( s_buf ) );
			return s_buf;
		case 2:
			if( s->getSystem() )
			{
				s->getSystem()->formatLabel( s_buf, sizeof(s_buf) );
			}
			return s_buf;
		}
		return "";
	}
	QString key( int f, bool ) const
	{
		Spin* s = d_t[ f / COUNT ];
		f = f % COUNT;
		*s_buf = 0;
		assert( s );
		switch( f )
		{
		case 0:
			::sprintf( s_buf, "%08.3f", s->getShift() ); 
			return s_buf;
		case 1:
			if( s->getLabel().isNull() )
				::sprintf( s_buf, "_%08d", s->getId() );
			else
				s->getLabel().format( s_buf, sizeof( s_buf ) );
			return s_buf;
		case 2:
			if( s->getSystem() )
			{
				if( s->getSystem()->getAssig() != 0 )
					::sprintf( s_buf, "_%08d", s->getSystem()->getAssig()->getId() );
				else
					::sprintf( s_buf, "%08d", s->getSystem()->getId() ); 
			}
			return s_buf;
		}
		return "";
	}
};

struct _LabelPairItem : public Gui::ListViewItem
{
    _LabelPairItem( Gui::ListView * parent, const SpinLabelPoint& pair ):
        Gui::ListViewItem( parent ), d_pair( pair ) {}
    SpinLabelPoint d_pair;

    QString text( int f ) const
    {
        if( f < SpinLabelPoint::MAX_DIM )
        {
            d_pair[f].format( s_buf, sizeof( s_buf ) );
            return s_buf;
        }else
            return "";
    }
};

Dlg::SpinItem::SpinItem( Gui::ListView * parent, Spin* lhs, float f, bool linked ):
	Gui::ListViewItem( parent ), d_spin( lhs ), d_fit( f ), d_linked( linked ) {}

QString Dlg::SpinItem::text( int f ) const
{
	*s_buf = 0;
	switch( f )
	{
	case 0:
		::snprintf( s_buf, sizeof( s_buf ), "%.2f", d_fit ); 
		return s_buf;
	case 1:
		if( d_spin )
			::snprintf( s_buf, sizeof( s_buf ), "%.3f", d_spin->getShift() ); 
		return s_buf;
	case 2:
		if( !d_spin )
			return QString();
		if( d_spin->getLabel().isNull() )
			::snprintf( s_buf, sizeof( s_buf ), "? %d", d_spin->getId() );
		else
			d_spin->getLabel().format( s_buf, sizeof( s_buf ) );
		return s_buf;
	case 3:
		if( d_spin && d_spin->getSystem() )
		{
			d_spin->getSystem()->formatLabel( s_buf, sizeof(s_buf) );
		}
		return s_buf;
	case 4:
		return d_linked ? QString::fromLatin1( "Already linked" ) : QString();
	}
	return "";
}

QString Dlg::SpinItem::key( int f, bool ) const
{
	*s_buf = 0;
	switch( f )
	{
	case 0:
		::snprintf( s_buf, sizeof( s_buf ), "%03.6f", d_fit ); 
		return s_buf;
	case 1:
		if( d_spin )
			::snprintf( s_buf, sizeof( s_buf ), "%08.3f", d_spin->getShift() ); 
		return s_buf;
	case 2:
		if( !d_spin )
			return QString();
		if( d_spin->getLabel().isNull() )
			::snprintf( s_buf, sizeof( s_buf ), "_%08d", d_spin->getId() );
		else
			d_spin->getLabel().format( s_buf, sizeof( s_buf ) );
		return s_buf;
	case 3:
		if( d_spin && d_spin->getSystem() )
		{
			if( d_spin->getSystem()->getAssig() != 0 )
				::snprintf( s_buf, sizeof( s_buf ), "_%08d", d_spin->getSystem()->getAssig()->getId() );
			else
				::snprintf( s_buf, sizeof( s_buf ), "%08d", d_spin->getSystem()->getId() ); 
		}
		return s_buf;
	case 4:
		return d_linked ? QString::fromLatin1( "1" ) : QString::fromLatin1( "0" );
	}
	return "";
}

QString Dlg::SpinItem::tooltip( int ) const
{
	return d_linked ? QString::fromLatin1( "Spin link already exists" ) : QString();
}

QVariant Dlg::SpinItem::pixmap( int f ) const
{
	if( d_linked && f == 4 )
		return Dlg::linkedDotPixmap();
	return QVariant();
}

QVariant Dlg::SpinItem::background( int ) const
{
	if( d_linked )
		return Dlg::linkedRowBackground();
	return QVariant();
}

QVariant Dlg::SpinItem::foreground( int ) const
{
	if( d_linked )
		return Dlg::linkedRowForeground();
	return QVariant();
}

bool Dlg::ensureSpinLinksVisible( QWidget* parent, SpinPointSpace* space,
	SpinPointSpace* extraSpace, const char* title )
{
	if( space == 0 || space->showLinks() )
		return true;

	QMessageBox box( QMessageBox::Question,
		QString::fromLatin1( title ? title : "Propose Spins" ),
		"Spin links are currently turned off; only intra-residue contacts are shown.\n\n"
		"Turn on \"Show Spin Links\"?",
		QMessageBox::NoButton, parent );
	QPushButton* yesBtn = box.addButton( "Yes (Recommended)", QMessageBox::AcceptRole );
	QPushButton* noBtn = box.addButton( "No", QMessageBox::RejectRole );
	box.setDefaultButton( yesBtn );
	box.setEscapeButton( noBtn );
	box.exec();
	if( box.clickedButton() != yesBtn )
		return false;

	space->showLinks( true );
	if( extraSpace != 0 )
		extraSpace->showLinks( true );
	return true;
}

QPixmap Dlg::linkedDotPixmap()
{
	static QPixmap s_dot;
	if( s_dot.isNull() )
	{
		QImage img( 12, 12, QImage::Format_ARGB32_Premultiplied );
		img.fill( Qt::transparent );
		QPainter p( &img );
		p.setRenderHint( QPainter::Antialiasing, true );
		p.setPen( Qt::NoPen );
		p.setBrush( QColor( 35, 35, 35 ) );
		p.drawEllipse( QRectF( 2.0, 2.0, 8.0, 8.0 ) );
		p.end();
		s_dot = QPixmap::fromImage( img );
	}
	return s_dot;
}

QColor Dlg::linkedRowBackground()
{
	return QColor( 255, 224, 228 );
}

QColor Dlg::linkedRowForeground()
{
	return QColor( 110, 40, 50 );
}

bool Dlg::selectFirstFreeItem( Gui::ListView* lv )
{
	if( lv == 0 )
		return false;
	lv->commit();
	Gui::ListViewItem* curSel = lv->selectedItem();
	if( curSel != 0 && curSel->isSelectable() )
	{
		for( int r = 0; r < lv->count(); ++r )
		{
			if( lv->child( r ) == curSel && !lv->isRowHidden( r, QModelIndex() ) )
				return true;
		}
	}
	lv->selectAll( false );
	for( int r = 0; r < lv->count(); ++r )
	{
		Gui::ListViewItem* it = lv->child( r );
		if( it != 0 && it->isSelectable() && !lv->isRowHidden( r, QModelIndex() ) )
		{
			it->setSelected( true );
			it->setCurrent();
			return true;
		}
	}
	lv->setCurrentIndex( QModelIndex() );
	return false;
}

void Dlg::applyOnlyFreeFilter( Gui::ListView* lv, bool onlyFree )
{
	if( lv == 0 )
		return;
	lv->commit();
	for( int r = 0; r < lv->count(); ++r )
	{
		Gui::ListViewItem* it = lv->child( r );
		const bool hide = ( onlyFree && it != 0 && !it->isSelectable() );
		lv->setRowHidden( r, QModelIndex(), hide );
	}
	selectFirstFreeItem( lv );
}

static double parseDlgFlexDouble( const QString& raw, bool* okOut = 0 )
{
	QString norm = raw.trimmed();
	norm.replace( QLatin1Char( ',' ), QLatin1Char( '.' ) );
	bool ok = false;
	const double v = norm.toDouble( &ok );
	if( okOut )
		*okOut = ok;
	return v;
}

bool Dlg::setParams(QWidget *parent, Dlg::ContourParams & p, Spec::Spectrum* spec)
{
	static std::map<const Spec::Spectrum*, bool> s_specInSigmas;

	if( p.d_baseThreshold <= 0.0f && spec != 0 )
	{
		Root::Int64 planeSamp = 16384;
		if( spec->getDimCount() >= 2 )
			planeSamp = Root::Int64( spec->getScale( DimX ).getSampleCount() ) *
			            Root::Int64( spec->getScale( DimY ).getSampleCount() );
		Spec::Amplitude sig = 0.0f;
		p.d_baseThreshold = Spec::SpecNoiseManager::estimateAutoBaseThreshold( spec, planeSamp, &sig );
		p.d_baseSigma = sig;
	}

	const double sigma = ( p.d_baseSigma > 0.0f ) ? double( p.d_baseSigma ) : 0.0;
	const double defaultBaseIntensity = ( p.d_baseThreshold > 0.0f )
		? double( p.d_baseThreshold )
		: ( sigma > 0.0 ? 5.1 * sigma : 0.0 );

	bool initInSigmas = p.d_inSigmas;
	if( p.d_threshold <= 0.0f )
	{
		initInSigmas = true;
	}
	else if( spec != 0 )
	{
		std::map<const Spec::Spectrum*, bool>::const_iterator it = s_specInSigmas.find( spec );
		if( it != s_specInSigmas.end() )
			initInSigmas = it->second;
	}
	if( sigma <= 0.0 )
		initInSigmas = false;

	double currentIntensity = ( p.d_threshold > 0.0f ) ? double( p.d_threshold ) : defaultBaseIntensity;
	bool programmaticUpdate = true;

	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Set Contour Parameters" );

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Factor:", &dlg ), 0, 0 );
	QLineEdit* factor = new QLineEdit( &dlg );
	contents->addWidget( factor, 0, 1 );
	factor->setText( QString::number( p.d_factor ) );

	contents->addWidget( new QLabel( "Threshold:", &dlg ), 1, 0 );
	QWidget* threshRow = new QWidget( &dlg );
	QHBoxLayout* threshBox = new QHBoxLayout( threshRow );
	threshBox->setContentsMargins( 0, 0, 0, 0 );
	threshBox->setSpacing( 8 );
	QLineEdit* threshold = new QLineEdit( threshRow );
	threshold->setObjectName( "ThresholdLineEdit" );
	QCheckBox* inSigmas = new QCheckBox( "in sigmas", threshRow );
	inSigmas->setObjectName( "ThresholdInSigmasCheck" );
	inSigmas->setEnabled( sigma > 0.0 );
	inSigmas->setChecked( initInSigmas );
	threshBox->addWidget( threshold, 1 );
	threshBox->addWidget( inSigmas );
	contents->addWidget( threshRow, 1, 1 );

	auto formatThresholdField = [&]( bool useSigmas, double intensityVal ) {
		programmaticUpdate = true;
		if( useSigmas && sigma > 0.0 )
			threshold->setText( QString::number( intensityVal / sigma, 'g', 4 ) );
		else
			threshold->setText( QString::number( intensityVal, 'g', 6 ) );
		programmaticUpdate = false;
	};
	formatThresholdField( initInSigmas, currentIntensity );
	programmaticUpdate = false;

	QObject::connect( threshold, &QLineEdit::textChanged, &dlg, [&]( const QString& txt ) {
		if( programmaticUpdate )
			return;
		bool ok = false;
		const double v = parseDlgFlexDouble( txt, &ok );
		if( ok && v >= 0.0 )
			currentIntensity = ( inSigmas->isChecked() && sigma > 0.0 ) ? ( v * sigma ) : v;
	} );

	QObject::connect( inSigmas, &QCheckBox::toggled, &dlg, [&]( bool checked ) {
		if( programmaticUpdate )
			return;
		bool ok = false;
		const double prevVal = parseDlgFlexDouble( threshold->text(), &ok );
		if( ok && prevVal >= 0.0 )
			currentIntensity = ( !checked && sigma > 0.0 ) ? ( prevVal * sigma ) : prevVal;
		formatThresholdField( checked, currentIntensity );
	} );

	contents->addWidget( new QLabel( "Estimated Base Noise:", &dlg ), 2, 0 );
	QLabel* baseNoise = new QLabel( &dlg );
	baseNoise->setObjectName( "EstimatedBaseNoiseLabel" );
	if( p.d_baseThreshold > 0.0f && sigma > 0.0 )
		baseNoise->setText( QString( "%1  (sigma = %2, %3 sigmas)" )
			.arg( p.d_baseThreshold, 0, 'g', 5 )
			.arg( p.d_baseSigma, 0, 'g', 4 )
			.arg( double( p.d_baseThreshold ) / sigma, 0, 'g', 3 ) );
	else if( p.d_baseThreshold > 0.0f )
		baseNoise->setText( QString( "%1  (sigma = %2)" )
			.arg( p.d_baseThreshold, 0, 'g', 5 )
			.arg( p.d_baseSigma, 0, 'g', 4 ) );
	else
		baseNoise->setText( "n/a" );
	contents->addWidget( baseNoise, 2, 1 );

	contents->addWidget( new QLabel( "Option:", &dlg ), 3, 0 );
	QComboBox* option = new QComboBox( &dlg );
	option->addItem( "Positive" );
	option->addItem( "Negative" );
	option->addItem( "Both" );
	contents->addWidget( option, 3, 1 );
	option->setCurrentIndex( p.d_option );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	while( true )
	{
		if( dlg.exec() == QDialog::Accepted )
		{
			bool fOk = false, tOk = false;
			const double fVal = parseDlgFlexDouble( factor->text(), &fOk );
			const double tVal = parseDlgFlexDouble( threshold->text(), &tOk );
			const Root::Float candFactor = fOk ? Root::Float( fVal ) : 0.0f;
			const double candIntensity = ( inSigmas->isChecked() && sigma > 0.0 ) ? ( tVal * sigma ) : tVal;
			const Spec::Amplitude candThresh = tOk ? Spec::Amplitude( candIntensity ) : -1.0f;
			const ContourView::Option candOpt = (ContourView::Option) option->currentIndex();
			if( !fOk || candFactor <= 1.0f || candFactor > 10.0f )
			{
				if( QMessageBox::warning( &dlg, "Set Contour Parameters",
					"Factor must be > 1.0 and <= 10.0", QMessageBox::Ok | QMessageBox::Cancel ) != QMessageBox::Ok )
					return false;
			}else if( !tOk || candThresh < 0.0f )
			{
				if( QMessageBox::warning( &dlg, "Set Contour Parameters",
					"Threshold must be >= 0.0", QMessageBox::Ok | QMessageBox::Cancel ) != QMessageBox::Ok )
					return false;
			}else
			{
				if( p.d_baseThreshold > 0.0f && candThresh > 0.0f &&
				    candThresh < p.d_baseThreshold * 0.98f )
				{
					const QString chosenDesc = ( sigma > 0.0 )
						? QString( "%1 (%2 sigmas)" ).arg( candThresh, 0, 'g', 5 ).arg( double( candThresh ) / sigma, 0, 'g', 3 )
						: QString::number( candThresh, 'g', 5 );
					const QMessageBox::StandardButton ans = QMessageBox::warning(
						&dlg,
						"Contour Level Below Noise Floor",
						QString( "The selected contour threshold %1 is below the estimated baseline noise level (%2, sigma = %3).\n\n"
						         "Rendering contours inside the thermal noise floor may flood the spectrum view with thermal noise and slow down drawing.\n\n"
						         "Apply this threshold anyway?" )
							.arg( chosenDesc )
							.arg( p.d_baseThreshold, 0, 'g', 5 )
							.arg( p.d_baseSigma, 0, 'g', 4 ),
						QMessageBox::Yes | QMessageBox::No,
						QMessageBox::No );
					if( ans != QMessageBox::Yes )
						continue;
				}
				p.d_factor = candFactor;
				p.d_threshold = candThresh;
				p.d_option = candOpt;
				p.d_inSigmas = inSigmas->isChecked();
				if( spec != 0 )
					s_specInSigmas[ spec ] = p.d_inSigmas;
				return true;
			}
		}else
			return false;
	}
}

void Dlg::showInfo(QWidget * parent, const char *title, const char *text)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );
	dlg.resize( 640, 480 );
	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	QTextBrowser* tv = new QTextBrowser( &dlg );
	tv->setText( text );
	top->addWidget( tv );

	QPushButton* ok = new QPushButton( "&Done", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	top->addLayout( buttons );

	dlg.exec();
}

bool Dlg::getBounds(QWidget * parent, Amplitude &min, Amplitude &max,
			const char* title )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Upper:", &dlg ), 0, 0 ); 
	QLineEdit* upper = new QLineEdit( &dlg );
	contents->addWidget( upper, 0, 1 );
	str = QString::asprintf(  "%.0f", max  );
	upper->setText( str );

	contents->addWidget( new QLabel( "Lower:", &dlg ), 1, 0 ); 
	QLineEdit* lower = new QLineEdit( &dlg );
	contents->addWidget( lower, 1, 1 );
	str = QString::asprintf(  "%.0f", min  );
	lower->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	while( true )
	{
		if( dlg.exec() == QDialog::Accepted )
		{
			Amplitude u = upper->text().toFloat();
			Amplitude l = lower->text().toFloat();
			if( u < 0.0 )
			{
				if( QMessageBox::critical( parent, title, 
					"Upper must be equal or greater than zero!", "&OK", "&Cancel" ) != 0 )
					return false;
			}if(  l > 0.0 )
			{
				if( QMessageBox::critical( parent, title, 
					"Lower must be equal or smaller than zero!", "&OK", "&Cancel" ) != 0 )
					return false;
			}else if( u == 0.0 && l == 0.0 )
			{
				if( QMessageBox::critical( parent, title, 
					"Set at least one bound not zero!", "&OK", "&Cancel" ) != 0 )
					return false;
			}else
			{
				min = l;
				max = u;
				return true;
			}
		}else
			return false;
	}
}

bool Dlg::getPhase(QWidget * parent, float &phi, float &psi)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Set Phase" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Phi 0:", &dlg ), 0, 0 ); 
	QLineEdit* upper = new QLineEdit( &dlg );
	contents->addWidget( upper, 0, 1 );
	str = QString::asprintf(  "%0.1f", phi  );
	upper->setText( str );

	contents->addWidget( new QLabel( "Phi 1:", &dlg ), 1, 0 ); 
	QLineEdit* lower = new QLineEdit( &dlg );
	contents->addWidget( lower, 1, 1 );
	str = QString::asprintf(  "%0.1f", psi  );
	lower->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool done;
	while( dlg.exec() == QDialog::Accepted )
	{
		float u = upper->text().toFloat( &done );
		if( !done )
		{
			if( QMessageBox::critical( parent, "Set Phase", 
				"Invalid value for phi 0!", "&OK", "&Cancel" ) != 0 )
				continue;
		}			
		float l = lower->text().toFloat( &done );
		if( !done )
		{
			if( QMessageBox::critical( parent, "Set Phase", 
				"Invalid value for phi 1!", "&OK", "&Cancel" ) != 0 )
				continue;
		}			
		phi = u;
		psi = l;
		return true;
	}
	return false;
}

bool Dlg::getValue(QWidget * parent, Value& val, bool setName)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Set Value" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Label:", &dlg ), 0, 0 ); 
	QLineEdit* tag = new QLineEdit( &dlg );
	if( !setName )
		tag->setReadOnly( true );
	contents->addWidget( tag, 0, 1 );
	tag->setText( val.d_name.data() );

	contents->addWidget( new QLabel( "Mean:", &dlg ), 1, 0 ); 
	QLineEdit* mean = new QLineEdit( &dlg );
	contents->addWidget( mean, 1, 1 );
	str.setNum( val.d_dp.d_mean );
	if( !setName )
		mean->setText( str );

	contents->addWidget( new QLabel( "Std.Dev.:", &dlg ), 2, 0 ); 
	QLineEdit* dev = new QLineEdit( &dlg );
	contents->addWidget( dev, 2, 1 );
	str.setNum( val.d_dp.d_dev );
	if( !setName )
		dev->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	while( true )
	{
		if( dlg.exec() == QDialog::Accepted )
		{
			bool ok1, ok2;
			val.d_dp.d_mean = mean->text().toFloat( &ok1 );
			val.d_dp.d_dev = dev->text().toFloat( &ok2 );
			if( !ok1 || !ok2 )
			{
				QMessageBox::critical( &dlg, "Get Value",
						"Invalid ppm value!", "&Cancel" );
				continue;
			}
			if( setName )
				val.d_name = tag->text().toLatin1();
			return true;
		}else
			return false;
	}
}

bool Dlg::selectStrings(QWidget * parent, const char* title, StringSet & sl, bool multi )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );
	dlg.resize( 200, 400 );
	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	QListWidget* lb = new QListWidget( &dlg );
	if( multi )
		lb->setSelectionMode( QAbstractItemView::ExtendedSelection );
	StringSet::iterator pos;
	for( pos = sl.begin(); pos != sl.end(); ++pos )
		lb->addItem( (*pos).data() );
	lb->sortItems();
	top->addWidget( lb );
	QObject::connect( lb, SIGNAL( itemDoubleClicked( QListWidgetItem * ) ), &dlg, SLOT( accept() ) );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		sl.clear();
        for( int i = 0; i < int(lb->count()); i++ )
		{
			if( lb->item( i )->isSelected() )
				sl.insert( lb->item( i )->text().toLatin1() );
		}
		return true;
	}else
		return false;
}

PeakList* Dlg::selectPeakList(QWidget * parent, Project * pro)
{
	assert( pro );
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Select Peaklist" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	QListWidget* lb = new QListWidget( &dlg );
	const Project::PeakListMap& pm = pro->getPeakLists();
	Project::PeakListMap::const_iterator pos;
	for( pos = pm.begin(); pos != pm.end(); ++pos )
		lb->addItem( (*pos).second->getName().data() );

	lb->sortItems();
	top->addWidget( lb );
	QObject::connect( lb, SIGNAL( itemDoubleClicked( QListWidgetItem * ) ), &dlg, SLOT( accept() ) );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		return lb->currentItem() ? pro->findPeakList( lb->currentItem()->text().toLatin1() ) : 0;
	}else
		return 0;
}

bool Dlg::getPredSucc(QWidget* parent, int &pred, int &succ)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Enter the Spin Systems to Link" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Predecessor:", &dlg ), 1, 0 ); 
	QLineEdit* mean = new QLineEdit( &dlg );
	contents->addWidget( mean, 1, 1 );
	mean->setText( str );

	contents->addWidget( new QLabel( "Successor:", &dlg ), 2, 0 ); 
	QLineEdit* dev = new QLineEdit( &dlg );
	contents->addWidget( dev, 2, 1 );
	dev->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		pred = mean->text().toUInt();
		succ = dev->text().toUInt();
		return true;
	}else
		return false;
}

bool Dlg::getFrameSize( QWidget* parent, float& w, float& h )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Set Frame Size" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	str = QString::asprintf(  "%0.0f", w  );
	contents->addWidget( new QLabel( "Width (mm):", &dlg ), 1, 0 ); 
	QLineEdit* width = new QLineEdit( &dlg );
	contents->addWidget( width, 1, 1 );
	width->setText( str );

	str = QString::asprintf(  "%0.0f", h  );
	contents->addWidget( new QLabel( "Height (mm):", &dlg ), 2, 0 ); 
	QLineEdit* height = new QLineEdit( &dlg );
	contents->addWidget( height, 2, 1 );
	height->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		w = width->text().toFloat();
		h = height->text().toFloat();
		return true;
	}else
		return false;
}

bool Dlg::getPpmRange( QWidget* parent, PpmRange& w, PpmRange& h, const char* title )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	str = QString::asprintf(  "%0.3f", w.first  );
	contents->addWidget( new QLabel( "Horizontal (ppm/ppm):", &dlg ), 1, 0 ); 
	QLineEdit* w1 = new QLineEdit( &dlg );
	contents->addWidget( w1, 1, 1 );
	w1->setText( str );

	str = QString::asprintf(  "%0.3f", w.second  );
	QLineEdit* w2 = new QLineEdit( &dlg );
	contents->addWidget( w2, 1, 2 );
	w2->setText( str );

	if( w.first == 0.0 && w.second == 0.0 )
	{
		w1->setReadOnly( true );
		w2->setReadOnly( true );
	}

	str = QString::asprintf(  "%0.3f", h.first  );
	contents->addWidget( new QLabel( "Vertical (ppm/ppm):", &dlg ), 2, 0 ); 
	QLineEdit* h1 = new QLineEdit( &dlg );
	contents->addWidget( h1, 2, 1 );
	h1->setText( str );

	str = QString::asprintf(  "%0.3f", h.second  );
	QLineEdit* h2 = new QLineEdit( &dlg );
	contents->addWidget( h2, 2, 2 );
	h2->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		w.first = w1->text().toFloat();
		h.first = h1->text().toFloat();
		w.second = w2->text().toFloat();
		h.second = h2->text().toFloat();
		return true;
	}else
		return false;
}

bool Dlg::getResolution( QWidget* parent, Root::Long& sh, Root::UInt8& ch,
						Root::Long& sv, Root::UInt8& cv )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Set Ruler Resolution" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	str = QString::asprintf(  "%d", sh  );
	contents->addWidget( new QLabel( "Horizontal (TWIP/count):", &dlg ), 1, 0 ); 
	QLineEdit* w1 = new QLineEdit( &dlg );
	contents->addWidget( w1, 1, 1 );
	w1->setText( str );

	str = QString::asprintf(  "%d", int( ch )  );
	QLineEdit* w2 = new QLineEdit( &dlg );
	contents->addWidget( w2, 1, 2 );
	w2->setText( str );

	str = QString::asprintf(  "%d", sv  );
	contents->addWidget( new QLabel( "Vertical (TWIP/count):", &dlg ), 2, 0 ); 
	QLineEdit* h1 = new QLineEdit( &dlg );
	contents->addWidget( h1, 2, 1 );
	h1->setText( str );

	str = QString::asprintf(  "%d", int( cv )  );
	QLineEdit* h2 = new QLineEdit( &dlg );
	contents->addWidget( h2, 2, 2 );
	h2->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool done = true;
	if( dlg.exec() == QDialog::Accepted )
	{
		bool _ok; 
		int _sh, _sv, _ch, _cv;
		_sh = w1->text().toULong( &_ok ); done = done && _ok;
		_sv = h1->text().toUShort( &_ok ); done = done && _ok;
		_ch = w2->text().toULong( &_ok ); done = done && _ok;
		_cv = h2->text().toUShort( &_ok ); done = done && _ok;
		if( !done || _sh <= 0 || _sv <= 0 || _ch <= 0 || _cv <= 0 )
		{
			QMessageBox::critical( &dlg, "Set Ruler Resolution",
					"Invalid value entries!", "&Cancel" );
			return false;
		}
		sh = _sh;
		sv = _sv;
		ch = _ch;
		cv = _cv;
		return true;
	}else
		return false;
}

bool Dlg::getPpmPoint( QWidget* parent, PpmPoint& p, const QString& title, const QStringList& labels, bool onlyLabels )
{
    Q_ASSERT( labels.isEmpty() || labels.size() == p.size() );

	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
    QGridLayout* contents = new QGridLayout();

	Root::Vector<QLineEdit*> e( p.size() );

	Dimension d;
	for( d = 0; d < p.size(); d++ )
	{
        if( !labels.isEmpty() && onlyLabels )
            str = labels[d];
        else if( !labels.isEmpty() )
            str = QString::asprintf(  "Dim. %s (%s):", getDimSymbol( d ), labels[d].toLatin1().data()  );
        else
            str = QString::asprintf(  "Dim. %s (%s):", getDimLetter( d, false ), getDimSymbol( d, true )  );
        contents->addWidget( new QLabel( str, &dlg ), d, 0 );
		str = QString::asprintf(  "%0.3f", p[ d ]  );
		e[ d ] = new QLineEdit( &dlg );
		contents->addWidget( e[ d ], d, 1 );
		e[ d ]->setText( str );
	}

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool _ok;
	int err = 0;
	while( dlg.exec() == QDialog::Accepted )
	{
		err = 0;
		for( d = 0; d < p.size(); d++ )
		{
			p[ d ] = e[ d ]->text().toFloat( &_ok );
			if( !_ok )
				err++;
		}
		if( err )
		{
			QMessageBox::critical( &dlg, title,
					"Invalid PPM value!", "&Cancel" );
			continue;
		}
		return true;
	}
	return false;
}

bool Dlg::getLocation( QWidget* parent, Location& p, const char* title, bool r )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	Root::Vector<QLineEdit*> e( 4 );

	Dimension d;
	for( d = 0; d < 3; d++ )
	{
		str = QString::asprintf(  "Dim. %s:", getDimLetter( d, false )  );
		contents->addWidget( new QLabel( str, &dlg ), d, 0 ); 
		str = QString::asprintf(  "%0.3f", p.d_pos[ d ]  );
		e[ d ] = new QLineEdit( &dlg );
		contents->addWidget( e[ d ], d, 1 );
		e[ d ]->setText( str );
	}
	if( r )
	{
		contents->addWidget( new QLabel( "R-Value:", &dlg ), d, 0 ); 
		str = QString::asprintf(  "%0.3f", p.d_dev  );
		e[ 3 ] = new QLineEdit( &dlg );
		contents->addWidget( e[ d ], 3, 1 );
		e[ 3 ]->setText( str );
	}

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool _ok;
	int err = 0;
	while( dlg.exec() == QDialog::Accepted )
	{
		err = 0;
		for( d = 0; d < 3; d++ )
		{
			p.d_pos[ d ] = e[ d ]->text().toFloat( &_ok );
			if( !_ok )
				err++;
		}
		if( err )
		{
			QMessageBox::critical( &dlg, title,
					"Invalid coordinate!", "&Cancel" );
			continue;
		}
		if( r )
		{
			p.d_dev = e[ 3 ]->text().toFloat( &_ok );
			if( !_ok )
			{
				QMessageBox::critical( &dlg, title,
						"Invalid R-Value!", "&Cancel" );
				continue;
			}
		}
		return true;
	}
	return false;
}

bool Dlg::getSubMatCount( QWidget* parent, Spectrum* s, Root::Extension& p, double& fac )
{
	const char* title = "Create XEASY Spectrum";
	assert( s && s->getDimCount() == p.size() );
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	QLineEdit* f;
	top->addWidget( new QLabel( "Please	enter an amplitude multiplication factor:\n"
			"(default complies with the allowed EASY amplitude range)", &dlg ) ); 
	str = QString::asprintf(  "%f", fac  );
	f = new QLineEdit( &dlg );
	top->addWidget( f );
	f->setText( str );

	Root::Vector<QLineEdit*> e( p.size() );

	top->addWidget( new QLabel( "Please	enter the number of submatrices:\n"
		"(range 1..#points, where 1 corresponds to no submatrix)", &dlg ) ); 
	Dimension d;
	for( d = 0; d < p.size(); d++ )
	{
		str = QString::asprintf(  "Dim. %s (%s, %d points):", getDimLetter( d, false ),
			s->getScale( d ).getColor().getIsoLabel(), 
			s->getScale( d ).getSampleCount()  );
		contents->addWidget( new QLabel( str, &dlg ), d, 0 ); 
		str = QString::asprintf(  "%d", p[ d ]  );
		e[ d ] = new QLineEdit( &dlg );
		contents->addWidget( e[ d ], d, 1 );
		e[ d ]->setText( str );
	}

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool _ok;
	int err = 0;
	int warn = 0;
	while( dlg.exec() == QDialog::Accepted )
	{
		err = 0;
		warn = 0;
		fac = f->text().toDouble( &_ok );
		if( !_ok )
		{
			QMessageBox::critical( &dlg, title,
					"Invalid floating point value!", "&Cancel" );
			continue;
		}

		for( d = 0; d < p.size(); d++ )
		{
			p[ d ] = e[ d ]->text().toUInt( &_ok );
			if( !_ok || p[ d ] == 0 || p[ d ] >= s->getScale( d ).getSampleCount() )
				err++;
			if( s->getScale( d ).getSampleCount() % p[ d ] != 0 )
				warn++;
		}
		if( err )
		{
			QMessageBox::critical( &dlg, title,
					"Submatrix count must be within 1 and the number of sample points!", "&Cancel" );
			continue;
		}
		if( warn )
		{
			switch( QMessageBox::warning( &dlg, title,
					"The spectrum will be shortened using the given number of submatrices!",
												  "&Accept", "&Change", "&Cancel",
												  0,		// Enter == button 0
												  2 ) )		// Escape == button 2
			{
			case 0:
				return true;
			case 1:
				continue;
			default:
				return false;	// Don't do it.
			}
		}
		return true;
	}
	return false;
}

bool Dlg::getSpinParams(QWidget * parent, SpinParams & sp)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Get Spin Parameters" );

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Shift:", &dlg ), 1, 0 ); 
	QLineEdit* _shift = new QLineEdit( &dlg );
	contents->addWidget( _shift, 1, 1 );

	contents->addWidget( new QLabel( "Label:", &dlg ), 2, 0 ); 
	QLineEdit* _lbl = new QLineEdit( &dlg );
	contents->addWidget( _lbl, 2, 1 );

	contents->addWidget( new QLabel( "Atom:", &dlg ), 3, 0 ); 
	QComboBox* _atom = new QComboBox( &dlg );
	for( int i = AtomType::H1; i < AtomType::MaxIsotope; i++ )
		_atom->addItem( AtomType::s_labels[ i ] );
	contents->addWidget( _atom, 3, 1 );
	_atom->setCurrentIndex( 0 );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool doit;
	while( dlg.exec() == QDialog::Accepted )
	{
		sp.d_type = AtomType::Isotope( _atom->currentIndex() + 1 );
		sp.d_shift = _shift->text().toFloat( &doit );
		if( !doit )
		{
			QMessageBox::critical( &dlg, "Get Spin Parameters",
					"Invalid ppm value!", "&Cancel" );
		}else if( !SpinLabel::parse( (_lbl->text()).toLatin1().constData(), sp.d_label )  )
		{
			QMessageBox::critical( &dlg, "Get Spin Parameters",
					"Invalid spin label syntax!", "&Cancel" );
		}else
		{
			return true;
		}
	}
	return false;
}

bool Dlg::getLabels( QWidget* parent, Root::Index x, Root::Index y, 
			SpinLabel& lx, SpinLabel& ly, const SpinLabelSet& sx,
			const SpinLabelSet& sy )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Edit Spin Labels" );

	QString str;
	SpinLabelSet::const_iterator i;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	if( x )
		str = QString::asprintf(  "Dim. x: Spin %d", x  );
	else
        str = QString::asprintf(  "Dim. x: New Spin"  );
	contents->addWidget( new QLabel( str, &dlg ), 1, 0 ); 
	QComboBox* _x = new QComboBox( &dlg ); _x->setEditable( true );
	for( i = sx.begin(); i != sx.end(); ++i )
		_x->addItem( (*i).data() );
	_x->model()->sort( 0 );
	contents->addWidget( _x, 1, 1 );
	_x->setEditText( lx.data() );

	if( y )
		str = QString::asprintf(  "Dim. y: Spin %d", y  );
	else
        str = QString::asprintf(  "Dim. y: New Spin"  );
	contents->addWidget( new QLabel( str, &dlg ), 2, 0 ); 
	QComboBox* _y = new QComboBox( &dlg ); _y->setEditable( true );
	for( i = sy.begin(); i != sy.end(); ++i )
		_y->addItem( (*i).data() );
	_y->model()->sort( 0 );
	contents->addWidget( _y, 2, 1 );
	_y->setEditText( ly.data() );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	while( dlg.exec() == QDialog::Accepted )
	{
		if( !SpinLabel::parse( (_x->currentText()).toLatin1().constData(), lx ) )
		{
			QMessageBox::critical( &dlg, "Edit Spin Labels",
					"Invalid x label!", "&Cancel" );
			continue;
		}
		if( !SpinLabel::parse( (_y->currentText()).toLatin1().constData(), ly ) )
		{
			QMessageBox::critical( &dlg, "Edit Spin Labels",
					"Invalid y label!", "&Cancel" );
			continue;
		}
		return true;
	}
	return false;
}

bool Dlg::getLabelPoint(QWidget * parent, const SpinLabelPoints& pairs, SpinLabelPoint& res, Dimension count, const char *title)
{
    QDialog dlg( parent ); dlg.setModal( true );
    dlg.setWindowTitle( title );

    QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
    QHBoxLayout* buttons = new QHBoxLayout();

    Gui::ListView* lb = new Gui::ListView( &dlg );
    lb->setAllColumnsShowFocus( true );
    lb->setShowSortIndicator( true );
    lb->setRootIsDecorated(false);
    for( int d = 0; d < count; d++ )
        lb->addColumn( Spec::getDimSymbol( d ) );

    foreach( SpinLabelPoint p, pairs )
    {
        bool ok = true;
        for( int d = 0; d < count; d++ )
            if( false ) // p[d].isNull() )
            {
                ok = false;
                break;
            }
        if( ok )
            new _LabelPairItem( lb, p );
    }

    top->addWidget( lb );
    QCheckBox* draft = new QCheckBox( "&Draft", &dlg );
    top->addWidget( draft );
    QObject::connect( lb, SIGNAL( doubleClicked ( Gui::ListViewItem * ) ),
        &dlg, SLOT( accept() ) );

    QPushButton* ok = new QPushButton( "&OK", &dlg );
    QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
    buttons->addWidget( ok );
    ok->setDefault( true );

    QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
    QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
    buttons->addWidget( cancel );

    top->addLayout( buttons );
    //dlg.resize( 800, 600 ); // RISK

    QMetaObject::invokeMethod( lb, "resizeAllColumnsToContents", Qt::QueuedConnection );
    if( dlg.exec() == QDialog::Accepted && lb->selectedItem() )
    {
        _LabelPairItem* i = (_LabelPairItem*)lb->selectedItem();
        res = i->d_pair;
        if( draft->isChecked() )
        {
            for( int i = 0; i < count; i++ )
                res[i].setDraft();
        }
        return true;
    }else
        return false;
}

_LabelSysTypeDlg::_LabelSysTypeDlg( QWidget* parent, Repository* rep, SpectrumType* st, 
	Dimension x, Dimension y ):
	QDialog( parent ), d_rep( rep ), d_st( st ), d_x( x ), d_y( y )
{
	setModal( true );
	setWindowTitle( "Pick System" );

	QString str;
	SpinLabelSet::const_iterator i;

	QVBoxLayout* top = new QVBoxLayout( this  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	str = QString::asprintf(  "Dim. x: New Spin"  );
	contents->addWidget( new QLabel( str, this ), 1, 0 ); 
	d_lx = new QComboBox( this ); d_lx->setEditable( true );
	contents->addWidget( d_lx, 1, 1 );

	str = QString::asprintf(  "Dim. y: New Spin"  );
	contents->addWidget( new QLabel( str, this ), 2, 0 ); 
	d_ly = new QComboBox( this ); d_ly->setEditable( true );
	contents->addWidget( d_ly, 2, 1 );

	str = QString::asprintf(  "System Type:"  );
	contents->addWidget( new QLabel( str, this ), 3, 0 ); 

	Repository::SystemTypeMap::const_iterator p;
	const Repository::SystemTypeMap& sm = d_rep->getSystemTypes();
	d_z = new QComboBox( this );
	d_z->addItem( "" );
	for( p = sm.begin(); p != sm.end(); ++p )
		d_z->addItem( (*p).second->getName().data() );
	d_z->model()->sort( 0 );
	contents->addWidget( d_z, 3, 1 );

	contents->addWidget( new QLabel( "Remember", this ), 4, 0 ); 
	d_r = new QCheckBox( this );
	d_r->setChecked( s_remember );
	contents->addWidget( d_r, 4, 1 );

	QPushButton* ok = new QPushButton( "&OK", this );
	QObject::connect( ok, SIGNAL( clicked() ), this, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", this );
	QObject::connect( cancel, SIGNAL( clicked() ), this, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );
	connect( d_z, SIGNAL( activated ( int ) ), this, SLOT( handleSysType() ) );
}

void _LabelSysTypeDlg::setSysType( SystemType* s )
{
	if( !s_remember )
		s_sys = s;
}

bool _LabelSysTypeDlg::select( SpinLabel& lx, SpinLabel& ly )
{
	if( s_remember && s_sys )
	{
		for( int i = 0; i < d_z->count(); i++ )
		{
			if( d_z->itemText( i ) == s_sys->getName().data() )
			{
				d_z->setCurrentIndex( i );
				break;
			}
		}
	}
	handleSysType();

	if( !s_remember )
	{
		d_lx->setEditText( lx.data() );
		d_ly->setEditText( ly.data() );
	}else
	{
		d_lx->setEditText( s_lx.data() );
		d_ly->setEditText( s_ly.data() );
	}
	if( lx.isNull() && d_lx->count() == 2 )
		d_lx->setEditText( d_lx->itemText( 1 ) );
	if( ly.isNull() && d_ly->count() == 2 )
		d_ly->setEditText( d_ly->itemText( 1 ) );

	while( exec() == QDialog::Accepted )
	{
		if( !SpinLabel::parse( (d_lx->currentText()).toLatin1().constData(), lx ) )
		{
			QMessageBox::critical( this, "Edit Spin Labels",
					"Invalid x label!", "&Cancel" );
			continue;
		}
		if( !SpinLabel::parse( (d_ly->currentText()).toLatin1().constData(), ly ) )
		{
			QMessageBox::critical( this, "Edit Spin Labels",
					"Invalid y label!", "&Cancel" );
			continue;
		}
		s_remember = d_r->isChecked();
		s_lx = lx;
		s_ly = ly;
		return true;
	}
	return false;
}
void _LabelSysTypeDlg::handleSysType()
{
	QString lx = d_lx->currentText();
	QString ly = d_ly->currentText();

	SpinLabelSet::const_iterator i;
	s_sys = d_rep->getTypes()->findSystemType( d_z->currentText().toLatin1() );
	SpinLabelSet sx = d_st->getLabels( d_x );
	SpinLabelSet sy = d_st->getLabels( d_y );
	NmrExperiment* e;
	e = d_rep->getTypes()->inferExperiment1( d_st, s_sys );
	if( e )
		e->getColumn( d_x, sx );
	e = d_rep->getTypes()->inferExperiment1( d_st, s_sys );
	if( e )
		e->getColumn( d_y, sy );
	d_lx->clear();
	d_lx->addItem( "?" );
	for( i = sx.begin(); i != sx.end(); ++i )
		d_lx->addItem( (*i).data() );
	d_lx->model()->sort( 0 );
	d_ly->clear();
	d_ly->addItem( "?" );
	for( i = sy.begin(); i != sy.end(); ++i )
		d_ly->addItem( (*i).data() );
	d_ly->model()->sort( 0 );

	if( lx == "?" && d_lx->count() == 2 )
		d_lx->setEditText( d_lx->itemText( 1 ) );
	else
		d_lx->setEditText( lx );
	if( ly == "?" && d_ly->count() == 2 )
		d_ly->setEditText( d_ly->itemText( 1 ) );
	else
		d_ly->setEditText( ly );
}

SystemType* _LabelSysTypeDlg::s_sys = 0;
bool _LabelSysTypeDlg::s_remember = false;
SpinLabel _LabelSysTypeDlg::s_lx, _LabelSysTypeDlg::s_ly;

bool Dlg::getLabelsSysType( QWidget* parent, LP& lp, 
	Repository* rep, SpectrumType* st, Dimension x, Dimension y )
{
	_LabelSysTypeDlg dlg( parent, rep, st, x, y );

	dlg.setSysType( lp.d_sys );
	bool res = dlg.select( lp.d_x, lp.d_y );
	lp.d_sys = dlg.getSysType();
	return res;
}

bool Dlg::getLabel( QWidget* parent, SpinLabel& lx, 
			const SpinLabelSet& sx )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Select Spin Label" );
	dlg.setMinimumSize( 200, 200 );	// RISK

	QString str;
	SpinLabelSet::const_iterator i;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QVBoxLayout* contents = new QVBoxLayout(&dlg);

	QListWidget* _x = new QListWidget( &dlg );
	// _x->setRowMode( QListBox::FitToHeight );
	_x->setFlow( QListView::TopToBottom ); _x->setWrapping( true );
	_x->addItem( "?" );
	if( lx.isNull() )
		_x->setCurrentRow( _x->count() - 1 );
	_x->addItem( "?-1" );
	for( i = sx.begin(); i != sx.end(); ++i )
	{
		_x->addItem( (*i).data() );
		if( (*i) == lx )
			_x->setCurrentRow( _x->count() - 1 );
	}
	contents->addWidget( _x );
	_x->sortItems();

	QWidget* box = new QWidget( &dlg );
	QHBoxLayout* boxLay = new QHBoxLayout( box );
	boxLay->setContentsMargins( 0, 0, 0, 0 );
	QCheckBox* cb = new QCheckBox( "&Draft (?)", box );
	cb->setChecked( (lx.isNull())?s_draft:(!lx.isFinal()) );
	boxLay->addWidget( cb );
	boxLay->addWidget( new QLabel( "    Selected: ", box ) );
	QLineEdit* _z = new QLineEdit( box );
	_z->setMaxLength( 10 );
	_z->setText( _x->currentItem() ? _x->currentItem()->text() : QString() );
	boxLay->addWidget( _z );
	contents->addWidget( box );
	QObject::connect( _x, SIGNAL( currentTextChanged( const QString & ) ), _z, SLOT( setText( const QString& ) ) );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	QObject::connect( _x, SIGNAL( itemDoubleClicked( QListWidgetItem * ) ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	while( dlg.exec() == QDialog::Accepted )
	{
		if( !SpinLabel::parse( (_z->text()).toLatin1().constData(), lx ) )
		{
			QMessageBox::critical( &dlg, "Select Spin Label",
					"Invalid label!", "&Cancel" );
			continue;
		}
		s_draft = cb->isChecked();
		lx.setFinal( !s_draft );
		return true;
	}
	return false;
}

bool Dlg::getLabelPair( QWidget* parent, Root::SymbolString& CA, 
						  Root::SymbolString& CB,
						  const char* title, const char* up, const char* lo )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( up, &dlg ), 1, 0 ); 
	QLineEdit* _ca = new QLineEdit( &dlg );
	contents->addWidget( _ca, 1, 1 );
	_ca->setText( CA.data() );

	contents->addWidget( new QLabel( lo, &dlg ), 2, 0 ); 
	QLineEdit* _cb = new QLineEdit( &dlg );
	contents->addWidget( _cb, 2, 1 );
	_cb->setText( CB.data() );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		CA = _ca->text().toLatin1();
		CB = _cb->text().toLatin1();
		return true;
	}else
		return false;
}

static Gui::ListView* createList( QDialog* parent, const Dlg::SpinRanking & spins,
	bool withStatusCol = false, Spin* linkRef = 0 )
{
	Gui::ListView* lb = new Gui::ListView( parent );
	lb->setAllColumnsShowFocus( true );
	lb->setShowSortIndicator( true );
	lb->setRootIsDecorated( false );
	lb->addColumn( "Fit" );
	lb->addColumn( "Shift" );
	lb->addColumn( "Spin" );
	lb->addColumn( "Sys." );
	if( withStatusCol )
		lb->addColumn( "Status" );

	Dlg::SpinRanking::const_iterator p;
	for( p = spins.begin(); p != spins.end(); ++p )
	{
		const bool linked = ( linkRef != 0 && (*p).first != 0 && linkRef->findLink( (*p).first ) != 0 );
		new Dlg::SpinItem( lb, (*p).first, (*p).second, linked );
	}
	lb->commit();
	lb->resizeAllColumnsToContents();
	return lb;
}

Spin* Dlg::selectSpin(QWidget * parent, const SpinRanking & spins, const char *title, Spin* linkRef)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );
	if( linkRef != 0 )
		dlg.resize( 480, 360 );

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	Gui::ListView* lb = createList( &dlg, spins, linkRef != 0, linkRef );
	lb->setSorting( 0, false );
	selectFirstFreeItem( lb );
	lb->resizeAllColumnsToContents();
	top->addWidget( lb );

	QCheckBox* onlyFree = new QCheckBox( "Only free", &dlg );
	onlyFree->setVisible( linkRef != 0 );
	buttons->addWidget( onlyFree );
	buttons->addStretch( 1 );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, &QPushButton::clicked, &dlg, &QDialog::reject );
	buttons->addWidget( cancel );

	top->addLayout( buttons );

	bool inSync = false;
	auto updateOk = [&]()
	{
		Gui::ListViewItem* sel = lb->selectedItem();
		ok->setEnabled( sel != 0 && sel->isSelectable() );
	};
	auto refreshFilter = [&]()
	{
		if( inSync )
			return;
		inSync = true;
		applyOnlyFreeFilter( lb, onlyFree->isChecked() );
		updateOk();
		inSync = false;
	};
	auto tryAccept = [&]()
	{
		Gui::ListViewItem* sel = lb->selectedItem();
		if( sel != 0 && sel->isSelectable() )
			dlg.accept();
	};

	QObject::connect( ok, &QPushButton::clicked, &dlg, tryAccept );
	QObject::connect( lb, &Gui::ListView::doubleClicked, &dlg, [&]( Gui::ListViewItem* ) { tryAccept(); } );
	QObject::connect( lb, &Gui::ListView::returnPressed, &dlg, [&]( Gui::ListViewItem* ) { tryAccept(); } );
	QObject::connect( onlyFree, &QCheckBox::toggled, &dlg, [&]( bool ) { refreshFilter(); } );
	if( lb->model() )
		QObject::connect( lb->model(), &QAbstractItemModel::modelReset, &dlg, refreshFilter );
	if( lb->selectionModel() )
		QObject::connect( lb->selectionModel(), &QItemSelectionModel::selectionChanged, &dlg, [&]( const QItemSelection&, const QItemSelection& ) { updateOk(); } );
	updateOk();

	const int execRes = dlg.exec();
	inSync = true;
	if( execRes == QDialog::Accepted && lb->selectedItem() && lb->selectedItem()->isSelectable() )
	{
		SpinItem* i = static_cast<SpinItem*>( lb->selectedItem() );
		return i->getSpin();
	}
	return 0;
}

namespace
{
	static Dlg::SpinTuple runMultiSpinSelectDialog(
		QWidget* parent,
		const std::vector<const Dlg::SpinRanking*>& rankings,
		const std::vector<const char*>& labels,
		const std::vector<Dimension>& dims,
		const char* title,
		Spectrum* spec,
		const SpinPoint& fixedAnchor )
	{
		const int N = int( rankings.size() );
		QDialog dlg( parent );
		dlg.setModal( true );
		dlg.setWindowTitle( title );
		dlg.resize( 340 * N, 380 );

		QVBoxLayout* top = new QVBoxLayout( &dlg );
		top->setContentsMargins( 10, 10, 10, 10 );
		QHBoxLayout* hbox = new QHBoxLayout();
		QHBoxLayout* buttons = new QHBoxLayout();

		// Determine active spin-link edges:
		// 1) Fixed anchor edges: anchor[da] <-> list m (when fixedAnchor is provided and spec->isNoesy(da, dims[m]))
		// 2) Internal edges (a < b): list a <-> list b
		std::vector< std::vector<Spin*> > fixedLinksForList( N );
		std::vector< std::pair<int,int> > internalEdges;
		bool hasAnyLinkRule = false;

		if( spec != 0 && !fixedAnchor.isZero() )
		{
			for( int m = 0; m < N; ++m )
			{
				const Dimension dm = dims[ m ];
				for( Dimension da = 0; da < spec->getDimCount(); ++da )
				{
					bool isDialogDim = false;
					for( int k = 0; k < N; ++k )
						if( dims[ k ] == da )
							isDialogDim = true;
					if( isDialogDim || fixedAnchor[ da ] == 0 )
						continue;
					if( spec->isNoesy( da, dm ) )
					{
						fixedLinksForList[ m ].push_back( fixedAnchor[ da ] );
						hasAnyLinkRule = true;
					}
				}
			}
		}

		if( N == 2 && fixedAnchor.isZero() )
		{
			if( spec == 0 || spec->isNoesy( dims[ 0 ], dims[ 1 ] ) || spec->hasNoesy() )
			{
				internalEdges.push_back( std::make_pair( 0, 1 ) );
				hasAnyLinkRule = true;
			}
		}else if( spec != 0 )
		{
			for( int a = 0; a < N; ++a )
			{
				for( int b = a + 1; b < N; ++b )
				{
					if( spec->isNoesy( dims[ a ], dims[ b ] ) )
					{
						internalEdges.push_back( std::make_pair( a, b ) );
						hasAnyLinkRule = true;
					}
				}
			}
		}

		std::vector<Gui::ListView*> lbs( N, 0 );
		for( int m = 0; m < N; ++m )
		{
			lbs[ m ] = createList( &dlg, *rankings[ m ], hasAnyLinkRule, 0 );
			lbs[ m ]->setSorting( 0, false );
			hbox->addWidget( new QLabel( QString::fromLatin1( labels[ m ] ), &dlg ) );
			hbox->addWidget( lbs[ m ] );
		}

		QCheckBox* onlyFree = new QCheckBox( "Only free", &dlg );
		onlyFree->setVisible( hasAnyLinkRule );
		buttons->addWidget( onlyFree );
		buttons->addStretch( 1 );

		QPushButton* ok = new QPushButton( "&OK", &dlg );
		buttons->addWidget( ok );
		ok->setDefault( true );

		QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
		QObject::connect( cancel, &QPushButton::clicked, &dlg, &QDialog::reject );
		buttons->addWidget( cancel );

		top->addLayout( hbox );
		top->addLayout( buttons );

		auto getSelectedSpin = [&]( int m ) -> Spin*
		{
			Gui::ListViewItem* it = lbs[ m ]->selectedItem();
			if( it != 0 && it->isSelectable() )
				return static_cast<Dlg::SpinItem*>( it )->getSpin();
			return 0;
		};

		auto isSelectionTupleExecutable = [&]() -> bool
		{
			for( int m = 0; m < N; ++m )
			{
				if( getSelectedSpin( m ) == 0 )
					return false;
			}
			if( !hasAnyLinkRule )
				return true;
			bool anyMissingLink = false;
			for( int m = 0; m < N; ++m )
			{
				Spin* sm = getSelectedSpin( m );
				for( size_t k = 0; k < fixedLinksForList[ m ].size(); ++k )
				{
					if( fixedLinksForList[ m ][ k ]->findLink( sm ) == 0 )
						anyMissingLink = true;
				}
			}
			for( size_t e = 0; e < internalEdges.size(); ++e )
			{
				Spin* sa = getSelectedSpin( internalEdges[ e ].first );
				Spin* sb = getSelectedSpin( internalEdges[ e ].second );
				if( sa != 0 && sb != 0 && sa->findLink( sb ) == 0 )
					anyMissingLink = true;
			}
			return anyMissingLink;
		};

		bool updating = false;
		auto refreshAll = [&]()
		{
			if( updating )
				return;
			updating = true;

			for( int m = 0; m < N; ++m )
			{
				lbs[ m ]->commit();
				std::vector<int> inSources;
				std::vector<int> outTargets;
				for( size_t e = 0; e < internalEdges.size(); ++e )
				{
					if( internalEdges[ e ].second == m )
						inSources.push_back( internalEdges[ e ].first );
					else if( internalEdges[ e ].first == m )
						outTargets.push_back( internalEdges[ e ].second );
				}

				const bool hasFixedIn = !fixedLinksForList[ m ].empty();
				const bool hasInternalIn = !inSources.empty();
				const bool hasOut = !outTargets.empty();

				bool anyStateChanged = false;
				if( hasAnyLinkRule && ( hasFixedIn || hasInternalIn || hasOut ) )
				{
					for( int r = 0; r < lbs[ m ]->count(); ++r )
					{
						Dlg::SpinItem* item = static_cast<Dlg::SpinItem*>( lbs[ m ]->child( r ) );
						Spin* s = item->getSpin();
						bool linked = false;

						if( s != 0 )
						{
							if( hasFixedIn || hasInternalIn )
							{
								bool allInAlreadyLinked = true;
								int activeInCount = 0;
								for( size_t k = 0; k < fixedLinksForList[ m ].size(); ++k )
								{
									++activeInCount;
									if( fixedLinksForList[ m ][ k ]->findLink( s ) == 0 )
										allInAlreadyLinked = false;
								}
								for( size_t k = 0; k < inSources.size(); ++k )
								{
									Spin* sa = getSelectedSpin( inSources[ k ] );
									if( sa != 0 )
									{
										++activeInCount;
										if( sa->findLink( s ) == 0 )
											allInAlreadyLinked = false;
									}else
									{
										allInAlreadyLinked = false;
									}
								}
								if( activeInCount > 0 && allInAlreadyLinked )
								{
									if( !hasOut )
									{
										linked = true;
									}else
									{
										// Also verify all outgoing targets have no free partner
										bool allOutExhausted = true;
										for( size_t t = 0; t < outTargets.size(); ++t )
										{
											Gui::ListView* targetLv = lbs[ outTargets[ t ] ];
											targetLv->commit();
											if( targetLv->count() == 0 )
											{
												allOutExhausted = false;
												break;
											}
											for( int tr = 0; tr < targetLv->count(); ++tr )
											{
												Spin* st = static_cast<Dlg::SpinItem*>( targetLv->child( tr ) )->getSpin();
												if( st != 0 && s->findLink( st ) == 0 )
												{
													allOutExhausted = false;
													break;
												}
											}
										}
										linked = allOutExhausted;
									}
								}
							}else if( hasOut )
							{
								// Pure source list (e.g. X in 2D/3D/4D NOESY): mark linked only if ALL target candidates are already linked to s
								bool allOutExhausted = true;
								for( size_t t = 0; t < outTargets.size(); ++t )
								{
									Gui::ListView* targetLv = lbs[ outTargets[ t ] ];
									targetLv->commit();
									if( targetLv->count() == 0 )
									{
										allOutExhausted = false;
										break;
									}
									for( int tr = 0; tr < targetLv->count(); ++tr )
									{
										Spin* st = static_cast<Dlg::SpinItem*>( targetLv->child( tr ) )->getSpin();
										if( st != 0 && s->findLink( st ) == 0 )
										{
											allOutExhausted = false;
											break;
										}
									}
								}
								linked = allOutExhausted;
							}
						}

						if( item->isLinked() != linked )
						{
							item->setLinked( linked );
							anyStateChanged = true;
						}
					}
				}

				if( anyStateChanged )
					lbs[ m ]->notifyDataChanged();
				Dlg::applyOnlyFreeFilter( lbs[ m ], onlyFree->isChecked() );
			}

			for( int m = 0; m < N; ++m )
				lbs[ m ]->resizeAllColumnsToContents();
			ok->setEnabled( isSelectionTupleExecutable() );
			updating = false;
		};

		auto tryAccept = [&]()
		{
			if( isSelectionTupleExecutable() )
				dlg.accept();
		};

		QObject::connect( ok, &QPushButton::clicked, &dlg, tryAccept );
		QObject::connect( onlyFree, &QCheckBox::toggled, &dlg, [&]( bool ) { refreshAll(); } );
		for( int m = 0; m < N; ++m )
		{
			QObject::connect( lbs[ m ], &Gui::ListView::doubleClicked, &dlg, [&]( Gui::ListViewItem* ) { tryAccept(); } );
			QObject::connect( lbs[ m ], &Gui::ListView::returnPressed, &dlg, [&]( Gui::ListViewItem* ) { tryAccept(); } );
			if( lbs[ m ]->model() )
				QObject::connect( lbs[ m ]->model(), &QAbstractItemModel::modelReset, &dlg, refreshAll );
			if( lbs[ m ]->selectionModel() )
				QObject::connect( lbs[ m ]->selectionModel(), &QItemSelectionModel::selectionChanged,
					&dlg, [&]( const QItemSelection&, const QItemSelection& ) { refreshAll(); } );
		}
		refreshAll();

		const int execRes = dlg.exec();
		updating = true;
		if( execRes == QDialog::Accepted && isSelectionTupleExecutable() )
		{
			Dlg::SpinTuple res( N );
			for( int m = 0; m < N; ++m )
				res[ m ] = getSelectedSpin( m );
			return res;
		}
		return Dlg::SpinTuple();
	}

	static bool isOrthoBondedPairLinked( Spectrum* spec, const SpinPoint& anchor,
		Dimension d1, Spin* sp1, Dimension d2, Spin* sp2 )
	{
		if( spec == 0 || sp1 == 0 || sp2 == 0 )
			return false;
		bool hasAnyNoesy = false;
		auto checkEdge = [&]( Dimension da, Spin* sa, Dimension db, Spin* sb ) -> bool
		{
			if( sa == 0 || sb == 0 || !spec->isNoesy( da, db ) )
				return true;
			hasAnyNoesy = true;
			return sa->findLink( sb ) != 0;
		};
		for( Dimension da = 0; da < spec->getDimCount(); ++da )
		{
			if( da == d1 || da == d2 || anchor[ da ] == 0 )
				continue;
			if( !checkEdge( da, anchor[ da ], d1, sp1 ) )
				return false;
			if( !checkEdge( da, anchor[ da ], d2, sp2 ) )
				return false;
		}
		if( !checkEdge( d1, sp1, d2, sp2 ) )
			return false;
		return hasAnyNoesy;
	}

	struct _BondedSpinPairItem : public Gui::ListViewItem
	{
		Root::ExRef<Spin> d_first;
		Root::ExRef<Spin> d_second;
		Spectrum* d_spec;
		float d_fit;
		bool d_linked;

		_BondedSpinPairItem( Gui::ListView* parent, const SpinMatcher::SpinPairHit& hit,
			Spectrum* spec, bool linked ):
			Gui::ListViewItem( parent ), d_first( hit.d_first ), d_second( hit.d_second ),
			d_spec( spec ), d_fit( hit.d_fit ), d_linked( linked ) {}

		bool isSelectable() const override { return !d_linked; }

		static QString formatSpinLabel( Spin* s )
		{
			char buf[ 64 ];
			buf[ 0 ] = 0;
			if( s == 0 )
				return QString();
			if( s->getLabel().isNull() )
				::snprintf( buf, sizeof( buf ), "? %d", s->getId() );
			else
				s->getLabel().format( buf, sizeof( buf ) );
			return QString::fromLatin1( buf );
		}

		static QString formatSpinKey( Spin* s )
		{
			char buf[ 64 ];
			buf[ 0 ] = 0;
			if( s == 0 )
				return QString();
			if( s->getLabel().isNull() )
				::snprintf( buf, sizeof( buf ), "_%08d", s->getId() );
			else
				s->getLabel().format( buf, sizeof( buf ) );
			return QString::fromLatin1( buf );
		}

		QString text( int col ) const override
		{
			char buf[ 64 ];
			buf[ 0 ] = 0;
			switch( col )
			{
			case 0:
				::snprintf( buf, sizeof( buf ), "%.2f", d_fit );
				return QString::fromLatin1( buf );
			case 1:
				if( d_first && d_first->getSystem() )
					d_first->getSystem()->formatLabel( buf, sizeof( buf ) );
				return QString::fromLatin1( buf );
			case 2:
				return formatSpinLabel( d_first );
			case 3:
				if( d_first )
					::snprintf( buf, sizeof( buf ), "%.3f", d_first->getShift( d_spec ) );
				return QString::fromLatin1( buf );
			case 4:
				return formatSpinLabel( d_second );
			case 5:
				if( d_second )
					::snprintf( buf, sizeof( buf ), "%.3f", d_second->getShift( d_spec ) );
				return QString::fromLatin1( buf );
			case 6:
				return d_linked ? QString::fromLatin1( "Already linked" ) : QString();
			}
			return QString();
		}

		QString key( int col, bool ) const override
		{
			char buf[ 64 ];
			buf[ 0 ] = 0;
			switch( col )
			{
			case 0:
				::snprintf( buf, sizeof( buf ), "%08.6f", d_fit );
				return QString::fromLatin1( buf );
			case 1:
				if( d_first && d_first->getSystem() )
				{
					if( d_first->getSystem()->getAssig() != 0 )
						::snprintf( buf, sizeof( buf ), "_%08d", d_first->getSystem()->getAssig()->getId() );
					else
						::snprintf( buf, sizeof( buf ), "%08d", d_first->getSystem()->getId() );
				}
				return QString::fromLatin1( buf );
			case 2:
				return formatSpinKey( d_first );
			case 3:
				if( d_first )
					::snprintf( buf, sizeof( buf ), "%08.3f", d_first->getShift( d_spec ) );
				return QString::fromLatin1( buf );
			case 4:
				return formatSpinKey( d_second );
			case 5:
				if( d_second )
					::snprintf( buf, sizeof( buf ), "%08.3f", d_second->getShift( d_spec ) );
				return QString::fromLatin1( buf );
			case 6:
				return d_linked ? QString::fromLatin1( "1" ) : QString::fromLatin1( "0" );
			}
			return QString();
		}

		QString tooltip( int ) const override
		{
			return d_linked ? QString::fromLatin1( "Spin link already exists" ) : QString();
		}

		QVariant pixmap( int col ) const override
		{
			if( d_linked && col == 6 )
				return Dlg::linkedDotPixmap();
			return QVariant();
		}

		QVariant background( int ) const override
		{
			if( d_linked )
				return Dlg::linkedRowBackground();
			return QVariant();
		}

		QVariant foreground( int ) const override
		{
			if( d_linked )
				return Dlg::linkedRowForeground();
			return QVariant();
		}
	};
}

Dlg::SpinTuple Dlg::selectSpinPair( QWidget* parent, const SpinRanking& lhs, 
							   const SpinRanking& rhs, const char* title,
							   Spectrum* spec, const SpinPoint& fixedAnchor,
							   Dimension d1, Dimension d2 )
{
	return runMultiSpinSelectDialog(
		parent,
		{ &lhs, &rhs },
		{ "X:", " Y:" },
		{ d1, d2 },
		title,
		spec,
		fixedAnchor );
}

Dlg::SpinTuple Dlg::selectSpinPair( QWidget* parent, const SpinMatcher::PairResult& pairs,
							   Spectrum* spec, Dimension d1, Dimension d2, const char* title,
							   const SpinPoint& anchor )
{
	QDialog dlg( parent );
	dlg.setModal( true );
	dlg.setWindowTitle( title );
	dlg.resize( 620, 360 );

	QVBoxLayout* top = new QVBoxLayout( &dlg );
	top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	const QString n1 = ( spec && d1 >= 0 && d1 < spec->getDimCount() ) ?
		QString::fromLatin1( spec->getDimName( d1 ) ) : QString::fromLatin1( "X" );
	const QString n2 = ( spec && d2 >= 0 && d2 < spec->getDimCount() ) ?
		QString::fromLatin1( spec->getDimName( d2 ) ) : QString::fromLatin1( "Y" );

	Gui::ListView* lb = new Gui::ListView( &dlg );
	lb->setAllColumnsShowFocus( true );
	lb->setShowSortIndicator( true );
	lb->setRootIsDecorated( false );
	lb->addColumn( "Fit" );
	lb->addColumn( "Sys." );
	lb->addColumn( QString( "Spin (%1)" ).arg( n1 ) );
	lb->addColumn( QString( "Shift (%1)" ).arg( n1 ) );
	lb->addColumn( QString( "Spin (%1)" ).arg( n2 ) );
	lb->addColumn( QString( "Shift (%1)" ).arg( n2 ) );
	lb->addColumn( "Status" );

	for( int i = 0; i < int( pairs.size() ); ++i )
	{
		const bool linked = isOrthoBondedPairLinked(
			spec, anchor, d1, pairs[ i ].d_first, d2, pairs[ i ].d_second );
		new _BondedSpinPairItem( lb, pairs[ i ], spec, linked );
	}
	lb->commit();
	lb->setSorting( 0, false );
	selectFirstFreeItem( lb );
	lb->resizeAllColumnsToContents();

	top->addWidget( lb );

	QCheckBox* onlyFree = new QCheckBox( "Only free", &dlg );
	buttons->addWidget( onlyFree );
	buttons->addStretch( 1 );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, &QPushButton::clicked, &dlg, &QDialog::reject );
	buttons->addWidget( cancel );

	top->addLayout( buttons );

	bool inSync = false;
	auto updateOk = [&]()
	{
		Gui::ListViewItem* sel = lb->selectedItem();
		ok->setEnabled( sel != 0 && sel->isSelectable() );
	};
	auto refreshFilter = [&]()
	{
		if( inSync )
			return;
		inSync = true;
		applyOnlyFreeFilter( lb, onlyFree->isChecked() );
		updateOk();
		inSync = false;
	};
	auto tryAccept = [&]()
	{
		Gui::ListViewItem* sel = lb->selectedItem();
		if( sel != 0 && sel->isSelectable() )
			dlg.accept();
	};

	QObject::connect( ok, &QPushButton::clicked, &dlg, tryAccept );
	QObject::connect( lb, &Gui::ListView::doubleClicked, &dlg, [&]( Gui::ListViewItem* ) { tryAccept(); } );
	QObject::connect( lb, &Gui::ListView::returnPressed, &dlg, [&]( Gui::ListViewItem* ) { tryAccept(); } );
	QObject::connect( onlyFree, &QCheckBox::toggled, &dlg, [&]( bool ) { refreshFilter(); } );
	if( lb->model() )
		QObject::connect( lb->model(), &QAbstractItemModel::modelReset, &dlg, refreshFilter );
	if( lb->selectionModel() )
		QObject::connect( lb->selectionModel(), &QItemSelectionModel::selectionChanged,
			&dlg, [&]( const QItemSelection&, const QItemSelection& ) { updateOk(); } );
	updateOk();

	const int execRes = dlg.exec();
	inSync = true;
	if( execRes == QDialog::Accepted && lb->selectedItem() && lb->selectedItem()->isSelectable() )
	{
		_BondedSpinPairItem* item = static_cast<_BondedSpinPairItem*>( lb->selectedItem() );
		SpinTuple res( 2 );
		res[ DimX ] = item->d_first;
		res[ DimY ] = item->d_second;
		return res;
	}
	return SpinTuple();
}

Dlg::SpinTuple Dlg::selectSpinTriple( QWidget* parent, const SpinRanking& l1, 
								 const SpinRanking& l2, const SpinRanking& l3,
								 const char* title, Spectrum* spec )
{
	return runMultiSpinSelectDialog(
		parent,
		{ &l1, &l2, &l3 },
		{ "X:", " Y:", " Z:" },
		{ DimX, DimY, DimZ },
		title,
		spec,
		SpinPoint() );
}

Dlg::SpinTuple Dlg::selectSpinQuadruple( QWidget* parent, const SpinRanking& l1,
								 const SpinRanking& l2, const SpinRanking& l3,
                                         const SpinRanking& l4, const char* title,
                                         Spectrum* spec )
{
	return runMultiSpinSelectDialog(
		parent,
		{ &l1, &l2, &l3, &l4 },
		{ "X:", " Y:", " Z:", " W:" },
		{ DimX, DimY, DimZ, DimW },
		title,
		spec,
		SpinPoint() );
}


bool Dlg::getSpectrumFormat( QWidget* parent, int& res, 
							Spec::Amplitude& pmax, Spec::Amplitude& nmax )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Saving CARA Spectrum" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	QGroupBox* box = new QGroupBox( "Select Format", &dlg );
	QVBoxLayout* boxLay = new QVBoxLayout( box );
	QButtonGroup* bg = new QButtonGroup( box );
	bg->setExclusive( true );
	top->addWidget( box );

	auto addOpt = [&]( const char* label, int id ) {
		QRadioButton* r = new QRadioButton( label, box );
		boxLay->addWidget( r );
		bg->addButton( r, id );
	};
	addOpt( "8 Bit Symmetric Compression", 0 );
	addOpt( "8 Bit Symmetric Compression, Clipped", 100 );
	addOpt( "8 Bit Adaptive Compression", 5 );
	addOpt( "8 Bit Adaptive Compression, Clipped", 105 );
	addOpt( "8 Bit Uncompressed, Clipped", 101 );
	addOpt( "16 Bit Uncompressed", 2 );
	addOpt( "16 Bit Uncompressed, Clipped", 102 );
	addOpt( "32 Bit Uncompressed", 3 );
	if( QAbstractButton* defBtn = bg->button( 2 ) ) defBtn->setChecked( true );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( buttons );

	while( dlg.exec() == QDialog::Accepted )
	{
		res = bg->checkedId();
		if( res >= 100 )
			return getBounds( parent, nmax, pmax, "Set Maximum Amplitudes" );
		return true;
	}
	return false;
}

int Dlg::getOption(QWidget * parent, const StringList& l, const char* title, int init )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	Root::Vector<QRadioButton*> b( l.size() );
	QGroupBox* box = new QGroupBox( "Select Option", &dlg );
	QVBoxLayout* boxLay = new QVBoxLayout( box );
	QButtonGroup* bg = new QButtonGroup( box );
	bg->setExclusive( true );
	top->addWidget( box );
	for( int i = 0; i < int(l.size()); i++ )
	{
		b[ i ] = new QRadioButton( l[ i ].data(), box );
		boxLay->addWidget( b[ i ] );
		bg->addButton( b[ i ], i );
	}
	if( init != -1 )
		if( QAbstractButton* defBtn = bg->button( init ) ) defBtn->setChecked( true );
	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		return bg->checkedId();
	}
	return -1;
}

bool Dlg::getStrings(QWidget * parent, StringList& l, const char* title )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	QListWidget* box = new QListWidget( &dlg );
	box->setSelectionMode( QAbstractItemView::ExtendedSelection );
	top->addWidget( box );
    for( int i = 0; i < int(l.size()); i++ )
	{
		box->addItem( l[ i ].data() );
	}
	box->sortItems();
	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		l.clear();
		for( int idx = 0; idx < box->count(); ++idx )
		{
			QListWidgetItem* it = box->item( idx );
			if( it && it->isSelected() )
				l.push_back( it->text().toLatin1() );
		}
		return true;
	}else
		return false;
}

SpinPoint Dlg::selectTuple(QWidget * parent, const SpinSpace::Result & tuples, 
						   Dimension dim, const char *title)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );
	// dlg.resize( 400, 400 );

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();

	Gui::ListView* lb = new Gui::ListView( &dlg );
	lb->setAllColumnsShowFocus( true );
	lb->setShowSortIndicator( true );
    lb->setRootIsDecorated(false);
    lb->addColumn( "Shift X" );
	lb->addColumn( "Spin X" );
	lb->addColumn( "Sys. X" );
	if( dim > 1 )
	{
		lb->addColumn( "Shift Y" );
		lb->addColumn( "Spin Y" );
		lb->addColumn( "Sys. Y" );
	}
	if( dim > 2  )
	{
		lb->addColumn( "Shift Z" );
		lb->addColumn( "Spin Z" );
		lb->addColumn( "Sys. Z" );
	}
    if( dim > 3  )
	{
		lb->addColumn( "Shift W" );
		lb->addColumn( "Spin W" );
		lb->addColumn( "Sys. W" );
	}
	SpinSpace::Result::const_iterator p;
	for( p = tuples.begin(); p != tuples.end(); ++p )
	{
		if( !(*p).isGhost() && !(*p).isHidden() )
			new _TupleItem( lb, (*p).d_point );
	}

    lb->resizeAllColumnsToContents();
	top->addWidget( lb );
	QObject::connect( lb, SIGNAL( doubleClicked ( Gui::ListViewItem * ) ), 
		&dlg, SLOT( accept() ) );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( buttons );
    dlg.resize( 800, 600 ); // RISK

	if( dlg.exec() == QDialog::Accepted && lb->selectedItem() )
	{
		_TupleItem* i = (_TupleItem*)lb->selectedItem();
		return i->d_t;
	}else
		return SpinPoint();
}

bool Dlg::getLinkParams(QWidget * parent, int count, LinkParams & params)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Import Spin Links" );

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Inter-Residuals Only:", &dlg ), 1, 0 ); 
	QCheckBox* _inter = new QCheckBox( "", &dlg );
	_inter->setChecked( params.d_onlyInter );
	contents->addWidget( _inter, 1, 1 );

	contents->addWidget( new QLabel( "Apply Shift Aliasses:", &dlg ), 2, 0 ); 
	QCheckBox* _shift = new QCheckBox( &dlg );
	_shift->setChecked( params.d_useShifts );
	contents->addWidget( _shift, 2, 1 );

	contents->addWidget( new QLabel( "Hide Other Links:", &dlg ), 3, 0 ); 
	QCheckBox* _hide = new QCheckBox( &dlg );
	_hide->setChecked( params.d_hideOthers );
	contents->addWidget( _hide, 3, 1 );

	contents->addWidget( new QLabel( "Restrict Links:", &dlg ), 4, 0 ); 
	QComboBox* _atom = new QComboBox( &dlg );
	_atom->addItem( "" );
	int cur = 0;
	for( int i = AtomType::H1; i < AtomType::MaxIsotope; i++ )
	{
		_atom->addItem( AtomType::s_labels[ i ] );
		if( params.d_atom == AtomType( (AtomType::Isotope) i ) )
			cur = i;
	}
	contents->addWidget( _atom, 4, 1 );
	_atom->setCurrentIndex( cur );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	QString str;
	str = QString::asprintf(  "Do you really want to import %d spin links? This cannot be undone!", count  );
	top->addWidget( new QLabel( str, &dlg ) );
	top->addLayout( contents );
	top->addLayout( buttons );

	if( dlg.exec() == QDialog::Accepted )
	{
		params.d_atom = AtomType::Isotope( _atom->currentIndex() );
		params.d_onlyInter = _inter->isChecked();
		params.d_useShifts = _shift->isChecked();
		params.d_hideOthers = _hide->isChecked();
		return true;
	}
	return false;
}

bool Dlg::getLinkParams2(QWidget * parent, LinkParams2 & params)
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( "Set Link Parameters" );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	contents->addWidget( new QLabel( "Visible:", &dlg ), 0, 0 ); 
	QCheckBox* visi = new QCheckBox( &dlg );
	visi->setChecked( params.d_visible );
	contents->addWidget( visi, 0, 1 );

	contents->addWidget( new QLabel( "Rating:", &dlg ), 1, 0 ); 
	QLineEdit* rating = new QLineEdit( &dlg );
	contents->addWidget( rating, 1, 1 );
	str = QString::asprintf(  "%.2f", params.d_rating  );
	rating->setText( str );

	contents->addWidget( new QLabel( "Code:", &dlg ), 2, 0 ); 
	QLineEdit* code = new QLineEdit( &dlg );
	contents->addWidget( code, 2, 1 );
	str.setNum( int( params.d_code ) );
	code->setText( str );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool _ok;
	int res;
	while( true )
	{
		if( dlg.exec() == QDialog::Accepted )
		{
			params.d_rating = rating->text().toFloat( &_ok );
			if( !_ok )
			{
				QMessageBox::critical( &dlg, "Get Link Parameters",
						"Invalid rating value!", "&Cancel" );
				continue;
			}
			res = code->text().toShort( &_ok );
			if( !_ok || res < 0 || res > 255 )
			{
				QMessageBox::critical( &dlg, "Get Link Parameters",
						"Invalid code value!", "&Cancel" );
				continue;
			}
			params.d_code = res;
			params.d_visible = visi->isChecked();
			return true;
		}else
			return false;
	}
}

bool Dlg::getAssig( QWidget* parent, Dimension dim, Assig& ass, float* p, const char* title )
{
	QDialog dlg( parent ); dlg.setModal( true );
	dlg.setWindowTitle( title );

	QString str;

	QVBoxLayout* top = new QVBoxLayout( &dlg  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	Root::Vector<QLineEdit*> e( dim );
	QLineEdit* f;
	Dimension d;
	for( d = 0; d < dim; d++ )
	{
		str = QString::asprintf(  "Dim. %s (%s):", getDimLetter( d, false ), getDimSymbol( d, true )  );
		contents->addWidget( new QLabel( str, &dlg ), d, 0 ); 
		str = QString::asprintf(  "%d", ass[ d ]  );
		e[ d ] = new QLineEdit( &dlg );
		contents->addWidget( e[ d ], d, 1 );
		e[ d ]->setText( str );
	}
	contents->addWidget( new QLabel( "Probability:", &dlg ), dim, 0 ); 
	f = new QLineEdit( &dlg );
	if( p == 0 )
	{
		f->setReadOnly( true );
		f->setText( "1.0" );
	}else
	{
		str = QString::asprintf(  "%0.2f", *p  );
		f->setText( str );
	}
	contents->addWidget( f, dim, 1 );

	QPushButton* ok = new QPushButton( "&OK", &dlg );
	QObject::connect( ok, SIGNAL( clicked() ), &dlg, SLOT( accept() ) );
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", &dlg );
	QObject::connect( cancel, SIGNAL( clicked() ), &dlg, SLOT( reject() ) );
	buttons->addWidget( cancel );

	top->addLayout( contents );
	top->addLayout( buttons );

	bool _ok;
	int err = 0;
	while( dlg.exec() == QDialog::Accepted )
	{
		err = 0;
		for( d = 0; d < dim; d++ )
		{
			ass[ d ] = e[ d ]->text().toInt( &_ok );
			if( !_ok )
				err++;
		}
		if( p )
		{
			*p = f->text().toFloat( &_ok );
			if( !_ok || *p < 0.0 || *p > 1.0 )
				err++;
		}
		if( err )
		{
			QMessageBox::critical( &dlg, title,
					"Invalid value!", "&Cancel" );
			continue;
		}
		return true;
	}
	return false;
}


ColorEdit::ColorEdit(QWidget* parent, IntensityView* iv):
	QDialog( parent )
{
	d_iv = iv;
	assert( d_iv );
	d_intens = d_iv->getIntens();
	d_thres = d_iv->getThres();

	setModal( true );
	setWindowTitle( "Intensity Color Adjustments" );

	QVBoxLayout* top = new QVBoxLayout( this  ); top->setContentsMargins( 10, 10, 10, 10 );
	QHBoxLayout* buttons = new QHBoxLayout();
	QGridLayout* contents = new QGridLayout();

	QPushButton* ok = new QPushButton( "&OK", this );
	QObject::connect( ok, SIGNAL( clicked() ), this, SLOT( accept() ) );	// responsevalues
	buttons->addWidget( ok );
	ok->setDefault( true );

	QPushButton* cancel = new QPushButton( "&Cancel", this );
	QObject::connect( cancel, SIGNAL( clicked() ), this, SLOT( reject() ) );	// ok_callback
	buttons->addWidget( cancel );

	contents->addWidget( new QLabel( "Intensity", this ), 0, 0 ); 
	contents->addWidget( new QLabel( "Threshold", this ), 1, 0 ); 
	QSlider* s = new QSlider( Qt::Horizontal, this ); s->setRange( 0, 47 ); s->setPageStep( 10 ); s->setValue( d_intens );
	s->setTracking( false );
	connect( s, SIGNAL( valueChanged ( int ) ), 
		this, SLOT( handleIntensity( int ) ) );
	contents->addWidget( s, 0, 1 );
	s = new QSlider( Qt::Horizontal, this ); s->setRange( 0, 47 ); s->setPageStep( 10 ); s->setValue( d_thres );
	s->setTracking( false );
	connect( s, SIGNAL( valueChanged ( int ) ), 
		this, SLOT( handleThreshold( int ) ) );
	contents->addWidget( s, 1, 1 );
	top->addLayout( contents );
	top->addLayout( buttons );
}
bool ColorEdit::run()
{
	if( exec() != QDialog::Accepted )
	{
		d_iv->setIntensThres( d_intens, d_thres );
		return false;
	}else
		return true;
}
void ColorEdit::handleIntensity( int v )
{
	d_iv->setIntensThres( v, d_iv->getThres() );
}
void ColorEdit::handleThreshold( int v )
{
	d_iv->setIntensThres( d_iv->getIntens(), v );
}

bool Dlg::adjustIntensity( QWidget* parent, IntensityView* iv )
{
	ColorEdit dlg( parent, iv );
	return dlg.run();
}

