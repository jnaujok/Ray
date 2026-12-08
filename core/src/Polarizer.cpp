/*************************************************************************
*   RayPolarizer                                                         *
*                                                                        *
*   See Polarizer.h.                                                     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Polarizer.h"

#include <math.h>

namespace
{
    thread_local const RayPolarizer::SState *s_pArmed = NULL;
}

const RayPolarizer::SState *RayPolarizer::Armed( void )
{
    return s_pArmed;
}

void RayPolarizer::Arm( const SState *pState )
{
    s_pArmed = pState;
}

FLT RayPolarizer::Factor( const SState &oState, const CVector &oDirection, const CVector &oAcross, FLT nDegree )
{
    if ( ! ( nDegree > 0.0 ) )
        return 1.0;

        // The axis as it lies across this ray (off the middle of the
        // picture, the ray is not quite the camera's forward).
    CVector oWay( oDirection );
    CVector oAxis( oState.oAxis );
    CVector oE( oAcross );
    FLT     nAlong = oAxis.Dot( oWay );
    CVector oOff( oWay * nAlong );

    oAxis = oAxis - oOff;

    FLT nAxis = oAxis.Magnitude();
    FLT nE = oE.Magnitude();

    if ( ! ( nAxis > 1.0e-9 ) || ! ( nE > 1.0e-9 ) )
        return 1.0;

    FLT nCos = oAxis.Dot( oE ) / ( nAxis * nE );
    FLT nCos2 = ( 2.0 * nCos * nCos ) - 1.0;
    FLT nDegreeCapped = ( nDegree > 1.0 ) ? 1.0 : nDegree;

    return 1.0 + ( oState.nEfficiency * nDegreeCapped * nCos2 );
}

void RayPolarizer::Reflectances( FLT nCos, FLT nIOR, FLT &nRs, FLT &nRp )
{
    FLT nCosI = ( nCos < 0.0 ) ? -nCos : nCos;

    if ( nCosI > 1.0 )
        nCosI = 1.0;

    FLT nSin2 = ( 1.0 - ( nCosI * nCosI ) ) / ( nIOR * nIOR );

    if ( nSin2 >= 1.0 )
    {
        nRs = 1.0;
        nRp = 1.0;
        return;
    }

    FLT nCosT = SQRT( 1.0 - nSin2 );
    FLT nS = ( nCosI - ( nIOR * nCosT ) ) / ( nCosI + ( nIOR * nCosT ) );
    FLT nP = ( ( nIOR * nCosI ) - nCosT ) / ( ( nIOR * nCosI ) + nCosT );

    nRs = nS * nS;
    nRp = nP * nP;
}

FLT RayPolarizer::IndexFor( FLT nF0 )
{
    FLT nRoot = SQRT( ( nF0 > 0.0 ) ? ( ( nF0 < 0.99 ) ? nF0 : 0.99 ) : 0.0 );

    return ( 1.0 + nRoot ) / ( 1.0 - nRoot );
}

FLT RayPolarizer::Reflection( const SState &oState, const CVector &oView, const CVector &oNormal, FLT nCos, FLT nIOR )
{
    FLT nRs;
    FLT nRp;

    Reflectances( nCos, nIOR, nRs, nRp );
    if ( ! ( nRs + nRp > 0.0 ) )
        return 1.0;

        // s: across the plane of incidence, which holds the ray and the
        // normal.
    CVector oWay( oView );
    CVector oUp( oNormal );
    CVector oAcross( oWay.Cross( oUp ) );

    return Factor( oState, oView, oAcross, ( nRs - nRp ) / ( nRs + nRp ) );
}

FLT RayPolarizer::SkyDegree( const CVector &oDirection, const CVector &oSun, FLT nMost )
{
    CVector oWay( oDirection );
    CVector oToSun( oSun );
    FLT     nCos = oWay.Dot( oToSun );

    return nMost * ( 1.0 - ( nCos * nCos ) ) / ( 1.0 + ( nCos * nCos ) );
}
