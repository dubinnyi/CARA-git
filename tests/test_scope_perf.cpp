#include <QtTest/QtTest>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QTemporaryDir>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <vector>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <Root/Agent.h>
#include <Root/Application.h>
#include <Lexi/GlyphWidget.h>
#include <Lexi/Viewport.h>
#include <Script/Engine.h>

#include <Spec/Buffer.h>
#include <Spec/BrukerSpectrum.h>
#include <Spec/CaraSpectrum.h>
#include <Spec/Factory.h>
#include <Spec/FileSpectrum.h>
#include <Spec/PointMdl.h>
#include <Spec/Project.h>
#include <Spec/Repository.h>
#include <Spec/Residue.h>
#include <Spec/SpecProjector.h>
#include <Spec/SpectrumPeer.h>
#include <Spec/SpinSystem.h>
#include <Spec/TransposedTileSpec.h>
#include <Spec/MemSpectrum.h>
#include <Spec/SpecNoise.h>
#include <SpecView3/ContourParamDlg.h>
#include <SpecView3/SliceView3.h>
#include <Dlg.h>
#include <QAbstractButton>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <random>

#include <SpecView/ViewAreaMdl.h>
#include <SpecView3/ContourView3.h>
#include <SpecView3/PlaneGrid.h>
#include <SpecView3/SpecViewer3.h>
#include <SpecView3/ViewAreaMdl3.h>

#include <FourDScope3.h>
#include <PolyScope3.h>

using namespace Spec;

namespace
{

struct ProcIoSnapshot
{
    qint64 rchar = 0;
    qint64 syscr = 0;
    qint64 readBytes = 0;
};

ProcIoSnapshot readProcIo()
{
    ProcIoSnapshot snap;
    QFile f( "/proc/self/io" );
    if( !f.open( QIODevice::ReadOnly | QIODevice::Text ) )
        return snap;
    const QByteArray data = f.readAll();
    const QList<QByteArray> lines = data.split( '\n' );
    for( const QByteArray& line : lines )
    {
        if( line.startsWith( "rchar:" ) )
            snap.rchar = line.mid( 6 ).trimmed().toLongLong();
        else if( line.startsWith( "syscr:" ) )
            snap.syscr = line.mid( 6 ).trimmed().toLongLong();
        else if( line.startsWith( "read_bytes:" ) )
            snap.readBytes = line.mid( 11 ).trimmed().toLongLong();
    }
    return snap;
}

qint64 readVmRssKb()
{
    QFile f( "/proc/self/status" );
    if( !f.open( QIODevice::ReadOnly | QIODevice::Text ) )
        return 0;
    const QList<QByteArray> lines = f.readAll().split( '\n' );
    for( const QByteArray& line : lines )
    {
        if( line.startsWith( "VmRSS:" ) )
        {
            QByteArray rest = line.mid( 6 ).trimmed();
            const int sp = rest.indexOf( ' ' );
            if( sp > 0 )
                rest = rest.left( sp );
            return rest.toLongLong();
        }
    }
    return 0;
}

int countOpenFds()
{
    QDir fdDir( "/proc/self/fd" );
    if( !fdDir.exists() )
        return -1;
    return fdDir.entryList( QDir::NoDotAndDotDot | QDir::System | QDir::Hidden | QDir::Files | QDir::Dirs ).size();
}

int countNonBlackPixels( const QImage& img )
{
    int nonBlack = 0;
    for( int y = 0; y < img.height(); ++y )
    {
        for( int x = 0; x < img.width(); ++x )
        {
            const QRgb px = img.pixel( x, y );
            if( qRed( px ) > 8 || qGreen( px ) > 8 || qBlue( px ) > 8 )
                ++nonBlack;
        }
    }
    return nonBlack;
}

double percentile( std::vector<double> vals, double p )
{
    if( vals.empty() )
        return 0.0;
    std::sort( vals.begin(), vals.end() );
    const double idx = ( p / 100.0 ) * double( vals.size() - 1 );
    const size_t lo = size_t( std::floor( idx ) );
    const size_t hi = size_t( std::ceil( idx ) );
    const double frac = idx - double( lo );
    return vals[ lo ] * ( 1.0 - frac ) + vals[ hi ] * frac;
}

double meanOf( const std::vector<double>& vals )
{
    if( vals.empty() )
        return 0.0;
    return std::accumulate( vals.begin(), vals.end(), 0.0 ) / double( vals.size() );
}

// Decorator around Spectrum that records every open/close/fillBuffer/getAt call
class IoTracingSpectrum : public Spectrum
{
public:
    struct FillRecord
    {
        int targetDims = 0;
        Root::Index cells = 0;
        QString shape;
        double ms = 0.0;
    };

    explicit IoTracingSpectrum( Spectrum* inner ) : d_inner( inner ) {}

    void resetStats() const
    {
        d_opens = 0;
        d_closes = 0;
        d_getAts = 0;
        d_fills.clear();
    }

    Dimension getDimCount() const override { return d_inner->getDimCount(); }
    const char* getFilePath() const override { return d_inner->getFilePath(); }
    const char* getName() const override { return d_inner->getName(); }
    const Scale& getScale( Dimension d ) const override { return d_inner->getScale( d ); }
    void adjustScale( Dimension d, PPM off ) override { d_inner->adjustScale( d, off ); }
    void setFolding( Dimension d, Scale::Folding f ) override { d_inner->setFolding( d, f ); }
    const char* getLabel( Dimension d ) const override { return d_inner->getLabel( d ); }
    SpectrumType* getType() const override { return d_inner->getType(); }
    Root::Index getId() const override { return d_inner->getId(); }
    MHz getRfFreq( Dimension d ) const override { return d_inner->getRfFreq( d ); }
    Levels getLevels( bool force = false ) const override { return d_inner->getLevels( force ); }
    Amplitude getThreshold() const override { return d_inner->getThreshold(); }
    void setThreshold( Amplitude a ) override { d_inner->setThreshold( a ); }
    PPM getPeakWidth( Dimension d ) const override { return d_inner->getPeakWidth( d ); }
    bool setPeakWidth( Dimension d, PPM w ) override { return d_inner->setPeakWidth( d, w ); }
    BioSample* getSample() const override { return d_inner->getSample(); }
    bool canDownsize() const override { return d_inner->canDownsize(); }
    Dimension mapToType( Dimension d ) const override { return d_inner->mapToType( d ); }

    int open() const override
    {
        ++d_opens;
        return d_inner->open();
    }

    int close() const override
    {
        ++d_closes;
        return d_inner->close();
    }

    void fillBuffer( Buffer& buf, const Rotation& dims, const Root::Cube& cube,
                     const Root::Point& ns = Root::Point() ) const override
    {
        QElapsedTimer t;
        t.start();
        d_inner->fillBuffer( buf, dims, cube, ns );
        const double elapsedMs = double( t.nsecsElapsed() ) / 1.0e6;

        FillRecord rec;
        rec.targetDims = dims.size();
        rec.cells = buf.getCellCount();
        QStringList parts;
        for( int d = 0; d < buf.getDimCount(); ++d )
            parts << QString::number( buf.getExtension()[ d ] );
        rec.shape = parts.join( "x" );
        rec.ms = elapsedMs;
        d_fills.push_back( rec );
    }

    Amplitude getAt( const Point& p ) const override
    {
        ++d_getAts;
        return d_inner->getAt( p );
    }

    Amplitude getAt( const PpmPoint& p, bool fold = false, bool range = false ) const override
    {
        ++d_getAts;
        return d_inner->getAt( p, fold, range );
    }

    Root::Ref<Spectrum> d_inner;
    mutable int d_opens = 0;
    mutable int d_closes = 0;
    mutable int d_getAts = 0;
    mutable std::vector<FillRecord> d_fills;
};

class TestableFourDScope3 : public FourDScope3
{
public:
    TestableFourDScope3( Root::Agent* sup, Spectrum* spec, Project* pro )
        : FourDScope3( sup, spec, pro )
    {
    }

    PlaneGrid* planeGrid() const { return d_plane; }
    PlaneGrid* orthoGrid() const { return d_ortho; }
    PointMdl* pointMdl() const { return d_pointMdl; }
    Spectrum* spec2D() const { return d_spec2D; }
    Spectrum* spec4D() const { return d_spec4D; }
    SpinPointSpace* src2D() const { return d_src2D; }
    SpinPointSpace* src4D() const { return d_src4D; }
    size_t backwardSize() const { return d_backward.size(); }

    void attachSpec4D( Spectrum* s ) { setSpec4D( s ); }
    void attachSpec2D( Spectrum* s ) { setSpec2D( s ); }
    void invokeSetCursor( const PpmPoint& p ) { setCursor( p ); }
    void invokeGotoTuple( SpinSystem* sys, Spin* spin, Spin* link, bool twoD )
    {
        gotoTuple( sys, spin, link, twoD );
    }
};

class TestablePolyScope3 : public PolyScope3
{
public:
    TestablePolyScope3( Root::Agent* sup, Spectrum* spec, Project* pro )
        : PolyScope3( sup, spec, pro )
    {
    }

    Lexi::GlyphWidget* glyphWidget() const { return d_widget; }
    SpecViewer* planeViewer() const { return d_plane.d_viewer; }
    SpecViewer* stripViewer( Dimension d ) const { return d_strips[ d ].d_viewer; }
    const PpmPoint& cursor() const { return d_cursor; }
    size_t backwardSize() const { return d_backward.size(); }

    void attachSpec3D( Spectrum* s ) { setSpec3D( s ); }
};

// Raw synthetic spectra sharing an identical float32 data file to benchmark
// FileSpectrum (linear) vs TileSpectrum (Bruker/XEASY/Felix) vs TransposedTileSpec (UCSF Sparky)
class RawLinearSpectrum : public FileSpectrum
{
public:
    RawLinearSpectrum( const QByteArray& path, const ScaleVector& scales )
    {
        d_specFile = path;
        d_word = 4;
        d_off = 0;
        d_scales = scales;
        init();
    }
protected:
    Amplitude convert( const Root::Byte* data ) const override
    {
        float v = 0.0f;
        std::memcpy( &v, data, 4 );
        return v;
    }
};

class RawTileSpectrum : public TileSpectrum
{
public:
    RawTileSpectrum( const QByteArray& path, const ScaleVector& scales, const Root::Extension& tileSize )
    {
        d_specFile = path;
        d_word = 4;
        d_off = 0;
        d_scales = scales;
        d_tileSize = tileSize;
        d_tileCount.assign( scales.size(), 0 );
        for( Dimension d = 0; d < scales.size(); ++d )
            d_tileCount[ d ] = scales[ d ].getSampleCount() / tileSize[ d ];
        adjustNumOfSamples();
        init();
    }
protected:
    Amplitude convert( const Root::Byte* data ) const override
    {
        float v = 0.0f;
        std::memcpy( &v, data, 4 );
        return v;
    }
};

class RawTransposedTileSpectrum : public TransposedTileSpec
{
public:
    RawTransposedTileSpectrum( const QByteArray& path, const ScaleVector& scales, const Root::Extension& tileSize )
    {
        d_specFile = path;
        d_word = 4;
        d_off = 0;
        d_scales = scales;
        d_tileSize = tileSize;
        d_tileCount.assign( scales.size(), 0 );
        for( Dimension d = 0; d < scales.size(); ++d )
            d_tileCount[ d ] = scales[ d ].getSampleCount() / tileSize[ d ];
        adjustNumOfSamples();
        init();
    }
protected:
    Amplitude convert( const Root::Byte* data ) const override
    {
        float v = 0.0f;
        std::memcpy( &v, data, 4 );
        return v;
    }
};

struct AmidePeakEntry
{
    QString label;
    SpinSystem* sys = nullptr;
    Spin* spinH = nullptr;
    Spin* spinN = nullptr;
    PPM hn = 0.0;
    PPM n = 0.0;
};

QString resolveUbiquitinCaraPath()
{
    const QByteArray envPath = qgetenv( "CARA_UBIQUITIN_REPO" );
    if( !envPath.isEmpty() && QFileInfo::exists( QString::fromLocal8Bit( envPath ) ) )
        return QString::fromLocal8Bit( envPath );

    const QStringList candidates = {
        "/home/maxim/AI/Cara/Example-projects/ubiquitin_4D/ubiquitin4D_v002.cara",
        "/home/maxim/AI/Cara/Example-projects/ubiquitin_4D/ubiquitin4D.cara"
    };
    for( const QString& c : candidates )
    {
        if( QFileInfo::exists( c ) )
            return c;
    }
    return QString();
}

std::vector<AmidePeakEntry> collectAssignedAmidePeaks( Project* pro, Spectrum* spec2D )
{
    std::vector<AmidePeakEntry> out;
    const SpinBase::SpinSystemMap& systems = pro->getSpins()->getSystems();
    for( SpinBase::SpinSystemMap::const_iterator it = systems.begin(); it != systems.end(); ++it )
    {
        SpinSystem* sys = it->second;
        if( !sys )
            continue;
        Spin* hSpin = nullptr;
        Spin* nSpin = nullptr;
        const SpinSystem::Spins& spins = sys->getSpins();
        for( SpinSystem::Spins::const_iterator sit = spins.begin(); sit != spins.end(); ++sit )
        {
            Spin* s = *sit;
            if( !s )
                continue;
            const QByteArray lbl = s->getLabel().getTag().data();
            if( s->getAtom() == AtomType::H1 && ( lbl == "H" || lbl == "HN" ) )
                hSpin = s;
            else if( s->getAtom() == AtomType::N15 && ( lbl == "N" || lbl == "NH" ) )
                nSpin = s;
        }
        if( hSpin && nSpin )
        {
            AmidePeakEntry e;
            e.sys = sys;
            e.spinH = hSpin;
            e.spinN = nSpin;
            e.hn = hSpin->getShift( spec2D );
            e.n = nSpin->getShift( spec2D );
            if( sys->getAssig() )
            {
                e.label = QString( "%1%2" )
                              .arg( QString::fromLatin1( sys->getAssig()->getType()->getLetter().data() ) )
                              .arg( sys->getAssig()->getId() );
            }
            else
            {
                e.label = QString( "Sys%1" ).arg( sys->getId() );
            }
            out.push_back( e );
        }
    }
    return out;
}

QPoint ppmToViewerPixel3( SpecViewer3* viewer, PPM x, PPM y )
{
    ViewAreaMdl3* area = viewer->getArea();
    const int px = qRound( area->toPoints( x, DimX ) );
    const int py = qRound( area->toPoints( y, DimY ) );
    return QPoint( px, py );
}

QPoint ppmToLexiPixel( ViewAreaMdl* area, PPM x, PPM y )
{
    const int px = Lexi::Viewport::toPoint( area->toTwip( x, DimX ) );
    const int py = Lexi::Viewport::toPoint( area->toTwip( y, DimY ) );
    return QPoint( px, py );
}

// Helper to write a minimal valid Bruker 3D directory (procs/proc2s/proc3s/acqus/acqu2s/acqu3s/3rrr)
QString createSyntheticBruker3D( const QString& baseDir,
                                 int si0, int si1, int si2,
                                 int xdim0, int xdim1, int xdim2,
                                 const std::vector<AmidePeakEntry>& peaks )
{
    const QString pdataDir = baseDir + "/301/pdata/1";
    QDir().mkpath( pdataDir );
    const QString expDir = baseDir + "/301";

    auto writeText = []( const QString& path, const QString& content ) {
        QFile f( path );
        if( f.open( QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text ) )
            f.write( content.toLatin1() );
    };

    // Match TROSY HN (12.86 .. -3.16 ppm), N (133.99 .. 102.01 ppm), and aliphatic C (75.0 .. 10.0 ppm)
    writeText( expDir + "/acqus",
               "##TITLE= Synthetic 3D Bruker\n##$SW_h= 9615.385\n##$SFO1= 600.13\n##$NUC1= <1H>\n##END=\n" );
    writeText( expDir + "/acqu2s",
               "##TITLE= Synthetic 3D Bruker\n##$SW_h= 1945.525\n##$SFO1= 60.818\n##$NUC1= <15N>\n##END=\n" );
    writeText( expDir + "/acqu3s",
               "##TITLE= Synthetic 3D Bruker\n##$SW_h= 9803.922\n##$SFO1= 150.903\n##$NUC1= <13C>\n##END=\n" );

    writeText( pdataDir + "/procs",
               QString( "##TITLE= procs\n##$SI= %1\n##$XDIM= %2\n##$SF= 600.13\n##$SW_p= 9615.385\n"
                        "##$OFFSET= 12.8566\n##$MC2= 0\n##$BYTORDP= 0\n##$NC_proc= 0\n##$YMAX_p= 500000\n##$YMIN_p= -50000\n"
                        "##$NUC= <1H>\n##$AXNAME= <HN>\n##$AXNUC= <1H>\n##END=\n" )
                   .arg( si0 ).arg( xdim0 ) );
    writeText( pdataDir + "/proc2s",
               QString( "##TITLE= proc2s\n##$SI= %1\n##$XDIM= %2\n##$SF= 60.818\n##$SW_p= 1945.525\n"
                        "##$OFFSET= 133.9861\n##$MC2= 0\n##$BYTORDP= 0\n##$NC_proc= 0\n"
                        "##$NUC= <15N>\n##$AXNAME= <N>\n##$AXNUC= <15N>\n##END=\n" )
                   .arg( si1 ).arg( xdim1 ) );
    writeText( pdataDir + "/proc3s",
               QString( "##TITLE= proc3s\n##$SI= %1\n##$XDIM= %2\n##$SF= 150.903\n##$SW_p= 9803.922\n"
                        "##$OFFSET= 75.0000\n##$MC2= 0\n##$BYTORDP= 0\n##$NC_proc= 0\n"
                        "##$NUC= <13C>\n##$AXNAME= <C>\n##$AXNUC= <13C>\n##END=\n" )
                   .arg( si2 ).arg( xdim2 ) );

    const QString dataPath = pdataDir + "/3rrr";
    const qint64 totalCells = qint64( si0 ) * qint64( si1 ) * qint64( si2 );
    const qint64 totalBytes = totalCells * 4;

    QFile dataFile( dataPath );
    if( !dataFile.open( QIODevice::ReadWrite | QIODevice::Truncate ) )
        return QString();
    dataFile.resize( totalBytes );

    uchar* mapped = dataFile.map( 0, totalBytes );
    if( mapped )
    {
        qint32* words = reinterpret_cast<qint32*>( mapped );
        const int tc0 = si0 / xdim0;
        const int tc1 = si1 / xdim1;
        const int tileCells = xdim0 * xdim1 * xdim2;

        auto setTiled = [&]( int x, int y, int z, qint32 val ) {
            if( x < 0 || x >= si0 || y < 0 || y >= si1 || z < 0 || z >= si2 )
                return;
            const int tx = x / xdim0, ox = x % xdim0;
            const int ty = y / xdim1, oy = y % xdim1;
            const int tz = z / xdim2, oz = z % xdim2;
            const qint64 tileIdx = ( qint64( tz ) * tc1 + ty ) * tc0 + tx;
            const qint64 inTile = ( qint64( oz ) * xdim1 + oy ) * xdim0 + ox;
            words[ tileIdx * tileCells + inTile ] += val;
        };

        // Deterministically seed realistic 3D cross-peaks + mild background noise around peaks
        for( size_t idx = 0; idx < peaks.size(); ++idx )
        {
            const AmidePeakEntry& p = peaks[ idx ];
            const int ix = qBound( 2, int( ( 12.8566 - p.hn ) / ( 16.013 / si0 ) ), si0 - 3 );
            const int iy = qBound( 2, int( ( 133.9861 - p.n ) / ( 31.972 / si1 ) ), si1 - 3 );
            const int iz1 = qBound( 3, int( 12 + ( idx * 7 ) % ( si2 - 16 ) ), si2 - 4 );
            const int iz2 = qBound( 3, int( 8 + ( idx * 13 + 25 ) % ( si2 - 16 ) ), si2 - 4 );

            for( int dz = -2; dz <= 2; ++dz )
            {
                for( int dy = -2; dy <= 2; ++dy )
                {
                    for( int dx = -2; dx <= 2; ++dx )
                    {
                        const double r2 = dx * dx + dy * dy + dz * dz;
                        const qint32 amp = qint32( 350000.0 * std::exp( -0.65 * r2 ) );
                        setTiled( ix + dx, iy + dy, iz1 + dz, amp );
                        setTiled( ix + dx, iy + dy, iz2 + dz, qint32( amp * 0.7 ) );
                    }
                }
            }
        }
        dataFile.unmap( mapped );
    }
    dataFile.close();
    return dataPath;
}

} // namespace

class TestScopePerf : public QObject
{
    Q_OBJECT

private:
    QString d_repoPath;
    QString d_prevCwd;
    Root::Ref<Repository> d_rep;
    Project* d_pro = nullptr;
    Spectrum* d_trosy = nullptr;
    Spectrum* d_noesy4D = nullptr;
    std::vector<AmidePeakEntry> d_amidePeaks;

private slots:
    void initTestCase();
    void cleanupTestCase();

    void testFourDScopeSingleClickIoAnatomy();
    void testFourDScopeLeftPeakToRightContourLatency();
    void testStorageAndColdDisk4DBenchmark();
    void testFormatMatrix2D3D4DBenchmark();
    void testPolyScope3ClickAndStripRenderBenchmark();
    void testLongSessionSoakAndMemoryAudit();
    void testSpecNoiseModelAndAdaptiveContours();
};

void TestScopePerf::initTestCase()
{
    Lua::Engine::inst();
    d_prevCwd = QDir::currentPath();
    d_repoPath = resolveUbiquitinCaraPath();
    if( d_repoPath.isEmpty() )
    {
        qInfo().noquote() << "ubiquitin4D_v002.cara not present on this machine (CI mode): running synthetic I/O, SpecNoise, and GUI tests.";
        return;
    }

    const QFileInfo fi( d_repoPath );
    QDir::setCurrent( fi.absolutePath() );
    Root::AppAgent::setCurrentDir( fi.absolutePath().toLocal8Bit().constData() );

    d_rep = new Repository();
    d_rep->load( d_repoPath.toLocal8Bit().constData(), false ); // read-only load of full project

    const Repository::ProjectMap& pm = d_rep->getProjects();
    QVERIFY( !pm.empty() );
    d_pro = pm.begin()->second;
    QVERIFY( d_pro != nullptr );

    const Project::SpectrumMap& sm = d_pro->getSpectra();
    for( Project::SpectrumMap::const_iterator it = sm.begin(); it != sm.end(); ++it )
    {
        Spectrum* s = it->second;
        if( !s )
            continue;
        if( s->getDimCount() == 2 && QString::fromLatin1( s->getName() ).contains( "TROSY", Qt::CaseInsensitive ) )
            d_trosy = s;
        else if( s->getDimCount() == 4 )
            d_noesy4D = s;
    }
    QVERIFY2( d_trosy != nullptr, "2D TROSY spectrum not found in project" );
    QVERIFY2( d_noesy4D != nullptr, "4D nC-NOESY spectrum not found in project" );

    d_amidePeaks = collectAssignedAmidePeaks( d_pro, d_trosy );
    QVERIFY2( d_amidePeaks.size() >= 20, "Expected at least 20 assigned H/N pairs in ubiquitin_4D" );

    qInfo().noquote() << QString(
        "\n================================================================================\n"
        "CARA 2D/3D/4D SPECTRUM & GUI INTERACTION BENCHMARK SUITE\n"
        "Repository : %1\n"
        "Project    : %2 (%3 assigned H/N amide spin pairs)\n"
        "2D Plane   : %4 (%5x%6, file: %7)\n"
        "4D Ortho   : %8 (%9x%10x%11x%12, file: %13, mapThreshold=%14 bytes)\n"
        "================================================================================" )
        .arg( d_repoPath )
        .arg( QString::fromLatin1( d_pro->getName().data() ) )
        .arg( d_amidePeaks.size() )
        .arg( QString::fromLatin1( d_trosy->getName() ) )
        .arg( d_trosy->getScale( 0 ).getSampleCount() )
        .arg( d_trosy->getScale( 1 ).getSampleCount() )
        .arg( QString::fromLatin1( d_trosy->getFilePath() ) )
        .arg( QString::fromLatin1( d_noesy4D->getName() ) )
        .arg( d_noesy4D->getScale( 0 ).getSampleCount() )
        .arg( d_noesy4D->getScale( 1 ).getSampleCount() )
        .arg( d_noesy4D->getScale( 2 ).getSampleCount() )
        .arg( d_noesy4D->getScale( 3 ).getSampleCount() )
        .arg( QString::fromLatin1( d_noesy4D->getFilePath() ) )
        .arg( FileSpectrum::getMapThreshold() );
}

void TestScopePerf::cleanupTestCase()
{
    d_rep = 0;
    if( !d_prevCwd.isEmpty() )
        QDir::setCurrent( d_prevCwd );
}

void TestScopePerf::testFourDScopeSingleClickIoAnatomy()
{
    if( !d_pro || !d_trosy || !d_noesy4D )
        QSKIP( "ubiquitin4D_v002.cara dataset not available on CI runner" );
    Root::Agent sup;
    Root::Ref<IoTracingSpectrum> traced4D = new IoTracingSpectrum( d_noesy4D );

    TestableFourDScope3* scope = new TestableFourDScope3( &sup, d_trosy, d_pro );
    scope->resize( 1600, 950 );
    scope->show();
    QTest::qWait( 30 );

    scope->attachSpec4D( traced4D );
    scope->planeGrid()->fitWindow();
    // Zoom left TROSY plane to the amide window (10.5..6.0 ppm x 133..105 ppm) so crowded peaks resolve cleanly
    scope->planeGrid()->getPlaneViewer()->getArea()->setRange( PpmRange( 10.5, 6.0 ), PpmRange( 133.0, 105.0 ) );
    scope->planeGrid()->getPlaneViewer()->getArea()->damageAll();
    scope->orthoGrid()->fitWindow();
    QApplication::processEvents();
    (void)scope->planeGrid()->getPlaneViewer()->grab();
    (void)scope->orthoGrid()->getPlaneViewer()->grab();

    const AmidePeakEntry* peakI13 = nullptr;
    const AmidePeakEntry* peakT66 = nullptr;
    for( const AmidePeakEntry& e : d_amidePeaks )
    {
        if( e.label == "I13" )
            peakI13 = &e;
        else if( e.label == "T66" )
            peakT66 = &e;
    }
    if( !peakI13 )
        peakI13 = &d_amidePeaks[ 0 ];
    if( !peakT66 )
        peakT66 = &d_amidePeaks[ 1 ];

    // Position on I13 first
    SpecViewer3* leftViewer = scope->planeGrid()->getPlaneViewer();
    QTest::mouseClick( leftViewer, Qt::LeftButton, Qt::NoModifier,
                       ppmToViewerPixel3( leftViewer, peakI13->hn, peakI13->n ) );
    QApplication::processEvents();

    // 1) Trace a single real user mouse click switching from I13 -> T66 on left TROSY plane
    traced4D->resetStats();
    const ProcIoSnapshot ioBefore = readProcIo();
    QElapsedTimer clickTimer;
    clickTimer.start();
    QTest::mouseClick( leftViewer, Qt::LeftButton, Qt::NoModifier,
                       ppmToViewerPixel3( leftViewer, peakT66->hn, peakT66->n ) );
    const double clickMs = double( clickTimer.nsecsElapsed() ) / 1.0e6;
    const ProcIoSnapshot ioAfter = readProcIo();

    QStringList fillShapes;
    for( const IoTracingSpectrum::FillRecord& r : traced4D->d_fills )
        fillShapes << QString( "%1 (%2 ms)" ).arg( r.shape ).arg( r.ms, 0, 'f', 2 );

    qInfo().noquote() << QString(
        "\n[1] SINGLE LEFT-PLANE CLICK ANATOMY (%1 -> %2, HN=%3, N=%4):\n"
        "  Snapped PointMdl   : HN=%5, N=%6\n"
        "  4D fillBuffer calls: %7  [%8]\n"
        "  4D getAt calls     : %9\n"
        "  Linux read syscalls: %10  (rchar=%11 bytes, physical read_bytes=%12)\n"
        "  Synchronous click  : %13 ms" )
        .arg( peakI13->label )
        .arg( peakT66->label )
        .arg( peakT66->hn, 0, 'f', 3 )
        .arg( peakT66->n, 0, 'f', 3 )
        .arg( scope->pointMdl()->getPos( DimX ), 0, 'f', 3 )
        .arg( scope->pointMdl()->getPos( DimY ), 0, 'f', 3 )
        .arg( traced4D->d_fills.size() )
        .arg( fillShapes.join( ", " ) )
        .arg( traced4D->d_getAts )
        .arg( ioAfter.syscr - ioBefore.syscr )
        .arg( ioAfter.rchar - ioBefore.rchar )
        .arg( ioAfter.readBytes - ioBefore.readBytes )
        .arg( clickMs, 0, 'f', 2 );

    // Verify snapping & confirm redundant 4D reloads (main 128x128 + overview 128x128 + 2x 128 slices)
    QVERIFY( std::fabs( scope->pointMdl()->getPos( DimX ) - peakT66->hn ) < 0.05 );
    QVERIFY( std::fabs( scope->pointMdl()->getPos( DimY ) - peakT66->n ) < 0.35 );
    QCOMPARE( int( traced4D->d_fills.size() ), 3 ); // 1x 128x128 Ortho plane + 2x 128 1D slices (Overview reuses master buffer!)

    // 2) Trace clicking on right-hand Ortho C/HC plane (triggers show4dPlaneSlice(true) -> 208x128 4D plane + slices + getAt!)
    SpecViewer3* rightViewer = scope->orthoGrid()->getPlaneViewer();
    traced4D->resetStats();
    const ProcIoSnapshot orthoIoBefore = readProcIo();
    clickTimer.restart();
    QTest::mouseClick( rightViewer, Qt::LeftButton, Qt::NoModifier,
                       QPoint( rightViewer->width() / 2, rightViewer->height() / 2 ) );
    const double orthoClickMs = double( clickTimer.nsecsElapsed() ) / 1.0e6;
    const ProcIoSnapshot orthoIoAfter = readProcIo();

    QStringList orthoShapes;
    for( const IoTracingSpectrum::FillRecord& r : traced4D->d_fills )
        orthoShapes << QString( "%1 (%2 ms)" ).arg( r.shape ).arg( r.ms, 0, 'f', 2 );

    qInfo().noquote() << QString(
        "[2] SINGLE RIGHT-ORTHO CLICK ANATOMY (C/HC plane crosshair move):\n"
        "  4D fillBuffer calls: %1  [%2]\n"
        "  4D getAt calls     : %3\n"
        "  Linux read syscalls: %4  (rchar=%5 bytes)\n"
        "  Synchronous click  : %6 ms" )
        .arg( traced4D->d_fills.size() )
        .arg( orthoShapes.join( ", " ) )
        .arg( traced4D->d_getAts )
        .arg( orthoIoAfter.syscr - orthoIoBefore.syscr )
        .arg( orthoIoAfter.rchar - orthoIoBefore.rchar )
        .arg( orthoClickMs, 0, 'f', 2 );

    // 3) Trace setCursor(PpmPoint) 4-dimension unbatched loop
    traced4D->resetStats();
    const ProcIoSnapshot navIoBefore = readProcIo();
    PpmPoint navPt( peakI13->hn, peakI13->n, 1.892, 34.076 );
    clickTimer.restart();
    scope->invokeSetCursor( navPt );
    const double navMs = double( clickTimer.nsecsElapsed() ) / 1.0e6;
    const ProcIoSnapshot navIoAfter = readProcIo();

    qInfo().noquote() << QString(
        "[3] UNBATCHED 4D setCursor(PpmPoint) LOOP ANATOMY:\n"
        "  4D fillBuffer calls: %1  | 4D getAt calls: %2\n"
        "  Linux read syscalls: %3  | Synchronous nav: %4 ms" )
        .arg( traced4D->d_fills.size() )
        .arg( traced4D->d_getAts )
        .arg( navIoAfter.syscr - navIoBefore.syscr )
        .arg( navMs, 0, 'f', 2 );

    scope->close();
    delete scope;
    QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );
}

void TestScopePerf::testFourDScopeLeftPeakToRightContourLatency()
{
    if( !d_pro || !d_trosy || !d_noesy4D )
        QSKIP( "ubiquitin4D_v002.cara dataset not available on CI runner" );
    Root::Agent sup;
    TestableFourDScope3* scope = new TestableFourDScope3( &sup, d_trosy, d_pro );
    scope->resize( 1600, 950 );
    scope->show();
    QTest::qWait( 30 );

    scope->attachSpec4D( d_noesy4D );
    scope->src4D()->showLinks( true );
    scope->planeGrid()->fitWindow();
    scope->orthoGrid()->fitWindow();
    QApplication::processEvents();
    (void)scope->planeGrid()->getPlaneViewer()->grab();
    (void)scope->orthoGrid()->getPlaneViewer()->grab();

    // Select up to 30 peaks ensuring I13 and T66 are tested
    std::vector<AmidePeakEntry> samplePeaks;
    for( const AmidePeakEntry& e : d_amidePeaks )
    {
        if( e.label == "I13" || e.label == "T66" )
            samplePeaks.push_back( e );
    }
    for( const AmidePeakEntry& e : d_amidePeaks )
    {
        if( samplePeaks.size() >= 30 )
            break;
        if( e.label != "I13" && e.label != "T66" )
            samplePeaks.push_back( e );
    }

    SpecViewer3* leftViewer = scope->planeGrid()->getPlaneViewer();
    SpecViewer3* rightViewer = scope->orthoGrid()->getPlaneViewer();
    SpecViewer3* rightOv = scope->orthoGrid()->getOvViewer();
    SpecViewer3* rightSliceX = scope->orthoGrid()->getSliceViewerX();
    SpecViewer3* rightSliceY = scope->orthoGrid()->getSliceViewerY();

    auto runModeBenchmark = [&]( bool autoContourOn, const QString& modeTitle ) {
        ContourView3::Params cp = scope->orthoGrid()->getContourParams();
        cp.d_auto = autoContourOn;
        cp.d_threshold = d_noesy4D->getThreshold(); // 40000 in ubiquitin4D_v002.cara
        scope->orthoGrid()->setContourParams( cp );
        QApplication::processEvents();

        std::vector<double> clickIoVec, orthoContourVec, orthoAuxVec, leftPaintVec, totalVec;
        double i13Click = 0, i13Paint = 0, t66Click = 0, t66Paint = 0;
        int i13Pixels = 0, t66Pixels = 0;

        for( const AmidePeakEntry& pk : samplePeaks )
        {
            const QPoint pt = ppmToViewerPixel3( leftViewer, pk.hn, pk.n );

            QElapsedTimer tClick;
            tClick.start();
            QTest::mouseClick( leftViewer, Qt::LeftButton, Qt::NoModifier, pt );
            const double clickMs = double( tClick.nsecsElapsed() ) / 1.0e6;

            QElapsedTimer tOrtho;
            tOrtho.start();
            const QPixmap orthoPix = rightViewer->grab();
            const double orthoMs = double( tOrtho.nsecsElapsed() ) / 1.0e6;

            QElapsedTimer tAux;
            tAux.start();
            (void)rightOv->grab();
            (void)rightSliceX->grab();
            (void)rightSliceY->grab();
            const double auxMs = double( tAux.nsecsElapsed() ) / 1.0e6;

            QElapsedTimer tLeft;
            tLeft.start();
            const QPixmap leftPix = leftViewer->grab();
            const double leftMs = double( tLeft.nsecsElapsed() ) / 1.0e6;
            Q_UNUSED( leftPix );

            clickIoVec.push_back( clickMs );
            orthoContourVec.push_back( orthoMs );
            orthoAuxVec.push_back( auxMs );
            leftPaintVec.push_back( leftMs );
            totalVec.push_back( clickMs + orthoMs + auxMs + leftMs );

            if( pk.label == "I13" )
            {
                i13Click = clickMs;
                i13Paint = orthoMs + auxMs;
                i13Pixels = countNonBlackPixels( orthoPix.toImage() );
            }
            else if( pk.label == "T66" )
            {
                t66Click = clickMs;
                t66Paint = orthoMs + auxMs;
                t66Pixels = countNonBlackPixels( orthoPix.toImage() );
            }
        }

        qInfo().noquote() << QString(
            "\n[FourDScope3 Left-Click -> Right-Contour Benchmark | %1 | N=%2 peaks]\n"
            "  Click + 4D Load (ms)     : mean=%3  p50=%4  p95=%5  max=%6\n"
            "  Right Ortho Contour (ms) : mean=%7  p50=%8  p95=%9  max=%10\n"
            "  Right Ov + 1D Slices (ms): mean=%11  p50=%12  p95=%13\n"
            "  Left 2D TROSY Paint (ms) : mean=%14  p50=%15  p95=%16\n"
            "  TOTAL Click->Pixels (ms) : mean=%17  p50=%18  p95=%19  max=%20\n"
            "  Highlight I13 (strong)   : load=%21 ms, rightRender=%22 ms, activePixels=%23\n"
            "  Highlight T66 (noisy)    : load=%24 ms, rightRender=%25 ms, activePixels=%26" )
            .arg( modeTitle )
            .arg( samplePeaks.size() )
            .arg( meanOf( clickIoVec ), 0, 'f', 2 )
            .arg( percentile( clickIoVec, 50 ), 0, 'f', 2 )
            .arg( percentile( clickIoVec, 95 ), 0, 'f', 2 )
            .arg( percentile( clickIoVec, 100 ), 0, 'f', 2 )
            .arg( meanOf( orthoContourVec ), 0, 'f', 2 )
            .arg( percentile( orthoContourVec, 50 ), 0, 'f', 2 )
            .arg( percentile( orthoContourVec, 95 ), 0, 'f', 2 )
            .arg( percentile( orthoContourVec, 100 ), 0, 'f', 2 )
            .arg( meanOf( orthoAuxVec ), 0, 'f', 2 )
            .arg( percentile( orthoAuxVec, 50 ), 0, 'f', 2 )
            .arg( percentile( orthoAuxVec, 95 ), 0, 'f', 2 )
            .arg( meanOf( leftPaintVec ), 0, 'f', 2 )
            .arg( percentile( leftPaintVec, 50 ), 0, 'f', 2 )
            .arg( percentile( leftPaintVec, 95 ), 0, 'f', 2 )
            .arg( meanOf( totalVec ), 0, 'f', 2 )
            .arg( percentile( totalVec, 50 ), 0, 'f', 2 )
            .arg( percentile( totalVec, 95 ), 0, 'f', 2 )
            .arg( percentile( totalVec, 100 ), 0, 'f', 2 )
            .arg( i13Click, 0, 'f', 2 )
            .arg( i13Paint, 0, 'f', 2 )
            .arg( i13Pixels )
            .arg( t66Click, 0, 'f', 2 )
            .arg( t66Paint, 0, 'f', 2 )
            .arg( t66Pixels );

        QVERIFY( i13Pixels > 100 );
    };

    runModeBenchmark( true, "AutoContour=ON (default)" );
    runModeBenchmark( false, "AutoContour=OFF (Fixed threshold=40000)" );

    scope->close();
    delete scope;
    QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );
}

void TestScopePerf::testStorageAndColdDisk4DBenchmark()
{
    if( !d_noesy4D )
        QSKIP( "ubiquitin4D_v002.cara dataset not available on CI runner" );
    // Compare 4D plane extraction strategies directly on 201/pdata/1/4rrrr (1.74 GB)
    const QString path4D = QString::fromLatin1( d_noesy4D->getFilePath() );
    QVERIFY( QFileInfo::exists( path4D ) );

    Root::Ref<Spectrum> rawBruker = Factory::createBrukerSpectrum( path4D.toLocal8Bit().constData() );
    QVERIFY( rawBruker != nullptr );

    // Raw Bruker dims: 0=HN(208, XDIM=16), 1=NH(128, XDIM=4), 2=C(128, XDIM=4), 3=HC(128, XDIM=4)
    auto benchPlane = [&]( Spectrum* spec, Dimension dx, Dimension dy, int fixedA, int fixedB, int iters ) {
        Root::Cube cube( 4 );
        for( Dimension d = 0; d < 4; ++d )
        {
            if( d == dx || d == dy )
            {
                cube[ d ].first = 0;
                cube[ d ].second = spec->getScale( d ).getSampleCount() - 1;
            }
        }
        int fixIdx = 0;
        for( Dimension d = 0; d < 4; ++d )
        {
            if( d != dx && d != dy )
            {
                const int s = ( fixIdx++ == 0 ) ? fixedA : fixedB;
                cube[ d ].first = s;
                cube[ d ].second = s;
            }
        }
        Rotation dims( 2 );
        dims[ 0 ] = dx;
        dims[ 1 ] = dy;
        Buffer buf;
        std::vector<double> times;
        for( int i = 0; i < iters; ++i )
        {
            QElapsedTimer t;
            t.start();
            spec->fillBuffer( buf, dims, cube );
            times.push_back( double( t.nsecsElapsed() ) / 1.0e6 );
        }
        return meanOf( times );
    };

    const ProcIoSnapshot s0 = readProcIo();
    const double orthoClosedMs = benchPlane( rawBruker, 2, 3, 60, 50, 10 );
    const ProcIoSnapshot s1 = readProcIo();
    const qint64 syscallsPerOrthoPlane = ( s1.syscr - s0.syscr ) / 10;

    const double mainHnNhClosedMs = benchPlane( rawBruker, 0, 1, 60, 50, 10 );
    const double mixedHnCClosedMs = benchPlane( rawBruker, 0, 2, 50, 50, 10 );

    rawBruker->open();
    const double orthoPersistentOpenMs = benchPlane( rawBruker, 2, 3, 60, 50, 10 );
    rawBruker->close();

#ifdef Q_OS_LINUX
    // Benchmark 1: Whole-tile (4 KB) pread extraction of the exact same (C, HC) 128x128 plane (1,024 syscalls instead of 16,384)
    const int fd = ::open( path4D.toLocal8Bit().constData(), O_RDONLY );
    QVERIFY( fd >= 0 );

    const int tc0 = 13, tc1 = 32, tc2 = 32, tc3 = 32;
    const int xdim0 = 16, xdim1 = 4, xdim2 = 4, xdim3 = 4;
    const int tileBytes = 4096;
    const int samp0 = 60, samp1 = 50;
    const int tx0 = samp0 / xdim0, ox0 = samp0 % xdim0;
    const int tx1 = samp1 / xdim1, oy1 = samp1 % xdim1;

    std::vector<float> planeOut( 128 * 128, 0.0f );
    std::vector<qint32> tileBuf( 1024 );

    std::vector<double> wholeTileTimes;
    for( int iter = 0; iter < 10; ++iter )
    {
        QElapsedTimer t;
        t.start();
        for( int t3 = 0; t3 < tc3; ++t3 )
        {
            for( int t2 = 0; t2 < tc2; ++t2 )
            {
                const qint64 tileIdx = ( ( qint64( t3 ) * tc2 + t2 ) * tc1 + tx1 ) * tc0 + tx0;
                const ssize_t rd = ::pread( fd, tileBuf.data(), tileBytes, tileIdx * tileBytes );
                if( rd == tileBytes )
                {
                    for( int o3 = 0; o3 < xdim3; ++o3 )
                    {
                        for( int o2 = 0; o2 < xdim2; ++o2 )
                        {
                            const int inTile = ( ( o3 * xdim2 + o2 ) * xdim1 + oy1 ) * xdim0 + ox0;
                            planeOut[ ( t3 * xdim3 + o3 ) * 128 + ( t2 * xdim2 + o2 ) ] = float( tileBuf[ inTile ] );
                        }
                    }
                }
            }
        }
        wholeTileTimes.push_back( double( t.nsecsElapsed() ) / 1.0e6 );
    }

    // Benchmark 2: Persistent 64-bit mmap extraction of the exact same (C, HC) 128x128 plane (0 syscalls when warm)
    struct stat st{};
    ::fstat( fd, &st );
    std::vector<double> mmapTimes;
    const void* mapPtr = ::mmap( nullptr, size_t( st.st_size ), PROT_READ, MAP_SHARED, fd, 0 );
    if( mapPtr != MAP_FAILED )
    {
        const auto* words = static_cast<const qint32*>( mapPtr );
        for( int iter = 0; iter < 10; ++iter )
        {
            QElapsedTimer t;
            t.start();
            for( int t3 = 0; t3 < tc3; ++t3 )
            {
                for( int t2 = 0; t2 < tc2; ++t2 )
                {
                    const qint64 tileIdx = ( ( qint64( t3 ) * tc2 + t2 ) * tc1 + tx1 ) * tc0 + tx0;
                    const qint32* base = words + tileIdx * 1024;
                    for( int o3 = 0; o3 < xdim3; ++o3 )
                    {
                        for( int o2 = 0; o2 < xdim2; ++o2 )
                        {
                            const int inTile = ( ( o3 * xdim2 + o2 ) * xdim1 + oy1 ) * xdim0 + ox0;
                            planeOut[ ( t3 * xdim3 + o3 ) * 128 + ( t2 * xdim2 + o2 ) ] = float( base[ inTile ] );
                        }
                    }
                }
            }
            mmapTimes.push_back( double( t.nsecsElapsed() ) / 1.0e6 );
        }
        ::munmap( const_cast<void*>( mapPtr ), size_t( st.st_size ) );
    }
    ::close( fd );

    // Benchmark 3: Real physical rotational HDD (/dev/md127) cold-cache random 4KB tile read latency via O_DIRECT
    // Reads 64 non-contiguous 4KB tiles strided 1.66 MB apart across 4rrrr (read-only, does not alter file or page cache!)
    double directPerTileMs = -1.0;
    double projectedColdOrtho1024TilesMs = -1.0;
#ifdef O_DIRECT
    const int directFd = ::open( path4D.toLocal8Bit().constData(), O_RDONLY | O_DIRECT );
    if( directFd >= 0 )
    {
        void* alignedBuf = nullptr;
        if( ::posix_memalign( &alignedBuf, 4096, 4096 ) == 0 && alignedBuf != nullptr )
        {
            const int sampleTiles = 64;
            QElapsedTimer td;
            td.start();
            int okReads = 0;
            for( int k = 0; k < sampleTiles; ++k )
            {
                // Spread across the 1,024 tiles of the (C, HC) plane (stride = 16 tiles * 1.66 MB = 26.6 MB)
                const int planeTile = ( k * 16 ) % 1024;
                const int t3 = planeTile / 32;
                const int t2 = planeTile % 32;
                const qint64 tileIdx = ( ( qint64( t3 ) * tc2 + t2 ) * tc1 + tx1 ) * tc0 + tx0;
                if( ::pread( directFd, alignedBuf, 4096, tileIdx * 4096 ) == 4096 )
                    ++okReads;
            }
            const double directTotalMs = double( td.nsecsElapsed() ) / 1.0e6;
            if( okReads > 0 )
            {
                directPerTileMs = directTotalMs / double( okReads );
                projectedColdOrtho1024TilesMs = directPerTileMs * 1024.0;
            }
            ::free( alignedBuf );
        }
        ::close( directFd );
    }
#endif

    qInfo().noquote() << QString(
        "\n[4D STORAGE & PHYSICAL DISK BENCHMARK ON 201/pdata/1/4rrrr (1.74 GB)]\n"
        "  Current TileSpectrum (C,HC) 128x128 (closed, 4B QFile reads): %1 ms  (%2 read syscalls/plane; FourDScope3 does 2x = %3 ms!)\n"
        "  Current TileSpectrum (C,HC) 128x128 (persistent open)       : %4 ms\n"
        "  Current TileSpectrum (HN,NH) 208x128 (64B tile-row reads)   : %5 ms\n"
        "  Current TileSpectrum (HN,C)  208x128 (64B strided reads)    : %6 ms\n"
        "  Whole-Tile 4KB pread (C,HC) 128x128 (1,024 syscalls/plane)  : %7 ms  (speedup vs current: %8x)\n"
        "  Persistent 64-bit mmap (C,HC) 128x128 (0 syscalls warm)     : %9 ms  (speedup vs current: %10x)\n"
        "  Physical HDD /dev/md127 O_DIRECT cold 4KB tile latency      : %11 ms/tile -> 1,024 cold tiles = %12 ms (%13 s synchronous UI freeze!)" )
        .arg( orthoClosedMs, 0, 'f', 3 )
        .arg( syscallsPerOrthoPlane )
        .arg( orthoClosedMs * 2.0, 0, 'f', 3 )
        .arg( orthoPersistentOpenMs, 0, 'f', 3 )
        .arg( mainHnNhClosedMs, 0, 'f', 3 )
        .arg( mixedHnCClosedMs, 0, 'f', 3 )
        .arg( meanOf( wholeTileTimes ), 0, 'f', 3 )
        .arg( orthoClosedMs / std::max( 0.001, meanOf( wholeTileTimes ) ), 0, 'f', 1 )
        .arg( meanOf( mmapTimes ), 0, 'f', 3 )
        .arg( orthoClosedMs / std::max( 0.001, meanOf( mmapTimes ) ), 0, 'f', 1 )
        .arg( directPerTileMs, 0, 'f', 2 )
        .arg( projectedColdOrtho1024TilesMs, 0, 'f', 0 )
        .arg( projectedColdOrtho1024TilesMs / 1000.0, 0, 'f', 2 );
#endif
}

void TestScopePerf::testFormatMatrix2D3D4DBenchmark()
{
    // Compare CARA's 3 storage engines across orthogonal planes & s_mapThreshold (MappedFile vs FileStream):
    // 1) FileSpectrum (NMRPipe, CARA .nmr)
    // 2) TileSpectrum (Bruker 2rr/3rrr/4rrrr, XEASY 16/8, Felix)
    // 3) TransposedTileSpec (Sparky UCSF)
    QTemporaryDir tmpDir;
    QVERIFY( tmpDir.isValid() );

    const QString binPath = tmpDir.path() + "/cube3d.bin";
    const int n0 = 256, n1 = 128, n2 = 128; // 4,194,304 cells * 4B = 16.78 MB
    const qint64 bytes = qint64( n0 ) * n1 * n2 * 4;
    {
        QFile f( binPath );
        QVERIFY( f.open( QIODevice::ReadWrite | QIODevice::Truncate ) );
        QVERIFY( f.resize( bytes ) );
        uchar* p = f.map( 0, bytes );
        QVERIFY( p != nullptr );
        float* vals = reinterpret_cast<float*>( p );
        for( qint64 i = 0; i < qint64( n0 ) * n1 * n2; i += 97 )
            vals[ i ] = float( ( i % 1000 ) * 10.0f );
        f.unmap( p );
    }

    ScaleVector sv( 3 );
    sv[ 0 ] = Scale( 10.0, 6.0, AtomType::H1, Scale::Unfolded, n0 );
    sv[ 1 ] = Scale( 132.0, 104.0, AtomType::N15, Scale::Unfolded, n1 );
    sv[ 2 ] = Scale( 70.0, 10.0, AtomType::C13, Scale::Unfolded, n2 );
    Root::Extension tile3D( 16, 8, 8 ); // 1,024 cells = 4 KB tile

    Root::Ref<RawLinearSpectrum> linSpec = new RawLinearSpectrum( binPath.toLocal8Bit(), sv );
    Root::Ref<RawTileSpectrum> tileSpec = new RawTileSpectrum( binPath.toLocal8Bit(), sv, tile3D );
    Root::Ref<RawTransposedTileSpectrum> ucsfSpec = new RawTransposedTileSpectrum( binPath.toLocal8Bit(), sv, tile3D );

    auto timePlane3D = []( Spectrum* s, Dimension dx, Dimension dy ) {
        Root::Cube c( 3 );
        for( Dimension d = 0; d < 3; ++d )
        {
            if( d == dx || d == dy )
            {
                c[ d ].first = 0;
                c[ d ].second = s->getScale( d ).getSampleCount() - 1;
            }
            else
            {
                c[ d ].first = 40;
                c[ d ].second = 40;
            }
        }
        Rotation rot( 2 );
        rot[ 0 ] = dx;
        rot[ 1 ] = dy;
        Buffer buf;
        std::vector<double> v;
        for( int i = 0; i < 15; ++i )
        {
            QElapsedTimer t;
            t.start();
            s->fillBuffer( buf, rot, c );
            v.push_back( double( t.nsecsElapsed() ) / 1.0e6 );
        }
        return meanOf( v );
    };

    const Root::Int64 origThresh = FileSpectrum::getMapThreshold();

    // Case A: Below s_mapThreshold (MappedFile / mmap, but d_useCount=0 vs persistent open())
    FileSpectrum::setMapThreshold( 200000000 );
    const double linXY_mmapClosed = timePlane3D( linSpec, 0, 1 );
    const double linYZ_mmapClosed = timePlane3D( linSpec, 1, 2 );
    const double tileXY_mmapClosed = timePlane3D( tileSpec, 0, 1 );
    const double tileYZ_mmapClosed = timePlane3D( tileSpec, 1, 2 );
    const double ucsfXY_mmapClosed = timePlane3D( ucsfSpec, 0, 1 );
    const double ucsfYZ_mmapClosed = timePlane3D( ucsfSpec, 1, 2 );

    tileSpec->open();
    const double tileYZ_mmapOpen = timePlane3D( tileSpec, 1, 2 );
    tileSpec->close();

    // Case B: Above s_mapThreshold (FileStream / QFile, simulating >200 MB 3D/4D spectra)
    FileSpectrum::setMapThreshold( 1000000 ); // 1 MB threshold forces FileStream on 16.78 MB cube
    const double linXY_fileClosed = timePlane3D( linSpec, 0, 1 );
    const double linYZ_fileClosed = timePlane3D( linSpec, 1, 2 );
    const double tileXY_fileClosed = timePlane3D( tileSpec, 0, 1 );
    const double tileYZ_fileClosed = timePlane3D( tileSpec, 1, 2 );
    const double ucsfXY_fileClosed = timePlane3D( ucsfSpec, 0, 1 );
    const double ucsfYZ_fileClosed = timePlane3D( ucsfSpec, 1, 2 );

    FileSpectrum::setMapThreshold( origThresh );

    qInfo().noquote() << QString(
        "\n[3D FORMAT & STORAGE ENGINE MATRIX (256x128x128 = 16.8 MB, Tile=16x8x8)]\n"
        "  Engine / Format               | Plane (X,Y) mmap | Plane (Y,Z) mmap | (Y,Z) mmap+open | Plane (X,Y) QFile | Plane (Y,Z) QFile\n"
        "  ------------------------------+------------------+------------------+-----------------+-------------------+------------------\n"
        "  FileSpectrum (Pipe/CARA)      | %1 ms         | %2 ms         | n/a             | %3 ms          | %4 ms\n"
        "  TileSpectrum (Bruker/XEASY)   | %5 ms         | %6 ms         | %7 ms        | %8 ms          | %9 ms\n"
        "  TransposedTileSpec (UCSF)     | %10 ms         | %11 ms         | n/a             | %12 ms          | %13 ms" )
        .arg( linXY_mmapClosed, 5, 'f', 3 )
        .arg( linYZ_mmapClosed, 5, 'f', 3 )
        .arg( linXY_fileClosed, 5, 'f', 3 )
        .arg( linYZ_fileClosed, 5, 'f', 3 )
        .arg( tileXY_mmapClosed, 5, 'f', 3 )
        .arg( tileYZ_mmapClosed, 5, 'f', 3 )
        .arg( tileYZ_mmapOpen, 5, 'f', 3 )
        .arg( tileXY_fileClosed, 5, 'f', 3 )
        .arg( tileYZ_fileClosed, 5, 'f', 3 )
        .arg( ucsfXY_mmapClosed, 5, 'f', 3 )
        .arg( ucsfYZ_mmapClosed, 5, 'f', 3 )
        .arg( ucsfXY_fileClosed, 5, 'f', 3 )
        .arg( ucsfYZ_fileClosed, 5, 'f', 3 );
}

void TestScopePerf::testPolyScope3ClickAndStripRenderBenchmark()
{
    if( !d_pro || !d_trosy )
        QSKIP( "ubiquitin4D_v002.cara dataset not available on CI runner" );
    QTemporaryDir tmpDir;
    QVERIFY( tmpDir.isValid() );

    // Create a synthetic Bruker 3D 128x128x128 (8.4 MB, XDIM=16x4x4) aligned with Ubiquitin TROSY peaks
    const QString bruker3dPath = createSyntheticBruker3D( tmpDir.path(), 128, 128, 128, 16, 4, 4, d_amidePeaks );
    QVERIFY( !bruker3dPath.isEmpty() );

    Root::Ref<Spectrum> spec3D = Factory::createBrukerSpectrum( bruker3dPath.toLocal8Bit().constData() );
    QVERIFY( spec3D != nullptr );

    Root::Agent sup;
    TestablePolyScope3* poly = new TestablePolyScope3( &sup, d_trosy, d_pro );
    poly->resize( 1400, 900 );
    poly->show();
    QTest::qWait( 30 );

    poly->attachSpec3D( spec3D );
    QApplication::processEvents();
    (void)poly->glyphWidget()->grab();

    const size_t nClicks = std::min<size_t>( 25, d_amidePeaks.size() );
    ViewAreaMdl* planeArea = poly->planeViewer()->getViewArea();

    auto benchPolyClicks = [&]( const QString& label ) {
        std::vector<double> clickVec, paintVec, totalVec;
        for( size_t i = 0; i < nClicks; ++i )
        {
            const AmidePeakEntry& pk = d_amidePeaks[ i ];
            const QPoint px = ppmToLexiPixel( planeArea, pk.hn, pk.n );

            QElapsedTimer tClick;
            tClick.start();
            QTest::mouseClick( poly->glyphWidget(), Qt::LeftButton, Qt::NoModifier, px );
            const double clickMs = double( tClick.nsecsElapsed() ) / 1.0e6;

            QElapsedTimer tPaint;
            tPaint.start();
            const QPixmap pix = poly->glyphWidget()->grab();
            const double paintMs = double( tPaint.nsecsElapsed() ) / 1.0e6;
            Q_UNUSED( pix );

            clickVec.push_back( clickMs );
            paintVec.push_back( paintMs );
            totalVec.push_back( clickMs + paintMs );
        }

        qInfo().noquote() << QString(
            "\n[PolyScope3 2D TROSY + 3D Strip Click->Render Benchmark | %1 | N=%2 peaks]\n"
            "  Click + 3D Strips/Slices Load (ms): mean=%3  p50=%4  p95=%5  max=%6\n"
            "  Lexi Viewport Contour Paint (ms)  : mean=%7  p50=%8  p95=%9  max=%10\n"
            "  TOTAL Click->Pixels (ms)          : mean=%11  p50=%12  p95=%13  max=%14" )
            .arg( label )
            .arg( nClicks )
            .arg( meanOf( clickVec ), 0, 'f', 2 )
            .arg( percentile( clickVec, 50 ), 0, 'f', 2 )
            .arg( percentile( clickVec, 95 ), 0, 'f', 2 )
            .arg( percentile( clickVec, 100 ), 0, 'f', 2 )
            .arg( meanOf( paintVec ), 0, 'f', 2 )
            .arg( percentile( paintVec, 50 ), 0, 'f', 2 )
            .arg( percentile( paintVec, 95 ), 0, 'f', 2 )
            .arg( percentile( paintVec, 100 ), 0, 'f', 2 )
            .arg( meanOf( totalVec ), 0, 'f', 2 )
            .arg( percentile( totalVec, 50 ), 0, 'f', 2 )
            .arg( percentile( totalVec, 95 ), 0, 'f', 2 )
            .arg( percentile( totalVec, 100 ), 0, 'f', 2 );
    };

    const Root::Int64 origThresh = FileSpectrum::getMapThreshold();
    benchPolyClicks( "3D < 200MB (MappedFile/mmap, uncached open/close)" );

    // Simulate >200 MB 3D spectrum cliff in PolyScope3 by lowering mapThreshold below 8.4 MB
    FileSpectrum::setMapThreshold( 1000000 );
    benchPolyClicks( "3D > 200MB cliff (FileStream/QFile 4B seeks)" );
    FileSpectrum::setMapThreshold( origThresh );

    poly->close();
    delete poly;
    QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );
}

void TestScopePerf::testLongSessionSoakAndMemoryAudit()
{
    if( !d_pro || !d_trosy || !d_noesy4D )
        QSKIP( "ubiquitin4D_v002.cara dataset not available on CI runner" );
    const int totalSteps = qEnvironmentVariableIntValue( "CARA_PERF_SOAK_STEPS" ) > 0
                               ? qEnvironmentVariableIntValue( "CARA_PERF_SOAK_STEPS" )
                               : 240;

    Root::Agent sup;
    TestableFourDScope3* scope = new TestableFourDScope3( &sup, d_trosy, d_pro );
    scope->resize( 1600, 950 );
    scope->show();
    QTest::qWait( 20 );

    scope->attachSpec4D( d_noesy4D );
    scope->planeGrid()->fitWindow();
    scope->orthoGrid()->fitWindow();
    QApplication::processEvents();
    (void)scope->planeGrid()->getPlaneViewer()->grab();
    (void)scope->orthoGrid()->getPlaneViewer()->grab();

    SpecViewer3* leftViewer = scope->planeGrid()->getPlaneViewer();
    SpecViewer3* rightViewer = scope->orthoGrid()->getPlaneViewer();

    const qint64 rssStartKb = readVmRssKb();
    const int fdStart = countOpenFds();
    const size_t backStart = scope->backwardSize();

    std::vector<double> firstQuarterMs;
    std::vector<double> lastQuarterMs;

    qInfo().noquote() << QString(
        "\n[LONG-SESSION SOAK & RESOURCE AUDIT: FourDScope3 (%1 simulated user actions)]\n"
        "  Start VmRSS=%2 KB | Open FDs=%3 | d_backward history=%4" )
        .arg( totalSteps )
        .arg( rssStartKb )
        .arg( fdStart )
        .arg( backStart );

    for( int step = 0; step < totalSteps; ++step )
    {
        const AmidePeakEntry& pk = d_amidePeaks[ size_t( step ) % d_amidePeaks.size() ];
        QElapsedTimer stepTimer;
        stepTimer.start();

        if( step % 6 == 4 )
        {
            // Simulate user clicking on the right Ortho C/HC cross-peak plane
            const QPoint orthoPt( 80 + ( step * 29 ) % std::max( 100, rightViewer->width() - 160 ),
                                  80 + ( step * 43 ) % std::max( 100, rightViewer->height() - 160 ) );
            QTest::mouseClick( rightViewer, Qt::LeftButton, Qt::NoModifier, orthoPt );
        }
        else if( step % 6 == 5 )
        {
            // Simulate user zooming/panning on left plane (triggers planeAreaUpdated -> d_backward push!)
            ViewAreaMdl3* area = leftViewer->getArea();
            PpmRange rx = area->getRange( DimX );
            PpmRange ry = area->getRange( DimY );
            rx.move( ( step % 2 == 0 ) ? 0.05 : -0.05 );
            area->setRange( rx, ry );
            area->damageAll();
        }
        else
        {
            // Simulate user selecting another peak on the left 2D TROSY plane
            const QPoint pt = ppmToViewerPixel3( leftViewer, pk.hn, pk.n );
            QTest::mouseClick( leftViewer, Qt::LeftButton, Qt::NoModifier, pt );
        }

        // Force full GUI paint of right Ortho plane + overview + slices
        (void)rightViewer->grab();
        (void)scope->orthoGrid()->getOvViewer()->grab();
        (void)scope->orthoGrid()->getSliceViewerX()->grab();
        (void)scope->orthoGrid()->getSliceViewerY()->grab();

        const double elapsed = double( stepTimer.nsecsElapsed() ) / 1.0e6;
        if( step < totalSteps / 4 )
            firstQuarterMs.push_back( elapsed );
        else if( step >= ( 3 * totalSteps ) / 4 )
            lastQuarterMs.push_back( elapsed );

        if( ( step + 1 ) % 60 == 0 )
        {
            qInfo().noquote() << QString(
                "  Checkpoint step %1/%2: VmRSS=%3 KB (delta=%4 KB) | Open FDs=%5 | d_backward.size()=%6 | stepMs=%7" )
                .arg( step + 1, 3 )
                .arg( totalSteps )
                .arg( readVmRssKb() )
                .arg( readVmRssKb() - rssStartKb )
                .arg( countOpenFds() )
                .arg( scope->backwardSize() )
                .arg( elapsed, 0, 'f', 2 );
        }
    }

    const qint64 rssEndKb = readVmRssKb();
    const int fdEnd = countOpenFds();
    const size_t backEnd = scope->backwardSize();

    qInfo().noquote() << QString(
        "  Soak Summary:\n"
        "    First 25%% actions (ms): mean=%1  p50=%2  p95=%3\n"
        "    Last  25%% actions (ms): mean=%4  p50=%5  p95=%6\n"
        "    VmRSS delta           : %7 KB (%8 -> %9 KB)\n"
        "    Open FD delta         : %10 (%11 -> %12)\n"
        "    d_backward growth     : +%13 entries (%14 -> %15, unbounded on pan/zoom!)" )
        .arg( meanOf( firstQuarterMs ), 0, 'f', 2 )
        .arg( percentile( firstQuarterMs, 50 ), 0, 'f', 2 )
        .arg( percentile( firstQuarterMs, 95 ), 0, 'f', 2 )
        .arg( meanOf( lastQuarterMs ), 0, 'f', 2 )
        .arg( percentile( lastQuarterMs, 50 ), 0, 'f', 2 )
        .arg( percentile( lastQuarterMs, 95 ), 0, 'f', 2 )
        .arg( rssEndKb - rssStartKb )
        .arg( rssStartKb )
        .arg( rssEndKb )
        .arg( fdEnd - fdStart )
        .arg( fdStart )
        .arg( fdEnd )
        .arg( backEnd - backStart )
        .arg( backStart )
        .arg( backEnd );

    // Assert zero file descriptor leaks across hundreds of open()/close() cycles
    QVERIFY2( std::abs( fdEnd - fdStart ) <= 2, "File descriptor leak detected during FourDScope3 soak test!" );
    // FourDScope3 now observes plane area pan/zoom and caps d_backward at <= 100 entries
    QVERIFY( backEnd > backStart );
    QVERIFY( backEnd <= size_t( 100 ) );

    scope->close();
    delete scope;
    QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );

    // Also audit PolyScope3 long-session pan/zoom + click soak (verifying unbounded d_backward accumulation)
    TestablePolyScope3* poly = new TestablePolyScope3( &sup, d_trosy, d_pro );
    poly->resize( 1400, 900 );
    poly->show();
    QTest::qWait( 20 );
    ViewAreaMdl* polyArea = poly->planeViewer()->getViewArea();
    const size_t polyBackStart = poly->backwardSize();
    for( int step = 0; step < 240; ++step )
    {
        if( step % 2 == 0 )
        {
            const AmidePeakEntry& pk = d_amidePeaks[ size_t( step ) % d_amidePeaks.size() ];
            QTest::mouseClick( poly->glyphWidget(), Qt::LeftButton, Qt::NoModifier,
                               ppmToLexiPixel( polyArea, pk.hn, pk.n ) );
        }
        else
        {
            PpmRange rx = polyArea->getRange( DimX );
            PpmRange ry = polyArea->getRange( DimY );
            rx.move( ( step % 4 == 1 ) ? 0.04 : -0.04 );
            polyArea->setRange( rx, ry );
        }
        (void)poly->glyphWidget()->grab();
    }
    const size_t polyBackEnd = poly->backwardSize();
    qInfo().noquote() << QString(
        "  PolyScope3 80-step soak: d_backward grew %1 -> %2 (+%3 entries, handleBackward disabled -> unbounded!)" )
        .arg( polyBackStart )
        .arg( polyBackEnd )
        .arg( polyBackEnd - polyBackStart );
    QVERIFY( polyBackEnd > polyBackStart );
    QVERIFY( polyBackEnd <= size_t( 100 ) );

    poly->close();
    delete poly;
    QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );
}


void TestScopePerf::testSpecNoiseModelAndAdaptiveContours()
{
    QTemporaryDir cacheDir;
    QVERIFY( cacheDir.isValid() );
    qputenv( "CARA_NOISE_CACHE_DIR", cacheDir.path().toLocal8Bit() );
    SpecNoiseManager::clearMemoryCache();

    // 1) Synthetic 2D spectrum (256 x 128) with known thermal noise sigma=100,
    //    a vertical t1-noise stripe at x in [60..63] (sigma=650), and two real cross-peaks:
    //    - Peak A at clean coords (180, 70) amplitude = +3500
    //    - Peak B inside t1-noise stripe (61, 40) amplitude = +4500 (well above stripe threshold ~2300)
    const int nx = 256, ny = 128;
    ScaleVector sv2( 2 );
    sv2[ 0 ] = Scale( 10.0, 6.0, AtomType::H1, Scale::Unfolded, nx );
    sv2[ 1 ] = Scale( 130.0, 105.0, AtomType::N15, Scale::Unfolded, ny );

    const QString raw2dPath = cacheDir.path() + "/synth2d.bin";
    {
        std::mt19937 rng( 42 );
        std::normal_distribution<float> baseDist( 0.0f, 100.0f );
        std::normal_distribution<float> stripeDist( 0.0f, 650.0f );
        std::vector<float> cells( size_t( nx * ny ), 0.0f );

        for( int y = 0; y < ny; ++y )
        {
            for( int x = 0; x < nx; ++x )
            {
                const bool inStripe = ( x >= 60 && x <= 63 );
                cells[ size_t( y * nx + x ) ] = inStripe ? stripeDist( rng ) : baseDist( rng );
            }
        }
        // Inject smooth 2D Gaussian peaks: Peak A (clean, 180,70), Peak B (inside t1 stripe, 61,40),
        // plus a crowded protein-like band of 32 extra cross-peaks across x in [140..210], y in [20..105]
        // to verify that dense localized peak bands NEVER produce false "mountain" t1-noise elevations!
        for( int dy = -3; dy <= 3; ++dy )
        {
            for( int dx = -3; dx <= 3; ++dx )
            {
                const float g = std::exp( -0.5f * float( dx * dx + dy * dy ) );
                cells[ size_t( ( 70 + dy ) * nx + ( 180 + dx ) ) ] += 3500.0f * g;
                cells[ size_t( ( 40 + dy ) * nx + ( 61 + dx ) ) ] += 4500.0f * g;
            }
        }
        std::uniform_int_distribution<int> pxDist( 140, 210 );
        std::uniform_int_distribution<int> pyDist( 22, 105 );
        std::uniform_real_distribution<float> ampDist( 2500.0f, 7500.0f );
        for( int p = 0; p < 32; ++p )
        {
            const int px = pxDist( rng );
            const int py = pyDist( rng );
            const float amp = ampDist( rng );
            for( int dy = -3; dy <= 3; ++dy )
            {
                for( int dx = -3; dx <= 3; ++dx )
                {
                    const float g = std::exp( -0.5f * float( dx * dx + dy * dy ) );
                    cells[ size_t( ( py + dy ) * nx + ( px + dx ) ) ] += amp * g;
                }
            }
        }
        QFile f( raw2dPath );
        QVERIFY( f.open( QIODevice::WriteOnly | QIODevice::Truncate ) );
        f.write( reinterpret_cast<const char*>( cells.data() ), qint64( cells.size() * sizeof( float ) ) );
    }

    Root::Ref<RawLinearSpectrum> spec2d = new RawLinearSpectrum( raw2dPath.toLocal8Bit(), sv2 );
    Root::Ref<SpecNoiseProfile> prof2d = SpecNoiseManager::getProfile( spec2d );
    QVERIFY( prof2d != nullptr );
    QVERIFY( prof2d->hasFullProjections() );

    // (a) Global baseSigma accurately recovers thermal sigma=100 despite t1 stripe and strong peaks
    const Amplitude baseSig2d = prof2d->getBaseSigma();
    qInfo().noquote() << QString(
        "\n[SPEC NOISE & ADAPTIVE CONTOUR VERIFICATION]\n"
        "  2D Synthetic (true sigma=100, stripe=650): estimated baseSigma=%1, stripeSigma(x=61)=%2, cleanSigma(x=120)=%3" )
        .arg( baseSig2d, 0, 'f', 2 )
        .arg( prof2d->getLocalSigma( Root::Point( 61, 80 ) ), 0, 'f', 2 )
        .arg( prof2d->getLocalSigma( Root::Point( 120, 80 ) ), 0, 'f', 2 );
    QVERIFY2( baseSig2d > 85.0f && baseSig2d < 120.0f, "Global baseSigma deviated from true Gaussian sigma=100" );

    // (b & e) Clean baseline points AND the entire crowded 33-peak band [135..215] return EXACT constant baseSigma
    // (zero false "mountains"!), while the true edge-to-edge t1 stripe returns elevated sigma (~650)
    QCOMPARE( prof2d->getLocalSigma( Root::Point( 120, 80 ) ), baseSig2d );
    for( int x = 135; x <= 215; ++x )
        QCOMPARE( prof2d->getLocalSigma( Root::Point( x, 80 ) ), baseSig2d );
    QVERIFY( prof2d->getLocalSigma( Root::Point( 61, 80 ) ) > 400.0f );
    // Local ridge-aware SNR suppresses a +900 artifact inside the t1 stripe (SNR < 2.5) while scoring +900 in clean region at SNR ~ 9!
    QVERIFY( prof2d->getSignalToNoise( Root::Point( 61, 80 ), 900.0f ) < 2.5f );
    QVERIFY( prof2d->getSignalToNoise( Root::Point( 120, 80 ), 900.0f ) > 7.0f );

    // (d) Disk cache persistence: clear memory cache and reload from .cnoise on disk
    SpecNoiseManager::clearMemoryCache();
    Root::Ref<SpecNoiseProfile> prof2dReloaded = SpecNoiseManager::getProfile( spec2d );
    QVERIFY( prof2dReloaded != nullptr );
    QVERIFY( std::fabs( prof2dReloaded->getBaseSigma() - baseSig2d ) < 0.01f );
    QCOMPARE( prof2dReloaded->getLocalSigma( Root::Point( 61, 80 ) ), prof2d->getLocalSigma( Root::Point( 61, 80 ) ) );

    // (c & d) Render 2D plane + 1D slices in PlaneGrid: verify faded 75%-transparent contours in t1 stripe,
    //         full-bright 100% contours on clean Peak A, and cached dashed 1D slice noise bounds!
    QWidget host;
    host.resize( 900, 700 );
    PlaneGrid* grid = new PlaneGrid( &host, DimX, DimY );
    grid->setGeometry( 0, 0, 900, 700 );
    grid->setSpectrum( spec2d );
    grid->fitWindow();
    host.show();
    QTest::qWait( 20 );

    const QImage rendered = grid->getPlaneViewer()->grab().toImage();
    ViewAreaMdl3* area = grid->getPlaneViewer()->getArea();
    auto maxRedNearPpm = [&]( PPM px, PPM py, int rad ) {
        const int cx = qRound( area->toPoints( px, DimX ) );
        const int cy = qRound( area->toPoints( py, DimY ) );
        int best = 0;
        for( int dy = -rad; dy <= rad; ++dy )
        {
            for( int dx = -rad; dx <= rad; ++dx )
            {
                const int x = cx + dx, y = cy + dy;
                if( x >= 0 && x < rendered.width() && y >= 0 && y < rendered.height() )
                    best = std::max( best, qRed( rendered.pixel( x, y ) ) );
            }
        }
        return best;
    };

    // Clean Peak A at sample (180, 70) must render at full bright red (255)
    const int cleanPeakRed = maxRedNearPpm( sv2[ 0 ].getFreq( 180 ), sv2[ 1 ].getFreq( 70 ), 10 );
    QVERIFY2( cleanPeakRed >= 220, "Clean cross-peak contour should render at full brightness" );

    // Scan along t1-noise stripe x=61 away from Peak B (y in [70..115]): noise-band contours are drawn faded (alpha=64 -> red ~64 on black!)
    int maxStripeNoiseRed = 0;
    for( int sy = 75; sy <= 115; ++sy )
        maxStripeNoiseRed = std::max( maxStripeNoiseRed, maxRedNearPpm( sv2[ 0 ].getFreq( 61 ), sv2[ 1 ].getFreq( sy ), 3 ) );
    qInfo().noquote() << QString( "  Faded stripe pixel maxRed=%1 (expected ~64 on black) vs clean peak maxRed=%2" )
        .arg( maxStripeNoiseRed ).arg( cleanPeakRed );
    QVERIFY2( maxStripeNoiseRed >= 30 && maxStripeNoiseRed <= 130,
              "Noise-band contours should be drawn faded (60-80% transparent), neither invisible nor full bright!" );

    // Move cursor to (180, 70) so 1D slices update and verify SliceView3 noise threshold + dashed rendering
    QTest::mouseClick( grid->getPlaneViewer(), Qt::LeftButton, Qt::NoModifier,
                       QPoint( qRound( area->toPoints( sv2[ 0 ].getFreq( 180 ), DimX ) ),
                               qRound( area->toPoints( sv2[ 1 ].getFreq( 70 ), DimY ) ) ) );
    const QImage sliceImg = grid->getSliceViewerX()->grab().toImage();
    QVERIFY( countNonBlackPixels( sliceImg ) > 50 );

    // 2) Synthetic 3D spectrum (48 x 48 x 48) with noisy 2D plane at z=15 (sigma=550 vs baseline 100)
    ScaleVector sv3( 3 );
    sv3[ 0 ] = Scale( 10.0, 6.0, AtomType::H1, Scale::Unfolded, 48 );
    sv3[ 1 ] = Scale( 130.0, 105.0, AtomType::N15, Scale::Unfolded, 48 );
    sv3[ 2 ] = Scale( 70.0, 15.0, AtomType::C13, Scale::Unfolded, 48 );
    const QString raw3dPath = cacheDir.path() + "/synth3d.bin";
    {
        std::mt19937 rng3( 1337 );
        std::normal_distribution<float> b3( 0.0f, 100.0f );
        std::normal_distribution<float> p3( 0.0f, 550.0f );
        std::vector<float> c3( 48 * 48 * 48, 0.0f );
        for( int z = 0; z < 48; ++z )
            for( int y = 0; y < 48; ++y )
                for( int x = 0; x < 48; ++x )
                    c3[ size_t( ( z * 48 + y ) * 48 + x ) ] = ( z == 15 ) ? p3( rng3 ) : b3( rng3 );
        QFile f( raw3dPath );
        QVERIFY( f.open( QIODevice::WriteOnly | QIODevice::Truncate ) );
        f.write( reinterpret_cast<const char*>( c3.data() ), qint64( c3.size() * sizeof( float ) ) );
    }
    Root::Ref<RawLinearSpectrum> spec3d = new RawLinearSpectrum( raw3dPath.toLocal8Bit(), sv3 );
    Root::Ref<SpecNoiseProfile> prof3d = SpecNoiseManager::getProfile( spec3d );
    QVERIFY( prof3d != nullptr );
    QVERIFY( prof3d->getBaseSigma() > 80.0f && prof3d->getBaseSigma() < 125.0f );
    QCOMPARE( prof3d->getLocalSigma( Root::Point( 20, 20, 5 ) ), prof3d->getBaseSigma() );
    QVERIFY( prof3d->getLocalSigma( Root::Point( 20, 20, 15 ) ) > 380.0f );

    // 3) Real Ubiquitin 2D TROSY & 4D nC-NOESY (NUS) noise floor & flat 1D slice projection checks (when local dataset available)
    if( d_trosy && d_noesy4D )
    {
        Amplitude sigTrosy = 0.0f;
        const Amplitude baseThTrosy = SpecNoiseManager::estimateAutoBaseThreshold( d_trosy, 2048 * 1024, &sigTrosy );
        qInfo().noquote() << QString( "  Ubiquitin 2D TROSY: sigma_base=%1, autoBaseThreshold(2048x1024)=%2" )
            .arg( sigTrosy, 0, 'f', 2 ).arg( baseThTrosy, 0, 'f', 2 );
        QVERIFY( sigTrosy > 4.0f && sigTrosy < 8.0f );
        QVERIFY( baseThTrosy > 18.0f && baseThTrosy < 40.0f );

        // Zoomed horizontal 1D slice across amide & sidechain window (10.5..6.0 ppm) at N=110.694 ppm must have ZERO false mountains!
        {
            PpmPoint originTrosy( 9.192, 110.694 );
            Root::Ref<SpecProjector> trosySliceX = new SpecProjector( d_trosy, DimX, originTrosy );
            const Sample iStart = trosySliceX->getScale( DimX ).getIndex( 10.5 );
            const Sample iEnd = trosySliceX->getScale( DimX ).getIndex( 6.0 );
            Root::Cube sliceCube( 1 );
            sliceCube[ 0 ] = Root::Range( std::min( iStart, iEnd ), std::max( iStart, iEnd ) );
            Rotation rot1( 1 );
            rot1[ 0 ] = 0;
            Buffer trosySliceBuf;
            trosySliceX->fillBuffer( trosySliceBuf, rot1, sliceCube );
            const SliceNoise1D snTrosy = SpecNoiseManager::evaluateSliceNoise( trosySliceX, trosySliceBuf );
            QVERIFY2( !snTrosy.hasElevated, "TROSY amide 1D slice (10.5..6.0 ppm) must NOT have false mountain elevations!" );
            QVERIFY( std::fabs( snTrosy.baseThreshold - baseThTrosy ) < 0.5f );
        }

        Amplitude sig4D = 0.0f;
        const Amplitude baseTh4D = SpecNoiseManager::estimateAutoBaseThreshold( d_noesy4D, 128 * 128, &sig4D );
        qInfo().noquote() << QString( "  Ubiquitin 4D nC-NOESY (NUS): sigma_base=%1, autoBaseThreshold(128x128)=%2" )
            .arg( sig4D, 0, 'f', 1 ).arg( baseTh4D, 0, 'f', 1 );
        QVERIFY2( sig4D > 5500.0f && sig4D < 9500.0f, "4D NUS baseline RMS sigma should reflect true quiet-block RMS (~7400)" );
        QVERIFY2( baseTh4D > 38000.0f && baseTh4D < 52000.0f, "4D NUS autoBaseThreshold(128x128) must match empirical ~45000 noise floor onset!" );

        // Verify empty baseline 4D Ortho plane (HN=9.192, N=110.694) has flat baseline noise
        {
            PpmPoint emptyPt( 9.192, 110.694, 1.0, 20.0 );
            Root::Ref<SpecProjector> orthoEmpty = new SpecProjector( d_noesy4D, DimZ, DimW, emptyPt );
            Root::Cube planeCube( 2 );
            planeCube[ 0 ] = Root::Range( 0, orthoEmpty->getScale( DimX ).getSampleCount() - 1 );
            planeCube[ 1 ] = Root::Range( 0, orthoEmpty->getScale( DimY ).getSampleCount() - 1 );
            Rotation rot2( 2 );
            rot2[ 0 ] = 0;
            rot2[ 1 ] = 1;
            Buffer emptyPlaneBuf;
            orthoEmpty->fillBuffer( emptyPlaneBuf, rot2, planeCube );
            const PlaneNoiseGrid2D pnEmpty = SpecNoiseManager::evaluatePlaneNoise( orthoEmpty, emptyPlaneBuf );
            QVERIFY( !pnEmpty.hasElevated );
            QVERIFY( std::fabs( pnEmpty.baseThreshold - baseTh4D ) < 1.0f );

            Root::Ref<SpecProjector> orthoSlice = new SpecProjector( orthoEmpty, DimX, PpmPoint( 1.0, 20.0 ) );
            Root::Cube sc1( 1 );
            sc1[ 0 ] = Root::Range( 0, orthoSlice->getScale( DimX ).getSampleCount() - 1 );
            Rotation r1( 1 );
            r1[ 0 ] = 0;
            Buffer orthoSliceBuf;
            orthoSlice->fillBuffer( orthoSliceBuf, r1, sc1 );
            const SliceNoise1D snOrtho = SpecNoiseManager::evaluateSliceNoise( orthoSlice, orthoSliceBuf );
            QVERIFY( !snOrtho.hasElevated );
            QVERIFY( std::fabs( snOrtho.baseThreshold - pnEmpty.baseThreshold ) < 1.0f );
        }
    }

    // 4) ContourParamDlg "in sigmas" checkbox default, live conversion on toggle, and below-noise confirmation guard
    ContourView3::Params cp = grid->getContourParams();
    QVERIFY( cp.d_baseThreshold > 250.0f );
    QVERIFY( cp.d_baseSigma > 80.0f );
    QVERIFY( cp.d_inSigmas );
    bool sawBaseLabel = false;
    bool sawInSigmasDefaultChecked = false;
    bool sawLiveToggleConversion = false;
    bool sawWarningFirstTry = false;
    int stepModal = 0;
    QTimer modalDriver;
    modalDriver.setInterval( 15 );
    QObject::connect( &modalDriver, &QTimer::timeout, [&]() {
        QWidget* modal = QApplication::activeModalWidget();
        if( !modal )
            return;
        if( QMessageBox* mb = qobject_cast<QMessageBox*>( modal ) )
        {
            if( stepModal == 1 )
            {
                sawWarningFirstTry = true;
                stepModal = 2;
                QAbstractButton* noBtn = mb->button( QMessageBox::No );
                if( noBtn )
                    noBtn->click();
            }
            else if( stepModal == 3 )
            {
                stepModal = 4;
                QAbstractButton* yesBtn = mb->button( QMessageBox::Yes );
                if( yesBtn )
                    yesBtn->click();
            }
            return;
        }
        if( QDialog* dlg = qobject_cast<QDialog*>( modal ) )
        {
            if( stepModal == 0 )
            {
                QLabel* lbl = dlg->findChild<QLabel*>( "EstimatedBaseNoiseLabel" );
                if( lbl && lbl->text().contains( "sigma" ) )
                    sawBaseLabel = true;

                QCheckBox* sigChk = dlg->findChild<QCheckBox*>( "ThresholdInSigmasCheck" );
                QLineEdit* thEdit = dlg->findChild<QLineEdit*>( "ThresholdLineEdit" );
                if( sigChk && thEdit )
                {
                    sawInSigmasDefaultChecked = sigChk->isChecked();
                    const double initSigVal = thEdit->text().toDouble();
                    // Uncheck "in sigmas" -> field immediately converts to intensity (~cp.d_baseThreshold)
                    sigChk->setChecked( false );
                    const double asIntensity = thEdit->text().toDouble();
                    // Re-check "in sigmas" -> field immediately converts back to sigmas!
                    sigChk->setChecked( true );
                    const double backToSigmas = thEdit->text().toDouble();
                    if( std::fabs( initSigVal - double( cp.d_baseThreshold ) / double( cp.d_baseSigma ) ) < 0.05 &&
                        std::fabs( asIntensity - double( cp.d_baseThreshold ) ) < 1.5 &&
                        std::fabs( backToSigmas - initSigVal ) < 0.05 )
                    {
                        sawLiveToggleConversion = true;
                    }
                    // Enter 50% of base noise in sigmas -> unchecks Auto Level and triggers below-noise warning!
                    const double halfBaseSigmas = 0.5 * double( cp.d_baseThreshold ) / double( cp.d_baseSigma );
                    thEdit->setText( QString::number( halfBaseSigmas, 'g', 5 ) );
                }
                stepModal = 1;
                QMetaObject::invokeMethod( dlg, "accept", Qt::QueuedConnection );
            }
            else if( stepModal == 2 )
            {
                stepModal = 3;
                QMetaObject::invokeMethod( dlg, "accept", Qt::QueuedConnection );
            }
        }
    } );
    modalDriver.start();
    const bool accepted = ContourParamDlg::setParams( &host, cp );
    modalDriver.stop();

    QVERIFY( accepted );
    QVERIFY( sawBaseLabel );
    QVERIFY2( sawInSigmasDefaultChecked, "'in sigmas' checkbox must be checked by default" );
    QVERIFY2( sawLiveToggleConversion, "Toggling 'in sigmas' must immediately convert Threshold between sigmas and intensity" );
    QVERIFY( sawWarningFirstTry );
    QVERIFY( !cp.d_auto );
    QVERIFY( cp.d_inSigmas );
    QVERIFY( std::fabs( cp.d_threshold - cp.d_baseThreshold * 0.5f ) < 2.5f );

    host.close();
    qunsetenv( "CARA_NOISE_CACHE_DIR" );
}

int main( int argc, char** argv )
{
    Root::Application app( argc, argv );
    TestScopePerf tc;
    return QTest::qExec( &tc, argc, argv );
}

#include "test_scope_perf.moc"
