/*************************************************************************
*   CLayeredMaterial                                                     *
*                                                                        *
*   See LayeredMaterial.h.                                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
    #include "Globals.h"

#include "LayeredMaterial.h"
#include "SharedBridge.h"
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

        // The unit vector from oFrom to oTo.
    CVector UnitBetween( const CVector &oFrom, const CVector &oTo )
    {
        CVector oA( oFrom );
        CVector oB( oTo );
        CVector oDelta( oB.GetX() - oA.GetX(), oB.GetY() - oA.GetY(), oB.GetZ() - oA.GetZ() );

        oDelta.Normalize();
        return oDelta;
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
    return RayShared::LayerReflectance<FLT>( nCos, nIOR );
}

FLT CLayeredMaterial::FilmReflectance( FLT nCos, FLT nFilm, FLT nThickness, FLT nOver, FLT nWavelength )
{
    return RayShared::FilmReflectance<FLT>( nCos, nFilm, nThickness, nOver, nWavelength );
}

namespace
{
        // The film's wavelengths, evenly across the visible range, and each
        // one's weights.
    struct SFilmTable
    {
        FLT anWavelengths[ RayShared::FILM_WAVELENGTHS ];
        FLT anWeights[ RayShared::FILM_WAVELENGTHS * 3 ];

        SFilmTable( void )
        {
            FLT nStep = ( RaySpectrum::LONGEST - RaySpectrum::SHORTEST ) / (FLT)RayShared::FILM_WAVELENGTHS;

            for ( int nAt = 0; nAt < RayShared::FILM_WAVELENGTHS; nAt++ )
            {
                anWavelengths[ nAt ] = RaySpectrum::SHORTEST + ( ( (FLT)nAt + 0.5 ) * nStep );
                RaySpectrum::Weights( anWavelengths[ nAt ], &anWeights[ nAt * 3 ] );
            }
        }
    };

    const SFilmTable &FilmTable( void )
    {
        static const SFilmTable s_oTable;

        return s_oTable;
    }

        // The sheen's directional albedo, integrated once over the
        // hemisphere for a grid of view cosines and roughnesses.
    struct SSheenTable
    {
        FLT anE[ RayShared::SHEEN_COSINES * RayShared::SHEEN_ROUGHNESSES ];

        SSheenTable( void )
        {
            enum { COSINES = RayShared::SHEEN_COSINES, ROUGHNESSES = RayShared::SHEEN_ROUGHNESSES, STEPS = 96 };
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
                            double dF = CLayeredMaterial::Sheen( (FLT)dCosL, (FLT)dCosV, (FLT)dCosH, nRough ) / dPi;

                            dSum += dF * dCosL * dSinL * ( 0.5 * dPi / STEPS ) * ( 2.0 * dPi / STEPS );
                        }
                    }
                    anE[ nC * ROUGHNESSES + nR ] = Clamp01( (FLT)dSum );
                }
            }
        }
    };
}

const FLT *CLayeredMaterial::FilmWavelengths( void )
{
    return FilmTable().anWavelengths;
}

const FLT *CLayeredMaterial::FilmWeights( void )
{
    return FilmTable().anWeights;
}

const FLT *CLayeredMaterial::SheenTable( void )
{
    static const SSheenTable s_oTable;

    return s_oTable.anE;
}

void CLayeredMaterial::FilmColor( FLT nCos, FLT nFilm, FLT nThickness, FLT nOver, FLT anRGB[ 3 ] )
{
    RayShared::FilmColor<FLT, FLT>( nCos, nFilm, nThickness, nOver, FilmWavelengths(), FilmWeights(), anRGB );
}

FLT CLayeredMaterial::Sheen( FLT nNDotL, FLT nNDotV, FLT nNDotH, FLT nRoughness )
{
    return RayShared::SheenLobe<FLT>( nNDotL, nNDotV, nNDotH, nRoughness );
}

FLT CLayeredMaterial::SheenAlbedo( FLT nCos, FLT nRoughness )
{
    return RayShared::SheenAlbedo<FLT, FLT>( SheenTable(), nCos, nRoughness );
}

void CLayeredMaterial::Settings( CVector &oIntersect, CObjects *pIntersect, SAt &oAt )
{
    CMapPoint oMap( oIntersect, pIntersect );

    oAt.bCoat = m_bCoat ? 1 : 0;
    oAt.nTopWeight = 0.0;
    oAt.nCoatIOR = 1.0;
    oAt.nRoughness = 0.0;
    oAt.bFilm = m_bFilm ? 1 : 0;
    oAt.nFilmWeight = 0.0;
    oAt.nThickness = 0.0;
    oAt.nFilmIOR = 1.0;
    oAt.nOver = 1.0;
    oAt.oTint = RayShared::Color<FLT>( 1.0, 1.0, 1.0 );
    oAt.oSheen = RayShared::Color<FLT>( 0.0, 0.0, 0.0 );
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

            oAt.oTint = RayShared::Color<FLT>( ( 1.0 - nWeight ) + ( nWeight * oTint.GetR() ),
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

        oAt.oSheen = RayBridge::Col( oSheen );
        oAt.nSheenRoughness = m_nSheenRoughness.At( oMap );
    }
}

void CLayeredMaterial::TopReflectance( const SAt &oAt, FLT nCos, FLT anR[ 3 ] )
{
    RayShared::TopReflectance<FLT, FLT>( oAt, nCos, FilmWavelengths(), FilmWeights(), anR );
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
        nSheenScale = 1.0 - ( RayShared::LayerMaxOf<FLT>( oAt.oSheen ) * SheenAlbedo( nCosView, oAt.nSheenRoughness ) );
    oReturn.Set( oBase.GetR() * ( 1.0 - anView[ 0 ] ) * oAt.oTint.r * nSheenScale,
                 oBase.GetG() * ( 1.0 - anView[ 1 ] ) * oAt.oTint.g * nSheenScale,
                 oBase.GetB() * ( 1.0 - anView[ 2 ] ) * oAt.oTint.b * nSheenScale );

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

    Settings( oIntersect, pIntersect, oAt );

        // The layers over it (the shared code's, SharedLayers.h, as the GPU's).
    const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();
    BOOL    bPolarize = ( pPolarizer && oViewIncident.GetDepth() == RayPolarizer::CAMERA_DEPTH ) ? TRUE : FALSE;
    FLT     nPolarIOR = m_bCoat ? oAt.nCoatIOR : oAt.nFilmIOR;

    return RayBridge::Color( RayShared::LayerLit<FLT, FLT>( oAt, RayBridge::Col( oBase ), RayBridge::Col( oLt ),
                                                            RayBridge::Vec( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ),
                                                            RayBridge::Vec( oToLight ), RayBridge::Vec( oIntersect ), RayBridge::Vec( oNormal ),
                                                            m_bSheen ? true : false, m_bHighlight ? true : false, bGather ? true : false,
                                                            FilmWavelengths(), FilmWeights(), SheenTable(),
                                                            [ & ]( const RayBridge::SVec &oView, const RayBridge::SVec &oHalf )
                                                            {
                                                                if ( ! bPolarize )
                                                                    return (FLT)1.0;

                                                                CVector oViewed( RayBridge::Vector( oView ) );
                                                                CVector oSeen( oViewed * -1.0 );
                                                                CVector oHalfway( RayBridge::Vector( oHalf ) );

                                                                return RayPolarizer::Reflection( *pPolarizer, oSeen, oHalfway, oViewed.Dot( oHalfway ),
                                                                                                 nPolarIOR );
                                                            } ) );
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
