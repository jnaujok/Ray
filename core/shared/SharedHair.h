/*************************************************************************
*   SharedHair                                                           *
*                                                                        *
*   How a hair scatters light (HairMaterial.h, 1.8.2): the model of      *
*   Chiang, Bitterli, Tappan and Burley, "A Practical and Controllable   *
*   Hair and Fur Model" (2016), as Pharr, Jakob and Humphreys set it     *
*   out in Physically Based Rendering. A hair is a glass-like cylinder   *
*   with a pigmented inside. Light leaves it in lobes: R, off the        *
*   surface; TT, through it; TRT, through it after one bounce inside;    *
*   and the rest, every later bounce, taken together. Each lobe is a     *
*   spread along the hair (M), a share of the light (A) and a spread     *
*   around the hair (N).                                                 *
*                                                                        *
*   Directions are in the hair's frame: x along the hair from root to    *
*   tip, y across it and z toward the viewer's side, so the angle        *
*   around the hair is atan2( z, y ). nH, from -1 to 1, is how far       *
*   across the hair's width (along y) the ray met it.                    *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_HAIR_H
#define RAY_SHARED_HAIR_H

#include "RayShared.h"

namespace RayShared
{
    enum { HAIR_LOBES = 3 };        // R, TT and TRT; the rest is lobe HAIR_LOBES

        /// A hair at a point, ready to scatter light: made by HairSetup.
    template <class T>
    struct THair
    {
        T   nH;                             // across the width, -1 to 1
        T   nGammaO;                        // asin( nH )
        T   nEta;                           // index of refraction
        T   anSigmaA[ 3 ];                  // absorption, a radius of hair, red, green and blue
        T   anV[ HAIR_LOBES + 1 ];          // each lobe's variance along the hair
        T   nS;                             // the logistic's scale around the hair
        T   anSin2kAlpha[ 3 ];              // the scales' tilt, doubled twice
        T   anCos2kAlpha[ 3 ];
    };

    template <class T> RAY_HD_INLINE T HairSquare( T nValue ) { return nValue * nValue; }
    template <class T> RAY_HD_INLINE T HairSafeSqrt( T nValue ) { return ( nValue > (T)0.0 ) ? Sqrt( nValue ) : (T)0.0; }
    template <class T> RAY_HD_INLINE T HairSafeAsin( T nValue )
    {
        return Asin( ( nValue < (T)-1.0 ) ? (T)-1.0 : ( ( nValue > (T)1.0 ) ? (T)1.0 : nValue ) );
    }

        /// The modified Bessel function of the first kind, order 0, and its log.
    template <class T>
    RAY_HD_INLINE T HairI0( T nX )
    {
        T   nValue = (T)0.0;
        T   nX2i = (T)1.0;
        T   nFactorial = (T)1.0;
        T   nFour = (T)1.0;

        for ( int i = 0; i < 10; i++ )
        {
            if ( i > 1 )
                nFactorial *= (T)i;
            nValue += nX2i / ( nFour * HairSquare( nFactorial ) );
            nX2i *= nX * nX;
            nFour *= (T)4.0;
        }
        return nValue;
    }

    template <class T>
    RAY_HD_INLINE T HairLogI0( T nX )
    {
        if ( nX > (T)12.0 )
            return nX + ( (T)0.5 * ( -Log( (T)2.0 * Pi<T>() ) + Log( (T)1.0 / nX ) + ( (T)1.0 / ( (T)8.0 * nX ) ) ) );
        return Log( HairI0( nX ) );
    }

        /// The spread along the hair: how much of the light arriving at
        /// the angle of nSinI, nCosI leaves at nSinO, nCosO, for variance nV.
    template <class T>
    RAY_HD_INLINE T HairMp( T nCosI, T nCosO, T nSinI, T nSinO, T nV )
    {
        T   nA = nCosI * nCosO / nV;
        T   nB = nSinI * nSinO / nV;

        if ( nV <= (T)0.1 )
            return Exp( HairLogI0( nA ) - nB - ( (T)1.0 / nV ) + (T)0.6931 + Log( (T)1.0 / ( (T)2.0 * nV ) ) );
        return ( Exp( -nB ) * HairI0( nA ) ) / ( ( ( Exp( (T)1.0 / nV ) - Exp( (T)-1.0 / nV ) ) * (T)0.5 ) * (T)2.0 * nV );
    }

        /// The Fresnel reflectance of unpolarized light at a dielectric of
        /// index nEta, met from outside at nCos.
    template <class T>
    RAY_HD_INLINE T HairFresnel( T nCos, T nEta )
    {
        nCos = ( nCos < (T)0.0 ) ? (T)0.0 : ( ( nCos > (T)1.0 ) ? (T)1.0 : nCos );

        T   nSin2T = ( (T)1.0 - ( nCos * nCos ) ) / ( nEta * nEta );

        if ( nSin2T >= (T)1.0 )
            return (T)1.0;

        T   nCosT = HairSafeSqrt( (T)1.0 - nSin2T );
        T   nParallel = ( ( nEta * nCos ) - nCosT ) / ( ( nEta * nCos ) + nCosT );
        T   nPerpendicular = ( nCos - ( nEta * nCosT ) ) / ( nCos + ( nEta * nCosT ) );

        return ( ( nParallel * nParallel ) + ( nPerpendicular * nPerpendicular ) ) * (T)0.5;
    }

        /// Each lobe's share of the light, red, green and blue, for a ray
        /// meeting the hair at nCosO to its length and nH across it; anT
        /// is what one crossing of the inside lets through.
    template <class T>
    RAY_HD_INLINE void HairAp( T nCosO, T nEta, T nH, const T anT[ 3 ], T anAp[ HAIR_LOBES + 1 ][ 3 ] )
    {
        T   nCosGammaO = HairSafeSqrt( (T)1.0 - ( nH * nH ) );
        T   nF = HairFresnel( nCosO * nCosGammaO, nEta );

        for ( int c = 0; c < 3; c++ )
        {
            anAp[ 0 ][ c ] = nF;
            anAp[ 1 ][ c ] = HairSquare( (T)1.0 - nF ) * anT[ c ];
            for ( int p = 2; p < HAIR_LOBES; p++ )
                anAp[ p ][ c ] = anAp[ p - 1 ][ c ] * anT[ c ] * nF;

            T   nLeft = (T)1.0 - ( anT[ c ] * nF );

            anAp[ HAIR_LOBES ][ c ] = ( nLeft > (T)0.0 ) ? anAp[ HAIR_LOBES - 1 ][ c ] * nF * anT[ c ] / nLeft : (T)0.0;
        }
    }

        /// The angle around the hair that lobe p turns the light by.
    template <class T>
    RAY_HD_INLINE T HairPhi( int p, T nGammaO, T nGammaT )
    {
        return ( (T)2.0 * (T)p * nGammaT ) - ( (T)2.0 * nGammaO ) + ( (T)p * Pi<T>() );
    }

    template <class T>
    RAY_HD_INLINE T HairLogistic( T nX, T nS )
    {
        nX = Abs( nX );

        T   nE = Exp( -nX / nS );

        return nE / ( nS * HairSquare( (T)1.0 + nE ) );
    }

    template <class T>
    RAY_HD_INLINE T HairLogisticCdf( T nX, T nS )
    {
        return (T)1.0 / ( (T)1.0 + Exp( -nX / nS ) );
    }

        /// The logistic kept to -pi..pi, and a draw from it.
    template <class T>
    RAY_HD_INLINE T HairTrimmedLogistic( T nX, T nS )
    {
        return HairLogistic( nX, nS ) / ( HairLogisticCdf( Pi<T>(), nS ) - HairLogisticCdf( -Pi<T>(), nS ) );
    }

    template <class T>
    RAY_HD_INLINE T HairSampleLogistic( T nU, T nS )
    {
        T   nLow = HairLogisticCdf( -Pi<T>(), nS );
        T   nK = HairLogisticCdf( Pi<T>(), nS ) - nLow;
        T   nX = -nS * Log( ( (T)1.0 / ( ( nU * nK ) + nLow ) ) - (T)1.0 );

        return ( nX < -Pi<T>() ) ? -Pi<T>() : ( ( nX > Pi<T>() ) ? Pi<T>() : nX );
    }

        /// The spread around the hair for lobe p, at the angle nPhi between
        /// the light's direction and the viewer's.
    template <class T>
    RAY_HD_INLINE T HairNp( T nPhi, int p, T nS, T nGammaO, T nGammaT )
    {
        T   nDelta = nPhi - HairPhi( p, nGammaO, nGammaT );

        while ( nDelta > Pi<T>() )
            nDelta -= (T)2.0 * Pi<T>();
        while ( nDelta < -Pi<T>() )
            nDelta += (T)2.0 * Pi<T>();
        return HairTrimmedLogistic( nDelta, nS );
    }

        /// Fills oHair: nBetaM is the roughness along the hair and nBetaN
        /// around it (each above 0, to 1), nTilt the scales' tilt in degrees.
    template <class T>
    RAY_HD_INLINE void HairSetup( THair<T> &oHair, T nH, T nEta, const T anSigmaA[ 3 ], T nBetaM, T nBetaN, T nTilt )
    {
        T   nM2 = nBetaM * nBetaM;
        T   nM20 = nM2 * nM2;       // to the 4th
        T   nN2 = nBetaN * nBetaN;
        T   nN22;

        nM20 = nM20 * nM20;         // 8th
        nM20 = nM20 * nM20 * nM2 * nM2;     // 20th
        nN22 = nN2 * nN2;           // 4th
        nN22 = nN22 * nN22;         // 8th
        nN22 = nN22 * nN22 * nN2 * nN2 * nN2;       // 22nd

        oHair.nH = ( nH < (T)-1.0 ) ? (T)-1.0 : ( ( nH > (T)1.0 ) ? (T)1.0 : nH );
        oHair.nGammaO = HairSafeAsin( oHair.nH );
        oHair.nEta = nEta;
        for ( int c = 0; c < 3; c++ )
            oHair.anSigmaA[ c ] = anSigmaA[ c ];
        oHair.anV[ 0 ] = HairSquare( ( (T)0.726 * nBetaM ) + ( (T)0.812 * nM2 ) + ( (T)3.7 * nM20 ) );
        oHair.anV[ 1 ] = (T)0.25 * oHair.anV[ 0 ];
        oHair.anV[ 2 ] = (T)4.0 * oHair.anV[ 0 ];
        for ( int p = 3; p <= HAIR_LOBES; p++ )
            oHair.anV[ p ] = oHair.anV[ 2 ];
        oHair.nS = (T)0.626657069 * ( ( (T)0.265 * nBetaN ) + ( (T)1.194 * nN2 ) + ( (T)5.372 * nN22 ) );
        oHair.anSin2kAlpha[ 0 ] = Sin( nTilt * Pi<T>() / (T)180.0 );
        oHair.anCos2kAlpha[ 0 ] = HairSafeSqrt( (T)1.0 - HairSquare( oHair.anSin2kAlpha[ 0 ] ) );
        for ( int i = 1; i < 3; i++ )
        {
            oHair.anSin2kAlpha[ i ] = (T)2.0 * oHair.anCos2kAlpha[ i - 1 ] * oHair.anSin2kAlpha[ i - 1 ];
            oHair.anCos2kAlpha[ i ] = HairSquare( oHair.anCos2kAlpha[ i - 1 ] ) - HairSquare( oHair.anSin2kAlpha[ i - 1 ] );
        }
    }

        /// The viewer's angle to the hair as lobe p sees it, turned by the
        /// tilt of the scales.
    template <class T>
    RAY_HD_INLINE void HairTilted( const THair<T> &oHair, int p, T nSinO, T nCosO, T &nSinP, T &nCosP )
    {
        if ( p == 0 )
        {
            nSinP = ( nSinO * oHair.anCos2kAlpha[ 1 ] ) - ( nCosO * oHair.anSin2kAlpha[ 1 ] );
            nCosP = ( nCosO * oHair.anCos2kAlpha[ 1 ] ) + ( nSinO * oHair.anSin2kAlpha[ 1 ] );
        }
        else if ( p == 1 )
        {
            nSinP = ( nSinO * oHair.anCos2kAlpha[ 0 ] ) + ( nCosO * oHair.anSin2kAlpha[ 0 ] );
            nCosP = ( nCosO * oHair.anCos2kAlpha[ 0 ] ) - ( nSinO * oHair.anSin2kAlpha[ 0 ] );
        }
        else if ( p == 2 )
        {
            nSinP = ( nSinO * oHair.anCos2kAlpha[ 2 ] ) + ( nCosO * oHair.anSin2kAlpha[ 2 ] );
            nCosP = ( nCosO * oHair.anCos2kAlpha[ 2 ] ) - ( nSinO * oHair.anSin2kAlpha[ 2 ] );
        }
        else
        {
            nSinP = nSinO;
            nCosP = nCosO;
        }
        nCosP = Abs( nCosP );
    }

        /// What the inside lets through in one crossing (anT) and the
        /// refracted angle across the hair, for a viewer at nSinO, nCosO.
    template <class T>
    RAY_HD_INLINE void HairInside( const THair<T> &oHair, T nSinO, T nCosO, T anT[ 3 ], T &nGammaT )
    {
        T   nSinT = nSinO / oHair.nEta;
        T   nCosT = HairSafeSqrt( (T)1.0 - ( nSinT * nSinT ) );
        T   nEtaP = ( nCosO > (T)1e-9 ) ? HairSafeSqrt( ( oHair.nEta * oHair.nEta ) - ( nSinO * nSinO ) ) / nCosO : (T)1e9;
        T   nSinGammaT = oHair.nH / nEtaP;
        T   nCosGammaT = HairSafeSqrt( (T)1.0 - ( nSinGammaT * nSinGammaT ) );

        nGammaT = HairSafeAsin( nSinGammaT );
        for ( int c = 0; c < 3; c++ )
            anT[ c ] = ( nCosT > (T)0.0 ) ? Exp( -oHair.anSigmaA[ c ] * ( (T)2.0 * nCosGammaT / nCosT ) ) : (T)0.0;
    }

        /// The light a hair sends toward the viewer (anOut, unit) from
        /// light arriving along anIn (unit, toward the light), red, green
        /// and blue: the scattering function times the cosine of the
        /// light's angle to the hair's cross-section, so a light's color
        /// times it, summed over directions, is what the viewer sees.
    template <class T>
    RAY_HD_INLINE void HairScatter( const THair<T> &oHair, const T anOut[ 3 ], const T anIn[ 3 ], T anF[ 3 ] )
    {
        T   nSinO = anOut[ 0 ];
        T   nCosO = HairSafeSqrt( (T)1.0 - ( nSinO * nSinO ) );
        T   nPhiO = Atan2( anOut[ 2 ], anOut[ 1 ] );
        T   nSinI = anIn[ 0 ];
        T   nCosI = HairSafeSqrt( (T)1.0 - ( nSinI * nSinI ) );
        T   nPhiI = Atan2( anIn[ 2 ], anIn[ 1 ] );
        T   nPhi = nPhiI - nPhiO;
        T   anT[ 3 ];
        T   nGammaT;
        T   anAp[ HAIR_LOBES + 1 ][ 3 ];

        HairInside( oHair, nSinO, nCosO, anT, nGammaT );
        HairAp( nCosO, oHair.nEta, oHair.nH, anT, anAp );
        anF[ 0 ] = anF[ 1 ] = anF[ 2 ] = (T)0.0;
        for ( int p = 0; p < HAIR_LOBES; p++ )
        {
            T   nSinP;
            T   nCosP;

            HairTilted( oHair, p, nSinO, nCosO, nSinP, nCosP );

            T   nLobe = HairMp( nCosI, nCosP, nSinI, nSinP, oHair.anV[ p ] ) * HairNp( nPhi, p, oHair.nS, oHair.nGammaO, nGammaT );

            for ( int c = 0; c < 3; c++ )
                anF[ c ] += nLobe * anAp[ p ][ c ];
        }

        T   nRest = HairMp( nCosI, nCosO, nSinI, nSinO, oHair.anV[ HAIR_LOBES ] ) / ( (T)2.0 * Pi<T>() );

        for ( int c = 0; c < 3; c++ )
            anF[ c ] += nRest * anAp[ HAIR_LOBES ][ c ];
    }

        /// The chance of each lobe when a direction is drawn: its share of
        /// the light, averaged over the colors.
    template <class T>
    RAY_HD_INLINE void HairLobeChances( const THair<T> &oHair, T nSinO, T nCosO, T anChance[ HAIR_LOBES + 1 ], T &nGammaT )
    {
        T   anT[ 3 ];
        T   anAp[ HAIR_LOBES + 1 ][ 3 ];
        T   nSum = (T)0.0;

        HairInside( oHair, nSinO, nCosO, anT, nGammaT );
        HairAp( nCosO, oHair.nEta, oHair.nH, anT, anAp );
        for ( int p = 0; p <= HAIR_LOBES; p++ )
        {
            anChance[ p ] = ( anAp[ p ][ 0 ] + anAp[ p ][ 1 ] + anAp[ p ][ 2 ] ) / (T)3.0;
            nSum += anChance[ p ];
        }
        for ( int p = 0; p <= HAIR_LOBES; p++ )
            anChance[ p ] = ( nSum > (T)0.0 ) ? anChance[ p ] / nSum : (T)1.0 / (T)( HAIR_LOBES + 1 );
    }

        /// The chance, a unit of solid angle, that HairSample draws anIn
        /// for a viewer along anOut.
    template <class T>
    RAY_HD_INLINE T HairChance( const THair<T> &oHair, const T anOut[ 3 ], const T anIn[ 3 ] )
    {
        T   nSinO = anOut[ 0 ];
        T   nCosO = HairSafeSqrt( (T)1.0 - ( nSinO * nSinO ) );
        T   nPhiO = Atan2( anOut[ 2 ], anOut[ 1 ] );
        T   nSinI = anIn[ 0 ];
        T   nCosI = HairSafeSqrt( (T)1.0 - ( nSinI * nSinI ) );
        T   nPhiI = Atan2( anIn[ 2 ], anIn[ 1 ] );
        T   nPhi = nPhiI - nPhiO;
        T   anChance[ HAIR_LOBES + 1 ];
        T   nGammaT;
        T   nTotal = (T)0.0;

        HairLobeChances( oHair, nSinO, nCosO, anChance, nGammaT );
        for ( int p = 0; p < HAIR_LOBES; p++ )
        {
            T   nSinP;
            T   nCosP;

            HairTilted( oHair, p, nSinO, nCosO, nSinP, nCosP );
            nTotal += HairMp( nCosI, nCosP, nSinI, nSinP, oHair.anV[ p ] ) * anChance[ p ] *
                      HairNp( nPhi, p, oHair.nS, oHair.nGammaO, nGammaT );
        }
        nTotal += HairMp( nCosI, nCosO, nSinI, nSinO, oHair.anV[ HAIR_LOBES ] ) * anChance[ HAIR_LOBES ] / ( (T)2.0 * Pi<T>() );
        return nTotal;
    }

        /// Draws a direction light could arrive from (anIn, unit) for a
        /// viewer along anOut, from four numbers in 0 to 1: a lobe by its
        /// share of the light, then an angle along and an angle around the
        /// hair from that lobe's spreads. Its chance is HairChance's.
    template <class T>
    RAY_HD_INLINE void HairSample( const THair<T> &oHair, const T anOut[ 3 ], const T anU[ 4 ], T anIn[ 3 ] )
    {
        T   nSinO = anOut[ 0 ];
        T   nCosO = HairSafeSqrt( (T)1.0 - ( nSinO * nSinO ) );
        T   nPhiO = Atan2( anOut[ 2 ], anOut[ 1 ] );
        T   anChance[ HAIR_LOBES + 1 ];
        T   nGammaT;
        int p = 0;
        T   nPick = anU[ 0 ];

        HairLobeChances( oHair, nSinO, nCosO, anChance, nGammaT );
        while ( p < HAIR_LOBES && nPick >= anChance[ p ] )
        {
            nPick -= anChance[ p ];
            p++;
        }

        T   nSinP;
        T   nCosP;

        HairTilted( oHair, p, nSinO, nCosO, nSinP, nCosP );

        T   nU = ( anU[ 1 ] > (T)1e-5 ) ? anU[ 1 ] : (T)1e-5;
        T   nCosTheta = (T)1.0 + ( oHair.anV[ p ] * Log( nU + ( ( (T)1.0 - nU ) * Exp( (T)-2.0 / oHair.anV[ p ] ) ) ) );
        T   nSinTheta = HairSafeSqrt( (T)1.0 - ( nCosTheta * nCosTheta ) );
        T   nCosPhi = Cos( (T)2.0 * Pi<T>() * anU[ 2 ] );
        T   nSinI = ( -nCosTheta * nSinP ) + ( nSinTheta * nCosPhi * nCosP );
        T   nCosI = HairSafeSqrt( (T)1.0 - ( nSinI * nSinI ) );
        T   nDelta;

        if ( p < HAIR_LOBES )
            nDelta = HairPhi( p, oHair.nGammaO, nGammaT ) + HairSampleLogistic( anU[ 3 ], oHair.nS );
        else
            nDelta = (T)2.0 * Pi<T>() * anU[ 3 ];

        T   nPhiI = nPhiO + nDelta;

        anIn[ 0 ] = nSinI;
        anIn[ 1 ] = nCosI * Cos( nPhiI );
        anIn[ 2 ] = nCosI * Sin( nPhiI );
    }

        /// The absorption that gives a thick head of hair the color anColor
        /// (each above 0, to 1), for a roughness around the hair of nBetaN.
    template <class T>
    RAY_HD_INLINE void HairAbsorptionForColor( const T anColor[ 3 ], T nBetaN, T anSigmaA[ 3 ] )
    {
        T   nN2 = nBetaN * nBetaN;
        T   nBy = (T)5.969 - ( (T)0.215 * nBetaN ) + ( (T)2.532 * nN2 ) - ( (T)10.73 * nN2 * nBetaN ) + ( (T)5.574 * nN2 * nN2 ) +
                  ( (T)0.245 * nN2 * nN2 * nBetaN );

        for ( int c = 0; c < 3; c++ )
        {
            T   nColor = ( anColor[ c ] < (T)1e-4 ) ? (T)1e-4 : ( ( anColor[ c ] > (T)1.0 ) ? (T)1.0 : anColor[ c ] );

            anSigmaA[ c ] = HairSquare( Log( nColor ) / nBy );
        }
    }

        /// The other way: the color a thick head of hair with this
        /// absorption has.
    template <class T>
    RAY_HD_INLINE void HairColorForAbsorption( const T anSigmaA[ 3 ], T nBetaN, T anColor[ 3 ] )
    {
        T   nN2 = nBetaN * nBetaN;
        T   nBy = (T)5.969 - ( (T)0.215 * nBetaN ) + ( (T)2.532 * nN2 ) - ( (T)10.73 * nN2 * nBetaN ) + ( (T)5.574 * nN2 * nN2 ) +
                  ( (T)0.245 * nN2 * nN2 * nBetaN );

        for ( int c = 0; c < 3; c++ )
            anColor[ c ] = Exp( -Sqrt( anSigmaA[ c ] ) * nBy );
    }

        /// The absorption of hair with this much eumelanin (brown to
        /// black) and pheomelanin (red).
    template <class T>
    RAY_HD_INLINE void HairAbsorptionForMelanin( T nEumelanin, T nPheomelanin, T anSigmaA[ 3 ] )
    {
        anSigmaA[ 0 ] = ( nEumelanin * (T)0.419 ) + ( nPheomelanin * (T)0.187 );
        anSigmaA[ 1 ] = ( nEumelanin * (T)0.697 ) + ( nPheomelanin * (T)0.4 );
        anSigmaA[ 2 ] = ( nEumelanin * (T)1.37 ) + ( nPheomelanin * (T)1.05 );
    }
}

#endif
