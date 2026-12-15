/*************************************************************************
*   SharedBridge                                                         *
*                                                                        *
*   Between the CPU's classes (CVector, CColor) and the shared code's    *
*   plain structs (core/shared/, 2026-alpha-0.38.1). Copies only: no     *
*   arithmetic, so the numbers cross exactly.                            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SHAREDBRIDGE_H__
#define __SHAREDBRIDGE_H__

#include "Globals.h"
#include "Vector.h"
#include "Color.h"
#include "RayShared.h"

namespace RayBridge
{
    typedef RayShared::TVec3<FLT>   SVec;
    typedef RayShared::TColor<FLT>  SColor;

    inline SVec     Vec( const CVector &oVector )
    {
        CVector oCopy( oVector );

        return RayShared::Vec3<FLT>( oCopy.GetX(), oCopy.GetY(), oCopy.GetZ() );
    }
    inline SVec     Vec( FLT nX, FLT nY, FLT nZ ) { return RayShared::Vec3<FLT>( nX, nY, nZ ); }
    inline CVector  Vector( const SVec &oVector ) { return CVector( oVector.x, oVector.y, oVector.z ); }
    inline SColor   Col( const CColor &oColor )
    {
        CColor oCopy( oColor );

        return RayShared::Color<FLT>( oCopy.GetR(), oCopy.GetG(), oCopy.GetB() );
    }
    inline CColor   Color( const SColor &oColor ) { return CColor( oColor.r, oColor.g, oColor.b ); }
}

#endif // __SHAREDBRIDGE_H__
