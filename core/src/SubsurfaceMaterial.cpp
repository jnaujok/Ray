#include "Globals.h"

#include "SubsurfaceMaterial.h"

#include "DiffuseMaterial.h"
#include "Maps.h"
#include "MaterialList.h"
#include "Objects.h"
#include "Rays.h"
#include "Sampling.h"
#include "Scene.h"
#include "SceneJson.h"

#include <cmath>

IMPLEMENT_MATERIAL( CSubsurfaceMaterial, Subsurface Material, "subsurface" );

    // The most probes a shaded point may send, and the most times one probe
    // may meet its object.
#define MAXIMUM_SUBSURFACE_SAMPLES  256
#define MAXIMUM_PROBE_HITS          4

namespace RaySubsurface
{
    static thread_local const CRay *s_pProbe = NULL;

    BOOL Probing( const CRay &oRay )
    {
        return ( s_pProbe == &oRay ) ? TRUE : FALSE;
    }

    BOOL AnyProbe( void )
    {
        return s_pProbe ? TRUE : FALSE;
    }

    CMaterialList &White( void )
    {
        struct SWhite
        {
                // The list doesn't own its material: the material is kept here.
            CDiffuseMaterial    oWhite;
            CMaterialList       oList;

            SWhite( void ) : oList( 1 )
            {
                CColor oColor( 1.0, 1.0, 1.0 );

                oWhite.SetColor( oColor );
                oList.Add( &oWhite, 1.0 );
            }
        };
        static thread_local SWhite s_oWhite;

        return s_oWhite.oList;
    }

    CProbe::CProbe( const CRay *pRay ) : m_pPrevious( s_pProbe )
    {
        s_pProbe = pRay;
    }

    CProbe::~CProbe( void )
    {
        s_pProbe = m_pPrevious;
    }
}

CSubsurfaceMaterial::CSubsurfaceMaterial( void ) :
m_oColor( 0.8, 0.8, 0.8 ),
m_oRadius( 0.2, 0.1, 0.05 ),
m_nSamples( 8 )
{
}

FLT CSubsurfaceMaterial::Profile( FLT nR, FLT nD )
{
    if ( ! ( nR > 0.0 ) || ! ( nD > 0.0 ) )
        return 0.0;
    return (FLT)( ( exp( (double)( -nR / nD ) ) + exp( (double)( -nR / ( 3.0 * nD ) ) ) ) / ( 8.0 * PI * nD * nR ) );
}

FLT CSubsurfaceMaterial::ProfileChance( FLT nR, FLT nD )
{
    if ( ! ( nR >= 0.0 ) || ! ( nD > 0.0 ) )
        return 0.0;
    return (FLT)( ( exp( (double)( -nR / nD ) ) + exp( (double)( -nR / ( 3.0 * nD ) ) ) ) / ( 4.0 * nD ) );
}

FLT CSubsurfaceMaterial::SampleProfile( FLT nU, FLT nD )
{
        // The profile's chance is a quarter an exponential of scale d and
        // three quarters one of scale 3d: pick one, then draw from it.
    if ( nU < 0.25 )
        return (FLT)( -nD * log( 1.0 - (double)( nU * 4.0 ) ) );
    return (FLT)( -3.0 * nD * log( 1.0 - (double)( ( nU - 0.25 ) / 0.75 ) ) );
}

CColor CSubsurfaceMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    (void)oScene; (void)oViewIncident; (void)oLight; (void)oToLight; (void)oIntersect; (void)oNormal; (void)pIntersect;
        // Its light comes through the probes (the GetColor without a light).
    return CColor( 0, 0, 0 );
}

namespace
{
        // The chance of a probe along one of the three axes finding a point
        // at offset oOff from the shaded point whose normal is oAt, per unit
        // of surface there, the probes' distances drawn for each color in
        // turn.
    FLT ProbeChance( const CVector &oOff, const CVector &oAt, const CVector *aoAxes, const FLT *anD )
    {
        static const FLT anAxis[ 3 ] = { 0.75, 0.125, 0.125 };
        FLT              nChance = 0.0;
        CVector          oOffset( oOff );
        CVector          oNormalAt( oAt );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            CVector oAxis( aoAxes[ nAxis ] );
            FLT     nAlong = oOffset.Dot( oAxis );
            FLT     nAcross = (FLT)sqrt( (double)(std::max)( (FLT)0.0, (FLT)( oOffset.Dot( oOffset ) - ( nAlong * nAlong ) ) ) );
            FLT     nFacing = ABS( oNormalAt.Dot( oAxis ) );
            FLT     nDisc = 0.0;

            if ( nAcross < 1e-12 )
                nAcross = 1e-12;
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                nDisc += CSubsurfaceMaterial::ProfileChance( nAcross, anD[ nChannel ] ) / 3.0;
            nChance += anAxis[ nAxis ] * nFacing * nDisc / ( 2.0 * PI * nAcross );
        }
        return nChance;
    }
}

CColor CSubsurfaceMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
        // A probe's point is lit as a white matte surface, with nothing
        // probing again from inside it.
    if ( RaySubsurface::AnyProbe() || pIntersect == NULL || m_nSamples < 3 )
        return CColor( 0, 0, 0 );

    CObjects   *pWhole = pIntersect->ShadedWhole();
    CMapPoint   oAt( oIntersect, pIntersect );
    CColor      oAlbedo = ColorAt( m_oColor, oIntersect, pIntersect );
    CColor      oSpread = m_oRadius.At( oAt );
    FLT         anD[ 3 ] = { (std::max)( oSpread.GetR(), (FLT)1e-9 ), (std::max)( oSpread.GetG(), (FLT)1e-9 ),
                             (std::max)( oSpread.GetB(), (FLT)1e-9 ) };
    FLT         nMost = (std::max)( anD[ 0 ], (std::max)( anD[ 1 ], anD[ 2 ] ) );
        // Past 16 d the profile has given all but a thousandth of its light.
    FLT         nReach = 16.0 * nMost;
    CVector     oUp( oNormal );
    CVector     oFrom( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() );
    CVector     oView( oIntersect - oFrom );

    if ( ! ( oUp.Magnitude() > 0.0 ) )
        return CColor( 0, 0, 0 );
    oUp.Normalize();
    if ( oUp.Dot( oView ) > 0.0 )
        oUp = oUp * -1.0;

    CVector     aoAxes[ 3 ];

    aoAxes[ 0 ] = oUp;
    RaySampling::Basis( oUp, aoAxes[ 1 ], aoAxes[ 2 ] );

    FLT         nScale = 1.0 + ABS( oIntersect.GetX() ) + ABS( oIntersect.GetY() ) + ABS( oIntersect.GetZ() );
    FLT         nStep = (std::max)( (FLT)( 1e-7 * nScale ), (FLT)( 1e-4 * nReach ) );
    double      adSum[ 3 ] = { 0.0, 0.0, 0.0 };
    int         nFirstAxis = 0;
    int         nFirstChannel = 0;

    for ( int nSample = 0; nSample < m_nSamples; nSample++ )
    {
        FLT     nU;
        FLT     nV;
        FLT     nPick;
        FLT     nWhich;

        oViewIncident.SamplePoint( RaySampling::PURPOSE_SUBSURFACE + ( 2 * (uint64_t)nSample ), nU, nV );
        oViewIncident.SamplePoint( RaySampling::PURPOSE_SUBSURFACE + ( 2 * (uint64_t)nSample ) + 1, nPick, nWhich );

            // The axis (the normal three times in four), and the color whose
            // profile the distance is drawn from: taken in turn from a
            // starting place the first probe draws, so a point's probes
            // share them out evenly.
        static const int anAxes[ 8 ] = { 0, 0, 0, 1, 0, 0, 0, 2 };

        if ( nSample == 0 )
        {
            nFirstAxis = (std::min)( 7, (int)( nPick * 8.0 ) );
            nFirstChannel = (std::min)( 2, (int)( nWhich * 3.0 ) );
        }

        int     nAxis = anAxes[ ( nFirstAxis + nSample ) % 8 ];
        int     nChannel = ( nFirstChannel + nSample ) % 3;
        FLT     nR = SampleProfile( nU, anD[ nChannel ] );

        if ( ! ( nR < nReach ) )
            continue;

        CVector oAxis( aoAxes[ nAxis ] );
        CVector oFirst( aoAxes[ ( nAxis + 1 ) % 3 ] );
        CVector oSecond( aoAxes[ ( nAxis + 2 ) % 3 ] );
        FLT     nTurn = 2.0 * PI * nV;
        CVector oAcross1( oFirst * ( nR * (FLT)cos( (double)nTurn ) ) );
        CVector oAcross2( oSecond * ( nR * (FLT)sin( (double)nTurn ) ) );
        CVector oAcross( oAcross1 + oAcross2 );
        FLT     nHalf = (FLT)sqrt( (double)( ( nReach * nReach ) - ( nR * nR ) ) );
        CVector oAbove( oAxis * nHalf );
        CVector oOnDisc( oIntersect + oAcross );
        CVector oStart( oOnDisc + oAbove );
        CVector oDown( oAxis * -1.0 );

            // Every point along the probe where it meets the object.
        CVector aoHits[ MAXIMUM_PROBE_HITS ];
        int     nHits = 0;
        CVector oProbeFrom( oStart );
        FLT     nLeft = 2.0 * nHalf;

        while ( nHits < MAXIMUM_PROBE_HITS && nLeft > nStep )
        {
            CRay    oProbe;
            CVector oReach( oDown * nLeft );
            CVector oHit;

            oProbe.CreateRay( oReach, oProbeFrom, oViewIncident.GetInfluence(), oViewIncident.GetPixelX(), oViewIncident.GetPixelY() );
            CScene::CountRay( CRayCounts::SUBSURFACE );
            if ( ! pWhole->Intersect( oProbe, oHit ) )
                break;

            CVector oGone( oHit - oProbeFrom );
            FLT     nGone = oGone.Magnitude();

            aoHits[ nHits++ ] = oHit;
            nLeft -= nGone + nStep;

            CVector oPast( oDown * nStep );

            oProbeFrom = oHit + oPast;
        }
        if ( nHits == 0 )
            continue;

            // Each of them, lit where it is.
        for ( int nChosen = 0; nChosen < nHits; nChosen++ )
        {
            CVector oPoint( aoHits[ nChosen ] );

                // Its normal, from a ray that meets it.
            CVector oBefore( oDown * ( -2.0 * nStep ) );
            CVector oNear( oPoint + oBefore );
            CVector oShort( oDown * ( 4.0 * nStep ) );
            CRay    oLook;
            CVector oLooked;

            oLook.CreateRay( oShort, oNear, oViewIncident.GetInfluence(), oViewIncident.GetPixelX(), oViewIncident.GetPixelY() );
            CScene::CountRay( CRayCounts::SUBSURFACE );
            if ( ! pWhole->Intersect( oLook, oLooked ) )
                continue;

            CVector oThere;
            BOOL    bNormal;

            {
                CShadingRay oShading( oLook );

                bNormal = pWhole->SurfaceNormal( oLooked, oThere );
            }
            if ( ! bNormal || ! ( oThere.Magnitude() > 0.0 ) )
                oThere = oAxis;
            oThere.Normalize();

                // Lit from outside: a probe that reached the point from inside
                // the object looks again from the other side.
            CRay    oBack;
            CRay   *pSeen = &oLook;
            CVector oSeenAt( oLooked );

            if ( bNormal && oThere.Dot( oDown ) > 0.0 )
            {
                CVector oBeyond( oDown * ( 2.0 * nStep ) );
                CVector oOutside( oPoint + oBeyond );
                CVector oUpShort( oDown * ( -4.0 * nStep ) );

                oBack.CreateRay( oUpShort, oOutside, oViewIncident.GetInfluence(), oViewIncident.GetPixelX(), oViewIncident.GetPixelY() );
                CScene::CountRay( CRayCounts::SUBSURFACE );
                if ( ! pWhole->Intersect( oBack, oSeenAt ) )
                    continue;
                pSeen = &oBack;
            }

            CVector oOff( oSeenAt - oIntersect );
            FLT     nDistance = oOff.Magnitude();
            FLT     nChance = ProbeChance( oOff, oThere, aoAxes, anD );

            if ( ! ( nChance > 0.0 ) )
                continue;

            pSeen->InheritSample( oViewIncident, RaySampling::PURPOSE_SUBSURFACE + ( 2 * (uint64_t)nSample ) + ( (uint64_t)( nChosen + 1 ) << 32 ) );
            pSeen->CopySampleIndex( oViewIncident );
            pSeen->SetDepth( oViewIncident.GetDepth() + 1 );
            pSeen->SetGather( oViewIncident.GetBounce() + 1 );

            CColor  oIrradiance;

            {
                RaySubsurface::CProbe   oProbing( pSeen );
                CShadingRay             oShading( *pSeen );

                oIrradiance = pWhole->Shade( oScene, *pSeen, oSeenAt );
            }

            adSum[ 0 ] += (double)( oIrradiance.GetR() * Profile( nDistance, anD[ 0 ] ) / nChance );
            adSum[ 1 ] += (double)( oIrradiance.GetG() * Profile( nDistance, anD[ 1 ] ) / nChance );
            adSum[ 2 ] += (double)( oIrradiance.GetB() * Profile( nDistance, anD[ 2 ] ) / nChance );
        }
    }

    return CColor( oAlbedo.GetR() * (FLT)( adSum[ 0 ] / m_nSamples ), oAlbedo.GetG() * (FLT)( adSum[ 1 ] / m_nSamples ),
                   oAlbedo.GetB() * (FLT)( adSum[ 2 ] / m_nSamples ) );
}

void CSubsurfaceMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    m_oColor.Write( oNode, "color" );
    m_oRadius.Write( oNode, "radius" );
    oNode.put( "samples", m_nSamples );
}

BOOL CSubsurfaceMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "texture", "color", "radius", "samples", NULL };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! m_oColor.Read( oNode, "color", FALSE ) ||
         ! m_oRadius.Read( oNode, "radius", FALSE ) ||
         ! RayJson::GetInt( oNode, "samples", m_nSamples, 3, MAXIMUM_SUBSURFACE_SAMPLES, FALSE ) )
        return FALSE;
    if ( ! m_oRadius.IsMapped() )
    {
        CColor oRadius( m_oRadius.Get() );

        if ( ! ( oRadius.GetR() > 0.0 ) || ! ( oRadius.GetG() > 0.0 ) || ! ( oRadius.GetB() > 0.0 ) ||
             oRadius.GetR() > 1e6 || oRadius.GetG() > 1e6 || oRadius.GetB() > 1e6 )
            return RayJson::Fail( "radius must be more than 0 and at most 1000000 for each color" );
    }
    return TRUE;
}
