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

#include <SpecView/ContourView.h>
#include <Root/Application.h>
#include <Lexi/Viewport.h>
#include <SpecView/SpecViewer.h>
#include <Lexi/MainWindow.h> // TODO: anderst versorgen.
#include <QProgressDialog> // RISK
#include <QHash>
#include <QPainterPath>
#include <vector>
#include <time.h>
using namespace Lexi;
using namespace Root;
using namespace Spec;

//////////////////////////////////////////////////////////////////////


int ContourView::s_timeout = 4;

ContourView::ContourView(SpecBufferMdl* mdl, bool ac, QColor pos, QColor neg):
	d_model( mdl ), d_option( Both ), d_gain( 1 ), d_factor( 1.4f ), d_width( 20 ),
		d_auto( ac ), d_visi( true )
{
	assert( mdl && mdl->getDimCount() == 2 );

	d_upperNoiseBound = 0;
	d_lowerNoiseBound = 0;
	d_posColor = pos;
	d_negColor = neg;

	d_model->addObserver( this );
}

ContourView::~ContourView()
{
	d_model->removeObserver( this );
}

Root::Int64 ContourView::referencePlaneSamples() const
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

void ContourView::handle( Root::Message & msg )
{
	BEGIN_HANDLER();
	MESSAGE( SpecBufferMdl::Update, a, msg )
	{
		d_cacheDirty = true;
		switch( a->getType() )
		{
		case SpecBufferMdl::Update::Buffer:
			if( d_visi )
			{
				if( d_auto )
				{
					createLevelsAuto( d_factor, d_option, d_gain );
					d_model->getViewArea()->redraw(getViewport(false));
				}else
				{
					d_noiseGrid = SpecNoiseManager::evaluatePlaneNoise(
						d_model->getSpectrum(), d_model->getBuffer(), referencePlaneSamples(), 1.0f );
					d_baseThreshold = d_noiseGrid.baseThreshold;
					d_baseSigma = d_noiseGrid.baseSigma;
				}
			}
			break;
		default:
			break;
		}
		msg.consume();
	}
	END_HANDLER();
}

void ContourView::createLevelsMin( Root::Float factor, Amplitude peakMin, Option o )
{
	createLevelsMinMax( factor, peakMin, 1e9, o );
}

void ContourView::createLevelsMin( Amplitude peakMin )
{
	createLevelsMinMax( peakMin, 1e9 );
}

void ContourView::createLevelsMinMax( Root::Float factor, Amplitude peakMin,
								   Amplitude peakMax, Option o )
{
	d_factor = factor;
	d_option = o;
	d_cacheDirty = true;
	createLevelsMinMax( peakMin, peakMax );
}

void ContourView::createLevelsMinMax( Amplitude peakMin, Amplitude peakMax )
{
	d_cacheDirty = true;
	if( !d_inAutoBuild )
	{
		d_auto = false;
		d_noiseGrid = SpecNoiseManager::evaluatePlaneNoise(
			d_model->getSpectrum(), d_model->getBuffer(), referencePlaneSamples(), 1.0f );
		d_baseThreshold = d_noiseGrid.baseThreshold;
		d_baseSigma = d_noiseGrid.baseSigma;
	}
	d_levels.clear();
	if( peakMin <= 0.0f )
	{
		if( d_noiseGrid.baseThreshold > 0.0f )
			peakMin = d_noiseGrid.baseThreshold * ( d_gain > 0.0f ? d_gain : 1.0f );
		else
		{
			Amplitude neg = 0.0f, pos = 0.0f;
			d_model->getBuffer().calcMean( neg, pos );
			const float g = ( d_gain > 0.0f ) ? d_gain : 1.0f;
			peakMin = ( pos >= ::fabs( neg ) ) ? ( pos * g ) : ( ::fabs( neg ) * g );
		}
		if( peakMin <= 0.0f )
			return;
	}
	if( peakMax <= peakMin )
		peakMax = peakMin * 1.01f;

	const int kMaxLevelsPerSide = 64;
	Amplitude last = 0;

	if( d_option == Positive || d_option == Both )
	{
		d_upperNoiseBound = last = peakMin;
		int cnt = 0;
		do{
			d_levels.push_back( last );
			last *= d_factor;
			++cnt;
		}while( d_factor > 1.001f && last < peakMax && cnt < kMaxLevelsPerSide );
	}else
		d_upperNoiseBound = peakMax;

	if( d_option == Negative || d_option == Both )
	{
		d_lowerNoiseBound = last = -peakMin;
		int cnt = 0;
		do{
			d_levels.push_back( last );
			last *= d_factor;
			++cnt;
		}while( d_factor > 1.001f && last > -peakMax && cnt < kMaxLevelsPerSide );
	}else
		d_lowerNoiseBound = -peakMax;
}

void ContourView::draw( Canvas& v, const Allocation& a)
{
	if( !d_visi )
		return;

	ViewAreaMdl* area = d_model->getViewArea();
	const Buffer& buffer = d_model->getBuffer();
	if( buffer.getDimCount() != 2 || buffer.getCellCount() <= 0 )
		return;

	const PpmRange& rx = buffer.getScale( DimX ).getRange();
	const PpmRange& ry = buffer.getScale( DimY ).getRange();
	Twips l = area->toTwip( rx.first, a.getLeft(), DimX );
	Twips t = area->toTwip( ry.first, a.getTop(), DimY );
	Twips r = area->toTwip( rx.second, a.getLeft(), DimX );
	Twips b = area->toTwip( ry.second, a.getTop(), DimY );

	TwipPerSample zx = d_model->getTwipPerSample( DimX );
	TwipPerSample zy = d_model->getTwipPerSample( DimY );

	if( !v.isExact() && v.qtPainter() != 0 )
	{
		const QRect allocPx( qRound( v.toPointF( a.getLeft() ) ),
		                     qRound( v.toPointF( a.getTop() ) ),
		                     qRound( v.toPointF( a.getWidth() ) ),
		                     qRound( v.toPointF( a.getHeight() ) ) );
		if( allocPx.width() > 0 && allocPx.height() > 0 )
		{
			const PpmRange& arx = area->getRange( DimX );
			const PpmRange& ary = area->getRange( DimY );
			if( d_cacheDirty || d_cachePix.isNull() ||
			    d_cacheRect != allocPx ||
			    d_cacheAreaRx != arx || d_cacheAreaRy != ary ||
			    d_cacheBufRx != rx || d_cacheBufRy != ry ||
			    d_cacheCellCount != buffer.getCellCount() )
			{
				d_cachePix = QPixmap( allocPx.size() );
				d_cachePix.fill( Qt::transparent );
				{
					QPainter cp( &d_cachePix );
					Canvas tmpCanvas;
					tmpCanvas.begin( v.getViewport(), &cp, QRegion( 0, 0, allocPx.width(), allocPx.height() ), false );
					Cube fullRange( buffer.getExtension() );
					if( l < a.getLeft() )
						fullRange[ DimX ].first = ( a.getLeft() - l ) / zx - 1;
					if( t < a.getTop() )
						fullRange[ DimY ].first = ( a.getTop() - t ) / zy - 1;
					if( r > a.getRight() )
						fullRange[ DimX ].second = ( a.getRight() - l ) / zx + 1;
					if( b > a.getBottom() )
						fullRange[ DimY ].second = ( a.getBottom() - t ) / zy + 1;
					fullRange.clip( buffer.getExtension() );
					drawContour( tmpCanvas, ( l - a.getLeft() ) / 20.0f, ( t - a.getTop() ) / 20.0f,
					             fullRange, zx / 20.0f, zy / 20.0f );
					tmpCanvas.commit();
				}
				d_cacheRect = allocPx;
				d_cacheAreaRx = arx;
				d_cacheAreaRy = ary;
				d_cacheBufRx = rx;
				d_cacheBufRy = ry;
				d_cacheCellCount = buffer.getCellCount();
				d_cacheDirty = false;
			}
			v.qtPainter()->drawPixmap( allocPx.topLeft(), d_cachePix );
			return;
		}
	}

	AllocationVector damages;
	v.getDamage( damages );

	Viewport::pushHourglass();
	for( int i = 0; i < damages.size(); i++ )
	{
		Cube range( buffer.getExtension() );
		const Allocation& damage = damages[ i ];
		if( l < damage.getLeft() )
			range[DimX].first = ( damage.getLeft() - l ) / zx - 1;
		if( t < damage.getTop() )
			range[DimY].first = ( damage.getTop() - t ) / zy - 1;
		if( r > damage.getRight() )
			range[DimX].second = ( damage.getRight() - l ) / zx + 1;
		if( b > damage.getBottom() )
			range[DimY].second = ( damage.getBottom() - t ) / zy + 1;
		range.clip( buffer.getExtension() );
		drawContour( v, l / 20.0, t / 20.0, range, zx / 20.0, zy / 20.0 );
	}
	Viewport::popCursor();
}

void ContourView::createLevelsAuto(Float f, Option o, Float gain )
{
	assert( f > 1.0 );
	assert( gain > 0.0 );
	d_gain = gain;
	d_factor = f;
	d_cacheDirty = true;
	d_option = o;
	createLevelsAuto();
}

void ContourView::createLevelsAuto()
{
	d_noiseGrid = SpecNoiseManager::evaluatePlaneNoise(
		d_model->getSpectrum(), d_model->getBuffer(), referencePlaneSamples(),
		( d_gain > 0.0f ) ? d_gain : 1.0f );
	d_baseThreshold = ( d_gain > 0.0f && d_noiseGrid.baseSigma > 0.0f )
	                      ? ( d_noiseGrid.baseThreshold / d_gain )
	                      : d_noiseGrid.baseThreshold;
	d_baseSigma = d_noiseGrid.baseSigma;

	Amplitude nmean = 0.0f, pmean = 0.0f, nmax = 0.0f, pmax = 0.0f;
	d_model->getBuffer().calcMeanMinMax( nmean, pmean, nmax, pmax );
	const Amplitude peakMax = ( pmax >= ::fabs( nmax ) ) ? pmax : ::fabs( nmax );
	Amplitude peakMin = d_noiseGrid.baseThreshold;
	if( peakMin <= 0.0f )
	{
		const Amplitude fallbackMean = ( pmax >= ::fabs( nmax ) ) ? pmean : ::fabs( nmean );
		peakMin = fallbackMean * ( d_gain > 0.0f ? d_gain : 1.0f );
	}
	d_inAutoBuild = true;
	createLevelsMinMax( peakMin, peakMax );
	d_inAutoBuild = false;
	d_auto = true;
}

Amplitude ContourView::getMinPeak() const
{
	return Root::Math::min( ::fabs( d_upperNoiseBound ), ::fabs( d_lowerNoiseBound ) );
}

void ContourView::setPosColor(QColor clr)
{
	d_posColor = clr;
	d_cacheDirty = true;
}

void ContourView::setNegColor(QColor clr)
{
	d_negColor = clr;
	d_cacheDirty = true;
}

void ContourView::setWidth(Twips c)
{
	d_width = c;
	d_cacheDirty = true;
}

void ContourView::setVisi(bool on)
{
	if( d_visi == on )
		return;
	d_visi = on;
	d_cacheDirty = true;
	if( d_auto && d_visi )
		createLevelsAuto( d_factor, d_option, d_gain );
	d_model->getViewArea()->redraw(getViewport(false));
}

void ContourView::setOption(Option o)
{
	d_option = o;
}

void ContourView::setFactor(Float f)
{
	assert( f > 1.0 );
	d_factor = f;
}

void ContourView::setGain(Float f)
{
	assert( f > 0.0 );
	d_gain = f;
	d_cacheDirty = true;
}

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
	_EdgeList edges[5];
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
	inline quint64 makeContourEdgeKey( int cellX, int cellY, int localEdge )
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

	struct ContourNode
	{
		QPointF pt;
		int n0;
		int n1;
		bool visited;
		ContourNode( const QPointF& p ) : pt( p ), n0( -1 ), n1( -1 ), visited( false ) {}
	};

	struct ContourGraph
	{
		QHash<quint64, int> edgeToNode;
		std::vector<ContourNode> nodes;

		int getOrCreateNode( quint64 edgeKey, const QPointF& pt )
		{
			QHash<quint64, int>::const_iterator it = edgeToNode.constFind( edgeKey );
			if( it != edgeToNode.constEnd() )
				return it.value();
			const int id = int( nodes.size() );
			nodes.push_back( ContourNode( pt ) );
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

			// Pass 2: closed contour rings (remaining unvisited nodes have degree 2)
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

void ContourView::drawContour(
				Canvas& canvas,
				float originX, 
				float originY,				// Einheit Samples, nicht Twips!
				const Root::Cube& range,	// Auswahl in Samples, die gezeichnet werden soll.
				float zx, 
				float zy					// Streckung ab Origin Sample / Sample
				)
{
	if( d_levels.size() < 1 || !canvas.isReady() )
	{
		return;
	}

	// time_t start, cur;
	const time_t start = ::time( 0 );
	QProgressDialog* pdp = 0;
	const bool exact = canvas.isExact();

	//. NOTE: es werden fr die Flche des Buffers Kontourlinien erzeugt. Diese haben
	//. Float-Koordinaten in der Einheit "Samples". 
	const Buffer& scalars = d_model->getBuffer();
	Root::Extension ext = scalars.getExtension();
	//
	// Get min/max contour
	//
	Amplitude min, max;
	int i;
	for( min = max = d_levels[0], i = 1; i < d_levels.size(); i++ )
	{
		if( d_levels[i] < min )
		{
			min = d_levels[i];
		}
		if( d_levels[i] > max )
		{
			max = d_levels[i];
		}
	}

	std::vector<ContourGraph> graphs( d_levels.size() );
	const bool hasElevatedNoise = d_noiseGrid.hasElevated;
	std::vector<ContourGraph> fadedGraphs( hasElevatedNoise ? d_levels.size() : 0 );

	// Die folgenden Variablen werden in den for-Schleifen verwendet, jedoch
	// hier definiert. Dadurch wird nachweislich 10% Performancegewinn erzielt.
	int jOffset;
	float pts[4][2];
	float yp;
	Amplitude s[4];
	float xp;
	int idx;
	const int edges[4][2] = { {0,1}, {1,3}, {3,2}, {2,0} };
	const _LineCases* lineCase;
	const _EdgeList* edge;
	QPointF p[2];
	quint64 k[2];
	float x[2];
	float value;
	int index;
	int ii;
	const int CASE_MASK[4] = {1,2,8,4};
	const int* vert;
	float t;
	float* x1;
	float* x2;
	// Traverse all pixel cells, generating chained polylines using marching squares.
	for( int j = range[ DimY ].first; j < range[ DimY ].second; j++ )
	{
		jOffset = j * ext[DimX];
		pts[0][1] = originY + j * zy;
		yp = originY + ( j + 1 ) * zy;

		if( !exact && pdp == 0 && ::time( 0 ) - start > s_timeout )	
		{
			QString str;
			str = QString::asprintf( "WARNING: contour plot timed out after %d seconds, switching to auto contour", s_timeout );
			Lexi::ShowStatusMessage msg( str.toLatin1().constData() );
			canvas.getViewport()->traverseUp( msg );
			createLevelsAuto();
			return;
		}

		for( int i = range[DimX].first; i < range[DimX].second; i++ )
		{
			//get scalar values
			idx = i + jOffset;
			if( ( idx + 1 + ext[DimX] ) >= scalars.getCellCount() )
				continue; // 23.4.05 RK
			s[0] = scalars[ idx ];
			s[1] = scalars[ idx + 1 ];
			s[2] = scalars[ idx + ext[DimX] ];
			s[3] = scalars[ idx + 1 + ext[DimX] ];

			if( (s[0] < min && s[1] < min && s[2] < min && s[3] < min) ||
				(s[0] > max && s[1] > max && s[2] > max && s[3] > max) )
			{
				continue; // no contours possible
			}

			// Das Rauschband wird oben und unten durch NoiseBound begrenzt.
			if( s[0] < d_upperNoiseBound && s[1] < d_upperNoiseBound && 
				s[2] < d_upperNoiseBound && s[3] < d_upperNoiseBound &&
				s[0] > d_lowerNoiseBound && s[1] > d_lowerNoiseBound && 
				s[2] > d_lowerNoiseBound && s[3] > d_lowerNoiseBound )
				continue;

			//create pixel points
			pts[0][0] = originX + i * zx;
			xp = originX + ( i + 1 ) * zx;

			pts[1][0] = xp;
			pts[1][1] = pts[0][1];

			pts[2][0] = pts[0][0];
			pts[2][1] = yp;

			pts[3][0] = xp;
			pts[3][1] = yp;

			const float cellNoiseThresh = hasElevatedNoise ? d_noiseGrid.localThresholdAtCell( i, j ) : 0.0f;
			// Loop over contours in this pixel
			for( int level = 0; level < d_levels.size(); level++ )
			{
				value = d_levels[ level ];

				// Build the case table
				for( ii=0, index = 0; ii < 4; ii++)
				{
					if( s[ii] >= value )
					{
						index |= CASE_MASK[ii];
					}
				}
				if( index == 0 || index == 15 )
				{
						continue; //no lines
				}

				lineCase = g_lineCases + index;
				edge = lineCase->edges;

				for( ; edge[0] > -1; edge += 2 )
				{
					for( int ii=0; ii<2; ii++ ) //insert line
					{
						const int localEdge = edge[ ii ];
						vert = edges[ localEdge ];
						t = ( value - s[ vert[0] ] ) / ( s[ vert[1] ] - s[ vert[0] ] );
						x1 = pts[ vert[ 0 ] ];
						x2 = pts[ vert[ 1 ] ];
						for( int jj=0; jj<2; jj++ ) //only need to interpolate two values
						{
							x[ jj ] = x1[ jj ] + t * ( x2[ jj ] - x1[ jj ] );
						}
						p[ ii ] = QPointF( x[ 0 ], x[ 1 ] );
						k[ ii ] = makeContourEdgeKey( i, j, localEdge );
					}

					if( hasElevatedNoise && std::fabs( value ) < cellNoiseThresh )
						fadedGraphs[ level ].addSegment( k[ 0 ], p[ 0 ], k[ 1 ], p[ 1 ] );
					else
						graphs[ level ].addSegment( k[ 0 ], p[ 0 ], k[ 1 ], p[ 1 ] );
				}//for each line
			}//for all contours
		}//for i
	}//for j

	QPainterPath fadedPosPath;
	QPainterPath fadedNegPath;
	QPainterPath posPath;
	QPainterPath negPath;
	for( int level = 0; level < d_levels.size(); level++ )
	{
		if( d_levels[ level ] >= 0 )
		{
			if( hasElevatedNoise )
				fadedGraphs[ level ].appendToPath( fadedPosPath );
			graphs[ level ].appendToPath( posPath );
		}else
		{
			if( hasElevatedNoise )
				fadedGraphs[ level ].appendToPath( fadedNegPath );
			graphs[ level ].appendToPath( negPath );
		}
	}
	if( !fadedPosPath.isEmpty() )
	{
		const QColor fc = exact ? QColor( d_posColor.red(), d_posColor.green(), d_posColor.blue(), 64 )
		                        : QColor( ( d_posColor.red() * 68 ) / 255, ( d_posColor.green() * 68 ) / 255, ( d_posColor.blue() * 68 ) / 255, 220 );
		canvas.drawPath( fadedPosPath, fc, d_width );
	}
	if( !fadedNegPath.isEmpty() )
	{
		const QColor fc = exact ? QColor( d_negColor.red(), d_negColor.green(), d_negColor.blue(), 64 )
		                        : QColor( ( d_negColor.red() * 68 ) / 255, ( d_negColor.green() * 68 ) / 255, ( d_negColor.blue() * 68 ) / 255, 220 );
		canvas.drawPath( fadedNegPath, fc, d_width );
	}
	if( !posPath.isEmpty() )
		canvas.drawPath( posPath, d_posColor, d_width );
	if( !negPath.isEmpty() )
		canvas.drawPath( negPath, d_negColor, d_width );

	if( pdp )
		pdp->deleteLater();
}

