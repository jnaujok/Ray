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
    enum EProfile { PROFILE_SMOOTHSTEP = 0, PROFILE_LINEAR, PROFILE_COSINE, PROFILE_GAUSSIAN, PROFILE_FRESNEL, PROFILE_TABLE };

    template <class T> RAY_HD_INLINE T Smooth( T nT )
    {
        return nT * nT * ( (T)3.0 - ( (T)2.0 * nT ) );
    }

        /// A beam's brightness at an angle of cosine nCos from its axis
        /// (CLight::ProfileFactor): the edge's fall over nFalloff degrees
        /// inside nAngle, times the profile's shape inside the cone.
    template <class T>
    RAY_HD_INLINE T ProfileFactor( T nCos, T nAngle, T nFalloff, int nProfile, T nExponent, T nSpread, T nHotspot, T nRim, const T *anTable,
                                   int nTable )
    {
        T nOuter = Cos( nAngle * Pi<T>() / (T)180.0 );
        T nInner = Cos( ( nAngle - nFalloff ) * Pi<T>() / (T)180.0 );
        T nEdge;

        if ( nCos <= nOuter )
            return (T)0.0;
        if ( nCos >= nInner )
            nEdge = (T)1.0;
        else
        {
            T nT = ( nCos - nOuter ) / ( nInner - nOuter );

            nEdge = ( nProfile == PROFILE_LINEAR ) ? nT : Smooth( nT );
        }
        if ( nProfile == PROFILE_SMOOTHSTEP || nProfile == PROFILE_LINEAR )
            return nEdge;

        T nTheta = Acos( ( nCos < (T)1.0 ) ? nCos : (T)1.0 ) * (T)180.0 / Pi<T>();
        T nShape = (T)1.0;

        if ( nProfile == PROFILE_COSINE )
            nShape = Pow( nCos, nExponent );
        else if ( nProfile == PROFILE_GAUSSIAN )
        {
            T nWidth = ( nSpread > (T)0.0 ) ? nSpread : ( nAngle / (T)3.0 );

            nShape = Exp( (T)-0.5 * ( ( nTheta / nWidth ) * ( nTheta / nWidth ) ) );
        }
        else if ( nProfile == PROFILE_FRESNEL )
        {
            T nCenter = ( nHotspot > (T)0.0 ) ? nHotspot : ( nAngle / (T)3.0 );
            T nT = ( nTheta - nCenter ) / nCenter;

            if ( nT <= (T)0.0 )
                nShape = (T)1.0;
            else if ( nT >= (T)1.0 )
                nShape = nRim;
            else
                nShape = (T)1.0 - ( ( (T)1.0 - nRim ) * Smooth( nT ) );
        }
        else if ( nProfile == PROFILE_TABLE )
        {
            if ( nTable == 1 )
                nShape = anTable[ 0 ];
            else if ( nTable > 0 )
            {
                T   nPlace = ( nTheta / nAngle ) * (T)( nTable - 1 );
                int nIndex = (int)Floor( nPlace );

                if ( nIndex >= nTable - 1 )
                    nShape = anTable[ nTable - 1 ];
                else
                {
                    T nPart = nPlace - nIndex;

                    nShape = anTable[ nIndex ] + ( nPart * ( anTable[ nIndex + 1 ] - anTable[ nIndex ] ) );
                }
            }
        }
        return nShape * nEdge;
    }

        /// A spot light's cosine from its axis oDirection to a point it
        /// lights along oToLight (to the light).
    template <class T>
    RAY_HD_INLINE T SpotCos( const TVec3<T> &oDirection, const TVec3<T> &oToLight )
    {
        TVec3<T> oAxis = Normalized( oDirection );
        TVec3<T> oFromLight = Normalized( Scale( oToLight, (T)-1.0 ) );

        return Dot( oAxis, oFromLight );
    }

        /// A point on the sun's disc (of nAngle degrees across), nFar from
        /// oFrom, toward which it shines along oDirection
        /// (CDirectionalLight::SampleAt).
    template <class T>
    RAY_HD_INLINE TVec3<T> SunPoint( const TVec3<T> &oFrom, const TVec3<T> &oDirection, T nAngle, T nFar, T nU, T nV )
    {
        TVec3<T> oAxis = Scale( oDirection, (T)-1.0 );
        TVec3<T> oFirst;
        TVec3<T> oSecond;
        T        nX;
        T        nY;
        T        nRadius = nFar * Tan( nAngle * (T)0.5 * Pi<T>() / (T)180.0 );

        Normalize( oAxis );
        Basis<T>( oAxis, oFirst, oSecond );
        ConcentricDisc<T>( nU, nV, nX, nY );

        TVec3<T> oOut = Scale( oAxis, nFar );
        TVec3<T> oCenter = Add( oFrom, oOut );
        TVec3<T> oAcross1 = Scale( oFirst, nX * nRadius );
        TVec3<T> oAcross2 = Scale( oSecond, nY * nRadius );
        TVec3<T> oPartway = Add( oCenter, oAcross1 );

        return Add( oPartway, oAcross2 );
    }
}

#endif // RAY_SHARED_LIGHTS_H
