#include <QtTest/QtTest>
#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <set>
#include <vector>

#include <Root/Application.h>
#include <Lexi/MainWindow.h>
#include <Spec/Repository.h>
#include <Spec/Project.h>
#include <Spec/SpinMatcher.h>
#include <Spec/SpinPointSpace.h>
#include <Spec/SpinSpace.h>
#include <Spec/RangeFilterSpace.h>
#include <Spec/MemSpectrum.h>
#include <Spec/SpectrumPeer.h>
#include <Spec/PointMdl.h>
#include <Spec/CubeMdl.h>
#include <Spec/SpecProjector.h>
#include <SpecView3/GenericScope.h>
#include <SpecView3/ContourParamDlg.h>
#include <SpecView3/PlaneGrid.h>
#include <SpecView3/SpinPointView3.h>
#include <Dlg.h>
#include <ProposeSpinDlg.h>
#include <AidaApplication.h>

void AidaApplication::save( Spec::Repository* rep, const char* path )
{
    if( rep )
        rep->saveToFile( path );
}

using namespace Spec;

namespace
{

SpectrumType::Step makeStep( AtomType atom, Root::Index hops, Dimension dim,
                             const char* text = "", bool rep = false )
{
    SpectrumType::Step s;
    s.d_atom = atom;
    s.d_hops = hops;
    s.d_dim = dim;
    s.d_repeat = rep;
    s.d_text = text;
    return s;
}

Spin* addSysSpin( SpinBase* sb, SpinSystem* sys, AtomType atom, PPM shift, const char* tag = 0 )
{
    Spin* sp = sb->addSpin( atom, shift );
    if( tag && *tag )
    {
        SpinLabel lbl;
        SpinLabel::parse( tag, lbl );
        sb->setLabel( sp, lbl );
    }
    if( sys )
    {
        const bool ok = sb->assignSpin( sys, sp );
        Q_ASSERT( ok );
        Q_UNUSED( ok );
    }
    return sp;
}

SpectrumPeer* addDummySpec( Project* pro, SpectrumType* st, const char* name,
                            const std::vector< std::pair<PPM, PPM> >& ranges,
                            const Rotation& fileToView = Rotation() )
{
    const Dimension dim = st->getDimCount();
    ScaleVector sv( dim );
    if( fileToView.empty() )
    {
        for( Dimension d = 0; d < dim; d++ )
            sv[ d ] = Scale( ranges[ d ].first, ranges[ d ].second,
                             st->getColor( d ), Scale::Unfolded, 64 );
    }else
    {
        for( Dimension view = 0; view < dim; view++ )
        {
            const Dimension specDim = fileToView[ view ];
            sv[ specDim ] = Scale( ranges[ view ].first, ranges[ view ].second,
                                   st->getColor( view ), Scale::Unfolded, 64 );
        }
    }
    Root::Ref<MemSpectrum> mem = new MemSpectrum( sv );
    Root::Ref<SpectrumPeer> peer = new SpectrumPeer( mem, "" );
    peer->setName( name );
    if( !fileToView.empty() )
    {
        for( Dimension view = 0; view < dim; view++ )
            peer->setRotation( view, fileToView[ view ] );
    }
    peer->setType( st );
    pro->addSpectrum( peer );
    return peer;
}

std::vector<SpinSpace::Element> collectVisible( SpinSpace* sp, bool includeHidden = false )
{
    std::vector<SpinSpace::Element> out;
    for( SpinSpace::Iterator it = sp->begin(); it != sp->end(); ++it )
    {
        SpinSpace::Element e;
        sp->fetch( it, e );
        if( e.isGhost() )
            continue;
        if( !includeHidden && !e.isInfer() && e.isHidden() )
            continue;
        out.push_back( e );
    }
    return out;
}

bool containsPoint2D( const std::vector<SpinSpace::Element>& elems, Spin* s0, Spin* s1 )
{
    for( const SpinSpace::Element& e : elems )
    {
        if( e.d_point[ 0 ] == s0 && e.d_point[ 1 ] == s1 )
            return true;
    }
    return false;
}

bool containsPoint3D( const std::vector<SpinSpace::Element>& elems, Spin* s0, Spin* s1, Spin* s2 )
{
    for( const SpinSpace::Element& e : elems )
    {
        if( e.d_point[ 0 ] == s0 && e.d_point[ 1 ] == s1 && e.d_point[ 2 ] == s2 )
            return true;
    }
    return false;
}

bool containsPoint4D( const std::vector<SpinSpace::Element>& elems,
                      Spin* s0, Spin* s1, Spin* s2, Spin* s3 )
{
    for( const SpinSpace::Element& e : elems )
    {
        if( e.d_point[ 0 ] == s0 && e.d_point[ 1 ] == s1 &&
            e.d_point[ 2 ] == s2 && e.d_point[ 3 ] == s3 )
            return true;
    }
    return false;
}

void populateStandardResidueLibrary( Repository* rep )
{
    rep->reloadEmpty();
    TypeBase* tb = rep->getTypes();

    // Generic backbone BB
    ResidueType* bb = rep->addResidueType( "Backbone", "BB", "X" );
    Atom* bbN = bb->addAtom( "N", AtomType::N15 );
    Atom* bbH = bb->addAtom( "H", AtomType::H1 );
    Atom* bbCA = bb->addAtom( "CA", AtomType::C13 );
    Atom* bbC = bb->addAtom( "C", AtomType::C13 );
    Atom* bbCB = bb->addAtom( "CB", AtomType::C13 );
    AtomGroup* bbGHA = bb->addGroup( "HA" );
    Atom* bbHA2 = bb->addAtom( "HA2", AtomType::H1, 1, bbGHA );
    Atom* bbHA3 = bb->addAtom( "HA3", AtomType::H1, 1, bbGHA );
    AtomGroup* bbGHB = bb->addGroup( "HB" );
    Atom* bbHB2 = bb->addAtom( "HB2", AtomType::H1, 1, bbGHB );
    Atom* bbHB3 = bb->addAtom( "HB3", AtomType::H1, 1, bbGHB );
    bb->link( bbN, bbH );
    bb->link( bbN, bbCA );
    bb->link( bbCA, bbC );
    bb->link( bbCA, bbCB );
    bb->link( bbCA, bbHA2 );
    bb->link( bbCA, bbHA3 );
    bb->link( bbCB, bbHB2 );
    bb->link( bbCB, bbHB3 );
    tb->setGenSys( bb );
    tb->setTerms( "N", "C" );

    // ILE
    ResidueType* ile = rep->addResidueType( "Isoleucine", "ILE", "I" );
    Atom* iN = ile->addAtom( "N", AtomType::N15 );
    Atom* iH = ile->addAtom( "H", AtomType::H1 );
    Atom* iCA = ile->addAtom( "CA", AtomType::C13 );
    Atom* iHA = ile->addAtom( "HA", AtomType::H1 );
    Atom* iC = ile->addAtom( "C", AtomType::C13 );
    Atom* iCB = ile->addAtom( "CB", AtomType::C13 );
    Atom* iHB = ile->addAtom( "HB", AtomType::H1 );
    Atom* iCG1 = ile->addAtom( "CG1", AtomType::C13 );
    AtomGroup* iGHG1 = ile->addGroup( "HG1" );
    Atom* iHG12 = ile->addAtom( "HG12", AtomType::H1, 1, iGHG1 );
    Atom* iHG13 = ile->addAtom( "HG13", AtomType::H1, 1, iGHG1 );
    Atom* iCG2 = ile->addAtom( "CG2", AtomType::C13 );
    Atom* iHG2 = ile->addAtom( "HG2", AtomType::H1, 3 );
    Atom* iCD1 = ile->addAtom( "CD1", AtomType::C13 );
    Atom* iHD1 = ile->addAtom( "HD1", AtomType::H1, 3 );
    ile->link( iN, iH );
    ile->link( iN, iCA );
    ile->link( iCA, iHA );
    ile->link( iCA, iC );
    ile->link( iCA, iCB );
    ile->link( iCB, iHB );
    ile->link( iCB, iCG1 );
    ile->link( iCB, iCG2 );
    ile->link( iCG1, iHG12 );
    ile->link( iCG1, iHG13 );
    ile->link( iCG1, iCD1 );
    ile->link( iCG2, iHG2 );
    ile->link( iCD1, iHD1 );
    SystemType* stIle = rep->addSystemType( "ILE" );
    tb->setResiType( stIle, ile );
    tb->setSysType( ile, stIle );

    // VAL
    ResidueType* val = rep->addResidueType( "Valine", "VAL", "V" );
    Atom* vN = val->addAtom( "N", AtomType::N15 );
    Atom* vH = val->addAtom( "H", AtomType::H1 );
    Atom* vCA = val->addAtom( "CA", AtomType::C13 );
    Atom* vHA = val->addAtom( "HA", AtomType::H1 );
    Atom* vC = val->addAtom( "C", AtomType::C13 );
    Atom* vCB = val->addAtom( "CB", AtomType::C13 );
    Atom* vHB = val->addAtom( "HB", AtomType::H1 );
    AtomGroup* vGHG = val->addGroup( "HG" );
    Atom* vCG1 = val->addAtom( "CG1", AtomType::C13 );
    Atom* vHG1 = val->addAtom( "HG1", AtomType::H1, 3, vGHG );
    Atom* vCG2 = val->addAtom( "CG2", AtomType::C13 );
    Atom* vHG2 = val->addAtom( "HG2", AtomType::H1, 3, vGHG );
    val->link( vN, vH );
    val->link( vN, vCA );
    val->link( vCA, vHA );
    val->link( vCA, vC );
    val->link( vCA, vCB );
    val->link( vCB, vHB );
    val->link( vCB, vCG1 );
    val->link( vCB, vCG2 );
    val->link( vCG1, vHG1 );
    val->link( vCG2, vHG2 );
    SystemType* stVal = rep->addSystemType( "VAL" );
    tb->setResiType( stVal, val );
    tb->setSysType( val, stVal );

    // THR
    ResidueType* thr = rep->addResidueType( "Threonine", "THR", "T" );
    Atom* tN = thr->addAtom( "N", AtomType::N15 );
    Atom* tH = thr->addAtom( "H", AtomType::H1 );
    Atom* tCA = thr->addAtom( "CA", AtomType::C13 );
    Atom* tHA = thr->addAtom( "HA", AtomType::H1 );
    Atom* tC = thr->addAtom( "C", AtomType::C13 );
    Atom* tCB = thr->addAtom( "CB", AtomType::C13 );
    Atom* tHB = thr->addAtom( "HB", AtomType::H1 );
    Atom* tCG2 = thr->addAtom( "CG2", AtomType::C13 );
    Atom* tHG2 = thr->addAtom( "HG2", AtomType::H1, 3 );
    thr->link( tN, tH );
    thr->link( tN, tCA );
    thr->link( tCA, tHA );
    thr->link( tCA, tC );
    thr->link( tCA, tCB );
    thr->link( tCB, tHB );
    thr->link( tCB, tCG2 );
    thr->link( tCG2, tHG2 );
    SystemType* stThr = rep->addSystemType( "THR" );
    tb->setResiType( stThr, thr );
    tb->setSysType( thr, stThr );

    // PRO (no amide H atom!)
    ResidueType* proRt = rep->addResidueType( "Proline", "PRO", "P" );
    Atom* pN = proRt->addAtom( "N", AtomType::N15 );
    Atom* pCA = proRt->addAtom( "CA", AtomType::C13 );
    Atom* pHA = proRt->addAtom( "HA", AtomType::H1 );
    Atom* pC = proRt->addAtom( "C", AtomType::C13 );
    Atom* pCB = proRt->addAtom( "CB", AtomType::C13 );
    Atom* pCG = proRt->addAtom( "CG", AtomType::C13 );
    Atom* pCD = proRt->addAtom( "CD", AtomType::C13 );
    AtomGroup* pGHD = proRt->addGroup( "HD" );
    Atom* pHD2 = proRt->addAtom( "HD2", AtomType::H1, 1, pGHD );
    Atom* pHD3 = proRt->addAtom( "HD3", AtomType::H1, 1, pGHD );
    proRt->link( pN, pCA );
    proRt->link( pN, pCD );
    proRt->link( pCA, pHA );
    proRt->link( pCA, pC );
    proRt->link( pCA, pCB );
    proRt->link( pCB, pCG );
    proRt->link( pCG, pCD );
    proRt->link( pCD, pHD2 );
    proRt->link( pCD, pHD3 );
    SystemType* stPro = rep->addSystemType( "PRO" );
    tb->setResiType( stPro, proRt );
    tb->setSysType( proRt, stPro );

    // GLY (used for perdeuterated amide-only donor test)
    ResidueType* gly = rep->addResidueType( "Glycine", "GLY", "G" );
    Atom* gN = gly->addAtom( "N", AtomType::N15 );
    Atom* gH = gly->addAtom( "H", AtomType::H1 );
    Atom* gCA = gly->addAtom( "CA", AtomType::C13 );
    Atom* gC = gly->addAtom( "C", AtomType::C13 );
    AtomGroup* gGHA = gly->addGroup( "HA" );
    Atom* gHA2 = gly->addAtom( "HA2", AtomType::H1, 1, gGHA );
    Atom* gHA3 = gly->addAtom( "HA3", AtomType::H1, 1, gGHA );
    gly->link( gN, gH );
    gly->link( gN, gCA );
    gly->link( gCA, gC );
    gly->link( gCA, gHA2 );
    gly->link( gCA, gHA3 );
    SystemType* stGly = rep->addSystemType( "GLY" );
    tb->setResiType( stGly, gly );
    tb->setSysType( gly, stGly );
}

} // namespace

class TestSpinLinksND : public QObject
{
    Q_OBJECT

private slots:
    void testElementRotationLinkFlags();
    void test2dNoesyAndProjected2dNoesy();
    void test3dN15AndC13Noesy();
    void test4dNcCcNnNoesyAndLiveUpdates();
    void testRealUbiquitin4dProject();
    void testBondedPairMatchingAndUnifiedDialog();
    void testShowLinksPromptAndExistingLinkHighlight();
    void testWindowNormalGeometryAndUnmaximize();
    void testMovableDialogsAndPopups();
};

void TestSpinLinksND::testElementRotationLinkFlags()
{
    Root::Ref<Repository> rep = new Repository();
    Root::Ref<Project> pro = new Project( rep, "rot_test" );
    rep->addProject( pro );
    SpinBase* sb = pro->getSpins();

    Spin* s0 = sb->addSpin( AtomType::H1, 9.50 );
    Spin* s1 = sb->addSpin( AtomType::N15, 127.5 );
    Spin* s2 = sb->addSpin( AtomType::H1, 0.68 );
    Spin* s3 = sb->addSpin( AtomType::C13, 22.19 );
    sb->link( s0, s2 );

    // 4D non-involutory 4-cycle used by FourDScope3 Ortho plane: (DimW, DimZ, DimX, DimY) = (3, 2, 0, 1)
    {
        SpinPoint pt4;
        pt4[ 0 ] = s0; pt4[ 1 ] = s1; pt4[ 2 ] = s2; pt4[ 3 ] = s3;
        SpinSpace::Element orig( pt4 );
        orig.setLink( DimX, DimZ, true ); // s0 <-> s2 at (0, 2)

        Rotation orthoRot( DimW, DimZ, DimX, DimY );
        SpinSpace::Element rotElem;
        rotElem.assign( orig, orthoRot );

        QCOMPARE( rotElem.d_point[ 0 ], s3 );
        QCOMPARE( rotElem.d_point[ 1 ], s2 );
        QCOMPARE( rotElem.d_point[ 2 ], s0 );
        QCOMPARE( rotElem.d_point[ 3 ], s1 );

        for( Dimension d1 = 0; d1 < 4; d1++ )
        {
            for( Dimension d2 = d1 + 1; d2 < 4; d2++ )
            {
                const bool expected =
                    ( rotElem.d_point[ d1 ] == s0 && rotElem.d_point[ d2 ] == s2 ) ||
                    ( rotElem.d_point[ d1 ] == s2 && rotElem.d_point[ d2 ] == s0 );
                QCOMPARE( rotElem.isLink( d1, d2 ), expected );
            }
        }
    }

    // 3D non-involutory 3-cycles (1, 2, 0) and (2, 0, 1)
    {
        SpinSpace::Element orig3( SpinPoint( s0, s2, s1 ) );
        orig3.setLink( DimX, DimY, true ); // s0 <-> s2 at (0, 1)

        Rotation cyc1( 3 );
        cyc1[ 0 ] = 1; cyc1[ 1 ] = 2; cyc1[ 2 ] = 0;
        SpinSpace::Element r1;
        r1.assign( orig3, cyc1 );
        QCOMPARE( r1.d_point[ 0 ], s2 );
        QCOMPARE( r1.d_point[ 1 ], s1 );
        QCOMPARE( r1.d_point[ 2 ], s0 );
        QVERIFY( r1.isLink( 0, 2 ) );
        QVERIFY( !r1.isLink( 0, 1 ) );
        QVERIFY( !r1.isLink( 1, 2 ) );

        Rotation cyc2( 3 );
        cyc2[ 0 ] = 2; cyc2[ 1 ] = 0; cyc2[ 2 ] = 1;
        SpinSpace::Element r2;
        r2.assign( orig3, cyc2 );
        QCOMPARE( r2.d_point[ 0 ], s1 );
        QCOMPARE( r2.d_point[ 1 ], s0 );
        QCOMPARE( r2.d_point[ 2 ], s2 );
        QVERIFY( r2.isLink( 1, 2 ) );
        QVERIFY( !r2.isLink( 0, 1 ) );
        QVERIFY( !r2.isLink( 0, 2 ) );
    }
}

void TestSpinLinksND::test2dNoesyAndProjected2dNoesy()
{
    Root::Ref<Repository> rep = new Repository();
    populateStandardResidueLibrary( rep );

    // 1) Homonuclear 2D NOESY: step 0 = Hnoe (dim 1), step 1 = Hacq (dim 0, hops = -1)
    Root::Ref<SpectrumType> st2d = new SpectrumType( "2D NOESY", 2 );
    st2d->setColor( 0, AtomType::H1 );
    st2d->setName( 0, "Hacq" );
    st2d->setColor( 1, AtomType::H1 );
    st2d->setName( 1, "Hnoe" );
    SpectrumType::Procedure p2d;
    p2d.push_back( makeStep( AtomType::H1, 0, 1, "Hnoe" ) );
    p2d.push_back( makeStep( AtomType::H1, -1, 0, "Hacq" ) );
    QVERIFY( st2d->setProc( p2d ) );
    rep->addSpectrumType( st2d );

    // 2) 2D N15-NOESY projection: step 0 = N (dim 1), step 1 = HN (dim undefined, hops 1), step 2 = Hnoe (dim 0, hops -1)
    Root::Ref<SpectrumType> st2dN = new SpectrumType( "2D N15-NOESY", 2 );
    st2dN->setColor( 0, AtomType::H1 );
    st2dN->setName( 0, "Hnoe" );
    st2dN->setColor( 1, AtomType::N15 );
    st2dN->setName( 1, "N" );
    SpectrumType::Procedure p2dN;
    p2dN.push_back( makeStep( AtomType::N15, 0, 1, "N" ) );
    p2dN.push_back( makeStep( AtomType::H1, 1, DimUndefined, "HN" ) );
    p2dN.push_back( makeStep( AtomType::H1, -1, 0, "Hnoe" ) );
    QVERIFY( st2dN->setProc( p2dN ) );
    rep->addSpectrumType( st2dN );

    Root::Ref<Project> pro = new Project( rep, "p2d" );
    rep->addProject( pro );
    Sequence* seq = pro->getSequence();
    Residue* r5 = new Residue( 5, rep->findResidueType( "VAL" ), 5 );
    Residue* r13 = new Residue( 13, rep->findResidueType( "ILE" ), 13 );
    seq->addResidue( r5 );
    seq->addResidue( r13 );

    SpinBase* sb = pro->getSpins();
    SpinSystem* sys5 = sb->addSystem( 5 );
    SpinSystem* sys13 = sb->addSystem( 13 );
    sb->assignSystem( sys5, r5 );
    sb->assignSystem( sys13, r13 );

    Spin* h13 = addSysSpin( sb, sys13, AtomType::H1, 9.515, "H" );
    Spin* n13 = addSysSpin( sb, sys13, AtomType::N15, 127.53, "N" );
    Spin* hg1_5 = addSysSpin( sb, sys5, AtomType::H1, 0.683, "HG1" );

    SpectrumPeer* spec2d = addDummySpec( pro, st2d, "NOESY2D", { { 10.5, -1.0 }, { 10.5, -1.0 } } );
    SpectrumPeer* spec2dN = addDummySpec( pro, st2dN, "N15NOESY2D", { { 10.5, -1.0 }, { 135.0, 100.0 } } );

    Root::Ref<SpinPointSpace> sps = new SpinPointSpace( sb, rep->getTypes(), true, false, true, false, true );
    sps->setSpec( spec2d );
    Root::Ref<SpecRotatedSpace> rot = new SpecRotatedSpace( sps, spec2d );
    Root::Ref<LinkFilterSpace> flt = new LinkFilterSpace( rot );

    // Live link creation in 2D NOESY -> symmetric cross-peaks (hg1_5, h13) and (h13, hg1_5)
    SpinLink* lnk = sb->link( h13, hg1_5 );
    std::vector<SpinSpace::Element> vis = collectVisible( flt, false );
    QCOMPARE( int( vis.size() ), 2 );
    QVERIFY( containsPoint2D( vis, hg1_5, h13 ) );
    QVERIFY( containsPoint2D( vis, h13, hg1_5 ) );

    // Hide link on spec2d -> hidden when showAll == false, visible when showAll == true
    sb->setVisible( lnk, false, spec2d );
    QCOMPARE( int( collectVisible( flt, false ).size() ), 0 );
    flt->showAll( true );
    QCOMPARE( int( collectVisible( flt, false ).size() ), 2 );
    flt->showAll( false );
    sb->setVisible( lnk, true, spec2d );
    QCOMPARE( int( collectVisible( flt, false ).size() ), 2 );

    // Unlink removes both cross-peaks
    sb->unlink( h13, hg1_5 );
    QCOMPARE( int( collectVisible( flt, false ).size() ), 0 );

    // 2D N15-NOESY projected link (N <-> Hnoe)
    sb->link( n13, hg1_5 );
    sps->setSpec( spec2dN );
    rot->setSpec( spec2dN );
    vis = collectVisible( flt, false );
    QCOMPARE( int( vis.size() ), 1 );
    QVERIFY( containsPoint2D( vis, hg1_5, n13 ) );
}

void TestSpinLinksND::test3dN15AndC13Noesy()
{
    Root::Ref<Repository> rep = new Repository();
    populateStandardResidueLibrary( rep );

    // 3D N15-NOESY: dims 0=HN(H1), 1=Hnoe(H1), 2=N(N15)
    Root::Ref<SpectrumType> st3dN = new SpectrumType( "3D N15-NOESY", 3 );
    st3dN->setColor( 0, AtomType::H1 );  st3dN->setName( 0, "HN" );
    st3dN->setColor( 1, AtomType::H1 );  st3dN->setName( 1, "Hnoe" );
    st3dN->setColor( 2, AtomType::N15 ); st3dN->setName( 2, "N" );
    SpectrumType::Procedure p3dN;
    p3dN.push_back( makeStep( AtomType::N15, 0, 2, "N" ) );
    p3dN.push_back( makeStep( AtomType::H1, 1, 0, "HN" ) );
    p3dN.push_back( makeStep( AtomType::H1, -1, 1, "Hnoe" ) );
    QVERIFY( st3dN->setProc( p3dN ) );
    rep->addSpectrumType( st3dN );

    // 3D C13-NOESY: dims 0=HC(H1), 1=Hnoe(H1), 2=C(C13)
    Root::Ref<SpectrumType> st3dC = new SpectrumType( "3D C13-NOESY", 3 );
    st3dC->setColor( 0, AtomType::H1 );  st3dC->setName( 0, "HC" );
    st3dC->setColor( 1, AtomType::H1 );  st3dC->setName( 1, "Hnoe" );
    st3dC->setColor( 2, AtomType::C13 ); st3dC->setName( 2, "C" );
    SpectrumType::Procedure p3dC;
    p3dC.push_back( makeStep( AtomType::C13, 0, 2, "C" ) );
    p3dC.push_back( makeStep( AtomType::H1, 1, 0, "HC" ) );
    p3dC.push_back( makeStep( AtomType::H1, -1, 1, "Hnoe" ) );
    QVERIFY( st3dC->setProc( p3dC ) );
    rep->addSpectrumType( st3dC );

    Root::Ref<Project> pro = new Project( rep, "p3d" );
    rep->addProject( pro );
    Sequence* seq = pro->getSequence();
    Residue* r5 = new Residue( 5, rep->findResidueType( "VAL" ), 5 );
    Residue* r13 = new Residue( 13, rep->findResidueType( "ILE" ), 13 );
    seq->addResidue( r5 );
    seq->addResidue( r13 );

    SpinBase* sb = pro->getSpins();
    SpinSystem* sys5 = sb->addSystem( 5 );
    SpinSystem* sys13 = sb->addSystem( 13 );
    sb->assignSystem( sys5, r5 );
    sb->assignSystem( sys13, r13 );

    Spin* h13 = addSysSpin( sb, sys13, AtomType::H1, 9.515, "H" );
    Spin* n13 = addSysSpin( sb, sys13, AtomType::N15, 127.53, "N" );
    Spin* hd1_13 = addSysSpin( sb, sys13, AtomType::H1, 0.725, "HD1" );
    Spin* cd1_13 = addSysSpin( sb, sys13, AtomType::C13, 14.36, "CD1" );

    Spin* h5 = addSysSpin( sb, sys5, AtomType::H1, 9.30, "H" );
    Spin* n5 = addSysSpin( sb, sys5, AtomType::N15, 121.00, "N" );
    Spin* hg1_5 = addSysSpin( sb, sys5, AtomType::H1, 0.683, "HG1" );
    Spin* cg1_5 = addSysSpin( sb, sys5, AtomType::C13, 22.19, "CG1" );

    SpectrumPeer* spec3dN = addDummySpec( pro, st3dN, "N15NOESY3D",
                                          { { 10.5, 5.5 }, { 10.5, -1.0 }, { 135.0, 100.0 } } );
    SpectrumPeer* spec3dC = addDummySpec( pro, st3dC, "C13NOESY3D",
                                          { { 5.5, -1.0 }, { 10.5, -1.0 }, { 75.0, 5.0 } } );

    sb->link( h13, hg1_5 );
    sb->link( h13, h5 );
    sb->link( hg1_5, hd1_13 );

    // Verify 3D N15-NOESY spin links (only links, no inferred)
    Root::Ref<SpinPointSpace> spsN = new SpinPointSpace( sb, rep->getTypes(), true, false, true, false, true );
    spsN->setSpec( spec3dN );
    std::vector<SpinSpace::Element> visN = collectVisible( spsN, false );
    QCOMPARE( int( visN.size() ), 3 );
    QVERIFY( containsPoint3D( visN, h13, hg1_5, n13 ) );
    QVERIFY( containsPoint3D( visN, h13, h5, n13 ) );
    QVERIFY( containsPoint3D( visN, h5, h13, n5 ) );

    // Verify 3-cycle rotation (2, 0, 1) through LinkFilterSpace does NOT falsely hide 3D spin links
    Rotation rot3( 3 );
    rot3[ 0 ] = 2; rot3[ 1 ] = 0; rot3[ 2 ] = 1;
    Root::Ref<RotatedSpace> rs3 = new RotatedSpace( spsN, rot3 );
    Root::Ref<LinkFilterSpace> lf3 = new LinkFilterSpace( rs3 );
    QCOMPARE( int( collectVisible( lf3, false ).size() ), 3 );

    // Verify 3D C13-NOESY spin links
    Root::Ref<SpinPointSpace> spsC = new SpinPointSpace( sb, rep->getTypes(), true, false, true, false, true );
    spsC->setSpec( spec3dC );
    std::vector<SpinSpace::Element> visC = collectVisible( spsC, false );
    QCOMPARE( int( visC.size() ), 3 );
    QVERIFY( containsPoint3D( visC, hg1_5, h13, cg1_5 ) );
    QVERIFY( containsPoint3D( visC, hg1_5, hd1_13, cg1_5 ) );
    QVERIFY( containsPoint3D( visC, hd1_13, hg1_5, cd1_13 ) );

    // Safe deletion of non-linked anchor spin n5 removes (h5, h13, n5) without leaving dangling pointers
    sb->unassingSpin( n5 );
    sb->deleteSpin( n5 );
    visN = collectVisible( spsN, false );
    QCOMPARE( int( visN.size() ), 2 );
    QVERIFY( containsPoint3D( visN, h13, hg1_5, n13 ) );
    QVERIFY( containsPoint3D( visN, h13, h5, n13 ) );
}

void TestSpinLinksND::test4dNcCcNnNoesyAndLiveUpdates()
{
    Root::Ref<Repository> rep = new Repository();
    populateStandardResidueLibrary( rep );

    // 4D NC-NOESY: D1(0)=HN(H1), D2(1)=NH(N15), D3(2)=HC(H1), D4(3)=C(C13)
    // Procedure: NH(D2,0) -> HN(D1,1) -> HC(D3,-1) -> C(D4,1)
    Root::Ref<SpectrumType> st4dNC = new SpectrumType( "4D NC-NOESY", 4 );
    st4dNC->setColor( 0, AtomType::H1 );  st4dNC->setName( 0, "HN" );
    st4dNC->setColor( 1, AtomType::N15 ); st4dNC->setName( 1, "NH" );
    st4dNC->setColor( 2, AtomType::H1 );  st4dNC->setName( 2, "HC" );
    st4dNC->setColor( 3, AtomType::C13 ); st4dNC->setName( 3, "C" );
    SpectrumType::Procedure p4dNC;
    p4dNC.push_back( makeStep( AtomType::N15, 0, 1, "NH" ) );
    p4dNC.push_back( makeStep( AtomType::H1, 1, 0, "HN" ) );
    p4dNC.push_back( makeStep( AtomType::H1, -1, 2, "HC" ) );
    p4dNC.push_back( makeStep( AtomType::C13, 1, 3, "C" ) );
    QVERIFY( st4dNC->setProc( p4dNC ) );
    rep->addSpectrumType( st4dNC );

    // 4D CC-NOESY: C1(D2,0) -> HC1(D1,1) -> HC2(D3,-1) -> C2(D4,1)
    Root::Ref<SpectrumType> st4dCC = new SpectrumType( "4D CC-NOESY", 4 );
    st4dCC->setColor( 0, AtomType::H1 );  st4dCC->setName( 0, "HC1" );
    st4dCC->setColor( 1, AtomType::C13 ); st4dCC->setName( 1, "C1" );
    st4dCC->setColor( 2, AtomType::H1 );  st4dCC->setName( 2, "HC2" );
    st4dCC->setColor( 3, AtomType::C13 ); st4dCC->setName( 3, "C2" );
    SpectrumType::Procedure p4dCC;
    p4dCC.push_back( makeStep( AtomType::C13, 0, 1, "C1" ) );
    p4dCC.push_back( makeStep( AtomType::H1, 1, 0, "HC1" ) );
    p4dCC.push_back( makeStep( AtomType::H1, -1, 2, "HC2" ) );
    p4dCC.push_back( makeStep( AtomType::C13, 1, 3, "C2" ) );
    QVERIFY( st4dCC->setProc( p4dCC ) );
    rep->addSpectrumType( st4dCC );

    // 4D NN-NOESY: N1(D2,0) -> HN1(D1,1) -> HN2(D3,-1) -> N2(D4,1)
    Root::Ref<SpectrumType> st4dNN = new SpectrumType( "4D NN-NOESY", 4 );
    st4dNN->setColor( 0, AtomType::H1 );  st4dNN->setName( 0, "HN1" );
    st4dNN->setColor( 1, AtomType::N15 ); st4dNN->setName( 1, "N1" );
    st4dNN->setColor( 2, AtomType::H1 );  st4dNN->setName( 2, "HN2" );
    st4dNN->setColor( 3, AtomType::N15 ); st4dNN->setName( 3, "N2" );
    SpectrumType::Procedure p4dNN;
    p4dNN.push_back( makeStep( AtomType::N15, 0, 1, "N1" ) );
    p4dNN.push_back( makeStep( AtomType::H1, 1, 0, "HN1" ) );
    p4dNN.push_back( makeStep( AtomType::H1, -1, 2, "HN2" ) );
    p4dNN.push_back( makeStep( AtomType::N15, 1, 3, "N2" ) );
    QVERIFY( st4dNN->setProc( p4dNN ) );
    rep->addSpectrumType( st4dNN );

    Root::Ref<Project> pro = new Project( rep, "p4d" );
    rep->addProject( pro );
    Sequence* seq = pro->getSequence();
    Residue* r5  = new Residue( 5,  rep->findResidueType( "VAL" ), 5 );
    Residue* r12 = new Residue( 12, rep->findResidueType( "THR" ), 12 );
    Residue* r13 = new Residue( 13, rep->findResidueType( "ILE" ), 13 );
    Residue* r19 = new Residue( 19, rep->findResidueType( "PRO" ), 19 );
    Residue* r53 = new Residue( 53, rep->findResidueType( "GLY" ), 53 );
    seq->addResidue( r5 );
    seq->addResidue( r12 );
    seq->addResidue( r13 );
    seq->addResidue( r19 );
    seq->addResidue( r53 );

    SpinBase* sb = pro->getSpins();
    SpinSystem* sys5  = sb->addSystem( 5 );  sb->assignSystem( sys5,  r5 );
    SpinSystem* sys12 = sb->addSystem( 12 ); sb->assignSystem( sys12, r12 );
    SpinSystem* sys13 = sb->addSystem( 13 ); sb->assignSystem( sys13, r13 );
    SpinSystem* sys19 = sb->addSystem( 19 ); sb->assignSystem( sys19, r19 );
    SpinSystem* sys53 = sb->addSystem( 53 ); sb->assignSystem( sys53, r53 );
    SpinSystem* sysUnlabeled = sb->addSystem( 99 ); // unassigned, untyped methyl cluster

    // I13 has multiple carbons (CG1, CG2, CD1) that previously created chimeric phantoms
    Spin* h13    = addSysSpin( sb, sys13, AtomType::H1,  9.515, "H" );
    Spin* n13    = addSysSpin( sb, sys13, AtomType::N15, 127.535, "N" );
    Spin* hg12_13 = addSysSpin( sb, sys13, AtomType::H1, 1.453, "HG12" );
    Spin* cg1_13 = addSysSpin( sb, sys13, AtomType::C13, 27.010, "CG1" );
    Spin* hg2_13 = addSysSpin( sb, sys13, AtomType::H1,  0.873, "HG2" );
    Spin* cg2_13 = addSysSpin( sb, sys13, AtomType::C13, 17.571, "CG2" );
    Spin* hd1_13 = addSysSpin( sb, sys13, AtomType::H1,  0.725, "HD1" );
    Spin* cd1_13 = addSysSpin( sb, sys13, AtomType::C13, 14.359, "CD1" );
    Q_UNUSED( hg12_13 ); Q_UNUSED( cg1_13 ); Q_UNUSED( hg2_13 ); Q_UNUSED( cg2_13 );

    // V5
    Spin* h5    = addSysSpin( sb, sys5, AtomType::H1,  9.300, "H" );
    Spin* n5    = addSysSpin( sb, sys5, AtomType::N15, 121.000, "N" );
    Spin* hg1_5 = addSysSpin( sb, sys5, AtomType::H1,  0.683, "HG1" );
    Spin* cg1_5 = addSysSpin( sb, sys5, AtomType::C13, 22.187, "CG1" );
    Spin* hg2_5 = addSysSpin( sb, sys5, AtomType::H1,  0.728, "HG2" );
    Spin* cg2_5 = addSysSpin( sb, sys5, AtomType::C13, 20.656, "CG2" );

    // T12 (initially add HG2 only; CG2 will be added live later!)
    Spin* hg2_12 = addSysSpin( sb, sys12, AtomType::H1, 1.079, "HG2" );

    // P19 (Proline: NO H spin and NO H atom in ResidueType!)
    Spin* hd2_19 = addSysSpin( sb, sys19, AtomType::H1,  3.650, "HD2" );
    Spin* cd_19  = addSysSpin( sb, sys19, AtomType::C13, 49.800, "CD" );

    // G53 (Perdeuterated residue: ONLY H and N spins, ZERO HC/C spins!)
    Spin* h53 = addSysSpin( sb, sys53, AtomType::H1,  8.410, "H" );
    Spin* n53 = addSysSpin( sb, sys53, AtomType::N15, 109.200, "N" );

    // Unlabeled methyl pair in unassigned system #99
    Spin* uH = addSysSpin( sb, sysUnlabeled, AtomType::H1,  0.510, 0 );
    Spin* uC = addSysSpin( sb, sysUnlabeled, AtomType::C13, 18.250, 0 );

    // File axes swapped on dim 2 and 3 just like ubiquitin4D.cara (<map view='2' spec='3'/> <map view='3' spec='2'/>)
    Rotation fileMap( 4 );
    fileMap[ 0 ] = 0; fileMap[ 1 ] = 1; fileMap[ 2 ] = 3; fileMap[ 3 ] = 2;
    SpectrumPeer* spec4dNC = addDummySpec( pro, st4dNC, "4D nC-NOESY",
        { { 9.8, 6.3 }, { 135.0, 101.0 }, { 4.0, -1.3 }, { 55.0, 4.8 } }, fileMap );

    SpinLink* lnk_i13_v5g1 = sb->link( h13, hg1_5 );
    sb->link( hd2_19, h13 ); // reversed (lhs=HC, rhs=HN) order to test symmetry of link orientation
    sb->link( h53, hg1_5 );  // perdeuterated donor G53 -> V5
    sb->link( h53, uH );     // perdeuterated donor G53 -> unlabeled system #99
    sb->link( hg2_12, h13 ); // T12 has no CG2 spin yet!

    // Construct the exact FourDScope3 Ortho SpinSpace pipeline!
    Root::Ref<PointMdl> pointMdl = new PointMdl();
    Root::Ref<SpinPointSpace> src4D = new SpinPointSpace( sb, rep->getTypes(), true, false, false, false, true );
    src4D->setSpec( spec4dNC );
    Root::Ref<SpecRotatedSpace> rot4D = new SpecRotatedSpace( src4D, spec4dNC );
    Root::Ref<RangeFilterSpaceND> range4D = new RangeFilterSpaceND( rot4D, pointMdl, DimVector( DimX, DimY ), true );
    Root::Ref<RotatedSpace> orthoRot = new RotatedSpace( range4D, Rotation( DimW, DimZ, DimX, DimY ) );
    Root::Ref<LinkFilterSpace> orthoFilter = new LinkFilterSpace( orthoRot ); // showAll == false ("Show Hidden Links" OFF!)

    // Position Plane cursor on H/N I13 with system filter = sys13
    pointMdl->setPos( DimX, 9.515, DimY, 127.535 );
    range4D->setSys( sys13 );

    // With Show Hidden Links OFF (orthoFilter->showAll() == false), both V5 HG1/CG1 and P19 HD2/CD MUST be visible!
    QVERIFY( !orthoFilter->showAll() );
    std::vector<SpinSpace::Element> orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 2 );
    QVERIFY( containsPoint4D( orthoVis, cg1_5, hg1_5, h13, n13 ) );
    QVERIFY( containsPoint4D( orthoVis, cd_19, hd2_19, h13, n13 ) );

    // Verify ZERO phantom crosses with I13 carbons (cg1_13, cg2_13, cd1_13)
    for( const SpinSpace::Element& e : orthoVis )
        QVERIFY( e.d_point[ 0 ]->getSystem() != sys13 );

    // Verify Hide/Show Link works properly on Ortho without and with Show Hidden Links
    sb->setVisible( lnk_i13_v5g1, false, spec4dNC );
    orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 1 );
    QVERIFY( containsPoint4D( orthoVis, cd_19, hd2_19, h13, n13 ) );

    orthoFilter->showAll( true ); // Turn ON Show Hidden Links
    QCOMPARE( int( collectVisible( orthoFilter, false ).size() ), 2 );
    orthoFilter->showAll( false ); // Turn OFF Show Hidden Links again
    sb->setVisible( lnk_i13_v5g1, true, spec4dNC );
    QCOMPARE( int( collectVisible( orthoFilter, false ).size() ), 2 );

    // Live incremental test 1: link(h13, hg2_5) immediately adds (cg2_5, hg2_5, h13, n13)
    sb->link( h13, hg2_5 );
    orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 3 );
    QVERIFY( containsPoint4D( orthoVis, cg2_5, hg2_5, h13, n13 ) );

    // Live incremental test 2: adding CG2 to T12 AFTER link(hg2_12, h13) already existed immediately adds (cg2_12, hg2_12, h13, n13)
    Spin* cg2_12 = addSysSpin( sb, sys12, AtomType::C13, 21.959, "CG2" );
    orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 4 );
    QVERIFY( containsPoint4D( orthoVis, cg2_12, hg2_12, h13, n13 ) );

    // Live incremental test 3: unassigning and deleting CG2 of T12 removes the 4D point cleanly without dangling pointers
    sb->unassingSpin( cg2_12 );
    sb->deleteSpin( cg2_12 );
    orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 3 );

    // Live incremental test 4: unlink(h13, hg2_5) removes (cg2_5, hg2_5, h13, n13)
    sb->unlink( h13, hg2_5 );
    orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 2 );

    // Move Plane cursor to perdeuterated GLY 53 (which has NO HC/C spins of its own!)
    pointMdl->setPos( DimX, 8.410, DimY, 109.200 );
    range4D->setSys( sys53 );
    orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 1 );
    QVERIFY( containsPoint4D( orthoVis, cg1_5, hg1_5, h53, n53 ) );

    // Enable showNulls (Show Unlabeled Peaks) -> unlabeled methyl system #99 also appears on GLY 53!
    src4D->showNulls( true );
    orthoVis = collectVisible( orthoFilter, false );
    QCOMPARE( int( orthoVis.size() ), 2 );
    QVERIFY( containsPoint4D( orthoVis, cg1_5, hg1_5, h53, n53 ) );
    QVERIFY( containsPoint4D( orthoVis, uC, uH, h53, n53 ) );

    // Headless PlaneGrid + SpinPointView3 rendering with Use Link Color Codes on 4D Ortho
    rep->getColors()->setColor( 1, QColor( Qt::magenta ) );
    sb->setCode( lnk_i13_v5g1, 1, spec4dNC );
    PlaneGrid orthoGrid( 0, DimW, DimZ, pointMdl, new CubeMdl() );
    orthoGrid.setPoints( new RotatedSpace( range4D, Rotation( DimW, DimZ, DimX, DimY ) ) );
    orthoGrid.getPointView()->setColors( rep->getColors() );
    pointMdl->setPos( DimX, 9.515, DimY, 127.535 );
    range4D->setSys( sys13 );
    QImage canvas( 320, 240, QImage::Format_ARGB32 );
    canvas.fill( Qt::black );
    orthoGrid.resize( 320, 240 );
    orthoGrid.render( &canvas );
    QCOMPARE( int( collectVisible( orthoGrid.getPointView()->getModel(), false ).size() ), 2 );

    // Test symmetric 4D CC-NOESY: link(hg1_5, hd1_13) produces BOTH (hg1_5, cg1_5, hd1_13, cd1_13) and (hd1_13, cd1_13, hg1_5, cg1_5)
    SpectrumPeer* spec4dCC = addDummySpec( pro, st4dCC, "4D CC-NOESY",
        { { 4.0, -1.3 }, { 55.0, 4.8 }, { 4.0, -1.3 }, { 55.0, 4.8 } } );
    sb->link( hg1_5, hd1_13 );
    Root::Ref<SpinPointSpace> srcCC = new SpinPointSpace( sb, rep->getTypes(), true, false, false, false, true );
    srcCC->setSpec( spec4dCC );
    std::vector<SpinSpace::Element> visCC = collectVisible( srcCC, false );
    QVERIFY( containsPoint4D( visCC, hg1_5, cg1_5, hd1_13, cd1_13 ) );
    QVERIFY( containsPoint4D( visCC, hd1_13, cd1_13, hg1_5, cg1_5 ) );

    // Test symmetric 4D NN-NOESY: link(h13, h5) produces BOTH (h13, n13, h5, n5) and (h5, n5, h13, n13)
    SpectrumPeer* spec4dNN = addDummySpec( pro, st4dNN, "4D NN-NOESY",
        { { 10.5, 6.0 }, { 135.0, 100.0 }, { 10.5, 6.0 }, { 135.0, 100.0 } } );
    sb->link( h13, h5 );
    Root::Ref<SpinPointSpace> srcNN = new SpinPointSpace( sb, rep->getTypes(), true, false, false, false, true );
    srcNN->setSpec( spec4dNN );
    std::vector<SpinSpace::Element> visNN = collectVisible( srcNN, false );
    QCOMPARE( int( visNN.size() ), 2 );
    QVERIFY( containsPoint4D( visNN, h13, n13, h5, n5 ) );
    QVERIFY( containsPoint4D( visNN, h5, n5, h13, n13 ) );
}

void TestSpinLinksND::testRealUbiquitin4dProject()
{
    const QString ubqPath = QStringLiteral( "/home/maxim/AI/Cara/Example-projects/ubiquitin_4D/ubiquitin4D.cara" );
    if( !QFileInfo::exists( ubqPath ) )
        QSKIP( "External ubiquitin4D.cara fixture not present in this environment" );

    Root::Ref<Repository> rep = new Repository();
    rep->load( ubqPath.toLocal8Bit().constData() );
    Project* pro = rep->findProject( "bmr17769_3" );
    QVERIFY( pro != 0 );
    SpectrumPeer* spec4d = pro->getSpec( 15 );
    QVERIFY( spec4d != 0 );
    QCOMPARE( int( spec4d->getDimCount() ), 4 );

    SpinBase* sb = pro->getSpins();
    QCOMPARE( int( sb->getLinks().size() ), 5 );

    // 1) Pure SpinLink space across the whole 76-residue Ubiquitin project:
    //    5 SpinLinks in repository -> with showNulls=false must produce EXACTLY 5 4D points!
    Root::Ref<SpinPointSpace> linksLabeled = new SpinPointSpace( sb, rep->getTypes(), true, false, false, false, true );
    linksLabeled->setSpec( spec4d );
    std::vector<SpinSpace::Element> labeledLinks = collectVisible( linksLabeled, false );
    QCOMPARE( int( labeledLinks.size() ), 5 );
    QVERIFY( containsPoint4D( labeledLinks, sb->getSpin( 168 ), sb->getSpin( 185 ), sb->getSpin( 65 ),  sb->getSpin( 74 ) ) );
    QVERIFY( containsPoint4D( labeledLinks, sb->getSpin( 168 ), sb->getSpin( 185 ), sb->getSpin( 68 ),  sb->getSpin( 75 ) ) );
    QVERIFY( containsPoint4D( labeledLinks, sb->getSpin( 168 ), sb->getSpin( 185 ), sb->getSpin( 160 ), sb->getSpin( 166 ) ) );
    QVERIFY( containsPoint4D( labeledLinks, sb->getSpin( 273 ), sb->getSpin( 279 ), sb->getSpin( 365 ), sb->getSpin( 370 ) ) );
    QVERIFY( containsPoint4D( labeledLinks, sb->getSpin( 657 ), sb->getSpin( 674 ), sb->getSpin( 299 ), sb->getSpin( 307 ) ) );

    // With showNulls=true, THR 12 also has an extra unlabeled C13 spin (id=1004) in ubiquitin4D.cara -> 6 points total
    Root::Ref<SpinPointSpace> linksWithNulls = new SpinPointSpace( sb, rep->getTypes(), true, false, true, false, true );
    linksWithNulls->setSpec( spec4d );
    std::vector<SpinSpace::Element> allLinks = collectVisible( linksWithNulls, false );
    QCOMPARE( int( allLinks.size() ), 6 );
    QVERIFY( containsPoint4D( allLinks, sb->getSpin( 168 ), sb->getSpin( 185 ), sb->getSpin( 160 ), sb->getSpin( 1004 ) ) );

    // 2) Full FourDScope3 Ortho PlaneGrid at H/N I13 (9.515111 / 127.534950 ppm)
    //    with Show Spin Links = ON, Show Infered Peaks = ON, Show Hidden Links = OFF!
    Root::Ref<PointMdl> pointMdl = new PointMdl();
    Root::Ref<SpinPointSpace> src4D = new SpinPointSpace( sb, rep->getTypes(), true, true, false, false, true );
    src4D->setSpec( spec4d );
    Root::Ref<SpecRotatedSpace> rot4D = new SpecRotatedSpace( src4D, spec4d );
    Root::Ref<RangeFilterSpaceND> range4D = new RangeFilterSpaceND( rot4D, pointMdl, DimVector( DimX, DimY ), true );

    PlaneGrid orthoGrid( 0, DimW, DimZ, pointMdl, new CubeMdl() );
    orthoGrid.setPoints( new RotatedSpace( range4D, Rotation( DimW, DimZ, DimX, DimY ) ) );

    Spin* h13 = sb->getSpin( 168 );
    Spin* n13 = sb->getSpin( 185 );
    pointMdl->setPos( DimX, h13->getShift( spec4d ), DimY, n13->getShift( spec4d ) );
    range4D->setSys( h13->getSystem() );

    // Show Hidden Links is OFF by default on PlaneGrid!
    std::vector<SpinSpace::Element> orthoPts = collectVisible( orthoGrid.getPointView()->getModel(), false );

    // All 3 inter-residue spin links MUST be visible on Ortho without Show Hidden Links:
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 74 ),  sb->getSpin( 65 ),  h13, n13 ) ); // CG1/HG1 V5
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 75 ),  sb->getSpin( 68 ),  h13, n13 ) ); // CG2/HG2 V5
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 166 ), sb->getSpin( 160 ), h13, n13 ) ); // CG2/HG2 T12

    // Intra-residue I13 inferred peaks MUST also still be present:
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 182 ), sb->getSpin( 171 ), h13, n13 ) ); // CG1/HG12 I13
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 182 ), sb->getSpin( 172 ), h13, n13 ) ); // CG1/HG13 I13
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 183 ), sb->getSpin( 174 ), h13, n13 ) ); // CG2/HG2 I13
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 184 ), sb->getSpin( 177 ), h13, n13 ) ); // CD1/HD1 I13

    // ZERO chimeric crosses (where C belongs to I13 and HC belongs to V5 or T12)!
    for( const SpinSpace::Element& e : orthoPts )
        QCOMPARE( e.d_point[ 0 ]->getSystem(), e.d_point[ 1 ]->getSystem() );

    // 3) 4D Propose Spins on the strong Ortho NOESY peak (C = 34.036 ppm, HC = 1.897 ppm) at H/N I13:
    QVERIFY( SpinMatcher::areDimsCovalentlyBound( spec4d, DimW, DimZ ) );
    QVERIFY( SpinMatcher::areDimsCovalentlyBound( spec4d, DimX, DimY ) );
    QVERIFY( !SpinMatcher::areDimsCovalentlyBound( spec4d, DimX, DimZ ) );
    QVERIFY( !SpinMatcher::areDimsCovalentlyBound( spec4d, DimX, DimW ) );

    const SpinMatcher::PairResult propPairs = pro->getMatcher()->findMatchingSpinPairs(
        sb, spec4d, DimW, 34.036, DimZ, 1.897 );
    QCOMPARE( int( propPairs.size() ), 4 );

    // Rank #1 MUST be VAL 5: CB (id=73, 34.230 ppm) / HB (id=64, 1.920 ppm)
    QCOMPARE( int( propPairs[ 0 ].d_first->getId() ), 73 );
    QCOMPARE( int( propPairs[ 0 ].d_second->getId() ), 64 );
    QVERIFY( propPairs[ 0 ].d_fit > 0.56f && propPairs[ 0 ].d_fit < 0.59f );

    // Rank #2 MUST be LYS 33: CB (id=441, 34.170 ppm) / HB2 (id=431, 1.855 ppm)
    QCOMPARE( int( propPairs[ 1 ].d_first->getId() ), 441 );
    QCOMPARE( int( propPairs[ 1 ].d_second->getId() ), 431 );
    QVERIFY( propPairs[ 1 ].d_fit > 0.37f && propPairs[ 1 ].d_fit < 0.39f );

    // Ranks #3 and #4 are LYS 48: CB (id=638, 34.530 ppm) / HB2 (628) & HB3 (629)
    // Unbonded K48 HD2/HD3, I23 CB/HG12, Q62 HB2, E18 CG MUST all be excluded!
    QCOMPARE( int( propPairs[ 2 ].d_first->getId() ), 638 );
    QCOMPARE( int( propPairs[ 2 ].d_second->getId() ), 628 );
    QCOMPARE( int( propPairs[ 3 ].d_first->getId() ), 638 );
    QCOMPARE( int( propPairs[ 3 ].d_second->getId() ), 629 );
    for( int i = 0; i < int( propPairs.size() ); ++i )
    {
        QCOMPARE( propPairs[ i ].d_first->getSystem(), propPairs[ i ].d_second->getSystem() );
        if( i + 1 < int( propPairs.size() ) )
            QVERIFY( propPairs[ i ].d_fit >= propPairs[ i + 1 ].d_fit );
    }

    // Linking H I13 <-> HB V5 (#1 proposed bonded pair) immediately creates visible Ortho 4D point (CB V5, HB V5, H I13, N I13)!
    sb->link( h13, propPairs[ 0 ].d_second );
    orthoPts = collectVisible( orthoGrid.getPointView()->getModel(), false );
    QVERIFY( containsPoint4D( orthoPts, sb->getSpin( 73 ), sb->getSpin( 64 ), h13, n13 ) );

    const QString renderOut = qEnvironmentVariable( "CARA_TEST_RENDER_PNG" );
    if( !renderOut.isEmpty() )
    {
        orthoGrid.setSpectrum( new SpecProjector( spec4d, pointMdl, DimW, DimZ ) );
        orthoGrid.setLabelTop( QStringLiteral( "4D nC-NOESY C/HC" ), Qt::cyan );
        orthoGrid.setLabelBottomLeft( QStringLiteral( "H/N I13 (filtered, Show Spin Links ON, Show Hidden Links OFF)" ), Qt::cyan );
        orthoGrid.resize( 900, 750 );
        orthoGrid.show();
        orthoGrid.fitWindow();
        pointMdl->setPos( DimW, 21.958923, DimZ, 1.079369 );
        QTest::qWait( 100 );
        QPixmap pix = orthoGrid.grab();
        QVERIFY( pix.save( renderOut ) );
    }
}

void TestSpinLinksND::testBondedPairMatchingAndUnifiedDialog()
{
    Root::Ref<Repository> rep = new Repository();
    populateStandardResidueLibrary( rep );

    Root::Ref<SpectrumType> st4d = new SpectrumType( "4D NC-NOESY", 4 );
    st4d->setColor( 0, AtomType::H1 );  st4d->setName( 0, "HN" );
    st4d->setColor( 1, AtomType::N15 ); st4d->setName( 1, "NH" );
    st4d->setColor( 2, AtomType::H1 );  st4d->setName( 2, "HC" );
    st4d->setColor( 3, AtomType::C13 ); st4d->setName( 3, "C" );
    SpectrumType::Procedure proc;
    proc.push_back( makeStep( AtomType::N15, 0, 1, "NH" ) );
    proc.push_back( makeStep( AtomType::H1, 1, 0, "HN" ) );
    proc.push_back( makeStep( AtomType::H1, -1, 2, "HC" ) );
    proc.push_back( makeStep( AtomType::C13, 1, 3, "C" ) );
    QVERIFY( st4d->setProc( proc ) );
    rep->addSpectrumType( st4d );

    Root::Ref<Project> pro = new Project( rep, "propose_test" );
    rep->addProject( pro );
    pro->getMatcher()->setTol( AtomType::C13, 0.50 );
    pro->getMatcher()->setTol( AtomType::H1, 0.05 );

    Sequence* seq = pro->getSequence();
    Residue* rVal = new Residue( 5, rep->findResidueType( "VAL" ), 5 );
    Residue* rIle = new Residue( 23, rep->findResidueType( "ILE" ), 23 );
    seq->addResidue( rVal );
    seq->addResidue( rIle );

    SpinBase* sb = pro->getSpins();
    SpinSystem* sysVal = sb->addSystem( 5 );
    SpinSystem* sysIle = sb->addSystem( 23 );
    SpinSystem* sysUnk = sb->addSystem( 99 ); // unassigned system
    sb->assignSystem( sysVal, rVal );
    sb->assignSystem( sysIle, rIle );

    // VAL 5: bonded CB/HB near (34.04, 1.90)
    Spin* cbVal = addSysSpin( sb, sysVal, AtomType::C13, 34.10, "CB" );
    Spin* hbVal = addSysSpin( sb, sysVal, AtomType::H1, 1.905, "HB" );

    // ILE 23: CB at 34.05 and HG12 at 1.900 -> SAME system, both near target, NOT 1-bond connected!
    addSysSpin( sb, sysIle, AtomType::C13, 34.05, "CB" );
    addSysSpin( sb, sysIle, AtomType::H1, 1.900, "HG12" );
    // ILE 23: BMRB methyl variant HD11 bonded to CD1 near (14.36, 0.734)
    Spin* cd1Ile = addSysSpin( sb, sysIle, AtomType::C13, 14.36, "CD1" );
    Spin* hd11Ile = addSysSpin( sb, sysIle, AtomType::H1, 0.734, "HD11" );

    // Unassigned system #99: unlabeled (?) pair near (34.04, 1.90) -> allowed during de novo assignment
    Spin* uC = addSysSpin( sb, sysUnk, AtomType::C13, 34.40, 0 );
    Spin* uH = addSysSpin( sb, sysUnk, AtomType::H1, 1.935, 0 );

    SpectrumPeer* spec4d = addDummySpec( pro, st4d, "4D nC-NOESY",
        { { 10.0, 6.0 }, { 135.0, 100.0 }, { 4.0, -1.0 }, { 40.0, 5.0 } } );

    // 1) Query at (34.04, 1.90): ILE 23 (CB + HG12) MUST be filtered out; VAL 5 (CB/HB) #1, sysUnk (?/?) #2!
    const SpinMatcher::PairResult hits = pro->getMatcher()->findMatchingSpinPairs(
        sb, spec4d, DimW, 34.04, DimZ, 1.90 );
    QCOMPARE( int( hits.size() ), 2 );
    QCOMPARE( hits[ 0 ].d_first, cbVal );
    QCOMPARE( hits[ 0 ].d_second, hbVal );
    QCOMPARE( hits[ 1 ].d_first, uC );
    QCOMPARE( hits[ 1 ].d_second, uH );
    QVERIFY( hits[ 0 ].d_fit > hits[ 1 ].d_fit );

    // 2) Query at (14.35, 0.73): BMRB methyl tag HD11 resolves to HD1 and pairs with CD1!
    const SpinMatcher::PairResult methylHits = pro->getMatcher()->findMatchingSpinPairs(
        sb, spec4d, DimW, 14.35, DimZ, 0.73 );
    QCOMPARE( int( methylHits.size() ), 1 );
    QCOMPARE( methylHits[ 0 ].d_first, cd1Ile );
    QCOMPARE( methylHits[ 0 ].d_second, hd11Ile );

    // 3) Exercise unified Dlg::selectSpinPair modal dialog end-to-end:
    GenericScope* scope = new GenericScope();
    scope->show();
    int observedCols = 0;
    int observedRows = 0;
    bool dialogHadNullTransientParent = false;
    QTimer::singleShot( 0, [ & ]() {
        QDialog* activeDlg = qobject_cast<QDialog*>( QApplication::activeModalWidget() );
        if( activeDlg )
        {
            dialogHadNullTransientParent = ( activeDlg->windowHandle() != 0 &&
                                             activeDlg->windowHandle()->transientParent() == 0 );
            Gui::ListView* lv = activeDlg->findChild<Gui::ListView*>();
            if( lv )
            {
                observedCols = lv->columns();
                observedRows = lv->count();
            }
            activeDlg->accept();
        }
    } );
    const Dlg::SpinTuple chosen = Dlg::selectSpinPair( scope, hits, spec4d, DimW, DimZ, "Select Matching Spins" );
    QCOMPARE( observedCols, 7 );
    QCOMPARE( observedRows, 2 );
    QVERIFY( dialogHadNullTransientParent );
    QCOMPARE( int( chosen.size() ), 2 );
    QCOMPARE( chosen[ DimX ], cbVal );
    QCOMPARE( chosen[ DimY ], hbVal );

    // 4) Regression test for Dlg::selectSpinQuadruple 4th spin (lb4, not lb3!)
    Dlg::SpinRanking r1( 1 ), r2( 1 ), r3( 1 ), r4( 1 );
    r1[ 0 ] = std::make_pair( hbVal, 0.9f );
    r2[ 0 ] = std::make_pair( cbVal, 0.9f );
    r3[ 0 ] = std::make_pair( hd11Ile, 0.8f );
    r4[ 0 ] = std::make_pair( cd1Ile, 0.7f );
    QTimer::singleShot( 0, []() {
        QDialog* activeDlg = qobject_cast<QDialog*>( QApplication::activeModalWidget() );
        if( activeDlg )
        {
            const QList<Gui::ListView*> lvs = activeDlg->findChildren<Gui::ListView*>();
            for( Gui::ListView* lv : lvs )
            {
                if( lv->count() > 0 )
                    lv->child( 0 )->setSelected( true );
            }
            activeDlg->accept();
        }
    } );
    const Dlg::SpinTuple quad = Dlg::selectSpinQuadruple( scope, r1, r2, r3, r4, "Select 4D" );
    QCOMPARE( int( quad.size() ), 4 );
    QCOMPARE( quad[ DimX ], hbVal );
    QCOMPARE( quad[ DimY ], cbVal );
    QCOMPARE( quad[ DimZ ], hd11Ile );
    QCOMPARE( quad[ DimW ], cd1Ile );

    scope->close();
}

void TestSpinLinksND::testShowLinksPromptAndExistingLinkHighlight()
{
    Root::Ref<Repository> rep = new Repository();
    populateStandardResidueLibrary( rep );

    Root::Ref<SpectrumType> st4d = new SpectrumType( "4D NC-NOESY", 4 );
    st4d->setColor( 0, AtomType::H1 );  st4d->setName( 0, "HN" );
    st4d->setColor( 1, AtomType::N15 ); st4d->setName( 1, "NH" );
    st4d->setColor( 2, AtomType::H1 );  st4d->setName( 2, "HC" );
    st4d->setColor( 3, AtomType::C13 ); st4d->setName( 3, "C" );
    SpectrumType::Procedure proc;
    proc.push_back( makeStep( AtomType::N15, 0, 1, "NH" ) );
    proc.push_back( makeStep( AtomType::H1, 1, 0, "HN" ) );
    proc.push_back( makeStep( AtomType::H1, -1, 2, "HC" ) );
    proc.push_back( makeStep( AtomType::C13, 1, 3, "C" ) );
    QVERIFY( st4d->setProc( proc ) );
    rep->addSpectrumType( st4d );

    Root::Ref<Project> pro = new Project( rep, "ux_links_test" );
    rep->addProject( pro );
    pro->getMatcher()->setTol( AtomType::C13, 0.50 );
    pro->getMatcher()->setTol( AtomType::H1, 0.05 );

    Sequence* seq = pro->getSequence();
    Residue* rIle13 = new Residue( 13, rep->findResidueType( "ILE" ), 13 );
    Residue* rVal5  = new Residue( 5, rep->findResidueType( "VAL" ), 5 );
    seq->addResidue( rVal5 );
    seq->addResidue( rIle13 );

    SpinBase* sb = pro->getSpins();
    SpinSystem* sysIle13 = sb->addSystem( 13 );
    SpinSystem* sysVal5  = sb->addSystem( 5 );
    SpinSystem* sysFree  = sb->addSystem( 33 );
    sb->assignSystem( sysIle13, rIle13 );
    sb->assignSystem( sysVal5, rVal5 );

    Spin* hn13  = addSysSpin( sb, sysIle13, AtomType::H1,  9.515, "H" );
    Spin* n13   = addSysSpin( sb, sysIle13, AtomType::N15, 127.535, "N" );
    Spin* cbVal = addSysSpin( sb, sysVal5,  AtomType::C13, 34.10, "CB" );
    Spin* hbVal = addSysSpin( sb, sysVal5,  AtomType::H1,  1.905, "HB" );
    Spin* cFree = addSysSpin( sb, sysFree,  AtomType::C13, 34.35, 0 );
    Spin* hFree = addSysSpin( sb, sysFree,  AtomType::H1,  1.930, 0 );

    // Pre-create spin link H(I13) <-> HB(V5) so V5 is already linked, while sysFree is free!
    sb->link( hn13, hbVal );

    SpectrumPeer* spec4d = addDummySpec( pro, st4d, "4D nC-NOESY",
        { { 11.0, 6.0 }, { 135.0, 100.0 }, { 4.0, -1.0 }, { 40.0, 5.0 } } );

    Root::Ref<SpinPointSpace> space = new SpinPointSpace(
        sb, rep->getTypes(), false, true, true, false );
    space->setSpec( spec4d );
    Root::Ref<SpinPointSpace> holdSpace = new SpinPointSpace(
        sb, rep->getTypes(), false, true, true, false );
    QVERIFY( !space->showLinks() );
    QVERIFY( !holdSpace->showLinks() );

    GenericScope* scope = new GenericScope();
    scope->show();

    // 1) Dlg::ensureSpinLinksVisible: clicking "No" leaves showLinks() OFF and returns false
    bool sawPromptText = false;
    QTimer::singleShot( 0, [&]() {
        QMessageBox* mb = qobject_cast<QMessageBox*>( QApplication::activeModalWidget() );
        if( mb )
        {
            sawPromptText = mb->text().contains( "intra-residue" ) &&
                            mb->text().contains( "Show Spin Links" );
            for( QAbstractButton* b : mb->buttons() )
            {
                if( b->text() == "No" )
                {
                    b->click();
                    return;
                }
            }
            mb->reject();
        }
    } );
    QVERIFY( !Dlg::ensureSpinLinksVisible( scope, space, holdSpace, "Propose Spins" ) );
    QVERIFY( sawPromptText );
    QVERIFY( !space->showLinks() );
    QVERIFY( !holdSpace->showLinks() );

    // 2) Clicking "Yes (Recommended)" turns showLinks() ON for both spaces and returns true
    bool yesWasDefault = false;
    QTimer::singleShot( 0, [&]() {
        QMessageBox* mb = qobject_cast<QMessageBox*>( QApplication::activeModalWidget() );
        if( mb )
        {
            yesWasDefault = ( mb->defaultButton() != 0 &&
                              mb->defaultButton()->text().contains( "Yes (Recommended)" ) );
            if( mb->defaultButton() )
                mb->defaultButton()->click();
            else
                mb->accept();
        }
    } );
    QVERIFY( Dlg::ensureSpinLinksVisible( scope, space, holdSpace, "Propose Spins" ) );
    QVERIFY( yesWasDefault );
    QVERIFY( space->showLinks() );
    QVERIFY( holdSpace->showLinks() );

    // Subsequent call when showLinks() is already true returns true immediately without modal prompt
    QVERIFY( Dlg::ensureSpinLinksVisible( scope, space, holdSpace, "Propose Spins" ) );

    // 3) Unified 4D bonded-pair dialog with anchor (H I13, N I13):
    //    Row 0 (VAL 5 CB/HB) is already linked -> pale pink, "Already linked", black dot, non-selectable!
    //    Row 1 (sysFree) is pre-selected; "Only free" checkbox hides Row 0!
    SpinPoint anchor;
    anchor[ DimX ] = hn13;
    anchor[ DimY ] = n13;
    const SpinMatcher::PairResult pairs = pro->getMatcher()->findMatchingSpinPairs(
        sb, spec4d, DimW, 34.08, DimZ, 1.90 );
    QCOMPARE( int( pairs.size() ), 2 );
    QCOMPARE( pairs[ 0 ].d_first, cbVal );
    QCOMPARE( pairs[ 1 ].d_first, cFree );

    bool row0NonSelectable = false;
    bool row0PalePink = false;
    bool row0HasStatusAndDot = false;
    bool row0BlockedFromSelect = false;
    bool onlyFreeHidRow0 = false;
    bool sortKeptRow0Hidden = false;
    bool uncheckRestoredRow0 = false;

    QTimer::singleShot( 0, [&]() {
        QDialog* activeDlg = qobject_cast<QDialog*>( QApplication::activeModalWidget() );
        if( !activeDlg )
            return;
        Gui::ListView* lv = activeDlg->findChild<Gui::ListView*>();
        QCheckBox* cb = activeDlg->findChild<QCheckBox*>();
        if( lv && cb && lv->count() == 2 )
        {
            Gui::ListViewItem* r0 = lv->child( 0 );
            Gui::ListViewItem* r1 = lv->child( 1 );
            row0NonSelectable = ( !r0->isSelectable() && r1->isSelectable() );
            row0PalePink = ( r0->background( 0 ).value<QColor>() == Dlg::linkedRowBackground() &&
                             r0->background( 6 ).value<QColor>() == Dlg::linkedRowBackground() );
            row0HasStatusAndDot = ( r0->text( 6 ) == "Already linked" &&
                                    !r0->pixmap( 6 ).value<QPixmap>().isNull() &&
                                    r1->text( 6 ).isEmpty() );

            // Attempting to select linked row 0 must fail; row 1 remains selected:
            r0->setSelected( true );
            row0BlockedFromSelect = ( lv->selectedItem() == r1 );

            // Toggle "Only free" ON -> row 0 hidden, row 1 visible & selected
            cb->setChecked( true );
            onlyFreeHidRow0 = ( lv->isRowHidden( 0, QModelIndex() ) &&
                                !lv->isRowHidden( 1, QModelIndex() ) &&
                                lv->selectedItem() == r1 );

            // Re-sort by column 1 while "Only free" is ON -> linked row stays hidden!
            lv->setSorting( 1, true );
            int hiddenCount = 0;
            for( int k = 0; k < lv->count(); ++k )
                if( lv->isRowHidden( k, QModelIndex() ) )
                    ++hiddenCount;
            sortKeptRow0Hidden = ( hiddenCount == 1 );

            // Toggle "Only free" OFF -> all rows visible again
            cb->setChecked( false );
            uncheckRestoredRow0 = ( !lv->isRowHidden( 0, QModelIndex() ) &&
                                    !lv->isRowHidden( 1, QModelIndex() ) );
        }
        activeDlg->accept();
    } );
    const Dlg::SpinTuple chosenPair = Dlg::selectSpinPair(
        scope, pairs, spec4d, DimW, DimZ, "Select Matching Spins", anchor );
    QVERIFY( row0NonSelectable );
    QVERIFY( row0PalePink );
    QVERIFY( row0HasStatusAndDot );
    QVERIFY( row0BlockedFromSelect );
    QVERIFY( onlyFreeHidRow0 );
    QVERIFY( sortKeptRow0Hidden );
    QVERIFY( uncheckRestoredRow0 );
    QCOMPARE( int( chosenPair.size() ), 2 );
    QCOMPARE( chosenPair[ DimX ], cFree );
    QCOMPARE( chosenPair[ DimY ], hFree );

    // 4) If ALL candidates are already linked, OK button must be disabled!
    sb->link( hn13, hFree );
    bool okDisabledWhenAllLinked = false;
    QTimer::singleShot( 0, [&]() {
        QDialog* activeDlg = qobject_cast<QDialog*>( QApplication::activeModalWidget() );
        if( activeDlg )
        {
            for( QPushButton* btn : activeDlg->findChildren<QPushButton*>() )
            {
                if( btn->text().contains( "OK" ) )
                    okDisabledWhenAllLinked = !btn->isEnabled();
            }
            activeDlg->reject();
        }
    } );
    const Dlg::SpinTuple noneChosen = Dlg::selectSpinPair(
        scope, pairs, spec4d, DimW, DimZ, "Select Matching Spins", anchor );
    QVERIFY( okDisabledWhenAllLinked );
    QVERIFY( noneChosen.empty() );
    sb->unlink( hn13, hFree );

    // 5) ProposeSpinDlg with setLinkSpin(hn13): hbVal is already linked, hFree is free & pre-selected
    ProposeSpinDlg propDlg( scope, pro, AtomType::H1, 1.91, spec4d, "Select Partner" );
    propDlg.setLinkSpin( hn13 );
    bool propHighlightedAndFiltered = false;
    QTimer::singleShot( 0, [&]() {
        Gui::ListView* lv = propDlg.getList();
        QCheckBox* cb = propDlg.findChild<QCheckBox*>();
        if( lv && cb && lv->columns() == 5 && lv->count() >= 2 )
        {
            Gui::ListViewItem* r0 = lv->child( 0 );
            Gui::ListViewItem* r1 = lv->child( 1 );
            const bool initOk = ( !r0->isSelectable() &&
                                  r0->text( 4 ) == "Already linked" &&
                                  r0->background( 0 ).value<QColor>() == Dlg::linkedRowBackground() &&
                                  lv->selectedItem() == r1 );
            cb->setChecked( true );
            propHighlightedAndFiltered = ( initOk && lv->isRowHidden( 0, QModelIndex() ) &&
                                           lv->selectedItem() == r1 );
        }
        propDlg.accept();
    } );
    QVERIFY( propDlg.exec() );
    QVERIFY( propHighlightedAndFiltered );
    QCOMPARE( propDlg.getSpin(), hFree );

    // 6) 2-list Dlg::selectSpinPair (2D NOESY Plane): selecting hn13 on X marks hbVal as linked on Y and pre-selects hFree
    Dlg::SpinRanking lhs( 1 ), rhs( 2 );
    lhs[ 0 ] = std::make_pair( hn13, 0.95f );
    rhs[ 0 ] = std::make_pair( hbVal, 0.92f );
    rhs[ 1 ] = std::make_pair( hFree, 0.70f );
    bool twoListMarkedY0Linked = false;
    QTimer::singleShot( 0, [&]() {
        QDialog* activeDlg = qobject_cast<QDialog*>( QApplication::activeModalWidget() );
        if( activeDlg )
        {
            const QList<Gui::ListView*> lvs = activeDlg->findChildren<Gui::ListView*>();
            if( lvs.size() == 2 && lvs[ 1 ]->count() == 2 )
            {
                Gui::ListViewItem* y0 = lvs[ 1 ]->child( 0 );
                Gui::ListViewItem* y1 = lvs[ 1 ]->child( 1 );
                twoListMarkedY0Linked = ( !y0->isSelectable() &&
                                          y0->text( 4 ) == "Already linked" &&
                                          lvs[ 1 ]->selectedItem() == y1 );
            }
            activeDlg->accept();
        }
    } );
    const Dlg::SpinTuple twoListRes = Dlg::selectSpinPair( scope, lhs, rhs, "Select 2D NOESY" );
    QVERIFY( twoListMarkedY0Linked );
    QCOMPARE( int( twoListRes.size() ), 2 );
    QCOMPARE( twoListRes[ DimX ], hn13 );
    QCOMPARE( twoListRes[ DimY ], hFree );

    scope->close();
}

void TestSpinLinksND::testWindowNormalGeometryAndUnmaximize()
{
    const QRect norm = Root::Application::defaultNormalGeometry();
    QScreen* scr = QGuiApplication::primaryScreen();
    if( scr )
    {
        const QRect avail = scr->availableGeometry();
        if( avail.width() >= 240 && avail.height() >= 200 )
        {
            QVERIFY( norm.width() < avail.width() );
            QVERIFY( norm.height() < avail.height() );
            QVERIFY( norm.width() >= ( avail.width() * 4 ) / 5 );
            QVERIFY( norm.height() >= ( avail.height() * 4 ) / 5 );
            QVERIFY( norm.left() > avail.left() );
            QVERIFY( norm.right() < avail.right() );
            QVERIFY( norm.top() > avail.top() );
            QVERIFY( norm.bottom() < avail.bottom() );
        }
    }

    // 1) GenericScope (FourDScope3 base class): verify initial normal geometry & restore from maximized
    GenericScope* scope = new GenericScope();
    QCOMPARE( scope->geometry().size(), norm.size() );
    scope->showMaximized();
    QTest::qWait( 20 );

    // Simulate compositor/window-system unmaximize transition that shrank the window:
    // (Note: Qt's 'offscreen' QPA plugin does not track QPlatformWindow::setWindowState,
    // so send QWindowStateChangeEvent(WindowMaximized) with windowState() == WindowNoState
    // after calling setWindowState(WindowNoState) to test both real WMs and offscreen CI.)
    scope->resize( 640, 440 );
    scope->setWindowState( Qt::WindowNoState );
    if( !( scope->windowState() & Qt::WindowMaximized ) && scope->size() != norm.size() )
    {
        QWindowStateChangeEvent ev( Qt::WindowMaximized );
        QApplication::sendEvent( scope, &ev );
    }
    QTest::qWait( 20 );
    QCOMPARE( scope->size(), norm.size() );
    scope->close();

    // 2) Lexi::MainWindow (AidaCentral & PolyScope3 base class)
    QPointer<Lexi::MainWindow> mw = new Lexi::MainWindow( 0, true, true, true );
    QCOMPARE( mw->getQt()->geometry().size(), norm.size() );
    mw->getQt()->showMaximized();
    QTest::qWait( 20 );
    mw->getQt()->resize( 640, 440 );
    mw->getQt()->setWindowState( Qt::WindowNoState );
    if( !( mw->getQt()->windowState() & Qt::WindowMaximized ) && mw->getQt()->size() != norm.size() )
    {
        QWindowStateChangeEvent ev( Qt::WindowMaximized );
        QApplication::sendEvent( mw->getQt(), &ev );
    }
    QTest::qWait( 20 );
    QCOMPARE( mw->getQt()->size(), norm.size() );
    mw->getQt()->close();
    QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
}

void TestSpinLinksND::testMovableDialogsAndPopups()
{
    GenericScope* scope = new GenericScope();
    scope->show();
    QTest::qWait( 10 );
    QVERIFY( scope->windowHandle() != 0 );

    // 1) ContourParamDlg (and any QDialog with parent != nullptr) must detach transientParent so Mutter allows dragging
    ContourParamDlg contourDlg( scope );
    QComboBox* combo = new QComboBox( &contourDlg );
    combo->addItem( "Option A" );
    combo->addItem( "Option B" );
    contourDlg.show();
    QTest::qWait( 10 );

    QVERIFY( contourDlg.windowHandle() != 0 );
    QCOMPARE( contourDlg.windowHandle()->transientParent(), static_cast<QWindow*>( 0 ) );

    // Even if Qt internals attempt to re-assign transientParent, the signal guard keeps it detached:
    contourDlg.windowHandle()->setTransientParent( scope->windowHandle() );
    QCOMPARE( contourDlg.windowHandle()->transientParent(), static_cast<QWindow*>( 0 ) );

    // Meanwhile QComboBox popup is a Qt::Popup (NOT QDialog), so its popup window type is preserved
    combo->showPopup();
    QTest::qWait( 10 );
    combo->hidePopup();

    contourDlg.close();
    scope->close();
}

int main( int argc, char** argv )
{
    Root::Application app( argc, argv );
    TestSpinLinksND tc;
    return QTest::qExec( &tc, argc, argv );
}
#include "test_spin_links_nd.moc"
