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
        /// The unit vectors to the light and the viewer at oEye, and their
        /// cosines with the normal of the side the viewer sees (the specular
        /// material's Facing). oNormal comes back unit length, turned to the
        /// viewer.
    template <class T>
    RAY_HD_INLINE void Facing( const TVec3<T> &oEye, const TVec3<T> &oToLight, const TVec3<T> &oAt, TVec3<T> &oNormal, TVec3<T> &oToLt,
                               TVec3<T> &oView, T &nNDotL, T &nNDotV )
    {
        oToLt = oToLight;
        oView = Vec3<T>( oEye.x - oAt.x, oEye.y - oAt.y, oEye.z - oAt.z );
        Normalize( oToLt );
        Normalize( oNormal );
        Normalize( oView );
        if ( Dot( oNormal, oView ) < (T)0.0 )
            oNormal = Scale( oNormal, (T)-1.0 );
        nNDotL = Dot( oNormal, oToLt );
        nNDotV = Dot( oNormal, oView );
    }

        /// Cook and Torrance's highlight (CSpecularMaterial): the share of a
        /// light along oToLight a surface of roughness nPower (Beckmann's m)
        /// and index nIndex sends to the viewer (its R_s), with the light's
        /// cosine in nNDotL; the highlight is the light times nNDotL R_s.
        /// FALSE for a light behind it or a surface seen edge on. oH,
        /// nVDotH and oView come back for a polarizer.
    template <class T>
    RAY_HD_INLINE bool Highlight( const TVec3<T> &oEye, const TVec3<T> &oToLight, const TVec3<T> &oAt, TVec3<T> &oNormal, T nPower, T nIndex,
                                  TVec3<T> &oH, T &nVDotH, TVec3<T> &oView, T &nNDotL, T &nRs )
    {
        TVec3<T> oToLt;
        T        nNDotV;
        T        nMSquared = nPower * nPower;

        Facing( oEye, oToLight, oAt, oNormal, oToLt, oView, nNDotL, nNDotV );
        if ( ( nNDotL <= (T)0.0 ) || ( nNDotV <= (T)0.0 ) )
            return false;
        oH = Add( oToLt, oView );
        oH = Scale( oH, (T)0.5 );
        Normalize( oH );

        T nNDotH = Dot( oNormal, oH );

        nVDotH = Dot( oView, oH );
        if ( ( nNDotH <= (T)0.0 ) || ( nVDotH <= (T)0.0 ) )
            return false;

        T nDenom = Pi<T>() * nNDotL * nNDotV;
        T nCosAlpha = nNDotH;
        T nSinAlpha = Sqrt( 1 - ( nCosAlpha * nCosAlpha ) );
        T nTanAlpha = ( nCosAlpha != (T)0.0 ) ? nSinAlpha / nCosAlpha : (T)1000000.0;
        T nD = ( (T)1.0 / ( nMSquared * Pow( nCosAlpha, (T)4.0 ) ) ) * ( Exp( -( ( nTanAlpha * nTanAlpha ) / nMSquared ) ) );
        T nGMask = (T)2.0 * ( ( nNDotH * nNDotV ) / nVDotH );
        T nGShadow = (T)2.0 * ( ( nNDotH * nNDotL ) / nVDotH );
        T nG;
        T nF;

        if ( nGMask < (T)0.0 )
            nGMask = (T)0.0;
        if ( nGShadow < (T)0.0 )
            nGShadow = (T)0.0;
        if ( ( nGMask < nGShadow ) && ( nGMask < (T)1.0 ) )
            nG = nGMask;
        else if ( ( nGShadow < nGMask ) && ( nGShadow < (T)1.0 ) )
            nG = nGShadow;
        else if ( nGShadow < (T)1.0 )
            nG = nGShadow;
        else
            nG = (T)1.0;

        T c = nVDotH;
        T g = ( nIndex * nIndex ) + ( c * c ) - (T)1.0;

        if ( g <= (T)0.0 )
            nF = (T)1.0;
        else
        {
            g = Sqrt( g );

            T gMinusc = g - c;
            T gPlusc = g + c;
            T x = ( gMinusc * gMinusc ) / ( gPlusc * gPlusc );
            T y = ( c * gPlusc ) - (T)1.0;

            y *= y;

            T z = ( c * gMinusc ) + (T)1.0;

            z *= z;
            nF = (T)0.50 * ( x * ( 1 + ( y / z ) ) );
        }
        nRs = ( nF * nD * nG ) / nDenom;
        return true;
    }

        /// The exact Fresnel reflectance of a conductor n + ik in air at an
        /// angle of cosine nCos (CMetalMaterial::Reflectance).
    template <class T>
    RAY_HD_INLINE T ConductorReflectance( T nCos, T nN, T nK )
    {
        T dCos = ( nCos < (T)0.0 ) ? -nCos : nCos;

        if ( dCos > (T)1.0 )
            dCos = (T)1.0;

        T dSin2 = (T)1.0 - ( dCos * dCos );
        T dN2 = nN * nN;
        T dK2 = nK * nK;
        T dT = dN2 - dK2 - dSin2;
        T dRoot = Sqrt( ( dT * dT ) + ( (T)4.0 * dN2 * dK2 ) );
        T dHalf = (T)0.5 * ( dRoot + dT );
        T dA = Sqrt( ( (T)0.0 < dHalf ) ? dHalf : (T)0.0 );
        T dRs = ( dRoot - ( (T)2.0 * dA * dCos ) + ( dCos * dCos ) ) / ( dRoot + ( (T)2.0 * dA * dCos ) + ( dCos * dCos ) );
        T dSinTan = ( dCos > (T)0.0 ) ? dSin2 / dCos : (T)0.0;
        T dRp = dRs * ( dRoot - ( (T)2.0 * dA * dSinTan ) + ( dSinTan * dSinTan ) ) /
                      ( dRoot + ( (T)2.0 * dA * dSinTan ) + ( dSinTan * dSinTan ) );

        if ( dCos <= (T)0.0 )
            return (T)1.0;
        return (T)0.5 * ( dRs + dRp );
    }

        /// The metal material's mirror normal: the facing normal, or a GGX
        /// microfacet about it drawn at (nU, nV) when that reflects out of
        /// the surface (CMetalMaterial::GetColor). oView and oFacing unit.
    template <class T>
    RAY_HD_INLINE TVec3<T> MetalMicro( const TVec3<T> &oView, const TVec3<T> &oFacing, T nRoughness, T nU, T nV )
    {
        if ( ! ( nRoughness > (T)0.0 ) )
            return oFacing;

        TVec3<T> oSample = Microfacet<T>( oFacing, nRoughness, nU, nV );
        TVec3<T> oStep = Scale( oSample, (T)2.0 * Dot( oSample, oView ) );
        TVec3<T> oRough = Sub( oView, oStep );

        return ( Dot( oRough, oFacing ) > (T)0.0 ) ? oSample : oFacing;
    }
}

#endif // RAY_SHARED_MATERIALS_H
