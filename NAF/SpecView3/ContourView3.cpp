#include <cmath>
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

#include "ContourView3.h"
#include <algorithm>
#include <functional>
#include <QProgressDialog>
#include <QPainter>
#include <QPainterPath>
#include <QHash>
#include <vector>
#include <time.h>
using namespace Root;
using namespace Spec;

int ContourView3::s_timeout = 4;

ContourView3::ContourView3(ViewAreaMdl3* area, SpecBufferMdl3* mdl, bool ac, QColor pos, QColor neg):SpecView3(area),
    d_model( mdl )
{
    Q_ASSERT( mdl && mdl->getDimCount() == 2 );

	d_upperNoiseBound = 0;
	d_lowerNoiseBound = 0;
    d_params.d_pos = pos;
    d_params.d_neg = neg;
    d_params.d_auto = ac;

	d_model->addObserver( this );
}

ContourView3::~ContourView3()
{
    d_model->removeObserver( this );
}

Root::Int64 ContourView3::referencePlaneSamples() const
{
    if( d_model && d_model->getSpectrum() && d_model->getSpectrum()->getDimCount() >= 2 )
    {
        const Root::Int64 nx = d_model->getSpectrum()->getScale( DimX ).getSampleCount();
        const Root::Int64 ny = d_model->getSpectrum()->getScale( DimY ).getSampleCount();
        if( nx > 0 && ny > 0 )
            return nx * ny;
    }
    return d_model ? d_model->getBuffer().getCellCount() : 16384;
}

void ContourView3::setAutoContour(bool on)
{
    if( d_params.d_auto == on )
        return;
    d_params.d_auto = on;
    recalcLevels();
    getArea()->damageAll();
}

void ContourView3::recalcLevels()
{
    invalidateCache();
    if( d_params.d_auto )
        createLevelsAuto();
    else if( d_model->getSpectrum() )
        createLevelsMinMax( d_model->getSpectrum()->getThreshold(), 1e9 );
    else
        createLevelsMinMax( d_params.d_threshold, 1e9 );
}

void ContourView3::handle( Root::Message & msg )
{
    BEGIN_HANDLER();
    MESSAGE( SpecBufferMdl3::UpdBuffer, a, msg )
    {
        Q_UNUSED(a)
        invalidateCache();
        if( isVisible() )
        {
            if( d_params.d_auto )
                recalcLevels();
            else
            {
                d_noiseGrid = SpecNoiseManager::evaluatePlaneNoise(
                    d_model->getSpectrum(), d_model->getBuffer(), referencePlaneSamples(), 1.0f );
                d_params.d_baseThreshold = d_noiseGrid.baseThreshold;
                d_params.d_baseSigma = d_noiseGrid.baseSigma;
            }
            getArea()->damageAll();
        }
        msg.consume();
    }
    MESSAGE( SpecBufferMdl3::UpdZoom, a, msg )
    {
        Q_UNUSED(a)
        invalidateCache();
        msg.consume();
    }
    END_HANDLER();
}

void ContourView3::createLevelsMinMax( Amplitude peakMin, Amplitude peakMax )
{
    invalidateCache();
    if( !d_inAutoBuild )
    {
        d_params.d_auto = false;
        d_noiseGrid = SpecNoiseManager::evaluatePlaneNoise(
            d_model->getSpectrum(), d_model->getBuffer(), referencePlaneSamples(), 1.0f );
        d_params.d_baseThreshold = d_noiseGrid.baseThreshold;
        d_params.d_baseSigma = d_noiseGrid.baseSigma;
    }

    d_levels.clear();
    if( peakMin <= 0.0f )
    {
        if( d_noiseGrid.baseThreshold > 0.0f )
            peakMin = d_noiseGrid.baseThreshold * ( d_params.d_gain > 0.0f ? d_params.d_gain : 1.0f );
        else
        {
            Amplitude neg = 0.0f, pos = 0.0f;
            d_model->getBuffer().calcMean( neg, pos );
            const float g = ( d_params.d_gain > 0.0f ) ? d_params.d_gain : 1.0f;
            peakMin = ( pos >= ::fabs( neg ) ) ? ( pos * g ) : ( ::fabs( neg ) * g );
        }
        if( peakMin <= 0.0f )
            return;
    }

    if( peakMax <= peakMin )
        peakMax = peakMin * 1.01f;

    const int kMaxLevelsPerSide = 64;
    Amplitude last = 0;

    if( d_params.d_option == Positive || d_params.d_option == Both )
    {
        d_upperNoiseBound = last = peakMin;
        int cnt = 0;
        do{
            d_levels.push_back( last );
            last *= d_params.d_factor;
            ++cnt;
        }while( d_params.d_factor > 1.001f && last < peakMax && cnt < kMaxLevelsPerSide );
    }else
        d_upperNoiseBound = peakMax;

    if( d_params.d_option == Negative || d_params.d_option == Both )
    {
        d_lowerNoiseBound = last = -peakMin;
        int cnt = 0;
        do{
            d_levels.push_back( last );
            last *= d_params.d_factor;
            ++cnt;
        }while( d_params.d_factor > 1.001f && last > -peakMax && cnt < kMaxLevelsPerSide );
    }else
        d_lowerNoiseBound = -peakMax;
}

void ContourView3::paint( QPainter& painter )
{
    if( !isVisible() )
        return;

    ViewAreaMdl3* area = getArea();
    const Buffer& buffer = d_model->getBuffer();
    if( buffer.getDimCount() != 2 || buffer.getCellCount() <= 0 )
        return;

    const QRect allocRect = area->getAlloc().toRect();
    if( allocRect.width() <= 0 || allocRect.height() <= 0 )
        return;

    const PpmRange& rx = buffer.getScale( DimX ).getRange();
    const PpmRange& ry = buffer.getScale( DimY ).getRange();
    const PpmRange& arx = area->getRange( DimX );
    const PpmRange& ary = area->getRange( DimY );

    if( d_cacheDirty || d_cachePix.isNull() ||
        d_cacheAlloc != allocRect ||
        d_cacheAreaRx != arx || d_cacheAreaRy != ary ||
        d_cacheBufRx != rx || d_cacheBufRy != ry ||
        d_cacheCellCount != buffer.getCellCount() )
    {
        d_cachePix = QPixmap( allocRect.size() );
        d_cachePix.fill( Qt::transparent );
        {
            QPainter cachePainter( &d_cachePix );
            const Points l = area->toPoints( rx.first, DimX ) - allocRect.left();
            const Points t = area->toPoints( ry.first, DimY ) - allocRect.top();
            const Points ppsX = d_model->getPointsPerSample( DimX );
            const Points ppsY = d_model->getPointsPerSample( DimY );

            Cube range( 2 );
            range[ DimX ].first = int( ( 0.0 - l ) / ppsX );
            range[ DimY ].first = int( ( 0.0 - t ) / ppsY );
            range[ DimX ].second = int( ( allocRect.width() - l ) / ppsX ) + 1;
            range[ DimY ].second = int( ( allocRect.height() - t ) / ppsY ) + 1;
            range.clip( buffer.getExtension() );

            drawContour( cachePainter, l, t, range, ppsX, ppsY );
        }
        d_cacheAlloc = allocRect;
        d_cacheAreaRx = arx;
        d_cacheAreaRy = ary;
        d_cacheBufRx = rx;
        d_cacheBufRy = ry;
        d_cacheCellCount = buffer.getCellCount();
        d_cacheDirty = false;
    }

    QVector<QRect> damages( painter.clipRegion().begin(), painter.clipRegion().end() );
    if( damages.isEmpty() )
    {
        painter.drawPixmap( allocRect.topLeft(), d_cachePix );
    }else
    {
        for( int i = 0; i < damages.size(); ++i )
        {
            const QRect dmg = damages[ i ].intersected( allocRect );
            if( !dmg.isEmpty() )
                painter.drawPixmap( dmg.topLeft(), d_cachePix, dmg.translated( -allocRect.topLeft() ) );
        }
    }
}

template< typename Compare>
static inline Amplitude _find( const Root::Vector<Amplitude>& l, Compare c )
{
    Amplitude res = l[0];
    foreach( Amplitude a, l )
        if( c( a, res ) )
            res = a;
    return res;
}

void ContourView3::createLevelsAuto()
{
    d_noiseGrid = SpecNoiseManager::evaluatePlaneNoise(
        d_model->getSpectrum(), d_model->getBuffer(), referencePlaneSamples(),
        ( d_params.d_gain > 0.0f ) ? d_params.d_gain : 1.0f );
    if( d_params.d_gain > 0.0f && d_noiseGrid.baseSigma > 0.0f )
        d_params.d_baseThreshold = d_noiseGrid.baseThreshold / d_params.d_gain;
    else
        d_params.d_baseThreshold = d_noiseGrid.baseThreshold;
    d_params.d_baseSigma = d_noiseGrid.baseSigma;

    Amplitude nmean = 0.0f, pmean = 0.0f, nmax = 0.0f, pmax = 0.0f;
    d_model->getBuffer().calcMeanMinMax( nmean, pmean, nmax, pmax );
    const Amplitude peakMax = ( pmax >= ::fabs( nmax ) ) ? pmax : ::fabs( nmax );
    Amplitude peakMin = d_noiseGrid.baseThreshold;
    if( peakMin <= 0.0f )
    {
        const Amplitude fallbackMean = ( pmax >= ::fabs( nmax ) ) ? pmean : ::fabs( nmean );
        peakMin = fallbackMean * ( d_params.d_gain > 0.0f ? d_params.d_gain : 1.0f );
    }

    d_inAutoBuild = true;
    createLevelsMinMax( peakMin, peakMax );
    d_inAutoBuild = false;
    d_params.d_auto = true;
}

Amplitude ContourView3::getMinPeak() const
{
	return Root::Math::min( ::fabs( d_upperNoiseBound ), ::fabs( d_lowerNoiseBound ) );
}

void ContourView3::setPosColor(QColor clr)
{
    d_params.d_pos = clr;
    invalidateCache();
    getArea()->damageAll();
}

void ContourView3::setNegColor(QColor clr)
{
    d_params.d_neg = clr;
    invalidateCache();
    getArea()->damageAll();
}

void ContourView3::setColors(QColor pos, QColor neg)
{
    d_params.d_pos = pos;
    d_params.d_neg = neg;
    invalidateCache();
    getArea()->damageAll();
}

void ContourView3::setWidth(Points c)
{
    d_params.d_width = c;
    invalidateCache();
    getArea()->damageAll();
}

void ContourView3::setVisible(bool on)
{
    if( isVisible() == on )
        return;
    SpecView3::setVisible( on );
    invalidateCache();
    if( on )
        recalcLevels();
}

void ContourView3::setOption(Option o)
{
    d_params.d_option = o;
    recalcLevels();
    getArea()->damageAll();
}

void ContourView3::setParams(const ContourView3::Params & params)
{
    d_params = params;
    if( d_model->getSpectrum() && !d_params.d_auto && d_params.d_threshold > 0.0f )
        d_model->getSpectrum()->setThreshold( d_params.d_threshold );
    recalcLevels();
    getArea()->damageAll();
}

const ContourView3::Params &ContourView3::getParams()
{
    if( d_params.d_auto )
        d_params.d_threshold = getMinPeak();
    else if( d_model->getSpectrum() && d_model->getSpectrum()->getThreshold() > 0.0f )
        d_params.d_threshold = d_model->getSpectrum()->getThreshold();

    if( d_params.d_baseThreshold <= 0.0f && d_model )
    {
        Amplitude sig = 0.0f;
        d_params.d_baseThreshold = SpecNoiseManager::estimateAutoBaseThreshold(
            d_model->getSpectrum(), referencePlaneSamples(), &sig );
        d_params.d_baseSigma = sig;
    }
    return d_params;
}

void ContourView3::setFactor(Float f)
{
    Q_ASSERT( f >= 1.0 );
    d_params.d_factor = f;
    recalcLevels();
    getArea()->damageAll();
}

void ContourView3::setGain(Float f, bool setAuto )
{
    Q_ASSERT( f >= 0.0 );
    d_params.d_gain = f;
    if( setAuto )
        d_params.d_auto = true;
    recalcLevels();
    getArea()->damageAll();
}

void ContourView3::setThreshold(Amplitude a, bool unsetAuto)
{
    d_params.d_threshold = a;
    if( d_model->getSpectrum() )
        d_model->getSpectrum()->setThreshold( a );
    if( unsetAuto )
        d_params.d_auto = false;
    recalcLevels();
    getArea()->damageAll();
}

// See Marching Squares: https://en.wikipedia.org/wiki/Marching_squares

/* drawContour adopted code from vtkMarchingSquares.cxx under the following license:

Copyright (c) 1993-2002 Ken Martin, Will Schroeder, Bill Lorensen
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

 * Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

 * Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

 * Neither name of Ken Martin, Will Schroeder, or Bill Lorensen nor the names
   of any contributors may be used to endorse or promote products derived
   from this software without specific prior written permission.

 * Modified source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS ``AS IS''
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

=========================================================================*/
typedef int _EdgeList;
struct _LineCases
{
    _EdgeList edgeList[5];
};
static const _LineCases g_lineCases[] =
{
    { { -1, -1, -1, -1, -1 } },
    { { 0, 3, -1, -1, -1 } },
    { { 1, 0, -1, -1, -1 } },
    { { 1, 3, -1, -1, -1 } },
    { { 2, 1, -1, -1, -1 } },
    { { 0, 3, 2, 1, -1 } },
    { { 2, 0, -1, -1, -1 } },
    { { 2, 3, -1, -1, -1 } },
    { { 3, 2, -1, -1, -1 } },
    { { 0, 2, -1, -1, -1 } },
    { { 1, 0, 3, 2, -1 } },
    { { 1, 2, -1, -1, -1 } },
    { { 3, 1, -1, -1, -1 } },
    { { 0, 1, -1, -1, -1 } },
    { { 3, 0, -1, -1, -1 } },
    { { -1, -1, -1, -1, -1 } }
};


namespace
{
    inline quint64 makeContourEdgeKey3( int cellX, int cellY, int localEdge )
    {
        int gx = cellX;
        int gy = cellY;
        quint64 isVert = 0;
        switch( localEdge )
        {
        case 0: break;                      // top horizontal: (cellX, cellY)
        case 1: isVert = 1; gx += 1; break; // right vertical: (cellX+1, cellY)
        case 2: gy += 1; break;             // bottom horizontal: (cellX, cellY+1)
        case 3: isVert = 1; break;          // left vertical: (cellX, cellY)
        }
        return ( isVert << 62 ) | ( quint64( quint32( gy ) ) << 31 ) | quint64( quint32( gx ) );
    }

    struct ContourNode3
    {
        QPointF pt;
        int n0;
        int n1;
        bool visited;
        ContourNode3( const QPointF& p ) : pt( p ), n0( -1 ), n1( -1 ), visited( false ) {}
    };

    struct ContourGraph3
    {
        QHash<quint64, int> edgeToNode;
        std::vector<ContourNode3> nodes;

        int getOrCreateNode( quint64 edgeKey, const QPointF& pt )
        {
            QHash<quint64, int>::const_iterator it = edgeToNode.constFind( edgeKey );
            if( it != edgeToNode.constEnd() )
                return it.value();
            const int id = int( nodes.size() );
            nodes.push_back( ContourNode3( pt ) );
            edgeToNode.insert( edgeKey, id );
            return id;
        }

        void addSegment( quint64 k0, const QPointF& p0, quint64 k1, const QPointF& p1 )
        {
            if( k0 == k1 )
                return;
            const int u = getOrCreateNode( k0, p0 );
            const int v = getOrCreateNode( k1, p1 );
            if( u == v )
                return;
            if( nodes[u].n0 == -1 )
                nodes[u].n0 = v;
            else if( nodes[u].n1 == -1 )
                nodes[u].n1 = v;

            if( nodes[v].n0 == -1 )
                nodes[v].n0 = u;
            else if( nodes[v].n1 == -1 )
                nodes[v].n1 = u;
        }

        static inline bool samePoint( const QPointF& a, const QPointF& b )
        {
            return qAbs( a.x() - b.x() ) <= 1e-6 && qAbs( a.y() - b.y() ) <= 1e-6;
        }

        static inline bool isCollinearBetween( const QPointF& a, const QPointF& b, const QPointF& c )
        {
            const qreal ux = c.x() - a.x();
            const qreal uy = c.y() - a.y();
            const qreal vx = b.x() - a.x();
            const qreal vy = b.y() - a.y();
            const qreal len2 = ux * ux + uy * uy;
            if( len2 <= 1e-12 )
                return true;
            const qreal dot = vx * ux + vy * uy;
            if( dot < 0.0 || dot > len2 )
                return false;
            const qreal cross = vx * uy - vy * ux;
            return ( cross * cross ) <= ( 1e-6 * len2 );
        }

        static inline void pushPoint( std::vector<QPointF>& poly, const QPointF& pt )
        {
            if( !poly.empty() && samePoint( poly.back(), pt ) )
                return;
            if( poly.size() >= 2 && isCollinearBetween( poly[poly.size() - 2], poly.back(), pt ) )
                poly.back() = pt;
            else
                poly.push_back( pt );
        }

        void appendToPath( QPainterPath& path )
        {
            const int count = int( nodes.size() );
            if( count == 0 )
                return;

            std::vector<QPointF> poly;
            poly.reserve( 64 );

            // Pass 1: open polylines starting at degree-1 endpoints
            for( int start = 0; start < count; ++start )
            {
                if( nodes[start].visited )
                    continue;
                if( nodes[start].n0 == -1 || nodes[start].n1 != -1 )
                    continue;

                poly.clear();
                int prev = -1;
                int cur = start;
                while( cur != -1 && !nodes[cur].visited )
                {
                    nodes[cur].visited = true;
                    pushPoint( poly, nodes[cur].pt );
                    const int next = ( nodes[cur].n0 == prev ) ? nodes[cur].n1 : nodes[cur].n0;
                    prev = cur;
                    cur = next;
                }
                if( poly.size() >= 2 )
                {
                    path.moveTo( poly[0] );
                    for( size_t k = 1; k < poly.size(); ++k )
                        path.lineTo( poly[k] );
                }
            }

            // Pass 2: closed contour rings
            for( int start = 0; start < count; ++start )
            {
                if( nodes[start].visited || nodes[start].n0 == -1 )
                    continue;

                poly.clear();
                int prev = -1;
                int cur = start;
                while( cur != -1 && !nodes[cur].visited )
                {
                    nodes[cur].visited = true;
                    pushPoint( poly, nodes[cur].pt );
                    const int next = ( nodes[cur].n0 == prev ) ? nodes[cur].n1 : nodes[cur].n0;
                    prev = cur;
                    cur = next;
                }
                while( poly.size() > 1 && samePoint( poly.back(), poly.front() ) )
                    poly.pop_back();
                if( poly.size() >= 3 && isCollinearBetween( poly[poly.size() - 2], poly.back(), poly.front() ) )
                    poly.pop_back();
                size_t first = 0;
                if( poly.size() >= 3 && isCollinearBetween( poly.back(), poly[0], poly[1] ) )
                    first = 1;

                const size_t n = poly.size() - first;
                if( n >= 2 )
                {
                    path.moveTo( poly[first] );
                    for( size_t k = first + 1; k < poly.size(); ++k )
                        path.lineTo( poly[k] );
                    if( n >= 3 )
                        path.closeSubpath();
                }
            }
        }
    };
}

void ContourView3::drawContour(
                QPainter& painter,
                const Points origX,
                const Points origY,				// Einheit Samples, nicht Points!
                const Root::Cube& range,	// Auswahl in Samples, die gezeichnet werden soll.
                const Points ppsX,  // Points per Sample
                const Points ppsY					// Streckung ab Origin Sample / Sample
                )
{
    if( d_levels.size() < 1 )
    {
        return;
    }
    // time_t start, cur;
    const time_t start = ::time( 0 );
    QProgressDialog* pdp = 0;
    // TEST Root::AppAgent::begin();
    /*
    QProgressDialog pd( "Contour plot update in progress...", "Abort",
        range[ DimY ].first, range[DimX].second - 1) ;
    pd.setWindowTitle( "CARA Contour Engine" );
    pd.setMinimumDuration( 10000 );
    pd.reset();
    pd.hide();
    */

    const Amplitude min = _find( d_levels, std::less<Amplitude>() );
    const Amplitude max = _find( d_levels, std::greater<Amplitude>() );
    std::vector<ContourGraph3> graphs( d_levels.size() );
    const bool hasElevatedNoise = d_noiseGrid.hasElevated;
    std::vector<ContourGraph3> fadedGraphs( hasElevatedNoise ? d_levels.size() : 0 );
    const time_t renderStart = ::time( 0 );

    // Traverse all pixel cells, generating chained polylines using marching squares.
    for( int row = range[ DimY ].first; row < range[ DimY ].second; row++ )
    {
        if( s_timeout > 0 && ::time( 0 ) - renderStart > s_timeout )
            break;
        const Root::Extension& bufferExt = d_model->getBuffer().getExtension();
        const int rowOffset = row * bufferExt[DimX];
        qreal position[4][2];
        position[0][1] = origY + qreal(row) * ppsY;
        position[1][1] = position[0][1];
        position[2][1] = origY + qreal( row + 1 ) * ppsY;
        position[3][1] = position[2][1];

        /* TEST 060706 RK: musste das ausschalten, ansonsten gibt es doppelte
           Paint-Lufe und Qt-Reklamationen wegen Painter not active.

        cur = ::time( 0 );
        if( cur - start > 0 )	// Alle Sekunden
        {
            if( !Root::AppAgent::yield() )
            {
                Root::AppAgent::commit();
                return;
            }
            start = cur;
        }
        */
        /*
        if( pdp )
        {
            pdp->setValue( j );
            qApp->processEvents();
            if( pdp->wasCanceled() )
            {
                pdp->deleteLater();
                return;
            }
        }
        */
        if( pdp == 0 && ::time( 0 ) - start > s_timeout )
        {
            QString str;
            str = QString::asprintf( "WARNING: contour plot timed out after %d seconds, switching to auto contour", s_timeout );
            // Lexi::ShowStatusMessage msg( str );
            // TODO painter.getViewport()->traverseUp( msg );
            // painter.drawText( p[0].x(), p[0].y(), str );
            qWarning() << str;
            // TODO createLevelsAuto();
            return;
            /*
            Q_ASSERT( pdp == 0 );
            pdp = new QProgressDialog( "Contour plot update in progress...", "Abort",
                range[ DimY ].first, range[DimX].second - 1) ;
            pdp->setWindowTitle( "CARA Contour Engine" );
            */
        }
        /*
        pd.setValue( j );
        if( pd.wasCanceled() )
            return;
            */

        for( int col = range[DimX].first; col < range[DimX].second; col++ )
        {
            const int rowColOffset = col + rowOffset;
            //. NOTE: es werden für die Fläche des Buffers Kontourlinien erzeugt. Diese haben
            //. Float-Koordinaten in der Einheit "Samples".
            const Buffer& buffer = d_model->getBuffer();
            if( ( rowColOffset + 1 + bufferExt[DimX] ) >= buffer.getCellCount() )
                continue; // 23.4.05 RK

            Amplitude cell[4];
            cell[0] = buffer[ rowColOffset ];
            cell[1] = buffer[ rowColOffset + 1 ];
            cell[2] = buffer[ rowColOffset + bufferExt[DimX] ];
            cell[3] = buffer[ rowColOffset + 1 + bufferExt[DimX] ];

            if( (cell[0] < min && cell[1] < min && cell[2] < min && cell[3] < min) ||
                (cell[0] > max && cell[1] > max && cell[2] > max && cell[3] > max) )
            {
                continue; // no contours possible
            }

            // Das Rauschband wird oben und unten durch NoiseBound begrenzt.
            if( cell[0] < d_upperNoiseBound && cell[1] < d_upperNoiseBound &&
                cell[2] < d_upperNoiseBound && cell[3] < d_upperNoiseBound &&
                cell[0] > d_lowerNoiseBound && cell[1] > d_lowerNoiseBound &&
                cell[2] > d_lowerNoiseBound && cell[3] > d_lowerNoiseBound )
                continue;

            position[0][0] = origX + qreal(col) * ppsX;
            position[1][0] = origX + qreal( col + 1 ) * ppsX;
            position[2][0] = position[0][0];
            position[3][0] = position[1][0];

            const qreal cellNoiseThresh = hasElevatedNoise ? qreal( d_noiseGrid.localThresholdAtCell( col, row ) ) : 0.0;
            // Loop over contours in this pixel
            for( int levelNr = 0; levelNr < d_levels.size(); levelNr++ )
            {
                const qreal level = d_levels[ levelNr ];

                // Build the case table
                static const int cases[] = {1,2,8,4};
                const int caseCode = ( ( cell[0] >= level )?cases[0]:0 ) | ( ( cell[1] >= level )?cases[1]:0 ) |
                    ( ( cell[2] >= level )?cases[2]:0 ) | ( ( cell[3] >= level )?cases[3]:0 );

                if( caseCode == 0 || caseCode == 15 )
                {
                    continue; //no lines
                }

                const _LineCases* lineCase = g_lineCases + caseCode;

                // Gehe durch alle LineCases
                for( const _EdgeList* edgeList = lineCase->edgeList; edgeList[0] > -1; edgeList += 2 )
                {
                    QPointF p[2];
                    quint64 k[2];
                    for( int n = 0; n < 2; n++ )
                    {
                        static const int edges[4][2] = { {0,1}, {1,3}, {3,2}, {2,0} };
                        const int localEdge = edgeList[ n ];
                        const int* const edge = edges[ localEdge ];
                        const qreal ratio = ( level - cell[ edge[0] ] ) / ( cell[ edge[1] ] - cell[ edge[0] ] );
                        const qreal* const pos1 = position[ edge[ 0 ] ];
                        const qreal* const pos2 = position[ edge[ 1 ] ];
                        qreal pos[2]; // x,y
                        // pos liegt zwischen pos1 und pos2 proportional zu ratio
                        for( int dim = 0; dim < 2; dim++ )
                            pos[ dim ] = pos1[ dim ] + ratio * ( pos2[ dim ] - pos1[ dim ] );
                        // Point erhlt Einheit Points
                        p[ n ] = QPointF( pos[ 0 ], pos[ 1 ] );
                        k[ n ] = makeContourEdgeKey3( col, row, localEdge );
                    }

                    if( hasElevatedNoise && std::fabs( level ) < cellNoiseThresh )
                        fadedGraphs[ levelNr ].addSegment( k[ 0 ], p[ 0 ], k[ 1 ], p[ 1 ] );
                    else
                        graphs[ levelNr ].addSegment( k[ 0 ], p[ 0 ], k[ 1 ], p[ 1 ] );
                }
            }//for all levels
        }//for col
    }//for row

    QPainterPath fadedPosPath;
    QPainterPath fadedNegPath;
    QPainterPath posPath;
    QPainterPath negPath;
    for( int levelNr = 0; levelNr < d_levels.size(); levelNr++ )
    {
        if( d_levels[ levelNr ] >= 0 )
        {
            if( hasElevatedNoise )
                fadedGraphs[ levelNr ].appendToPath( fadedPosPath );
            graphs[ levelNr ].appendToPath( posPath );
        }else
        {
            if( hasElevatedNoise )
                fadedGraphs[ levelNr ].appendToPath( fadedNegPath );
            graphs[ levelNr ].appendToPath( negPath );
        }
    }
    const QBrush oldBrush = painter.brush();
    painter.setBrush( Qt::NoBrush );
    if( !fadedPosPath.isEmpty() )
    {
        const QColor& c = d_params.d_pos;
        const QColor fc( ( c.red() * 68 ) / 255, ( c.green() * 68 ) / 255, ( c.blue() * 68 ) / 255, 220 );
        painter.setPen( QPen( fc, d_params.d_width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
        painter.drawPath( fadedPosPath );
    }
    if( !fadedNegPath.isEmpty() )
    {
        const QColor& c = d_params.d_neg;
        const QColor fc( ( c.red() * 68 ) / 255, ( c.green() * 68 ) / 255, ( c.blue() * 68 ) / 255, 220 );
        painter.setPen( QPen( fc, d_params.d_width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
        painter.drawPath( fadedNegPath );
    }
    if( !posPath.isEmpty() )
    {
        painter.setPen( QPen( d_params.d_pos, d_params.d_width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
        painter.drawPath( posPath );
    }
    if( !negPath.isEmpty() )
    {
        painter.setPen( QPen( d_params.d_neg, d_params.d_width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
        painter.drawPath( negPath );
    }
    painter.setBrush( oldBrush );

    if( pdp )
        pdp->deleteLater();
}

