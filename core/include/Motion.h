/*************************************************************************
*   RayMotion                                                            *
*                                                                        *
*   Motion blur's clock. Every camera sample is traced at one time in    *
*   the shutter, 0 when it opens and 1 when it closes (CRay::            *
*   ShutterTime); CTileTracer sets it for the thread before it traces    *
*   the sample, and everything the sample's rays meet (a moving object,  *
*   see Moving.h) asks Time() where it is. Rays made from the camera ray *
*   (reflections, shadows, bounced light) are traced at the same time.   *
*   A thread that never sets it traces everything at 0.                  *
*                                                                        *
*   SPlacement is a rigid motion (a turn about a pivot, then a move),    *
*   which CObjects::Place applies to an object.                          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __MOTION_H__
#define __MOTION_H__

#include "Globals.h"
#include "Vector.h"

namespace RayMotion
{
        /// The shutter time this thread is tracing at (0 up to 1).
    FLT     Time( void );
    void    SetTime( FLT nTime );

        /// While one exists, this thread is at that time.
    class CAt
    {
        protected:
            FLT     m_nWas;

        public:
                    CAt( FLT nTime ) : m_nWas( Time() ) { SetTime( nTime ); }
                   ~CAt( void ) { SetTime( m_nWas ); }
    };
}

    // A rigid motion: points turn by anTurn (a rotation matrix, row by row)
    // about oPivot, then move by oMove.
struct SPlacement
{
    FLT         anTurn[ 3 ][ 3 ];
    CVector     oPivot;
    CVector     oMove;

                SPlacement( void );
        /// The motion that turns by the angles (degrees about x, then y,
        /// then z, as a box's rotation) about oPivot and then moves by oMove.
    static SPlacement Make( const CVector &oTurnDegrees, const CVector &oPivot, const CVector &oMove );

    CVector     Point( const CVector &oPoint ) const;
    CVector     Direction( const CVector &oDirection ) const;
        /// Where a point came from: the inverse of Point.
    CVector     Unpoint( const CVector &oPoint ) const;
        /// Whether it turns anything (else only moves).
    BOOL        Turns( void ) const;
};

#endif // __MOTION_H__
