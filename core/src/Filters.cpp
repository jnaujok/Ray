/*************************************************************************
*   CFilters                                                             *
*                                                                        *
*   A camera's filters and white balance. See Filters.h.                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Filters.h"
#include "Bloom.h"
#include "Lens.h"
#include "SceneJson.h"
#include "Spectrum.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{
        // Modeled from each filter's published 50% points and peak. Wratten
        // numbers are Kodak's; Schott's glass names give their 50% edge.
    const CFilters::SShape s_aoShapes[] =
    {
        { "wratten-2b",   "pale yellow: absorbs ultraviolet",                 CFilters::SHAPE_LONG, 390.0, 5.0, 0.0, 0.0, 0.92, 0.0 },
        { "wratten-3",    "light yellow",                                      CFilters::SHAPE_LONG, 455.0, 8.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-8",    "yellow (K2): darkens a blue sky a little",          CFilters::SHAPE_LONG, 470.0, 9.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-9",    "yellow (K3)",                                       CFilters::SHAPE_LONG, 480.0, 9.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-11",   "yellow-green (X1): natural tones on panchromatic film", CFilters::SHAPE_BAND_TAIL, 470.0, 10.0, 590.0, 15.0, 0.80, 0.35 },
        { "wratten-12",   "deep yellow (minus blue)",                          CFilters::SHAPE_LONG, 505.0, 8.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-13",   "dark yellow-green (X2)",                            CFilters::SHAPE_BAND_TAIL, 490.0, 10.0, 580.0, 15.0, 0.65, 0.25 },
        { "wratten-15",   "deep yellow (G)",                                   CFilters::SHAPE_LONG, 520.0, 8.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-16",   "yellow-orange",                                     CFilters::SHAPE_LONG, 530.0, 8.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-21",   "orange",                                            CFilters::SHAPE_LONG, 550.0, 8.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-22",   "deep orange",                                       CFilters::SHAPE_LONG, 560.0, 8.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-23a",  "light red",                                         CFilters::SHAPE_LONG, 575.0, 7.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-25",   "red (A, tricolor): a dark sky, dramatic clouds",    CFilters::SHAPE_LONG, 595.0, 7.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-26",   "red",                                               CFilters::SHAPE_LONG, 605.0, 7.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-29",   "deep red (F, tricolor)",                            CFilters::SHAPE_LONG, 618.0, 7.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-70",   "dark red",                                          CFilters::SHAPE_LONG, 655.0, 7.0, 0.0, 0.0, 0.88, 0.0 },
        { "wratten-87",   "infrared: opaque to visible light",                 CFilters::SHAPE_LONG, 750.0, 6.0, 0.0, 0.0, 0.90, 0.0 },
        { "wratten-38a",  "blue-green: absorbs red",                           CFilters::SHAPE_SHORT, 0.0, 0.0, 590.0, 20.0, 0.75, 0.0 },
        { "wratten-47",   "blue (C5, tricolor)",                               CFilters::SHAPE_BAND, 395.0, 6.0, 495.0, 10.0, 0.55, 0.0 },
        { "wratten-47b",  "deep blue (tricolor)",                              CFilters::SHAPE_BAND, 395.0, 6.0, 480.0, 9.0, 0.45, 0.0 },
        { "wratten-58",   "green (B, tricolor)",                               CFilters::SHAPE_BAND, 495.0, 9.0, 590.0, 9.0, 0.50, 0.0 },
        { "wratten-61",   "deep green (N, tricolor)",                          CFilters::SHAPE_BAND, 505.0, 8.0, 575.0, 8.0, 0.35, 0.0 },
        { "wratten-80a",  "blue conversion: 3200 K tungsten to daylight",      CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.85, -131.0 },
        { "wratten-80b",  "blue conversion: 3400 K photoflood to daylight",    CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.85, -112.0 },
        { "wratten-80c",  "blue conversion: clear flashbulb to daylight",      CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.88, -81.0 },
        { "wratten-80d",  "blue conversion",                                   CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.90, -56.0 },
        { "wratten-81",   "light balancing: warming",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, 9.0 },
        { "wratten-81a",  "light balancing: warming",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, 18.0 },
        { "wratten-81b",  "light balancing: warming",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, 27.0 },
        { "wratten-81c",  "light balancing: warming",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, 35.0 },
        { "wratten-81d",  "light balancing: warming",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, 42.0 },
        { "wratten-81ef", "light balancing: warming",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, 52.0 },
        { "wratten-82",   "light balancing: cooling",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, -10.0 },
        { "wratten-82a",  "light balancing: cooling",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, -18.0 },
        { "wratten-82b",  "light balancing: cooling",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, -32.0 },
        { "wratten-82c",  "light balancing: cooling",                          CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.92, -45.0 },
        { "wratten-85",   "amber conversion: daylight to 3400 K film",         CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.88, 112.0 },
        { "wratten-85b",  "amber conversion: daylight to 3200 K film",         CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.88, 131.0 },
        { "wratten-85c",  "amber conversion",                                  CFilters::SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 0.90, 81.0 },
        { "schott-gg395", "colorless to pale yellow: absorbs ultraviolet",     CFilters::SHAPE_LONG, 395.0, 5.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-gg400", "pale yellow",                                       CFilters::SHAPE_LONG, 400.0, 5.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-gg420", "pale yellow",                                       CFilters::SHAPE_LONG, 420.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-gg435", "yellow",                                            CFilters::SHAPE_LONG, 435.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-gg455", "yellow",                                            CFilters::SHAPE_LONG, 455.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-gg475", "yellow",                                            CFilters::SHAPE_LONG, 475.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-gg495", "deep yellow",                                       CFilters::SHAPE_LONG, 495.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-og515", "yellow-orange",                                     CFilters::SHAPE_LONG, 515.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-og530", "orange",                                            CFilters::SHAPE_LONG, 530.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-og550", "orange",                                            CFilters::SHAPE_LONG, 550.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-og570", "deep orange",                                       CFilters::SHAPE_LONG, 570.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-og590", "red-orange",                                        CFilters::SHAPE_LONG, 590.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-rg610", "red",                                               CFilters::SHAPE_LONG, 610.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-rg630", "red",                                               CFilters::SHAPE_LONG, 630.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-rg645", "deep red",                                          CFilters::SHAPE_LONG, 645.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-rg665", "deep red",                                          CFilters::SHAPE_LONG, 665.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-rg695", "dark red to infrared",                              CFilters::SHAPE_LONG, 695.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-rg715", "infrared",                                          CFilters::SHAPE_LONG, 715.0, 6.0, 0.0, 0.0, 0.91, 0.0 },
        { "schott-bg3",   "ultraviolet and blue",                              CFilters::SHAPE_BAND, 300.0, 5.0, 460.0, 15.0, 0.90, 0.0 },
        { "schott-bg12",  "blue: absorbs green and red",                       CFilters::SHAPE_BAND, 330.0, 8.0, 470.0, 15.0, 0.90, 0.0 },
        { "schott-bg18",  "blue-green: absorbs red and infrared",              CFilters::SHAPE_BAND, 330.0, 8.0, 590.0, 30.0, 0.85, 0.0 },
        { "schott-bg38",  "blue-green: absorbs infrared",                      CFilters::SHAPE_BAND, 330.0, 8.0, 640.0, 30.0, 0.90, 0.0 },
        { "schott-vg9",   "green",                                             CFilters::SHAPE_BAND, 480.0, 12.0, 575.0, 15.0, 0.70, 0.0 },
        { "schott-kg3",   "heat-absorbing: clear to the eye",                  CFilters::SHAPE_FLAT, 0.0, 0.0, 0.0, 0.0, 0.88, 0.0 },
    };
    const int SHAPES = (int)( sizeof( s_aoShapes ) / sizeof( s_aoShapes[ 0 ] ) );

    FLT Rising( FLT nNanometers, FLT nEdge, FLT nWidth )
    {
        return (FLT)( 1.0 / ( 1.0 + exp( -( (double)nNanometers - (double)nEdge ) / (double)nWidth ) ) );
    }

    const FLT   MAX_FACTOR = 1.0e4;     // the most a camera opens up for its filters
    const FLT   GELATIN_INDEX = 1.53;
    const FLT   GELATIN_THICKNESS = 0.1;
    const FLT   GLASS_THICKNESS = 2.0;

    BOOL ReadPositive( const IASLib::CJsonNode &oNode, const char *strKey, FLT &nValue, FLT nMin, FLT nMax )
    {
        if ( ! RayJson::GetNumber( oNode, strKey, nValue, FALSE ) )
            return FALSE;
        if ( ! ( nValue >= nMin && nValue <= nMax ) )
        {
            char achBuffer[ 96 ];

            snprintf( achBuffer, sizeof( achBuffer ), "must be from %g to %g", (double)nMin, (double)nMax );

            RayJson::CWhere oWhere( strKey );

            return RayJson::Fail( achBuffer );
        }
        return TRUE;
    }
}

const CFilters::SShape *CFilters::GetShapes( int &nCount )
{
    nCount = SHAPES;
    return s_aoShapes;
}

CFilters::CFilters( void ) :
    m_bSpectral( FALSE ),
    m_bCompensate( TRUE ),
    m_nBalanceKelvin( 0.0 ),
    m_bColor( FALSE ),
    m_nFactor( 1.0 )
{
    Prepare();
}

FLT CFilters::ShapeTransmission( const SShape &oShape, FLT nNanometers )
{
    switch ( oShape.nType )
    {
        case SHAPE_LONG:
            return oShape.nPeak * Rising( nNanometers, oShape.nLow, oShape.nLowWidth );
        case SHAPE_SHORT:
            return oShape.nPeak * ( 1.0 - Rising( nNanometers, oShape.nHigh, oShape.nHighWidth ) );
        case SHAPE_BAND:
            return oShape.nPeak * Rising( nNanometers, oShape.nLow, oShape.nLowWidth ) *
                   ( 1.0 - Rising( nNanometers, oShape.nHigh, oShape.nHighWidth ) );
        case SHAPE_BAND_TAIL:
            return oShape.nPeak * Rising( nNanometers, oShape.nLow, oShape.nLowWidth ) *
                   ( oShape.nExtra + ( ( 1.0 - oShape.nExtra ) * ( 1.0 - Rising( nNanometers, oShape.nHigh, oShape.nHighWidth ) ) ) );
        case SHAPE_MIRED:
        {
                // The ratio of two black bodies a mired shift apart (Wien's
                // law), 1 at whichever end of the range it passes most.
            const double C2 = 1.4387769e7;     // nm K
            double       dShift = (double)oShape.nExtra * 1.0e-6;
            double       dEnd = ( dShift < 0.0 ) ? (double)RaySpectrum::SHORTEST : (double)RaySpectrum::LONGEST;

            return oShape.nPeak * (FLT)exp( -C2 * dShift * ( ( 1.0 / (double)nNanometers ) - ( 1.0 / dEnd ) ) );
        }
        case SHAPE_FLAT:
        default:
            return oShape.nPeak;
    }
}

FLT CFilters::FilterTransmission( const SFilter &oFilter, FLT nNanometers )
{
    if ( oFilter.nKind == KIND_POLARIZER )
        return POLARIZER_TRANSMISSION;
    if ( oFilter.nKind != KIND_COLOR )
        return 1.0;
    if ( oFilter.nShape >= 0 )
        return ShapeTransmission( s_aoShapes[ oFilter.nShape ], nNanometers );
    if ( oFilter.strName == "nd" || oFilter.strName.compare( 0, 3, "nd-" ) == 0 )
        return (FLT)pow( 10.0, -(double)oFilter.nDensity );
    if ( oFilter.strName == "conversion" )
    {
        SShape oShape = { "conversion", "", SHAPE_MIRED, 0.0, 0.0, 0.0, 0.0, 1.0, oFilter.nMired };

        return ShapeTransmission( oShape, nNanometers );
    }
        // A curve of its own, between its points in a line.
    const std::vector<FLT> &an = oFilter.anTable;
    size_t                  nPoints = an.size() / 2;

    if ( nPoints == 0 )
        return 1.0;
    if ( nNanometers <= an[ 0 ] )
        return an[ 1 ];
    for ( size_t nPoint = 1; nPoint < nPoints; nPoint++ )
    {
        if ( nNanometers <= an[ nPoint * 2 ] )
        {
            FLT nFrom = an[ ( nPoint - 1 ) * 2 ];
            FLT nTo = an[ nPoint * 2 ];
            FLT nT = ( nTo > nFrom ) ? ( nNanometers - nFrom ) / ( nTo - nFrom ) : 1.0;

            return ( an[ ( nPoint - 1 ) * 2 + 1 ] * ( 1.0 - nT ) ) + ( an[ nPoint * 2 + 1 ] * nT );
        }
    }
    return an[ ( nPoints - 1 ) * 2 + 1 ];
}

FLT CFilters::Transmission( FLT nNanometers ) const
{
    FLT nShare = 1.0;

    for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
        nShare *= FilterTransmission( m_aoFilters[ nIndex ], nNanometers );
    return nShare;
}

void CFilters::Prepare( void )
{
    BOOL bFilters = FALSE;

    for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
    {
        if ( m_aoFilters[ nIndex ].nKind == KIND_COLOR || m_aoFilters[ nIndex ].nKind == KIND_POLARIZER )
            bFilters = TRUE;
    }

    BOOL bBalance = ( m_nBalanceKelvin > 0.0 || ! m_strBalance.empty() ) ? TRUE : FALSE;

    m_bColor = ( bFilters || bBalance ) ? TRUE : FALSE;
    m_nFactor = 1.0;
    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        m_anScale[ nRow ] = 1.0;
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
            m_aanMatrix[ nRow ][ nColumn ] = ( nRow == nColumn ) ? 1.0 : 0.0;
    }
    if ( ! m_bColor )
        return;

        // The filters' matrix: what each color's spectrum (Basis), passed
        // by the filters, is seen as.
    if ( bFilters )
    {
        double aadSum[ 3 ][ 3 ] = { { 0.0 } };

        for ( int nStep = 0; nStep < RaySpectrum::STEPS; nStep++ )
        {
            FLT     nNanometers = RaySpectrum::StepWavelength( nStep );
            FLT     anWeight[ 3 ];
            FLT     anBasis[ 3 ];
            double  dPassed = (double)Transmission( nNanometers ) * (double)RaySpectrum::D65( nNanometers );

            RaySpectrum::BalancedWeights( nNanometers, anWeight );
            RaySpectrum::Basis( nNanometers, anBasis );
            for ( int nRow = 0; nRow < 3; nRow++ )
            {
                for ( int nColumn = 0; nColumn < 3; nColumn++ )
                    aadSum[ nRow ][ nColumn ] += (double)anWeight[ nRow ] * dPassed * (double)anBasis[ nColumn ];
            }
        }
        for ( int nRow = 0; nRow < 3; nRow++ )
        {
            for ( int nColumn = 0; nColumn < 3; nColumn++ )
                m_aanMatrix[ nRow ][ nColumn ] = (FLT)( aadSum[ nRow ][ nColumn ] / RaySpectrum::STEPS );
        }

            // The filter factor: how much less of white daylight it lets
            // through, as panchromatic film sees it (a fifth by its red, two
            // fifths each by its green and blue: film is far more blue-
            // sensitive than the eye), which is how the makers rate them.
        FLT anWhite[ 3 ];

        for ( int nRow = 0; nRow < 3; nRow++ )
            anWhite[ nRow ] = m_aanMatrix[ nRow ][ 0 ] + m_aanMatrix[ nRow ][ 1 ] + m_aanMatrix[ nRow ][ 2 ];

        FLT nKept = ( 0.2 * anWhite[ 0 ] ) + ( 0.4 * anWhite[ 1 ] ) + ( 0.4 * anWhite[ 2 ] );

        m_nFactor = ( nKept > 1.0 / MAX_FACTOR ) ? 1.0 / nKept : MAX_FACTOR;
    }

        // Then the white balance, and opening up for the filters.
    FLT anBalance[ 3 ] = { 1.0, 1.0, 1.0 };

    if ( bBalance )
    {
        int nLight = m_strBalance.empty() ? (int)RaySpectrum::LIGHT_BLACKBODY : RaySpectrum::LightByName( m_strBalance );

        RaySpectrum::LightColor( nLight, m_nBalanceKelvin, anBalance );
    }
    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        m_anScale[ nRow ] = ( m_bCompensate ? m_nFactor : 1.0 ) / ( ( anBalance[ nRow ] > 1.0e-3 ) ? anBalance[ nRow ] : 1.0e-3 );
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
            m_aanMatrix[ nRow ][ nColumn ] *= m_anScale[ nRow ];
    }
}

CColor CFilters::Filter( const CColor &oColor ) const
{
    if ( ! m_bColor )
        return oColor;

    CColor  oIn( oColor );
    FLT     anIn[ 3 ] = { oIn.GetR(), oIn.GetG(), oIn.GetB() };
    FLT anOut[ 3 ];

    for ( int nRow = 0; nRow < 3; nRow++ )
        anOut[ nRow ] = ( m_aanMatrix[ nRow ][ 0 ] * anIn[ 0 ] ) + ( m_aanMatrix[ nRow ][ 1 ] * anIn[ 1 ] ) +
                        ( m_aanMatrix[ nRow ][ 2 ] * anIn[ 2 ] );
    return CColor( anOut[ 0 ], anOut[ 1 ], anOut[ 2 ] );
}

void CFilters::SpectralFactors( FLT nNanometers, FLT anFactor[ 3 ], FLT anBasis[ 3 ] ) const
{
    FLT nPassed = Transmission( nNanometers ) * RaySpectrum::D65( nNanometers );

    RaySpectrum::BalancedWeights( nNanometers, anFactor );
    RaySpectrum::Basis( nNanometers, anBasis );
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anFactor[ nChannel ] *= nPassed * m_anScale[ nChannel ];
}

BOOL CFilters::GetRearPlate( FLT &nThickness, FLT &nGap, std::string &strGlass ) const
{
    for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
    {
        const SFilter &oFilter = m_aoFilters[ nIndex ];

        if ( oFilter.bRear )
        {
            strGlass = oFilter.strGlass;
            nThickness = ( oFilter.nThickness > 0.0 ) ? oFilter.nThickness : ( strGlass.empty() ? GELATIN_THICKNESS : GLASS_THICKNESS );
            nGap = oFilter.nGap;
            return TRUE;
        }
    }
    return FALSE;
}

BOOL CFilters::GetPolarizer( FLT &nAngle, FLT &nEfficiency ) const
{
    for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
    {
        const SFilter &oFilter = m_aoFilters[ nIndex ];

        if ( oFilter.nKind == KIND_POLARIZER )
        {
            nAngle = oFilter.nAngle;
            nEfficiency = oFilter.nEfficiency;
            return TRUE;
        }
    }
    return FALSE;
}

BOOL CFilters::NeedsWholeImage( void ) const
{
    for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
    {
        if ( m_aoFilters[ nIndex ].nKind == KIND_STAR || m_aoFilters[ nIndex ].nKind == KIND_DIFFUSION )
            return TRUE;
    }
    return FALSE;
}

void CFilters::Star( const SFilter &oFilter, std::vector<FLT> &anColors, int nWidth, int nHeight ) const
{
    size_t              nPixels = (size_t)nWidth * (size_t)nHeight;
    std::vector<FLT>    anStreaks( nPixels * 3, 0.0 );
        // A streak is the diffraction of the screen's lines, so it reaches
        // out in step with the wavelength: red farthest, blue least.
    const FLT           anReach[ 3 ] = { 1.0, 0.86, 0.74 };
    FLT                 nLength = oFilter.nLength * (FLT)nWidth;
    int                 nSteps = (int)ceil( nLength * 2.0 );
    std::vector<FLT>    anDx( (size_t)oFilter.nPoints ), anDy( (size_t)oFilter.nPoints );

    if ( nSteps < 1 )
        return;
    for ( int nPoint = 0; nPoint < oFilter.nPoints; nPoint++ )
    {
        double dAngle = ( (double)oFilter.nAngle * 3.14159265358979323846 / 180.0 ) + ( 2.0 * 3.14159265358979323846 * nPoint / oFilter.nPoints );

        anDx[ (size_t)nPoint ] = (FLT)cos( dAngle );
        anDy[ (size_t)nPoint ] = (FLT)-sin( dAngle );
    }

        // Each channel's streak: its light falls off along it, out to its
        // reach, the steps half a pixel apart; together they hold the
        // light the screen moves.
    std::vector<FLT> aanFall[ 3 ];

    for ( int nChannel = 0; nChannel < 3; nChannel++ )
    {
        FLT nReach = nLength * anReach[ nChannel ];
        FLT nSum = 0.0;

        aanFall[ nChannel ].assign( (size_t)nSteps, 0.0 );
        for ( int nStep = 0; nStep < nSteps; nStep++ )
        {
            FLT nAt = 0.5 * (FLT)( nStep + 1 );

            if ( nAt <= nReach )
            {
                FLT nOut = nAt / nReach;

                aanFall[ nChannel ][ (size_t)nStep ] = (FLT)exp( -4.0 * nOut ) * ( 1.0 - nOut );
                nSum += aanFall[ nChannel ][ (size_t)nStep ];
            }
        }
        for ( int nStep = 0; nStep < nSteps; nStep++ )
            aanFall[ nChannel ][ (size_t)nStep ] = ( nSum > 0.0 ) ? aanFall[ nChannel ][ (size_t)nStep ] / ( nSum * (FLT)oFilter.nPoints ) : 0.0;
    }

    for ( int nY = 0; nY < nHeight; nY++ )
    {
        for ( int nX = 0; nX < nWidth; nX++ )
        {
            size_t  nPixel = ( (size_t)nY * (size_t)nWidth ) + (size_t)nX;
            FLT     anMoved[ 3 ];
            BOOL    bAny = FALSE;

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                FLT nOver = anColors[ nPixel * 3 + (size_t)nChannel ] - oFilter.nThreshold;

                anMoved[ nChannel ] = ( nOver > 0.0 ) ? nOver * oFilter.nStrength : 0.0;
                if ( anMoved[ nChannel ] > 0.0 )
                {
                    bAny = TRUE;
                    anColors[ nPixel * 3 + (size_t)nChannel ] -= anMoved[ nChannel ];
                }
            }
            if ( ! bAny )
                continue;
            for ( int nPoint = 0; nPoint < oFilter.nPoints; nPoint++ )
            {
                for ( int nStep = 0; nStep < nSteps; nStep++ )
                {
                    FLT nAt = 0.5 * (FLT)( nStep + 1 );
                    FLT nFx = (FLT)nX + ( anDx[ (size_t)nPoint ] * nAt );
                    FLT nFy = (FLT)nY + ( anDy[ (size_t)nPoint ] * nAt );
                    int nX0 = (int)floor( nFx );
                    int nY0 = (int)floor( nFy );
                    FLT nTx = nFx - (FLT)nX0;
                    FLT nTy = nFy - (FLT)nY0;

                        // Shared between the four pixels round where it falls;
                        // what falls off the image is lost.
                    for ( int nCorner = 0; nCorner < 4; nCorner++ )
                    {
                        int nCx = nX0 + ( nCorner & 1 );
                        int nCy = nY0 + ( nCorner >> 1 );

                        if ( nCx < 0 || nCy < 0 || nCx >= nWidth || nCy >= nHeight )
                            continue;

                        FLT     nShare = ( ( nCorner & 1 ) ? nTx : 1.0 - nTx ) * ( ( nCorner >> 1 ) ? nTy : 1.0 - nTy );
                        size_t  nTo = ( ( (size_t)nCy * (size_t)nWidth ) + (size_t)nCx ) * 3;

                        for ( int nChannel = 0; nChannel < 3; nChannel++ )
                            anStreaks[ nTo + (size_t)nChannel ] += anMoved[ nChannel ] * aanFall[ nChannel ][ (size_t)nStep ] * nShare;
                    }
                }
            }
        }
    }
    for ( size_t nIndex = 0; nIndex < nPixels * 3; nIndex++ )
        anColors[ nIndex ] += anStreaks[ nIndex ];
}

void CFilters::Apply( std::vector<FLT> &anColors, int nWidth, int nHeight ) const
{
    size_t nPixels = (size_t)( nWidth > 0 ? nWidth : 0 ) * (size_t)( nHeight > 0 ? nHeight : 0 );

    if ( nPixels == 0 || anColors.size() < nPixels * 3 )
        return;
    for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
    {
        const SFilter &oFilter = m_aoFilters[ nIndex ];

        if ( oFilter.nKind == KIND_STAR )
            Star( oFilter, anColors, nWidth, nHeight );
        else if ( oFilter.nKind == KIND_DIFFUSION )
        {
            CBloom oSpread;

            oSpread.Set( oFilter.nStrength, oFilter.nRadius, oFilter.nThreshold );
            oSpread.Apply( anColors, nWidth, nHeight );
        }
    }
}

std::string CFilters::Describe( void ) const
{
    std::string strText;
    char        achBuffer[ 256 ];

    for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
    {
        const SFilter &oFilter = m_aoFilters[ nIndex ];

        strText += "  filter: " + oFilter.strName;
        if ( oFilter.nShape >= 0 )
            strText += std::string( " (" ) + s_aoShapes[ oFilter.nShape ].strNote + ")";
        if ( oFilter.nKind == KIND_POLARIZER )
        {
            snprintf( achBuffer, sizeof( achBuffer ), " (axis %g degrees, efficiency %g)", (double)oFilter.nAngle, (double)oFilter.nEfficiency );
            strText += achBuffer;
        }
        if ( oFilter.bRear )
        {
            FLT         nThickness = 0.0, nGap = 0.0;
            std::string strGlass;

            GetRearPlate( nThickness, nGap, strGlass );
            snprintf( achBuffer, sizeof( achBuffer ), ", behind the lens: %g mm of %s", (double)nThickness,
                      strGlass.empty() ? "gelatin" : strGlass.c_str() );
            strText += achBuffer;
        }
        strText += "\n";
    }
    if ( m_bColor && m_nFactor != 1.0 )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "  filter factor: %.2f (%.1f stops)%s\n", (double)m_nFactor,
                  log( (double)m_nFactor ) / log( 2.0 ), m_bCompensate ? ", opened up for" : ", not made up for" );
        strText += achBuffer;
    }
    if ( ! m_strBalance.empty() )
        strText += "  white balance: " + m_strBalance + "\n";
    else if ( m_nBalanceKelvin > 0.0 )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "  white balance: %g K\n", (double)m_nBalanceKelvin );
        strText += achBuffer;
    }
    if ( m_bSpectral )
        strText += "  spectrum: spectral (camera rays traced as single wavelengths)\n";
    return strText;
}

void CFilters::ToJson( IASLib::CObjectNode &oCamera ) const
{
    if ( ! m_aoFilters.empty() )
    {
        IASLib::CArrayNode *pFilters = oCamera.putArray( "filters" );

        for ( size_t nIndex = 0; nIndex < m_aoFilters.size(); nIndex++ )
        {
            const SFilter       &oFilter = m_aoFilters[ nIndex ];
            IASLib::CObjectNode *pFilter = pFilters->addObject();

            pFilter->put( "filter", oFilter.strName.c_str() );
            if ( oFilter.nKind == KIND_COLOR )
            {
                if ( oFilter.strName == "nd" )
                    RayJson::PutNumber( *pFilter, "density", oFilter.nDensity );
                else if ( oFilter.strName == "conversion" )
                    RayJson::PutNumber( *pFilter, "mired", oFilter.nMired );
                else if ( oFilter.strName == "custom" )
                {
                    IASLib::CArrayNode *pTable = pFilter->putArray( "transmission" );

                    for ( size_t nPoint = 0; nPoint + 1 < oFilter.anTable.size(); nPoint += 2 )
                    {
                        IASLib::CArrayNode *pPoint = pTable->addArray();

                        pPoint->add( RayJson::Rounded( (double)oFilter.anTable[ nPoint ] ) );
                        pPoint->add( RayJson::Rounded( (double)oFilter.anTable[ nPoint + 1 ] ) );
                    }
                }
                if ( oFilter.bRear )
                {
                    pFilter->put( "position", "rear" );
                    if ( oFilter.nThickness > 0.0 )
                        RayJson::PutNumber( *pFilter, "thickness", oFilter.nThickness );
                    if ( ! oFilter.strGlass.empty() )
                        pFilter->put( "glass", oFilter.strGlass.c_str() );
                    RayJson::PutNumber( *pFilter, "gap", oFilter.nGap );
                }
            }
            else if ( oFilter.nKind == KIND_POLARIZER )
            {
                RayJson::PutNumber( *pFilter, "angle", oFilter.nAngle );
                if ( oFilter.nEfficiency != POLARIZER_EFFICIENCY )
                    RayJson::PutNumber( *pFilter, "efficiency", oFilter.nEfficiency );
            }
            else if ( oFilter.nKind == KIND_STAR )
            {
                pFilter->put( "points", (double)oFilter.nPoints );
                RayJson::PutNumber( *pFilter, "length", oFilter.nLength );
                RayJson::PutNumber( *pFilter, "strength", oFilter.nStrength );
                RayJson::PutNumber( *pFilter, "threshold", oFilter.nThreshold );
                if ( oFilter.nAngle != 0.0 )
                    RayJson::PutNumber( *pFilter, "angle", oFilter.nAngle );
            }
            else
            {
                RayJson::PutNumber( *pFilter, "strength", oFilter.nStrength );
                RayJson::PutNumber( *pFilter, "radius", oFilter.nRadius );
                RayJson::PutNumber( *pFilter, "threshold", oFilter.nThreshold );
            }
        }
    }
    if ( m_bSpectral )
        oCamera.put( "spectrum", "spectral" );
    if ( ! m_strBalance.empty() )
        oCamera.put( "whiteBalance", m_strBalance.c_str() );
    else if ( m_nBalanceKelvin > 0.0 )
        RayJson::PutNumber( oCamera, "whiteBalance", m_nBalanceKelvin );
    if ( ! m_bCompensate )
        RayJson::PutBool( oCamera, "filterCompensation", FALSE );
}

BOOL CFilters::FromJson( const IASLib::CJsonNode &oCamera )
{
    CFilters                 oNew;
    const IASLib::CJsonNode *pFilters = oCamera.get( "filters" );
    BOOL                     bRear = FALSE;

    if ( pFilters )
    {
        RayJson::CWhere oWhere( "filters" );

        if ( ! pFilters->isArray() )
            return RayJson::Fail( "must be an array of filters" );
        for ( int nIndex = 0; nIndex < pFilters->size(); nIndex++ )
        {
            RayJson::CWhere          oAt( "filters", nIndex );
            const IASLib::CJsonNode *pNode = pFilters->get( nIndex );
            SFilter                  oFilter;
            std::string              strPosition;

            if ( ! pNode || ! pNode->isObject() )
                return RayJson::Fail( "must be an object" );
            if ( ! RayJson::GetString( *pNode, "filter", oFilter.strName, TRUE ) )
                return FALSE;

            const std::string &strName = oFilter.strName;

            if ( strName == "polarizer" )
            {
                static const char *const astrFields[] = { "filter", "angle", "efficiency", NULL };
                FLT                      nAngle;
                FLT                      nEfficiency;

                oFilter.nKind = KIND_POLARIZER;
                if ( oNew.GetPolarizer( nAngle, nEfficiency ) )
                    return RayJson::Fail( "a camera takes only one polarizer" );
                if ( ! RayJson::OnlyFields( *pNode, astrFields ) ||
                     ! RayJson::GetNumber( *pNode, "angle", oFilter.nAngle, FALSE ) ||
                     ! ReadPositive( *pNode, "efficiency", oFilter.nEfficiency, 0.0, 1.0 ) )
                    return FALSE;
            }
            else if ( strName == "star" )
            {
                static const char *const astrFields[] = { "filter", "points", "length", "strength", "threshold", "angle", NULL };

                oFilter.nKind = KIND_STAR;
                oFilter.nStrength = 0.05;
                if ( ! RayJson::OnlyFields( *pNode, astrFields ) ||
                     ! RayJson::GetInt( *pNode, "points", oFilter.nPoints, 2, 16, FALSE ) ||
                     ! ReadPositive( *pNode, "length", oFilter.nLength, 0.001, 1.0 ) ||
                     ! ReadPositive( *pNode, "strength", oFilter.nStrength, 0.0, 1.0 ) ||
                     ! ReadPositive( *pNode, "threshold", oFilter.nThreshold, 0.0, 1.0e6 ) ||
                     ! RayJson::GetNumber( *pNode, "angle", oFilter.nAngle, FALSE ) )
                    return FALSE;
                if ( oFilter.nPoints % 2 != 0 )
                {
                    RayJson::CWhere oPoints( "points" );

                    return RayJson::Fail( "must be even: a cross screen's lines each make two points" );
                }
            }
            else if ( strName == "diffusion" )
            {
                static const char *const astrFields[] = { "filter", "strength", "radius", "threshold", NULL };

                oFilter.nKind = KIND_DIFFUSION;
                oFilter.nStrength = 0.2;
                oFilter.nThreshold = 0.0;
                if ( ! RayJson::OnlyFields( *pNode, astrFields ) ||
                     ! ReadPositive( *pNode, "strength", oFilter.nStrength, 0.0, 1.0 ) ||
                     ! ReadPositive( *pNode, "radius", oFilter.nRadius, 0.0001, 1.0 ) ||
                     ! ReadPositive( *pNode, "threshold", oFilter.nThreshold, 0.0, 1.0e6 ) )
                    return FALSE;
            }
            else
            {
                static const char *const astrFields[] = { "filter", "density", "mired", "transmission", "position", "thickness",
                                                          "glass", "gap", NULL };

                if ( ! RayJson::OnlyFields( *pNode, astrFields ) )
                    return FALSE;
                for ( int nShape = 0; nShape < SHAPES; nShape++ )
                {
                    if ( strName == s_aoShapes[ nShape ].strName )
                        oFilter.nShape = nShape;
                }
                if ( strName == "nd" )
                {
                    if ( ! RayJson::GetNumber( *pNode, "density", oFilter.nDensity, TRUE ) ||
                         ! ReadPositive( *pNode, "density", oFilter.nDensity, 0.0, 6.0 ) )
                        return FALSE;
                }
                else if ( strName.compare( 0, 3, "nd-" ) == 0 )
                {
                    char       *pEnd = NULL;
                    const char *pDensity = strName.c_str() + 3;
                    double      dDensity = strtod( pDensity, &pEnd );

                    if ( pEnd == pDensity || *pEnd != '\0' || ! ( dDensity >= 0.0 && dDensity <= 6.0 ) )
                        return RayJson::Fail( "unknown filter \"" + strName + "\" (an nd-<density> filter takes a density from 0 to 6, as nd-0.9)" );
                    oFilter.nDensity = (FLT)dDensity;
                }
                else if ( strName == "conversion" )
                {
                    if ( ! RayJson::GetNumber( *pNode, "mired", oFilter.nMired, TRUE ) ||
                         ! ReadPositive( *pNode, "mired", oFilter.nMired, -500.0, 500.0 ) )
                        return FALSE;
                }
                else if ( strName == "custom" )
                {
                    const IASLib::CJsonNode *pTable = pNode->get( "transmission" );
                    RayJson::CWhere          oTable( "transmission" );

                    if ( ! pTable || ! pTable->isArray() || pTable->size() < 1 )
                        return RayJson::Fail( "a custom filter needs a \"transmission\": [nanometers, share] pairs" );
                    for ( int nPoint = 0; nPoint < pTable->size(); nPoint++ )
                    {
                        const IASLib::CJsonNode *pPoint = pTable->get( nPoint );

                        if ( ! pPoint || ! pPoint->isArray() || pPoint->size() != 2 || ! pPoint->get( 0 )->isNumber() ||
                             ! pPoint->get( 1 )->isNumber() )
                            return RayJson::Fail( "each point must be [nanometers, share]" );

                        FLT nNanometers = (FLT)pPoint->get( 0 )->doubleValue();
                        FLT nShare = (FLT)pPoint->get( 1 )->doubleValue();

                        if ( ! ( nShare >= 0.0 && nShare <= 1.0 ) )
                            return RayJson::Fail( "each share must be from 0 to 1" );
                        if ( ! oFilter.anTable.empty() && ! ( nNanometers > oFilter.anTable[ oFilter.anTable.size() - 2 ] ) )
                            return RayJson::Fail( "the wavelengths must rise" );
                        oFilter.anTable.push_back( nNanometers );
                        oFilter.anTable.push_back( nShare );
                    }
                }
                else if ( oFilter.nShape < 0 )
                    return RayJson::Fail( "unknown filter \"" + strName +
                                          "\" (a wratten-, schott- or nd- filter, nd, conversion, custom, polarizer, star or diffusion)" );
                if ( strName != "nd" && pNode->get( "density" ) )
                    return RayJson::Fail( "only an nd filter takes a density" );
                if ( strName != "conversion" && pNode->get( "mired" ) )
                    return RayJson::Fail( "only a conversion filter takes a mired shift" );
                if ( strName != "custom" && pNode->get( "transmission" ) )
                    return RayJson::Fail( "only a custom filter takes a transmission" );

                if ( ! RayJson::GetString( *pNode, "position", strPosition, FALSE ) )
                    return FALSE;
                if ( ! strPosition.empty() && strPosition != "front" && strPosition != "rear" )
                {
                    RayJson::CWhere oPosition( "position" );

                    return RayJson::Fail( "must be \"front\" or \"rear\"" );
                }
                oFilter.bRear = ( strPosition == "rear" ) ? TRUE : FALSE;
                if ( ! oFilter.bRear && ( pNode->get( "thickness" ) || pNode->get( "glass" ) || pNode->get( "gap" ) ) )
                    return RayJson::Fail( "only a filter behind the lens (\"position\": \"rear\") takes a thickness, glass or gap" );
                if ( oFilter.bRear )
                {
                    if ( bRear )
                        return RayJson::Fail( "a camera takes only one filter behind the lens" );
                    bRear = TRUE;
                    if ( ! ReadPositive( *pNode, "thickness", oFilter.nThickness, 0.0, 20.0 ) ||
                         ! ReadPositive( *pNode, "gap", oFilter.nGap, 0.0, 100.0 ) ||
                         ! RayJson::GetString( *pNode, "glass", oFilter.strGlass, FALSE ) )
                        return FALSE;
                    if ( ! oFilter.strGlass.empty() && CLens::GlassByName( oFilter.strGlass ) == CLens::GLASS_NONE )
                    {
                        RayJson::CWhere oGlass( "glass" );

                        return RayJson::Fail( "unknown glass \"" + oFilter.strGlass + "\"" );
                    }
                }
            }
            oNew.m_aoFilters.push_back( oFilter );
        }
    }

    std::string strSpectrum;

    if ( ! RayJson::GetString( oCamera, "spectrum", strSpectrum, FALSE ) )
        return FALSE;
    if ( ! strSpectrum.empty() && strSpectrum != "matrix" && strSpectrum != "spectral" )
    {
        RayJson::CWhere oWhere( "spectrum" );

        return RayJson::Fail( "must be \"matrix\" or \"spectral\"" );
    }
    oNew.m_bSpectral = ( strSpectrum == "spectral" ) ? TRUE : FALSE;

    const IASLib::CJsonNode *pBalance = oCamera.get( "whiteBalance" );

    if ( pBalance )
    {
        RayJson::CWhere oWhere( "whiteBalance" );

        if ( pBalance->isNumber() )
        {
            oNew.m_nBalanceKelvin = (FLT)pBalance->doubleValue();
            if ( ! ( oNew.m_nBalanceKelvin >= 1000.0 && oNew.m_nBalanceKelvin <= 40000.0 ) )
                return RayJson::Fail( "must be from 1000 to 40000 kelvin, or a light spectrum's name" );
        }
        else
        {
            if ( ! RayJson::GetString( oCamera, "whiteBalance", oNew.m_strBalance, TRUE ) )
                return FALSE;

            int nLight = RaySpectrum::LightByName( oNew.m_strBalance );

            if ( nLight < 0 || nLight == RaySpectrum::LIGHT_BLACKBODY )
                return RayJson::Fail( "unknown light spectrum \"" + oNew.m_strBalance + "\" (give a temperature as a number)" );
        }
    }
    if ( ! RayJson::GetBool( oCamera, "filterCompensation", oNew.m_bCompensate, FALSE ) )
        return FALSE;
    oNew.Prepare();
    *this = oNew;
    return TRUE;
}

BOOL CFilters::ReadSpectrum( const IASLib::CJsonNode &oNode, int &nLight, FLT &nKelvin, CColor &oColor )
{
    std::string strName;

    nLight = -1;
    nKelvin = 0.0;
    oColor.Set( 1.0, 1.0, 1.0 );
    if ( ! RayJson::GetString( oNode, "spectrum", strName, FALSE ) ||
         ! RayJson::GetNumber( oNode, "kelvin", nKelvin, FALSE ) )
        return FALSE;
    if ( strName.empty() )
    {
        if ( oNode.get( "kelvin" ) )
            return RayJson::Fail( "kelvin goes with \"spectrum\": \"blackbody\"" );
        return TRUE;
    }
    nLight = RaySpectrum::LightByName( strName );
    if ( nLight < 0 )
    {
        std::string     strNames;
        RayJson::CWhere oWhere( "spectrum" );

        for ( int nIndex = 0; nIndex < RaySpectrum::LIGHT_COUNT; nIndex++ )
            strNames += std::string( nIndex ? ", " : "" ) + RaySpectrum::LightName( nIndex );
        return RayJson::Fail( "unknown light spectrum \"" + strName + "\" (" + strNames + ")" );
    }
    if ( nLight == RaySpectrum::LIGHT_BLACKBODY )
    {
        if ( ! ( nKelvin >= 500.0 && nKelvin <= 40000.0 ) )
        {
            RayJson::CWhere oWhere( "kelvin" );

            return RayJson::Fail( "a black body needs a kelvin from 500 to 40000" );
        }
    }
    else if ( oNode.get( "kelvin" ) )
        return RayJson::Fail( "kelvin goes with \"spectrum\": \"blackbody\"" );

    FLT anRGB[ 3 ];

    RaySpectrum::LightColor( nLight, nKelvin, anRGB );
    oColor.Set( anRGB[ 0 ], anRGB[ 1 ], anRGB[ 2 ] );
    return TRUE;
}

void CFilters::WriteSpectrum( IASLib::CObjectNode &oNode, int nLight, FLT nKelvin )
{
    if ( nLight < 0 )
        return;
    oNode.put( "spectrum", RaySpectrum::LightName( nLight ) );
    if ( nLight == RaySpectrum::LIGHT_BLACKBODY )
        RayJson::PutNumber( oNode, "kelvin", nKelvin );
}
