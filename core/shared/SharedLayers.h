/*************************************************************************
*   SharedLayers                                                         *
*                                                                        *
*   A layered material's math as shared code (2026-alpha-0.38.4.5): a    *
*   clear coat's and a thin film's reflectance, the sheen's lobe and the *
*   share of light it takes, and what the layers make of the light the   *
*   base materials send back (CLayeredMaterial). The film's color sums  *
*   32 wavelengths, each weighed by RaySpectrum::Weights, and the sheen  *
*   reads a table of its albedo: both are worked out on the host and     *
*   given here. Each step is the CPU's own arithmetic, in its order.     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_LAYERS_H
#define RAY_SHARED_LAYERS_H

#include "RayShared.h"
#include "SharedMaterials.h"

namespace RayShared
{
        // How many wavelengths a film's color is worked out at, and the
        // sheen albedo table's size: view cosines by roughnesses.
    enum { FILM_WAVELENGTHS = 32, SHEEN_COSINES = 32, SHEEN_ROUGHNESSES = 16 };

        /// The layers' settings at one point (CLayeredMaterial::Settings).
    template <class T>
    struct TLayerAt
    {
        int         bCoat;              // the material has a coat
        int         bFilm;              // and a film
        T           nTopWeight;         // how much of the top interface there is (0: none)
        T           nCoatIOR;
        T           nRoughness;         // the top interface's roughness
        T           nFilmWeight;
        T           nThickness;
        T           nFilmIOR;
        T           nOver;              // the index under the film
        TColor<T>   oTint;              // what the coat's tint does to the light through it
        TColor<T>   oSheen;             // black: no sheen
        T           nSheenRoughness;
    };

    template <class T> RAY_HD_INLINE T LayerClamp01( T nValue )
    {
        return ( nValue < (T)0.0 ) ? (T)0.0 : ( nValue > (T)1.0 ) ? (T)1.0 : nValue;
    }

    template <class T> RAY_HD_INLINE T LayerMaxOf( const TColor<T> &oColor )
    {
        T nMax = oColor.r;

        if ( oColor.g > nMax )
            nMax = oColor.g;
        if ( oColor.b > nMax )
            nMax = oColor.b;
        return nMax;
    }

        /// An interface's amplitude reflection coefficients from index nNI
        /// to nNJ, for the cosines on either side.
    template <class T> RAY_HD_INLINE void LayerAmplitudes( T nNI, T nCosI, T nNJ, T nCosJ, T &nS, T &nP )
    {
        T nSDen = ( nNI * nCosI ) + ( nNJ * nCosJ );
        T nPDen = ( nNJ * nCosI ) + ( nNI * nCosJ );

        nS = ( nSDen != (T)0.0 ) ? ( ( nNI * nCosI ) - ( nNJ * nCosJ ) ) / nSDen : (T)1.0;
        nP = ( nPDen != (T)0.0 ) ? ( ( nNJ * nCosI ) - ( nNI * nCosJ ) ) / nPDen : (T)1.0;
    }

        /// The cosine of the refracted angle in index nTo for light at
        /// cosine nCos in air; -1 if it can't get in.
    template <class T> RAY_HD_INLINE T LayerRefracted( T nCos, T nTo )
    {
        T nSin2 = ( (T)1.0 - ( nCos * nCos ) ) / ( nTo * nTo );

        return ( nSin2 >= (T)1.0 ) ? (T)-1.0 : Sqrt( (T)1.0 - nSin2 );
    }

        /// A dielectric interface's reflectance, air to index nIOR, at a
        /// cosine (CLayeredMaterial::Reflectance).
    template <class T> RAY_HD_INLINE T LayerReflectance( T nCos, T nIOR )
    {
        T nC = ( nCos < (T)0.0 ) ? -nCos : nCos;

        if ( nC > (T)1.0 )
            nC = (T)1.0;

        T nIn = LayerRefracted( nC, nIOR );

        if ( nIn < (T)0.0 )
            return (T)1.0;

        T nS, nP;

        LayerAmplitudes( (T)1.0, nC, nIOR, nIn, nS, nP );
        return (T)0.5 * ( ( nS * nS ) + ( nP * nP ) );
    }

        /// A thin film's reflectance at one wavelength (Airy's sum, both
        /// polarizations; CLayeredMaterial::FilmReflectance).
    template <class T> RAY_HD_INLINE T FilmReflectance( T nCos, T nFilm, T nThickness, T nOver, T nWavelength )
    {
        T nC = ( nCos < (T)0.0 ) ? -nCos : nCos;

        if ( nC > (T)1.0 )
            nC = (T)1.0;

        T nCosFilm = LayerRefracted( nC, nFilm );
        T nCosOver = LayerRefracted( nC, nOver );

        if ( nCosFilm < (T)0.0 || nCosOver < (T)0.0 )
            return (T)1.0;

        T nS01, nP01, nS12, nP12;

        LayerAmplitudes( (T)1.0, nC, nFilm, nCosFilm, nS01, nP01 );
        LayerAmplitudes( nFilm, nCosFilm, nOver, nCosOver, nS12, nP12 );

        T nPhase = (T)4.0 * (T)3.14159265358979323846 * nFilm * nThickness * nCosFilm / nWavelength;
        T nCosPhase = Cos( nPhase );
        T anR[ 2 ];
        T anA[ 2 ] = { nS01, nP01 };
        T anB[ 2 ] = { nS12, nP12 };

        for ( int nPolar = 0; nPolar < 2; nPolar++ )
        {
            T nA = anA[ nPolar ], nB = anB[ nPolar ];
            T nNumerator = ( nA * nA ) + ( nB * nB ) + ( (T)2.0 * nA * nB * nCosPhase );
            T nDenominator = (T)1.0 + ( nA * nA * nB * nB ) + ( (T)2.0 * nA * nB * nCosPhase );

            anR[ nPolar ] = ( nDenominator > (T)0.0 ) ? nNumerator / nDenominator : (T)1.0;
        }
        return (T)0.5 * ( anR[ 0 ] + anR[ 1 ] );
    }

        /// A thin film's color: its reflectance at FILM_WAVELENGTHS
        /// wavelengths (anWavelengths), each weighed by its red, green and
        /// blue (anWeights, three a wavelength), averaged (CLayeredMaterial::
        /// FilmColor).
    template <class T, class W> RAY_HD_INLINE void FilmColor( T nCos, T nFilm, T nThickness, T nOver, const W *anWavelengths, const W *anWeights,
                                                               T anRGB[ 3 ] )
    {
        T anSum[ 3 ] = { (T)0.0, (T)0.0, (T)0.0 };

        for ( int nAt = 0; nAt < FILM_WAVELENGTHS; nAt++ )
        {
            T nR = FilmReflectance( nCos, nFilm, nThickness, nOver, (T)anWavelengths[ nAt ] );

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                anSum[ nChannel ] += nR * (T)anWeights[ ( nAt * 3 ) + nChannel ];
        }
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anRGB[ nChannel ] = LayerClamp01( anSum[ nChannel ] / (T)FILM_WAVELENGTHS );
    }

        /// Estevez and Kulla's "Charlie" sheen lobe with Ashikhmin's
        /// visibility, times pi for Ray's units (CLayeredMaterial::Sheen).
    template <class T> RAY_HD_INLINE T SheenLobe( T nNDotL, T nNDotV, T nNDotH, T nRoughness )
    {
        if ( nNDotL <= (T)0.0 || nNDotV <= (T)0.0 )
            return (T)0.0;

        T nRough = ( nRoughness < (T)0.07 ) ? (T)0.07 : nRoughness;
        T nInvAlpha = (T)1.0 / ( nRough * nRough );
        T nSin2 = (T)1.0 - ( nNDotH * nNDotH );

        if ( nSin2 < (T)0.0 )
            nSin2 = (T)0.0;

        T nD = ( (T)2.0 + nInvAlpha ) * Pow( nSin2, (T)0.5 * nInvAlpha ) / ( (T)2.0 * (T)3.14159265358979323846 );
        T nV = (T)1.0 / ( (T)4.0 * ( nNDotL + nNDotV - ( nNDotL * nNDotV ) ) );

        return (T)3.14159265358979323846 * nD * nV;
    }

        /// The sheen's directional albedo, read bilinearly from its table
        /// (SHEEN_COSINES rows of SHEEN_ROUGHNESSES; CLayeredMaterial::
        /// SheenAlbedo).
    template <class T, class W> RAY_HD_INLINE T SheenAlbedo( const W *anTable, T nCos, T nRoughness )
    {
        T   nC = LayerClamp01( Abs( nCos ) ) * SHEEN_COSINES - (T)0.5;
        T   nR = LayerClamp01( nRoughness ) * SHEEN_ROUGHNESSES - (T)0.5;
        int nC0 = (int)Floor( nC ), nR0 = (int)Floor( nR );
        T   nFC = nC - nC0, nFR = nR - nR0;
        int nC1 = nC0 + 1, nR1 = nR0 + 1;

        nC0 = ( nC0 < 0 ) ? 0 : ( nC0 >= SHEEN_COSINES ) ? SHEEN_COSINES - 1 : nC0;
        nC1 = ( nC1 < 0 ) ? 0 : ( nC1 >= SHEEN_COSINES ) ? SHEEN_COSINES - 1 : nC1;
        nR0 = ( nR0 < 0 ) ? 0 : ( nR0 >= SHEEN_ROUGHNESSES ) ? SHEEN_ROUGHNESSES - 1 : nR0;
        nR1 = ( nR1 < 0 ) ? 0 : ( nR1 >= SHEEN_ROUGHNESSES ) ? SHEEN_ROUGHNESSES - 1 : nR1;

        T nLow = (T)anTable[ nC0 * SHEEN_ROUGHNESSES + nR0 ] * ( (T)1.0 - nFR ) + (T)anTable[ nC0 * SHEEN_ROUGHNESSES + nR1 ] * nFR;
        T nHigh = (T)anTable[ nC1 * SHEEN_ROUGHNESSES + nR0 ] * ( (T)1.0 - nFR ) + (T)anTable[ nC1 * SHEEN_ROUGHNESSES + nR1 ] * nFR;

        return nLow * ( (T)1.0 - nFC ) + nHigh * nFC;
    }

        /// The top interface's reflectance in each channel at a cosine: the
        /// coat's, the film's, or the film's over the coat's, times the top's
        /// weight (CLayeredMaterial::TopReflectance).
    template <class T, class W> RAY_HD_INLINE void TopReflectance( const TLayerAt<T> &oAt, T nCos, const W *anWavelengths, const W *anWeights, T anR[ 3 ] )
    {
        anR[ 0 ] = anR[ 1 ] = anR[ 2 ] = (T)0.0;
        if ( oAt.nTopWeight <= (T)0.0 )
            return;

        T nCoat = oAt.bCoat ? LayerReflectance( nCos, oAt.nCoatIOR ) : (T)0.0;

        anR[ 0 ] = anR[ 1 ] = anR[ 2 ] = nCoat;
        if ( oAt.bFilm )
        {
            T anFilm[ 3 ];

            FilmColor( nCos, oAt.nFilmIOR, oAt.nThickness, oAt.nOver, anWavelengths, anWeights, anFilm );
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                anR[ nChannel ] = oAt.bCoat ? ( nCoat * ( (T)1.0 - oAt.nFilmWeight ) ) + ( anFilm[ nChannel ] * oAt.nFilmWeight ) : anFilm[ nChannel ];
        }
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anR[ nChannel ] = LayerClamp01( anR[ nChannel ] * oAt.nTopWeight );
    }

        /// What the layers make of the light the base materials send back
        /// along oToLight (oBase), seen from oEye (CLayeredMaterial::
        /// GetColor with a light): the base through the top on the way in
        /// and out, tinted and under the sheen, then the sheen's lobe and
        /// the top's highlight. fnPolarized( oView, oHalf ) gives a
        /// polarizer's share of the highlight (1 without one).
    template <class T, class W, class FPolarized>
    RAY_HD_INLINE TColor<T> LayerLit( const TLayerAt<T> &oAt, const TColor<T> &oBase, const TColor<T> &oLight, const TVec3<T> &oEye,
                                      const TVec3<T> &oToLight, const TVec3<T> &oPoint, const TVec3<T> &oNormal, bool bSheen, bool bHighlight,
                                      bool bGather, const W *anWavelengths, const W *anWeights, const W *anSheenTable, FPolarized fnPolarized )
    {
        TVec3<T> oView = Normalized( Sub( oEye, oPoint ) );
        TVec3<T> oToLt = Normalized( oToLight );
        TVec3<T> oFacing = Normalized( oNormal );

        if ( Dot( oFacing, oView ) < (T)0.0 )
            oFacing = Scale( oFacing, (T)-1.0 );

        T nNDotV = Dot( oFacing, oView );
        T nNDotL = Dot( oFacing, oToLt );
        T anView[ 3 ], anLight[ 3 ];

        TopReflectance( oAt, nNDotV, anWavelengths, anWeights, anView );
        TopReflectance( oAt, nNDotL, anWavelengths, anWeights, anLight );

        T anThrough[ 3 ];

        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anThrough[ nChannel ] = ( (T)1.0 - anView[ nChannel ] ) * ( (T)1.0 - anLight[ nChannel ] );

        T nSheenScale = (T)1.0;

        if ( bSheen )
        {
            T nMax = LayerMaxOf( oAt.oSheen );
            T nByView = (T)1.0 - ( nMax * SheenAlbedo( anSheenTable, nNDotV, oAt.nSheenRoughness ) );
            T nByLight = (T)1.0 - ( nMax * SheenAlbedo( anSheenTable, nNDotL, oAt.nSheenRoughness ) );

            nSheenScale = ( nByView < nByLight ) ? nByView : nByLight;
        }

        TColor<T> oReturn = Color<T>( oBase.r * anThrough[ 0 ] * oAt.oTint.r * nSheenScale, oBase.g * anThrough[ 1 ] * oAt.oTint.g * nSheenScale,
                                      oBase.b * anThrough[ 2 ] * oAt.oTint.b * nSheenScale );

        if ( bGather || nNDotL <= (T)0.0 || nNDotV <= (T)0.0 )
            return oReturn;

        TVec3<T> oHalf = Add( oToLt, oView );

        Normalize( oHalf );

        T nNDotH = Dot( oFacing, oHalf );

        if ( bSheen )
        {
            T nSheen = SheenLobe( nNDotL, nNDotV, nNDotH, oAt.nSheenRoughness ) * nNDotL;

            oReturn = Add( oReturn, Color<T>( oLight.r * oAt.oSheen.r * nSheen * anThrough[ 0 ] * oAt.oTint.r,
                                              oLight.g * oAt.oSheen.g * nSheen * anThrough[ 1 ] * oAt.oTint.g,
                                              oLight.b * oAt.oSheen.b * nSheen * anThrough[ 2 ] * oAt.oTint.b ) );
        }
        if ( bHighlight && oAt.nTopWeight > (T)0.0 && nNDotH > (T)0.0 )
        {
                // GGX with height-correlated Smith visibility, times pi, with
                // the top interface's reflectance at the half angle.
            T nSpecular = PbrHighlight( nNDotL, nNDotV, nNDotH, oAt.nRoughness );
            T anHalf[ 3 ];

            TopReflectance( oAt, Dot( oView, oHalf ), anWavelengths, anWeights, anHalf );
            nSpecular *= fnPolarized( oView, oHalf );
            oReturn = Add( oReturn, Color<T>( oLight.r * anHalf[ 0 ] * nSpecular, oLight.g * anHalf[ 1 ] * nSpecular, oLight.b * anHalf[ 2 ] * nSpecular ) );
        }
        return oReturn;
    }
}

#endif // RAY_SHARED_LAYERS_H
