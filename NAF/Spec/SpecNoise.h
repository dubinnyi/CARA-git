#ifndef CARA_SPEC_SPECNOISE_H
#define CARA_SPEC_SPECNOISE_H

#include <Root/Resource.h>
#include <Spec/Buffer.h>
#include <Spec/Spectrum.h>
#include <Spec/Units.h>
#include <QByteArray>
#include <QString>
#include <utility>
#include <vector>

namespace Spec
{
    // PlaneNoiseGrid2D provides O(1) lookup of local noise threshold T_loc(x, y)
    // for a displayed 2D buffer of size (nx x ny), combining global baseline sigma,
    // orthogonal hyperplane/projection noise, and 1D row/column noise projections.
    struct PlaneNoiseGrid2D
    {
        Amplitude baseSigma = 0.0f;
        Amplitude baseThreshold = 0.0f;
        Amplitude orthoSigma = 0.0f;
        float kFactor = 3.7f;
        int nx = 0;
        int ny = 0;
        bool hasElevated = false;
        std::vector<Amplitude> colThreshold; // size nx (along DimX)
        std::vector<Amplitude> rowThreshold; // size ny (along DimY)
        Amplitude orthoThreshold = 0.0f;

        inline Amplitude localThresholdAtCell( int col, int row ) const
        {
            if( !hasElevated )
                return baseThreshold;
            Amplitude t = ( orthoThreshold > baseThreshold ) ? orthoThreshold : baseThreshold;
            if( col >= 0 && col < nx && colThreshold[ static_cast<size_t>( col ) ] > t )
                t = colThreshold[ static_cast<size_t>( col ) ];
            if( col + 1 >= 0 && col + 1 < nx && colThreshold[ static_cast<size_t>( col + 1 ) ] > t )
                t = colThreshold[ static_cast<size_t>( col + 1 ) ];
            if( row >= 0 && row < ny && rowThreshold[ static_cast<size_t>( row ) ] > t )
                t = rowThreshold[ static_cast<size_t>( row ) ];
            if( row + 1 >= 0 && row + 1 < ny && rowThreshold[ static_cast<size_t>( row + 1 ) ] > t )
                t = rowThreshold[ static_cast<size_t>( row + 1 ) ];
            return t;
        }
    };

    // SliceNoise1D provides the local noise threshold envelope +/- T_loc(i)
    // along a displayed 1D slice buffer for rendering dashed noise bounds
    // and evaluating local 1D signal-to-noise.
    struct SliceNoise1D
    {
        Amplitude baseSigma = 0.0f;
        Amplitude baseThreshold = 0.0f;
        float kFactor = 3.7f;
        bool hasElevated = false;
        std::vector<Amplitude> threshold; // size == buffer.getCellCount()

        inline Amplitude thresholdAt( int idx ) const
        {
            if( !hasElevated || idx < 0 || size_t( idx ) >= threshold.size() )
                return baseThreshold;
            return threshold[ size_t( idx ) ];
        }
    };

    // SpecNoiseProfile caches the robust nD NMR noise model of a root Spectrum
    // in its native unrotated sample coordinates:
    //  - Global thermal/NUS baseline RMS standard deviation (d_baseSigma) and empirical upper-tail
    //    parameters (d_tailQ998, d_tailGamma, d_madToSigma) calibrated from peak-free quiet blocks,
    //    accurately handling both FT Gaussian spectra and heavy-tailed NUS reconstructions
    //  - Sparse (n-1)D line-noise projections P^{(-k)}(x_{-k}) computed via segmented lower-quartile
    //    statistics so localized real peak clusters never create false "mountain" elevations while
    //    genuine edge-to-edge t1/water/NUS noise stripes and planes are accurately captured
    //  - 1D axis hyperplane noise profiles for instant 3D/4D plane-noise detection
    // Reusable for both contour/slice visualization and future automated nD peak picking.
    class SpecNoiseProfile : public Root::Resource
    {
    public:
        typedef std::vector< std::pair<Root::Int64, Amplitude> > SparseProjection;

        SpecNoiseProfile();

        Dimension getDimCount() const { return Dimension( d_ext.size() ); }
        const Root::Extension& getExtension() const { return d_ext; }

        Amplitude getBaseSigma() const { return d_baseSigma; }
        Amplitude getMedian() const { return d_median; }
        float getMadToSigma() const { return d_madToSigma; }
        Amplitude getTailQ998() const { return d_tailQ998; }
        float getTailGamma() const { return d_tailGamma; }
        bool hasFullProjections() const { return d_hasFullProjections; }

        // Spectrum-calibrated tail multiplier T_base(M) / d_baseSigma placing a handful of genuine
        // noise contours on an empty plane of M samples for both Gaussian (gamma=1) and NUS (gamma>1) noise.
        float tailMultiplierForSamples( Root::Int64 planeSamples ) const;

        // Baseline contour threshold T_base(M) = tailMultiplierForSamples(M) * d_baseSigma.
        Amplitude autoThresholdForSamples( Root::Int64 planeSamples ) const
        {
            return tailMultiplierForSamples( planeSamples ) * d_baseSigma;
        }

        // Local noise standard deviation sigma_loc(p) at native nD sample coordinate p.
        // Equals exact getBaseSigma() everywhere outside elevated noise bands/planes.
        Amplitude getLocalSigma( const Root::Point& nativePoint ) const;

        // Local ridge-aware signal-to-noise ratio |amp - median| / sigma_loc(p) for nD peak picking.
        float getSignalToNoise( const Root::Point& nativePoint, Amplitude amp ) const;

        // Query single (n-1)D projection P^{(-omitDim)}(x_{-omitDim}); returns baseSigma if not elevated.
        Amplitude getProjectionSigma( Dimension omitDim, Root::Int64 projLinearIndex ) const;

        // Query 1D hyperplane noise profile along dim at sample index s.
        Amplitude getAxisPlaneSigma( Dimension dim, Sample s ) const;

        // Deadzone threshold above which a segmented line of length L is treated as an elevated t1-noise band/plane.
        static Amplitude elevationDeadzone( Amplitude baseSigma, Sample lineLength, float tailGamma = 1.0f );

        // Robust Median Absolute Deviation (MAD * madToSigma) scale estimator on a sample array.
        static Amplitude computeRobustSigma( std::vector<Amplitude>& scratch,
                                             Amplitude* medianOut = 0,
                                             float madToSigma = 1.4826022f );

        // Segmented lower-quartile (~16-18th percentile across contiguous sub-windows) line noise estimator:
        // immune to localized cross-peak clusters along up to ~80% of the line while accurately measuring
        // continuous edge-to-edge t1/water noise ridges.
        static Amplitude computeSegmentedLineSigma( const Amplitude* data,
                                                    Sample len,
                                                    float madToSigma = 1.4826022f );

        // Default Gaussian noise-floor multiplier k(M) when no empirical tail profile is available.
        static float autoMultiplierForSamples( Root::Int64 planeSamples );

        bool loadFromCacheFile( const QString& cachePath, Root::Int64 expectedBytes, qint64 expectedMtime );
        bool saveToCacheFile( const QString& cachePath, Root::Int64 expectedBytes, qint64 expectedMtime ) const;

    private:
        friend class SpecNoiseManager;

        Root::Extension d_ext;
        Amplitude d_baseSigma;
        Amplitude d_median;
        float d_madToSigma;
        Amplitude d_tailQ998;
        float d_tailGamma;
        bool d_hasFullProjections;
        std::vector< std::vector<Amplitude> > d_axisPlaneSigma; // [dim][sample]
        std::vector<SparseProjection> d_sparseProj;             // [omitDim] sorted pairs (projIdx, sigma)
    };

    class SpecNoiseManager
    {
    public:
        // Unwraps SpecProjector / SpecRotator / SpectrumPeer wrappers, returning (or computing & caching)
        // the root spectrum's SpecNoiseProfile and the amplitude scale factor applied by SpectrumPeer(s).
        static Root::Ref<SpecNoiseProfile> getProfile( const Spectrum* spec, Amplitude* ampFactorOut = 0 );

        // Computes the automatic baseline contour threshold T_base(M) for a view spectrum
        // and plane sample count M (e.g. 16384 for 128x128 4D Ortho, 2097152 for 2048x1024 2D TROSY).
        static Amplitude estimateAutoBaseThreshold( const Spectrum* spec,
                                                    Root::Int64 planeSamples = 16384,
                                                    Amplitude* baseSigmaOut = 0 );

        // Builds a 2D PlaneNoiseGrid2D for a loaded 2D Buffer displayed from viewSpec, combining
        // the cached nD projections with segmented in-buffer row/column t1-band projections.
        static PlaneNoiseGrid2D evaluatePlaneNoise( const Spectrum* viewSpec,
                                                    const Buffer& planeBuffer,
                                                    Root::Int64 refPlaneSamples = 0,
                                                    float gain = 1.0f );

        // Builds a 1D SliceNoise1D envelope (+/- T_loc) for a loaded 1D slice Buffer displayed from sliceSpec.
        // When refPlaneSamples <= 0, automatically matches the parent 2D plane's sample count.
        static SliceNoise1D evaluateSliceNoise( const Spectrum* sliceSpec,
                                                const Buffer& sliceBuffer,
                                                Root::Int64 refPlaneSamples = 0,
                                                float gain = 1.0f );

        // Evaluates local noise sigma at an arbitrary PpmPoint in viewSpec coordinates (for peak picking).
        static Amplitude getLocalSigmaPpm( const Spectrum* viewSpec, const PpmPoint& pt );

        // Clears in-memory cache (e.g. for unit testing).
        static void clearMemoryCache();
    };
}

#endif // CARA_SPEC_SPECNOISE_H
