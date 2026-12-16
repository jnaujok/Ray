/*************************************************************************
*   CSweep                                                               *
*                                                                        *
*   A tube: a circle of radius (or any small outline, see Profile.h)     *
*   carried along a path through the scene, for pipes, rails, springs    *
*   and neon tubes (see Neon.h). The path is a list of points [x, y, z]; smooth (the  *
*   default) makes it a curve through them (Catmull-Rom), otherwise it   *
*   runs straight from point to point. A closed path joins its last      *
*   point back to its first. The cross-section is turned along the path  *
*   as little as it can be (a rotation-minimizing frame, by double       *
*   reflection), so the tube doesn't twist; a closed path's frame is     *
*   evened out so it meets itself.                                       *
*                                                                        *
*   A sweep is built into a smooth mesh when it is loaded: steps pieces  *
*   along each span of the path and segments around. An open path's     *
*   ends are closed with flat caps unless capped is false.               *
*                                                                        *
*   Surface coordinates: u runs around the cross-section (0 to 1), v     *
*   along the path (0 to 1 by length).                                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __SWEEP_H__
#define __SWEEP_H__

#include "Mesh.h"
#include "Profile.h"

#include <string>
#include <vector>

class CSweep : public CMesh
{
    protected:
        std::vector<CVector>    m_aoPath;
        BOOL                    m_bSmooth;
        BOOL                    m_bClosedPath;
        FLT                     m_nRadius;
        Profile::SPath          m_oOutline;         // empty: a circle of m_nRadius
        BOOL                    m_bOutline;
        int                     m_nSegments;
        int                     m_nSteps;
        BOOL                    m_bCapped;
            // The line down the middle of a round tube, as built (the ring
            // centers, the first again at the end of a closed path), for
            // aiming at it when it glows.
        std::vector<CVector>    m_aoSpine;

    public:
                                DYNAMIC_OBJECTS( CSweep );

                                CSweep( void );
        virtual                ~CSweep( void );

            /// Builds the mesh from the fields above. FALSE, with a reason
            /// in strError, if it can't be made.
        BOOL                    Build( std::string &strError );
            /// A round tube that glows is aimed at as a line of light: a
            /// point along its middle, picked evenly by the angle the tube
            /// fills as seen from oFrom (equiangular along each piece, each
            /// piece by its share of the angle), then evenly across the
            /// tube's width there. Each direction stands for the angle the
            /// whole tube fills times its width there, so a wall beside a
            /// long tube is lit as smoothly from its far end as its near one.
            /// A tube with an outline is aimed at as any object is.
        virtual BOOL            Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape );
        virtual BOOL            AimAt( const CVector &oFrom, FLT nU, FLT nV, CVector &oDirection, FLT &nWeight, FLT &nReach );
        virtual FLT             AimWeight( CRay &oRay, const CVector &oFrom, const CVector &oDirection, const CVector &oHit, FLT nWeight )
                                { return ( m_bOutline || m_aoSpine.size() < 2 ) ? CMesh::AimWeight( oRay, oFrom, oDirection, oHit, nWeight ) : nWeight; }

};

#endif // __SWEEP_H__
