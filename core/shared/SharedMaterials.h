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

        /// Schlick's Fresnel term for a reflectance of nF0 face on
        /// (CPbrMaterial::Schlick).
    template <class T>
    RAY_HD_INLINE T PbrSchlick( T nF0, T nCos )
    {
        T nClamped = ( nCos < (T)0.0 ) ? (T)0.0 : ( nCos > (T)1.0 ) ? (T)1.0 : nCos;
        T nOne = (T)1.0 - nClamped;
        T nFifth = nOne * nOne * nOne * nOne * nOne;

        return nF0 + ( ( (T)1.0 - nF0 ) * nFifth );
    }

        /// The GGX highlight (times pi, Ray's units, and the cosine to the
        /// light) for these cosines and alpha, without Fresnel; alpha at
        /// least 0.05 (CPbrMaterial::Highlight).
    template <class T>
    RAY_HD_INLINE T PbrHighlight( T nNDotL, T nNDotV, T nNDotH, T nAlpha )
    {
        if ( nNDotL <= (T)0.0 || nNDotV <= (T)0.0 || nNDotH <= (T)0.0 )
            return (T)0.0;

        T nA = ( nAlpha > (T)0.05 ) ? nAlpha : (T)0.05;
        T nA2 = nA * nA;
        T nCosH2 = nNDotH * nNDotH;
        T nDen = ( nCosH2 * ( nA2 - (T)1.0 ) ) + (T)1.0;
        T nD = nA2 / ( (T)3.14159265358979323846 * nDen * nDen );
        T nVis = (T)0.5 / ( ( nNDotL * Sqrt( ( nNDotV * nNDotV * ( (T)1.0 - nA2 ) ) + nA2 ) ) + ( nNDotV * Sqrt( ( nNDotL * nNDotL * ( (T)1.0 - nA2 ) ) + nA2 ) ) );

        return (T)3.14159265358979323846 * nD * nVis * nNDotL;
    }

        /// A metallic-roughness surface lit along oToLight, seen from oEye
        /// (CPbrMaterial::GetColor with a light), first its facing: the unit
        /// view and light directions and the normal turned toward the eye.
        /// FALSE where the light or the eye is behind it.
    template <class T>
    RAY_HD_INLINE bool PbrFacing( const TVec3<T> &oEye, const TVec3<T> &oToLight, const TVec3<T> &oAt, const TVec3<T> &oNormal, TVec3<T> &oView,
                                  TVec3<T> &oToLt, TVec3<T> &oFacing, T &nNDotL, T &nNDotV )
    {
        oView = Normalized( Sub( oEye, oAt ) );
        oToLt = Normalized( oToLight );
        oFacing = Normalized( oNormal );
        if ( Dot( oFacing, oView ) < (T)0.0 )
            oFacing = Scale( oFacing, (T)-1.0 );
        nNDotL = Dot( oFacing, oToLt );
        nNDotV = Dot( oFacing, oView );
        return ! ( nNDotL <= (T)0.0 || nNDotV <= (T)0.0 );
    }

        /// Then the light it sends back, for its settings at the point:
        /// the diffuse part (what the clear reflection lets through, of the
        /// dielectric's share) and the highlight (none for a gather ray).
        /// fnPolarized( oView, oHalf, nVDotH ) gives a polarizer's share of
        /// the dielectric's highlight (1 without one), asked only where
        /// there is a highlight.
    template <class T, class FPolarized>
    RAY_HD_INLINE TColor<T> PbrLit( const TVec3<T> &oView, const TVec3<T> &oToLt, const TVec3<T> &oFacing, T nNDotL, T nNDotV, const TColor<T> &oLight,
                                    const TColor<T> &oColor, T nMetallic, T nRoughness, T nIOR, bool bGather, FPolarized fnPolarized )
    {
        T        nRatio = ( nIOR - (T)1.0 ) / ( nIOR + (T)1.0 );
        T        nF0 = nRatio * nRatio;
        TVec3<T> oHalf = Add( oToLt, oView );

        Normalize( oHalf );

        T nVDotH = Dot( oView, oHalf );
        T nDielectric = PbrSchlick( nF0, nVDotH );
        T nDiffuse = ( (T)1.0 - nMetallic ) * ( (T)1.0 - nDielectric ) * nNDotL;
        T nSpecular = bGather ? (T)0.0 : PbrHighlight( nNDotL, nNDotV, Dot( oFacing, oHalf ), nRoughness * nRoughness );
        T anBase[ 3 ] = { oColor.r, oColor.g, oColor.b };
        T anLight[ 3 ] = { oLight.r, oLight.g, oLight.b };
        T anOut[ 3 ];
        T nPolarized = (T)1.0;

        if ( nSpecular > (T)0.0 )
            nPolarized = fnPolarized( oView, oHalf, nVDotH );
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
        {
            T nF = ( nDielectric * ( (T)1.0 - nMetallic ) * nPolarized ) + ( PbrSchlick( anBase[ nChannel ], nVDotH ) * nMetallic );

            anOut[ nChannel ] = anLight[ nChannel ] * ( ( anBase[ nChannel ] * nDiffuse ) + ( nF * nSpecular ) );
        }
        return Color<T>( anOut[ 0 ], anOut[ 1 ], anOut[ 2 ] );
    }

        /// A metallic-roughness surface's clear reflection (CPbrMaterial::
        /// GetColor without a light) about oMicro, the facing normal or a
        /// microfacet's (MetalMicro, with alpha = roughness squared), for
        /// the unit view direction oView (eye to surface): its reflectance
        /// each channel, the dielectric's share and the cosine, and the
        /// largest of the three (0: nothing to trace).
    template <class T>
    RAY_HD_INLINE T PbrMirror( const TVec3<T> &oView, const TVec3<T> &oMicro, const TColor<T> &oColor, T nMetallic, T nIOR, T anF[ 3 ], T &nDielectric,
                               T &nCos )
    {
        T nRatio = ( nIOR - (T)1.0 ) / ( nIOR + (T)1.0 );
        T nF0 = nRatio * nRatio;
        T nMost = (T)0.0;

        nCos = -Dot( oMicro, oView );
        nDielectric = PbrSchlick( nF0, nCos );
        anF[ 0 ] = oColor.r;
        anF[ 1 ] = oColor.g;
        anF[ 2 ] = oColor.b;
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
        {
            T nMetal = PbrSchlick( anF[ nChannel ], nCos );

            anF[ nChannel ] = ( nDielectric * ( (T)1.0 - nMetallic ) ) + ( nMetal * nMetallic );
            if ( anF[ nChannel ] > nMost )
                nMost = anF[ nChannel ];
        }
        return nMost;
    }

        /// A printed surface's normal tilted by its bead (CPrintedMaterial::
        /// Tilted, 2026-alpha-0.38.4.24): oPoint where the layers are
        /// measured, along oAxis in layers nLayerHeight apart, the slope
        /// nBead times the bead's, down oSceneAxis (the axis in the scene).
    template <class T>
    RAY_HD_INLINE TVec3<T> PrintedTilt( const TVec3<T> &oPoint, const TVec3<T> &oAxis, const TVec3<T> &oSceneAxis, T nLayerHeight, T nBead,
                                        const TVec3<T> &oNormal )
    {
        T nAlong = Dot( oPoint, oAxis ) / nLayerHeight;
        T nFraction = nAlong - Floor( nAlong );
        T nSlope = nBead * ( (T)-4.0 * ( ( (T)2.0 * nFraction ) - (T)1.0 ) );

            // The height's gradient, along the surface only; the normal tilts
            // down it.
        T nLength = Magnitude( oNormal );

        if ( nLength == (T)0.0 )
            return oNormal;

        TVec3<T> oUnit = Scale( oNormal, (T)1.0 / nLength );
        TVec3<T> oGradient = Scale( oSceneAxis, nSlope );
        TVec3<T> oNormalPart = Scale( oUnit, Dot( oGradient, oUnit ) );
        TVec3<T> oAlong = Sub( oGradient, oNormalPart );
        TVec3<T> oTilted = Sub( oUnit, oAlong );

        Normalize( oTilted );
        return oTilted;
    }

        /// Burley's normalized diffusion profile R(r) for spread d
        /// (CSubsurfaceMaterial::Profile, 2026-alpha-0.38.4.24).
    template <class T>
    RAY_HD_INLINE T SubsurfaceProfile( T nR, T nD )
    {
        if ( ! ( nR > (T)0.0 ) || ! ( nD > (T)0.0 ) )
            return (T)0.0;
        return ( Exp( -nR / nD ) + Exp( -nR / ( (T)3.0 * nD ) ) ) / ( (T)8.0 * Pi<T>() * nD * nR );
    }

        /// Its chance per unit distance when sampled, 2 pi r R(r)
        /// (CSubsurfaceMaterial::ProfileChance).
    template <class T>
    RAY_HD_INLINE T SubsurfaceProfileChance( T nR, T nD )
    {
        if ( ! ( nR >= (T)0.0 ) || ! ( nD > (T)0.0 ) )
            return (T)0.0;
        return ( Exp( -nR / nD ) + Exp( -nR / ( (T)3.0 * nD ) ) ) / ( (T)4.0 * nD );
    }

        /// A distance drawn from the profile with nU in [0, 1): a quarter an
        /// exponential of scale d, three quarters one of scale 3d
        /// (CSubsurfaceMaterial::SampleProfile).
    template <class T>
    RAY_HD_INLINE T SubsurfaceSample( T nU, T nD )
    {
        if ( nU < (T)0.25 )
            return -nD * Log( (T)1.0 - ( nU * (T)4.0 ) );
        return (T)-3.0 * nD * Log( (T)1.0 - ( ( nU - (T)0.25 ) / (T)0.75 ) );
    }

        /// The chance of a probe along one of the three axes aoAxes finding
        /// a point at offset oOffset from the shaded point whose normal is
        /// oNormalAt, per unit of surface there, the probes' distances drawn
        /// for each color in turn (spreads anD).
    template <class T>
    RAY_HD_INLINE T SubsurfaceProbeChance( const TVec3<T> &oOffset, const TVec3<T> &oNormalAt, const TVec3<T> *aoAxes, const T *anD )
    {
        const T anAxis[ 3 ] = { (T)0.75, (T)0.125, (T)0.125 };
        T       nChance = (T)0.0;

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            T nAlong = Dot( oOffset, aoAxes[ nAxis ] );
            T nRest = Dot( oOffset, oOffset ) - ( nAlong * nAlong );
            T nAcross = Sqrt( ( nRest > (T)0.0 ) ? nRest : (T)0.0 );
            T nFacing = Abs( Dot( oNormalAt, aoAxes[ nAxis ] ) );
            T nDisc = (T)0.0;

            if ( nAcross < (T)1e-12 )
                nAcross = (T)1e-12;
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                nDisc += SubsurfaceProfileChance<T>( nAcross, anD[ nChannel ] ) / (T)3.0;
            nChance += anAxis[ nAxis ] * nFacing * nDisc / ( (T)2.0 * Pi<T>() * nAcross );
        }
        return nChance;
    }

        /// The regolith material's brightness factor (CRegolithMaterial::
        /// Factor) for cosines nMu0 (light) and nMu (viewer) and phase angle
        /// nPhase: Lommel-Seeliger with Hapke's opposition surge of strength
        /// nSurge and width nWidth, blended with Oren-Nayar's model of
        /// roughness nOrenNayar (0: off) by nWeight, which also needs the
        /// cosine of the azimuth between light and viewer (2026-alpha-0.38.4.24).
    template <class T>
    RAY_HD_INLINE T RegolithFactor( T nMu0, T nMu, T nPhase, T nCosAzimuth, T nSurge, T nWidth, T nOrenNayar, T nWeight )
    {
        if ( ! ( nMu0 > (T)0.0 ) || ( nMu0 + nMu ) <= (T)0.0 )
            return (T)0.0;
        if ( nMu < (T)0.0 )
            nMu = (T)0.0;

        T nSurgeNow = nSurge / ( (T)1.0 + Tan( (T)0.5 * nPhase ) / nWidth );

        if ( ! ( nOrenNayar > (T)0.0 ) )
            return ( ( (T)2.0 * nMu0 / ( nMu0 + nMu ) ) * ( (T)1.0 + nSurgeNow ) / ( (T)1.0 + nSurge ) );

            // Oren-Nayar's qualitative model, scaled so it is 1 seen and lit
            // straight on (as the Lommel-Seeliger term is), then blended.
        T nSigma2 = nOrenNayar * nOrenNayar;
        T nA = (T)1.0 - (T)0.5 * nSigma2 / ( nSigma2 + (T)0.33 );
        T nB = (T)0.45 * nSigma2 / ( nSigma2 + (T)0.09 );
        T nThetaI = Acos( ( nMu0 > (T)1.0 ? (T)1.0 : nMu0 ) );
        T nThetaR = Acos( ( nMu > (T)1.0 ? (T)1.0 : nMu ) );
        T nAlpha = ( nThetaI > nThetaR ) ? nThetaI : nThetaR;
        T nBeta = ( nThetaI > nThetaR ) ? nThetaR : nThetaI;
        T nCos = ( nCosAzimuth > (T)0.0 ) ? nCosAzimuth : (T)0.0;
        T nOren = nMu0 * ( nA + nB * nCos * Sin( nAlpha ) * Tan( nBeta ) ) / nA;
        T nLommel = (T)2.0 * nMu0 / ( nMu0 + nMu );

        return ( ( ( (T)1.0 - nWeight ) * nLommel + nWeight * nOren ) * ( (T)1.0 + nSurgeNow ) / ( (T)1.0 + nSurge ) );
    }

        /// A regolith surface of color oColor lit by oLight along oToLight,
        /// seen from oEye (CRegolithMaterial::GetColor with a light).
    template <class T>
    RAY_HD_INLINE TColor<T> RegolithLit( const TVec3<T> &oEye, const TColor<T> &oLight, const TVec3<T> &oToLight, const TVec3<T> &oAt,
                                         const TVec3<T> &oNormal, const TColor<T> &oColor, T nSurge, T nWidth, T nOrenNayar, T nWeight )
    {
        if ( IsBlack( oLight ) )
            return Color<T>( 0.0, 0.0, 0.0 );

            // The unit vectors to the light and the eye, and the unit normal
            // of the side the eye sees.
        TVec3<T> oToLt = oToLight;
        TVec3<T> oToEye = Vec3<T>( oEye.x - oAt.x, oEye.y - oAt.y, oEye.z - oAt.z );
        TVec3<T> oNrm = oNormal;

        Normalize( oToLt );
        Normalize( oToEye );
        Normalize( oNrm );
        if ( Dot( oNrm, oToEye ) < (T)0.0 )
            oNrm = Scale( oNrm, (T)-1.0 );

        T nMu0 = Dot( oNrm, oToLt );
        T nMu = Dot( oNrm, oToEye );
        T nCos = Dot( oToLt, oToEye );

        if ( nCos > (T)1.0 )
            nCos = (T)1.0;
        if ( nCos < (T)-1.0 )
            nCos = (T)-1.0;

        T nCosAz = (T)0.0;

        if ( nOrenNayar > (T)0.0 )
        {
                // The azimuth between light and viewer about the normal.
            TVec3<T> oLp = Sub( oToLt, Scale( oNrm, nMu0 ) );
            TVec3<T> oVp = Sub( oToEye, Scale( oNrm, nMu ) );
            T        nLen = Magnitude( oLp ) * Magnitude( oVp );

            nCosAz = ( nLen > (T)1e-12 ) ? Dot( oLp, oVp ) / nLen : (T)0.0;
        }

        T nFactor = RegolithFactor<T>( nMu0, nMu, Acos( nCos ), nCosAz, nSurge, nWidth, nOrenNayar, nWeight );

        if ( ! ( nFactor > (T)0.0 ) )
            return Color<T>( 0.0, 0.0, 0.0 );
        return Mul( Scale( oLight, nFactor ), oColor );
    }
}

#endif // RAY_SHARED_MATERIALS_H
