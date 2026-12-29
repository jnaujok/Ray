/*************************************************************************
*   SharedCurves                                                         *
*                                                                        *
*   Strands (Curves.h, 1.8.1): a piece of a strand is a cubic Bezier     *
*   curve of four points, each x, y, z and the radius there, sixteen     *
*   numbers in a row. Here are its point and slope, and the frame at a   *
*   point of its surface (the strand's direction and the outward         *
*   normal), which the CPU and the GPU both shade with. Each backend     *
*   finds where a ray meets a strand in its own way: the CPU halves the  *
*   curve in the ray's frame (Curves.cpp), the GPU uses OptiX's curves.  *
*                                                                        *
*   Grown hairs (fur) are all of the same number of points, with one     *
*   width from root to tip, and there can be millions, so a backend is   *
*   given only their points (1.8.9): a piece of one is worked out when a *
*   ray needs it (CurveGrownPiece).                                      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_CURVES_H
#define RAY_SHARED_CURVES_H

#include "RayShared.h"

namespace RayShared
{
        /// A curves object in a snapshot: where its pieces are among all
        /// the curves' pieces, and where what they are made from is kept.
    struct SCurveRecord
    {
        int                 nFirstSegment;
        int                 nSegments;
        int                 nShape;         // the shape it belongs to
        int                 nPoints;        // a grown hair's points; 0: strands of the scene's own, kept piece by piece
        unsigned long long  nFirst;         // the first of its points (three numbers each), or of its pieces (sixteen)
        double              nRootRadius;    // grown hairs'
        double              nTipRadius;
        int                 nFirstRoot;     // the first of its hairs' roots ("coords": "skin"), or -1
        int                 nPad;
    };

        /// Which of nCount curves objects, in the order of their pieces, a
        /// piece belongs to.
    RAY_HD_INLINE int CurveOfSegment( const SCurveRecord *pCurves, int nCount, int nSegment )
    {
        int nLow = 0;
        int nHigh = nCount - 1;

        while ( nLow < nHigh )
        {
            int nMiddle = ( nLow + nHigh + 1 ) / 2;

            if ( pCurves[ nMiddle ].nFirstSegment <= nSegment )
                nLow = nMiddle;
            else
                nHigh = nMiddle - 1;
        }
        return nLow;
    }

        /// The sixteen numbers of a grown hair's nPiece-th piece, from the
        /// hair's own points (nPoints of three numbers): the Catmull-Rom
        /// spline through them, a point added past each end (its neighbor
        /// mirrored), as CCurves::PieceOf makes it.
    template <class T, class P>
    RAY_HD_INLINE void CurveGrownPiece( const P *anHair, int nPoints, int nPiece, T nRootRadius, T nTipRadius, T anPiece[ 16 ] )
    {
        T   aanAt[ 4 ][ 4 ] = {};

        for ( int n = 0; n < 4; n++ )
        {
            int nPoint = nPiece - 1 + n;

            if ( nPoint < 0 || nPoint >= nPoints )
                continue;
            for ( int c = 0; c < 3; c++ )
                aanAt[ n ][ c ] = (T)anHair[ ( nPoint * 3 ) + c ];
            aanAt[ n ][ 3 ] = nRootRadius + ( ( nTipRadius - nRootRadius ) * (T)nPoint / (T)( nPoints - 1 ) );
        }
        for ( int c = 0; c < 4; c++ )
        {
            if ( nPiece == 0 )
                aanAt[ 0 ][ c ] = ( (T)2.0 * aanAt[ 1 ][ c ] ) - aanAt[ 2 ][ c ];
            if ( nPiece + 2 >= nPoints )
                aanAt[ 3 ][ c ] = ( (T)2.0 * aanAt[ 2 ][ c ] ) - aanAt[ 1 ][ c ];
            anPiece[ c ] = aanAt[ 1 ][ c ];
            anPiece[ 4 + c ] = aanAt[ 1 ][ c ] + ( ( aanAt[ 2 ][ c ] - aanAt[ 0 ][ c ] ) / (T)6.0 );
            anPiece[ 8 + c ] = aanAt[ 2 ][ c ] - ( ( aanAt[ 3 ][ c ] - aanAt[ 1 ][ c ] ) / (T)6.0 );
            anPiece[ 12 + c ] = aanAt[ 2 ][ c ];
        }
        for ( int n = 3; n < 16; n += 4 )
            anPiece[ n ] = ( anPiece[ n ] < (T)0.0 ) ? (T)0.0 : anPiece[ n ];
    }

        /// A piece's point (x, y, z and radius) and slope at nAt, 0 to 1.
    template <class T>
    RAY_HD_INLINE void CurvePoint( const T *anPoints, T nAt, T anPoint[ 4 ], T anSlope[ 4 ] )
    {
        T nLeft = (T)1.0 - nAt;
        T anWeights[ 4 ] = { nLeft * nLeft * nLeft, (T)3.0 * nLeft * nLeft * nAt, (T)3.0 * nLeft * nAt * nAt, nAt * nAt * nAt };
        T anSlopes[ 3 ] = { (T)3.0 * nLeft * nLeft, (T)6.0 * nLeft * nAt, (T)3.0 * nAt * nAt };

        for ( int c = 0; c < 4; c++ )
        {
            anPoint[ c ] = ( anWeights[ 0 ] * anPoints[ c ] ) + ( anWeights[ 1 ] * anPoints[ 4 + c ] ) +
                           ( anWeights[ 2 ] * anPoints[ 8 + c ] ) + ( anWeights[ 3 ] * anPoints[ 12 + c ] );
            anSlope[ c ] = ( anSlopes[ 0 ] * ( anPoints[ 4 + c ] - anPoints[ c ] ) ) +
                           ( anSlopes[ 1 ] * ( anPoints[ 8 + c ] - anPoints[ 4 + c ] ) ) +
                           ( anSlopes[ 2 ] * ( anPoints[ 12 + c ] - anPoints[ 8 + c ] ) );
        }
    }

    template <class T>
    RAY_HD_INLINE void CurveUnit( T anVector[ 3 ] )
    {
        T nLength = Sqrt( ( anVector[ 0 ] * anVector[ 0 ] ) + ( anVector[ 1 ] * anVector[ 1 ] ) + ( anVector[ 2 ] * anVector[ 2 ] ) );

        if ( nLength > (T)0.0 )
        {
            anVector[ 0 ] /= nLength;
            anVector[ 1 ] /= nLength;
            anVector[ 2 ] /= nLength;
        }
    }

        /// A unit vector square to the unit anAxis, the same for the same
        /// axis.
    template <class T>
    RAY_HD_INLINE void CurveSquareTo( const T anAxis[ 3 ], T anOut[ 3 ] )
    {
        int nLeast = 0;

        for ( int c = 1; c < 3; c++ )
        {
            if ( Abs( anAxis[ c ] ) < Abs( anAxis[ nLeast ] ) )
                nLeast = c;
        }
        for ( int c = 0; c < 3; c++ )
            anOut[ c ] = ( ( c == nLeast ) ? (T)1.0 : (T)0.0 ) - ( anAxis[ nLeast ] * anAxis[ c ] );
        CurveUnit( anOut );
    }

        /// The frame at anPoint on a piece's surface, where the piece's
        /// parameter is nAt: the strand's unit direction, root to tip, and
        /// the unit outward normal. A tube's normal points out from its axis
        /// and leans toward its thin end; a ribbon (bFlat), or a point right
        /// on the axis, faces the ray it is seen by (anToward, the ray's
        /// direction, or NULL: any side).
    template <class T>
    RAY_HD_INLINE void CurveFrame( const T *anPoints, T nAt, const T anPoint[ 3 ], const T *anToward, bool bFlat, T anTangent[ 3 ],
                                   T anNormal[ 3 ] )
    {
        T anOn[ 4 ], anSlope[ 4 ];

        CurvePoint( anPoints, nAt, anOn, anSlope );

        T nSpeed = Sqrt( ( anSlope[ 0 ] * anSlope[ 0 ] ) + ( anSlope[ 1 ] * anSlope[ 1 ] ) + ( anSlope[ 2 ] * anSlope[ 2 ] ) );

        if ( nSpeed > (T)0.0 )
        {
            for ( int c = 0; c < 3; c++ )
                anTangent[ c ] = anSlope[ c ] / nSpeed;
        }
        else
        {
                // A piece whose end points sit on their neighbors: its chord.
            for ( int c = 0; c < 3; c++ )
                anTangent[ c ] = anPoints[ 12 + c ] - anPoints[ c ];
            CurveUnit( anTangent );
            if ( anTangent[ 0 ] == (T)0.0 && anTangent[ 1 ] == (T)0.0 && anTangent[ 2 ] == (T)0.0 )
                anTangent[ 1 ] = (T)1.0;
        }

        T anOut[ 3 ] = { anPoint[ 0 ] - anOn[ 0 ], anPoint[ 1 ] - anOn[ 1 ], anPoint[ 2 ] - anOn[ 2 ] };
        T nAlong = ( anOut[ 0 ] * anTangent[ 0 ] ) + ( anOut[ 1 ] * anTangent[ 1 ] ) + ( anOut[ 2 ] * anTangent[ 2 ] );
        T nLength;

        for ( int c = 0; c < 3; c++ )
            anOut[ c ] -= nAlong * anTangent[ c ];
        nLength = Sqrt( ( anOut[ 0 ] * anOut[ 0 ] ) + ( anOut[ 1 ] * anOut[ 1 ] ) + ( anOut[ 2 ] * anOut[ 2 ] ) );
        if ( bFlat || ! ( nLength > (T)1e-9 * ( anOn[ 3 ] + (T)1e-30 ) ) )
        {
            nLength = (T)0.0;
            if ( anToward )
            {
                T nDown = ( anToward[ 0 ] * anTangent[ 0 ] ) + ( anToward[ 1 ] * anTangent[ 1 ] ) + ( anToward[ 2 ] * anTangent[ 2 ] );

                for ( int c = 0; c < 3; c++ )
                    anOut[ c ] = ( nDown * anTangent[ c ] ) - anToward[ c ];
                nLength = Sqrt( ( anOut[ 0 ] * anOut[ 0 ] ) + ( anOut[ 1 ] * anOut[ 1 ] ) + ( anOut[ 2 ] * anOut[ 2 ] ) );
            }
            if ( ! ( nLength > (T)0.0 ) )
            {
                CurveSquareTo( anTangent, anOut );
                nLength = (T)1.0;
            }
            for ( int c = 0; c < 3; c++ )
                anNormal[ c ] = anOut[ c ] / nLength;
            return;
        }

        T nLean = ( nSpeed > (T)0.0 ) ? anSlope[ 3 ] / nSpeed : (T)0.0;

        for ( int c = 0; c < 3; c++ )
            anNormal[ c ] = ( anOut[ c ] / nLength ) - ( nLean * anTangent[ c ] );
        CurveUnit( anNormal );
    }

        /// How far around a tube a normal is, 0 up to 1, from the direction
        /// CurveSquareTo gives its axis.
    template <class T>
    RAY_HD_INLINE T CurveAround( const T anTangent[ 3 ], const T anNormal[ 3 ] )
    {
        T anFirst[ 3 ], anSecond[ 3 ];

        CurveSquareTo( anTangent, anFirst );
        anSecond[ 0 ] = ( anTangent[ 1 ] * anFirst[ 2 ] ) - ( anTangent[ 2 ] * anFirst[ 1 ] );
        anSecond[ 1 ] = ( anTangent[ 2 ] * anFirst[ 0 ] ) - ( anTangent[ 0 ] * anFirst[ 2 ] );
        anSecond[ 2 ] = ( anTangent[ 0 ] * anFirst[ 1 ] ) - ( anTangent[ 1 ] * anFirst[ 0 ] );

        T nAngle = Atan2( ( anNormal[ 0 ] * anSecond[ 0 ] ) + ( anNormal[ 1 ] * anSecond[ 1 ] ) + ( anNormal[ 2 ] * anSecond[ 2 ] ),
                          ( anNormal[ 0 ] * anFirst[ 0 ] ) + ( anNormal[ 1 ] * anFirst[ 1 ] ) + ( anNormal[ 2 ] * anFirst[ 2 ] ) );

        if ( nAngle < (T)0.0 )
            nAngle += (T)2.0 * (T)3.14159265358979323846;
        return nAngle / ( (T)2.0 * (T)3.14159265358979323846 );
    }
}

#endif // RAY_SHARED_CURVES_H
