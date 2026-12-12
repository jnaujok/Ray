/*************************************************************************
*   CLensFlare                                                           *
*                                                                        *
*   Lens flare traced from the lights through the lens. See LensFlare.h. *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "LensFlare.h"
#include "Lens.h"
#include "Scene.h"
#include "Camera.h"
#include "Light.h"
#include "Material.h"
#include "MaterialList.h"
#include "Filters.h"
#include "Parallel.h"
#include "Rays.h"
#include "Spectrum.h"

#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>

namespace
{
        // The thin films of a coating, from the air side: index and
        // thickness (nm). A quarter wave of magnesium fluoride at 550 nm,
        // and a three-layer broadband multicoat, the classic design of the
        // 1970s: quarter, half and quarter waves at 510 nm of MgF2, a high
        // index (2.05, ZrO2) and a medium one matched to the glass (1.38
        // times the root of its index, so the quarter waves cancel there),
        // which reflects under 0.1% from 480 to 560 nm and up to about 0.5%
        // at the violet end and 0.5 to 1% at the deep red.
    struct SLayer
    {
        double  nIndex;
        double  nThickness;
    };

    const SLayer s_aoSingle[] = { { 1.38, 550.0 / ( 4.0 * 1.38 ) } };
    void MultiLayers( double nGlass, SLayer aoLayers[ 3 ] )
    {
        double nMedium = 1.38 * sqrt( nGlass );

        aoLayers[ 0 ].nIndex = 1.38;
        aoLayers[ 0 ].nThickness = 510.0 / ( 4.0 * 1.38 );
        aoLayers[ 1 ].nIndex = 2.05;
        aoLayers[ 1 ].nThickness = 510.0 / ( 2.0 * 2.05 );
        aoLayers[ 2 ].nIndex = nMedium;
        aoLayers[ 2 ].nThickness = 510.0 / ( 4.0 * nMedium );
    }

        // The reflectance of a stack of thin films between an ambient medium
        // and a substrate (both clear), for light whose n sin(theta) is
        // nInvariant, by the characteristic matrices of the layers: the
        // average of s and p. With no layers, Fresnel's equations; past the
        // critical angle, 1.
    double StackReflectance( double nAmbient, double nSubstrate, const SLayer *aoLayers, int nLayers, double nInvariant,
                             double nNanometers )
    {
        typedef std::complex<double> C;
        double nTotal = 0.0;

        for ( int nPolarization = 0; nPolarization < 2; nPolarization++ )
        {
            auto Cosine = [ nInvariant ]( double nIndex ) -> C
            {
                double nSin = nInvariant / nIndex;

                return std::sqrt( C( 1.0 - ( nSin * nSin ), 0.0 ) );
            };
            auto Admittance = [ nPolarization ]( double nIndex, C oCos ) -> C
            {
                return ( nPolarization == 0 ) ? C( nIndex, 0.0 ) * oCos : C( nIndex, 0.0 ) / oCos;
            };
            C   oCosAmbient = Cosine( nAmbient );
            C   oEtaAmbient = Admittance( nAmbient, oCosAmbient );
            C   oEtaSubstrate = Admittance( nSubstrate, Cosine( nSubstrate ) );
            C   aoM[ 2 ][ 2 ] = { { C( 1.0, 0.0 ), C( 0.0, 0.0 ) }, { C( 0.0, 0.0 ), C( 1.0, 0.0 ) } };

            for ( int nLayer = 0; nLayer < nLayers; nLayer++ )
            {
                C   oCos = Cosine( aoLayers[ nLayer ].nIndex );
                C   oEta = Admittance( aoLayers[ nLayer ].nIndex, oCos );
                C   oDelta = C( 2.0 * PI * aoLayers[ nLayer ].nIndex * aoLayers[ nLayer ].nThickness / nNanometers, 0.0 ) * oCos;
                C   oI( 0.0, 1.0 );
                C   aoL[ 2 ][ 2 ] = { { std::cos( oDelta ), oI * std::sin( oDelta ) / oEta },
                                      { oI * oEta * std::sin( oDelta ), std::cos( oDelta ) } };
                C   aoN[ 2 ][ 2 ];

                for ( int nRow = 0; nRow < 2; nRow++ )
                    for ( int nColumn = 0; nColumn < 2; nColumn++ )
                        aoN[ nRow ][ nColumn ] = ( aoM[ nRow ][ 0 ] * aoL[ 0 ][ nColumn ] ) + ( aoM[ nRow ][ 1 ] * aoL[ 1 ][ nColumn ] );
                for ( int nRow = 0; nRow < 2; nRow++ )
                    for ( int nColumn = 0; nColumn < 2; nColumn++ )
                        aoM[ nRow ][ nColumn ] = aoN[ nRow ][ nColumn ];
            }

            C   oB = aoM[ 0 ][ 0 ] + ( aoM[ 0 ][ 1 ] * oEtaSubstrate );
            C   oC = aoM[ 1 ][ 0 ] + ( aoM[ 1 ][ 1 ] * oEtaSubstrate );
            C   oDenominator = ( oEtaAmbient * oB ) + oC;

            if ( std::abs( oDenominator ) == 0.0 )
                return 1.0;

            C   oR = ( ( oEtaAmbient * oB ) - oC ) / oDenominator;

            nTotal += 0.5 * std::norm( oR );
        }
        return ( nTotal > 1.0 ) ? 1.0 : nTotal;
    }

    uint64_t Mix( uint64_t nValue )
    {
        nValue += 0x9E3779B97F4A7C15ULL;
        nValue = ( nValue ^ ( nValue >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
        nValue = ( nValue ^ ( nValue >> 27 ) ) * 0x94D049BB133111EBULL;
        return nValue ^ ( nValue >> 31 );
    }

        // A small generator of its own, so the flare is the same on every
        // machine and with any number of threads.
    struct SRandom
    {
        uint64_t nState;

        explicit SRandom( uint64_t nSeed ) : nState( Mix( nSeed ) ) {}
        FLT Next( void )
        {
            nState = Mix( nState );
            return (FLT)( (double)( nState >> 11 ) * ( 1.0 / 9007199254740992.0 ) );
        }
    };

    void Unit( FLT anV[ 3 ] )
    {
        FLT nLength = SQRT( ( anV[ 0 ] * anV[ 0 ] ) + ( anV[ 1 ] * anV[ 1 ] ) + ( anV[ 2 ] * anV[ 2 ] ) );

        if ( nLength > 0.0 )
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anV[ nAxis ] /= nLength;
    }

        // A direction about anNormal (unit), cosine-weighted.
    void Lambert( const FLT anNormal[ 3 ], FLT nU, FLT nV, FLT anOut[ 3 ] )
    {
        FLT anA[ 3 ];
        FLT anB[ 3 ];

        if ( ABS( anNormal[ 0 ] ) < 0.9 )
        {
            anA[ 0 ] = 0.0; anA[ 1 ] = -anNormal[ 2 ]; anA[ 2 ] = anNormal[ 1 ];
        }
        else
        {
            anA[ 0 ] = anNormal[ 2 ]; anA[ 1 ] = 0.0; anA[ 2 ] = -anNormal[ 0 ];
        }
        Unit( anA );
        anB[ 0 ] = ( anNormal[ 1 ] * anA[ 2 ] ) - ( anNormal[ 2 ] * anA[ 1 ] );
        anB[ 1 ] = ( anNormal[ 2 ] * anA[ 0 ] ) - ( anNormal[ 0 ] * anA[ 2 ] );
        anB[ 2 ] = ( anNormal[ 0 ] * anA[ 1 ] ) - ( anNormal[ 1 ] * anA[ 0 ] );

        FLT nRadius = SQRT( nU );
        FLT nAngle = 2.0 * PI * nV;
        FLT nX = nRadius * COS( nAngle );
        FLT nY = nRadius * SIN( nAngle );
        FLT nZ = SQRT( ( std::max )( (FLT)0.0, (FLT)( 1.0 - nU ) ) );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anOut[ nAxis ] = ( nX * anA[ nAxis ] ) + ( nY * anB[ nAxis ] ) + ( nZ * anNormal[ nAxis ] );
    }

        // A triangle of a ghost on the image: its corners (pixels), and the
        // light it carries (the sum of the pixel values it adds).
    struct STriangle
    {
        float   anX[ 3 ];
        float   anY[ 3 ];
        float   anLight[ 3 ];
    };

        // Lays a triangle's light on the rows nTop to nBottom - 1 of the
        // image: spread evenly over its area (4 x 4 points a pixel), or, for
        // one smaller than two pixels, all in the pixel under its middle.
    void Rasterize( const STriangle &oTriangle, int nWidth, int nTop, int nBottom, std::vector<double> &anImage )
    {
        double nX0 = oTriangle.anX[ 0 ], nY0 = oTriangle.anY[ 0 ];
        double nX1 = oTriangle.anX[ 1 ], nY1 = oTriangle.anY[ 1 ];
        double nX2 = oTriangle.anX[ 2 ], nY2 = oTriangle.anY[ 2 ];
        double nArea = 0.5 * ( ( ( nX1 - nX0 ) * ( nY2 - nY0 ) ) - ( ( nX2 - nX0 ) * ( nY1 - nY0 ) ) );
        double nAbsArea = ABS( nArea );

        if ( nAbsArea < 0.5 )
        {
                // Shared among the four pixels round its middle, by how near
                // it is to each one's center.
            double nU = ( ( nX0 + nX1 + nX2 ) / 3.0 ) - 0.5;
            double nV = ( ( nY0 + nY1 + nY2 ) / 3.0 ) - 0.5;
            int    nColumn = (int)floor( nU );
            int    nRow = (int)floor( nV );
            double nAcross = nU - nColumn;
            double nDown = nV - nRow;

            for ( int nCorner = 0; nCorner < 4; nCorner++ )
            {
                int    nX = nColumn + ( nCorner % 2 );
                int    nY = nRow + ( nCorner / 2 );
                double nShare = ( ( nCorner % 2 ) ? nAcross : 1.0 - nAcross ) * ( ( nCorner / 2 ) ? nDown : 1.0 - nDown );

                if ( nX < 0 || nX >= nWidth || nY < nTop || nY >= nBottom )
                    continue;

                size_t nPixel = ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3;

                for ( int nChannel = 0; nChannel < 3; nChannel++ )
                    anImage[ nPixel + (size_t)nChannel ] += nShare * oTriangle.anLight[ nChannel ];
            }
            return;
        }

            // Four rows of points a pixel, each crossed by the triangle over
            // a span worked out from its edges; the triangle's light is
            // shared by how many of its points fall in each pixel, counted
            // over the whole of it, so none is lost or gained.
        double nTopY = (std::min)( nY0, (std::min)( nY1, nY2 ) );
        double nBottomY = (std::max)( nY0, (std::max)( nY1, nY2 ) );
        int    nFirstRow = (int)ceil( ( nTopY * 4.0 ) - 0.5 );
        int    nLastRow = (int)floor( ( nBottomY * 4.0 ) - 0.5 );
        double anEdgeX[ 3 ][ 2 ] = { { nX0, nX1 }, { nX1, nX2 }, { nX2, nX0 } };
        double anEdgeY[ 3 ][ 2 ] = { { nY0, nY1 }, { nY1, nY2 }, { nY2, nY0 } };
        auto   Span = [ & ]( int nSubRow, int &nFirst, int &nLast ) -> BOOL
        {
            double nY = ( nSubRow + 0.5 ) / 4.0;
            double nLow = 1e30, nHigh = -1e30;

            for ( int nEdge = 0; nEdge < 3; nEdge++ )
            {
                double nA = anEdgeY[ nEdge ][ 0 ], nB = anEdgeY[ nEdge ][ 1 ];

                if ( ( nY < (std::min)( nA, nB ) ) || ( nY > (std::max)( nA, nB ) ) || nA == nB )
                    continue;

                double nX = anEdgeX[ nEdge ][ 0 ] + ( ( nY - nA ) / ( nB - nA ) ) * ( anEdgeX[ nEdge ][ 1 ] - anEdgeX[ nEdge ][ 0 ] );

                nLow = (std::min)( nLow, nX );
                nHigh = (std::max)( nHigh, nX );
            }
            if ( nLow > nHigh )
                return FALSE;
            nFirst = (int)ceil( ( nLow * 4.0 ) - 0.5 );
            nLast = (int)floor( ( nHigh * 4.0 ) - 0.5 );
            return ( nFirst <= nLast ) ? TRUE : FALSE;
        };
        double nTotal = 0.0;

        for ( int nSubRow = nFirstRow; nSubRow <= nLastRow; nSubRow++ )
        {
            int nFirst, nLast;

            if ( Span( nSubRow, nFirst, nLast ) )
                nTotal += (double)( nLast - nFirst + 1 );
        }
        if ( ! ( nTotal > 0.0 ) )
            return;

        double anShare[ 3 ];

        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anShare[ nChannel ] = oTriangle.anLight[ nChannel ] / nTotal;
        nFirstRow = (std::max)( nFirstRow, nTop * 4 );
        nLastRow = (std::min)( nLastRow, ( nBottom * 4 ) - 1 );
        for ( int nSubRow = nFirstRow; nSubRow <= nLastRow; nSubRow++ )
        {
            int nFirst, nLast;

            if ( ! Span( nSubRow, nFirst, nLast ) )
                continue;
            nFirst = (std::max)( nFirst, 0 );
            nLast = (std::min)( nLast, ( nWidth * 4 ) - 1 );

            int nY = nSubRow >> 2;

            for ( int nX = nFirst >> 2; nX <= ( nLast >> 2 ) && nFirst <= nLast; nX++ )
            {
                int    nCount = (std::min)( nLast, ( nX * 4 ) + 3 ) - (std::max)( nFirst, nX * 4 ) + 1;
                size_t nPixel = ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3;

                if ( nCount <= 0 )
                    continue;
                for ( int nChannel = 0; nChannel < 3; nChannel++ )
                    anImage[ nPixel + (size_t)nChannel ] += anShare[ nChannel ] * nCount;
            }
        }
    }
}

    // Everything one flare pass needs: the lens and how it maps onto the
    // image, the wavelengths, and what each brings.
class CFlarePass
{
    public:
        const CLens            &m_oLens;
        const CLens::SFlare    &m_oFlare;
        int                     m_nWidth;
        int                     m_nHeight;
        BOOL                    m_bMirror;
        int                     m_nSurfaces;
        FLT                     m_nFront;           // the front element's radius, mm
        FLT                     m_nHalfWidth;       // the frame on the film, mm
        FLT                     m_nHalfHeight;
            // The film's plane (in the lens's frame): its center and the way
            // its x and y run, for a moved lens.
        FLT                     m_anFilm0[ 3 ];
        FLT                     m_anFilmX[ 3 ];
        FLT                     m_anFilmY[ 3 ];
        FLT                     m_anFilmNormal[ 3 ];
        int                     m_nWavelengths;
        std::vector<FLT>        m_anNanometers;
        std::vector<std::vector<FLT>> m_aanIor;     // by wavelength: the index in front of each surface, then behind the last
        std::vector<FLT>        m_anMatrix;         // by wavelength: a 3 x 3 matrix from a light's color to what it adds there
        std::vector<FLT>        m_anDirect;         // by wavelength: the light (mm^2) the lens brings to the film from straight ahead
        FLT                     m_nPixelSolid;      // the solid angle one pixel sees at the center
        std::vector<FLT>        m_anWall;           // by gap: the barrel's radius (0: none)
            // What each surface reflects at each wavelength, by n sin(theta)
            // from 0 to the larger index in REFLECT_STEPS steps (worked out
            // once: the thin films' sums are slow).
        std::vector<std::vector<float>> m_aanReflect;   // by wavelength * surfaces + surface
            /// What surface nIndex reflects at wavelength nWave of light in
            /// index nFrom meeting it at nCosIn.
        FLT                     ReflectAt( int nIndex, int nWave, FLT nFrom, FLT nCosIn ) const;
        std::vector<int>        m_anReflecting;
        CLensFlare::SReport     m_oReport;

        CFlarePass( const CLens &oLens, int nWidth, int nHeight, BOOL bMirror );
        BOOL                    Ready( void );

            // Whether a point on surface nIndex is inside its opening.
        BOOL                    Inside( int nIndex, const FLT anHit[ 3 ] ) const;
            // Takes a ray across surface nIndex at wavelength nWave, passing
            // or (bReflect) reflecting, weighing nWeight by what it lets
            // through or reflects. FALSE if it misses or is blocked.
        BOOL                    Cross( int nIndex, FLT anOrigin[ 3 ], FLT anDirection[ 3 ], BOOL bReflect, int nWave,
                                       FLT &nWeight ) const;
            // Where a ray going toward the film lands, in pixels. FALSE
            // if it misses the frame (or the film).
        BOOL                    Land( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT &nX, FLT &nY, BOOL bAnywhere = FALSE ) const;
            // The start of a ray of light from far away along anTravel that
            // meets the front vertex's plane at (nX, nY).
        void                    Enter( const FLT anTravel[ 3 ], FLT nX, FLT nY, FLT anOrigin[ 3 ] ) const;
            // A ray of a ghost (nLate reflecting first, then nEarly), or with
            // nLate -1 straight through: where it lands, and the share of
            // its light that gets there.
        BOOL                    TracePath( const FLT anTravel[ 3 ], FLT nX, FLT nY, int nEarly, int nLate, int nWave,
                                           FLT &nImageX, FLT &nImageY, FLT &nWeight, BOOL bAnywhere = FALSE ) const;
            // A source's ghosts and veil, added to the image (pixel values),
            // shadowed by anShadow (a grid over the front element).
        void                    Ghosts( const CLensFlare::SSource &oSource, int nSource, const std::vector<FLT> &anShadow,
                                        std::vector<double> &anImage );
        void                    Veil( const CLensFlare::SSource &oSource, int nSource, const std::vector<FLT> &anShadow,
                                      std::vector<double> &anImage );
            // The light a light of color oColor brings at wavelength nWave, as
            // red, green and blue.
        void                    Tint( const CColor &oColor, int nWave, FLT anRGB[ 3 ] ) const;
        void                    Spread( const std::vector<std::vector<double>> &aanLanes, int nFactor, int nLowWidth, int nLowHeight,
                                        int nPasses, std::vector<double> &anImage ) const;
            // The shadow grid's share at a point of the front element.
        FLT                     ShadowAt( const std::vector<FLT> &anShadow, FLT nX, FLT nY ) const;
};

    // The steps of each surface's table of reflectance.
static const int REFLECT_STEPS = 1024;

    // The shadow grid is SHADOW_GRID points a side over the front element.
static const int SHADOW_GRID = 32;

CFlarePass::CFlarePass( const CLens &oLens, int nWidth, int nHeight, BOOL bMirror )
    : m_oLens( oLens ), m_oFlare( oLens.m_oFlare ), m_nWidth( nWidth ), m_nHeight( nHeight ), m_bMirror( bMirror ),
      m_nSurfaces( (int)oLens.m_aoSurfaces.size() ), m_nFront( 0.0 ), m_nHalfWidth( 0.0 ), m_nHalfHeight( 0.0 ),
      m_nWavelengths( 0 ), m_nPixelSolid( 0.0 )
{
}

BOOL CFlarePass::Ready( void )
{
    if ( ! m_oLens.m_bPrepared || m_nSurfaces == 0 || m_nWidth <= 0 || m_nHeight <= 0 )
        return FALSE;
    m_nFront = m_oLens.m_aoSurfaces[ 0 ].nAperture;
    m_nHalfWidth = m_oLens.m_nSensorWidth / 2.0;
    m_nHalfHeight = m_nHalfWidth * m_oLens.m_nSqueeze / ( (FLT)m_nWidth / (FLT)m_nHeight );

        // The film's plane.
    FLT anX[ 3 ];
    FLT anY[ 3 ];

    m_oLens.FilmPoint( 0.0, 0.0, m_anFilm0 );
    m_oLens.FilmPoint( 1.0, 0.0, anX );
    m_oLens.FilmPoint( 0.0, 1.0, anY );
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        m_anFilmX[ nAxis ] = anX[ nAxis ] - m_anFilm0[ nAxis ];
        m_anFilmY[ nAxis ] = anY[ nAxis ] - m_anFilm0[ nAxis ];
    }
    m_anFilmNormal[ 0 ] = ( m_anFilmX[ 1 ] * m_anFilmY[ 2 ] ) - ( m_anFilmX[ 2 ] * m_anFilmY[ 1 ] );
    m_anFilmNormal[ 1 ] = ( m_anFilmX[ 2 ] * m_anFilmY[ 0 ] ) - ( m_anFilmX[ 0 ] * m_anFilmY[ 2 ] );
    m_anFilmNormal[ 2 ] = ( m_anFilmX[ 0 ] * m_anFilmY[ 1 ] ) - ( m_anFilmX[ 1 ] * m_anFilmY[ 0 ] );

        // The wavelengths, evenly across the visible, and the index of every
        // glass at each.
    m_nWavelengths = ( m_oFlare.nWavelengths > 0 ) ? m_oFlare.nWavelengths : 1;
    m_anNanometers.resize( (size_t)m_nWavelengths );
    m_aanIor.assign( (size_t)m_nWavelengths, std::vector<FLT>( (size_t)m_nSurfaces + 1, 1.0 ) );
    for ( int nWave = 0; nWave < m_nWavelengths; nWave++ )
    {
        FLT nNanometers = RaySpectrum::SHORTEST + ( ( ( nWave + 0.5 ) / m_nWavelengths ) * ( RaySpectrum::LONGEST - RaySpectrum::SHORTEST ) );
        int nChannel = CLens::WavelengthChannel( nNanometers );

        m_anNanometers[ (size_t)nWave ] = nNanometers;
        for ( int nIndex = 0; nIndex < m_nSurfaces; nIndex++ )
            m_aanIor[ (size_t)nWave ][ (size_t)nIndex + 1 ] = m_oLens.WorkOutIor( nIndex, nChannel );
    }

        // Each surface's reflectance, by n sin(theta).
    m_aanReflect.assign( (size_t)m_nWavelengths * (size_t)m_nSurfaces, std::vector<float>() );
    if ( m_oLens.m_nCoating != CLens::COATING_NONE )
    {
        RayParallel::For( m_nWavelengths * m_nSurfaces, [ & ]( int nJob )
        {
            int                     nWave = nJob / m_nSurfaces;
            int                     nIndex = nJob % m_nSurfaces;
            FLT                     nBefore = m_aanIor[ (size_t)nWave ][ (size_t)nIndex ];
            FLT                     nAfter = m_aanIor[ (size_t)nWave ][ (size_t)nIndex + 1 ];
            FLT                     nMost = (std::max)( nBefore, nAfter );
            std::vector<float>     &anTable = m_aanReflect[ (size_t)nJob ];

            if ( ABS( nBefore - nAfter ) < 1e-9 )
                return;
            anTable.resize( REFLECT_STEPS + 1 );
            for ( int nStep = 0; nStep <= REFLECT_STEPS; nStep++ )
            {
                    // From the denser side, n sin(theta) runs up to its index.
                FLT nInvariant = nMost * nStep / REFLECT_STEPS;
                FLT nSin = nInvariant / nMost;
                FLT nCos = SQRT( (std::max)( (FLT)0.0, (FLT)( 1.0 - ( nSin * nSin ) ) ) );

                anTable[ (size_t)nStep ] = (float)CLensFlare::Reflectance( m_oLens.m_nCoating, nMost, ( nMost == nBefore ) ? nAfter : nBefore,
                                                                           nCos, m_anNanometers[ (size_t)nWave ] );
            }
        } );
    }

        // What each wavelength of a light of a color adds to the image: the
        // color's spectrum (D65 times its bands) seen at that wavelength,
        // the whole set scaled so that a lens that let every wavelength
        // through alike gives the color back exactly.
    m_anMatrix.assign( (size_t)m_nWavelengths * 9, 0.0 );

    FLT anSum[ 9 ] = { 0.0 };

    for ( int nWave = 0; nWave < m_nWavelengths; nWave++ )
    {
        FLT anBasis[ 3 ];
        FLT anWeights[ 3 ];
        FLT nD65 = RaySpectrum::D65( m_anNanometers[ (size_t)nWave ] );

        RaySpectrum::Basis( m_anNanometers[ (size_t)nWave ], anBasis );
        RaySpectrum::BalancedWeights( m_anNanometers[ (size_t)nWave ], anWeights );
        for ( int nRow = 0; nRow < 3; nRow++ )
            for ( int nColumn = 0; nColumn < 3; nColumn++ )
            {
                FLT nValue = nD65 * anWeights[ nRow ] * anBasis[ nColumn ];

                m_anMatrix[ ( (size_t)nWave * 9 ) + (size_t)( nRow * 3 + nColumn ) ] = nValue;
                anSum[ nRow * 3 + nColumn ] += nValue;
            }
    }

        // The sum's inverse, to scale each.
    FLT nDeterminant = ( anSum[ 0 ] * ( ( anSum[ 4 ] * anSum[ 8 ] ) - ( anSum[ 5 ] * anSum[ 7 ] ) ) ) -
                       ( anSum[ 1 ] * ( ( anSum[ 3 ] * anSum[ 8 ] ) - ( anSum[ 5 ] * anSum[ 6 ] ) ) ) +
                       ( anSum[ 2 ] * ( ( anSum[ 3 ] * anSum[ 7 ] ) - ( anSum[ 4 ] * anSum[ 6 ] ) ) );

    if ( ABS( nDeterminant ) < 1e-30 )
        return FALSE;

    FLT anInverse[ 9 ] =
    {
        ( ( anSum[ 4 ] * anSum[ 8 ] ) - ( anSum[ 5 ] * anSum[ 7 ] ) ) / nDeterminant,
        ( ( anSum[ 2 ] * anSum[ 7 ] ) - ( anSum[ 1 ] * anSum[ 8 ] ) ) / nDeterminant,
        ( ( anSum[ 1 ] * anSum[ 5 ] ) - ( anSum[ 2 ] * anSum[ 4 ] ) ) / nDeterminant,
        ( ( anSum[ 5 ] * anSum[ 6 ] ) - ( anSum[ 3 ] * anSum[ 8 ] ) ) / nDeterminant,
        ( ( anSum[ 0 ] * anSum[ 8 ] ) - ( anSum[ 2 ] * anSum[ 6 ] ) ) / nDeterminant,
        ( ( anSum[ 2 ] * anSum[ 3 ] ) - ( anSum[ 0 ] * anSum[ 5 ] ) ) / nDeterminant,
        ( ( anSum[ 3 ] * anSum[ 7 ] ) - ( anSum[ 4 ] * anSum[ 6 ] ) ) / nDeterminant,
        ( ( anSum[ 1 ] * anSum[ 6 ] ) - ( anSum[ 0 ] * anSum[ 7 ] ) ) / nDeterminant,
        ( ( anSum[ 0 ] * anSum[ 4 ] ) - ( anSum[ 1 ] * anSum[ 3 ] ) ) / nDeterminant
    };

    for ( int nWave = 0; nWave < m_nWavelengths; nWave++ )
    {
        FLT    *pnM = &m_anMatrix[ (size_t)nWave * 9 ];
        FLT     anScaled[ 9 ];

            // inverse( sum ) times this one: they then sum to the identity.
        for ( int nRow = 0; nRow < 3; nRow++ )
            for ( int nColumn = 0; nColumn < 3; nColumn++ )
                anScaled[ nRow * 3 + nColumn ] = ( anInverse[ nRow * 3 ] * pnM[ nColumn ] ) + ( anInverse[ nRow * 3 + 1 ] * pnM[ 3 + nColumn ] ) +
                                                 ( anInverse[ nRow * 3 + 2 ] * pnM[ 6 + nColumn ] );
        for ( int nItem = 0; nItem < 9; nItem++ )
            pnM[ nItem ] = anScaled[ nItem ];
    }

        // The barrel: in each gap between surfaces, a cylinder as wide as
        // the wider of the two.
    m_anWall.assign( (size_t)m_nSurfaces + 1, 0.0 );
    for ( int nGap = 1; nGap < m_nSurfaces; nGap++ )
        m_anWall[ (size_t)nGap ] = (std::max)( m_oLens.m_aoSurfaces[ (size_t)nGap - 1 ].nAperture, m_oLens.m_aoSurfaces[ (size_t)nGap ].nAperture );

        // The surfaces that reflect.
    m_anReflecting.clear();
    if ( m_oLens.m_nCoating != CLens::COATING_NONE )
    {
        for ( int nIndex = 0; nIndex < m_nSurfaces; nIndex++ )
        {
            if ( ABS( m_aanIor[ (size_t)( m_nWavelengths / 2 ) ][ (size_t)nIndex ] -
                      m_aanIor[ (size_t)( m_nWavelengths / 2 ) ][ (size_t)nIndex + 1 ] ) > 1e-9 )
                m_anReflecting.push_back( nIndex );
        }
    }

        // The light the lens brings to the film from straight ahead, at each
        // wavelength (the front element's area that gets through, weighed by
        // what every surface lets through), and the solid angle of a pixel:
        // the flare is scaled against them, so a light seen straight through
        // the lens would add its own light to the image.
    const int nGrid = 96;
    FLT       nCell = ( 2.0 * m_nFront / nGrid ) * ( 2.0 * m_nFront / nGrid );
    FLT       anAhead[ 3 ] = { 0.0, 0.0, 1.0 };

    m_anDirect.assign( (size_t)m_nWavelengths, 0.0 );
    for ( int nWave = 0; nWave < m_nWavelengths; nWave++ )
    {
        FLT nTotal = 0.0;

        for ( int nRow = 0; nRow < nGrid; nRow++ )
        {
            for ( int nColumn = 0; nColumn < nGrid; nColumn++ )
            {
                FLT nX = -m_nFront + ( ( nColumn + 0.5 ) * 2.0 * m_nFront / nGrid );
                FLT nY = -m_nFront + ( ( nRow + 0.5 ) * 2.0 * m_nFront / nGrid );
                FLT nImageX, nImageY, nWeight;

                if ( ( nX * nX ) + ( nY * nY ) > m_nFront * m_nFront )
                    continue;
                if ( TracePath( anAhead, nX, nY, -1, -1, nWave, nImageX, nImageY, nWeight, TRUE ) )
                    nTotal += nWeight * nCell;
            }
        }
        m_anDirect[ (size_t)nWave ] = nTotal;
        if ( ! ( nTotal > 0.0 ) )
            return FALSE;
    }

        // A pixel's solid angle, from how far a small turn moves the spot.
    FLT nTurn = 0.002;
    FLT nCenterX, nCenterY, nAcrossX, nAcrossY, nDownX, nDownY;
    FLT anAcross[ 3 ] = { SIN( nTurn ), 0.0, COS( nTurn ) };
    FLT anDown[ 3 ] = { 0.0, SIN( nTurn ), COS( nTurn ) };

    if ( ! CLensFlare::DirectSpot( m_oLens, anAhead, m_nWidth, m_nHeight, m_bMirror, nCenterX, nCenterY ) ||
         ! CLensFlare::DirectSpot( m_oLens, anAcross, m_nWidth, m_nHeight, m_bMirror, nAcrossX, nAcrossY ) ||
         ! CLensFlare::DirectSpot( m_oLens, anDown, m_nWidth, m_nHeight, m_bMirror, nDownX, nDownY ) )
        return FALSE;

    FLT nPixelsX = SQRT( ( ( nAcrossX - nCenterX ) * ( nAcrossX - nCenterX ) ) + ( ( nAcrossY - nCenterY ) * ( nAcrossY - nCenterY ) ) );
    FLT nPixelsY = SQRT( ( ( nDownX - nCenterX ) * ( nDownX - nCenterX ) ) + ( ( nDownY - nCenterY ) * ( nDownY - nCenterY ) ) );

    if ( ! ( nPixelsX > 0.0 ) || ! ( nPixelsY > 0.0 ) )
        return FALSE;
    m_nPixelSolid = ( TAN( nTurn ) / nPixelsX ) * ( TAN( nTurn ) / nPixelsY );
    return TRUE;
}

BOOL CFlarePass::Inside( int nIndex, const FLT anHit[ 3 ] ) const
{
    const CLens::SSurface &oSurface = m_oLens.m_aoSurfaces[ (size_t)nIndex ];

    if ( oSurface.bStop && m_oLens.m_bBladed )
        return m_oLens.InsideStop( anHit[ 0 ], anHit[ 1 ], m_oLens.m_nStopRadius );

    FLT nLimit = oSurface.bStop ? m_oLens.m_nStopRadius : oSurface.nAperture;

    return ( ( ( anHit[ 0 ] * anHit[ 0 ] ) + ( anHit[ 1 ] * anHit[ 1 ] ) ) <= ( nLimit * nLimit ) ) ? TRUE : FALSE;
}

FLT CFlarePass::ReflectAt( int nIndex, int nWave, FLT nFrom, FLT nCosIn ) const
{
    if ( m_aanReflect.empty() )
        return 0.0;

    const std::vector<float> &anTable = m_aanReflect[ ( (size_t)nWave * (size_t)m_nSurfaces ) + (size_t)nIndex ];

    if ( anTable.empty() )
        return 0.0;

    FLT nMost = (std::max)( m_aanIor[ (size_t)nWave ][ (size_t)nIndex ], m_aanIor[ (size_t)nWave ][ (size_t)nIndex + 1 ] );
    FLT nSin = SQRT( (std::max)( (FLT)0.0, (FLT)( 1.0 - ( nCosIn * nCosIn ) ) ) );
    FLT nAt = ( nFrom * nSin / nMost ) * REFLECT_STEPS;
    int nStep = (int)nAt;

    if ( nStep >= REFLECT_STEPS )
        return anTable[ REFLECT_STEPS ];

    FLT nAcross = nAt - nStep;

    return ( anTable[ (size_t)nStep ] * ( 1.0 - nAcross ) ) + ( anTable[ (size_t)nStep + 1 ] * nAcross );
}

BOOL CFlarePass::Cross( int nIndex, FLT anOrigin[ 3 ], FLT anDirection[ 3 ], BOOL bReflect, int nWave, FLT &nWeight ) const
{
    FLT anHit[ 3 ];
    FLT anNormal[ 3 ];

    if ( ! m_oLens.Meet( nIndex, anOrigin, anDirection, anHit, anNormal ) || ! Inside( nIndex, anHit ) )
        return FALSE;

    FLT nCosIn = -( ( anNormal[ 0 ] * anDirection[ 0 ] ) + ( anNormal[ 1 ] * anDirection[ 1 ] ) + ( anNormal[ 2 ] * anDirection[ 2 ] ) );

    if ( nCosIn < 0.0 )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anNormal[ nAxis ] = -anNormal[ nAxis ];
        nCosIn = -nCosIn;
    }

    const std::vector<FLT> &anIor = m_aanIor[ (size_t)nWave ];
    BOOL bForward = ( anDirection[ 2 ] > 0.0 ) ? TRUE : FALSE;
    FLT  nFrom = bForward ? anIor[ (size_t)nIndex ] : anIor[ (size_t)nIndex + 1 ];
    FLT  nTo = bForward ? anIor[ (size_t)nIndex + 1 ] : anIor[ (size_t)nIndex ];
    FLT  nReflect = ReflectAt( nIndex, nWave, nFrom, nCosIn );

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
        anOrigin[ nAxis ] = anHit[ nAxis ];
    if ( bReflect )
    {
        if ( ! ( nReflect > 0.0 ) )
            return FALSE;
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anDirection[ nAxis ] += 2.0 * nCosIn * anNormal[ nAxis ];
        Unit( anDirection );
        nWeight *= nReflect;
        return TRUE;
    }

    FLT nEta = nFrom / nTo;
    FLT nSin2Out = nEta * nEta * ( 1.0 - ( nCosIn * nCosIn ) );

    if ( nSin2Out > 1.0 )
        return FALSE;

    FLT nCosOut = SQRT( 1.0 - nSin2Out );

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
        anDirection[ nAxis ] = ( nEta * anDirection[ nAxis ] ) + ( ( ( nEta * nCosIn ) - nCosOut ) * anNormal[ nAxis ] );
    Unit( anDirection );
    nWeight *= 1.0 - nReflect;
    return TRUE;
}

BOOL CFlarePass::Land( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT &nX, FLT &nY, BOOL bAnywhere ) const
{
    FLT nRate = ( anDirection[ 0 ] * m_anFilmNormal[ 0 ] ) + ( anDirection[ 1 ] * m_anFilmNormal[ 1 ] ) + ( anDirection[ 2 ] * m_anFilmNormal[ 2 ] );

    if ( nRate == 0.0 )
        return FALSE;

    FLT nT = ( ( ( m_anFilm0[ 0 ] - anOrigin[ 0 ] ) * m_anFilmNormal[ 0 ] ) + ( ( m_anFilm0[ 1 ] - anOrigin[ 1 ] ) * m_anFilmNormal[ 1 ] ) +
               ( ( m_anFilm0[ 2 ] - anOrigin[ 2 ] ) * m_anFilmNormal[ 2 ] ) ) / nRate;

    if ( nT <= 0.0 )
        return FALSE;

        // The point's place along the film's x and y.
    FLT anQ[ 3 ];

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
        anQ[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] ) - m_anFilm0[ nAxis ];

    FLT nXX = 0.0, nXY = 0.0, nYY = 0.0, nQX = 0.0, nQY = 0.0;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        nXX += m_anFilmX[ nAxis ] * m_anFilmX[ nAxis ];
        nXY += m_anFilmX[ nAxis ] * m_anFilmY[ nAxis ];
        nYY += m_anFilmY[ nAxis ] * m_anFilmY[ nAxis ];
        nQX += anQ[ nAxis ] * m_anFilmX[ nAxis ];
        nQY += anQ[ nAxis ] * m_anFilmY[ nAxis ];
    }

    FLT nDet = ( nXX * nYY ) - ( nXY * nXY );

    if ( nDet == 0.0 )
        return FALSE;

    FLT nFilmX = ( ( nQX * nYY ) - ( nQY * nXY ) ) / nDet;
    FLT nFilmY = ( ( nQY * nXX ) - ( nQX * nXY ) ) / nDet;
        // Upside down and mirrored on the film (as CLens::RayFor has it).
    FLT nScreenX = -nFilmX / m_nHalfWidth;
    FLT nScreenY = -nFilmY / m_nHalfHeight;

    if ( m_bMirror )
        nScreenX = -nScreenX;
    nX = ( nScreenX + 1.0 ) * 0.5 * m_nWidth;
    nY = ( 1.0 - nScreenY ) * 0.5 * m_nHeight;
    if ( bAnywhere )
        return TRUE;
    return ( nX >= 0.0 && nX < m_nWidth && nY >= 0.0 && nY < m_nHeight ) ? TRUE : FALSE;
}

void CFlarePass::Enter( const FLT anTravel[ 3 ], FLT nX, FLT nY, FLT anOrigin[ 3 ] ) const
{
    FLT nVertex = m_oLens.m_anVertexZ[ 0 ];
    FLT nBack = ( m_nFront + 1.0 ) / anTravel[ 2 ];

    anOrigin[ 0 ] = nX - ( nBack * anTravel[ 0 ] );
    anOrigin[ 1 ] = nY - ( nBack * anTravel[ 1 ] );
    anOrigin[ 2 ] = nVertex - ( nBack * anTravel[ 2 ] );
}

BOOL CFlarePass::TracePath( const FLT anTravel[ 3 ], FLT nX, FLT nY, int nEarly, int nLate, int nWave, FLT &nImageX,
                            FLT &nImageY, FLT &nWeight, BOOL bAnywhere ) const
{
    FLT anOrigin[ 3 ];
    FLT anDirection[ 3 ] = { anTravel[ 0 ], anTravel[ 1 ], anTravel[ 2 ] };

    nWeight = 1.0;
    Enter( anTravel, nX, nY, anOrigin );
    if ( nLate < 0 )
    {
        for ( int nIndex = 0; nIndex < m_nSurfaces; nIndex++ )
            if ( ! Cross( nIndex, anOrigin, anDirection, FALSE, nWave, nWeight ) )
                return FALSE;
    }
    else
    {
        for ( int nIndex = 0; nIndex < nLate; nIndex++ )
            if ( ! Cross( nIndex, anOrigin, anDirection, FALSE, nWave, nWeight ) )
                return FALSE;
        if ( ! Cross( nLate, anOrigin, anDirection, TRUE, nWave, nWeight ) )
            return FALSE;
        for ( int nIndex = nLate - 1; nIndex > nEarly; nIndex-- )
            if ( ! Cross( nIndex, anOrigin, anDirection, FALSE, nWave, nWeight ) )
                return FALSE;
        if ( ! Cross( nEarly, anOrigin, anDirection, TRUE, nWave, nWeight ) )
            return FALSE;
        for ( int nIndex = nEarly + 1; nIndex < m_nSurfaces; nIndex++ )
            if ( ! Cross( nIndex, anOrigin, anDirection, FALSE, nWave, nWeight ) )
                return FALSE;
    }
    if ( ! ( anDirection[ 2 ] > 0.0 ) )
        return FALSE;
    return Land( anOrigin, anDirection, nImageX, nImageY, bAnywhere );
}

void CFlarePass::Tint( const CColor &oColor, int nWave, FLT anRGB[ 3 ] ) const
{
    const FLT *pnM = &m_anMatrix[ (size_t)nWave * 9 ];
    CColor     oCopy( oColor );
    FLT        anColor[ 3 ] = { oCopy.GetR(), oCopy.GetG(), oCopy.GetB() };

    for ( int nRow = 0; nRow < 3; nRow++ )
        anRGB[ nRow ] = ( pnM[ nRow * 3 ] * anColor[ 0 ] ) + ( pnM[ nRow * 3 + 1 ] * anColor[ 1 ] ) + ( pnM[ nRow * 3 + 2 ] * anColor[ 2 ] );
}

FLT CFlarePass::ShadowAt( const std::vector<FLT> &anShadow, FLT nX, FLT nY ) const
{
    if ( anShadow.empty() )
        return 1.0;

    int nColumn = (int)floor( (double)( ( nX + m_nFront ) / ( 2.0 * m_nFront ) * SHADOW_GRID ) );
    int nRow = (int)floor( (double)( ( nY + m_nFront ) / ( 2.0 * m_nFront ) * SHADOW_GRID ) );

    nColumn = (std::max)( 0, (std::min)( SHADOW_GRID - 1, nColumn ) );
    nRow = (std::max)( 0, (std::min)( SHADOW_GRID - 1, nRow ) );
    return anShadow[ (size_t)( nRow * SHADOW_GRID + nColumn ) ];
}

void CFlarePass::Ghosts( const CLensFlare::SSource &oSource, int nSource, const std::vector<FLT> &anShadow,
                         std::vector<double> &anImage )
{
    (void)nSource;
    int nPairs = (int)( m_anReflecting.size() * ( m_anReflecting.size() - 1 ) / 2 );
    int nGridMost = ( m_oFlare.nGrid > 0 ) ? m_oFlare.nGrid : 512;
    int nGrid = 16;
    int nCoarse = 24;

    if ( m_anReflecting.size() < 2 )
        return;
    for ( int nPair = 0; nPair < nPairs; nPair++ )
    {
            // The pair: the later surface reflects first.
        int nEarlyAt = 0;
        int nWhich = nPair;
        int nCount = (int)m_anReflecting.size();

        while ( nWhich >= nCount - 1 - nEarlyAt )
        {
            nWhich -= nCount - 1 - nEarlyAt;
            nEarlyAt++;
        }

        int nEarly = m_anReflecting[ (size_t)nEarlyAt ];
        int nLate = m_anReflecting[ (size_t)( nEarlyAt + 1 + nWhich ) ];

            // Where on the front element this ghost's light gets through and
            // lands in the frame: a coarse grid first, at a few wavelengths,
            // and of it only the cells whose light comes near the frame, so
            // the fine grid goes where the ghost can be seen (a ghost of a
            // light outside the frame may cross it as a thin arc).
        FLT                  nMinX = 1e30, nMaxX = -1e30, nMinY = 1e30, nMaxY = -1e30;
        FLT                  nLeft = 1e30, nRight = -1e30, nUp = 1e30, nDown = -1e30;     // where it lands, pixels
        FLT                  nStep = 2.0 * m_nFront / nCoarse;
        int                  nCoarseCorners = nCoarse + 1;
        std::vector<FLT>     anCoarse( (size_t)nCoarseCorners * (size_t)nCoarseCorners * 3 );

        for ( int nWave = 0; nWave < m_nWavelengths; nWave += ( m_nWavelengths > 3 ? m_nWavelengths / 3 : 1 ) )
        {
            for ( int nRow = 0; nRow <= nCoarse; nRow++ )
            {
                for ( int nColumn = 0; nColumn <= nCoarse; nColumn++ )
                {
                    FLT    *pnAt = &anCoarse[ ( (size_t)nRow * (size_t)nCoarseCorners + (size_t)nColumn ) * 3 ];
                    FLT     nImageX, nImageY, nWeight;

                    pnAt[ 2 ] = TracePath( oSource.anTravel, -m_nFront + ( nColumn * nStep ), -m_nFront + ( nRow * nStep ), nEarly, nLate,
                                           nWave, nImageX, nImageY, nWeight, TRUE ) ? 1.0 : 0.0;
                    pnAt[ 0 ] = nImageX;
                    pnAt[ 1 ] = nImageY;
                }
            }
            for ( int nRow = 0; nRow < nCoarse; nRow++ )
            {
                for ( int nColumn = 0; nColumn < nCoarse; nColumn++ )
                {
                    FLT nLow = 1e30, nHigh = -1e30, nFar = 1e30, nNear = -1e30;
                    int nValid = 0;

                    for ( int nCorner = 0; nCorner < 4; nCorner++ )
                    {
                        const FLT *pnAt = &anCoarse[ ( (size_t)( nRow + nCorner / 2 ) * (size_t)nCoarseCorners + (size_t)( nColumn + nCorner % 2 ) ) * 3 ];

                        if ( pnAt[ 2 ] > 0.0 )
                        {
                            nValid++;
                            nFar = (std::min)( nFar, pnAt[ 0 ] );
                            nNear = (std::max)( nNear, pnAt[ 0 ] );
                            nLow = (std::min)( nLow, pnAt[ 1 ] );
                            nHigh = (std::max)( nHigh, pnAt[ 1 ] );
                        }
                    }
                    if ( nValid == 0 )
                        continue;

                        // A cell at the beam's edge (not every corner gets
                        // through) may reach as far again as it spans.
                    FLT nSpread = 2.0 + ( ( nValid < 4 ) ? (std::max)( nNear - nFar, nHigh - nLow ) : 0.0 );

                    if ( nNear + nSpread < 0.0 || nFar - nSpread > (FLT)m_nWidth || nHigh + nSpread < 0.0 || nLow - nSpread > (FLT)m_nHeight )
                        continue;
                    nMinX = (std::min)( nMinX, -m_nFront + ( nColumn * nStep ) );
                    nMaxX = (std::max)( nMaxX, -m_nFront + ( ( nColumn + 1 ) * nStep ) );
                    nMinY = (std::min)( nMinY, -m_nFront + ( nRow * nStep ) );
                    nMaxY = (std::max)( nMaxY, -m_nFront + ( ( nRow + 1 ) * nStep ) );
                    nLeft = (std::min)( nLeft, nFar - nSpread );
                    nRight = (std::max)( nRight, nNear + nSpread );
                    nUp = (std::min)( nUp, nLow - nSpread );
                    nDown = (std::max)( nDown, nHigh + nSpread );
                }
            }
        }
        if ( nMinX > nMaxX )
            continue;

            // The grid: about a cell to every two pixels of the part of the
            // frame the ghost may cover, over the part of the front element
            // that lights it (a coarse cell's margin round it).
        FLT nSeenX = (std::min)( (FLT)m_nWidth, nRight ) - (std::max)( (FLT)0.0, nLeft );
        FLT nSeenY = (std::min)( (FLT)m_nHeight, nDown ) - (std::max)( (FLT)0.0, nUp );

        if ( ! ( nSeenX > 0.0 ) || ! ( nSeenY > 0.0 ) )
            continue;
        nGrid = (int)( SQRT( nSeenX * nSeenY ) / 2.0 );
        nGrid = (std::max)( 16, (std::min)( nGridMost, nGrid ) );
        nMinX = (std::max)( (FLT)-m_nFront, nMinX - nStep );
        nMaxX = (std::min)( (FLT)m_nFront, nMaxX + nStep );
        nMinY = (std::max)( (FLT)-m_nFront, nMinY - nStep );
        nMaxY = (std::min)( (FLT)m_nFront, nMaxY + nStep );
        m_oReport.nGhosts++;

            // The grid over it, at every wavelength.
        int                  nCorners = nGrid + 1;
        FLT                  nCellX = ( nMaxX - nMinX ) / nGrid;
        FLT                  nCellY = ( nMaxY - nMinY ) / nGrid;
        std::vector<float>   anPoints( (size_t)m_nWavelengths * (size_t)nCorners * (size_t)nCorners * 3, 0.0f );

        RayParallel::For( m_nWavelengths * nCorners, [ & ]( int nJob )
        {
            int nWave = nJob / nCorners;
            int nRow = nJob % nCorners;

            for ( int nColumn = 0; nColumn < nCorners; nColumn++ )
            {
                FLT     nX = nMinX + ( nColumn * nCellX );
                FLT     nY = nMinY + ( nRow * nCellY );
                FLT     nImageX = 0.0, nImageY = 0.0, nWeight = 0.0;
                size_t  nAt = ( ( ( (size_t)nWave * nCorners ) + (size_t)nRow ) * nCorners + (size_t)nColumn ) * 3;

                if ( ( nX * nX ) + ( nY * nY ) <= m_nFront * m_nFront &&
                     TracePath( oSource.anTravel, nX, nY, nEarly, nLate, nWave, nImageX, nImageY, nWeight, TRUE ) )
                {
                    anPoints[ nAt ] = (float)nImageX;
                    anPoints[ nAt + 1 ] = (float)nImageY;
                    anPoints[ nAt + 2 ] = (float)( nWeight * ShadowAt( anShadow, nX, nY ) );
                }
                else
                    anPoints[ nAt + 2 ] = -1.0f;
            }
        } );
        m_oReport.nRays += (long long)m_nWavelengths * nCorners * nCorners;

            // How far apart neighboring wavelengths land: a ghost that the
            // glass spreads into a spectrum is drawn at steps between them
            // too (its corners moved part way toward the next wavelength's),
            // so its colors blend as a spectrum's do instead of standing
            // apart as a dozen copies.
        int nSteps = 1;

        if ( m_nWavelengths > 1 )
        {
            float nApart = 0.0f;

            for ( int nWave = 0; nWave + 1 < m_nWavelengths; nWave++ )
            {
                for ( size_t nCorner = 0; nCorner < (size_t)nCorners * (size_t)nCorners; nCorner++ )
                {
                    const float *pnHere = &anPoints[ ( (size_t)nWave * nCorners * nCorners + nCorner ) * 3 ];
                    const float *pnNext = &anPoints[ ( (size_t)( nWave + 1 ) * nCorners * nCorners + nCorner ) * 3 ];

                    if ( pnHere[ 2 ] < 0.0f || pnNext[ 2 ] < 0.0f )
                        continue;
                    if ( pnHere[ 0 ] < -2.0f || pnHere[ 0 ] > (float)m_nWidth + 2.0f || pnHere[ 1 ] < -2.0f || pnHere[ 1 ] > (float)m_nHeight + 2.0f )
                        continue;
                    nApart = (std::max)( nApart, (std::max)( ABS( pnNext[ 0 ] - pnHere[ 0 ] ), ABS( pnNext[ 1 ] - pnHere[ 1 ] ) ) );
                }
            }
            nSteps = (std::max)( 1, (std::min)( 8, (int)ceil( (double)nApart / 1.5 ) ) );
        }

            // Each cell as two triangles: the light into the cell's half
            // (pi times what it brings, times its area across the light),
            // in pixel values.
        std::vector<std::vector<STriangle>> aaoTriangles( (size_t)m_nWavelengths );
        FLT                                 nAcross = nCellX * nCellY * ABS( oSource.anTravel[ 2 ] ) * PI;

        RayParallel::For( m_nWavelengths, [ & ]( int nWave )
        {
            std::vector<STriangle> &aoTriangles = aaoTriangles[ (size_t)nWave ];
            FLT                     anRGB[ 3 ];
            FLT                     nScale = nAcross / ( m_anDirect[ (size_t)nWave ] * m_nPixelSolid * nSteps );

            Tint( oSource.oLight, nWave, anRGB );
            for ( int nStep = 0; nStep < nSteps; nStep++ )
            {
                    // This step's share of the way to the wavelength beside
                    // it (none for the middle step, or with only one).
                FLT nAlong = ( ( nStep + 0.5 ) / nSteps ) - 0.5;
                int nBeside = ( nAlong < 0.0 ) ? nWave - 1 : nWave + 1;
                FLT nShift = ABS( nAlong );

                if ( nBeside < 0 || nBeside >= m_nWavelengths || nShift < 1e-9 )
                {
                    nBeside = nWave;
                    nShift = 0.0;
                }
                for ( int nRow = 0; nRow < nGrid; nRow++ )
                {
                    for ( int nColumn = 0; nColumn < nGrid; nColumn++ )
                    {
                        const float *apCorner[ 4 ];
                        const float *apBeside[ 4 ];

                        for ( int nCorner = 0; nCorner < 4; nCorner++ )
                        {
                            size_t nAt = ( (size_t)( nRow + nCorner / 2 ) * nCorners + (size_t)( nColumn + nCorner % 2 ) ) * 3;

                            apCorner[ nCorner ] = &anPoints[ (size_t)nWave * nCorners * nCorners * 3 + nAt ];
                            apBeside[ nCorner ] = &anPoints[ (size_t)nBeside * nCorners * nCorners * 3 + nAt ];
                        }
                        if ( apCorner[ 0 ][ 2 ] < 0.0f || apCorner[ 1 ][ 2 ] < 0.0f || apCorner[ 2 ][ 2 ] < 0.0f || apCorner[ 3 ][ 2 ] < 0.0f )
                            continue;

                            // Toward the wavelength beside only where it gets
                            // through too.
                        float nToward = (float)nShift;

                        if ( apBeside[ 0 ][ 2 ] < 0.0f || apBeside[ 1 ][ 2 ] < 0.0f || apBeside[ 2 ][ 2 ] < 0.0f || apBeside[ 3 ][ 2 ] < 0.0f )
                            nToward = 0.0f;

                        static const int anHalves[ 2 ][ 3 ] = { { 0, 1, 3 }, { 0, 3, 2 } };

                        for ( int nHalf = 0; nHalf < 2; nHalf++ )
                        {
                            STriangle oTriangle;
                            FLT       nShare = 0.0;

                            for ( int nCorner = 0; nCorner < 3; nCorner++ )
                            {
                                const float *pCorner = apCorner[ anHalves[ nHalf ][ nCorner ] ];
                                const float *pBeside = apBeside[ anHalves[ nHalf ][ nCorner ] ];

                                oTriangle.anX[ nCorner ] = pCorner[ 0 ] + ( nToward * ( pBeside[ 0 ] - pCorner[ 0 ] ) );
                                oTriangle.anY[ nCorner ] = pCorner[ 1 ] + ( nToward * ( pBeside[ 1 ] - pCorner[ 1 ] ) );
                                nShare += pCorner[ 2 ];
                            }
                            nShare *= 0.5 * nScale / 3.0;
                            if ( ! ( nShare > 0.0 ) )
                                continue;

                            float nLow = (std::min)( oTriangle.anY[ 0 ], (std::min)( oTriangle.anY[ 1 ], oTriangle.anY[ 2 ] ) );
                            float nHigh = (std::max)( oTriangle.anY[ 0 ], (std::max)( oTriangle.anY[ 1 ], oTriangle.anY[ 2 ] ) );
                            float nLeft = (std::min)( oTriangle.anX[ 0 ], (std::min)( oTriangle.anX[ 1 ], oTriangle.anX[ 2 ] ) );
                            float nRight = (std::max)( oTriangle.anX[ 0 ], (std::max)( oTriangle.anX[ 1 ], oTriangle.anX[ 2 ] ) );

                            if ( nHigh < -1.0f || nLow > (float)m_nHeight + 1.0f || nRight < -1.0f || nLeft > (float)m_nWidth + 1.0f )
                                continue;
                            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                                oTriangle.anLight[ nChannel ] = (float)( nShare * anRGB[ nChannel ] );
                            aoTriangles.push_back( oTriangle );
                        }
                    }
                }
            }
        } );

            // Laid on the image a band of rows at a time, so threads never
            // share a pixel and the sum is the same however many there are.
        const int nBands = 64;

        RayParallel::For( nBands, [ & ]( int nBand )
        {
            int   nTop = (int)( ( (long long)nBand * m_nHeight ) / nBands );
            int   nBottom = (int)( ( (long long)( nBand + 1 ) * m_nHeight ) / nBands );
            float nAbove = (float)nTop - 1.0f;
            float nBelow = (float)nBottom + 1.0f;

            for ( const std::vector<STriangle> &aoTriangles : aaoTriangles )
            {
                for ( const STriangle &oTriangle : aoTriangles )
                {
                    if ( ( oTriangle.anY[ 0 ] < nAbove && oTriangle.anY[ 1 ] < nAbove && oTriangle.anY[ 2 ] < nAbove ) ||
                         ( oTriangle.anY[ 0 ] >= nBelow && oTriangle.anY[ 1 ] >= nBelow && oTriangle.anY[ 2 ] >= nBelow ) )
                        continue;
                    Rasterize( oTriangle, m_nWidth, nTop, nBottom, anImage );
                }
            }
        } );
    }
}

void CFlarePass::Veil( const CLensFlare::SSource &oSource, int nSource, const std::vector<FLT> &anShadow,
                       std::vector<double> &anImage )
{
    long long nPhotons = m_oFlare.nStray;

    if ( nPhotons <= 0 )
        return;

        // Gathered on coarser grids: what scattered off the black is smooth,
        // on a grid 64 cells across; what only reflected (off glass and the
        // paint's gloss) can be sharp, an arc where the barrel mirrors the
        // light, on one 320 across.
    int nFactor = (std::max)( 1, m_nWidth / 64 );
    int nLowWidth = ( m_nWidth + nFactor - 1 ) / nFactor;
    int nLowHeight = ( m_nHeight + nFactor - 1 ) / nFactor;
    int nSharpFactor = (std::max)( 1, m_nWidth / 320 );
    int nSharpWidth = ( m_nWidth + nSharpFactor - 1 ) / nSharpFactor;
    int nSharpHeight = ( m_nHeight + nSharpFactor - 1 ) / nSharpFactor;
    const int nLanes = 32;
    std::vector<std::vector<double>> aanLanes( (size_t)nLanes );
    std::vector<std::vector<double>> aanSharpLanes( (size_t)nLanes );
    FLT       nFlux = PI * ( PI * m_nFront * m_nFront ) * ABS( oSource.anTravel[ 2 ] ) / (FLT)nPhotons;
    FLT       nCut = 1e-4;
    std::vector<long long> anRays( (size_t)nLanes, 0 );

    RayParallel::For( nLanes, [ & ]( int nLane )
    {
        std::vector<double> &anLow = aanLanes[ (size_t)nLane ];
        std::vector<double> &anSharp = aanSharpLanes[ (size_t)nLane ];

        anLow.assign( (size_t)nLowWidth * (size_t)nLowHeight * 3, 0.0 );
        anSharp.assign( (size_t)nSharpWidth * (size_t)nSharpHeight * 3, 0.0 );

            // A branch of a photon's path: where it is, which way it goes,
            // the gap it is in (0 in front of the lens, the surface count
            // behind it), and what has happened to it.
        struct SBranch
        {
            FLT anOrigin[ 3 ];
            FLT anDirection[ 3 ];
            int nGap;
            FLT nWeight;
            int nReflections;
            int nScatters;          // off the barrel, rings and blades
            int nDiffuse;           // of those, diffuse
        };
        std::vector<SBranch> aoStack;

        for ( long long nPhoton = nLane; nPhoton < nPhotons; nPhoton += nLanes )
        {
                // Each wavelength in turn follows the same path's chances
                // (photons in runs of one a wavelength share their random
                // numbers), so what the glass spreads comes out a spectrum,
                // not speckles of color.
            SRandom oRandom( ( (uint64_t)(uint32_t)m_oLens.m_nSeed << 40 ) ^ ( (uint64_t)nSource << 32 ) ^ (uint64_t)( nPhoton / m_nWavelengths ) );
            int     nWave = (int)( nPhoton % m_nWavelengths );
            FLT     nRadius = m_nFront * SQRT( oRandom.Next() );
            FLT     nAngle = 2.0 * PI * oRandom.Next();
            FLT     nX = nRadius * COS( nAngle );
            FLT     nY = nRadius * SIN( nAngle );
            FLT     nShadow = ShadowAt( anShadow, nX, nY );
            FLT     anRGB[ 3 ];

            if ( ! ( nShadow > 0.0 ) )
                continue;
            Tint( oSource.oLight, nWave, anRGB );

            FLT     nScale = nFlux * m_nWavelengths * nShadow / ( m_anDirect[ (size_t)nWave ] * m_nPixelSolid );
            SBranch oStart;

            Enter( oSource.anTravel, nX, nY, oStart.anOrigin );
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                oStart.anDirection[ nAxis ] = oSource.anTravel[ nAxis ];
            oStart.nGap = 0;
            oStart.nWeight = 1.0;
            oStart.nReflections = 0;
            oStart.nScatters = 0;
            oStart.nDiffuse = 0;
            aoStack.clear();
            aoStack.push_back( oStart );

            auto Push = [ & ]( SBranch &oBranch )
            {
                    // Faint branches go on by roulette, so the veil stays the
                    // same on average without following every one.
                if ( oBranch.nReflections + oBranch.nScatters > 10 )
                    return;
                if ( oBranch.nWeight < nCut )
                {
                    if ( oRandom.Next() * nCut >= oBranch.nWeight )
                        return;
                    oBranch.nWeight = nCut;
                }
                aoStack.push_back( oBranch );
            };

                // A diffuse bounce off the black: the first one a photon makes
                // goes on as several (split evenly over the hemisphere, each
                // with its share), as most of the veil comes that way.
            auto Scatter = [ & ]( const SBranch &oFrom, const FLT anFacing[ 3 ], const FLT anAt[ 3 ] )
            {
                int nSplit = ( oFrom.nDiffuse == 0 ) ? 16 : 1;
                int nSide = ( nSplit == 16 ) ? 4 : 1;

                for ( int nPart = 0; nPart < nSplit; nPart++ )
                {
                    SBranch oScattered = oFrom;
                    FLT     nU = ( ( nPart % nSide ) + oRandom.Next() ) / nSide;
                    FLT     nV = ( ( nPart / nSide ) + oRandom.Next() ) / nSide;

                    for ( int nAxis = 0; nAxis < 3; nAxis++ )
                        oScattered.anOrigin[ nAxis ] = anAt[ nAxis ] + ( 1e-7 * anFacing[ nAxis ] );
                    Lambert( anFacing, nU, nV, oScattered.anDirection );
                    oScattered.nWeight *= m_oFlare.nBarrel / nSplit;
                    oScattered.nScatters = oFrom.nScatters + 1;
                    oScattered.nDiffuse = oFrom.nDiffuse + 1;
                    Push( oScattered );
                }
            };

            while ( ! aoStack.empty() )
            {
                SBranch oBranch = aoStack.back();

                aoStack.pop_back();
                anRays[ (size_t)nLane ]++;

                BOOL bForward = ( oBranch.anDirection[ 2 ] > 0.0 ) ? TRUE : FALSE;

                if ( oBranch.anDirection[ 2 ] == 0.0 )
                    continue;
                if ( bForward && oBranch.nGap == m_nSurfaces )
                {
                        // At the film: the veil is what came other than
                        // straight or as a two-bounce ghost.
                    if ( oBranch.nScatters == 0 && ( oBranch.nReflections == 0 || oBranch.nReflections == 2 ) )
                        continue;

                    FLT nImageX, nImageY;

                    if ( ! Land( oBranch.anOrigin, oBranch.anDirection, nImageX, nImageY ) )
                        continue;

                    BOOL    bSharp = ( oBranch.nDiffuse == 0 ) ? TRUE : FALSE;
                    int     nCell = bSharp ? nSharpFactor : nFactor;
                    int     nAcross = bSharp ? nSharpWidth : nLowWidth;
                    int     nDown = bSharp ? nSharpHeight : nLowHeight;
                    int     nColumn = (std::min)( nAcross - 1, (int)( nImageX / nCell ) );
                    int     nRow = (std::min)( nDown - 1, (int)( nImageY / nCell ) );
                    size_t  nPixel = ( ( (size_t)nRow * (size_t)nAcross ) + (size_t)nColumn ) * 3;
                    double *pnInto = bSharp ? &anSharp[ nPixel ] : &anLow[ nPixel ];

                    for ( int nChannel = 0; nChannel < 3; nChannel++ )
                        pnInto[ nChannel ] += oBranch.nWeight * nScale * anRGB[ nChannel ] / ( (FLT)nCell * nCell );
                    continue;
                }
                if ( ! bForward && oBranch.nGap == 0 )
                    continue;           // back out into the scene

                int nSurface = bForward ? oBranch.nGap : oBranch.nGap - 1;
                FLT anHit[ 3 ];
                FLT anNormal[ 3 ];

                if ( ! m_oLens.Meet( nSurface, oBranch.anOrigin, oBranch.anDirection, anHit, anNormal ) )
                    continue;

                FLT nToSurface = ( ( anHit[ 0 ] - oBranch.anOrigin[ 0 ] ) * oBranch.anDirection[ 0 ] ) +
                                 ( ( anHit[ 1 ] - oBranch.anOrigin[ 1 ] ) * oBranch.anDirection[ 1 ] ) +
                                 ( ( anHit[ 2 ] - oBranch.anOrigin[ 2 ] ) * oBranch.anDirection[ 2 ] );
                FLT nWall = m_anWall[ (size_t)oBranch.nGap ];

                if ( nWall > 0.0 )
                {
                        // Does it meet the barrel first?
                    FLT nA = ( oBranch.anDirection[ 0 ] * oBranch.anDirection[ 0 ] ) + ( oBranch.anDirection[ 1 ] * oBranch.anDirection[ 1 ] );
                    FLT nB = ( oBranch.anOrigin[ 0 ] * oBranch.anDirection[ 0 ] ) + ( oBranch.anOrigin[ 1 ] * oBranch.anDirection[ 1 ] );
                    FLT nC = ( oBranch.anOrigin[ 0 ] * oBranch.anOrigin[ 0 ] ) + ( oBranch.anOrigin[ 1 ] * oBranch.anOrigin[ 1 ] ) - ( nWall * nWall );
                    FLT nD = ( nB * nB ) - ( nA * nC );

                    if ( nA > 0.0 && nD >= 0.0 )
                    {
                        FLT nT = ( -nB + SQRT( nD ) ) / nA;

                        if ( nT > 1e-9 && nT < nToSurface )
                        {
                            FLT anAt[ 3 ];

                            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                                anAt[ nAxis ] = oBranch.anOrigin[ nAxis ] + ( nT * oBranch.anDirection[ nAxis ] );

                            FLT nR = SQRT( ( anAt[ 0 ] * anAt[ 0 ] ) + ( anAt[ 1 ] * anAt[ 1 ] ) );

                            if ( ! ( nR > 0.0 ) )
                                continue;

                            FLT anOut[ 3 ] = { anAt[ 0 ] / nR, anAt[ 1 ] / nR, 0.0 };
                            FLT anIn[ 3 ] = { -anOut[ 0 ], -anOut[ 1 ], 0.0 };
                            FLT nCos = ( oBranch.anDirection[ 0 ] * anOut[ 0 ] ) + ( oBranch.anDirection[ 1 ] * anOut[ 1 ] );
                                // The paint's gloss: its own Fresnel reflection,
                                // from the air in the gap (or the glass, at an
                                // element's inked edge).
                            FLT nMedium = m_aanIor[ (size_t)nWave ][ (size_t)oBranch.nGap ];
                            FLT nGloss = m_oFlare.nSheen * CLensFlare::Reflectance( CLens::COATING_UNCOATED, nMedium, 1.5, nCos,
                                                                                     m_anNanometers[ (size_t)nWave ] );
                            SBranch oShine = oBranch;

                            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                            {
                                oShine.anOrigin[ nAxis ] = anAt[ nAxis ] + ( 1e-7 * anIn[ nAxis ] );
                                oShine.anDirection[ nAxis ] = oBranch.anDirection[ nAxis ] - ( 2.0 * nCos * anOut[ nAxis ] );
                            }
                            oShine.nWeight *= nGloss;
                            oShine.nScatters++;
                            if ( nGloss > 0.0 )
                                Push( oShine );
                            if ( m_oFlare.nBarrel > 0.0 )
                                Scatter( oBranch, anIn, anAt );
                            continue;
                        }
                    }
                }

                if ( ! Inside( nSurface, anHit ) )
                {
                        // The ring round the element, or the iris's blades:
                        // black, scattering back the way it came.
                    if ( ! ( m_oFlare.nBarrel > 0.0 ) )
                        continue;

                    FLT     anFacing[ 3 ] = { 0.0, 0.0, bForward ? (FLT)-1.0 : (FLT)1.0 };

                    Scatter( oBranch, anFacing, anHit );
                    continue;
                }

                    // The glass: some passes, some reflects.
                FLT     nCosIn = -( ( anNormal[ 0 ] * oBranch.anDirection[ 0 ] ) + ( anNormal[ 1 ] * oBranch.anDirection[ 1 ] ) +
                                    ( anNormal[ 2 ] * oBranch.anDirection[ 2 ] ) );

                if ( nCosIn < 0.0 )
                {
                    for ( int nAxis = 0; nAxis < 3; nAxis++ )
                        anNormal[ nAxis ] = -anNormal[ nAxis ];
                    nCosIn = -nCosIn;
                }

                const std::vector<FLT> &anIor = m_aanIor[ (size_t)nWave ];
                FLT     nFrom = bForward ? anIor[ (size_t)nSurface ] : anIor[ (size_t)nSurface + 1 ];
                FLT     nTo = bForward ? anIor[ (size_t)nSurface + 1 ] : anIor[ (size_t)nSurface ];
                FLT     nReflect = ReflectAt( nSurface, nWave, nFrom, nCosIn );
                FLT     nEta = nFrom / nTo;
                FLT     nSin2Out = nEta * nEta * ( 1.0 - ( nCosIn * nCosIn ) );

                if ( nSin2Out > 1.0 )
                    nReflect = 1.0;     // totally reflected
                if ( nReflect > 0.0 )
                {
                    SBranch oMirror = oBranch;

                    for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    {
                        oMirror.anOrigin[ nAxis ] = anHit[ nAxis ];
                        oMirror.anDirection[ nAxis ] = oBranch.anDirection[ nAxis ] + ( 2.0 * nCosIn * anNormal[ nAxis ] );
                    }
                    Unit( oMirror.anDirection );
                    oMirror.nWeight *= nReflect;
                    oMirror.nReflections++;
                    Push( oMirror );
                }
                if ( nReflect < 1.0 )
                {
                    SBranch oPass = oBranch;
                    FLT     nCosOut = SQRT( 1.0 - nSin2Out );

                    for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    {
                        oPass.anOrigin[ nAxis ] = anHit[ nAxis ];
                        oPass.anDirection[ nAxis ] = ( nEta * oBranch.anDirection[ nAxis ] ) + ( ( ( nEta * nCosIn ) - nCosOut ) * anNormal[ nAxis ] );
                    }
                    Unit( oPass.anDirection );
                    oPass.nWeight *= 1.0 - nReflect;
                    oPass.nGap += bForward ? 1 : -1;
                    Push( oPass );
                }
            }
        }
    } );

        // The lanes in order, then each grid smoothed and spread over the
        // image.
    for ( int nLane = 0; nLane < nLanes; nLane++ )
        m_oReport.nRays += anRays[ (size_t)nLane ];
    Spread( aanLanes, nFactor, nLowWidth, nLowHeight, 2, anImage );
    Spread( aanSharpLanes, nSharpFactor, nSharpWidth, nSharpHeight, 2, anImage );
}

void CFlarePass::Spread( const std::vector<std::vector<double>> &aanLanes, int nFactor, int nLowWidth, int nLowHeight, int nPasses,
                         std::vector<double> &anImage ) const
{
    std::vector<double> anLow( (size_t)nLowWidth * (size_t)nLowHeight * 3, 0.0 );

    for ( const std::vector<double> &anLane : aanLanes )
        for ( size_t nItem = 0; nItem < anLow.size(); nItem++ )
            anLow[ nItem ] += anLane[ nItem ];

        // Smoothed a little (1 2 1 each way, nPasses times, edges kept).
    for ( int nPass = 0; nPass < 2 * nPasses; nPass++ )
    {
        std::vector<double> anSmooth( anLow.size(), 0.0 );

        for ( int nRow = 0; nRow < nLowHeight; nRow++ )
        {
            for ( int nColumn = 0; nColumn < nLowWidth; nColumn++ )
            {
                for ( int nChannel = 0; nChannel < 3; nChannel++ )
                {
                    double nSum = 0.0, nWeights = 0.0;

                    for ( int nStep = -1; nStep <= 1; nStep++ )
                    {
                        int nX = ( nPass % 2 == 0 ) ? nColumn + nStep : nColumn;
                        int nY = ( nPass % 2 == 0 ) ? nRow : nRow + nStep;

                        if ( nX < 0 || nX >= nLowWidth || nY < 0 || nY >= nLowHeight )
                            continue;

                        double nWeight = ( nStep == 0 ) ? 2.0 : 1.0;

                        nSum += nWeight * anLow[ ( ( (size_t)nY * (size_t)nLowWidth + (size_t)nX ) * 3 ) + (size_t)nChannel ];
                        nWeights += nWeight;
                    }
                    anSmooth[ ( ( (size_t)nRow * (size_t)nLowWidth + (size_t)nColumn ) * 3 ) + (size_t)nChannel ] = nSum / nWeights;
                }
            }
        }
        anLow.swap( anSmooth );
    }
    for ( int nY = 0; nY < m_nHeight; nY++ )
    {
        FLT nV = ( ( nY + 0.5 ) / nFactor ) - 0.5;
        int nRow = (int)floor( (double)nV );
        FLT nDown = nV - nRow;

        for ( int nX = 0; nX < m_nWidth; nX++ )
        {
            FLT nU = ( ( nX + 0.5 ) / nFactor ) - 0.5;
            int nColumn = (int)floor( (double)nU );
            FLT nAcross = nU - nColumn;

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                FLT nValue = 0.0;

                for ( int nCorner = 0; nCorner < 4; nCorner++ )
                {
                    int nCX = (std::max)( 0, (std::min)( nLowWidth - 1, nColumn + ( nCorner % 2 ) ) );
                    int nCY = (std::max)( 0, (std::min)( nLowHeight - 1, nRow + ( nCorner / 2 ) ) );
                    FLT nShare = ( ( nCorner % 2 ) ? nAcross : 1.0 - nAcross ) * ( ( nCorner / 2 ) ? nDown : 1.0 - nDown );

                    nValue += nShare * anLow[ ( ( (size_t)nCY * (size_t)nLowWidth + (size_t)nCX ) * 3 ) + (size_t)nChannel ];
                }
                anImage[ ( ( (size_t)nY * (size_t)m_nWidth + (size_t)nX ) * 3 ) + (size_t)nChannel ] += nValue;
            }
        }
    }
}

FLT CLensFlare::Reflectance( int nCoating, FLT nFrom, FLT nTo, FLT nCosIn, FLT nNanometers )
{
    if ( nCoating == CLens::COATING_NONE )
        return 0.0;

    FLT  nSinIn = SQRT( (std::max)( (FLT)0.0, (FLT)( 1.0 - ( nCosIn * nCosIn ) ) ) );
    BOOL bAir = ( nFrom == 1.0 || nTo == 1.0 ) ? TRUE : FALSE;

    if ( ! bAir || nCoating == CLens::COATING_UNCOATED )
        return (FLT)StackReflectance( nFrom, nTo, NULL, 0, nFrom * nSinIn, nNanometers );

        // The coating is on the glass, its first layer toward the air: the
        // reflectance of a clear stack is the same from either side, so it
        // is worked out from the air's.
    FLT nGlass = ( nFrom == 1.0 ) ? nTo : nFrom;

    if ( nCoating == CLens::COATING_SINGLE )
        return (FLT)StackReflectance( 1.0, nGlass, s_aoSingle, 1, nFrom * nSinIn, nNanometers );

    SLayer aoMulti[ 3 ];

    MultiLayers( nGlass, aoMulti );
    return (FLT)StackReflectance( 1.0, nGlass, aoMulti, 3, nFrom * nSinIn, nNanometers );
}

BOOL CLensFlare::DirectSpot( const CLens &oLens, const FLT anTravel[ 3 ], int nWidth, int nHeight, BOOL bMirror, FLT &nX, FLT &nY )
{
    CFlarePass oPass( oLens, nWidth, nHeight, bMirror );

    if ( ! oLens.m_bPrepared || oPass.m_nSurfaces == 0 )
        return FALSE;
    oPass.m_nFront = oLens.m_aoSurfaces[ 0 ].nAperture;
    oPass.m_nHalfWidth = oLens.m_nSensorWidth / 2.0;
    oPass.m_nHalfHeight = oPass.m_nHalfWidth * oLens.m_nSqueeze / ( (FLT)nWidth / (FLT)nHeight );
    oLens.FilmPoint( 0.0, 0.0, oPass.m_anFilm0 );

    FLT anX[ 3 ];
    FLT anY[ 3 ];

    oLens.FilmPoint( 1.0, 0.0, anX );
    oLens.FilmPoint( 0.0, 1.0, anY );
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        oPass.m_anFilmX[ nAxis ] = anX[ nAxis ] - oPass.m_anFilm0[ nAxis ];
        oPass.m_anFilmY[ nAxis ] = anY[ nAxis ] - oPass.m_anFilm0[ nAxis ];
    }
    oPass.m_anFilmNormal[ 0 ] = ( oPass.m_anFilmX[ 1 ] * oPass.m_anFilmY[ 2 ] ) - ( oPass.m_anFilmX[ 2 ] * oPass.m_anFilmY[ 1 ] );
    oPass.m_anFilmNormal[ 1 ] = ( oPass.m_anFilmX[ 2 ] * oPass.m_anFilmY[ 0 ] ) - ( oPass.m_anFilmX[ 0 ] * oPass.m_anFilmY[ 2 ] );
    oPass.m_anFilmNormal[ 2 ] = ( oPass.m_anFilmX[ 0 ] * oPass.m_anFilmY[ 1 ] ) - ( oPass.m_anFilmX[ 1 ] * oPass.m_anFilmY[ 0 ] );
        // At the d line only.
    oPass.m_nWavelengths = 1;
    oPass.m_anNanometers.assign( 1, 587.56 );
    oPass.m_aanIor.assign( 1, std::vector<FLT>( (size_t)oPass.m_nSurfaces + 1, 1.0 ) );
    for ( int nIndex = 0; nIndex < oPass.m_nSurfaces; nIndex++ )
        oPass.m_aanIor[ 0 ][ (size_t)nIndex + 1 ] = oLens.WorkOutIor( nIndex, CLens::CHANNEL_ALL );

    FLT nTravel[ 3 ] = { anTravel[ 0 ], anTravel[ 1 ], anTravel[ 2 ] };

    Unit( nTravel );
    if ( ! ( nTravel[ 2 ] > 0.0 ) )
        return FALSE;

        // The middle of every ray of a grid that lands.
    const int nGrid = 64;
    FLT       nSumX = 0.0, nSumY = 0.0, nSum = 0.0;

    for ( int nRow = 0; nRow < nGrid; nRow++ )
    {
        for ( int nColumn = 0; nColumn < nGrid; nColumn++ )
        {
            FLT nPX = -oPass.m_nFront + ( ( nColumn + 0.5 ) * 2.0 * oPass.m_nFront / nGrid );
            FLT nPY = -oPass.m_nFront + ( ( nRow + 0.5 ) * 2.0 * oPass.m_nFront / nGrid );
            FLT nImageX, nImageY, nWeight;

            if ( ( nPX * nPX ) + ( nPY * nPY ) > oPass.m_nFront * oPass.m_nFront )
                continue;
            if ( oPass.TracePath( nTravel, nPX, nPY, -1, -1, 0, nImageX, nImageY, nWeight, TRUE ) )
            {
                nSumX += nImageX;
                nSumY += nImageY;
                nSum += 1.0;
            }
        }
    }
    if ( ! ( nSum > 0.0 ) )
        return FALSE;
    nX = nSumX / nSum;
    nY = nSumY / nSum;
    return TRUE;
}

BOOL CLensFlare::AddSources( const CLens &oLens, const std::vector<SSource> &aoSources, int nWidth, int nHeight, BOOL bMirror,
                             std::vector<FLT> &anColors, SReport *pReport )
{
    std::vector<std::vector<FLT>> aanShadows( aoSources.size() );
    CFlarePass oPass( oLens, nWidth, nHeight, bMirror );
    auto       tStart = std::chrono::steady_clock::now();

    if ( ! oLens.m_oFlare.bOn || ! oPass.Ready() || anColors.size() < (size_t)nWidth * (size_t)nHeight * 3 )
        return FALSE;

    std::vector<double> anImage( (size_t)nWidth * (size_t)nHeight * 3, 0.0 );

    for ( size_t nSource = 0; nSource < aoSources.size(); nSource++ )
    {
        const SSource &oSource = aoSources[ nSource ];

        if ( ! ( oSource.anTravel[ 2 ] > 0.0 ) )
            continue;
        oPass.m_oReport.nSources++;
        if ( oLens.m_oFlare.bGhosts )
            oPass.Ghosts( oSource, (int)nSource, aanShadows[ nSource ], anImage );
        oPass.Veil( oSource, (int)nSource, aanShadows[ nSource ], anImage );
    }
    for ( size_t nItem = 0; nItem < anImage.size(); nItem++ )
        anColors[ nItem ] += (FLT)anImage[ nItem ];
    oPass.m_oReport.dSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - tStart ).count();
    if ( pReport )
        *pReport = oPass.m_oReport;
    return TRUE;
}

BOOL CLensFlare::Add( CScene &oScene, int nWidth, int nHeight, std::vector<FLT> &anColors, SReport *pReport )
{
    CCamera    &oCamera = oScene.GetCamera();
    CLens      *pLens = oCamera.GetLens();

    if ( pLens == NULL || ! pLens->m_oFlare.bOn || oCamera.IsPanorama() || ! pLens->m_bPrepared )
        return FALSE;

    auto        tStart = std::chrono::steady_clock::now();
    CFlarePass  oPass( *pLens, nWidth, nHeight, oCamera.IsMirrored() );

    if ( ! oPass.Ready() || anColors.size() < (size_t)nWidth * (size_t)nHeight * 3 )
        return FALSE;
    oScene.PrepareForShadows();

    CVector     oPosition( oCamera.GetPosition() );
    CVector     oRight( oCamera.GetRight() );
    CVector     oTop( oCamera.GetTop() );
    CVector     oForward( oCamera.GetForward() );
    FLT         nScale = 1.0 / pLens->m_nMillimetersPerUnit;
    const CLens &oLens = *pLens;

        // From the scene to the lens's frame, and back for a point of the
        // front element.
    auto ToLens = [ & ]( CVector oWay, FLT anOut[ 3 ] )
    {
        FLT anCamera[ 3 ] = { oWay.Dot( oRight ), oWay.Dot( oTop ), -oWay.Dot( oForward ) };

        if ( ! oLens.m_bMoved )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anOut[ nAxis ] = anCamera[ nAxis ];
            return;
        }
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
            anOut[ nColumn ] = ( oLens.m_anFrontTurn[ nColumn ] * anCamera[ 0 ] ) + ( oLens.m_anFrontTurn[ 3 + nColumn ] * anCamera[ 1 ] ) +
                               ( oLens.m_anFrontTurn[ 6 + nColumn ] * anCamera[ 2 ] );
    };
    auto ToScene = [ & ]( const FLT anLens[ 3 ] ) -> CVector
    {
        FLT anCamera[ 3 ] = { anLens[ 0 ], anLens[ 1 ], anLens[ 2 ] };

        if ( oLens.m_bMoved )
        {
            FLT anAt[ 3 ] = { anLens[ 0 ], anLens[ 1 ], anLens[ 2 ] - oLens.m_nPivotZ };

            for ( int nRow = 0; nRow < 3; nRow++ )
                anCamera[ nRow ] = ( oLens.m_anFrontTurn[ nRow * 3 ] * anAt[ 0 ] ) + ( oLens.m_anFrontTurn[ nRow * 3 + 1 ] * anAt[ 1 ] ) +
                                   ( oLens.m_anFrontTurn[ nRow * 3 + 2 ] * anAt[ 2 ] );
            anCamera[ 0 ] += oLens.m_oMovements.nShift;
            anCamera[ 1 ] += oLens.m_oMovements.nRise;
            anCamera[ 2 ] += oLens.m_nPivotZ;
        }

        CVector oAt( oPosition );

        CVector oAlongRight( oRight * ( anCamera[ 0 ] * nScale ) );
        CVector oAlongTop( oTop * ( anCamera[ 1 ] * nScale ) );
        CVector oAlongBack( oForward * ( -anCamera[ 2 ] * nScale ) );

        oAt = oAt + oAlongRight;
        oAt = oAt + oAlongTop;
        oAt = oAt + oAlongBack;
        return oAt;
    };

        // The sources: every light (each sample of an area light or the
        // sun's disc), and every glowing object's points.
    std::vector<SSource> aoSources;
    int                  nSamples = ( oLens.m_oFlare.nSamples > 0 ) ? oLens.m_oFlare.nSamples : 1;
    int                  nSide = (int)ceil( sqrt( (double)nSamples ) );
    CColor               oBlack( 0, 0, 0 );

    for ( int nLight = 0; nLight < oScene.GetLightCount(); nLight++ )
    {
        CLight *pLight = oScene.GetLight( nLight );
        int     nCount = ( pLight->GetSampleCount() > 0 ) ? nSamples : 1;

        for ( int nSample = 0; nSample < nCount; nSample++ )
        {
            CVector oFrom( oPosition );
            CVector oToLight;

            if ( pLight->GetSampleCount() > 0 )
            {
                CVector oPoint;
                FLT     nU = ( ( nSample % nSide ) + 0.5 ) / nSide;
                FLT     nV = ( ( nSample / nSide ) + 0.5 ) / nSide;

                if ( ! pLight->SampleAt( oFrom, nU, nV, oPoint ) )
                    continue;
                oToLight = oPoint - oPosition;
            }
            else
                oToLight = pLight->ToLight( oFrom );
            if ( ! ( oToLight.Magnitude() > 0.0 ) )
                continue;

            CColor  oLight( pLight->ShadeAt( oPosition, oToLight ) );

            if ( oLight == oBlack )
                continue;
            if ( oScene.HasAtmosphere() )
                oLight = oLight * oScene.LightThrough( oPosition, oToLight );

            SSource oSource;
            CVector oTravel( oToLight * -1.0 );

            oSource.oLight = oLight * ( 1.0 / (FLT)nCount );
            oSource.oToward = oToLight;
            oSource.nGlowing = -1;
            oTravel.Normalize();
            ToLens( oTravel, oSource.anTravel );
            aoSources.push_back( oSource );
        }
    }

        // Every object that glows (with any of its materials).
    std::vector<int> anGlowing;

    for ( int nObject = 0; nObject < oScene.GetObjectCount(); nObject++ )
    {
        CMaterialList &oMaterials = oScene.GetObjectAt( nObject )->GetMaterials();

        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
        {
            if ( oMaterials[ nMaterial ] && oMaterials[ nMaterial ]->Glows() )
            {
                anGlowing.push_back( nObject );
                break;
            }
        }
    }
    for ( size_t nGlowing = 0; nGlowing < anGlowing.size(); nGlowing++ )
    {
        CObjects   *pGlowing = oScene.GetObjectAt( anGlowing[ nGlowing ] );

        if ( pGlowing == NULL )
            continue;
        for ( int nSample = 0; nSample < nSamples; nSample++ )
        {
            CVector oFrom( oPosition );
            CVector oAim;
            FLT     nWeight;
            FLT     nReach;
            FLT     nU = ( ( nSample % nSide ) + 0.5 ) / nSide;
            FLT     nV = ( ( nSample / nSide ) + 0.5 ) / nSide;

            if ( ! pGlowing->AimAt( oFrom, nU, nV, oAim, nWeight, nReach ) )
                continue;

            CVector oReach( oAim * nReach );
            CRay    oLook;
            CVector oHit;

            oLook.CreateRay( oReach, oFrom, 1.0, -1, -1 );
            oScene.CountRay( CRayCounts::SHADOW_HAZE );
                // A point of it seen from the lens's middle (one that misses
                // it, or is hidden there, adds nothing).
            if ( oScene.ClosestHit( oLook, oHit, NULL ) != pGlowing )
                continue;
            nWeight = pGlowing->AimWeight( oLook, oFrom, oAim, oHit, nWeight );
            if ( ! ( nWeight > 0.0 ) )
                continue;

            CColor  oGlow( oScene.GlowAt( oLook, pGlowing, oHit ) );

            if ( oGlow == oBlack )
                continue;

            SSource oSource;
            CVector oToLight( oHit - oPosition );
            CVector oTravel( oToLight * -1.0 );

            oSource.oLight = oGlow * ( nWeight / PI / (FLT)nSamples );
            if ( oScene.HasAtmosphere() )
                oSource.oLight = oSource.oLight * oScene.LightThrough( oPosition, oToLight );
            oSource.oToward = oToLight;
            oSource.nGlowing = anGlowing[ nGlowing ];
            oTravel.Normalize();
            ToLens( oTravel, oSource.anTravel );
            aoSources.push_back( oSource );
        }
    }

        // Each source shadowed at points over the front element.
    std::vector<std::vector<FLT>> aanShadows( aoSources.size() );
    FLT                           nFront = oPass.m_nFront;

    for ( size_t nSource = 0; nSource < aoSources.size(); nSource++ )
    {
        const SSource      &oSource = aoSources[ nSource ];
        std::vector<FLT>   &anShadow = aanShadows[ nSource ];

        if ( ! ( oSource.anTravel[ 2 ] > 0.0 ) )
            continue;
        anShadow.assign( (size_t)( SHADOW_GRID * SHADOW_GRID ), 0.0 );

        CObjects *pGlowing = oScene.GetObjectAt( oSource.nGlowing );

        RayParallel::For( SHADOW_GRID, [ & ]( int nRow )
        {
            for ( int nColumn = 0; nColumn < SHADOW_GRID; nColumn++ )
            {
                FLT anAt[ 3 ] = { -nFront + ( ( nColumn + 0.5 ) * 2.0 * nFront / SHADOW_GRID ),
                                  -nFront + ( ( nRow + 0.5 ) * 2.0 * nFront / SHADOW_GRID ), oLens.m_anVertexZ[ 0 ] };
                CVector oAt( ToScene( anAt ) );
                CVector oOffset( oAt - oPosition );
                CVector oToward( oSource.oToward );
                CVector oToLight( oToward - oOffset );

                    // Toward a glowing object, a little past the point, so
                    // the ray meets its surface rather than stopping at it.
                if ( oSource.nGlowing >= 0 )
                    oToLight = oToLight * 1.01;
                CRay    oShadow;
                CVector oHit;

                oShadow.CreateRay( oToLight, oAt, 1.0, -1, -1 );
                oScene.CountRay( CRayCounts::SHADOW_HAZE );
                if ( pGlowing )
                {
                    if ( oScene.ClosestHit( oShadow, oHit, NULL ) == pGlowing )
                        anShadow[ (size_t)( nRow * SHADOW_GRID + nColumn ) ] = 1.0;
                }
                else if ( ! oScene.Intersect( oShadow, NULL ) )
                    anShadow[ (size_t)( nRow * SHADOW_GRID + nColumn ) ] = 1.0;
            }
        } );
    }

    std::vector<double> anImage( (size_t)nWidth * (size_t)nHeight * 3, 0.0 );

    for ( size_t nSource = 0; nSource < aoSources.size(); nSource++ )
    {
        const SSource &oSource = aoSources[ nSource ];

        if ( ! ( oSource.anTravel[ 2 ] > 0.0 ) )
            continue;

        BOOL bLit = FALSE;

        for ( FLT nShare : aanShadows[ nSource ] )
            if ( nShare > 0.0 )
                bLit = TRUE;
        if ( ! bLit )
            continue;
        oPass.m_oReport.nSources++;
        if ( oLens.m_oFlare.bGhosts )
            oPass.Ghosts( oSource, (int)nSource, aanShadows[ nSource ], anImage );
        oPass.Veil( oSource, (int)nSource, aanShadows[ nSource ], anImage );
    }

        // Seen through the camera's color filters, as its rays are, and in
        // the image's units before the lens's exposure makes up for the
        // light its aperture stops (the writer scales every pixel by it).
    const CFilters &oFilters = oCamera.GetFilters();
    FLT             nShare = ( oCamera.GetExposure() > 0.0 ) ? 1.0 / oCamera.GetExposure() : 1.0;

    for ( size_t nPixel = 0; nPixel + 2 < anImage.size(); nPixel += 3 )
    {
        CColor oColor( (FLT)anImage[ nPixel ], (FLT)anImage[ nPixel + 1 ], (FLT)anImage[ nPixel + 2 ] );

        if ( oFilters.ChangesColor() )
            oColor = oFilters.Filter( oColor );
        anColors[ nPixel ] += oColor.GetR() * nShare;
        anColors[ nPixel + 1 ] += oColor.GetG() * nShare;
        anColors[ nPixel + 2 ] += oColor.GetB() * nShare;
    }
    oPass.m_oReport.dSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - tStart ).count();
    if ( pReport )
        *pReport = oPass.m_oReport;
    return TRUE;
}
