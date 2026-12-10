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

#include "SpinMatcher.h"
#include <Spec/Project.h>
#include <Spec/Residue.h>
#include <Spec/Spectrum.h>
#include <Spec/SpectrumType.h>
#include <Spec/TypeBase.h>
#include <algorithm>
using namespace Spec;

Fitness SpinMatcher::Fit::getStripFitness() const
{
	return Fitness( d_weight ) * d_sum * Fitness( (d_zero)?0:1 );
}

Fitness SpinMatcher::Fit::getSeqFitness() const
{
	if( d_weight == 0 )
		return 0;
	else
		return d_sum / float( d_weight );
}

static Fitness match( PPM tol, PPM a, PPM b )	// Dreieck. NOTE: gibt Compiler-Error, wenn inline
{
	if( tol < 0.0 )
		return 0.0;
	PPM v = ::fabs( a - b );
	if( tol != 0.0 && v >= 0.0 && v <= tol ) 
		return 1.0 - v / tol; 
	else if( v == 0.0 )
		return 1.0;
	else
		return 0.0;
}

static inline Fitness match2( PPM tol, PPM a, PPM b, float n )	// Parabel
	// n=1: Dreieck, n=2: weiche Parabel, n=4: harte Parabel
	// Parabel sicher besser als Hyperbel, da sowohl a und b mindestens
	// um die Sample-Breite falsch sind. Also sollte Fehler sanft ansteigen.
{
	if( tol < 0.0 )
		return 0.0;
	PPM v = ::fabs( a - b );
	if( tol != 0.0 && v >= 0 && v <= tol ) 
		return 1.0 - ::pow( v / tol, n ); 
	else if( v == 0.0 )
		return 1.0;
	else
		return 0.0;
}

static inline Fitness match3( PPM tol, PPM a, PPM b )	// Rechteck
{
	if( tol < 0.0 )
		return 0.0;
	PPM v = ::fabs( a - b );
	if( v >= 0 && v <= tol ) 
		return 1.0; 
	else 
		return 0.0;
}

void SpinMatcher::getStripMatch(SpinSystem* pred, SpinSystem* succ, Fit& out, 
								Spectrum* spec, bool unlabeled )
{
	/* Strip-Match
    * Folgende Beobachtungen gelten:
    * 1) Wenn zwei Strips nur in einem Link gut passen, ist dies immer noch
    *    schlechter, als wenn sie in zwei Links schlecht passen.
    * 2) Wenn ein Strip zu zwei Kandidaten nur in einem Link passt, hat derjenige
    *    mit der besseren Passung die Nase vorn.
    * 3) Wenn Strips zwei Links anbieten und wenigstens einer davon gar nicht passt,
    *    gehören die Strips nicht zusammen.
    * Ergo folgender Algorithmus
    * 1) Berechne für jeden Link die Passung zw. 0 und 1 für gegebene Toleranz.
    *    Der Toleranzbereich ist einstellbar ein Dreieck oder Rechteck (oder dazwischen).
    * 2) Addiere die Passung aller realisierten Links oder setze diese Null, wenn wenigstens
    *    ein Link nicht passt.
    * 3) Multipliziere diese Summe mit der Anzahl realisierter Links.
    * Note:
    * 1) Geometrisches Mittel zwischen Links-Passungen ist zu streng, d.h. schlecht
    *    passende Werte werden kollektiv zu stark nach unten gezogen. Dasselbe gilt
    *    bereits für deren Multiplikation (unter Annahme unabhängige Ereignisse).
    * 2) Wenn man letzte Mult weglässt,
	*/
#ifdef _DEBUG
	assert( pred != 0 && succ != 0 );
#endif
	out = Fit(); // Nullen

	// Stelle sicher, dass nicht zwei Systeme aus verschiedenen Molekültypen
	// kombiniert werden (also z.B. nicht Amino und Nucleic).
	if( pred->getSysType() && succ->getSysType() &&
		pred->getSysType()->getClass() != succ->getSysType()->getClass() )
		return;

	typedef std::map< Root::Tag, std::set<PPM> > Targets; // Target-Tag, Target-Freq
	Targets targets; 
	const SpinSystem::Spins& predPeaks = pred->getSpins();
	const SpinSystem::Spins& succPeaks = succ->getSpins();
	SpinSystem::Spins::const_iterator peakIdx;
	SpinSystem::Spins::const_iterator targetIdx;
	Fitness res;
	// Gehe durch alle Spins und passe die mit Offset 1 und gleichem Tag zum rechts benachbarten System.
	for( peakIdx = predPeaks.begin(); peakIdx != predPeaks.end(); ++peakIdx )
	{
		if( ( unlabeled || !(*peakIdx)->getLabel().isNull() ) && 
			(*peakIdx)->getLabel().getOffset() == 1 )
		{
			// Falls der aktuelle Peak in pred über einen Link mit succ verbunden ist...
			for( targetIdx = succPeaks.begin(); targetIdx != succPeaks.end(); ++targetIdx )
			{
				if( ( 
						// Falls unlabeled zugelassen müssen wenigstens Atomtypen übereinstimmen
                        ( unlabeled &&
                            ( (*targetIdx)->getLabel().isNull() || (*peakIdx)->getLabel().isNull() ) &&
                            (*peakIdx)->getAtom() == (*targetIdx)->getAtom() ) ||
                            (*peakIdx)->getLabel().getTag() == (*targetIdx)->getLabel().getTag()
					) &&
					(*targetIdx)->getLabel().getOffset() == 0 
				)
				{
					res = match( getTol( (*peakIdx)->getAtom() ), 
						(*peakIdx)->getShift( spec ), (*targetIdx)->getShift( spec ) ); 
					if( res == 0.0 )
						out.d_zero++;
					else
						out.d_weight++;
					out.d_sum += res;
					// TODO: was ist mit Final?
				}
			}
		}
	}
	//TEST if( pred->getId() == 9 && succ->getId() == 68 )
	//	qDebug( "Stop" );

	// Gehe durch alle Spins und passe die mit Offset -1 und gleichem Tag zum links benachbarten System.
	for( peakIdx = succPeaks.begin(); peakIdx != succPeaks.end(); ++peakIdx )
	{
		// TEST SpinLabel succLabel = (*peakIdx)->getLabel();
		if( ( unlabeled || !(*peakIdx)->getLabel().isNull() ) && 
			(*peakIdx)->getLabel().getOffset() == -1 )
		{
			// Falls der aktuelle Peak in pred über einen Link mit succ verbunden ist...
			for( targetIdx = predPeaks.begin(); targetIdx != predPeaks.end(); ++targetIdx )
			{
				// TEST SpinLabel predLabel = (*targetIdx)->getLabel();
				if( ( 
						( 
							unlabeled && 
							( (*targetIdx)->getLabel().isNull() || (*peakIdx)->getLabel().isNull() ) &&
							(*peakIdx)->getAtom() == (*targetIdx)->getAtom() 
						) ||
						(*peakIdx)->getLabel().getTag() == (*targetIdx)->getLabel().getTag() 
					) &&
					(*targetIdx)->getLabel().getOffset() == 0 )
				{
					res = match( getTol( (*peakIdx)->getAtom() ), 
						(*peakIdx)->getShift( spec ), (*targetIdx)->getShift( spec ) );
					if( res == 0.0 )
						out.d_zero++;
					else
						out.d_weight++;
					out.d_sum += res;
					// TODO: was ist mit Final?
				}
			}
		}
	}
}

void SpinMatcher::getStripMatchAll(SpinSystem* pred, SpinSystem* succ, Fit& out, Spectrum* spec )
{
#ifdef _DEBUG
	assert( pred != 0 && succ != 0 );
#endif
	out = Fit(); // Nullen

	// Stelle sicher, dass nicht zwei Systeme aus verschiedenen Molekültypen
	// kombiniert werden (also z.B. nicht Amino und Nucleic).
	if( pred->getSysType() && succ->getSysType() &&
		pred->getSysType()->getClass() != succ->getSysType()->getClass() )
		return;

	typedef std::map< Root::Tag, std::set<PPM> > Targets; // Target-Tag, Target-Freq
	Targets targets; 
	const SpinSystem::Spins& predPeaks = pred->getSpins();
	const SpinSystem::Spins& succPeaks = succ->getSpins();
	SpinSystem::Spins::const_iterator peakIdx;
	SpinSystem::Spins::const_iterator targetIdx;
	Fitness res;
	// Mache vollständige Kreuzkorrelation zwischen pred und succ
	for( peakIdx = predPeaks.begin(); peakIdx != predPeaks.end(); ++peakIdx )
	{
		for( targetIdx = succPeaks.begin(); targetIdx != succPeaks.end(); ++targetIdx )
		{
			// Nur Atome derselben Sorte vergleichen. Tag und Offset egal
			if( (*peakIdx)->getAtom() == (*targetIdx)->getAtom() )
			{
				res = match( getTol( (*peakIdx)->getAtom() ), 
					(*peakIdx)->getShift( spec ), (*targetIdx)->getShift( spec ) );
				if( res == 0.0 )
					out.d_zero++;
				else
					out.d_weight++;
				out.d_sum += res;
			}
		}
	}
}

void SpinMatcher::getStripMatchOne(Spin* ref, SpinSystem* succ, Fit& out, Spectrum* spec )
{
#ifdef _DEBUG
	assert( ref != 0 && succ != 0 );
#endif

	SpinList sl( 1 );
	sl[ 0 ] = ref;
	getStripMatchList( sl, succ, out, spec );
}

void SpinMatcher::getStripMatchList(const SpinList& refs, SpinSystem* succ, 
									Fit& out, Spectrum* spec )
{
	// Wie getStripMatchOne, einfach für eine Liste von Spins
#ifdef _DEBUG
	assert( succ != 0 );
#endif
	out = Fit(); // Nullen

	typedef std::map< Root::Tag, std::set<PPM> > Targets; // Target-Tag, Target-Freq
	Targets targets; 
	const SpinSystem::Spins& succPeaks = succ->getSpins();
	SpinSystem::Spins::const_iterator targetIdx;
	Fitness res;
	Spin* ref;
	int weight = 0;
	for( int spinIdx = 0; spinIdx < refs.size(); spinIdx++ )
	{
		ref = refs[ spinIdx ];
		weight = out.d_weight;
		// Suche alle Strips, die zum gegebenen Spin bezgl. Shift und Atomsorte passen
		for( targetIdx = succPeaks.begin(); targetIdx != succPeaks.end(); ++targetIdx )
		{
			// Nur Atome derselben Sorte vergleichen
			if( ref->getAtom() == (*targetIdx)->getAtom() )
			{
				res = match( getTol( ref->getAtom() ), 
					ref->getShift( spec ), (*targetIdx)->getShift( spec ) );
				if( res != 0.0 )
					out.d_weight++;
				out.d_sum += res;
			}
		}
		if( weight == out.d_weight )	// Es sind keine neuen Komponenten hinzugekommen
			out.d_zero++;				// Zählt, bei wievielen Referenzen das System nicht passt
	}
}

PPM SpinMatcher::getTol(AtomType t)
{
	if( d_tol.find( t ) == d_tol.end() )
		d_tol[ t ] = AtomType::getStdTolerance( t ); 
	return d_tol[ t ]; // TODO: Notify
}

void SpinMatcher::getSeqMatch(SpinSystem * strip, Residue * resi, Fit & out, Spectrum* spec ) const
{
	getSeqMatch( strip, 0, resi, out, spec );
}

void SpinMatcher::getSeqMatch(SpinSystem * strip, Root::Index off, 
							  Residue * resi, Fit & out, Spectrum* spec ) const
{
	assert( strip );
	assert( resi );

	const SpinSystem::Spins& peaks = strip->getSpins();
	SpinSystem::Spins::const_iterator peakIdx;

	// Folgende beiden Flags müssen false sein, wenn der Strip nicht direkt dem
	// residue gegenübersteht bzw. off != 0.
	out.d_excluded = false;
	
	// Wenn System-Candidates definiert und ResidueType nicht darunter, dann sperren.
	if( !strip->getCands().empty() && strip->getCands().count( resi->getType() ) == 0 )
		out.d_excluded = true;

	if( strip->getSysType() )
	{
		// RK 26.2.04: sobald System auf Type zeigt, nur noch an korrektes
		// Residue mit ResiType = SysType zuweisen.
		// RK 20.6.05: wenn Matches vorhanden sind, gilt nicht mehr SysType-Match.
		if( strip->getSysType()->getMatches().empty() )
		{
			if( strip->getSysType() != resi->getType()->getSysType() )
				out.d_excluded = true;
		}else if( !strip->getSysType()->hasMatch( resi->getType() ) )
			out.d_excluded = true;
	}

	out.d_assigned = ( off == 0 && strip->getAssig() == resi );

	out.d_sum = 0.0;
	out.d_weight = 0;
	out.d_zero = 0;

	DisPar value;
	Fitness f;
	for( peakIdx = peaks.begin(); peakIdx != peaks.end(); ++peakIdx )
	{
		// Gehe durch jeden Peak und berechne anhand Tag den Beitrag zur Fitness.
		const SpinLabel& l = (*peakIdx)->getLabel();

		if( !l.isNull() && l.getOffset() == off && l.isFinal() )	// TODO: Final?
		{
			value = resi->getDisPar( l.getTag() );
			if( value.isValid() )
			{
				// Peak trägt nur zur Fitness bei, wenn Sequenz einen Wert zum Tag kennt.
				f = value.triangle( (*peakIdx)->getShift( spec ) ); 
				if( f == 0.0 )
					out.d_zero++;
				else
					out.d_weight++;
				out.d_sum += f;
			}
		}
	}
}

void SpinMatcher::setTol(AtomType t, PPM p)
{
	d_tol[ t ] = p;
	// TODO: Notify
}

SpinMatcher::Result SpinMatcher::findMatchingSpins(SpinBase * base, 
				AtomType t, PPM p, Spectrum* spec )
{
	assert( base );
	PPM tol = getTol( t );
	const SpinBase::SpinMap& spins = base->getSpins();
	SpinBase::SpinMap::const_iterator p1;
	Fitness f;
	typedef std::set< std::pair<Fitness,Spin*> > Hits;
	Hits hits;
	for( p1 = spins.begin(); p1 != spins.end(); ++p1 )
	{
		if( (*p1).second->getAtom() == t )
		{
			f = match( tol, (*p1).second->getShift( spec ), p );
			if( f > 0.0 )
			{
				hits.insert( std::make_pair( f, (*p1).second.deref() ) );
			}
		}
	}
	Result res( hits.size() );
	int i = 0;
	Hits::reverse_iterator p2;
	for( p2 = hits.rbegin(); p2 != hits.rend(); ++p2, i++ )
		res[ i ] = std::make_pair( (*p2).second, (*p2).first );
	return res;
}

static Root::SymbolString resolveTagInResidueType( const ResidueType* rt, Root::SymbolString tag )
{
	if( rt == 0 || tag.isNull() )
		return tag;
	if( rt->getAtom( tag ) != 0 || rt->getGroup( tag ) != 0 )
		return tag;
	const QByteArray s( tag.data() );
	if( s.size() > 2 )
	{
		const char last = s[ s.size() - 1 ];
		if( last >= '1' && last <= '3' )
		{
			const Root::SymbolString base( s.left( s.size() - 1 ).constData() );
			if( rt->getAtom( base ) != 0 || rt->getGroup( base ) != 0 )
				return base;
		}
	}
	return Root::SymbolString();
}

static bool matchPathInResidueType( const ResidueType* rt,
	Root::SymbolString rawFrom, Root::SymbolString rawTo,
	const SpectrumType::Procedure& proc, int sFrom, int sTo )
{
	if( rt == 0 )
		return false;
	const Root::SymbolString tagFrom = resolveTagInResidueType( rt, rawFrom );
	const Root::SymbolString tagTo = resolveTagInResidueType( rt, rawTo );
	if( tagFrom.isNull() || tagTo.isNull() )
		return false;
	if( !proc[ sFrom ].d_range.isNull() )
	{
		const DisPar dp = rt->getDisPar( tagFrom );
		if( dp.d_mean != DisPar::Undefined && !proc[ sFrom ].d_range.contains( dp.d_mean ) )
			return false;
	}
	std::set<Root::SymbolString> current;
	current.insert( tagFrom );
	for( int k = sFrom + 1; k <= sTo; ++k )
	{
		std::set<Root::SymbolString> next;
		const SpectrumType::Step& stp = proc[ k ];
		if( stp.d_hops == 0 )
		{
			for( std::set<Root::SymbolString>::const_iterator it = current.begin(); it != current.end(); ++it )
			{
				const Atom* a = rt->getAtom( *it );
				const AtomGroup* g = rt->getGroup( *it );
				if( ( a && ( stp.d_atom.isNone() || a->getType() == stp.d_atom ) ) || g != 0 )
					next.insert( *it );
			}
		}else
		{
			for( std::set<Root::SymbolString>::const_iterator it = current.begin(); it != current.end(); ++it )
			{
				const SpinLabelSet found = rt->find( *it, stp.d_atom, stp.d_hops, stp.d_repeat, true, stp.d_range );
				for( SpinLabelSet::const_iterator fit = found.begin(); fit != found.end(); ++fit )
					next.insert( (*fit).getTag() );
			}
		}
		current.swap( next );
		if( current.empty() )
			return false;
	}
	return current.count( tagTo ) > 0;
}

static bool areSpinsBondedAlongProc( Spin* spinFrom, Spin* spinTo,
	SpectrumType* st, int sFrom, int sTo )
{
	if( spinFrom == 0 || spinTo == 0 || st == 0 )
		return false;
	SpinSystem* sys = spinFrom->getSystem();
	if( sys == 0 || sys != spinTo->getSystem() )
		return false;

	const SpinLabel& lf = spinFrom->getLabel();
	const SpinLabel& lt = spinTo->getLabel();
	if( !lf.isNull() && !lt.isNull() && lf.getOffset() != lt.getOffset() )
		return false;
	if( lf.isNull() || lt.isNull() )
		return true;

	const SpectrumType::Procedure& proc = st->getProc();
	const Root::Index off = lf.getOffset();
	ResidueType* rt = 0;
	if( sys->getAssig() != 0 )
	{
		Residue* r = sys->getAssig();
		if( off == -1 )
			r = ( r->getPred() && r->getPred()->getChain() == r->getChain() ) ? r->getPred() : 0;
		else if( off == 1 )
			r = ( r->getSucc() && r->getSucc()->getChain() == r->getChain() ) ? r->getSucc() : 0;
		else if( off != 0 )
			r = 0;
		if( r != 0 )
			rt = r->getType();
	}else if( off == 0 && sys->getSysType() != 0 && sys->getSysType()->getRt() != 0 )
	{
		rt = sys->getSysType()->getRt();
	}

	if( rt != 0 )
		return matchPathInResidueType( rt, lf.getTag(), lt.getTag(), proc, sFrom, sTo );

	if( off == 0 && !sys->getCands().empty() )
	{
		const SpinSystem::Candidates& cands = sys->getCands();
		for( SpinSystem::Candidates::const_iterator it = cands.begin(); it != cands.end(); ++it )
		{
			if( matchPathInResidueType( *it, lf.getTag(), lt.getTag(), proc, sFrom, sTo ) )
				return true;
		}
		return false;
	}

	const TypeBase* tb = st->getOwner();
	if( tb == 0 )
		return true;

	const ResidueType* gen = tb->getGenFromSys( sys );
	if( gen != 0 &&
		!resolveTagInResidueType( gen, lf.getTag() ).isNull() &&
		!resolveTagInResidueType( gen, lt.getTag() ).isNull() )
	{
		return matchPathInResidueType( gen, lf.getTag(), lt.getTag(), proc, sFrom, sTo );
	}

	const TypeBase::ResidueTypeMap& rts = tb->getResidueTypes();
	for( TypeBase::ResidueTypeMap::const_iterator it = rts.begin(); it != rts.end(); ++it )
	{
		if( matchPathInResidueType( (*it).second, lf.getTag(), lt.getTag(), proc, sFrom, sTo ) )
			return true;
	}
	return false;
}

bool SpinMatcher::areDimsCovalentlyBound( Spectrum* spec, Dimension d1, Dimension d2 )
{
	if( spec == 0 || spec->getType() == 0 )
		return false;
	if( d1 < 0 || d2 < 0 || d1 >= spec->getDimCount() || d2 >= spec->getDimCount() || d1 == d2 )
		return false;
	SpectrumType* st = spec->getType();
	const SpectrumType::Procedure& proc = st->getProc();
	const int s1 = st->getStepNr( spec->mapToType( d1 ) );
	const int s2 = st->getStepNr( spec->mapToType( d2 ) );
	if( s1 < 0 || s2 < 0 || s1 == s2 || s1 >= int( proc.size() ) || s2 >= int( proc.size() ) )
		return false;
	const int sFrom = ( s1 < s2 ) ? s1 : s2;
	const int sTo = ( s1 < s2 ) ? s2 : s1;
	bool hasPositiveHops = false;
	for( int k = sFrom + 1; k <= sTo; ++k )
	{
		if( proc[ k ].d_hops < 0 )
			return false;
		if( proc[ k ].d_hops > 0 )
			hasPositiveHops = true;
	}
	return hasPositiveHops;
}

SpinMatcher::PairResult SpinMatcher::findMatchingSpinPairs(
	SpinBase* base, Spectrum* spec, Dimension d1, PPM p1, Dimension d2, PPM p2 )
{
	assert( base );
	PairResult out;
	if( !areDimsCovalentlyBound( spec, d1, d2 ) )
		return out;

	SpectrumType* st = spec->getType();
	const int s1 = st->getStepNr( spec->mapToType( d1 ) );
	const int s2 = st->getStepNr( spec->mapToType( d2 ) );
	const bool forward = ( s1 < s2 );
	const int sFrom = forward ? s1 : s2;
	const int sTo = forward ? s2 : s1;

	const Result r1 = findMatchingSpins( base, spec->getColor( d1 ), p1, spec );
	const Result r2 = findMatchingSpins( base, spec->getColor( d2 ), p2, spec );
	if( r1.empty() || r2.empty() )
		return out;

	std::vector<SpinPairHit> hits;
	for( int i = 0; i < int( r1.size() ); ++i )
	{
		Spin* sp1 = r1[ i ].first;
		const Fitness f1 = r1[ i ].second;
		if( sp1 == 0 || sp1->getSystem() == 0 || f1 <= 0.0 )
			continue;
		for( int j = 0; j < int( r2.size() ); ++j )
		{
			Spin* sp2 = r2[ j ].first;
			const Fitness f2 = r2[ j ].second;
			if( sp2 == 0 || sp2->getSystem() != sp1->getSystem() || f2 <= 0.0 )
				continue;
			Spin* spinFrom = forward ? sp1 : sp2;
			Spin* spinTo = forward ? sp2 : sp1;
			if( !areSpinsBondedAlongProc( spinFrom, spinTo, st, sFrom, sTo ) )
				continue;

			const double u1 = 1.0 - double( f1 );
			const double u2 = 1.0 - double( f2 );
			const Fitness fit = Fitness( 1.0 - ::sqrt( 0.5 * ( u1 * u1 + u2 * u2 ) ) );
			if( fit > 0.0 )
				hits.push_back( SpinPairHit( sp1, sp2, fit, f1, f2 ) );
		}
	}

	std::sort( hits.begin(), hits.end(), []( const SpinPairHit& a, const SpinPairHit& b ) {
		if( a.d_fit != b.d_fit )
			return a.d_fit > b.d_fit;
		const Fitness sa = a.d_fitFirst + a.d_fitSecond;
		const Fitness sb = b.d_fitFirst + b.d_fitSecond;
		if( sa != sb )
			return sa > sb;
		if( a.d_first->getId() != b.d_first->getId() )
			return a.d_first->getId() < b.d_first->getId();
		return a.d_second->getId() < b.d_second->getId();
	} );

	out.assign( hits.size(), SpinPairHit() );
	for( size_t k = 0; k < hits.size(); ++k )
		out[ int( k ) ] = hits[ k ];
	return out;
}
