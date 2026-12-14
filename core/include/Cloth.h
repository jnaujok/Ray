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
*   solver picks how the springs are solved. "pbd" (the default, as in   *
*   0.29.8) pulls each spring part of the way by its stiffness, and bends *
*   the sheet with springs to the mass beyond the next. "xpbd" (0.34.1)  *
*   gives each thread and each bend a compliance in physical units and a *
*   Lagrange multiplier, so the cloth is as stiff whatever its steps and *
*   iterations: each step is cut into iterations substeps, each solving  *
*   every constraint once. Its threads are distance constraints          *
*   (stretchCompliance, shearCompliance, in m/N; a squeezed one is that  *
*   divided by compress), and it bends across each edge of the mesh by   *
*   the angle between the two triangles ("dihedral") or by Bergou's      *
*   isometric bending ("isometric"), with bendCompliance the inverse of  *
*   the cloth's bending rigidity (1/(N m)), neither of which resists a   *
*   squeeze in the plane, so a hanging hem buckles into folds.           *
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
        std::string             m_strSolver;        // "pbd" or "xpbd"
        std::string             m_strBending;       // xpbd: "dihedral" or "isometric"
        FLT                     m_nStretchCompliance;   // xpbd: m/N
        FLT                     m_nShearCompliance;     // xpbd: m/N
        FLT                     m_nBendCompliance;      // xpbd: 1/(N m)
        FLT                     m_nRumple;              // xpbd: m off flat at the start
        BOOL                    m_bEdgeContacts;        // xpbd: spans between masses kept off sharp edges
            // The masses' places once baked (empty until then), across x
            // then along z.
        std::vector<CVector>    m_aoBaked;
        BOOL                    m_bBakedGiven;      // the scene gave "baked"

            // The mesh from m_aoBaked.
        BOOL                    BuildMesh( void );
            // The triangles of the mesh, three grid indices each (each
            // square split along alternate diagonals).
        void                    Triangles( std::vector<int> &anFaces ) const;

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
