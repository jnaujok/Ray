/*************************************************************************
*   SharedRelief                                                         *
*                                                                        *
*   Patterns made for height as much as color, as shared code (3.3.0):   *
*   courses of brick, beds of layered rock and furrowed bark. Each gives *
*   a number from 0 to 1 at a point, which a ramp turns into a color or  *
*   a displacement into a height. The CPU calls these with double and    *
*   the GPU backend with float.                                          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_RELIEF_H
#define RAY_SHARED_RELIEF_H

#include "SharedTextures.h"

namespace RayShared
{
        /// 0 up to 1 as nAt goes from 0 to 1, level at both ends.
    template <class T> RAY_HD_INLINE T ReliefStep( T nAt )
    {
        if ( ! ( nAt > (T)0.0 ) )
            return (T)0.0;
        if ( nAt >= (T)1.0 )
            return (T)1.0;
        return nAt * nAt * ( (T)3.0 - ( (T)2.0 * nAt ) );
    }

        /// A number from 0 to 1 for the whole numbers nX and nY, from the
        /// shuffled table (its 256 values twice).
    template <class T> RAY_HD_INLINE T ReliefHash( const unsigned char *anPermute, T nX, T nY )
    {
        int nHash = anPermute[ anPermute[ (int)( (long long)nX & 255 ) ] + (int)( (long long)nY & 255 ) ];

        return ( anPermute[ nHash + 5 ] + (T)0.5 ) / (T)256.0;
    }

        /// Bricks (CBricksTexture): courses up nAxis (0 to 2), each brick
        /// anBrick[ 0 ] long and [ 1 ] high with [ 2 ] of mortar between, its
        /// edge rounded over [ 3 ], each course moved on by [ 4 ] of a brick.
        /// Along a course is the sum of the other two coordinates, which
        /// carries it round a wall's corners. nMode 0: the height, 0 in the
        /// mortar, a brick up to [ 5 ] lower than the highest; 1: a number
        /// of each brick's own from 0.25 to 1, and 0 for the mortar.
    template <class T> RAY_HD_INLINE T BricksPattern( const unsigned char *anPermute, T nTurbulence, const T *anBrick, int nAxis, int nMode,
                                                     T nX, T nY, T nZ )
    {
        T nUp = ( nAxis == 0 ) ? nX : ( nAxis == 1 ) ? nY : nZ;
        T nAlong = ( nAxis == 0 ) ? nY + nZ : ( nAxis == 1 ) ? nX + nZ : nX + nY;
        T nMortar = anBrick[ 2 ];
        T nLong = anBrick[ 0 ] + nMortar;
        T nHigh = anBrick[ 1 ] + nMortar;

        if ( nTurbulence > (T)0.0 )
        {
                // Edges that wander: moved by up to nTurbulence of a course.
            T nOver = (T)0.8 / nHigh;

            nUp += nTurbulence * nHigh * Noise( anPermute, ( nX * nOver ) + (T)31.7, ( nY * nOver ) + (T)12.3, ( nZ * nOver ) + (T)5.9 );
            nAlong += nTurbulence * nHigh * Noise( anPermute, ( nX * nOver ) - (T)17.1, ( nY * nOver ) + (T)41.9, ( nZ * nOver ) - (T)23.3 );
        }

        T nCourse = Floor( nUp / nHigh );
        T nPlace = ( nAlong / nLong ) + ( anBrick[ 4 ] * nCourse );
        T nBrick = Floor( nPlace );
        T nAcross = ( (T)0.5 - Abs( nPlace - nBrick - (T)0.5 ) ) * nLong - ( (T)0.5 * nMortar );
        T nAbove = ( (T)0.5 - Abs( ( nUp / nHigh ) - nCourse - (T)0.5 ) ) * nHigh - ( (T)0.5 * nMortar );
        T nRound = anBrick[ 3 ];
        T nIn = ( nAcross < nAbove ) ? nAcross : nAbove;

            // Rounded corners as well as edges.
        if ( nAcross < nRound && nAbove < nRound )
            nIn = nRound - Sqrt( ( ( nRound - nAcross ) * ( nRound - nAcross ) ) + ( ( nRound - nAbove ) * ( nRound - nAbove ) ) );
        if ( ! ( nIn > (T)0.0 ) )
            return (T)0.0;

        T nOwn = ReliefHash( anPermute, nBrick, nCourse );

        if ( nMode == 1 )
            return ReliefStep( (T)2.0 * nIn / nRound ) * ( (T)0.25 + ( (T)0.75 * nOwn ) );

        T nRise = ( nIn >= nRound ) ? (T)1.0 : nIn / nRound;

        return nRise * ( (T)2.0 - nRise ) * ( (T)1.0 - ( anBrick[ 5 ] * nOwn ) );
    }

        /// Where the joint under bed nBed is.
    template <class T> RAY_HD_INLINE T StrataJoint( const unsigned char *anPermute, T nBed )
    {
        return nBed + ( (T)0.7 * ( ReliefHash( anPermute, nBed, (T)3.0 ) - (T)0.5 ) );
    }

        /// Layered rock (CStrataTexture): beds of uneven thickness, about one
        /// a unit along oAxis, folded by the noise. Each stands out by a
        /// number of its own, and steps to the next over nEdge. nMode 0: the
        /// height, with a crack along each joint; 1: without.
    template <class T> RAY_HD_INLINE T StrataPattern( const unsigned char *anPermute, int nOctaves, T nTurbulence, T nEdge, const TVec3<T> &oAxis,
                                                     int nMode, T nX, T nY, T nZ )
    {
        T nAt = ( nX * oAxis.x ) + ( nY * oAxis.y ) + ( nZ * oAxis.z );

        if ( nTurbulence > (T)0.0 )
        {
                // The folds are broad: four beds across, and finer.
            T nSum = (T)0.0;
            T nSize = (T)1.0;

            for ( int nOctave = 0; nOctave < nOctaves; nOctave++ )
            {
                T nOver = (T)0.25 * nSize;

                nSum += Noise( anPermute, nX * nOver, nY * nOver, nZ * nOver ) / nSize;
                nSize *= (T)2.0;
            }
            nAt += nTurbulence * nSum;
        }

        T nBed = Floor( nAt );

        if ( nAt < StrataJoint( anPermute, nBed ) )
            nBed -= (T)1.0;
        else if ( nAt >= StrataJoint( anPermute, nBed + (T)1.0 ) )
            nBed += (T)1.0;

        T nUnder = nAt - StrataJoint( anPermute, nBed );
        T nOver = StrataJoint( anPermute, nBed + (T)1.0 ) - nAt;
        T nNearest = ( nUnder < nOver ) ? nUnder : nOver;
        T nNext = ( nUnder < nOver ) ? nBed - (T)1.0 : nBed + (T)1.0;
        T nOwn = ReliefHash( anPermute, nBed, (T)11.0 );
        T nMiddle = (T)0.5 * ( nOwn + ReliefHash( anPermute, nNext, (T)11.0 ) );
        T nIn = ReliefStep( nNearest / nEdge );
        T nValue = nMiddle + ( ( nOwn - nMiddle ) * nIn );

        if ( nMode == 1 )
            return nValue;
        return ( (T)0.2 + ( (T)0.8 * nValue ) ) * ( (T)0.65 + ( (T)0.35 * nIn ) );
    }

        /// Bark (CBarkTexture): long plates nLength times as long along oAxis
        /// as they are wide, about one a unit, with furrows nFurrow wide
        /// between, cracked across, and a fine grain along them. The height:
        /// 0 deep in a furrow.
    template <class T> RAY_HD_INLINE T BarkPattern( const unsigned char *anPermute, T nTurbulence, T nLength, T nFurrow, const TVec3<T> &oAxis,
                                                   T nX, T nY, T nZ )
    {
        T nAlong = ( nX * oAxis.x ) + ( nY * oAxis.y ) + ( nZ * oAxis.z );
            // Squeezed along the axis: all the way for the plates, and less
            // for the cracks across them.
        T nPlate = nAlong * ( ( (T)1.0 / nLength ) - (T)1.0 );
        T nCrack = nAlong * ( ( (T)1.0 / ( (T)1.0 + ( (T)0.25 * ( nLength - (T)1.0 ) ) ) ) - (T)1.0 );
        T nPX = nX + ( nPlate * oAxis.x );
        T nPY = nY + ( nPlate * oAxis.y );
        T nPZ = nZ + ( nPlate * oAxis.z );
        T nMoveX = (T)0.0;
        T nMoveY = (T)0.0;
        T nMoveZ = (T)0.0;

        if ( nTurbulence > (T)0.0 )
        {
            nMoveX = nTurbulence * Noise( anPermute, ( nPX * (T)1.6 ) + (T)31.7, ( nPY * (T)1.6 ) + (T)12.3, ( nPZ * (T)1.6 ) + (T)5.9 );
            nMoveY = nTurbulence * Noise( anPermute, ( nPX * (T)1.6 ) - (T)17.1, ( nPY * (T)1.6 ) + (T)41.9, ( nPZ * (T)1.6 ) - (T)23.3 );
            nMoveZ = nTurbulence * Noise( anPermute, ( nPX * (T)1.6 ) + (T)7.7, ( nPY * (T)1.6 ) - (T)29.5, ( nPZ * (T)1.6 ) + (T)37.1 );
        }

        T nF1;
        T nF2;
        T nCell;
        T nOwn;

        Cells( anPermute, nPX + nMoveX, nPY + nMoveY, nPZ + nMoveZ, nF1, nF2, nOwn );

        T nRise = ReliefStep( ( nF2 - nF1 ) / nFurrow );

        Cells( anPermute, (T)1.9 * ( nX + ( nCrack * oAxis.x ) + nMoveX ), (T)1.9 * ( nY + ( nCrack * oAxis.y ) + nMoveY ),
               (T)1.9 * ( nZ + ( nCrack * oAxis.z ) + nMoveZ ), nF1, nF2, nCell );

        T nSplit = (T)1.0 - ReliefStep( ( nF2 - nF1 ) / ( (T)0.6 * nFurrow ) );
        T nGrain = Noise( anPermute, nPX * (T)9.0, nPY * (T)9.0, nPZ * (T)9.0 );
        T nValue = nRise * ( (T)0.72 + ( (T)0.2 * nOwn ) ) * ( (T)1.0 - ( (T)0.35 * nSplit ) ) + ( (T)0.08 * nGrain * ( (T)0.3 + nRise ) );

        return ( nValue < (T)0.0 ) ? (T)0.0 : ( nValue > (T)1.0 ) ? (T)1.0 : nValue;
    }
}

#endif // RAY_SHARED_RELIEF_H
