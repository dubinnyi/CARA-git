#include "SpecNoise.h"

#include <Spec/FileSpectrum.h>
#include <Spec/SpecProjector.h>
#include <Spec/SpecRotator.h>
#include <Spec/SpectrumPeer.h>

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

using namespace Spec;

namespace
{

static const float kMadToGaussianSigma = 1.0f / 0.67448975f; // 1.4826022f
static const double kNormZ90 = 1.6448536269514722;           // P(|Z| > z) = 0.10
static const double kNormZ998 = 3.0902323061678132;          // P(|Z| > z) = 0.002
static const quint32 kCacheMagic = 0x434E5A31u;              // "CNZ1"
static const quint32 kCacheVersion = 2u;

double normInvTwoSided( double p )
{
    const double clamped = std::max( 1.0e-8, std::min( 0.5, p ) );
    double lo = 0.0;
    double hi = 8.5;
    const double invSqrt2 = 0.70710678118654752440;
    for( int iter = 0; iter < 52; ++iter )
    {
        const double mid = 0.5 * ( lo + hi );
        if( std::erfc( mid * invSqrt2 ) > clamped )
            lo = mid;
        else
            hi = mid;
    }
    return 0.5 * ( lo + hi );
}

Amplitude quantileInPlace( std::vector<Amplitude>& v, double q )
{
    if( v.empty() )
        return 0.0f;
    const double pos = std::max( 0.0, std::min( 1.0, q ) ) * double( v.size() - 1 );
    const size_t idx = static_cast<size_t>( pos );
    std::nth_element( v.begin(), v.begin() + ptrdiff_t( idx ), v.end() );
    return v[ idx ];
}

struct QuietPoolModel
{
    Amplitude baseSigma = 0.0f;
    Amplitude median = 0.0f;
    float madToSigma = kMadToGaussianSigma;
    Amplitude tailQ998 = 0.0f;
    float tailGamma = 1.0f;
};

struct BlockSummary
{
    Amplitude q75 = 0.0f;
    Amplitude q95 = 0.0f;
    Amplitude bmax = 0.0f;
    Amplitude med = 0.0f;
    std::vector<Amplitude> dev;
};

QuietPoolModel calibrateQuietBlockPool( std::vector< std::vector<Amplitude> >& rawBlocks )
{
    QuietPoolModel out;
    std::vector<BlockSummary> stats;
    stats.reserve( rawBlocks.size() );

    for( size_t b = 0; b < rawBlocks.size(); ++b )
    {
        std::vector<Amplitude>& blk = rawBlocks[ b ];
        if( blk.size() < 16 )
            continue;
        size_t zeroCount = 0;
        for( size_t i = 0; i < blk.size(); ++i )
        {
            if( blk[ i ] == 0.0f )
                ++zeroCount;
        }
        if( zeroCount * 2 > blk.size() )
            continue;

        BlockSummary bs;
        bs.med = quantileInPlace( blk, 0.50 );
        bs.dev.resize( blk.size() );
        Amplitude maxDev = 0.0f;
        for( size_t i = 0; i < blk.size(); ++i )
        {
            const Amplitude d = std::fabs( blk[ i ] - bs.med );
            bs.dev[ i ] = d;
            if( d > maxDev )
                maxDev = d;
        }
        bs.bmax = maxDev;
        std::vector<Amplitude> tmp = bs.dev;
        bs.q75 = quantileInPlace( tmp, 0.75 );
        bs.q95 = quantileInPlace( tmp, 0.95 );
        if( bs.q75 > 0.0f )
            stats.push_back( std::move( bs ) );
    }

    if( stats.empty() )
    {
        // Fallback for heavily quantized/sparse input: pool all available samples directly
        std::vector<Amplitude> all;
        for( size_t b = 0; b < rawBlocks.size(); ++b )
            all.insert( all.end(), rawBlocks[ b ].begin(), rawBlocks[ b ].end() );
        if( !all.empty() )
        {
            out.baseSigma = SpecNoiseProfile::computeRobustSigma( all, &out.median, kMadToGaussianSigma );
            out.tailQ998 = Amplitude( double( out.baseSigma ) * kNormZ998 );
        }
        return out;
    }

    std::vector<Amplitude> q75Vec( stats.size() );
    std::vector<Amplitude> q95Vec( stats.size() );
    for( size_t i = 0; i < stats.size(); ++i )
    {
        q75Vec[ i ] = stats[ i ].q75;
        q95Vec[ i ] = stats[ i ].q95;
    }
    // Anchor at 35th percentile so up to ~55% peak/ridge-contaminated blocks cannot bias the reference
    const Amplitude refQ75 = quantileInPlace( q75Vec, 0.35 );
    const Amplitude refQ95 = quantileInPlace( q95Vec, 0.35 );

    std::vector<const BlockSummary*> cleanBlocks;
    cleanBlocks.reserve( stats.size() );
    for( size_t i = 0; i < stats.size(); ++i )
    {
        const BlockSummary& s = stats[ i ];
        if( s.q75 >= 0.60f * refQ75 && s.q75 <= 1.35f * refQ75 && s.bmax <= 5.5f * refQ95 )
            cleanBlocks.push_back( &s );
    }

    if( cleanBlocks.size() < std::max<size_t>( 2, stats.size() / 6 ) )
    {
        std::sort( stats.begin(), stats.end(), []( const BlockSummary& a, const BlockSummary& b ) {
            return a.q95 < b.q95;
        } );
        cleanBlocks.clear();
        const size_t i0 = ( stats.size() * 15 ) / 100;
        const size_t i1 = std::max( i0 + 1, ( stats.size() * 55 ) / 100 );
        for( size_t i = i0; i < i1 && i < stats.size(); ++i )
            cleanBlocks.push_back( &stats[ i ] );
    }

    size_t totalCleanSamples = 0;
    std::vector<Amplitude> medians;
    medians.reserve( cleanBlocks.size() );
    for( size_t i = 0; i < cleanBlocks.size(); ++i )
    {
        totalCleanSamples += cleanBlocks[ i ]->dev.size();
        medians.push_back( cleanBlocks[ i ]->med );
    }
    out.median = quantileInPlace( medians, 0.50 );

    // Cap pooled array to ~131072 samples so quantile sorting completes in < 1 ms even on multi-megapoint 2D
    const size_t stride = std::max<size_t>( 1, totalCleanSamples / 131072 );
    std::vector<Amplitude> pool;
    pool.reserve( totalCleanSamples / stride + cleanBlocks.size() );
    for( size_t i = 0; i < cleanBlocks.size(); ++i )
    {
        const std::vector<Amplitude>& d = cleanBlocks[ i ]->dev;
        for( size_t j = 0; j < d.size(); j += stride )
            pool.push_back( d[ j ] );
    }

    if( pool.empty() )
        return out;

    const Amplitude q50 = quantileInPlace( pool, 0.50 );
    const Amplitude q90 = quantileInPlace( pool, 0.90 );
    const Amplitude q998 = quantileInPlace( pool, 0.998 );
    const Amplitude q999 = quantileInPlace( pool, 0.999 );

    double sumSq = 0.0;
    for( size_t i = 0; i < pool.size(); ++i )
    {
        const double v = std::min<double>( double( pool[ i ] ), double( q999 ) );
        sumSq += v * v;
    }
    out.baseSigma = Amplitude( std::sqrt( sumSq / double( pool.size() ) ) );
    if( out.baseSigma <= 0.0f )
        out.baseSigma = q50 * kMadToGaussianSigma;

    if( q50 > 0.0f )
        out.madToSigma = std::max( 1.10f, std::min( 6.0f, float( out.baseSigma / q50 ) ) );
    else
        out.madToSigma = kMadToGaussianSigma;

    out.tailQ998 = ( q998 > 0.0f ) ? q998 : Amplitude( double( out.baseSigma ) * kNormZ998 );

    const double minGaussRatio = kNormZ998 / kNormZ90; // 1.878728
    const double empRatio = ( q90 > 0.0f ) ? std::max( minGaussRatio, double( out.tailQ998 ) / double( q90 ) ) : minGaussRatio;
    const double gamma = std::log( empRatio ) / std::log( minGaussRatio );
    out.tailGamma = float( std::max( 1.0, std::min( 2.6, gamma ) ) );
    return out;
}

struct UnwrappedSpecInfo
{
    const Spectrum* root = nullptr;
    Amplitude ampFactor = 1.0f;
    std::vector<Dimension> viewToRoot; // size == viewSpec->getDimCount()
    Root::Point fixedRootSamples;      // size == root->getDimCount()
    std::vector<bool> isViewRootDim;   // size == root->getDimCount()
};

UnwrappedSpecInfo unwrapSpectrumChain( const Spectrum* viewSpec )
{
    UnwrappedSpecInfo info;
    if( !viewSpec )
        return info;

    const Dimension viewDims = viewSpec->getDimCount();
    std::vector<Dimension> curMap( viewDims );
    for( Dimension d = 0; d < viewDims; ++d )
        curMap[ size_t( d ) ] = d;

    std::vector< std::pair<Dimension, PPM> > curFixedPpm;
    Amplitude factor = 1.0f;
    const Spectrum* cur = viewSpec;

    while( cur )
    {
        if( const SpecProjector* proj = dynamic_cast<const SpecProjector*>( cur ) )
        {
            const Spectrum* inner = proj->getSpectrum();
            if( !inner )
                break;
            const Rotation& pmap = proj->getMapping();
            const PpmPoint orig = proj->getOrigin();
            const Dimension innerDims = inner->getDimCount();

            std::vector<bool> usedInMap( size_t( innerDims ), false );
            for( Dimension d = 0; d < pmap.size(); ++d )
            {
                if( pmap[ d ] >= 0 && pmap[ d ] < innerDims )
                    usedInMap[ size_t( pmap[ d ] ) ] = true;
            }

            std::vector<Dimension> nextMap( curMap.size() );
            for( size_t v = 0; v < curMap.size(); ++v )
                nextMap[ v ] = pmap[ curMap[ v ] ];

            std::vector< std::pair<Dimension, PPM> > nextFixed;
            for( size_t f = 0; f < curFixedPpm.size(); ++f )
                nextFixed.push_back( std::make_pair( pmap[ curFixedPpm[ f ].first ], curFixedPpm[ f ].second ) );

            for( Dimension id = 0; id < innerDims; ++id )
            {
                if( !usedInMap[ size_t( id ) ] )
                {
                    const PPM ppm = ( id < orig.size() ) ? orig[ id ] : inner->getScale( id ).getRange().first;
                    nextFixed.push_back( std::make_pair( id, ppm ) );
                }
            }

            curMap.swap( nextMap );
            curFixedPpm.swap( nextFixed );
            cur = inner;
        }
        else if( const SpectrumPeer* peer = dynamic_cast<const SpectrumPeer*>( cur ) )
        {
            const Spectrum* inner = peer->getSpectrum();
            if( !inner )
                break;
            const Rotation& rot = peer->getRotation();
            factor *= peer->getFactor();
            for( size_t v = 0; v < curMap.size(); ++v )
                curMap[ v ] = rot[ curMap[ v ] ];
            for( size_t f = 0; f < curFixedPpm.size(); ++f )
                curFixedPpm[ f ].first = rot[ curFixedPpm[ f ].first ];
            cur = inner;
        }
        else if( const SpecRotator* rotSpec = dynamic_cast<const SpecRotator*>( cur ) )
        {
            const Spectrum* inner = rotSpec->getSpectrum();
            if( !inner )
                break;
            const Rotation& rot = rotSpec->getRotation();
            for( size_t v = 0; v < curMap.size(); ++v )
                curMap[ v ] = rot[ curMap[ v ] ];
            for( size_t f = 0; f < curFixedPpm.size(); ++f )
                curFixedPpm[ f ].first = rot[ curFixedPpm[ f ].first ];
            cur = inner;
        }
        else
        {
            break;
        }
    }

    info.root = cur;
    info.ampFactor = ( factor > 0.0f ) ? factor : 1.0f;
    info.viewToRoot = curMap;
    const Dimension rootDims = cur->getDimCount();
    info.fixedRootSamples.assign( rootDims, 0 );
    info.isViewRootDim.assign( size_t( rootDims ), false );

    for( size_t v = 0; v < curMap.size(); ++v )
    {
        const Dimension rd = curMap[ v ];
        if( rd >= 0 && rd < rootDims )
            info.isViewRootDim[ size_t( rd ) ] = true;
    }
    for( size_t f = 0; f < curFixedPpm.size(); ++f )
    {
        const Dimension rd = curFixedPpm[ f ].first;
        if( rd >= 0 && rd < rootDims )
        {
            const Sample nSamp = cur->getScale( rd ).getSampleCount();
            Sample idx = cur->getScale( rd ).getIndex( curFixedPpm[ f ].second );
            if( idx < 0 )
                idx = 0;
            else if( idx >= nSamp )
                idx = nSamp - 1;
            info.fixedRootSamples[ rd ] = idx;
        }
    }
    return info;
}

Root::Int64 inferParentPlaneSamples( const Spectrum* sliceSpec, int sliceLen, const UnwrappedSpecInfo& uw )
{
    if( const SpecProjector* proj1D = dynamic_cast<const SpecProjector*>( sliceSpec ) )
    {
        const Spectrum* parent = proj1D->getSpectrum();
        if( parent && parent->getDimCount() == 2 )
        {
            const Root::Int64 nx = parent->getScale( DimX ).getSampleCount();
            const Root::Int64 ny = parent->getScale( DimY ).getSampleCount();
            if( nx > 0 && ny > 0 )
                return nx * ny;
        }
    }
    if( uw.root && uw.root->getDimCount() == 2 )
    {
        const Root::Int64 n0 = uw.root->getScale( 0 ).getSampleCount();
        const Root::Int64 n1 = uw.root->getScale( 1 ).getSampleCount();
        if( n0 > 0 && n1 > 0 )
            return n0 * n1;
    }
    return std::max<Root::Int64>( 16384, Root::Int64( sliceLen ) * Root::Int64( sliceLen ) );
}

Root::Int64 projectNativeIndex( const Root::Extension& ext, const Root::Point& pt, Dimension omitDim )
{
    Root::Int64 idx = 0;
    Root::Int64 stride = 1;
    const Dimension n = Dimension( ext.size() );
    for( Dimension d = 0; d < n; ++d )
    {
        if( d == omitDim )
            continue;
        idx += Root::Int64( pt[ d ] ) * stride;
        stride *= Root::Int64( ext[ d ] );
    }
    return idx;
}

QString resolveNoiseCacheDir()
{
    const QByteArray envDir = qgetenv( "CARA_NOISE_CACHE_DIR" );
    QString base = envDir.isEmpty()
                       ? QStandardPaths::writableLocation( QStandardPaths::CacheLocation )
                       : QString::fromLocal8Bit( envDir );
    if( base.isEmpty() )
        base = QDir::tempPath() + "/cara_cache";
    const QString dirPath = base + "/spec_noise_v2";
    QDir().mkpath( dirPath );
    return dirPath;
}

QString buildCacheFilePath( const Spectrum* root, Root::Int64* sizeOut, qint64* mtimeOut )
{
    *sizeOut = 0;
    *mtimeOut = 0;
    if( !root )
        return QString();
    const char* rawPath = root->getFilePath();
    if( !rawPath || rawPath[ 0 ] == '\0' )
        return QString();

    const QFileInfo fi( QFile::decodeName( rawPath ) );
    if( !fi.exists() || !fi.isFile() )
        return QString();

    const QString canon = fi.canonicalFilePath();
    if( canon.isEmpty() )
        return QString();

    *sizeOut = fi.size();
    *mtimeOut = fi.lastModified().toMSecsSinceEpoch();

    QByteArray keyData = canon.toUtf8();
    keyData += '|';
    keyData += QByteArray::number( *sizeOut );
    keyData += '|';
    keyData += QByteArray::number( *mtimeOut );
    for( Dimension d = 0; d < root->getDimCount(); ++d )
    {
        keyData += '|';
        keyData += QByteArray::number( root->getScale( d ).getSampleCount() );
    }

    const QByteArray sha1 = QCryptographicHash::hash( keyData, QCryptographicHash::Sha1 ).toHex();
    return resolveNoiseCacheDir() + "/" + QString::fromLatin1( sha1 ) + ".cnoise";
}

// Tile-aligned stratified multi-dimensional block sampling across an arbitrary nD Spectrum
QuietPoolModel computeStratifiedBaseNoise( const Spectrum* root,
                                           std::vector< std::vector<Amplitude> >& axisPlaneSigmaOut )
{
    const Dimension dims = root->getDimCount();
    Root::Extension ext( dims );
    for( Dimension d = 0; d < dims; ++d )
        ext[ d ] = root->getScale( d ).getSampleCount();

    axisPlaneSigmaOut.assign( size_t( dims ), std::vector<Amplitude>() );
    for( Dimension d = 0; d < dims; ++d )
        axisPlaneSigmaOut[ size_t( d ) ].assign( size_t( ext[ d ] ), 0.0f );

    std::vector<Sample> blockSz( size_t( dims ), 1 );
    std::vector<int> counts( size_t( dims ), 1 );

    if( dims == 1 )
    {
        counts[ 0 ] = std::max<int>( 1, std::min<int>( 16, ext[ 0 ] / 16 ) );
        blockSz[ 0 ] = std::max<Sample>( 1, ext[ 0 ] / counts[ 0 ] );
    }
    else if( dims == 2 )
    {
        blockSz[ 0 ] = std::min<Sample>( ext[ 0 ], 32 );
        blockSz[ 1 ] = std::min<Sample>( ext[ 1 ], 16 );
        counts[ 0 ] = std::max<int>( 1, std::min<int>( 8, ext[ 0 ] / std::max<Sample>( 1, blockSz[ 0 ] ) ) );
        counts[ 1 ] = std::max<int>( 1, std::min<int>( 8, ext[ 1 ] / std::max<Sample>( 1, blockSz[ 1 ] ) ) );
    }
    else if( dims == 3 )
    {
        blockSz[ 0 ] = std::min<Sample>( ext[ 0 ], 16 );
        blockSz[ 1 ] = std::min<Sample>( ext[ 1 ], 8 );
        blockSz[ 2 ] = std::min<Sample>( ext[ 2 ], 4 );
        counts[ 0 ] = std::max<int>( 1, std::min<int>( 3, ext[ 0 ] / std::max<Sample>( 1, blockSz[ 0 ] ) ) );
        counts[ 1 ] = std::max<int>( 1, std::min<int>( 4, ext[ 1 ] / std::max<Sample>( 1, blockSz[ 1 ] ) ) );
        counts[ 2 ] = std::max<int>( 1, std::min<int>( 6, ext[ 2 ] / std::max<Sample>( 1, blockSz[ 2 ] ) ) );
    }
    else
    {
        // 4D+: 16x4x4x4 = 1024-sample mini-cubes aligned to native Bruker tiles (128 x 4 KB = 512 KB total I/O!)
        blockSz[ 0 ] = std::min<Sample>( ext[ 0 ], 16 );
        for( Dimension d = 1; d < dims; ++d )
            blockSz[ size_t( d ) ] = std::min<Sample>( ext[ d ], ( d <= 3 ) ? 4 : 1 );

        counts[ 0 ] = std::max<int>( 1, std::min<int>( 2, ext[ 0 ] / std::max<Sample>( 1, blockSz[ 0 ] ) ) );
        for( Dimension d = 1; d < dims; ++d )
        {
            const int target = ( d <= 3 ) ? 4 : 1;
            counts[ size_t( d ) ] = std::max<int>( 1, std::min<int>( target, ext[ d ] / std::max<Sample>( 1, blockSz[ size_t( d ) ] ) ) );
        }
    }

    int totalBlocks = 1;
    for( Dimension d = 0; d < dims; ++d )
        totalBlocks *= counts[ size_t( d ) ];

    Rotation rotId( dims );
    for( Dimension d = 0; d < dims; ++d )
        rotId[ d ] = d;

    std::vector< std::vector<Amplitude> > rawBlocks;
    rawBlocks.reserve( static_cast<size_t>( totalBlocks ) );
    Buffer blkBuf;

    for( int b = 0; b < totalBlocks; ++b )
    {
        int rem = b;
        Root::Cube cube( dims );
        for( Dimension d = 0; d < dims; ++d )
        {
            const int c = counts[ size_t( d ) ];
            const int idx = rem % c;
            rem /= c;

            const Sample bsz = blockSz[ size_t( d ) ];
            const int nTiles = std::max<int>( 1, ext[ d ] / std::max<Sample>( 1, bsz ) );
            const int marginTiles = ( nTiles >= 8 ) ? std::max( 1, nTiles / 12 ) : 0;
            const int spanTiles = std::max( 1, nTiles - 2 * marginTiles );
            const int tileIdx = ( c <= 1 )
                                    ? ( nTiles / 2 )
                                    : ( marginTiles + int( ( ( qint64( idx ) * 2 + 1 ) * spanTiles ) / ( 2 * c ) ) );
            const Sample s0 = std::max<Sample>( 0, std::min<Sample>( ext[ d ] - bsz, Sample( tileIdx ) * bsz ) );
            cube[ d ].first = s0;
            cube[ d ].second = std::min<Sample>( ext[ d ] - 1, s0 + bsz - 1 );
        }

        root->fillBuffer( blkBuf, rotId, cube );
        const Sample n = blkBuf.getCellCount();
        if( n < 8 )
            continue;

        std::vector<Amplitude> vals( static_cast<size_t>( n ) );
        for( Sample i = 0; i < n; ++i )
            vals[ size_t( i ) ] = blkBuf.getAt( i );
        rawBlocks.push_back( std::move( vals ) );
    }

    const QuietPoolModel model = calibrateQuietBlockPool( rawBlocks );
    for( Dimension d = 0; d < dims; ++d )
        std::fill( axisPlaneSigmaOut[ size_t( d ) ].begin(), axisPlaneSigmaOut[ size_t( d ) ].end(), model.baseSigma );
    return model;
}

void buildFull2DProjections( const Spectrum* root,
                             QuietPoolModel& modelOut,
                             std::vector< std::vector<Amplitude> >& axisPlanes,
                             std::vector<SpecNoiseProfile::SparseProjection>& sparseProj )
{
    const Sample n0 = root->getScale( 0 ).getSampleCount();
    const Sample n1 = root->getScale( 1 ).getSampleCount();
    Root::Cube cube( 2 );
    cube[ 0 ] = Root::Range( 0, n0 - 1 );
    cube[ 1 ] = Root::Range( 0, n1 - 1 );
    Rotation rot( 2 );
    rot[ 0 ] = 0;
    rot[ 1 ] = 1;

    Buffer buf;
    root->fillBuffer( buf, rot, cube );

    const int gridDiv = ( Root::Int64( n0 ) * Root::Int64( n1 ) <= 65536LL ) ? 8 : 16;
    const Sample step0 = std::max<Sample>( 8, n0 / gridDiv );
    const Sample step1 = std::max<Sample>( 8, n1 / gridDiv );
    std::vector< std::vector<Amplitude> > tiles;
    tiles.reserve( size_t( ( n0 / step0 + 1 ) * ( n1 / step1 + 1 ) ) );

    for( Sample y0 = 0; y0 < n1; y0 += step1 )
    {
        const Sample yEnd = std::min<Sample>( n1, y0 + step1 );
        for( Sample x0 = 0; x0 < n0; x0 += step0 )
        {
            const Sample xEnd = std::min<Sample>( n0, x0 + step0 );
            std::vector<Amplitude> tile;
            tile.reserve( size_t( ( xEnd - x0 ) * ( yEnd - y0 ) ) );
            for( Sample y = y0; y < yEnd; ++y )
            {
                const Root::Index rowOff = y * n0;
                for( Sample x = x0; x < xEnd; ++x )
                    tile.push_back( buf[ rowOff + x ] );
            }
            if( tile.size() >= 16 )
                tiles.push_back( std::move( tile ) );
        }
    }

    modelOut = calibrateQuietBlockPool( tiles );
    const Amplitude baseSigma = modelOut.baseSigma;

    sparseProj.assign( 2, SpecNoiseProfile::SparseProjection() );
    axisPlanes.assign( 2, std::vector<Amplitude>() );
    axisPlanes[ 0 ].assign( size_t( n0 ), baseSigma );
    axisPlanes[ 1 ].assign( size_t( n1 ), baseSigma );

    if( baseSigma <= 0.0f )
        return;

    // omitDim = 0: horizontal rows at fixed y in [0..n1-1] (length n0) via segmented lower-quartile
    const Amplitude deadRow = SpecNoiseProfile::elevationDeadzone( baseSigma, n0, modelOut.tailGamma );
    std::vector<Amplitude> lineScratch( static_cast<size_t>( std::max( n0, n1 ) ) );
    for( Sample y = 0; y < n1; ++y )
    {
        const Root::Index rowOff = y * n0;
        for( Sample x = 0; x < n0; ++x )
            lineScratch[ size_t( x ) ] = buf[ rowOff + x ];
        const Amplitude sig = SpecNoiseProfile::computeSegmentedLineSigma( lineScratch.data(), n0, modelOut.madToSigma );
        if( sig > deadRow )
        {
            sparseProj[ 0 ].push_back( std::make_pair( Root::Int64( y ), sig ) );
            axisPlanes[ 1 ][ size_t( y ) ] = sig;
        }
    }

    // omitDim = 1: vertical columns at fixed x in [0..n0-1] (length n1) via segmented lower-quartile
    const Amplitude deadCol = SpecNoiseProfile::elevationDeadzone( baseSigma, n1, modelOut.tailGamma );
    for( Sample x = 0; x < n0; ++x )
    {
        for( Sample y = 0; y < n1; ++y )
            lineScratch[ size_t( y ) ] = buf[ y * n0 + x ];
        const Amplitude sig = SpecNoiseProfile::computeSegmentedLineSigma( lineScratch.data(), n1, modelOut.madToSigma );
        if( sig > deadCol )
        {
            sparseProj[ 1 ].push_back( std::make_pair( Root::Int64( x ), sig ) );
            axisPlanes[ 0 ][ size_t( x ) ] = sig;
        }
    }
}

void buildFull3DProjections( const Spectrum* root,
                             const QuietPoolModel& model,
                             std::vector< std::vector<Amplitude> >& axisPlanes,
                             std::vector<SpecNoiseProfile::SparseProjection>& sparseProj )
{
    const Amplitude baseSigma = model.baseSigma;
    const Sample n0 = root->getScale( 0 ).getSampleCount();
    const Sample n1 = root->getScale( 1 ).getSampleCount();
    const Sample n2 = root->getScale( 2 ).getSampleCount();

    sparseProj.assign( 3, SpecNoiseProfile::SparseProjection() );
    axisPlanes.assign( 3, std::vector<Amplitude>() );
    axisPlanes[ 0 ].assign( size_t( n0 ), baseSigma );
    axisPlanes[ 1 ].assign( size_t( n1 ), baseSigma );
    axisPlanes[ 2 ].assign( size_t( n2 ), baseSigma );

    if( baseSigma <= 0.0f )
        return;

    const Amplitude dead0 = SpecNoiseProfile::elevationDeadzone( baseSigma, n0, model.tailGamma );
    const Amplitude dead1 = SpecNoiseProfile::elevationDeadzone( baseSigma, n1, model.tailGamma );
    const Amplitude dead2 = SpecNoiseProfile::elevationDeadzone( baseSigma, n2, model.tailGamma );
    const Amplitude deadPlane2 = SpecNoiseProfile::elevationDeadzone( baseSigma, std::min<Sample>( n0 * n1, 4096 ), model.tailGamma );

    Rotation rotXY( 2 );
    rotXY[ 0 ] = 0;
    rotXY[ 1 ] = 1;
    Buffer planeBuf;
    std::vector<Amplitude> rowScratch( static_cast<size_t>( n0 ) );
    std::vector<Amplitude> colScratch( static_cast<size_t>( n1 ) );
    std::vector<Amplitude> planeSample;
    planeSample.reserve( 1024 );

    std::vector< std::vector<Amplitude> > colSigmasPerX( static_cast<size_t>( n0 ) );
    std::vector< std::vector<Amplitude> > rowSigmasPerY( static_cast<size_t>( n1 ) );
    for( Sample x = 0; x < n0; ++x )
        colSigmasPerX[ size_t( x ) ].reserve( static_cast<size_t>( n2 ) );
    for( Sample y = 0; y < n1; ++y )
        rowSigmasPerY[ size_t( y ) ].reserve( static_cast<size_t>( n2 ) );

    for( Sample z = 0; z < n2; ++z )
    {
        Root::Cube c( 3 );
        c[ 0 ] = Root::Range( 0, n0 - 1 );
        c[ 1 ] = Root::Range( 0, n1 - 1 );
        c[ 2 ] = Root::Range( z, z );
        root->fillBuffer( planeBuf, rotXY, c );

        planeSample.clear();
        const Sample step = std::max<Sample>( 1, ( n0 * n1 ) / 1024 );
        for( Sample idx = 0; idx < n0 * n1; idx += step )
            planeSample.push_back( planeBuf[ idx ] );
        const Amplitude pSig = SpecNoiseProfile::computeSegmentedLineSigma(
            planeSample.data(), Sample( planeSample.size() ), model.madToSigma );
        if( pSig > deadPlane2 )
            axisPlanes[ 2 ][ size_t( z ) ] = pSig;

        for( Sample y = 0; y < n1; ++y )
        {
            const Root::Index off = y * n0;
            for( Sample x = 0; x < n0; ++x )
                rowScratch[ size_t( x ) ] = planeBuf[ off + x ];
            const Amplitude sig = SpecNoiseProfile::computeSegmentedLineSigma( rowScratch.data(), n0, model.madToSigma );
            rowSigmasPerY[ size_t( y ) ].push_back( sig );
            if( sig > dead0 )
                sparseProj[ 0 ].push_back( std::make_pair( Root::Int64( y ) + Root::Int64( n1 ) * z, sig ) );
        }

        for( Sample x = 0; x < n0; ++x )
        {
            for( Sample y = 0; y < n1; ++y )
                colScratch[ size_t( y ) ] = planeBuf[ y * n0 + x ];
            const Amplitude sig = SpecNoiseProfile::computeSegmentedLineSigma( colScratch.data(), n1, model.madToSigma );
            colSigmasPerX[ size_t( x ) ].push_back( sig );
            if( sig > dead1 )
                sparseProj[ 1 ].push_back( std::make_pair( Root::Int64( x ) + Root::Int64( n0 ) * z, sig ) );
        }
    }

    const Amplitude deadPlane0 = SpecNoiseProfile::elevationDeadzone( baseSigma, std::min<Sample>( n1 * n2, 4096 ), model.tailGamma );
    for( Sample x = 0; x < n0; ++x )
    {
        std::vector<Amplitude>& v = colSigmasPerX[ size_t( x ) ];
        if( !v.empty() )
        {
            const Amplitude q25 = quantileInPlace( v, 0.25 );
            if( q25 > deadPlane0 )
                axisPlanes[ 0 ][ size_t( x ) ] = q25;
        }
    }
    const Amplitude deadPlane1 = SpecNoiseProfile::elevationDeadzone( baseSigma, std::min<Sample>( n0 * n2, 4096 ), model.tailGamma );
    for( Sample y = 0; y < n1; ++y )
    {
        std::vector<Amplitude>& v = rowSigmasPerY[ size_t( y ) ];
        if( !v.empty() )
        {
            const Amplitude q25 = quantileInPlace( v, 0.25 );
            if( q25 > deadPlane1 )
                axisPlanes[ 1 ][ size_t( y ) ] = q25;
        }
    }

    Rotation rot3( 3 );
    rot3[ 0 ] = 0;
    rot3[ 1 ] = 1;
    rot3[ 2 ] = 2;
    Buffer slabBuf;
    std::vector<Amplitude> zScratch( static_cast<size_t>( n2 ) );
    const Sample slabHeight = 16;

    for( Sample y0 = 0; y0 < n1; y0 += slabHeight )
    {
        const Sample y1 = std::min<Sample>( n1 - 1, y0 + slabHeight - 1 );
        const Sample curH = y1 - y0 + 1;
        Root::Cube c( 3 );
        c[ 0 ] = Root::Range( 0, n0 - 1 );
        c[ 1 ] = Root::Range( y0, y1 );
        c[ 2 ] = Root::Range( 0, n2 - 1 );
        root->fillBuffer( slabBuf, rot3, c );

        const Root::Index planeStride = n0 * curH;
        for( Sample dy = 0; dy < curH; ++dy )
        {
            const Sample y = y0 + dy;
            for( Sample x = 0; x < n0; ++x )
            {
                const Root::Index xyOff = dy * n0 + x;
                for( Sample z = 0; z < n2; ++z )
                    zScratch[ size_t( z ) ] = slabBuf[ z * planeStride + xyOff ];
                const Amplitude sig = SpecNoiseProfile::computeSegmentedLineSigma( zScratch.data(), n2, model.madToSigma );
                if( sig > dead2 )
                    sparseProj[ 2 ].push_back( std::make_pair( Root::Int64( x ) + Root::Int64( n0 ) * y, sig ) );
            }
        }
    }

    for( size_t k = 0; k < 3; ++k )
        std::sort( sparseProj[ k ].begin(), sparseProj[ k ].end() );
}

// Multi-probe lower-quartile hyperplane noise detection for large 3D/4D volumes:
// batches each probe as a single 2D strip (32 fillBuffer calls total for 4D instead of 4736!),
// requiring hyperplane-wide noise across >= 75% of distributed probes so localized peaks never elevate a hyperplane.
void sampleHyperplaneProfilesND( const Spectrum* root,
                                 const QuietPoolModel& model,
                                 std::vector< std::vector<Amplitude> >& axisPlanes )
{
    const Amplitude baseSigma = model.baseSigma;
    if( baseSigma <= 0.0f )
        return;
    const Dimension dims = root->getDimCount();
    if( dims < 3 )
        return;

    Root::Extension ext( dims );
    for( Dimension d = 0; d < dims; ++d )
        ext[ d ] = root->getScale( d ).getSampleCount();

    Buffer stripBuf;
    std::vector<Amplitude> segScratch;

    for( Dimension d = 0; d < dims; ++d )
    {
        const Dimension lineDim = ( d == 0 ) ? 1 : 0;
        const Sample segLen = std::min<Sample>( ext[ lineDim ], 32 );
        const Sample axisLen = ext[ d ];
        if( segLen < 8 || axisLen <= 0 )
            continue;

        const Amplitude dead = SpecNoiseProfile::elevationDeadzone( baseSigma, segLen * 8, model.tailGamma );
        const float corr = std::max( 0.68f, 1.0f - 0.95f / std::sqrt( float( segLen ) ) );

        Rotation rot2( 2 );
        rot2[ 0 ] = lineDim;
        rot2[ 1 ] = d;

        std::vector< std::vector<Amplitude> > perSampleProbes( static_cast<size_t>( axisLen ) );
        for( Sample s = 0; s < axisLen; ++s )
            perSampleProbes[ size_t( s ) ].reserve( 8 );

        segScratch.resize( static_cast<size_t>( segLen ) );

        for( int probe = 0; probe < 8; ++probe )
        {
            Root::Cube c( dims );
            int bitIdx = 0;
            for( Dimension j = 0; j < dims; ++j )
            {
                if( j == d )
                {
                    c[ j ] = Root::Range( 0, axisLen - 1 );
                }
                else if( j == lineDim )
                {
                    const Sample start = ( ( probe & 1 ) != 0 && ext[ lineDim ] >= 2 * segLen )
                                             ? ( ext[ lineDim ] - segLen )
                                             : 0;
                    c[ j ] = Root::Range( start, start + segLen - 1 );
                    ++bitIdx;
                }
                else
                {
                    const int sel = ( probe >> bitIdx ) & 1;
                    ++bitIdx;
                    const Sample pos = sel ? ( ( 3 * ext[ j ] ) / 4 ) : ( ext[ j ] / 4 );
                    c[ j ] = Root::Range( pos, pos );
                }
            }
            root->fillBuffer( stripBuf, rot2, c );
            if( stripBuf.getCellCount() != segLen * axisLen )
                continue;

            for( Sample s = 0; s < axisLen; ++s )
            {
                const Root::Index rowOff = s * segLen;
                for( Sample i = 0; i < segLen; ++i )
                    segScratch[ size_t( i ) ] = stripBuf[ rowOff + i ];
                perSampleProbes[ size_t( s ) ].push_back(
                    SpecNoiseProfile::computeRobustSigma( segScratch, 0, model.madToSigma ) );
            }
        }

        for( Sample s = 0; s < axisLen; ++s )
        {
            std::vector<Amplitude>& ps = perSampleProbes[ size_t( s ) ];
            if( ps.size() >= 4 )
            {
                std::sort( ps.begin(), ps.end() );
                const Amplitude qLow = ps[ 1 ] / corr;
                if( qLow > dead )
                    axisPlanes[ size_t( d ) ][ size_t( s ) ] = qLow;
            }
        }
    }
}

std::mutex g_cacheMutex;
std::map<QString, Root::Ref<SpecNoiseProfile> > g_fileProfileCache;
std::map<const Spectrum*, Root::Ref<SpecNoiseProfile> > g_memProfileCache;

} // namespace

SpecNoiseProfile::SpecNoiseProfile()
    : d_baseSigma( 0.0f ),
      d_median( 0.0f ),
      d_madToSigma( kMadToGaussianSigma ),
      d_tailQ998( 0.0f ),
      d_tailGamma( 1.0f ),
      d_hasFullProjections( false )
{
}

Amplitude SpecNoiseProfile::elevationDeadzone( Amplitude baseSigma, Sample lineLength, float tailGamma )
{
    const double effLen = std::max<double>( 16.0, double( lineLength ) );
    const double g = std::max( 1.0, std::min( 2.6, double( tailGamma ) ) );
    // Require sustained >= ~2x noise elevation across >= 80% of segments, accounting for heavy-tail variance
    const double margin = 1.85 + ( 3.5 * g ) / std::sqrt( effLen );
    return Amplitude( double( baseSigma ) * margin );
}

Amplitude SpecNoiseProfile::computeRobustSigma( std::vector<Amplitude>& scratch,
                                                Amplitude* medianOut,
                                                float madToSigma )
{
    const size_t n = scratch.size();
    if( n == 0 )
    {
        if( medianOut )
            *medianOut = 0.0f;
        return 0.0f;
    }

    const size_t mid = n / 2;
    std::nth_element( scratch.begin(), scratch.begin() + ptrdiff_t( mid ), scratch.end() );
    const Amplitude med = scratch[ mid ];
    if( medianOut )
        *medianOut = med;

    for( size_t i = 0; i < n; ++i )
        scratch[ i ] = std::fabs( scratch[ i ] - med );

    std::nth_element( scratch.begin(), scratch.begin() + ptrdiff_t( mid ), scratch.end() );
    const Amplitude mad = scratch[ mid ];
    if( mad > 0.0f )
        return mad * ( ( madToSigma > 0.0f ) ? madToSigma : kMadToGaussianSigma );

    // Fallback for heavily zero-filled or quantized integer data where >50% of entries equal the median
    std::vector<Amplitude> nonZero;
    nonZero.reserve( n );
    for( size_t i = 0; i < n; ++i )
    {
        if( scratch[ i ] > 0.0f )
            nonZero.push_back( scratch[ i ] );
    }
    if( nonZero.empty() )
        return 0.0f;

    const size_t cut = std::max<size_t>( 1, ( nonZero.size() * 68 ) / 100 );
    std::nth_element( nonZero.begin(), nonZero.begin() + ptrdiff_t( cut - 1 ), nonZero.end() );
    double sumSq = 0.0;
    for( size_t i = 0; i < cut; ++i )
        sumSq += double( nonZero[ i ] ) * double( nonZero[ i ] );
    return Amplitude( std::sqrt( sumSq / double( cut ) ) / 0.55 );
}

Amplitude SpecNoiseProfile::computeSegmentedLineSigma( const Amplitude* data,
                                                       Sample len,
                                                       float madToSigma )
{
    if( !data || len <= 0 )
        return 0.0f;
    const float scale = ( madToSigma > 0.0f ) ? madToSigma : kMadToGaussianSigma;

    if( len < 24 )
    {
        std::vector<Amplitude> scratch( data, data + len );
        return computeRobustSigma( scratch, 0, scale );
    }

    const int nSeg = std::max<int>( 4, std::min<int>( 16, len / 16 ) );
    const int segWidth = len / nSeg;
    std::vector<Amplitude> segSigmas( static_cast<size_t>( nSeg ) );
    std::vector<Amplitude> subScratch( static_cast<size_t>( segWidth ) );

    for( int j = 0; j < nSeg; ++j )
    {
        const Amplitude* src = data + j * segWidth;
        std::memcpy( subScratch.data(), src, size_t( segWidth ) * sizeof( Amplitude ) );
        segSigmas[ size_t( j ) ] = computeRobustSigma( subScratch, 0, scale );
    }

    std::sort( segSigmas.begin(), segSigmas.end() );
    const size_t qIdx = static_cast<size_t>( std::max( 1, nSeg / 6 ) ); // ~16-18th percentile of segments
    const float biasCorr = std::max( 0.68f, 1.0f - 0.95f / std::sqrt( float( segWidth ) ) );
    return segSigmas[ qIdx ] / biasCorr;
}

float SpecNoiseProfile::autoMultiplierForSamples( Root::Int64 planeSamples )
{
    const double m = std::max<double>( 512.0, double( planeSamples ) );
    const double p = std::min( 0.02, std::max( 1.0e-7, 32.0 / m ) );
    return float( normInvTwoSided( p ) );
}

float SpecNoiseProfile::tailMultiplierForSamples( Root::Int64 planeSamples ) const
{
    if( d_baseSigma <= 0.0f || d_tailQ998 <= 0.0f )
        return autoMultiplierForSamples( planeSamples );

    const double m = std::max<double>( 512.0, double( planeSamples ) );
    // Target ~32 extreme noise grid cells (~5-8 closed contour rings) across an empty plane of M samples
    const double p = std::min( 0.02, std::max( 1.0e-7, 32.0 / m ) );
    const double zp = normInvTwoSided( p );
    const double gamma = std::max( 1.0, std::min( 2.6, double( d_tailGamma ) ) );
    const double threshold = double( d_tailQ998 ) * std::pow( zp / kNormZ998, gamma );
    return float( std::max( 2.5, threshold / double( d_baseSigma ) ) );
}

Amplitude SpecNoiseProfile::getProjectionSigma( Dimension omitDim, Root::Int64 projLinearIndex ) const
{
    if( omitDim < 0 || size_t( omitDim ) >= d_sparseProj.size() )
        return d_baseSigma;
    const SparseProjection& sp = d_sparseProj[ size_t( omitDim ) ];
    if( sp.empty() )
        return d_baseSigma;
    SparseProjection::const_iterator it = std::lower_bound(
        sp.begin(), sp.end(), std::make_pair( projLinearIndex, Amplitude( -1.0f ) ),
        []( const std::pair<Root::Int64, Amplitude>& a, const std::pair<Root::Int64, Amplitude>& b ) {
            return a.first < b.first;
        } );
    if( it != sp.end() && it->first == projLinearIndex && it->second > d_baseSigma )
        return it->second;
    return d_baseSigma;
}

Amplitude SpecNoiseProfile::getAxisPlaneSigma( Dimension dim, Sample s ) const
{
    if( dim < 0 || size_t( dim ) >= d_axisPlaneSigma.size() )
        return d_baseSigma;
    const std::vector<Amplitude>& vec = d_axisPlaneSigma[ size_t( dim ) ];
    if( s < 0 || size_t( s ) >= vec.size() )
        return d_baseSigma;
    return std::max( d_baseSigma, vec[ size_t( s ) ] );
}

Amplitude SpecNoiseProfile::getLocalSigma( const Root::Point& nativePoint ) const
{
    Amplitude sigma = d_baseSigma;
    const Dimension dims = Dimension( d_ext.size() );
    if( nativePoint.size() != dims )
        return sigma;

    for( Dimension d = 0; d < dims; ++d )
    {
        const Amplitude ps = getAxisPlaneSigma( d, nativePoint[ d ] );
        if( ps > sigma )
            sigma = ps;
        if( size_t( d ) < d_sparseProj.size() && !d_sparseProj[ size_t( d ) ].empty() )
        {
            const Root::Int64 projIdx = projectNativeIndex( d_ext, nativePoint, d );
            const Amplitude ls = getProjectionSigma( d, projIdx );
            if( ls > sigma )
                sigma = ls;
        }
    }
    return sigma;
}

float SpecNoiseProfile::getSignalToNoise( const Root::Point& nativePoint, Amplitude amp ) const
{
    const Amplitude sig = getLocalSigma( nativePoint );
    if( sig <= 0.0f )
        return 0.0f;
    return std::fabs( amp - d_median ) / sig;
}

bool SpecNoiseProfile::loadFromCacheFile( const QString& cachePath, Root::Int64 expectedBytes, qint64 expectedMtime )
{
    if( cachePath.isEmpty() )
        return false;
    QFile f( cachePath );
    if( !f.open( QIODevice::ReadOnly ) )
        return false;

    QDataStream in( &f );
    in.setVersion( QDataStream::Qt_6_0 );
    quint32 magic = 0, ver = 0;
    qint64 bytes = 0, mtime = 0;
    qint32 dims = 0;
    in >> magic >> ver >> bytes >> mtime >> dims;
    if( in.status() != QDataStream::Ok || magic != kCacheMagic || ver != kCacheVersion ||
        bytes != expectedBytes || mtime != expectedMtime || dims <= 0 || dims > 8 )
        return false;

    d_ext.assign( dims, 0 );
    for( int d = 0; d < dims; ++d )
    {
        qint32 sz = 0;
        in >> sz;
        d_ext[ d ] = sz;
    }

    float baseSig = 0.0f, med = 0.0f, madScale = kMadToGaussianSigma, q998 = 0.0f, gamma = 1.0f;
    bool fullProj = false;
    in >> baseSig >> med >> madScale >> q998 >> gamma >> fullProj;
    d_baseSigma = baseSig;
    d_median = med;
    d_madToSigma = ( madScale > 0.5f ) ? madScale : kMadToGaussianSigma;
    d_tailQ998 = q998;
    d_tailGamma = std::max( 1.0f, std::min( 2.6f, gamma ) );
    d_hasFullProjections = fullProj;

    d_axisPlaneSigma.assign( size_t( dims ), std::vector<Amplitude>() );
    for( int d = 0; d < dims; ++d )
    {
        quint32 len = 0;
        in >> len;
        if( len > 10000000u )
            return false;
        d_axisPlaneSigma[ size_t( d ) ].resize( len );
        for( quint32 i = 0; i < len; ++i )
        {
            float v = 0.0f;
            in >> v;
            d_axisPlaneSigma[ size_t( d ) ][ i ] = v;
        }
    }

    d_sparseProj.assign( size_t( dims ), SparseProjection() );
    for( int d = 0; d < dims; ++d )
    {
        quint32 count = 0;
        in >> count;
        if( count > 50000000u )
            return false;
        d_sparseProj[ size_t( d ) ].resize( count );
        for( quint32 i = 0; i < count; ++i )
        {
            qint64 idx = 0;
            float v = 0.0f;
            in >> idx >> v;
            d_sparseProj[ size_t( d ) ][ i ] = std::make_pair( Root::Int64( idx ), Amplitude( v ) );
        }
    }
    return in.status() == QDataStream::Ok && d_baseSigma > 0.0f;
}

bool SpecNoiseProfile::saveToCacheFile( const QString& cachePath, Root::Int64 expectedBytes, qint64 expectedMtime ) const
{
    if( cachePath.isEmpty() || d_baseSigma <= 0.0f )
        return false;
    QSaveFile f( cachePath );
    if( !f.open( QIODevice::WriteOnly ) )
        return false;

    QDataStream out( &f );
    out.setVersion( QDataStream::Qt_6_0 );
    const qint32 dims = qint32( d_ext.size() );
    out << kCacheMagic << kCacheVersion << qint64( expectedBytes ) << qint64( expectedMtime ) << dims;
    for( int d = 0; d < dims; ++d )
        out << qint32( d_ext[ d ] );
    out << float( d_baseSigma )
        << float( d_median )
        << float( d_madToSigma )
        << float( d_tailQ998 )
        << float( d_tailGamma )
        << d_hasFullProjections;

    for( int d = 0; d < dims; ++d )
    {
        const std::vector<Amplitude>& vec = ( size_t( d ) < d_axisPlaneSigma.size() )
                                                ? d_axisPlaneSigma[ size_t( d ) ]
                                                : std::vector<Amplitude>();
        out << quint32( vec.size() );
        for( size_t i = 0; i < vec.size(); ++i )
            out << float( vec[ i ] );
    }
    for( int d = 0; d < dims; ++d )
    {
        const SparseProjection& sp = ( size_t( d ) < d_sparseProj.size() )
                                         ? d_sparseProj[ size_t( d ) ]
                                         : SparseProjection();
        out << quint32( sp.size() );
        for( size_t i = 0; i < sp.size(); ++i )
            out << qint64( sp[ i ].first ) << float( sp[ i ].second );
    }
    return f.commit();
}

Root::Ref<SpecNoiseProfile> SpecNoiseManager::getProfile( const Spectrum* spec, Amplitude* ampFactorOut )
{
    if( ampFactorOut )
        *ampFactorOut = 1.0f;
    if( !spec || spec->isDummy() || spec->getDimCount() < 1 )
        return nullptr;

    const UnwrappedSpecInfo info = unwrapSpectrumChain( spec );
    if( !info.root )
        return nullptr;
    if( ampFactorOut )
        *ampFactorOut = info.ampFactor;

    const Spectrum* root = info.root;
    {
        std::lock_guard<std::mutex> lock( g_cacheMutex );
        auto it = g_memProfileCache.find( root );
        if( it != g_memProfileCache.end() )
            return it->second;
    }

    Root::Int64 fileBytes = 0;
    qint64 fileMtime = 0;
    const QString cacheFile = buildCacheFilePath( root, &fileBytes, &fileMtime );

    {
        std::lock_guard<std::mutex> lock( g_cacheMutex );
        if( !cacheFile.isEmpty() )
        {
            auto it = g_fileProfileCache.find( cacheFile );
            if( it != g_fileProfileCache.end() )
            {
                g_memProfileCache[ root ] = it->second;
                return it->second;
            }
        }
    }

    Root::Ref<SpecNoiseProfile> prof = new SpecNoiseProfile();
    if( !cacheFile.isEmpty() && prof->loadFromCacheFile( cacheFile, fileBytes, fileMtime ) )
    {
        std::lock_guard<std::mutex> lock( g_cacheMutex );
        g_fileProfileCache[ cacheFile ] = prof;
        g_memProfileCache[ root ] = prof;
        return prof;
    }

    const Dimension dims = root->getDimCount();
    prof->d_ext.assign( dims, 0 );
    Root::Int64 totalCells = 1;
    for( Dimension d = 0; d < dims; ++d )
    {
        prof->d_ext[ d ] = root->getScale( d ).getSampleCount();
        totalCells *= Root::Int64( std::max<Sample>( 1, prof->d_ext[ d ] ) );
    }

    root->open();
    try
    {
        QuietPoolModel model;
        if( dims == 2 && totalCells <= 32000000LL )
        {
            buildFull2DProjections( root, model, prof->d_axisPlaneSigma, prof->d_sparseProj );
            prof->d_hasFullProjections = true;
        }
        else if( dims == 3 && totalCells <= 16000000LL )
        {
            model = computeStratifiedBaseNoise( root, prof->d_axisPlaneSigma );
            buildFull3DProjections( root, model, prof->d_axisPlaneSigma, prof->d_sparseProj );
            prof->d_hasFullProjections = true;
        }
        else
        {
            model = computeStratifiedBaseNoise( root, prof->d_axisPlaneSigma );
            prof->d_sparseProj.assign( size_t( dims ), SpecNoiseProfile::SparseProjection() );
            sampleHyperplaneProfilesND( root, model, prof->d_axisPlaneSigma );
            prof->d_hasFullProjections = ( dims == 1 );
        }
        prof->d_baseSigma = model.baseSigma;
        prof->d_median = model.median;
        prof->d_madToSigma = model.madToSigma;
        prof->d_tailQ998 = model.tailQ998;
        prof->d_tailGamma = model.tailGamma;
    }
    catch( ... )
    {
    }
    root->close();

    if( !cacheFile.isEmpty() && prof->d_baseSigma > 0.0f )
        (void)prof->saveToCacheFile( cacheFile, fileBytes, fileMtime );

    {
        std::lock_guard<std::mutex> lock( g_cacheMutex );
        if( !cacheFile.isEmpty() )
            g_fileProfileCache[ cacheFile ] = prof;
        if( prof->d_baseSigma > 0.0f )
            g_memProfileCache[ root ] = prof;
    }
    return prof;
}

Amplitude SpecNoiseManager::estimateAutoBaseThreshold( const Spectrum* spec,
                                                       Root::Int64 planeSamples,
                                                       Amplitude* baseSigmaOut )
{
    Amplitude factor = 1.0f;
    Root::Ref<SpecNoiseProfile> prof = getProfile( spec, &factor );
    const Amplitude sigma = ( prof && prof->getBaseSigma() > 0.0f ) ? ( prof->getBaseSigma() * factor ) : 0.0f;
    if( baseSigmaOut )
        *baseSigmaOut = sigma;
    if( !prof || sigma <= 0.0f )
        return 0.0f;
    return prof->tailMultiplierForSamples( planeSamples ) * sigma;
}

PlaneNoiseGrid2D SpecNoiseManager::evaluatePlaneNoise( const Spectrum* viewSpec,
                                                       const Buffer& planeBuffer,
                                                       Root::Int64 refPlaneSamples,
                                                       float gain )
{
    PlaneNoiseGrid2D grid;
    if( planeBuffer.getDimCount() != 2 )
        return grid;

    const int nx = planeBuffer.getExtension()[ DimX ];
    const int ny = planeBuffer.getExtension()[ DimY ];
    grid.nx = nx;
    grid.ny = ny;
    if( nx <= 0 || ny <= 0 )
        return grid;

    const Root::Int64 effSamples = ( refPlaneSamples > 0 ) ? refPlaneSamples : Root::Int64( nx ) * Root::Int64( ny );
    const float effGain = ( gain > 0.0f ) ? gain : 1.0f;

    Amplitude ampFactor = 1.0f;
    Root::Ref<SpecNoiseProfile> prof;
    UnwrappedSpecInfo uw;
    if( viewSpec )
    {
        uw = unwrapSpectrumChain( viewSpec );
        prof = getProfile( viewSpec, &ampFactor );
    }

    float madScale = kMadToGaussianSigma;
    float tailGamma = 1.0f;
    if( prof && prof->getBaseSigma() > 0.0f )
    {
        grid.baseSigma = prof->getBaseSigma() * ampFactor;
        grid.kFactor = prof->tailMultiplierForSamples( effSamples ) * effGain;
        madScale = prof->getMadToSigma();
        tailGamma = prof->getTailGamma();
    }
    else
    {
        // Fallback: calibrate directly from 2D buffer tiles
        const int div = ( nx * ny <= 65536 ) ? 8 : 16;
        const int sx = std::max( 8, nx / div );
        const int sy = std::max( 8, ny / div );
        std::vector< std::vector<Amplitude> > tiles;
        for( int y0 = 0; y0 < ny; y0 += sy )
        {
            const int yEnd = std::min( ny, y0 + sy );
            for( int x0 = 0; x0 < nx; x0 += sx )
            {
                const int xEnd = std::min( nx, x0 + sx );
                std::vector<Amplitude> t;
                t.reserve( size_t( ( xEnd - x0 ) * ( yEnd - y0 ) ) );
                for( int y = y0; y < yEnd; ++y )
                    for( int x = x0; x < xEnd; ++x )
                        t.push_back( planeBuffer[ y * nx + x ] );
                if( t.size() >= 16 )
                    tiles.push_back( std::move( t ) );
            }
        }
        const QuietPoolModel fb = calibrateQuietBlockPool( tiles );
        grid.baseSigma = fb.baseSigma;
        madScale = fb.madToSigma;
        tailGamma = fb.tailGamma;
        if( fb.baseSigma > 0.0f && fb.tailQ998 > 0.0f )
        {
            const double p = std::min( 0.02, std::max( 1.0e-7, 32.0 / std::max( 512.0, double( effSamples ) ) ) );
            const double zp = normInvTwoSided( p );
            const double th = double( fb.tailQ998 ) * std::pow( zp / kNormZ998, double( fb.tailGamma ) );
            grid.kFactor = float( std::max( 2.5, th / double( fb.baseSigma ) ) ) * effGain;
        }
        else
        {
            grid.kFactor = SpecNoiseProfile::autoMultiplierForSamples( effSamples ) * effGain;
        }
    }

    grid.baseThreshold = grid.kFactor * grid.baseSigma;
    grid.orthoSigma = grid.baseSigma;
    grid.orthoThreshold = grid.baseThreshold;
    grid.colThreshold.assign( size_t( nx ), grid.baseThreshold );
    grid.rowThreshold.assign( size_t( ny ), grid.baseThreshold );

    if( grid.baseSigma <= 0.0f )
        return grid;

    // 1) Incorporate orthogonal hyperplane noise (for 3D/4D views at fixed orthogonal coordinates)
    if( prof && uw.root && uw.viewToRoot.size() == 2 )
    {
        const Dimension rootDims = uw.root->getDimCount();
        for( Dimension rd = 0; rd < rootDims; ++rd )
        {
            if( !uw.isViewRootDim[ size_t( rd ) ] )
            {
                const Amplitude ps = prof->getAxisPlaneSigma( rd, uw.fixedRootSamples[ rd ] ) * ampFactor;
                if( ps > grid.orthoSigma )
                    grid.orthoSigma = ps;
            }
        }
        grid.orthoThreshold = grid.kFactor * grid.orthoSigma;
        if( grid.orthoThreshold > grid.baseThreshold * 1.01f )
            grid.hasElevated = true;

        const Dimension rx = uw.viewToRoot[ DimX ];
        const Dimension ry = uw.viewToRoot[ DimY ];
        const Scale& rootScaleX = uw.root->getScale( rx );
        const Scale& rootScaleY = uw.root->getScale( ry );
        const Scale& bufScaleX = planeBuffer.getScale( DimX );
        const Scale& bufScaleY = planeBuffer.getScale( DimY );

        Root::Point pt = uw.fixedRootSamples;
        if( prof->hasFullProjections() )
        {
            for( int col = 0; col < nx; ++col )
            {
                const PPM ppmX = bufScaleX.getFreq( col );
                const Sample srx = std::max<Sample>( 0, std::min<Sample>( rootScaleX.getSampleCount() - 1, rootScaleX.getIndex( ppmX ) ) );
                pt[ rx ] = srx;
                Amplitude sig = std::max( grid.baseSigma, prof->getAxisPlaneSigma( rx, srx ) * ampFactor );
                const Root::Int64 pIdx = projectNativeIndex( prof->getExtension(), pt, ry );
                sig = std::max( sig, prof->getProjectionSigma( ry, pIdx ) * ampFactor );
                const Amplitude th = grid.kFactor * sig;
                if( th > grid.colThreshold[ size_t( col ) ] )
                {
                    grid.colThreshold[ size_t( col ) ] = th;
                    grid.hasElevated = true;
                }
            }
            for( int row = 0; row < ny; ++row )
            {
                const PPM ppmY = bufScaleY.getFreq( row );
                const Sample sry = std::max<Sample>( 0, std::min<Sample>( rootScaleY.getSampleCount() - 1, rootScaleY.getIndex( ppmY ) ) );
                pt[ ry ] = sry;
                Amplitude sig = std::max( grid.baseSigma, prof->getAxisPlaneSigma( ry, sry ) * ampFactor );
                const Root::Int64 pIdx = projectNativeIndex( prof->getExtension(), pt, rx );
                sig = std::max( sig, prof->getProjectionSigma( rx, pIdx ) * ampFactor );
                const Amplitude th = grid.kFactor * sig;
                if( th > grid.rowThreshold[ size_t( row ) ] )
                {
                    grid.rowThreshold[ size_t( row ) ] = th;
                    grid.hasElevated = true;
                }
            }
        }
    }

    // 2) Segmented in-buffer row & column t1-band detection (for 4D Ortho planes, MemSpectrum, etc.)
    // Note: when full root 2D/3D projections exist, rely on the full-axis projections even when zoomed in,
    // because a zoomed sub-window centered on a dense peak cluster does not span the full indirect axis!
    const bool coveredByFullRootProjections = ( prof && prof->hasFullProjections() && uw.root &&
                                                uw.viewToRoot.size() == 2 );
    if( !coveredByFullRootProjections && nx >= 32 && ny >= 32 )
    {
        const Amplitude deadRow = SpecNoiseProfile::elevationDeadzone( grid.baseSigma, nx, tailGamma );
        std::vector<Amplitude> lineScratch( static_cast<size_t>( std::max( nx, ny ) ) );
        for( int row = 0; row < ny; ++row )
        {
            const int off = row * nx;
            for( int col = 0; col < nx; ++col )
                lineScratch[ size_t( col ) ] = planeBuffer[ off + col ];
            const Amplitude sig = SpecNoiseProfile::computeSegmentedLineSigma( lineScratch.data(), nx, madScale );
            if( sig > deadRow )
            {
                const Amplitude th = grid.kFactor * sig;
                if( th > grid.rowThreshold[ size_t( row ) ] )
                {
                    grid.rowThreshold[ size_t( row ) ] = th;
                    grid.hasElevated = true;
                }
            }
        }

        const Amplitude deadCol = SpecNoiseProfile::elevationDeadzone( grid.baseSigma, ny, tailGamma );
        for( int col = 0; col < nx; ++col )
        {
            for( int row = 0; row < ny; ++row )
                lineScratch[ size_t( row ) ] = planeBuffer[ row * nx + col ];
            const Amplitude sig = SpecNoiseProfile::computeSegmentedLineSigma( lineScratch.data(), ny, madScale );
            if( sig > deadCol )
            {
                const Amplitude th = grid.kFactor * sig;
                if( th > grid.colThreshold[ size_t( col ) ] )
                {
                    grid.colThreshold[ size_t( col ) ] = th;
                    grid.hasElevated = true;
                }
            }
        }
    }

    return grid;
}

SliceNoise1D SpecNoiseManager::evaluateSliceNoise( const Spectrum* sliceSpec,
                                                   const Buffer& sliceBuffer,
                                                   Root::Int64 refPlaneSamples,
                                                   float gain )
{
    SliceNoise1D res;
    const int n = sliceBuffer.getCellCount();
    if( n <= 0 || sliceBuffer.getDimCount() != 1 )
        return res;

    Amplitude ampFactor = 1.0f;
    Root::Ref<SpecNoiseProfile> prof;
    UnwrappedSpecInfo uw;
    if( sliceSpec )
    {
        uw = unwrapSpectrumChain( sliceSpec );
        prof = getProfile( sliceSpec, &ampFactor );
    }

    const Root::Int64 effSamples = ( refPlaneSamples > 0 )
                                       ? refPlaneSamples
                                       : inferParentPlaneSamples( sliceSpec, n, uw );
    const float effGain = ( gain > 0.0f ) ? gain : 1.0f;

    float madScale = kMadToGaussianSigma;
    float tailGamma = 1.0f;
    if( prof && prof->getBaseSigma() > 0.0f )
    {
        res.baseSigma = prof->getBaseSigma() * ampFactor;
        res.kFactor = prof->tailMultiplierForSamples( effSamples ) * effGain;
        madScale = prof->getMadToSigma();
        tailGamma = prof->getTailGamma();
    }
    else
    {
        std::vector<Amplitude> scratch( static_cast<size_t>( n ) );
        for( int i = 0; i < n; ++i )
            scratch[ size_t( i ) ] = sliceBuffer.getAt( i );
        res.baseSigma = SpecNoiseProfile::computeSegmentedLineSigma( scratch.data(), n, kMadToGaussianSigma );
        res.kFactor = SpecNoiseProfile::autoMultiplierForSamples( effSamples ) * effGain;
    }

    res.baseThreshold = res.kFactor * res.baseSigma;
    res.threshold.assign( size_t( n ), res.baseThreshold );
    if( res.baseSigma <= 0.0f )
        return res;

    // Check if this entire 1D slice runs along a continuous t1-noise ridge (only when unzoomed or >= 64 samples,
    // and only if not already modeled by full 2D/3D root projections, so zooming into a crowded peak band never elevates!)
    Amplitude sliceLineSigma = res.baseSigma;
    const bool hasRootProj = ( prof && prof->hasFullProjections() && uw.root && uw.root->getDimCount() >= 2 );
    if( !hasRootProj && n >= 48 )
    {
        std::vector<Amplitude> scratch( static_cast<size_t>( n ) );
        for( int i = 0; i < n; ++i )
            scratch[ size_t( i ) ] = sliceBuffer.getAt( i );
        const Amplitude s = SpecNoiseProfile::computeSegmentedLineSigma( scratch.data(), n, madScale );
        if( s > SpecNoiseProfile::elevationDeadzone( res.baseSigma, n, tailGamma ) )
            sliceLineSigma = s;
    }

    if( prof && uw.root && uw.viewToRoot.size() == 1 )
    {
        const Dimension rAxis = uw.viewToRoot[ 0 ];
        const Scale& rootScale = uw.root->getScale( rAxis );
        const Scale& bufScale = sliceBuffer.getScale( 0 );
        Root::Point pt = uw.fixedRootSamples;

        for( int i = 0; i < n; ++i )
        {
            const PPM ppm = bufScale.getFreq( i );
            const Sample sr = std::max<Sample>( 0, std::min<Sample>( rootScale.getSampleCount() - 1, rootScale.getIndex( ppm ) ) );
            pt[ rAxis ] = sr;
            const Amplitude locSig = std::max( sliceLineSigma, prof->getLocalSigma( pt ) * ampFactor );
            const Amplitude th = res.kFactor * locSig;
            res.threshold[ size_t( i ) ] = th;
            if( th > res.baseThreshold * 1.01f )
                res.hasElevated = true;
        }
    }
    else if( sliceLineSigma > res.baseSigma )
    {
        const Amplitude th = res.kFactor * sliceLineSigma;
        std::fill( res.threshold.begin(), res.threshold.end(), th );
        res.hasElevated = true;
    }

    return res;
}

Amplitude SpecNoiseManager::getLocalSigmaPpm( const Spectrum* viewSpec, const PpmPoint& pt )
{
    if( !viewSpec || pt.size() != viewSpec->getDimCount() )
        return 0.0f;
    Amplitude ampFactor = 1.0f;
    const UnwrappedSpecInfo uw = unwrapSpectrumChain( viewSpec );
    Root::Ref<SpecNoiseProfile> prof = getProfile( viewSpec, &ampFactor );
    if( !prof || !uw.root )
        return 0.0f;

    Root::Point nativePt = uw.fixedRootSamples;
    for( size_t v = 0; v < uw.viewToRoot.size(); ++v )
    {
        const Dimension rd = uw.viewToRoot[ v ];
        const Scale& sc = uw.root->getScale( rd );
        const Sample s = std::max<Sample>( 0, std::min<Sample>( sc.getSampleCount() - 1, sc.getIndex( pt[ Dimension( v ) ] ) ) );
        nativePt[ rd ] = s;
    }
    return prof->getLocalSigma( nativePt ) * ampFactor;
}

void SpecNoiseManager::clearMemoryCache()
{
    std::lock_guard<std::mutex> lock( g_cacheMutex );
    g_fileProfileCache.clear();
    g_memProfileCache.clear();
}
