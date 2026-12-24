/*************************************************************************
*   CDenoise                                                             *
*                                                                        *
*   Ray's own denoiser. See Denoise.h.                                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Denoise.h"
#include "Parallel.h"
#include "Passes.h"
#include "SceneJson.h"

#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <mutex>
#include <string>

#if defined( RAY_HAVE_OIDN )
#include <OpenImageDenoise/oidn.hpp>
#endif

namespace
{
        // The smallest albedo a color is divided by, so a dark surface's
        // light doesn't blow up.
    const double MIN_ALBEDO = 0.05;
        // How far apart two depths may be, as a share of the pixel's depth
        // for each pixel between them, and two albedos, before a tap counts
        // for a third as much; and how sharply normals must agree.
    const double DEPTH_SIGMA = 0.02;
    const double ALBEDO_SIGMA = 0.2;
    const double NORMAL_POWER = 32.0;

    double Compress( double nValue )
    {
        return ( nValue > 0.0 ) ? nValue / ( 1.0 + nValue ) : 0.0;
    }
}

namespace
{
    CDenoise::FGpuDenoise s_fnOptix = NULL;
}

void CDenoise::RegisterOptix( FGpuDenoise fnDenoise )
{
    s_fnOptix = fnDenoise;
}

BOOL CDenoise::HasOptix( void )
{
    return ( s_fnOptix != NULL ) ? TRUE : FALSE;
}

void CDenoise::Guides( const std::vector<FLT> &anColors, const std::vector<double> &anPasses, size_t nPixels,
                       std::vector<float> &anColor, std::vector<float> &anAlbedo, std::vector<float> &anNormal )
{
    anColor.resize( nPixels * 3 );
    anAlbedo.resize( nPixels * 3 );
    anNormal.resize( nPixels * 3 );
    for ( size_t nPixel = 0; nPixel < nPixels; nPixel++ )
    {
        const double *pPass = &anPasses[ nPixel * RayPasses::VALUES ];

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anColor[ nPixel * 3 + (size_t)nAxis ] = (float)anColors[ nPixel * 3 + (size_t)nAxis ];
            anAlbedo[ nPixel * 3 + (size_t)nAxis ] = (float)(std::min)( (std::max)( pPass[ nAxis ], 0.0 ), 1.0 );
            anNormal[ nPixel * 3 + (size_t)nAxis ] = (float)pPass[ 3 + nAxis ];
        }
    }
}

void CDenoise::Mix( std::vector<FLT> &anColors, const std::vector<float> &anOut ) const
{
    for ( size_t nAt = 0; nAt < anOut.size() && nAt < anColors.size(); nAt++ )
        anColors[ nAt ] = (FLT)( ( (double)anColors[ nAt ] * ( 1.0 - m_nStrength ) ) + ( (double)anOut[ nAt ] * m_nStrength ) );
}

BOOL CDenoise::Optix( std::vector<FLT> &anColors, const std::vector<double> &anPasses, int nWidth, int nHeight ) const
{
    if ( s_fnOptix == NULL )
        return FALSE;

    std::vector<float>  anColor, anAlbedo, anNormal;
    std::string         strError;

    Guides( anColors, anPasses, (size_t)nWidth * (size_t)nHeight, anColor, anAlbedo, anNormal );
    if ( ! ( *s_fnOptix )( anColor, anAlbedo, anNormal, nWidth, nHeight, strError ) )
    {
        static std::once_flag s_oSaid;

        std::call_once( s_oSaid, [ & ]() { fprintf( stderr, "The OptiX denoiser couldn't run (%s)\n", strError.c_str() ); } );
        return FALSE;
    }
    Mix( anColors, anColor );
    return TRUE;
}

BOOL CDenoise::HasOidn( void )
{
#if defined( RAY_HAVE_OIDN )
    return TRUE;
#else
    return FALSE;
#endif
}

BOOL CDenoise::Oidn( std::vector<FLT> &anColors, const std::vector<double> &anPasses, int nWidth, int nHeight ) const
{
#if defined( RAY_HAVE_OIDN )
    size_t              nPixels = (size_t)nWidth * (size_t)nHeight;
    std::vector<float>  anColor, anAlbedo, anNormal, anOut( nPixels * 3 );

    Guides( anColors, anPasses, nPixels, anColor, anAlbedo, anNormal );

        // One device for the program, made when first needed (OIDN's own
        // threads); the filter is made each image.
    static std::mutex       s_oLock;
    static oidn::DeviceRef  s_oDevice;
    std::lock_guard<std::mutex> oLock( s_oLock );

    if ( ! s_oDevice )
    {
        s_oDevice = oidn::newDevice( oidn::DeviceType::CPU );
        s_oDevice.commit();
    }

    oidn::FilterRef oFilter = s_oDevice.newFilter( "RT" );

    oFilter.setImage( "color", anColor.data(), oidn::Format::Float3, (size_t)nWidth, (size_t)nHeight );
    oFilter.setImage( "albedo", anAlbedo.data(), oidn::Format::Float3, (size_t)nWidth, (size_t)nHeight );
    oFilter.setImage( "normal", anNormal.data(), oidn::Format::Float3, (size_t)nWidth, (size_t)nHeight );
    oFilter.setImage( "output", anOut.data(), oidn::Format::Float3, (size_t)nWidth, (size_t)nHeight );
    oFilter.set( "hdr", true );
    oFilter.commit();
    oFilter.execute();

    const char *strError = NULL;

    if ( s_oDevice.getError( strError ) != oidn::Error::None )
        return FALSE;
    Mix( anColors, anOut );
    return TRUE;
#else
    (void)anColors;
    (void)anPasses;
    (void)nWidth;
    (void)nHeight;
    return FALSE;
#endif
}

void CDenoise::Apply( std::vector<FLT> &anColors, const std::vector<double> &anPasses,
                      int nWidth, int nHeight, FLT nExposure ) const
{
    size_t  nPixels = (size_t)( nWidth > 0 ? nWidth : 0 ) * (size_t)( nHeight > 0 ? nHeight : 0 );

    if ( ! IsOn() || nPixels == 0 || anColors.size() < nPixels * 3 || anPasses.size() < nPixels * RayPasses::VALUES )
        return;
    if ( m_nMethod == METHOD_OPTIX && Optix( anColors, anPasses, nWidth, nHeight ) )
        return;
    if ( ( m_nMethod == METHOD_OIDN || m_nMethod == METHOD_OPTIX ) && Oidn( anColors, anPasses, nWidth, nHeight ) )
        return;
    Wavelet( anColors, anPasses, nWidth, nHeight, nExposure );
}

void CDenoise::Wavelet( std::vector<FLT> &anColors, const std::vector<double> &anPasses,
                        int nWidth, int nHeight, FLT nExposure ) const
{
    size_t  nPixels = (size_t)( nWidth > 0 ? nWidth : 0 ) * (size_t)( nHeight > 0 ? nHeight : 0 );

    static const double anKernel[ 5 ] = { 1.0 / 16.0, 1.0 / 4.0, 3.0 / 8.0, 1.0 / 4.0, 1.0 / 16.0 };
    std::vector<double> anLight( nPixels * 3 );         // color over albedo
    std::vector<double> anNext( nPixels * 3 );
    std::vector<double> anKey( nPixels * 3 );           // compressed, for comparing
    std::vector<double> anScale( nPixels * 3 );         // what the light is multiplied back by
    std::vector<double> anUnit( nPixels * 3 );          // unit normals
    std::vector<char>   abHit( nPixels );
    double              nExpose = ( nExposure > 0.0 ) ? (double)nExposure : 1.0;

    for ( size_t nPixel = 0; nPixel < nPixels; nPixel++ )
    {
        const double *pPass = &anPasses[ nPixel * RayPasses::VALUES ];
        double        nLength = sqrt( pPass[ 3 ] * pPass[ 3 ] + pPass[ 4 ] * pPass[ 4 ] + pPass[ 5 ] * pPass[ 5 ] );

        abHit[ nPixel ] = ( pPass[ 6 ] < RayPasses::NO_DEPTH ) ? 1 : 0;
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            size_t nAt = ( nPixel * 3 ) + (size_t)nAxis;
            double nScale = 1.0;

            if ( abHit[ nPixel ] )
                nScale = ( pPass[ nAxis ] > MIN_ALBEDO ) ? pPass[ nAxis ] : MIN_ALBEDO;
            anScale[ nAt ] = nScale;
            anLight[ nAt ] = (double)anColors[ nAt ] / nScale;
            anUnit[ nAt ] = ( nLength > 0.0 ) ? pPass[ 3 + nAxis ] / nLength : 0.0;
        }
    }

    double nColor = (double)m_nColor;

    for ( int nLevel = 0; nLevel < m_nLevels; nLevel++ )
    {
        int     nStep = 1 << nLevel;
        double  nColorScale = 1.0 / ( nColor * nColor );
        double  nDepthScale = 1.0 / ( DEPTH_SIGMA * (double)nStep );

        for ( size_t nAt = 0; nAt < nPixels * 3; nAt++ )
            anKey[ nAt ] = Compress( anLight[ nAt ] * anScale[ nAt ] * nExpose );

            // A row a job, on every core (1.5.2): a pixel reads only the
            // round before, so the rows come out the same in any order.
        RayParallel::For( nHeight, [ & ]( int nY )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
            {
                size_t          nPixel = ( (size_t)nY * (size_t)nWidth ) + (size_t)nX;
                const double   *pPass = &anPasses[ nPixel * RayPasses::VALUES ];
                const double   *pKey = &anKey[ nPixel * 3 ];
                const double   *pUnit = &anUnit[ nPixel * 3 ];
                double          anSum[ 3 ] = { 0.0, 0.0, 0.0 };
                double          nWeights = 0.0;

                for ( int nDy = -2; nDy <= 2; nDy++ )
                {
                    int nQy = nY + ( nDy * nStep );

                    if ( nQy < 0 || nQy >= nHeight )
                        continue;
                    for ( int nDx = -2; nDx <= 2; nDx++ )
                    {
                        int nQx = nX + ( nDx * nStep );

                        if ( nQx < 0 || nQx >= nWidth )
                            continue;

                        size_t  nOther = ( (size_t)nQy * (size_t)nWidth ) + (size_t)nQx;

                        if ( abHit[ nOther ] != abHit[ nPixel ] )
                            continue;

                        const double   *pOtherKey = &anKey[ nOther * 3 ];
                        double          nWeight = anKernel[ nDx + 2 ] * anKernel[ nDy + 2 ];
                        double          nDistance = 0.0;

                        for ( int nAxis = 0; nAxis < 3; nAxis++ )
                        {
                            double nDiff = pKey[ nAxis ] - pOtherKey[ nAxis ];

                            nDistance += nDiff * nDiff;
                        }
                        nDistance *= nColorScale;
                        if ( abHit[ nPixel ] )
                        {
                            const double   *pOther = &anPasses[ nOther * RayPasses::VALUES ];
                            const double   *pOtherUnit = &anUnit[ nOther * 3 ];
                            double          nDot = pUnit[ 0 ] * pOtherUnit[ 0 ] + pUnit[ 1 ] * pOtherUnit[ 1 ] + pUnit[ 2 ] * pOtherUnit[ 2 ];
                            double          nAlbedo = 0.0;

                            if ( nDot <= 0.0 )
                                continue;
                            nWeight *= pow( nDot, NORMAL_POWER );
                            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                            {
                                double nDiff = pPass[ nAxis ] - pOther[ nAxis ];

                                nAlbedo += nDiff * nDiff;
                            }
                            nDistance += nAlbedo / ( ALBEDO_SIGMA * ALBEDO_SIGMA );
                            if ( pPass[ 6 ] > 0.0 )
                                nDistance += fabs( pPass[ 6 ] - pOther[ 6 ] ) / pPass[ 6 ] * nDepthScale;
                        }
                        nWeight *= exp( -nDistance );
                        nWeights += nWeight;
                        for ( int nAxis = 0; nAxis < 3; nAxis++ )
                            anSum[ nAxis ] += nWeight * anLight[ ( nOther * 3 ) + (size_t)nAxis ];
                    }
                }
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                {
                    size_t nAt = ( nPixel * 3 ) + (size_t)nAxis;

                    anNext[ nAt ] = ( nWeights > 0.0 ) ? anSum[ nAxis ] / nWeights : anLight[ nAt ];
                }
            }
        } );
        anLight.swap( anNext );
        nColor *= 0.5;
    }

    double nStrength = (double)m_nStrength;

    for ( size_t nAt = 0; nAt < nPixels * 3; nAt++ )
    {
        double nDenoised = anLight[ nAt ] * anScale[ nAt ];

        anColors[ nAt ] = (FLT)( ( (double)anColors[ nAt ] * ( 1.0 - nStrength ) ) + ( nDenoised * nStrength ) );
    }
}

void CDenoise::ToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutNumber( oNode, "strength", m_nStrength );
    oNode.put( "levels", m_nLevels );
    RayJson::PutNumber( oNode, "color", m_nColor );
    if ( m_nMethod == METHOD_OIDN )
        oNode.put( "method", "oidn" );
    else if ( m_nMethod == METHOD_OPTIX )
        oNode.put( "method", "optix" );
}

BOOL CDenoise::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "strength", "levels", "color", "method", NULL };
    std::string strMethod = ( m_nMethod == METHOD_OIDN ) ? "oidn" : ( m_nMethod == METHOD_OPTIX ) ? "optix" : "wavelet";
    FLT nStrength = m_nStrength;
    int nLevels = m_nLevels;
    FLT nColor = m_nColor;

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object with a \"strength\"" );
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetNumber( oNode, "strength", nStrength, TRUE ) ||
         ! RayJson::GetInt( oNode, "levels", nLevels, 1, 8, FALSE ) ||
         ! RayJson::GetNumber( oNode, "color", nColor, FALSE ) ||
         ! RayJson::GetString( oNode, "method", strMethod, FALSE ) )
        return FALSE;
    if ( strMethod != "wavelet" && strMethod != "oidn" && strMethod != "optix" )
    {
        RayJson::CWhere oWhere( "method" );

        return RayJson::Fail( "must be \"wavelet\", \"oidn\" or \"optix\"" );
    }
    if ( ! ( nStrength >= 0.0 && nStrength <= 1.0 ) )
    {
        RayJson::CWhere oWhere( "strength" );

        return RayJson::Fail( "must be from 0 to 1" );
    }
    if ( ! ( nColor >= 0.01 && nColor <= 10.0 ) )
    {
        RayJson::CWhere oWhere( "color" );

        return RayJson::Fail( "must be from 0.01 to 10" );
    }
    m_nStrength = nStrength;
    m_nLevels = nLevels;
    m_nColor = nColor;
    m_nMethod = ( strMethod == "oidn" ) ? METHOD_OIDN : ( strMethod == "optix" ) ? METHOD_OPTIX : METHOD_WAVELET;
    return TRUE;
}
