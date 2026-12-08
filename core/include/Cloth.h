/*************************************************************************
*   CCloth                                                               *
*                                                                        *
*   A sheet of cloth that falls, drapes and blows before it is drawn: a  *
*   grid of masses (grid, across x then along z) spread flat over size   *
*   in the cloth's own x-z plane, centered on the origin, turned by      *
*   rotation (degrees about x, then y, then z, as a box's) and moved to  *
*   position. Neighbors are joined by springs: structural (along the     *
*   grid), shear (across each square) and bend (to the mass beyond the   *
*   next), each with a stiffness from 0 to 1 (the share of its stretch   *
*   it takes back each 1/300 s), and no structural spring stretches more *
*   than strainLimit (a share of its length). Masses                     *
*   named in pins (as [i, j] on the grid) or along pinEdge stay put.     *
*                                                                        *
*   The cloth is moved for time seconds in steps of step: by gravity, by *
*   the air (drag against wind, which gusts by a share gust of its speed *
*   in noise blowing along with it, eddies gustScale across), and by its *
*   springs, solved iterations times a step. It collides with the        *
*   scene's other objects (resting thickness off them, slowed along them *
*   by friction) and with itself. The masses' last places become a       *
*   smooth, double-sided mesh that any material dresses; u runs across   *
*   the grid and v along it, from 0 to 1.                                *
*                                                                        *
*   The cloth is worked out ("baked") once, when the scene loads, after  *
*   its other objects (so it must be one of the scene's own objects, not *
*   in a csg, an include or a prototype). Its baked vertices go with the *
*   scene to tasks and engines ("baked"), which never move it again, and *
*   are saved with it when asked (raythrower --bake); a scene that gives *
*   them skips the simulation.                                           *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __CLOTH_H__
#define __CLOTH_H__

#include "Mesh.h"

#include <string>
#include <vector>

class CScene;

class CCloth : public CMesh
{
    public:
            // A mass held in place: [i, j] on the grid.
        struct SPin
        {
            int                 nI;
            int                 nJ;
        };

    protected:
        FLT                     m_anSize[ 2 ];      // across x, along z
        int                     m_anGrid[ 2 ];      // masses across x, along z
        CVector                 m_oPosition;
        CVector                 m_oShapeRotation;   // degrees
        std::vector<SPin>       m_aoPins;
        std::string             m_strPinEdge;       // "", "back", "front", "left" or "right"
        FLT                     m_nDensity;         // kg a square meter
        FLT                     m_nStretch;         // structural stiffness, 0 to 1
        FLT                     m_nShear;
        FLT                     m_nBend;
        FLT                     m_nStrainLimit;
        FLT                     m_nCompress;        // the share of a spring's pull left when it is squeezed
        CVector                 m_oGravity;         // m/s^2
        CVector                 m_oWind;            // m/s
        FLT                     m_nGust;            // a share of the wind's speed
        FLT                     m_nGustScale;       // m
        FLT                     m_nDrag;            // the air's drag coefficient on the cloth
        FLT                     m_nDamping;         // a share of the speed lost a second
        FLT                     m_nTime;            // s
        FLT                     m_nStep;            // s
        int                     m_nIterations;
        FLT                     m_nThickness;       // m
        FLT                     m_nFriction;        // 0 to 1
        BOOL                    m_bSelfCollision;
        BOOL                    m_bSmooth;
            // The masses' places once baked (empty until then), across x
            // then along z.
        std::vector<CVector>    m_aoBaked;
        BOOL                    m_bBakedGiven;      // the scene gave "baked"

            // The mesh from m_aoBaked.
        BOOL                    BuildMesh( void );

    public:
                                DYNAMIC_OBJECTS( CCloth );

                                CCloth( void );
        virtual                ~CCloth( void );

            /// Whether the cloth has been worked out.
        BOOL                    IsBaked( void ) const { return ! m_aoBaked.empty(); }
            /// Works the cloth out among pScene's objects (none if NULL) and
            /// builds its mesh. FALSE, with a reason, if it can't be (the
            /// springs blew up: the step is too long for them).
        BOOL                    Bake( CScene *pScene, std::string &strError );
        const std::vector<CVector> &GetBaked( void ) const { return m_aoBaked; }

            /// Cloths read since the last TakeUnbaked on this thread, which
            /// a scene bakes once its objects are in.
        static std::vector<CCloth *> TakeUnbaked( void );
            /// Puts back a list TakeUnbaked returned (a scene loading inside
            /// another's load keeps the outer one's).
        static void             RestoreUnbaked( const std::vector<CCloth *> &apCloths );
            /// Whether cloths write "baked" when saved to a file (they
            /// always do for tasks and engines). raythrower --bake.
        static void             SetSaveBaked( BOOL bSave );
};

#endif // __CLOTH_H__
