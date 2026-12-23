#include "Globals.h"

#include "Photons.h"

#include "Lens.h"
#include "Light.h"
#include "Maps.h"
#include "Material.h"
#include "MaterialList.h"
#include "MetalMaterial.h"
#include "Objects.h"
#include "Parallel.h"
#include "Rays.h"
#include "RaySettings.h"
#include "Sampling.h"
#include "Scene.h"
#include "TransparentMaterial.h"

#include <algorithm>
#include <cmath>

    // How far past a surface a photon starts again, as glass's own rays do.
#define PHOTON_STEP     0.01

uint64_t CPhotonMap::CellKey( int64_t nX, int64_t nY, int64_t nZ ) const
{
        // 21 bits a coordinate, offset so negative cells fit.
    const int64_t nOffset = (int64_t)1 << 20;
    uint64_t      nKeyX = (uint64_t)( ( nX + nOffset ) & 0x1FFFFF );
    uint64_t      nKeyY = (uint64_t)( ( nY + nOffset ) & 0x1FFFFF );
    uint64_t      nKeyZ = (uint64_t)( ( nZ + nOffset ) & 0x1FFFFF );

    return ( nKeyX << 42 ) | ( nKeyY << 21 ) | nKeyZ;
}

int64_t CPhotonMap::CellOf( FLT nValue ) const
{
    return (int64_t)floor( (double)( nValue / m_nRadius ) );
}

void CPhotonMap::Build( std::vector<SPhoton> &aoPhotons, FLT nRadius )
{
    m_nRadius = nRadius;
    m_oCells.clear();

    std::vector<std::pair<uint64_t, uint32_t>> aoKeys;

    aoKeys.reserve( aoPhotons.size() );
    for ( size_t nIndex = 0; nIndex < aoPhotons.size(); nIndex++ )
    {
        const SPhoton &oPhoton = aoPhotons[ nIndex ];

        aoKeys.push_back( std::make_pair( CellKey( CellOf( oPhoton.anAt[ 0 ] ), CellOf( oPhoton.anAt[ 1 ] ), CellOf( oPhoton.anAt[ 2 ] ) ),
                                          (uint32_t)nIndex ) );
    }
        // By cell, and within a cell in the order they were sent: the same
        // map every time.
    std::sort( aoKeys.begin(), aoKeys.end() );
    m_aoPhotons.clear();
    m_aoPhotons.reserve( aoKeys.size() );
    for ( size_t nIndex = 0; nIndex < aoKeys.size(); nIndex++ )
    {
        if ( nIndex == 0 || aoKeys[ nIndex ].first != aoKeys[ nIndex - 1 ].first )
            m_oCells[ aoKeys[ nIndex ].first ] = std::make_pair( (uint32_t)nIndex, (uint32_t)0 );
        m_oCells[ aoKeys[ nIndex ].first ].second++;
        m_aoPhotons.push_back( aoPhotons[ aoKeys[ nIndex ].second ] );
    }
    aoPhotons.clear();
}

CColor CPhotonMap::Irradiance( const CVector &oPoint, const CVector &oNormal, const CVector &oView ) const
{
    if ( m_aoPhotons.empty() )
        return CColor( 0, 0, 0 );

    CVector oAt( oPoint );
    CVector oFacing( oNormal );
    CVector oWay( oView );
    FLT     nLength = oFacing.Magnitude();

    if ( ! ( nLength > 0.0 ) )
        return CColor( 0, 0, 0 );
    oFacing = oFacing * ( 1.0 / nLength );
        // The side the eye sees.
    if ( oFacing.Dot( oWay ) > 0.0 )
        oFacing = oFacing * -1.0;

    double  adAt[ 3 ] = { (double)oAt.GetX(), (double)oAt.GetY(), (double)oAt.GetZ() };
    double  adFacing[ 3 ] = { (double)oFacing.GetX(), (double)oFacing.GetY(), (double)oFacing.GetZ() };
    double  dRadius = (double)m_nRadius;
    double  adSum[ 3 ] = { 0.0, 0.0, 0.0 };
    int64_t anCell[ 3 ] = { CellOf( oAt.GetX() ), CellOf( oAt.GetY() ), CellOf( oAt.GetZ() ) };

        // A cell whose nearest corner is past the radius, or that lies wholly
        // in front of the surface or behind it, holds nothing that counts
        // (1.1.6): with a hair of room, it isn't looked up. Its center and
        // half its size, from oAt:
    double  dHalf = 0.5 * dRadius;
    double  dSlab = ( 0.25 * dRadius ) + ( dHalf * ( fabs( adFacing[ 0 ] ) + fabs( adFacing[ 1 ] ) + fabs( adFacing[ 2 ] ) ) );
    double  adCenter[ 3 ][ 3 ];
    double  adNearest[ 3 ][ 3 ];

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        for ( int nStep = 0; nStep < 3; nStep++ )
        {
            double dCenter = ( ( (double)( anCell[ nAxis ] + nStep - 1 ) + 0.5 ) * dRadius ) - adAt[ nAxis ];
            double dAway = (std::max)( fabs( dCenter ) - dHalf, 0.0 );

            adCenter[ nAxis ][ nStep ] = dCenter;
            adNearest[ nAxis ][ nStep ] = dAway * dAway;
        }
    }

    double  dRoom = 1e-9 * ( dRadius + fabs( adAt[ 0 ] ) + fabs( adAt[ 1 ] ) + fabs( adAt[ 2 ] ) );
    double  dFar = ( dRadius + dRoom ) * ( dRadius + dRoom );

    dSlab += dRoom;
    for ( int64_t nX = anCell[ 0 ] - 1; nX <= anCell[ 0 ] + 1; nX++ )
    {
        int     nStepX = (int)( nX - anCell[ 0 ] ) + 1;

        for ( int64_t nY = anCell[ 1 ] - 1; nY <= anCell[ 1 ] + 1; nY++ )
        {
            int     nStepY = (int)( nY - anCell[ 1 ] ) + 1;
            double  dNear = adNearest[ 0 ][ nStepX ] + adNearest[ 1 ][ nStepY ];
            double  dCenterAcross = ( adCenter[ 0 ][ nStepX ] * adFacing[ 0 ] ) + ( adCenter[ 1 ][ nStepY ] * adFacing[ 1 ] );

            for ( int64_t nZ = anCell[ 2 ] - 1; nZ <= anCell[ 2 ] + 1; nZ++ )
            {
                int     nStepZ = (int)( nZ - anCell[ 2 ] ) + 1;

                if ( dNear + adNearest[ 2 ][ nStepZ ] > dFar ||
                     fabs( dCenterAcross + ( adCenter[ 2 ][ nStepZ ] * adFacing[ 2 ] ) ) > dSlab )
                    continue;

                auto oFound = m_oCells.find( CellKey( nX, nY, nZ ) );

                if ( oFound == m_oCells.end() )
                    continue;
                for ( uint32_t nIndex = 0; nIndex < oFound->second.second; nIndex++ )
                {
                    const SPhoton &oPhoton = m_aoPhotons[ oFound->second.first + nIndex ];
                    double         adOff[ 3 ];
                    double         dSquared = 0.0;
                    double         dAcross = 0.0;
                    double         dArrives = 0.0;

                    for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    {
                        adOff[ nAxis ] = (double)oPhoton.anAt[ nAxis ] - adAt[ nAxis ];
                        dSquared += adOff[ nAxis ] * adOff[ nAxis ];
                        dAcross += adOff[ nAxis ] * adFacing[ nAxis ];
                        dArrives += (double)oPhoton.anWay[ nAxis ] * adFacing[ nAxis ];
                    }
                        // Within the radius, on this surface (not one just
                        // behind it), and arriving on the side the eye sees.
                    if ( dSquared >= dRadius * dRadius || ABS( dAcross ) > 0.25 * dRadius || dArrives >= 0.0 )
                        continue;

                    double dWeight = 1.0 - ( sqrt( dSquared ) / dRadius );

                    for ( int nChannel = 0; nChannel < 3; nChannel++ )
                        adSum[ nChannel ] += (double)oPhoton.anPower[ nChannel ] * dWeight;
                }
            }
        }
    }

        // A cone filter's weights over a disc of the radius add up to a
        // third of its area.
    double dArea = PI * dRadius * dRadius / 3.0;

    return CColor( (FLT)( adSum[ 0 ] / dArea ), (FLT)( adSum[ 1 ] / dArea ), (FLT)( adSum[ 2 ] / dArea ) );
}

namespace RayPhotons
{
    static thread_local SPath *s_pArmed = NULL;

    SPath *Armed( void )
    {
        return s_pArmed;
    }

    CArm::CArm( SPath *pPath ) : m_pPrevious( s_pArmed )
    {
        s_pArmed = pPath;
    }

    CArm::~CArm( void )
    {
        s_pArmed = m_pPrevious;
    }

    FLT Next( SPath &oPath )
    {
            // SplitMix64.
        uint64_t nZ = ( oPath.nRandom += 0x9E3779B97F4A7C15ULL );

        nZ = ( nZ ^ ( nZ >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
        nZ = ( nZ ^ ( nZ >> 27 ) ) * 0x94D049BB133111EBULL;
        nZ ^= ( nZ >> 31 );
        return (FLT)( (double)( nZ >> 11 ) * ( 1.0 / 9007199254740992.0 ) );
    }

    static FLT Brightness( const CColor &oColor )
    {
        CColor oCopy( oColor );

        return ( 0.2126 * oCopy.GetR() ) + ( 0.7152 * oCopy.GetG() ) + ( 0.0722 * oCopy.GetB() );
    }

    void Scatter( SPath &oPath, CObjects *pObject, CRay &oRay, CVector &oIntersect, CVector &oNormal, CMaterialList &oMaterials,
                  CMapPoint &oInfluenceAt )
    {
        oPath.bGoesOn = FALSE;

        CVector oWay( oRay.GetI(), oRay.GetJ(), oRay.GetK() );
        FLT     nWay = oWay.Magnitude();
        CVector oUp( oNormal );
        FLT     nUp = oUp.Magnitude();

        if ( ! ( nWay > 0.0 ) || ! ( nUp > 0.0 ) )
            return;
        oWay = oWay * ( 1.0 / nWay );
        oUp = oUp * ( 1.0 / nUp );

            // Glass it went through takes its share on the way out.
        if ( oPath.bInGlass && oPath.nAbsorbDistance > 0.0 )
        {
            CVector oCrossed( oIntersect - oPath.oEntered );
            FLT     nShare = oCrossed.Magnitude() / oPath.nAbsorbDistance;
            CColor  oLeft( oPath.oAbsorb );

            oPath.oPower = CColor( oPath.oPower.GetR() * (FLT)pow( (double)(std::max)( oLeft.GetR(), (FLT)1e-12 ), (double)nShare ),
                                   oPath.oPower.GetG() * (FLT)pow( (double)(std::max)( oLeft.GetG(), (FLT)1e-12 ), (double)nShare ),
                                   oPath.oPower.GetB() * (FLT)pow( (double)(std::max)( oLeft.GetB(), (FLT)1e-12 ), (double)nShare ) );
        }

            // A surface lit by light keeps the photon, once it has come by
            // way of a mirror or glass.
        BOOL bLit = FALSE;

        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize() && ! bLit; nMaterial++ )
            bLit = ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) != 0.0 && oMaterials[ nMaterial ]->LitBySky() );
        if ( bLit && oPath.nScattered > 0 && oPath.paoKept )
        {
            SPhoton oPhoton;
            CVector oAt( oIntersect );

            oPhoton.anAt[ 0 ] = oAt.GetX();
            oPhoton.anAt[ 1 ] = oAt.GetY();
            oPhoton.anAt[ 2 ] = oAt.GetZ();
            oPhoton.anPower[ 0 ] = oPath.oPower.GetR();
            oPhoton.anPower[ 1 ] = oPath.oPower.GetG();
            oPhoton.anPower[ 2 ] = oPath.oPower.GetB();
            oPhoton.anWay[ 0 ] = oWay.GetX();
            oPhoton.anWay[ 1 ] = oWay.GetY();
            oPhoton.anWay[ 2 ] = oWay.GetZ();
            oPath.paoKept->push_back( oPhoton );
        }

            // Which way on: each mirror, metal or glass by the share of the
            // light it sends on; what none sends on is absorbed.
        SPhotonScatter  aoScatter[ 8 ];
        FLT             anShare[ 8 ];
        FLT             nTotal = 0.0;
        int             nScatters = 0;
        FLT             nCos = -oUp.Dot( oWay );

        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize() && nScatters < 8; nMaterial++ )
        {
            FLT nInfluence = oMaterials.InfluenceAt( nMaterial, oInfluenceAt );

            if ( nInfluence == 0.0 || ! oMaterials[ nMaterial ]->ScattersPhotons() )
                continue;

            SPhotonScatter &oScatter = aoScatter[ nScatters ];
            CVector         oPoint( oIntersect );

            if ( ! oMaterials[ nMaterial ]->PhotonScatter( oPoint, pObject, oScatter ) )
                continue;
            if ( oScatter.bMetal )
            {
                FLT nAt = ABS( nCos );

                oScatter.oTint = CColor( oScatter.oTint.GetR() * CMetalMaterial::Reflectance( nAt, oScatter.anN[ 0 ], oScatter.anK[ 0 ] ),
                                         oScatter.oTint.GetG() * CMetalMaterial::Reflectance( nAt, oScatter.anN[ 1 ], oScatter.anK[ 1 ] ),
                                         oScatter.oTint.GetB() * CMetalMaterial::Reflectance( nAt, oScatter.anN[ 2 ], oScatter.anK[ 2 ] ) );
            }
            oScatter.oTint = oScatter.oTint * ABS( nInfluence );
            anShare[ nScatters ] = (std::max)( Brightness( oScatter.oTint ), (FLT)0.0 );
            nTotal += anShare[ nScatters ];
            nScatters++;
        }
        if ( nScatters == 0 || ! ( nTotal > 0.0 ) )
            return;

            // Chosen with chance share / max( 1, total), so the power it
            // carries on is tint / chance: the same on average.
        FLT nScale = (std::max)( nTotal, (FLT)1.0 );
        FLT nPick = Next( oPath ) * nScale;
        int nChosen = -1;

        for ( int nIndex = 0; nIndex < nScatters; nIndex++ )
        {
            if ( nPick < anShare[ nIndex ] )
            {
                nChosen = nIndex;
                break;
            }
            nPick -= anShare[ nIndex ];
        }
        if ( nChosen < 0 || ! ( anShare[ nChosen ] > 0.0 ) )
            return;

        SPhotonScatter &oScatter = aoScatter[ nChosen ];
        FLT             nChance = anShare[ nChosen ] / nScale;
        FLT             nU = Next( oPath );
        FLT             nV = Next( oPath );
        CVector         oFacing( oUp );

        if ( oFacing.Dot( oWay ) > 0.0 )
            oFacing = oFacing * -1.0;

        CVector oSurface( oFacing );

        if ( oScatter.nRoughness > 0.0 )
        {
            CVector oMicro = RaySampling::Microfacet( oFacing, oScatter.nRoughness, nU, nV );

            if ( oMicro.Dot( oWay ) < 0.0 )
                oSurface = oMicro;
        }

        CVector oNext;
        BOOL    bThrough = FALSE;

        if ( oScatter.bRefract )
        {
            FLT nIndex = oScatter.nIndex;

                // Dispersive glass: the photon goes on as one wavelength,
                // red, green or blue, carrying three times that channel.
            if ( oScatter.nAbbe > 0.0 )
            {
                if ( oPath.nChannel == 0 )
                {
                    int nPart = (std::min)( 2, (int)( Next( oPath ) * 3.0 ) );

                    oPath.nChannel = CLens::CHANNEL_RED + nPart;
                    oPath.oPower = CColor( ( nPart == 0 ) ? oPath.oPower.GetR() * 3.0 : 0.0,
                                           ( nPart == 1 ) ? oPath.oPower.GetG() * 3.0 : 0.0,
                                           ( nPart == 2 ) ? oPath.oPower.GetB() * 3.0 : 0.0 );
                }
                nIndex = CLens::DispersedIndex( nIndex, oScatter.nAbbe, oPath.nChannel );
            }

                // Refract works with the surface's own normal, so give it the
                // (micro) normal facing out of the side the ray is on.
            CVector oOutward( oSurface );
            BOOL    bLeaving = ( oUp.Dot( oWay ) > 0.0 ) ? TRUE : FALSE;

            if ( bLeaving )
                oOutward = oOutward * -1.0;
            bThrough = CTransparentMaterial::Refract( oWay, oOutward, nIndex, oNext );
            if ( bThrough )
            {
                    // Through the surface: into the glass, or out of it.
                oPath.bInGlass = ! bLeaving;
                oPath.oAbsorb = oScatter.oAbsorb;
                oPath.nAbsorbDistance = oScatter.nAbsorbDistance;
                oPath.oEntered = oIntersect;
            }
            else if ( oPath.bInGlass )
                oPath.oEntered = oIntersect;    // turned back inside: it keeps absorbing from here
        }
        else
        {
            CVector oTwice( oSurface * ( 2.0 * oSurface.Dot( oWay ) ) );

            oNext = oWay - oTwice;
            if ( oNext.Dot( oFacing ) <= 0.0 )
                return;
        }

        FLT nNext = oNext.Magnitude();

        if ( ! ( nNext > 0.0 ) )
            return;
        oPath.oNext = oNext * ( 1.0 / nNext );
        oPath.oPower = CColor( oPath.oPower.GetR() * oScatter.oTint.GetR() / nChance,
                               oPath.oPower.GetG() * oScatter.oTint.GetG() / nChance,
                               oPath.oPower.GetB() * oScatter.oTint.GetB() / nChance );
        oPath.nScattered++;
        oPath.bGoesOn = TRUE;
    }

        // Follows a photon from oFrom along the unit vector oWay, scattered
        // by each object it meets until it is kept, absorbed or lost.
    static void Follow( CScene &oScene, SPath &oPath, CVector oFrom, CVector oWay, int nBounces )
    {
        CArm oArm( &oPath );

        for ( int nBounce = 0; nBounce <= nBounces; nBounce++ )
        {
            CRay        oRay;
            CVector     oHit;

            oRay.CreateRay( oWay, oFrom, 1.0, -1, -1 );
            oRay.SetT( 1e100 );

            CObjects   *pHit = oScene.ClosestHit( oRay, oHit, NULL );

            if ( pHit == NULL )
                return;
            oPath.bGoesOn = FALSE;
            pHit->Shade( oScene, oRay, oHit );
            if ( ! oPath.bGoesOn || nBounce == nBounces )
                return;
            oWay = oPath.oNext;

            CVector oStep( oWay * PHOTON_STEP );

            oFrom = oHit + oStep;
        }
    }

    static uint64_t Mix( uint64_t nValue )
    {
        nValue ^= nValue >> 33;
        nValue *= 0xFF51AFD7ED558CCDULL;
        nValue ^= nValue >> 33;
        nValue *= 0xC4CEB9FE1A85EC53ULL;
        nValue ^= nValue >> 33;
        return nValue;
    }

    struct STarget
    {
        CVector     oCenter;
        FLT         nRadius;
        CObjects   *pObject;
    };

        // Photons from a glowing object (a glow with samples) toward a target:
        // each from a point of its surface seen from the target's middle (as
        // the glow's shadow rays find it), carrying the light that point
        // stands for at the target (its glow L times the solid angle w the
        // point stands for, over pi, as CObjects::GlowShade lights a surface)
        // as a lamp there would: times the distance squared, over the cone
        // the target fills from it.
    void FromGlow( CScene &oScene, CObjects *pGlowing, const STarget &oTarget, int nSource, int nTarget, int nFirst,
                   int nLast, int nEach, FLT nStrength, int nBounces, std::vector<SPhoton> &aoRun )
    {
        CVector oCenter( oTarget.oCenter );

        for ( int nPhoton = nFirst; nPhoton < nLast; nPhoton++ )
        {
            SPath   oPath;

            oPath.paoKept = &aoRun;
            oPath.nRandom = Mix( ( (uint64_t)nSource << 48 ) ^ ( (uint64_t)nTarget << 32 ) ^ (uint64_t)nPhoton ^ 0x50484F54ULL );

            FLT     nWeight;
            FLT     nReach;
            CVector oToward;
            FLT     nAimU = Next( oPath );
            FLT     nAimV = Next( oPath );

            if ( ! pGlowing->AimAt( oCenter, nAimU, nAimV, oToward, nWeight, nReach ) )
                continue;

            CVector oLong( oToward * nReach );
            CRay    oFind;
            CVector oPoint;

            oFind.CreateRay( oLong, oCenter, 1.0, -1, -1 );
                // The target itself (its middle is inside it) doesn't stand in the way.
            if ( oScene.ClosestHit( oFind, oPoint, oTarget.pObject ) != pGlowing )
                continue;
            nWeight = pGlowing->AimWeight( oFind, oCenter, oToward, oPoint, nWeight );
            if ( ! ( nWeight > 0.0 ) )
                continue;

            CColor  oGlow( oScene.GlowAt( oFind, pGlowing, oPoint ) );
            CVector oAxis( oCenter - oPoint );
            FLT     nDistance = oAxis.Magnitude();

            if ( ! ( Brightness( oGlow ) > 0.0 ) || ! ( nDistance > oTarget.nRadius ) )
                continue;

            FLT     nSinEdge = oTarget.nRadius / nDistance;
            FLT     nCosEdge = (FLT)sqrt( (double)( 1.0 - ( nSinEdge * nSinEdge ) ) );
            FLT     nSolid = 2.0 * PI * ( 1.0 - nCosEdge );
            FLT     nU = Next( oPath );
            FLT     nV = Next( oPath );
            CVector oFirst;
            CVector oSecond;

            oAxis = oAxis * ( 1.0 / nDistance );
            RaySampling::Basis( oAxis, oFirst, oSecond );

            FLT     nCos = 1.0 - ( nU * ( 1.0 - nCosEdge ) );
            FLT     nSin = (FLT)sqrt( (double)(std::max)( (FLT)0.0, (FLT)( 1.0 - ( nCos * nCos ) ) ) );
            FLT     nTurn = 2.0 * PI * nV;
            CVector oWay1( oAxis * nCos );
            CVector oWay2( oFirst * ( nSin * (FLT)cos( (double)nTurn ) ) );
            CVector oWay3( oSecond * ( nSin * (FLT)sin( (double)nTurn ) ) );
            CVector oWay12( oWay1 + oWay2 );
            CVector oWay( oWay12 + oWay3 );
                // Start a hair off the glowing surface, toward the target.
            CVector oNudge( oWay * 1e-6 );
            CVector oFrom( oPoint + oNudge );

            oPath.oPower = oGlow * ( nStrength * ( nWeight / PI ) * nDistance * nDistance * nSolid / (FLT)nEach );
            if ( ! ( Brightness( oPath.oPower ) > 0.0 ) )
                continue;
            Follow( oScene, oPath, oFrom, oWay, nBounces );
        }
    }

    void Build( CScene &oScene, CPhotonMap &oMap )
    {
        std::vector<SPhoton>    aoKept;
        CSettings              &oSettings = oScene.GetSettings();
        int                     nPhotons = oSettings.GetCausticPhotons();
        int                     nBounces = oSettings.GetCausticBounces();
        FLT                     nStrength = oSettings.GetCausticStrength();

            // The sources: the scene's lights, then its glowing objects that
            // light it (a glow with samples).
        std::vector<CObjects *> apGlows;
        const std::vector<int> &anGlowing = oScene.GetGlowing();

        for ( size_t nGlowing = 0; nGlowing < anGlowing.size(); nGlowing++ )
        {
            CObjects *pGlowing = oScene.GetObjectAt( anGlowing[ nGlowing ] );

            if ( pGlowing != NULL && pGlowing->GlowSamples() > 0 )
                apGlows.push_back( pGlowing );
        }

        int nSources = oScene.GetLightCount() + (int)apGlows.size();

        if ( nPhotons <= 0 || nSources == 0 )
        {
            oMap.Build( aoKept, oSettings.GetCausticRadius() );
            return;
        }

            // The objects photons are sent toward, and the scene's size.
        std::vector<STarget>    aoTargets;
        CVector                 oLow( 1e300, 1e300, 1e300 );
        CVector                 oHigh( -1e300, -1e300, -1e300 );

        for ( int nObject = 0; nObject < oScene.GetObjectCount(); nObject++ )
        {
            CObjects   *pObject = oScene.GetObjectAt( nObject );
            CVector     oMinimum;
            CVector     oMaximum;

            if ( pObject == NULL || ! pObject->GetBounds( oMinimum, oMaximum ) )
                continue;
            oLow.Set( (std::min)( oLow.GetX(), oMinimum.GetX() ), (std::min)( oLow.GetY(), oMinimum.GetY() ),
                      (std::min)( oLow.GetZ(), oMinimum.GetZ() ) );
            oHigh.Set( (std::max)( oHigh.GetX(), oMaximum.GetX() ), (std::max)( oHigh.GetY(), oMaximum.GetY() ),
                       (std::max)( oHigh.GetZ(), oMaximum.GetZ() ) );

            CMaterialList  &oMaterials = pObject->GetMaterials();
            BOOL            bScatters = FALSE;

            for ( int nMaterial = 0; nMaterial < oMaterials.GetSize() && ! bScatters; nMaterial++ )
                bScatters = oMaterials[ nMaterial ]->ScattersPhotons();
            if ( ! bScatters )
                continue;

            CVector oSum( oMinimum + oMaximum );
            CVector oSize( oMaximum - oMinimum );
            STarget oTarget;

            oTarget.oCenter = oSum * 0.5;
            oTarget.nRadius = oSize.Magnitude() * 0.5;
            oTarget.pObject = pObject;
            if ( oTarget.nRadius > 0.0 && oTarget.nRadius < 1e6 )
                aoTargets.push_back( oTarget );
        }
        if ( aoTargets.empty() )
        {
            oMap.Build( aoKept, oSettings.GetCausticRadius() );
            return;
        }

        CVector oSpan( oHigh - oLow );
        FLT     nSpan = oSpan.Magnitude();
        int     nEach = (std::max)( 1, nPhotons / (int)aoTargets.size() );

        if ( ! ( nSpan > 0.0 ) || nSpan > 1e7 )
            nSpan = 1000.0;
            // The photons go out in runs, each run on a core of its own into
            // its own list; the lists are joined in order, so the map is the
            // same however many cores there are.
        const int   nRun = 4096;
        int         nRuns = ( nEach + nRun - 1 ) / nRun;
        int         nJobs = nSources * (int)aoTargets.size() * nRuns;
        std::vector<std::vector<SPhoton>> aaoRuns( (size_t)nJobs );

        RayParallel::For( nJobs, [&]( int nJob )
        {
            int nLight = nJob / ( (int)aoTargets.size() * nRuns );
            int nTarget = ( nJob / nRuns ) % (int)aoTargets.size();
            int nFirst = ( nJob % nRuns ) * nRun;
            int nLast = (std::min)( nEach, nFirst + nRun );
            std::vector<SPhoton> &aoRun = aaoRuns[ (size_t)nJob ];
            if ( nLight >= oScene.GetLightCount() )
            {
                FromGlow( oScene, apGlows[ (size_t)( nLight - oScene.GetLightCount() ) ], aoTargets[ (size_t)nTarget ],
                          nLight, nTarget, nFirst, nLast, nEach, nStrength, nBounces, aoRun );
                return;
            }

            CLight *pLight = oScene.GetLight( nLight );

            if ( pLight == NULL )
                return;
            {
                const STarget  &oTarget = aoTargets[ (size_t)nTarget ];
                CVector         oCenter( oTarget.oCenter );
                CVector         oToCenterLight( pLight->ToLight( oCenter ) );
                BOOL            bSun = ( oToCenterLight.Magnitude() >= RAY_FAR_AWAY * 0.5 ) ? TRUE : FALSE;

                for ( int nPhoton = nFirst; nPhoton < nLast; nPhoton++ )
                {
                    SPath   oPath;

                    oPath.paoKept = &aoRun;
                    oPath.nRandom = Mix( ( (uint64_t)nLight << 48 ) ^ ( (uint64_t)nTarget << 32 ) ^ (uint64_t)nPhoton ^ 0x50484F54ULL );

                    FLT     nU = Next( oPath );
                    FLT     nV = Next( oPath );
                    CVector oFrom;
                    CVector oWay;

                    if ( bSun )
                    {
                            // Sunlight: parallel rays through a disc across
                            // the target, from outside the scene.
                        CVector oAlong( oToCenterLight * -1.0 );
                        CVector oFirst;
                        CVector oSecond;

                        oAlong.Normalize();
                        RaySampling::Basis( oAlong, oFirst, oSecond );

                        FLT     nRing = oTarget.nRadius * (FLT)sqrt( (double)nU );
                        FLT     nTurn = 2.0 * PI * nV;
                        CVector oAcross1( oFirst * ( nRing * (FLT)cos( (double)nTurn ) ) );
                        CVector oAcross2( oSecond * ( nRing * (FLT)sin( (double)nTurn ) ) );
                        CVector oAcross( oAcross1 + oAcross2 );
                        CVector oBack( oAlong * ( nSpan + oTarget.nRadius ) );

                        CVector oOnDisc( oCenter + oAcross );

                        oFrom = oOnDisc - oBack;
                        oWay = oAlong;
                        oPath.oPower = pLight->ShadeAt( oCenter, oToCenterLight ) * ( nStrength * PI * oTarget.nRadius * oTarget.nRadius / (FLT)nEach );
                    }
                    else
                    {
                            // A lamp: from its position, or a point of an
                            // area light, into the cone the target fills.
                        CVector oPoint;

                        if ( pLight->GetSampleCount() > 0 )
                        {
                            if ( ! pLight->SampleAt( oCenter, Next( oPath ), Next( oPath ), oPoint ) )
                                continue;
                        }
                        else
                            oPoint = oCenter + oToCenterLight;

                        CVector oAxis( oCenter - oPoint );
                        FLT     nDistance = oAxis.Magnitude();
                        FLT     nCosEdge = -1.0;

                        if ( nDistance > oTarget.nRadius )
                        {
                            FLT nSin = oTarget.nRadius / nDistance;

                            nCosEdge = (FLT)sqrt( (double)( 1.0 - ( nSin * nSin ) ) );
                        }
                        if ( nDistance > 0.0 )
                            oAxis = oAxis * ( 1.0 / nDistance );
                        else
                            oAxis.Set( 0.0, 1.0, 0.0 );

                        CVector oFirst;
                        CVector oSecond;

                        RaySampling::Basis( oAxis, oFirst, oSecond );

                        FLT     nCos = 1.0 - ( nU * ( 1.0 - nCosEdge ) );
                        FLT     nSin = (FLT)sqrt( (double)(std::max)( (FLT)0.0, (FLT)( 1.0 - ( nCos * nCos ) ) ) );
                        FLT     nTurn = 2.0 * PI * nV;
                        FLT     nSolid = 2.0 * PI * ( 1.0 - nCosEdge );

                        CVector oWay1( oAxis * nCos );
                        CVector oWay2( oFirst * ( nSin * (FLT)cos( (double)nTurn ) ) );
                        CVector oWay3( oSecond * ( nSin * (FLT)sin( (double)nTurn ) ) );
                        CVector oWay12( oWay1 + oWay2 );

                        oWay = oWay12 + oWay3;
                        oFrom = oPoint;

                            // The light the photon carries is what reaches the
                            // first surface it meets, times its distance
                            // squared: the light's intensity that way, whatever
                            // the light's fall-off.
                        CRay    oRay;
                        CVector oHit;

                        oRay.CreateRay( oWay, oFrom, 1.0, -1, -1 );
                        oRay.SetT( 1e100 );
                        if ( oScene.ClosestHit( oRay, oHit, NULL ) == NULL )
                            continue;

                        CVector oBack( oPoint - oHit );
                        FLT     nReach = oBack.Magnitude();

                        oPath.oPower = pLight->ShadeAt( oHit, oBack ) * ( nStrength * nReach * nReach * nSolid / (FLT)nEach );
                    }
                    if ( ! ( Brightness( oPath.oPower ) > 0.0 ) )
                        continue;
                    Follow( oScene, oPath, oFrom, oWay, nBounces );
                }
            }
        } );
        for ( size_t nJob = 0; nJob < aaoRuns.size(); nJob++ )
            aoKept.insert( aoKept.end(), aaoRuns[ nJob ].begin(), aaoRuns[ nJob ].end() );
        oMap.Build( aoKept, oSettings.GetCausticRadius() );
    }
}
