/*************************************************************************
*   Photons                                                              *
*                                                                        *
*   Caustics by photon mapping (Jensen, 1996). Before a trace, each      *
*   light sends photons toward the scene's mirrors, metals and glass     *
*   (every object one of whose materials says ScattersPhotons). A photon *
*   carries a share of the light's power; it is followed through the    *
*   scene by the hit test and each object's own shading (its normal and  *
*   bump), reflected by mirrors and metals and bent by glass (Snell's    *
*   law, rough surfaces through a GGX microfacet, dispersive glass one   *
*   wavelength at a time, tinted by each surface and absorbed inside),   *
*   choosing among them by Russian roulette. Where one that has passed  *
*   at least one such surface meets a surface lit by light (one with a  *
*   diffuse material), it is kept: the light focused or bent there that *
*   a shadow ray, which glass and mirrors block, can't find.             *
*                                                                        *
*   A shaded point gathers the photons within the radius about it that   *
*   arrived from its side (a cone filter, so a caustic's edge is soft    *
*   but not blurred), as the irradiance E; its diffuse materials are lit *
*   by it as by a light of E along the normal: the same scale as a lamp.  *
*                                                                        *
*   Everything is worked out from the scene alone, the same way on every *
*   engine and thread, photon by photon in a fixed order with its own   *
*   random numbers, so images stay byte for byte the same however the    *
*   trace is split. Photon rays are cast once, as the scene is prepared, *
*   and aren't in the ray counts, which count what pixels cost.          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __PHOTONS_H__
#define __PHOTONS_H__

#include "Globals.h"
#include "Color.h"
#include "Vector.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

class CScene;
class CObjects;
class CRay;
class CMaterialList;
class CMapPoint;

struct SPhoton
{
    FLT                 anAt[ 3 ];      // where it landed
    FLT                 anPower[ 3 ];   // the light it carries (red, green, blue)
    FLT                 anWay[ 3 ];     // the way it was going (unit)
};

class CPhotonMap
{
    protected:
        std::vector<SPhoton>    m_aoPhotons;    // sorted by cell
        FLT                     m_nRadius;
            // Each cell of the grid (one radius across) that holds photons:
            // where its run in m_aoPhotons starts, and how many.
        std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> m_oCells;

        uint64_t        CellKey( int64_t nX, int64_t nY, int64_t nZ ) const;
        int64_t         CellOf( FLT nValue ) const;

    public:
                        CPhotonMap( void ) : m_nRadius( 1.0 ) {}

            /// Keeps aoPhotons, gathered within nRadius of a point.
        void            Build( std::vector<SPhoton> &aoPhotons, FLT nRadius );
        size_t          Size( void ) const { return m_aoPhotons.size(); }
        FLT             GetRadius( void ) const { return m_nRadius; }
        const std::vector<SPhoton> &Photons( void ) const { return m_aoPhotons; }
            /// Each cell's key (CellKey) and its run of photons: for the GPU.
        const std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> &Cells( void ) const { return m_oCells; }
            /// The irradiance at oPoint on a surface facing oNormal (either
            /// way: the side oView, the way the eye's ray went, comes from).
        CColor          Irradiance( const CVector &oPoint, const CVector &oNormal, const CVector &oView ) const;
};

namespace RayPhotons
{
        // One photon on its way, as the object it meets sees it.
    struct SPath
    {
        CColor          oPower;
        int             nScattered = 0;     // mirrors and glass passed
        int             nChannel = 0;       // 0: every wavelength; else the one dispersive glass split off
        BOOL            bGoesOn = FALSE;    // set by Scatter: the photon continues along oNext
        CVector         oNext;
        uint64_t        nRandom = 0;
        std::vector<SPhoton> *paoKept = NULL;
            // Glass it is inside: what it absorbs over a distance.
        BOOL            bInGlass = FALSE;
        CColor          oAbsorb = CColor( 1, 1, 1 );
        FLT             nAbsorbDistance = 0.0;
        CVector         oEntered;
    };

        /// The photon the current thread is following, or NULL: while it
        /// is set, CObjects::BaseShade scatters it instead of shading.
    SPath          *Armed( void );

    class CArm
    {
        protected:
            SPath      *m_pPrevious;
        public:
                        CArm( SPath *pPath );
                       ~CArm( void );
    };

        /// A number from 0 to 1 (never 1) from the path's own generator.
    FLT             Next( SPath &oPath );

        /// What a photon does on meeting pObject at oIntersect, whose
        /// (bumped) normal is oNormal: kept, if the surface is lit by light
        /// and it has passed a mirror or glass; then reflected or bent on,
        /// or ended.
    void            Scatter( SPath &oPath, CObjects *pObject, CRay &oRay, CVector &oIntersect, CVector &oNormal,
                             CMaterialList &oMaterials, CMapPoint &oInfluenceAt );

        /// Sends the scene's photons and builds its caustics map: empty if the
        /// scene asks for none or nothing scatters them.
    void            Build( CScene &oScene, CPhotonMap &oMap );
}

#endif // __PHOTONS_H__
