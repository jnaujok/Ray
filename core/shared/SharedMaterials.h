/*************************************************************************
*   SharedMaterials                                                      *
*                                                                        *
*   The matte, mirror, glass and glow materials' math, as shared code    *
*   (2026-alpha-0.38.1): CDiffuseMaterial, CReflectiveMaterial,          *
*   CTransparentMaterial and CGlowMaterial call these, and so does the   *
*   GPU backend. Each is the CPU's own arithmetic, in its order.         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_MATERIALS_H
#define RAY_SHARED_MATERIALS_H

#include "SharedSampling.h"

namespace RayShared
{
        /// The cosine between the light (along oToLight) and the normal of
        /// the side a viewer at oEye sees of the point oAt. oNormal comes
        /// back unit length and turned toward the viewer.
    template <class T>
    RAY_HD_INLINE T IncidentCos( const TVec3<T> &oEye, const TVec3<T> &oToLight, const TVec3<T> &oAt, TVec3<T> &oNormal )
    {
        TVec3<T> oToLt = oToLight;
        TVec3<T> oView = Vec3<T>( oAt.x - oEye.x, oAt.y - oEye.y, oAt.z - oEye.z );

        Normalize( oToLt );
        Normalize( oNormal );
        if ( Dot( oNormal, oView ) > (T)0.0 )
            oNormal = Scale( oNormal, (T)-1.0 );
        return Dot( oNormal, oToLt );
    }

        /// A matte surface of color oAlbedo lit by oLight along oToLight,
        /// seen from oEye (CDiffuseMaterial): the light times the cosine
        /// times the color, nothing from behind.
    template <class T>
    RAY_HD_INLINE TColor<T> DiffuseLit( const TVec3<T> &oEye, const TColor<T> &oLight, const TVec3<T> &oToLight, const TVec3<T> &oAt,
                                        TVec3<T> &oNormal, const TColor<T> &oAlbedo )
    {
        if ( IsBlack( oLight ) )
            return Color<T>( 0.0, 0.0, 0.0 );

        T nIncidentCos = IncidentCos( oEye, oToLight, oAt, oNormal );

        if ( nIncidentCos >= (T)0.0 )
            return Mul( Scale( oLight, nIncidentCos ), oAlbedo );
        return Color<T>( 0.0, 0.0, 0.0 );
    }

        /// The mirror direction R = V - 2 ( N.V ) N of the unit view
        /// direction oView about the unit oNormal, whichever way it faces.
    template <class T>
    RAY_HD_INLINE TVec3<T> MirrorDirection( const TVec3<T> &oView, const TVec3<T> &oNormal )
    {
        TVec3<T> o2N = Scale( oNormal, (T)2.0 * Dot( oNormal, oView ) );

        return Sub( oView, o2N );
    }

        /// A rough mirror's direction (CReflectiveMaterial): the mirror
        /// direction about a GGX microfacet normal drawn at (nU, nV), unless
        /// that would go into the surface, when the plain mirror direction
        /// oMirror stands. oView and oNormal are unit length.
    template <class T>
    RAY_HD_INLINE TVec3<T> RoughMirror( const TVec3<T> &oView, const TVec3<T> &oNormal, const TVec3<T> &oMirror, T nRoughness, T nU, T nV )
    {
        TVec3<T> oFacing = oNormal;

        if ( Dot( oFacing, oView ) > (T)0.0 )
            oFacing = Scale( oFacing, (T)-1.0 );

        TVec3<T> oMicro = Microfacet<T>( oFacing, nRoughness, nU, nV );
        TVec3<T> oStep = Scale( oMicro, (T)2.0 * Dot( oMicro, oView ) );
        TVec3<T> oRough = Sub( oView, oStep );

        return ( Dot( oRough, oFacing ) > (T)0.0 ) ? oRough : oMirror;
    }

        /// Snell's law (CTransparentMaterial::Refract): the direction a
        /// ray along oView goes on in through a surface of normal oNormal
        /// into glass of index nIndex, or out of it. FALSE past the critical
        /// angle, with the reflected direction in oTransmit.
    template <class T>
    RAY_HD_INLINE bool Refract( TVec3<T> oView, TVec3<T> oNormal, T nIndex, TVec3<T> &oTransmit )
    {
        T nIOR;
        T nCosTheta1;
        T nCosTheta2;

        Normalize( oNormal );
        Normalize( oView );
        nCosTheta1 = -Dot( oNormal, oView );
        if ( nCosTheta1 >= (T)0.0 )
            nIOR = (T)1.0 / nIndex;
        else
        {
            nIOR = nIndex;
            oNormal = Scale( oNormal, (T)-1.0 );
            nCosTheta1 = -nCosTheta1;
        }
        nCosTheta2 = (T)1.0 - ( nIOR * nIOR * ( (T)1.0 - ( nCosTheta1 * nCosTheta1 ) ) );
        if ( nCosTheta2 < (T)0.0 )
        {
            TVec3<T> oStep = Scale( oNormal, (T)2.0 * nCosTheta1 );

            oTransmit = Add( oView, oStep );
            return false;
        }

        TVec3<T> oViewStep = Scale( oView, nIOR );

        nCosTheta2 = Sqrt( nCosTheta2 );

        TVec3<T> oStep = Scale( oNormal, ( nIOR * nCosTheta1 ) - nCosTheta2 );

        oTransmit = Add( oViewStep, oStep );
        return true;
    }

        /// Light left after nDistance through glass whose attenuationColor
        /// oLeft is what is left after nWhole (CTransparentMaterial::
        /// Attenuation): oLeft to the power nDistance / nWhole.
    template <class T>
    RAY_HD_INLINE TColor<T> Attenuation( const TColor<T> &oLeft, T nDistance, T nWhole )
    {
        T nPower = nDistance / nWhole;

        return Color<T>( Pow( oLeft.r, nPower ), Pow( oLeft.g, nPower ), Pow( oLeft.b, nPower ) );
    }

        /// A glow's intensity dimmed toward its outline by nEdge (0 to 1),
        /// by the cosine between the line of sight oView and the surface's
        /// normal oNormal (CGlowMaterial).
    template <class T>
    RAY_HD_INLINE T GlowEdge( T nIntensity, T nEdge, const TVec3<T> &oView, const TVec3<T> &oNormal )
    {
        if ( ! ( nEdge > (T)0.0 ) )
            return nIntensity;

        T nLengths = Magnitude( oView ) * Magnitude( oNormal );
        T nCos = ( nLengths > (T)0.0 ) ? Abs( Dot( oView, oNormal ) ) / nLengths : (T)1.0;

        if ( nCos > (T)1.0 )
            nCos = (T)1.0;
        return nIntensity * ( (T)1.0 - nEdge + ( nEdge * nCos ) );
    }

        /// The path integrator's Russian roulette (CObjects::PathBounce):
        /// the chance a path goes on from a surface whose brightest albedo
        /// channel is nAlbedo, at least 1 in 20 and at most certain.
    template <class T>
    RAY_HD_INLINE T RouletteChance( T nAlbedo )
    {
        return ( nAlbedo > (T)1.0 ) ? (T)1.0 : ( nAlbedo < (T)0.05 ) ? (T)0.05 : nAlbedo;
    }
}

#endif // RAY_SHARED_MATERIALS_H
