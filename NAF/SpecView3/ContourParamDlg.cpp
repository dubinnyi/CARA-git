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

#include "ContourParamDlg.h"
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QComboBox>
#include <QDoubleValidator>
#include <QPushButton>
#include <QColorDialog>
#include <QVBoxLayout>
#include <QCheckBox>
#include <QLabel>
#include <QMessageBox>
#include <cmath>
using namespace Spec;

namespace
{
    double parseFlexDouble( const QString& raw, bool* okOut = 0 )
    {
        QString norm = raw.trimmed();
        norm.replace( QLatin1Char( ',' ), QLatin1Char( '.' ) );
        bool ok = false;
        const double v = norm.toDouble( &ok );
        if( okOut )
            *okOut = ok;
        return v;
    }
}

ContourParamDlg::ContourParamDlg(QWidget *parent) :
    QDialog(parent)
{
    setWindowTitle( tr("Set Contour Parameters - CARA") );

    QVBoxLayout* vbox = new QVBoxLayout( this );
    QFormLayout* form = new QFormLayout();
    vbox->addLayout( form );

    factor = new QLineEdit( this );
    factor->setObjectName( "FactorLineEdit" );
    form->addRow( tr("Factor:"), factor );

    QWidget* threshRow = new QWidget( this );
    QHBoxLayout* threshBox = new QHBoxLayout( threshRow );
    threshBox->setContentsMargins( 0, 0, 0, 0 );
    threshBox->setSpacing( 8 );
    threshold = new QLineEdit( threshRow );
    threshold->setObjectName( "ThresholdLineEdit" );
    inSigmas = new QCheckBox( tr("in sigmas"), threshRow );
    inSigmas->setObjectName( "ThresholdInSigmasCheck" );
    threshBox->addWidget( threshold, 1 );
    threshBox->addWidget( inSigmas );
    form->addRow( tr("Threshold:"), threshRow );

    baseNoise = new QLabel( this );
    baseNoise->setObjectName( "EstimatedBaseNoiseLabel" );
    form->addRow( tr("Estimated Base Noise:"), baseNoise );

    isAuto = new QCheckBox( this );
    isAuto->setObjectName( "AutoLevelCheck" );
    form->addRow( tr("Auto Level:"), isAuto );

    option = new QComboBox( this );
    option->addItems( QStringList() << tr("Positive") << tr("Negative") << tr("Both") );
    form->addRow( tr("Option:"), option );

    gain = new QLineEdit( this );
    gain->setObjectName( "GainLineEdit" );
    form->addRow( tr("Gain:"), gain );

    width = new QLineEdit( this );
    width->setObjectName( "WidthLineEdit" );
    form->addRow( tr("Pen Width:"), width );

    pos = new QPushButton( tr("..."), this );
    connect( pos, SIGNAL(clicked()), this, SLOT(onPos()) );
    form->addRow( tr("Positive Color:"), pos );

    neg = new QPushButton( tr("..."), this );
    connect( neg, SIGNAL(clicked()), this, SLOT(onNeg()) );
    form->addRow( tr("Negative Color:"), neg );

    vbox->addStretch();

    QDialogButtonBox* bb = new QDialogButtonBox(QDialogButtonBox::Ok
        | QDialogButtonBox::Cancel, Qt::Horizontal, this );
    vbox->addWidget( bb );
    connect(bb, SIGNAL(accepted()), this, SLOT(accept()));
    connect(bb, SIGNAL(rejected()), this, SLOT(reject()));
}

bool ContourParamDlg::setParams(QWidget *parent, ContourView3::Params &params)
{
    ContourParamDlg dlg(parent);

    const ContourView3::Params old = params;
    const double sigma = ( params.d_baseSigma > 0.0f ) ? double( params.d_baseSigma ) : 0.0;
    const double defaultBaseIntensity = ( params.d_baseThreshold > 0.0f )
                                            ? double( params.d_baseThreshold )
                                            : ( sigma > 0.0 ? 5.1 * sigma : 0.0 );

    // Checked by default, and always checked when contour threshold is at default/auto or <= 0 on spectrum read
    const bool isDefaultOrZero = params.d_auto || ( params.d_threshold <= 0.0f );
    const bool initInSigmas = ( sigma > 0.0 ) && ( isDefaultOrZero ? true : params.d_inSigmas );
    double currentIntensity = ( params.d_threshold > 0.0f )
                                  ? double( params.d_threshold )
                                  : defaultBaseIntensity;

    bool programmaticUpdate = true;
    bool userEditedThreshold = false;

    auto formatThresholdField = [&]( bool useSigmas, double intensityVal ) {
        programmaticUpdate = true;
        if( useSigmas && sigma > 0.0 )
            dlg.threshold->setText( QString::number( intensityVal / sigma, 'g', 4 ) );
        else
            dlg.threshold->setText( QString::number( intensityVal, 'g', 6 ) );
        programmaticUpdate = false;
    };

    dlg.factor->setText( QString::number( params.d_factor ) );
    dlg.inSigmas->setEnabled( sigma > 0.0 );
    dlg.inSigmas->setChecked( initInSigmas );
    formatThresholdField( initInSigmas, currentIntensity );

    if( params.d_baseThreshold > 0.0f && sigma > 0.0 )
    {
        dlg.baseNoise->setText( tr("%1  (sigma = %2, %3 sigmas)")
            .arg( params.d_baseThreshold, 0, 'g', 5 )
            .arg( params.d_baseSigma, 0, 'g', 4 )
            .arg( double( params.d_baseThreshold ) / sigma, 0, 'g', 3 ) );
    }
    else if( params.d_baseThreshold > 0.0f )
    {
        dlg.baseNoise->setText( tr("%1  (sigma = %2)")
            .arg( params.d_baseThreshold, 0, 'g', 5 )
            .arg( params.d_baseSigma, 0, 'g', 4 ) );
    }
    else
    {
        dlg.baseNoise->setText( tr("n/a") );
    }

    dlg.option->setCurrentIndex( params.d_option );
    dlg.gain->setText( QString::number( params.d_gain ) );
    dlg.width->setText( QString::number( params.d_width ) );
    { QPalette p = dlg.pos->palette(); p.setColor( QPalette::Button, params.d_pos ); dlg.pos->setPalette( p ); dlg.pos->setAutoFillBackground( true ); }
    { QPalette p = dlg.neg->palette(); p.setColor( QPalette::Button, params.d_neg ); dlg.neg->setPalette( p ); dlg.neg->setAutoFillBackground( true ); }
    dlg.isAuto->setChecked( params.d_auto );
    programmaticUpdate = false;

    QObject::connect( dlg.threshold, &QLineEdit::textChanged, &dlg, [&]( const QString& txt ) {
        if( programmaticUpdate )
            return;
        bool ok = false;
        const double v = parseFlexDouble( txt, &ok );
        if( ok && v >= 0.0 )
        {
            currentIntensity = ( dlg.inSigmas->isChecked() && sigma > 0.0 ) ? ( v * sigma ) : v;
            userEditedThreshold = true;
            if( dlg.isAuto->isChecked() )
            {
                programmaticUpdate = true;
                dlg.isAuto->setChecked( false );
                programmaticUpdate = false;
            }
        }
    } );

    QObject::connect( dlg.inSigmas, &QCheckBox::toggled, &dlg, [&]( bool checked ) {
        if( programmaticUpdate )
            return;
        bool ok = false;
        const double prevVal = parseFlexDouble( dlg.threshold->text(), &ok );
        if( ok && prevVal >= 0.0 )
        {
            // Convert from previous unit (!checked) before re-formatting into new unit (checked)
            currentIntensity = ( !checked && sigma > 0.0 ) ? ( prevVal * sigma ) : prevVal;
        }
        formatThresholdField( checked, currentIntensity );
    } );

    QObject::connect( dlg.isAuto, &QCheckBox::toggled, &dlg, [&]( bool autoOn ) {
        if( programmaticUpdate )
            return;
        if( autoOn && defaultBaseIntensity > 0.0 )
        {
            userEditedThreshold = false;
            bool gOk = false;
            double g = parseFlexDouble( dlg.gain->text(), &gOk );
            if( !gOk || g <= 0.0 )
                g = 1.0;
            currentIntensity = defaultBaseIntensity * g;
            formatThresholdField( dlg.inSigmas->isChecked(), currentIntensity );
        }
    } );

    while( dlg.exec() == QDialog::Accepted )
    {
        bool fOk = false, tOk = false, gOk = false, wOk = false;
        const double fVal = parseFlexDouble( dlg.factor->text(), &fOk );
        const double tVal = parseFlexDouble( dlg.threshold->text(), &tOk );
        const double gVal = parseFlexDouble( dlg.gain->text(), &gOk );
        const double wVal = parseFlexDouble( dlg.width->text(), &wOk );

        if( !fOk || fVal <= 1.0 || fVal > 10.0 )
        {
            QMessageBox::warning( &dlg, tr("Set Contour Parameters"), tr("Factor must be > 1.0 and <= 10.0.") );
            continue;
        }
        if( !tOk || tVal < 0.0 )
        {
            QMessageBox::warning( &dlg, tr("Set Contour Parameters"), tr("Threshold must be >= 0.0.") );
            continue;
        }

        currentIntensity = ( dlg.inSigmas->isChecked() && sigma > 0.0 ) ? ( tVal * sigma ) : tVal;

        ContourView3::Params cand = params;
        cand.d_factor = Root::Float( fVal );
        cand.d_threshold = Amplitude( currentIntensity );
        cand.d_inSigmas = dlg.inSigmas->isChecked();
        cand.d_option = ContourView3::Option( dlg.option->currentIndex() );
        cand.d_gain = gOk ? Root::Float( gVal ) : params.d_gain;
        cand.d_width = wOk ? Points( wVal ) : params.d_width;
        cand.d_pos = dlg.pos->palette().color( QPalette::Button );
        cand.d_neg = dlg.neg->palette().color( QPalette::Button );
        cand.d_auto = dlg.isAuto->isChecked();
        if( userEditedThreshold )
            cand.d_auto = false;
        else if( std::fabs( cand.d_gain - old.d_gain ) > 1.0e-5f )
            cand.d_auto = true;

        const Amplitude effThreshold = cand.d_auto
            ? ( params.d_baseThreshold * ( cand.d_gain > 0.0f ? cand.d_gain : 1.0f ) )
            : cand.d_threshold;
        if( params.d_baseThreshold > 0.0f && effThreshold > 0.0f &&
            effThreshold < params.d_baseThreshold * 0.98f )
        {
            const QString chosenDesc = ( sigma > 0.0 )
                ? tr("%1 (%2 sigmas)").arg( effThreshold, 0, 'g', 5 ).arg( double( effThreshold ) / sigma, 0, 'g', 3 )
                : QString::number( effThreshold, 'g', 5 );
            const QMessageBox::StandardButton ans = QMessageBox::warning(
                &dlg,
                tr("Contour Level Below Noise Floor"),
                tr("The selected contour threshold %1 is below the estimated baseline noise level (%2, sigma = %3).\n\n"
                   "Rendering contours inside the thermal noise floor may flood the spectrum view with thermal noise and slow down drawing.\n\n"
                   "Apply this threshold anyway?")
                    .arg( chosenDesc )
                    .arg( params.d_baseThreshold, 0, 'g', 5 )
                    .arg( params.d_baseSigma, 0, 'g', 4 ),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No );
            if( ans != QMessageBox::Yes )
                continue;
        }
        params = cand;
        return true;
    }
    return false;
}

void ContourParamDlg::onPos()
{
    QColor c = QColorDialog::getColor( pos->palette().color( QPalette::Button ), this );
    if( c.isValid() )
        { QPalette p = pos->palette(); p.setColor( QPalette::Button, c  ); pos->setPalette( p ); pos->setAutoFillBackground( true ); };
}

void ContourParamDlg::onNeg()
{
    QColor c = QColorDialog::getColor( neg->palette().color( QPalette::Button ), this );
    if( c.isValid() )
        { QPalette p = neg->palette(); p.setColor( QPalette::Button, c  ); neg->setPalette( p ); neg->setAutoFillBackground( true ); };
}

ContourColorDlg::ContourColorDlg(QWidget *parent) :
    QDialog(parent)
{
    setWindowTitle( tr("Set Contour Colors - CARA") );

    QVBoxLayout* vbox = new QVBoxLayout( this );
    QFormLayout* form = new QFormLayout();
    vbox->addLayout( form );

    pos = new QPushButton( tr("..."), this );
    connect( pos, SIGNAL(clicked()), this, SLOT(onPos()) );
    form->addRow( tr("Positive Color:"), pos );

    neg = new QPushButton( tr("..."), this );
    connect( neg, SIGNAL(clicked()), this, SLOT(onNeg()) );
    form->addRow( tr("Negative Color:"), neg );

    vbox->addStretch();

    QDialogButtonBox* bb = new QDialogButtonBox(QDialogButtonBox::Ok
        | QDialogButtonBox::Cancel, Qt::Horizontal, this );
    vbox->addWidget( bb );
    connect(bb, SIGNAL(accepted()), this, SLOT(accept()));
    connect(bb, SIGNAL(rejected()), this, SLOT(reject()));
}

bool ContourColorDlg::setColors(QWidget *parent, QColor &pos, QColor &neg)
{
    ContourColorDlg dlg(parent);

    { QPalette p = dlg.pos->palette(); p.setColor( QPalette::Button, pos  ); dlg.pos->setPalette( p ); dlg.pos->setAutoFillBackground( true ); };
    { QPalette p = dlg.neg->palette(); p.setColor( QPalette::Button, neg  ); dlg.neg->setPalette( p ); dlg.neg->setAutoFillBackground( true ); };
    while( dlg.exec() == QDialog::Accepted )
    {
        pos = dlg.pos->palette().color( QPalette::Button );
        neg = dlg.neg->palette().color( QPalette::Button );
        return true;
    }
    return false;
}

void ContourColorDlg::onPos()
{
    QColor c = QColorDialog::getColor( pos->palette().color( QPalette::Button ), this );
    if( c.isValid() )
        { QPalette p = pos->palette(); p.setColor( QPalette::Button, c  ); pos->setPalette( p ); pos->setAutoFillBackground( true ); };
}

void ContourColorDlg::onNeg()
{
    QColor c = QColorDialog::getColor( neg->palette().color( QPalette::Button ), this );
    if( c.isValid() )
        { QPalette p = neg->palette(); p.setColor( QPalette::Button, c  ); neg->setPalette( p ); neg->setAutoFillBackground( true ); };
}
