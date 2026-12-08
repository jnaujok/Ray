/*************************************************************************
*   CLayeredMaterial                                                     *
*                                                                        *
*   See LayeredMaterial.h.                                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
    #include "Globals.h"

#include "LayeredMaterial.h"
#include "Polarizer.h"
#include "Scene.h"
#include "SceneJson.h"
#include "Sampling.h"
#include "Spectrum.h"

#include <math.h>

IMPLEMENT_MATERIAL( CLayeredMaterial, Layered Material, "layered" );

namespace
{
        // How many wavelengths a film's color is worked out at.
    const int   FILM_WAVELENGTHS = 32;
        // The least roughness a coat's highlight is drawn with.
    const FLT   HIGHLIGHT_ROUGHNESS = 0.05;
        // The least sheen roughness (Estevez and Kulla's lobe is undefined
        // at 0).
    const FLT   SHEEN_ROUGHNESS = 0.07;

    FLT Clamp01( FLT nValue )
    {
        return ( nValue < 0.0 ) ? 0.0 : ( nValue > 1.0 ) ? 1.0 : nValue;
    }

    FLT MaxOf( CColor &oColor )
    {
        FLT nMax = oColor.GetR();

        if ( oColor.GetG() > nMax )
            nMax = oColor.GetG();
        if ( oColor.GetB() > nMax )
            nMax = oColor.GetB();
        return nMax;
    }

        // The unit vector from oFrom to oTo.
    CVector UnitBetween( const CVector &oFrom, const CVector &oTo )
    {
        CVector oA( oFrom );
        CVector oB( oTo );
        CVector oDelta( oB.GetX() - oA.GetX(), oB.GetY() - oA.GetY(), oB.GetZ() - oA.GetZ() );

        oDelta.Normalize();
        return oDelta;
    }

        // An interface's amplitude reflection coefficients from index nI to
        // nJ, for the cosines on either side.
    void Amplitudes( double dNI, double dCosI, double dNJ, double dCosJ, double &dS, double &dP )
    {
        double dSDen = ( dNI * dCosI ) + ( dNJ * dCosJ );
        double dPDen = ( dNJ * dCosI ) + ( dNI * dCosJ );

        dS = ( dSDen != 0.0 ) ? ( ( dNI * dCosI ) - ( dNJ * dCosJ ) ) / dSDen : 1.0;
        dP = ( dPDen != 0.0 ) ? ( ( dNJ * dCosI ) - ( dNI * dCosJ ) ) / dPDen : 1.0;
    }

        // The cosine of the refracted angle in index nTo for light at cosine
        // nCos in air; -1 if it can't get in.
    double Refracted( double dCos, double dTo )
    {
        double dSin2 = ( 1.0 - ( dCos * dCos ) ) / ( dTo * dTo );

        return ( dSin2 >= 1.0 ) ? -1.0 : sqrt( 1.0 - dSin2 );
    }
}

CLayeredMaterial::CLayeredMaterial( void ) :
m_bCoat( FALSE ),
m_oCoatTint( 1.0, 1.0, 1.0 ),
m_bCoatTinted( FALSE ),
m_bHighlight( TRUE ),
m_bSheen( FALSE ),
m_oSheenColor( 1.0, 1.0, 1.0 ),
m_bFilm( FALSE ),
m_bFilmOverGiven( FALSE )
{
    m_nCoatWeight.SetRange( 0.0, 1.0 );
    m_nCoatWeight = 1.0;
    m_nCoatIOR.SetRange( 1.0, 5.0 );
    m_nCoatIOR = 1.5;
    m_nCoatRoughness.SetRange( 0.0, 1.0 );
    m_nCoatRoughness = 0.0;
    m_nSheenRoughness.SetRange( 0.0, 1.0 );
    m_nSheenRoughness = 0.3;
    m_nFilmWeight.SetRange( 0.0, 1.0 );
    m_nFilmWeight = 1.0;
    m_nFilmThickness.SetRange( 0.0, 5000.0 );
    m_nFilmThickness = 400.0;
    m_nFilmIOR.SetRange( 1.0, 5.0 );
    m_nFilmIOR = 1.33;
    m_nFilmOver.SetRange( 1.0, 5.0 );
    m_nFilmOver = 1.0;
}

CLayeredMaterial::~CLayeredMaterial( void )
{
    for ( int nIndex = 0; nIndex < m_oBase.GetSize(); nIndex++ )
        delete m_oBase.GetAt( nIndex );
    m_oBase.RemoveAll();
}

FLT CLayeredMaterial::Reflectance( FLT nCos, FLT nIOR )
{
    double dCos = ( nCos < 0.0 ) ? -(double)nCos : (double)nCos;

    if ( dCos > 1.0 )
        dCos = 1.0;

    double dIn = Refracted( dCos, (double)nIOR );

    if ( dIn < 0.0 )
        return 1.0;

    double dS, dP;

    Amplitudes( 1.0, dCos, (double)nIOR, dIn, dS, dP );
    return (FLT)( 0.5 * ( ( dS * dS ) + ( dP * dP ) ) );
}

FLT CLayeredMaterial::FilmReflectance( FLT nCos, FLT nFilm, FLT nThickness, FLT nOver, FLT nWavelength )
{
    double dCos = ( nCos < 0.0 ) ? -(double)nCos : (double)nCos;

    if ( dCos > 1.0 )
        dCos = 1.0;

    double dCosFilm = Refracted( dCos, (double)nFilm );
    double dCosOver = Refracted( dCos, (double)nOver );

        // Indices of 1 or more never turn light back inside (air is the
        // least), so both always exist; guard all the same.
    if ( dCosFilm < 0.0 || dCosOver < 0.0 )
        return 1.0;

    double dS01, dP01, dS12, dP12;

    Amplitudes( 1.0, dCos, (double)nFilm, dCosFilm, dS01, dP01 );
    Amplitudes( (double)nFilm, dCosFilm, (double)nOver, dCosOver, dS12, dP12 );

        // The phase the round trip through the film adds, and the Airy sum
        // of every reflection inside it, for each polarization.
    double dPhase = 4.0 * 3.14159265358979323846 * (double)nFilm * (double)nThickness * dCosFilm / (double)nWavelength;
    double dCosPhase = cos( dPhase );
    double adR[ 2 ];
    double adA[ 2 ] = { dS01, dP01 };
    double adB[ 2 ] = { dS12, dP12 };

    for ( int nPolar = 0; nPolar < 2; nPolar++ )
    {
        double dA = adA[ nPolar ], dB = adB[ nPolar ];
        double dNumerator = ( dA * dA ) + ( dB * dB ) + ( 2.0 * dA * dB * dCosPhase );
        double dDenominator = 1.0 + ( dA * dA * dB * dB ) + ( 2.0 * dA * dB * dCosPhase );

        adR[ nPolar ] = ( dDenominator > 0.0 ) ? dNumerator / dDenominator : 1.0;
    }
    return (FLT)( 0.5 * ( adR[ 0 ] + adR[ 1 ] ) );
}

void CLayeredMaterial::FilmColor( FLT nCos, FLT nFilm, FLT nThickness, FLT nOver, FLT anRGB[ 3 ] )
{
    double adSum[ 3 ] = { 0.0, 0.0, 0.0 };
    FLT    nStep = ( RaySpectrum::LONGEST - RaySpectrum::SHORTEST ) / (FLT)FILM_WAVELENGTHS;

    for ( int nAt = 0; nAt < FILM_WAVELENGTHS; nAt++ )
    {
        FLT nWavelength = RaySpectrum::SHORTEST + ( ( (FLT)nAt + 0.5 ) * nStep );
        FLT anWeight[ 3 ];
        FLT nR = FilmReflectance( nCos, nFilm, nThickness, nOver, nWavelength );

        RaySpectrum::Weights( nWavelength, anWeight );
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            adSum[ nChannel ] += (double)nR * (double)anWeight[ nChannel ];
    }
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anRGB[ nChannel ] = Clamp01( (FLT)( adSum[ nChannel ] / (double)FILM_WAVELENGTHS ) );
}

FLT CLayeredMaterial::Sheen( FLT nNDotL, FLT nNDotV, FLT nNDotH, FLT nRoughness )
{
    if ( nNDotL <= 0.0 || nNDotV <= 0.0 )
        return 0.0;

    double dRough = ( nRoughness < SHEEN_ROUGHNESS ) ? (double)SHEEN_ROUGHNESS : (double)nRoughness;
    double dInvAlpha = 1.0 / ( dRough * dRough );
    double dSin2 = 1.0 - ( (double)nNDotH * (double)nNDotH );

    if ( dSin2 < 0.0 )
        dSin2 = 0.0;

        // The Charlie distribution, and the visibility term glTF's sample
        // viewer uses (Ashikhmin's), times pi for Ray's units.
    double dD = ( 2.0 + dInvAlpha ) * pow( dSin2, 0.5 * dInvAlpha ) / ( 2.0 * 3.14159265358979323846 );
    double dV = 1.0 / ( 4.0 * ( (double)nNDotL + (double)nNDotV - ( (double)nNDotL * (double)nNDotV ) ) );

    return (FLT)( 3.14159265358979323846 * dD * dV );
}

FLT CLayeredMaterial::SheenAlbedo( FLT nCos, FLT nRoughness )
{
        // The directional albedo, integrated once over the hemisphere for
        // a grid of view cosines and roughnesses, then read bilinearly.
    enum { COSINES = 32, ROUGHNESSES = 16, STEPS = 96 };
    struct STable
    {
        FLT anE[ COSINES ][ ROUGHNESSES ];

        STable( void )
        {
            double dPi = 3.14159265358979323846;

            for ( int nC = 0; nC < COSINES; nC++ )
            {
                double dCosV = ( nC + 0.5 ) / COSINES;
                double dSinV = sqrt( 1.0 - ( dCosV * dCosV ) );

                for ( int nR = 0; nR < ROUGHNESSES; nR++ )
                {
                    FLT    nRough = (FLT)( ( nR + 0.5 ) / ROUGHNESSES );
                    double dSum = 0.0;

                    for ( int nT = 0; nT < STEPS; nT++ )
                    {
                        double dTheta = ( nT + 0.5 ) * ( 0.5 * dPi / STEPS );
                        double dCosL = cos( dTheta );
                        double dSinL = sin( dTheta );

                        for ( int nP = 0; nP < STEPS; nP++ )
                        {
                            double dPhi = ( nP + 0.5 ) * ( 2.0 * dPi / STEPS );
                            double adH[ 3 ] = { dSinV + ( dSinL * cos( dPhi ) ), dSinL * sin( dPhi ), dCosV + dCosL };
                            double dLength = sqrt( ( adH[ 0 ] * adH[ 0 ] ) + ( adH[ 1 ] * adH[ 1 ] ) + ( adH[ 2 ] * adH[ 2 ] ) );
                            double dCosH = ( dLength > 0.0 ) ? adH[ 2 ] / dLength : 0.0;
                            double dF = Sheen( (FLT)dCosL, (FLT)dCosV, (FLT)dCosH, nRough ) / dPi;

                            dSum += dF * dCosL * dSinL * ( 0.5 * dPi / STEPS ) * ( 2.0 * dPi / STEPS );
                        }
                    }
                    anE[ nC ][ nR ] = Clamp01( (FLT)dSum );
                }
            }
        }
    };
    static const STable s_oTable;

    FLT nC = Clamp01( ABS( nCos ) ) * COSINES - 0.5;
    FLT nR = Clamp01( nRoughness ) * ROUGHNESSES - 0.5;
    int nC0 = (int)floor( nC ), nR0 = (int)floor( nR );
    FLT nFC = nC - nC0, nFR = nR - nR0;
    int nC1 = nC0 + 1, nR1 = nR0 + 1;

    nC0 = ( nC0 < 0 ) ? 0 : ( nC0 >= COSINES ) ? COSINES - 1 : nC0;
    nC1 = ( nC1 < 0 ) ? 0 : ( nC1 >= COSINES ) ? COSINES - 1 : nC1;
    nR0 = ( nR0 < 0 ) ? 0 : ( nR0 >= ROUGHNESSES ) ? ROUGHNESSES - 1 : nR0;
    nR1 = ( nR1 < 0 ) ? 0 : ( nR1 >= ROUGHNESSES ) ? ROUGHNESSES - 1 : nR1;

    FLT nLow = s_oTable.anE[ nC0 ][ nR0 ] * ( 1.0 - nFR ) + s_oTable.anE[ nC0 ][ nR1 ] * nFR;
    FLT nHigh = s_oTable.anE[ nC1 ][ nR0 ] * ( 1.0 - nFR ) + s_oTable.anE[ nC1 ][ nR1 ] * nFR;

    return nLow * ( 1.0 - nFC ) + nHigh * nFC;
}

void CLayeredMaterial::Settings( CVector &oIntersect, CObjects *pIntersect, SAt &oAt )
{
    CMapPoint oMap( oIntersect, pIntersect );

    oAt.nTopWeight = 0.0;
    oAt.nCoatIOR = 1.0;
    oAt.nRoughness = 0.0;
    oAt.bFilm = m_bFilm;
    oAt.nFilmWeight = 0.0;
    oAt.nThickness = 0.0;
    oAt.nFilmIOR = 1.0;
    oAt.nOver = 1.0;
    oAt.oTint.Set( 1.0, 1.0, 1.0 );
    oAt.oSheen.Set( 0.0, 0.0, 0.0 );
    oAt.nSheenRoughness = 0.0;
    if ( m_bCoat )
    {
        FLT nWeight = Clamp01( m_nCoatWeight.At( oMap ) );

        oAt.nTopWeight = nWeight;
        oAt.nCoatIOR = m_nCoatIOR.At( oMap );
        oAt.nRoughness = m_nCoatRoughness.At( oMap );
        if ( m_bCoatTinted )
        {
            CColor oTint( ColorAt( m_oCoatTint, oIntersect, pIntersect ) );

            oAt.oTint.Set( ( 1.0 - nWeight ) + ( nWeight * oTint.GetR() ),
                           ( 1.0 - nWeight ) + ( nWeight * oTint.GetG() ),
                           ( 1.0 - nWeight ) + ( nWeight * oTint.GetB() ) );
        }
    }
    if ( m_bFilm )
    {
        oAt.nFilmWeight = Clamp01( m_nFilmWeight.At( oMap ) );
        oAt.nThickness = m_nFilmThickness.At( oMap );
        oAt.nFilmIOR = m_nFilmIOR.At( oMap );
        oAt.nOver = m_bCoat ? oAt.nCoatIOR : m_nFilmOver.At( oMap );
        if ( ! m_bCoat )
            oAt.nTopWeight = oAt.nFilmWeight;
    }
    if ( m_bSheen )
    {
        CColor oSheen( ColorAt( m_oSheenColor, oIntersect, pIntersect ) );

        oAt.oSheen = oSheen;
        oAt.nSheenRoughness = m_nSheenRoughness.At( oMap );
    }
}

void CLayeredMaterial::TopReflectance( const SAt &oAt, FLT nCos, FLT anR[ 3 ] )
{
    anR[ 0 ] = anR[ 1 ] = anR[ 2 ] = 0.0;
    if ( oAt.nTopWeight <= 0.0 )
        return;

    FLT nCoat = m_bCoat ? Reflectance( nCos, oAt.nCoatIOR ) : 0.0;

    anR[ 0 ] = anR[ 1 ] = anR[ 2 ] = nCoat;
    if ( oAt.bFilm )
    {
        FLT anFilm[ 3 ];

        FilmColor( nCos, oAt.nFilmIOR, oAt.nThickness, oAt.nOver, anFilm );
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anR[ nChannel ] = m_bCoat ? ( nCoat * ( 1.0 - oAt.nFilmWeight ) ) + ( anFilm[ nChannel ] * oAt.nFilmWeight ) : anFilm[ nChannel ];
    }
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anR[ nChannel ] = Clamp01( anR[ nChannel ] * oAt.nTopWeight );
}

CColor CLayeredMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    SAt     oAt;
    CVector oView( UnitBetween( CVector( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ), oIntersect ) );
    CVector oFacing( oNormal );

    Settings( oIntersect, pIntersect, oAt );
    oFacing.Normalize();
    if ( oFacing.Dot( oView ) > 0.0 )
        oFacing = oFacing * -1.0;

    FLT     nCosView = -oFacing.Dot( oView );
    FLT     anView[ 3 ];
    CColor  oReturn( 0, 0, 0 );
        // A shadow ray toward something glowing, or a ray gathering bounced
        // light, wants only what the base glows: no reflection.
    BOOL    bGlowOnly = ( oViewIncident.IsGlowOnly() || oViewIncident.IsGather() ) ? TRUE : FALSE;

    TopReflectance( oAt, nCosView, anView );

        // The base, seen through the coat.
    CMapPoint oInfluenceAt( oIntersect, pIntersect );
    CColor    oBase( 0, 0, 0 );
    FLT       nThrough = 1.0 - ( ( anView[ 0 ] + anView[ 1 ] + anView[ 2 ] ) / 3.0 );

    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        CMaterial  *pMaterial = m_oBase[ nMaterial ];
        FLT         nInfluence = m_oBase.InfluenceAt( nMaterial, oInfluenceAt );

        if ( nInfluence == 0.0 || ( bGlowOnly && ! pMaterial->Glows() ) )
            continue;

        CRay    oMaterialRay( oViewIncident );
        CVector oMaterialNormal( oNormal );
        CVector oPoint( oIntersect );

        oMaterialRay.SetInfluence( oViewIncident.GetInfluence() * ABS( nInfluence ) * nThrough );

        CColor  oColor = pMaterial->GetColor( oScene, oMaterialRay, oPoint, oMaterialNormal, pIntersect );

        oBase = oBase + ( oColor * nInfluence );
    }

    FLT nSheenScale = 1.0;

    if ( m_bSheen )
        nSheenScale = 1.0 - ( MaxOf( oAt.oSheen ) * SheenAlbedo( nCosView, oAt.nSheenRoughness ) );
    oReturn.Set( oBase.GetR() * ( 1.0 - anView[ 0 ] ) * oAt.oTint.GetR() * nSheenScale,
                 oBase.GetG() * ( 1.0 - anView[ 1 ] ) * oAt.oTint.GetG() * nSheenScale,
                 oBase.GetB() * ( 1.0 - anView[ 2 ] ) * oAt.oTint.GetB() * nSheenScale );

    if ( bGlowOnly || oAt.nTopWeight <= 0.0 )
        return oReturn;

        // The coat's (or film's) reflection: the mirror direction, or about
        // a microfacet normal when rough.
    CVector oMicro( oFacing );

    if ( oAt.nRoughness > 0.0 )
    {
        FLT nU, nV;

        oViewIncident.SamplePoint( RaySampling::PURPOSE_COAT, nU, nV );

        CVector oSample = RaySampling::Microfacet( oFacing, oAt.nRoughness, nU, nV );
        CVector oStep = oSample * ( 2.0 * oSample.Dot( oView ) );
        CVector oRough = oView - oStep;

        if ( oRough.Dot( oFacing ) > 0.0 )
            oMicro = oSample;
    }

    FLT     nCosMicro = -oMicro.Dot( oView );
    FLT     anMicro[ 3 ];

    TopReflectance( oAt, nCosMicro, anMicro );

    FLT     nMost = ( anMicro[ 0 ] > anMicro[ 1 ] ) ? anMicro[ 0 ] : anMicro[ 1 ];

    if ( anMicro[ 2 ] > nMost )
        nMost = anMicro[ 2 ];
    if ( nMost <= 0.0 )
        return oReturn;

    CVector oTwice = oMicro * ( 2.0 * oMicro.Dot( oView ) );
    CVector oReflection = oView - oTwice;
    CRay    oReflect;
    CColor  oReflected;

    oReflect.CreateRay( oReflection, oIntersect, oViewIncident.GetInfluence() * nMost, oViewIncident.GetPixelX(), oViewIncident.GetPixelY() );
    oReflect.InheritSample( oViewIncident, RaySampling::PURPOSE_COAT );
    oReflect.SetT( 1e100 );
    oReflect.SetDepth( oViewIncident.GetDepth() );
    oScene.TraceRay( oReflect, oReflected, pIntersect, CRayCounts::REFLECTION );

    CColor oCoat( oReflected.GetR() * anMicro[ 0 ], oReflected.GetG() * anMicro[ 1 ], oReflected.GetB() * anMicro[ 2 ] );
    const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();

    if ( pPolarizer && oViewIncident.GetDepth() == RayPolarizer::CAMERA_DEPTH )
        oCoat = oCoat * RayPolarizer::Reflection( *pPolarizer, oView, oMicro, nCosMicro, m_bCoat ? oAt.nCoatIOR : oAt.nFilmIOR );

    return oReturn + oCoat;
}

CColor CLayeredMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor  oBlack( 0, 0, 0 );
    CColor  oLt( oLight );

    if ( oLt == oBlack )
        return oBlack;

    BOOL      bGather = oViewIncident.IsGather();
    CMapPoint oInfluenceAt( oIntersect, pIntersect );
    CColor    oBase( 0, 0, 0 );

    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        CMaterial  *pMaterial = m_oBase[ nMaterial ];
        FLT         nInfluence = m_oBase.InfluenceAt( nMaterial, oInfluenceAt );

        if ( nInfluence == 0.0 || ( bGather && ! pMaterial->LitBySky() ) )
            continue;

        CVector oMaterialNormal( oNormal );
        CVector oMaterialToLight( oToLight );
        CVector oPoint( oIntersect );
        CColor  oColor = pMaterial->GetColor( oScene, oViewIncident, oLight, oMaterialToLight, oPoint, oMaterialNormal, pIntersect );

        oBase = oBase + ( oColor * nInfluence );
    }

    SAt     oAt;
    CVector oView( UnitBetween( oIntersect, CVector( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ) ) );
    CVector oToLt( oToLight );
    CVector oFacing( oNormal );

    Settings( oIntersect, pIntersect, oAt );
    oToLt.Normalize();
    oFacing.Normalize();
    if ( oFacing.Dot( oView ) < 0.0 )
        oFacing = oFacing * -1.0;

    FLT nNDotV = oFacing.Dot( oView );
    FLT nNDotL = oFacing.Dot( oToLt );
    FLT anView[ 3 ], anLight[ 3 ];

    TopReflectance( oAt, nNDotV, anView );
    TopReflectance( oAt, nNDotL, anLight );

    FLT anThrough[ 3 ];

    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anThrough[ nChannel ] = ( 1.0 - anView[ nChannel ] ) * ( 1.0 - anLight[ nChannel ] );

    FLT nSheenScale = 1.0;

    if ( m_bSheen )
    {
        FLT nMax = MaxOf( oAt.oSheen );
        FLT nByView = 1.0 - ( nMax * SheenAlbedo( nNDotV, oAt.nSheenRoughness ) );
        FLT nByLight = 1.0 - ( nMax * SheenAlbedo( nNDotL, oAt.nSheenRoughness ) );

        nSheenScale = ( nByView < nByLight ) ? nByView : nByLight;
    }

    CColor oReturn( oBase.GetR() * anThrough[ 0 ] * oAt.oTint.GetR() * nSheenScale,
                    oBase.GetG() * anThrough[ 1 ] * oAt.oTint.GetG() * nSheenScale,
                    oBase.GetB() * anThrough[ 2 ] * oAt.oTint.GetB() * nSheenScale );

    if ( bGather || nNDotL <= 0.0 || nNDotV <= 0.0 )
        return oReturn;

    CVector oHalf = oToLt + oView;

    oHalf.Normalize();

    FLT nNDotH = oFacing.Dot( oHalf );

    if ( m_bSheen )
    {
        FLT nSheen = Sheen( nNDotL, nNDotV, nNDotH, oAt.nSheenRoughness ) * nNDotL;

        oReturn = oReturn + CColor( oLt.GetR() * oAt.oSheen.GetR() * nSheen * anThrough[ 0 ] * oAt.oTint.GetR(),
                                    oLt.GetG() * oAt.oSheen.GetG() * nSheen * anThrough[ 1 ] * oAt.oTint.GetG(),
                                    oLt.GetB() * oAt.oSheen.GetB() * nSheen * anThrough[ 2 ] * oAt.oTint.GetB() );
    }
    if ( m_bHighlight && oAt.nTopWeight > 0.0 && nNDotH > 0.0 )
    {
            // GGX with height-correlated Smith visibility, times pi for
            // Ray's units, with the top interface's reflectance at the half
            // angle.
        double dAlpha = (double)( ( oAt.nRoughness > HIGHLIGHT_ROUGHNESS ) ? oAt.nRoughness : HIGHLIGHT_ROUGHNESS );
        double dA2 = dAlpha * dAlpha;
        double dCosH2 = (double)nNDotH * (double)nNDotH;
        double dDen = ( dCosH2 * ( dA2 - 1.0 ) ) + 1.0;
        double dD = dA2 / ( 3.14159265358979323846 * dDen * dDen );
        double dL = (double)nNDotL, dV = (double)nNDotV;
        double dVis = 0.5 / ( ( dL * sqrt( ( dV * dV * ( 1.0 - dA2 ) ) + dA2 ) ) + ( dV * sqrt( ( dL * dL * ( 1.0 - dA2 ) ) + dA2 ) ) );
        FLT    nSpecular = (FLT)( 3.14159265358979323846 * dD * dVis * dL );
        FLT    anHalf[ 3 ];

        TopReflectance( oAt, oView.Dot( oHalf ), anHalf );

            // Seen through a polarizer: the light the facet reflects to the
            // eye is polarized across the plane through the eye and the
            // half vector.
        const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();

        if ( pPolarizer && oViewIncident.GetDepth() == RayPolarizer::CAMERA_DEPTH )
        {
            CVector oSeen( oView * -1.0 );

            nSpecular *= RayPolarizer::Reflection( *pPolarizer, oSeen, oHalf, oView.Dot( oHalf ), m_bCoat ? oAt.nCoatIOR : oAt.nFilmIOR );
        }
        oReturn = oReturn + CColor( oLt.GetR() * anHalf[ 0 ] * nSpecular,
                                    oLt.GetG() * anHalf[ 1 ] * nSpecular,
                                    oLt.GetB() * anHalf[ 2 ] * nSpecular );
    }
    return oReturn;
}

BOOL CLayeredMaterial::LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal )
{
    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        if ( m_oBase[ nMaterial ]->LitFrom( oViewIncident, oToLight, oIntersect, oNormal ) )
            return TRUE;
    }
    if ( ! m_bSheen && ! ( m_bHighlight && ( m_bCoat || m_bFilm ) ) )
        return FALSE;

        // The sheen and the highlight light only the side the viewer sees,
        // from in front of it, as GetColor works it out.
    CVector oView( UnitBetween( oIntersect, CVector( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ) ) );
    CVector oToLt( oToLight );
    CVector oFacing( oNormal );

    oToLt.Normalize();
    oFacing.Normalize();
    if ( oFacing.Dot( oView ) < 0.0 )
        oFacing = oFacing * -1.0;
    return ( oFacing.Dot( oToLt ) > 0.0 && oFacing.Dot( oView ) > 0.0 ) ? TRUE : FALSE;
}

BOOL CLayeredMaterial::LitBySky( void )
{
    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        if ( m_oBase[ nMaterial ]->LitBySky() )
            return TRUE;
    }
    return FALSE;
}

BOOL CLayeredMaterial::Glows( void )
{
    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        if ( m_oBase[ nMaterial ]->Glows() )
            return TRUE;
    }
    return FALSE;
}

int CLayeredMaterial::LightSamples( void )
{
    int nMost = 0;

    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        int nSamples = m_oBase[ nMaterial ]->LightSamples();

        if ( nSamples > nMost )
            nMost = nSamples;
    }
    return nMost;
}

CColor CLayeredMaterial::GlowEstimate( void )
{
    CColor oSum( 0, 0, 0 );

    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
        oSum = oSum + ( m_oBase[ nMaterial ]->GlowEstimate() * ABS( m_oBase.GetInfluence( nMaterial ) ) );
    return oSum;
}

CColor CLayeredMaterial::AlbedoAt( CVector &oPoint, CObjects *pObject )
{
    CMapPoint oInfluenceAt( oPoint, pObject );
    CColor    oSum( 0, 0, 0 );

    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        CVector oAt( oPoint );

        oSum = oSum + ( m_oBase[ nMaterial ]->AlbedoAt( oAt, pObject ) * m_oBase.InfluenceAt( nMaterial, oInfluenceAt ) );
    }
    return oSum;
}

void CLayeredMaterial::SetColor( CColor &oColor )
{
    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
        m_oBase[ nMaterial ]->SetColor( oColor );
}

void CLayeredMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    if ( m_oBase.GetSize() > 0 )
        m_oBase.ToJson( *oNode.putArray( "base" ) );
    if ( m_bSheen )
    {
        IASLib::CObjectNode *pSheen = oNode.putObject( "sheen" );

        m_oSheenColor.Write( *pSheen, "color" );
        m_nSheenRoughness.Write( *pSheen, "roughness" );
    }
    if ( m_bCoat )
    {
        IASLib::CObjectNode *pCoat = oNode.putObject( "coat" );

        if ( m_nCoatWeight.IsMapped() || m_nCoatWeight != 1.0 )
            m_nCoatWeight.Write( *pCoat, "weight" );
        m_nCoatIOR.Write( *pCoat, "ior" );
        if ( m_nCoatRoughness.IsMapped() || m_nCoatRoughness > 0.0 )
            m_nCoatRoughness.Write( *pCoat, "roughness" );
        if ( m_bCoatTinted )
            m_oCoatTint.Write( *pCoat, "tint" );
        if ( ! m_bHighlight )
            RayJson::PutBool( *pCoat, "highlight", FALSE );
    }
    if ( m_bFilm )
    {
        IASLib::CObjectNode *pFilm = oNode.putObject( "film" );

        if ( m_nFilmWeight.IsMapped() || m_nFilmWeight != 1.0 )
            m_nFilmWeight.Write( *pFilm, "weight" );
        m_nFilmThickness.Write( *pFilm, "thickness" );
        m_nFilmIOR.Write( *pFilm, "ior" );
        if ( m_bFilmOverGiven )
            m_nFilmOver.Write( *pFilm, "over" );
        if ( ! m_bCoat && ! m_bHighlight )
            RayJson::PutBool( *pFilm, "highlight", FALSE );
    }
}

namespace
{
        // A constant setting's range, checked as FromJson reads it.
    BOOL InRange( const CScalarMap &oMap, FLT nMin, FLT nMax, const char *strMessage )
    {
        if ( ! oMap.IsMapped() && ( oMap.Get() < nMin || oMap.Get() > nMax ) )
            return RayJson::Fail( strMessage );
        return TRUE;
    }
}

BOOL CLayeredMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "base", "coat", "sheen", "film", NULL };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) || ! m_oBase.FromJson( oNode, "base" ) )
        return FALSE;

    const IASLib::CJsonNode *pCoat = oNode.get( "coat" );
    const IASLib::CJsonNode *pSheen = oNode.get( "sheen" );
    const IASLib::CJsonNode *pFilm = oNode.get( "film" );

    if ( pCoat )
    {
        static const char *const astrCoat[] = { "weight", "ior", "roughness", "tint", "highlight", NULL };
        RayJson::CWhere          oWhere( "coat" );

        if ( ! pCoat->isObject() )
            return RayJson::Fail( "must be an object" );
        if ( ! RayJson::OnlyFields( *pCoat, astrCoat ) ||
             ! m_nCoatWeight.Read( *pCoat, "weight", FALSE ) ||
             ! m_nCoatIOR.Read( *pCoat, "ior", FALSE ) ||
             ! m_nCoatRoughness.Read( *pCoat, "roughness", FALSE ) ||
             ! m_oCoatTint.Read( *pCoat, "tint", FALSE ) ||
             ! RayJson::GetBool( *pCoat, "highlight", m_bHighlight, FALSE ) ||
             ! InRange( m_nCoatWeight, 0.0, 1.0, "weight must be between 0 and 1" ) ||
             ! InRange( m_nCoatIOR, 1.0, 5.0, "ior must be between 1 and 5" ) ||
             ! InRange( m_nCoatRoughness, 0.0, 1.0, "roughness must be between 0 and 1" ) )
            return FALSE;
        m_bCoatTinted = pCoat->get( "tint" ) ? TRUE : FALSE;
        m_bCoat = TRUE;
    }
    if ( pSheen )
    {
        static const char *const astrSheen[] = { "color", "roughness", NULL };
        RayJson::CWhere          oWhere( "sheen" );

        if ( ! pSheen->isObject() )
            return RayJson::Fail( "must be an object" );
        if ( ! RayJson::OnlyFields( *pSheen, astrSheen ) ||
             ! m_oSheenColor.Read( *pSheen, "color", FALSE ) ||
             ! m_nSheenRoughness.Read( *pSheen, "roughness", FALSE ) ||
             ! InRange( m_nSheenRoughness, 0.0, 1.0, "roughness must be between 0 and 1" ) )
            return FALSE;
        m_bSheen = TRUE;
    }
    if ( pFilm )
    {
        static const char *const astrFilm[] = { "weight", "thickness", "ior", "over", "highlight", NULL };
        RayJson::CWhere          oWhere( "film" );

        if ( ! pFilm->isObject() )
            return RayJson::Fail( "must be an object" );
        if ( ! RayJson::OnlyFields( *pFilm, astrFilm ) ||
             ! m_nFilmWeight.Read( *pFilm, "weight", FALSE ) ||
             ! m_nFilmThickness.Read( *pFilm, "thickness", FALSE ) ||
             ! m_nFilmIOR.Read( *pFilm, "ior", FALSE ) ||
             ! m_nFilmOver.Read( *pFilm, "over", FALSE ) ||
             ! InRange( m_nFilmWeight, 0.0, 1.0, "weight must be between 0 and 1" ) ||
             ! InRange( m_nFilmThickness, 0.0, 5000.0, "thickness must be between 0 and 5000 nanometers" ) ||
             ! InRange( m_nFilmIOR, 1.0, 5.0, "ior must be between 1 and 5" ) ||
             ! InRange( m_nFilmOver, 1.0, 5.0, "over must be between 1 and 5" ) )
            return FALSE;
        m_bFilmOverGiven = pFilm->get( "over" ) ? TRUE : FALSE;
        if ( pCoat && ( m_bFilmOverGiven || pFilm->get( "highlight" ) ) )
            return RayJson::Fail( "a film on a coat lies on the coat's ior and shares its highlight: give \"over\" and \"highlight\" only without a coat" );
        if ( ! pCoat && ! RayJson::GetBool( *pFilm, "highlight", m_bHighlight, FALSE ) )
            return FALSE;
        m_bFilm = TRUE;
    }
    return TRUE;
}
