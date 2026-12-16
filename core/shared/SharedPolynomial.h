/*************************************************************************
*   SharedPolynomial                                                     *
*                                                                        *
*   A polynomial's real roots in a range, as shared code                 *
*   (2026-alpha-0.38.4.12), for the shapes whose hits are its roots (the *
*   torus). It is the plain search CLocalShape::PolynomialRoots speeds   *
*   up: the roots of the derivative split the range into stretches that *
*   only rise or only fall, and each root is bisected down to            *
*   neighboring doubles. The CPU's own search skips work it can prove    *
*   would change nothing (a stretch certainly clear of zero, bisection   *
*   steps whose side is certain), so both find the same roots, bit for   *
*   bit (format_test checks it). It works in double on both: a float     *
*   quartic loses a torus. On the GPU every product and sum is rounded   *
*   on its own (MulD, AddD), as on the CPU.                              *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_POLYNOMIAL_H
#define RAY_SHARED_POLYNOMIAL_H

#include "RayShared.h"

namespace RayShared
{
        /// anCoeffs[ 0 ] + anCoeffs[ 1 ] x + ... by Horner's rule.
    RAY_HD_INLINE double PolynomialAt( const double *anCoeffs, int nDegree, double x )
    {
        double nValue = anCoeffs[ nDegree ];

        for ( int n = nDegree - 1; n >= 0; n-- )
            nValue = AddD( MulD( nValue, x ), anCoeffs[ n ] );
        return nValue;
    }

        /// The roots of a polynomial of degree nDegree (at most MOST) in
        /// [nLow, nHigh], in increasing order, into anRoots (room for
        /// nDegree): CLocalShape::PolynomialRoots without a tolerance. Each
        /// degree is its own function, so the search for the turning points
        /// is no recursion (which the GPU's programs avoid).
    template <int MOST>
    struct TPolynomialRoots
    {
        static RAY_HD int Find( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots )
        {
                // Leading coefficients that are zero (to rounding) lower the degree.
            double nScale = 0.0;

            for ( int n = 0; n <= nDegree; n++ )
                nScale = ( Abs( anCoeffs[ n ] ) > nScale ) ? Abs( anCoeffs[ n ] ) : nScale;
            if ( nScale == 0.0 )
                return 0;
            while ( nDegree > 0 && Abs( anCoeffs[ nDegree ] ) <= MulD( 1e-15, nScale ) )
                nDegree--;
            if ( nDegree < 1 || ! ( nHigh > nLow ) )
                return 0;
            if ( nDegree == 1 )
            {
                double x = -anCoeffs[ 0 ] / anCoeffs[ 1 ];

                if ( x >= nLow && x <= nHigh )
                {
                    anRoots[ 0 ] = x;
                    return 1;
                }
                return 0;
            }

                // The turning points split [nLow, nHigh] into stretches where
                // the polynomial only rises or only falls, so each holds one
                // root at most, found where its sign changes.
            double anDerivative[ MOST ];
            double anTurns[ MOST ];
            double anEnds[ MOST + 2 ];
            int    nTurns;
            int    nEnds = 0;
            int    nRoots = 0;

            for ( int n = 1; n <= nDegree; n++ )
                anDerivative[ n - 1 ] = MulD( anCoeffs[ n ], (double)n );
            nTurns = TPolynomialRoots<MOST - 1>::Find( anDerivative, nDegree - 1, nLow, nHigh, anTurns );

            anEnds[ nEnds++ ] = nLow;
            for ( int n = 0; n < nTurns; n++ )
                anEnds[ nEnds++ ] = anTurns[ n ];
            anEnds[ nEnds++ ] = nHigh;

            for ( int n = 0; n + 1 < nEnds; n++ )
            {
                double a = anEnds[ n ];
                double b = anEnds[ n + 1 ];
                double fa = PolynomialAt( anCoeffs, nDegree, a );
                double fb = PolynomialAt( anCoeffs, nDegree, b );

                if ( fa == 0.0 )
                {
                    if ( nRoots == 0 || anRoots[ nRoots - 1 ] != a )
                        anRoots[ nRoots++ ] = a;
                    continue;
                }
                if ( ( fa < 0.0 ) == ( fb < 0.0 ) || fb == 0.0 )
                {
                    if ( fb == 0.0 && n + 2 == nEnds )
                        anRoots[ nRoots++ ] = b;
                    continue;
                }

                    // Bisection to neighboring doubles.
                bool bNegative = ( fa < 0.0 );
                int  nStep = 0;

                while ( nStep < 200 )
                {
                    double m = AddD( a, b ) / 2.0;

                    if ( m <= a || m >= b )
                        break;

                    double fm = PolynomialAt( anCoeffs, nDegree, m );

                    nStep++;
                    if ( fm == 0.0 )
                    {
                        a = b = m;
                        break;
                    }

                    bool bRight = ( ( fm < 0.0 ) == bNegative );

                    a = bRight ? m : a;
                    b = bRight ? b : m;
                }
                anRoots[ nRoots++ ] = AddD( a, b ) / 2.0;
            }
            return nRoots;
        }
    };

        /// Degree 0 has no roots (the search above never asks below 1).
    template <>
    struct TPolynomialRoots<0>
    {
        static RAY_HD int Find( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots )
        {
            (void)anCoeffs;
            (void)nDegree;
            (void)nLow;
            (void)nHigh;
            (void)anRoots;
            return 0;
        }
    };
}

#endif // RAY_SHARED_POLYNOMIAL_H
