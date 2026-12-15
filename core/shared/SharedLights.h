/*************************************************************************
*   SharedLights                                                         *
*                                                                        *
*   Where a shadow ray aims on an area light, and how a light fades with *
*   distance, as shared code (2026-alpha-0.38.1): CSphereLight,          *
*   CRectangleLight and CLight call these, and so does the GPU backend.  *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_LIGHTS_H
#define RAY_SHARED_LIGHTS_H

#include "SharedSampling.h"

namespace RayShared
{
    enum EAttenuation { ATTENUATION_NONE = 0, ATTENUATION_INVERSE = 1, ATTENUATION_INVERSE_SQUARE = 2 };

        /// A point on the disc a ball light of nRadius about oCenter shows
        /// oFrom, through its center at right angles to the line of sight,
        /// from (nU, nV) (CSphereLight::SampleAt).
    template <class T>
    RAY_HD_INLINE TVec3<T> SphereLightPoint( const TVec3<T> &oFrom, const TVec3<T> &oCenter, T nRadius, T nU, T nV )
    {
        TVec3<T> oAxis = Sub( oCenter, oFrom );
        TVec3<T> oFirst;
        TVec3<T> oSecond;
        T        nX;
        T        nY;

        Normalize( oAxis );
        if ( Magnitude( oAxis ) == (T)0.0 )
            oAxis = Vec3<T>( 0.0, 1.0, 0.0 );
        Basis<T>( oAxis, oFirst, oSecond );
        ConcentricDisc<T>( nU, nV, nX, nY );

        TVec3<T> oAcross1 = Scale( oFirst, nX * nRadius );
        TVec3<T> oAcross2 = Scale( oSecond, nY * nRadius );
        TVec3<T> oPartway = Add( oCenter, oAcross1 );

        return Add( oPartway, oAcross2 );
    }

        /// A point on a rectangle light about oCenter spanned by oEdge1 and
        /// oEdge2, from (nU, nV) (CRectangleLight::SampleAt). FALSE for a
        /// point behind the side it faces (oEdge1 x oEdge2), which it
        /// doesn't light.
    template <class T>
    RAY_HD_INLINE bool RectangleLightPoint( const TVec3<T> &oFrom, const TVec3<T> &oCenter, const TVec3<T> &oEdge1, const TVec3<T> &oEdge2,
                                            T nU, T nV, TVec3<T> &oPoint )
    {
        TVec3<T> oFacing = Cross( oEdge1, oEdge2 );
        TVec3<T> oAway = Sub( oFrom, oCenter );

        if ( ! ( Dot( oFacing, oAway ) > (T)0.0 ) )
            return false;

        TVec3<T> oAlong1 = Scale( oEdge1, nU - (T)0.5 );
        TVec3<T> oAlong2 = Scale( oEdge2, nV - (T)0.5 );
        TVec3<T> oPartway = Add( oCenter, oAlong1 );

        oPoint = Add( oPartway, oAlong2 );
        return true;
    }

        /// What a light that fades (nAttenuation, an EAttenuation) is
        /// multiplied by at nLength from it, full at nDistance (CLight::
        /// ShadeAt).
    template <class T>
    RAY_HD_INLINE T Fade( int nAttenuation, T nDistance, T nLength )
    {
        if ( nAttenuation == ATTENUATION_NONE )
            return (T)1.0;

        T nRatio = nDistance / ( ( nLength < (T)1.0e-9 ) ? (T)1.0e-9 : nLength );

        return ( nAttenuation == ATTENUATION_INVERSE ) ? nRatio : ( nRatio * nRatio );
    }
}

#endif // RAY_SHARED_LIGHTS_H
