/*************************************************************************
*   CTileTracer                                                          *
*                                                                        *
*   Traces one tile of an image. See TileTracer.h.                       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "TileTracer.h"
#include "Scene.h"
#include "PixelSampler.h"
#include "Rays.h"
#include "Color.h"
#include "Lens.h"
#include "Sampling.h"
#include "Spectrum.h"
#include "Motion.h"
#include "Passes.h"
#include "Polarizer.h"

#include <math.h>

#include <cstddef>

namespace
{
        // The fixed point the passes are summed in: albedo and normals (no
        // more than 1 across) to 2^-40, depth to 2^-24.
    const double    PASS_SCALE = 1099511627776.0;
    const double    DEPTH_SCALE = 16777216.0;
}

CTileTracer::CTileTracer( void ) :
    m_pColors( NULL ),
    m_pSamplerOf( NULL )
{
    m_oTile.nLeft = m_oTile.nTop = m_oTile.nWidth = m_oTile.nHeight = 0;
}

CTileTracer::~CTileTracer( void )
{
}

void CTileTracer::Forget( void )
{
    m_pSampler.reset();
    m_pSamplerOf = NULL;
}

long long CTileTracer::Trace( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts )
{
    if ( oTile.nStep <= 1 && ! oTile.nSkip )
        return TraceRectangle( oScene, oTile, anColors, pCounts );

        // A progressive pass's tile: each row's run of its pixels is traced
        // as a tile of its own (a pixel alone, but for the odd rows of the
        // last pass), and a pixel comes out the same in any tile.
    size_t              nPixels = (size_t)oTile.Pixels();
    std::vector<double> anColor, anPasses, anRun;
    CRayCounts          oAll, oRun;
    long long           nRays = 0;
    BOOL                bPasses = oScene.GetSettings().GetPasses();
    int                 nStep = ( oTile.nStep > 0 ) ? oTile.nStep : 1;

    anColor.reserve( nPixels * 3 );
    if ( bPasses )
        anPasses.reserve( nPixels * RayPasses::VALUES );
    for ( int nY = STile::FirstMultiple( oTile.nTop, nStep ); nY < oTile.nTop + oTile.nHeight; nY += nStep )
    {
        int nX = STile::FirstMultiple( oTile.nLeft, nStep );

        while ( nX < oTile.nLeft + oTile.nWidth )
        {
            if ( ! oTile.Has( nX, nY ) )
            {
                nX += nStep;
                continue;
            }

                // A run: next to each other only when the step is 1.
            STile oRunTile;
            int   nEnd = nX + 1;

            if ( nStep == 1 )
                while ( nEnd < oTile.nLeft + oTile.nWidth && oTile.Has( nEnd, nY ) )
                    nEnd++;
            oRunTile.nLeft = nX;
            oRunTile.nTop = nY;
            oRunTile.nWidth = nEnd - nX;
            oRunTile.nHeight = 1;
            nRays += TraceRectangle( oScene, oRunTile, anRun, &oRun );
            oAll.Add( oRun );

            size_t nRunPixels = (size_t)oRunTile.nWidth;

            anColor.insert( anColor.end(), anRun.begin(), anRun.begin() + (std::ptrdiff_t)( nRunPixels * 3 ) );
            if ( bPasses && anRun.size() == nRunPixels * ( 3 + RayPasses::VALUES ) )
                anPasses.insert( anPasses.end(), anRun.begin() + (std::ptrdiff_t)( nRunPixels * 3 ), anRun.end() );
            nX = ( nStep == 1 ) ? nEnd : nX + nStep;
        }
    }
    anColors.swap( anColor );
    if ( bPasses )
        anColors.insert( anColors.end(), anPasses.begin(), anPasses.end() );
    if ( pCounts )
        *pCounts = oAll;
    return nRays;
}

long long CTileTracer::TraceRectangle( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts )
{
    CCamera        &oCamera = oScene.GetCamera();
    CPixelSampler  &oCameraSampler = oCamera.GetSampler();

        // The scene may be shared with other tasks, so the tile is sampled
        // with this task's own copy of the camera's sampler.
    if ( ! m_pSampler || m_pSamplerOf != &oCameraSampler )
    {
        m_pSampler.reset( oCameraSampler.Clone() );
        m_pSamplerOf = &oCameraSampler;
    }

    CPixelSampler  &oSampler = *m_pSampler;
    int             nChannels = oCamera.GetChannels();
        // The camera's filters: a matrix every sample's color goes through,
        // or (spectral) every camera ray traced as single wavelengths.
    const CFilters &oFilters = oCamera.GetFilters();
    BOOL            bFilterSpectral = oFilters.IsSpectral();
    BOOL            bFilterColor = oFilters.ChangesColor();
    CRay            oRay;
    long long       nRays = 0;
        // The tile's rays, counted on this thread (the scene is shared).
    CRayCounts      oCounts;
    CRayCounts     *pCountsBefore = CScene::ArmRayCounts( &oCounts );
        // Whether anything moves over the shutter (motion blur); a scene
        // where nothing does traces every ray at time 0.
    BOOL            bMotion = oScene.HasMotion();
        // The passes (Passes.h), if the scene asks for them: each pixel's
        // sums in fixed point (so the order samples come in, which a
        // different split of the image may change, doesn't matter), its
        // samples and the samples that met a surface.
    BOOL                    bPasses = oScene.GetSettings().GetPasses();
    size_t                  nTilePixels = (size_t)( oTile.nWidth > 0 ? oTile.nWidth : 0 ) * (size_t)( oTile.nHeight > 0 ? oTile.nHeight : 0 );
    std::vector<int64_t>    anPassSums( bPasses ? nTilePixels * RayPasses::VALUES : 0, 0 );
    std::vector<int64_t>    anPassSamples( bPasses ? nTilePixels : 0, 0 );
    std::vector<int64_t>    anPassHits( bPasses ? nTilePixels : 0, 0 );
    RayPasses::SSample      oPass;
        // A polarizer is worked out where camera rays meet a reflection or
        // the sky (Polarizer.h).
    RayPolarizer::SState    oPolarizer;
    BOOL                    bPolarizer = oCamera.GetPolarizer( oPolarizer );

    RayPolarizer::Arm( bPolarizer ? &oPolarizer : NULL );
        // The scene's noise seed, if it has one, for everything the tile
        // traces on this thread.
    RaySampling::ArmNoiseSeed( oScene.GetSettings().NoiseKey() );
    m_oTile = oTile;
    m_pColors = &anColors;
    anColors.assign( (size_t)( oTile.nWidth > 0 ? oTile.nWidth : 0 ) * (size_t)( oTile.nHeight > 0 ? oTile.nHeight : 0 ) * 3, 0.0 );

    oSampler.Begin( oTile.nLeft, oTile.nTop, oTile.nWidth, oTile.nHeight );
    for ( ;; )
    {
            // With channels apart, the sampler's own ray is only where the
            // sample falls; it needn't go through the lens.
        oCamera.SetAimOnly( ( nChannels > 1 || bFilterSpectral ) ? TRUE : FALSE );

            // The sampler's ray is made at the shutter's opening; once it
            // says which sample it is, the sample's time is known, and the
            // ray and everything traced from it go at that time.
        RayMotion::SetTime( 0.0 );

        BOOL bMore = oSampler.NextRay( oScene, oRay );

        oCamera.SetAimOnly( FALSE );
        if ( ! bMore )
            break;
        if ( bMotion )
        {
            FLT nTime = oRay.ShutterTime();

            RayMotion::SetTime( nTime );
            if ( oCamera.Moves() && nTime != 0.0 )
                oRay.MoveOrigin( oCamera.GetMove(), nTime );
        }

        CColor oColor;

            // The sample's passes come from the first ray traced for it.
        if ( bPasses )
            RayPasses::Arm( &oPass );
        if ( bFilterSpectral )
        {
                // Through the filters wavelength by wavelength: four single
                // wavelengths, one from each quarter of the range, each
                // seeing its share of the spectrum the color it meets stands
                // for, through the filters (see Filters.h).
            FLT anSum[ 3 ] = { 0.0, 0.0, 0.0 };
            FLT nWhere = oRay.WavelengthOffset();

            for ( int nPart = 0; nPart < RaySpectrum::PARTS; nPart++ )
            {
                FLT     nNanometers = RaySpectrum::PartWavelength( nPart, nWhere );
                FLT     anFactor[ 3 ];
                FLT     anBasis[ 3 ];
                int     nChannel = CLens::WavelengthChannel( nNanometers );
                CRay    oChannelRay;
                CColor  oSeen;

                oFilters.SpectralFactors( nNanometers, anFactor, anBasis );
                oChannelRay.CreateRayAt( oScene, oRay.GetImageX(), oRay.GetImageY(), oRay.GetPixelX(), oRay.GetPixelY(), 1.0, nChannel );
                oChannelRay.CopySampleIndex( oRay );
                oScene.TraceRay( oChannelRay, oSeen, NULL, CRayCounts::CAMERA );
                RayPasses::Arm( NULL );

                FLT nPower = ( ( anBasis[ 0 ] * oSeen.GetR() ) + ( anBasis[ 1 ] * oSeen.GetG() ) + ( anBasis[ 2 ] * oSeen.GetB() ) ) *
                             oChannelRay.GetWeight();

                for ( int nIndex = 0; nIndex < 3; nIndex++ )
                    anSum[ nIndex ] += anFactor[ nIndex ] * nPower;
                nRays++;
            }
            oColor.Set( anSum[ 0 ] / RaySpectrum::PARTS, anSum[ 1 ] / RaySpectrum::PARTS, anSum[ 2 ] / RaySpectrum::PARTS );
        }
        else if ( nChannels == 1 )
        {
            oScene.TraceRay( oRay, oColor, NULL, CRayCounts::CAMERA );
            RayPasses::Arm( NULL );
            if ( oRay.GetWeight() != 1.0 )
                oColor = oColor * oRay.GetWeight();
            nRays++;
        }
        else if ( oCamera.IsSpectral() )
        {
                // Traced spectrally, the lens is sent four single
                // wavelengths, one from each quarter of the range, each weighed
                // by how its wavelength looks (see Spectrum.h).
            FLT anSum[ 3 ] = { 0.0, 0.0, 0.0 };
            FLT nWhere = oRay.WavelengthOffset();

            for ( int nPart = 0; nPart < RaySpectrum::PARTS; nPart++ )
            {
                FLT     nNanometers;
                FLT     anWeight[ 3 ];

                RaySpectrum::PartWeights( nPart, nWhere, nNanometers, anWeight );

                int     nChannel = CLens::WavelengthChannel( nNanometers );
                CRay    oChannelRay;
                CColor  oSeen;

                oChannelRay.CreateRayAt( oScene, oRay.GetImageX(), oRay.GetImageY(), oRay.GetPixelX(), oRay.GetPixelY(), 1.0, nChannel );
                oChannelRay.CopySampleIndex( oRay );
                oScene.TraceRay( oChannelRay, oSeen, NULL, CRayCounts::CAMERA );
                RayPasses::Arm( NULL );
                anSum[ 0 ] += oSeen.GetR() * anWeight[ 0 ] * oChannelRay.GetWeight();
                anSum[ 1 ] += oSeen.GetG() * anWeight[ 1 ] * oChannelRay.GetWeight();
                anSum[ 2 ] += oSeen.GetB() * anWeight[ 2 ] * oChannelRay.GetWeight();
                nRays++;
            }
            oColor.Set( anSum[ 0 ] / RaySpectrum::PARTS, anSum[ 1 ] / RaySpectrum::PARTS, anSum[ 2 ] / RaySpectrum::PARTS );
        }
        else
        {
                // A chromatic lens sends each wavelength its own way: remake
                // the sampler's ray once for each channel, and keep only that
                // channel of what it sees.
            FLT anChannel[ 3 ];

            for ( int nChannel = 1; nChannel <= 3; nChannel++ )
            {
                CRay    oChannelRay;
                CColor  oSeen;

                oChannelRay.CreateRayAt( oScene, oRay.GetImageX(), oRay.GetImageY(), oRay.GetPixelX(), oRay.GetPixelY(), 1.0, nChannel );
                oScene.TraceRay( oChannelRay, oSeen, NULL, CRayCounts::CAMERA );
                RayPasses::Arm( NULL );
                anChannel[ nChannel - 1 ] = ( ( nChannel == 1 ) ? oSeen.GetR() : ( nChannel == 2 ) ? oSeen.GetG() : oSeen.GetB() ) *
                                            oChannelRay.GetWeight();
                nRays++;
            }
            oColor.Set( anChannel[ 0 ], anChannel[ 1 ], anChannel[ 2 ] );
        }
        if ( bPasses )
        {
                // The pixel the sample falls in, if it is in this tile.
            int nColumn = (int)floor( (double)oRay.GetImageX() ) - oTile.nLeft;
            int nRow = (int)floor( (double)oRay.GetImageY() ) - oTile.nTop;

            if ( nColumn >= 0 && nRow >= 0 && nColumn < oTile.nWidth && nRow < oTile.nHeight )
            {
                size_t  nPixel = ( (size_t)nRow * (size_t)oTile.nWidth ) + (size_t)nColumn;
                int64_t *pSums = &anPassSums[ nPixel * RayPasses::VALUES ];

                anPassSamples[ nPixel ]++;
                if ( oPass.bHit )
                {
                    anPassHits[ nPixel ]++;
                    pSums[ 0 ] += llround( (double)oPass.oAlbedo.GetR() * PASS_SCALE );
                    pSums[ 1 ] += llround( (double)oPass.oAlbedo.GetG() * PASS_SCALE );
                    pSums[ 2 ] += llround( (double)oPass.oAlbedo.GetB() * PASS_SCALE );
                    pSums[ 3 ] += llround( (double)oPass.oNormal.GetX() * PASS_SCALE );
                    pSums[ 4 ] += llround( (double)oPass.oNormal.GetY() * PASS_SCALE );
                    pSums[ 5 ] += llround( (double)oPass.oNormal.GetZ() * PASS_SCALE );
                    pSums[ 6 ] += llround( (double)oPass.nDepth * DEPTH_SCALE );
                }
            }
        }
        if ( bFilterColor && ! bFilterSpectral )
            oColor = oFilters.Filter( oColor );
        if ( oCamera.GetClamp() > 0.0 )
            oColor = oCamera.ClampSample( oColor );
        oSampler.PutSample( *this, oRay.GetPixelX(), oRay.GetPixelY(), oColor );
    }
    oSampler.End();
    RayMotion::SetTime( 0.0 );
    RayPasses::Arm( NULL );
    RaySampling::ArmNoiseSeed( 0 );
    if ( bPasses )
    {
            // After the colors, each pixel's passes: albedo and normal
            // averaged over all its samples (0 where a sample met nothing),
            // depth over those that met a surface (NO_DEPTH if none did).
        anColors.resize( nTilePixels * ( 3 + RayPasses::VALUES ), 0.0 );
        for ( size_t nPixel = 0; nPixel < nTilePixels; nPixel++ )
        {
            double  *pOut = &anColors[ ( nTilePixels * 3 ) + ( nPixel * RayPasses::VALUES ) ];
            int64_t *pSums = &anPassSums[ nPixel * RayPasses::VALUES ];
            int64_t  nSamples = anPassSamples[ nPixel ];
            int64_t  nHits = anPassHits[ nPixel ];

            for ( int nValue = 0; nValue < 6; nValue++ )
                pOut[ nValue ] = nSamples ? ( (double)pSums[ nValue ] / PASS_SCALE ) / (double)nSamples : 0.0;
            pOut[ 6 ] = nHits ? ( (double)pSums[ 6 ] / DEPTH_SCALE ) / (double)nHits : RayPasses::NO_DEPTH;
        }
    }
    m_pColors = NULL;
    RayPolarizer::Arm( NULL );
    CScene::ArmRayCounts( pCountsBefore );
    if ( pCounts )
        *pCounts = oCounts;
    return nRays;
}

BOOL CTileTracer::PutPixel( int nX, int nY, const CColor &oColor )
{
    int nColumn = nX - m_oTile.nLeft;
    int nRow = nY - m_oTile.nTop;

    if ( m_pColors == NULL || nColumn < 0 || nRow < 0 || nColumn >= m_oTile.nWidth || nRow >= m_oTile.nHeight )
        return FALSE;

    CColor  oCopy( oColor );
    size_t  nAt = ( ( (size_t)nRow * (size_t)m_oTile.nWidth ) + (size_t)nColumn ) * 3;

    (*m_pColors)[ nAt ] = (double)oCopy.GetR();
    (*m_pColors)[ nAt + 1 ] = (double)oCopy.GetG();
    (*m_pColors)[ nAt + 2 ] = (double)oCopy.GetB();
    return TRUE;
}
