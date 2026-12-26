/*************************************************************************
*   SharedEnvironment                                                    *
*                                                                        *
*   The environment's math as shared code (2026-alpha-0.38.3): where a  *
*   direction looks in its image, the gradient sky's color, a picture's  *
*   pixels blended between, and the light the whole sky sends a surface  *
*   from its map. CEnvironment calls these with double, the GPU backend  *
*   with float. Each is the CPU's own arithmetic, in its order.          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_ENVIRONMENT_H
#define RAY_SHARED_ENVIRONMENT_H

#include "RayShared.h"

namespace RayShared
{
        /// Where in an environment's image a direction looks: u from 0 at
        /// the left to 1 at the right (longitude 0 along +z, in the middle),
        /// v from 0 at the top to 1 at the bottom (CEnvironment::ImageCoords).
    template <class T>
    RAY_HD_INLINE void EnvironmentCoords( T nX, T nY, T nZ, T nRotation, T &nU, T &nV )
    {
        T nLength = Sqrt( ( nX * nX ) + ( nY * nY ) + ( nZ * nZ ) );
        T nHeight = nY / nLength;

        if ( nHeight > (T)1.0 )
            nHeight = (T)1.0;
        if ( nHeight < (T)-1.0 )
            nHeight = (T)-1.0;

        T nLongitude = Atan2( nX, nZ ) - ( nRotation * Pi<T>() / (T)180.0 );

        nU = (T)0.5 + ( nLongitude / ( (T)2.0 * Pi<T>() ) );
        nU = nU - Floor( nU );
        nV = Acos( nHeight ) / Pi<T>();
    }

        /// The gradient sky's color along a direction, before its intensity:
        /// the horizon's blended toward the zenith's (above) or the
        /// ground's (below) by the height to the power nExponent.
    template <class T>
    RAY_HD_INLINE TColor<T> SkyColor( T nX, T nY, T nZ, const TColor<T> &oZenith, const TColor<T> &oHorizon, const TColor<T> &oGround,
                                      T nExponent )
    {
        T         nLength = Sqrt( ( nX * nX ) + ( nY * nY ) + ( nZ * nZ ) );
        T         nHeight = ( nLength > (T)0.0 ) ? nY / nLength : (T)0.0;
        TColor<T> oFar = ( nHeight >= (T)0.0 ) ? oZenith : oGround;
        T         nBlend = Pow( Abs( nHeight ), nExponent );

        if ( nBlend > (T)1.0 )
            nBlend = (T)1.0;

        TColor<T> oNear = Scale( oHorizon, (T)1.0 - nBlend );
        TColor<T> oAway = Scale( oFar, nBlend );

        return Add( oNear, oAway );
    }

        /// A pixel of an equirectangular picture (three floats a pixel, top
        /// row first): around the sides it wraps, at the top and bottom it
        /// stops.
    template <class T>
    RAY_HD_INLINE TColor<T> PanoramaPixel( const float *anPixels, int nWidth, int nHeight, int nX, int nY )
    {
        nX = ( ( nX % nWidth ) + nWidth ) % nWidth;
        nY = ( nY < 0 ) ? 0 : ( nY >= nHeight ) ? nHeight - 1 : nY;

        const float *pPixel = anPixels + ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3;

        return Color<T>( (T)pPixel[ 0 ], (T)pPixel[ 1 ], (T)pPixel[ 2 ] );
    }

        /// An equirectangular picture at (nU, nV), its four nearest pixels
        /// blended (CEnvironment::ImageColor).
    template <class T>
    RAY_HD_INLINE TColor<T> PanoramaColor( const float *anPixels, int nWidth, int nHeight, T nU, T nV )
    {
        T   nPX = ( nU * nWidth ) - (T)0.5;
        T   nPY = ( nV * nHeight ) - (T)0.5;
        T   nX0 = Floor( nPX );
        T   nY0 = Floor( nPY );
        T   nFX = nPX - nX0;
        T   nFY = nPY - nY0;
        int nIX = (int)nX0;
        int nIY = (int)nY0;

        TColor<T> oTop = Scale( PanoramaPixel<T>( anPixels, nWidth, nHeight, nIX, nIY ), (T)1.0 - nFX );
        TColor<T> oTopRight = Scale( PanoramaPixel<T>( anPixels, nWidth, nHeight, nIX + 1, nIY ), nFX );
        TColor<T> oBottom = Scale( PanoramaPixel<T>( anPixels, nWidth, nHeight, nIX, nIY + 1 ), (T)1.0 - nFX );
        TColor<T> oBottomRight = Scale( PanoramaPixel<T>( anPixels, nWidth, nHeight, nIX + 1, nIY + 1 ), nFX );
        TColor<T> oUpper = Add( oTop, oTopRight );
        TColor<T> oLower = Add( oBottom, oBottomRight );
        TColor<T> oUpperPart = Scale( oUpper, (T)1.0 - nFY );
        TColor<T> oLowerPart = Scale( oLower, nFY );

        return Add( oUpperPart, oLowerPart );
    }

        /// The sky's light reaching a surface facing (nU, nV) of the
        /// irradiance map (three floats a cell, nWidth by nHeight), its four
        /// nearest cells blended channel by channel (CEnvironment::
        /// IrradianceIn).
    template <class T>
    RAY_HD_INLINE TColor<T> IrradianceColor( const float *anMap, int nWidth, int nHeight, T nU, T nV )
    {
        T nX = ( nU * nWidth ) - (T)0.5;
        T nY = ( nV * nHeight ) - (T)0.5;
        T nX0 = Floor( nX );
        T nY0 = Floor( nY );
        T nFX = nX - nX0;
        T nFY = nY - nY0;
        T anColor[ 3 ];

        for ( int nIndex = 0; nIndex < 3; nIndex++ )
        {
            T anCorner[ 4 ];

            for ( int nCorner = 0; nCorner < 4; nCorner++ )
            {
                int nCX = ( ( ( (int)nX0 + ( nCorner & 1 ) ) % nWidth ) + nWidth ) % nWidth;
                int nCY = (int)nY0 + ( nCorner >> 1 );

                nCY = ( nCY < 0 ) ? 0 : ( nCY >= nHeight ) ? nHeight - 1 : nCY;
                anCorner[ nCorner ] = (T)anMap[ ( ( ( (size_t)nCY * nWidth ) + nCX ) * 3 ) + nIndex ];
            }

            T nTop = ( anCorner[ 0 ] * ( (T)1.0 - nFX ) ) + ( anCorner[ 1 ] * nFX );
            T nBottom = ( anCorner[ 2 ] * ( (T)1.0 - nFX ) ) + ( anCorner[ 3 ] * nFX );

            anColor[ nIndex ] = ( nTop * ( (T)1.0 - nFY ) ) + ( nBottom * nFY );
        }
        return Color<T>( anColor[ 0 ], anColor[ 1 ], anColor[ 2 ] );
    }

        /// Which of nCount steps of a rising table (nCount + 1 long, from 0
        /// to 1) holds nAt, and how far into that step it is (1.8).
    template <class T, class TTable>
    RAY_HD_INLINE int AimStep( const TTable *pTable, int nCount, T nAt, T &nInto )
    {
        int nLow = 0;
        int nHigh = nCount;

        while ( nHigh - nLow > 1 )
        {
            int nMiddle = ( nLow + nHigh ) / 2;

            if ( (T)pTable[ nMiddle ] <= nAt )
                nLow = nMiddle;
            else
                nHigh = nMiddle;
        }

        T nStep = (T)pTable[ nLow + 1 ] - (T)pTable[ nLow ];

        nInto = ( nStep > (T)0.0 ) ? ( nAt - (T)pTable[ nLow ] ) / nStep : (T)0.5;
        nInto = ( nInto < (T)0.0 ) ? (T)0.0 : ( nInto > (T)1.0 ) ? (T)1.0 : nInto;
        return nLow;
    }

        /// A direction toward an image's light, the brighter the likelier
        /// (CEnvironment::AimLight, 1.8): from the rows' and cells' shares
        /// added up (anRows, nHeight + 1; anCells, nWidth + 1 a row), a row,
        /// a cell of it, and a place in the cell, even over its part of the
        /// sphere. anDirection is a unit vector; nChance its chance by solid
        /// angle. False where there is no chance of it.
    template <class T, class TTable>
    RAY_HD_INLINE bool EnvironmentAim( const TTable *anRows, const TTable *anCells, int nWidth, int nHeight, T nRotation, T nU, T nV,
                                       T anDirection[ 3 ], T &nChance )
    {
        T             nDown;
        T             nOver;
        int           nRow = AimStep<T, TTable>( anRows, nHeight, nV, nDown );
        const TTable *pRow = anCells + ( (size_t)nRow * ( nWidth + 1 ) );
        int           nColumn = AimStep<T, TTable>( pRow, nWidth, nU, nOver );
        T             nTop = Cos( Pi<T>() * nRow / nHeight );
        T             nBottom = Cos( Pi<T>() * ( nRow + 1 ) / nHeight );
        T             nY = nTop + ( ( nBottom - nTop ) * nDown );
        T             nRest = (T)1.0 - ( nY * nY );
        T             nAcross = Sqrt( ( nRest > (T)0.0 ) ? nRest : (T)0.0 );
            // The way the image is turned (EnvironmentCoords turns it back).
        T             nLongitude = ( ( ( ( nColumn + nOver ) / nWidth ) - (T)0.5 ) * (T)2.0 * Pi<T>() ) + ( nRotation * Pi<T>() / (T)180.0 );

        nChance = ( (T)anRows[ nRow + 1 ] - (T)anRows[ nRow ] ) * ( (T)pRow[ nColumn + 1 ] - (T)pRow[ nColumn ] ) *
                  nWidth / ( (T)2.0 * Pi<T>() * ( nTop - nBottom ) );
        anDirection[ 0 ] = Sin( nLongitude ) * nAcross;
        anDirection[ 1 ] = nY;
        anDirection[ 2 ] = Cos( nLongitude ) * nAcross;
        return nChance > (T)0.0;
    }

        /// The chance EnvironmentAim has of drawing a direction (any length
        /// but 0) (CEnvironment::AimChance).
    template <class T, class TTable>
    RAY_HD_INLINE T EnvironmentAimChance( const TTable *anRows, const TTable *anCells, int nWidth, int nHeight, T nRotation, T nX, T nY, T nZ )
    {
        T nU;
        T nV;

        EnvironmentCoords<T>( nX, nY, nZ, nRotation, nU, nV );

        int nColumn = (int)( nU * nWidth );
        int nRow = (int)( nV * nHeight );

        nColumn = ( nColumn < 0 ) ? 0 : ( nColumn >= nWidth ) ? nWidth - 1 : nColumn;
        nRow = ( nRow < 0 ) ? 0 : ( nRow >= nHeight ) ? nHeight - 1 : nRow;

        const TTable *pRow = anCells + ( (size_t)nRow * ( nWidth + 1 ) );
        T             nTall = Cos( Pi<T>() * nRow / nHeight ) - Cos( Pi<T>() * ( nRow + 1 ) / nHeight );

        return ( (T)anRows[ nRow + 1 ] - (T)anRows[ nRow ] ) * ( (T)pRow[ nColumn + 1 ] - (T)pRow[ nColumn ] ) * nWidth /
               ( (T)2.0 * Pi<T>() * nTall );
    }
}

#endif // RAY_SHARED_ENVIRONMENT_H
