/*************************************************************************
*   SharedSpectrum                                                       *
*                                                                        *
*   Light split by wavelength, as shared code (2026-alpha-0.38.4.23):    *
*   the color a wavelength looks (RaySpectrum::Weights' fit), where the  *
*   parts of a spectral split fall (RaySpectrum::PartWavelength), the    *
*   channel numbers rays carry (CLens::EChannel), and glass's index at a *
*   wavelength from its Abbe number (CLens::IndexAt, DispersedIndex).    *
*   The CPU calls these, and so does the GPU backend: each is the CPU's  *
*   own arithmetic, in its order.                                        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_SPECTRUM_H
#define RAY_SHARED_SPECTRUM_H

#include "RayShared.h"

#if !defined( __CUDACC__ )
#include <math.h>
#endif

namespace RayShared
{
        // The range a spectral split traces, in nanometers, and its parts.
    constexpr double SPECTRUM_SHORTEST = 380.0;
    constexpr double SPECTRUM_LONGEST = 720.0;
    const int    SPECTRUM_PARTS = 4;

        // A ray's channel (CLens::EChannel): every wavelength, red, green or
        // blue (the Fraunhofer C, d and F lines), or one wavelength,
        // CHANNEL_SPECTRAL plus its nanometers times 100.
    const int    CHANNEL_ALL = 0;
    const int    CHANNEL_RED = 1;
    const int    CHANNEL_GREEN = 2;
    const int    CHANNEL_BLUE = 3;
    const int    CHANNEL_SPECTRAL = 0x10000;

        // The Fraunhofer lines, in micrometers: the channels' wavelengths.
    constexpr double FRAUNHOFER_C = 0.65627;    // red
    constexpr double FRAUNHOFER_D = 0.58756;    // green
    constexpr double FRAUNHOFER_F = 0.48613;    // blue

        /// One lobe of the color matching fit: a Gaussian with a different
        /// width on each side of its peak.
    RAY_HD_INLINE double SpectrumLobe( double dWavelength, double dPeak, double dBelow, double dAbove )
    {
        double dSpread = ( dWavelength - dPeak ) / ( ( dWavelength < dPeak ) ? dBelow : dAbove );

        return exp( -0.5 * dSpread * dSpread );
    }

        /// The CIE 1931 2-degree color matching functions, by Wyman, Sloan
        /// and Shirley's multi-lobe fit ("Simple Analytic Approximations to
        /// the CIE XYZ Color Matching Functions", 2013), turned to linear
        /// sRGB.
    RAY_HD_INLINE void SpectrumLinearRGB( double dWavelength, double adRGB[ 3 ] )
    {
        double dX = ( 1.056 * SpectrumLobe( dWavelength, 599.8, 37.9, 31.0 ) ) + ( 0.362 * SpectrumLobe( dWavelength, 442.0, 16.0, 26.7 ) ) -
                    ( 0.065 * SpectrumLobe( dWavelength, 501.1, 20.4, 26.2 ) );
        double dY = ( 0.821 * SpectrumLobe( dWavelength, 568.8, 46.9, 40.5 ) ) + ( 0.286 * SpectrumLobe( dWavelength, 530.9, 16.3, 31.1 ) );
        double dZ = ( 1.217 * SpectrumLobe( dWavelength, 437.0, 11.8, 36.0 ) ) + ( 0.681 * SpectrumLobe( dWavelength, 459.0, 26.0, 13.8 ) );

        adRGB[ 0 ] = ( 3.2406 * dX ) - ( 1.5372 * dY ) - ( 0.4986 * dZ );
        adRGB[ 1 ] = ( -0.9689 * dX ) + ( 1.8758 * dY ) + ( 0.0415 * dZ );
        adRGB[ 2 ] = ( 0.0557 * dX ) - ( 0.2040 * dY ) + ( 1.0570 * dZ );
    }

        /// The wavelength of part nPart (0 to SPECTRUM_PARTS - 1) of a
        /// split, at nWhere (0 up to 1) evenly across that part.
    template <class T>
    RAY_HD_INLINE T SpectrumPartWavelength( int nPart, T nWhere )
    {
        return (T)SPECTRUM_SHORTEST + ( ( ( nPart + nWhere ) / SPECTRUM_PARTS ) * ( (T)SPECTRUM_LONGEST - (T)SPECTRUM_SHORTEST ) );
    }

        /// A wavelength's channel (CLens::WavelengthChannel).
    template <class T>
    RAY_HD_INLINE int WavelengthChannel( T nNanometers )
    {
        return CHANNEL_SPECTRAL + (int)floor( ( nNanometers * (T)100.0 ) + (T)0.5 );
    }

        /// A spectral channel's wavelength, in nanometers.
    template <class T>
    RAY_HD_INLINE T ChannelWavelength( int nChannel )
    {
        return ( nChannel - CHANNEL_SPECTRAL ) / (T)100.0;
    }

        /// Glass's index at a wavelength (micrometers) from its index at the
        /// d line and its Abbe number (CLens::IndexAt): Cauchy's
        /// n = A + B / wavelength^2, through n at the d line and the Abbe
        /// number V = ( n_d - 1 ) / ( n_F - n_C ).
    template <class T>
    RAY_HD_INLINE T AbbeIndexAt( T nIor, T nAbbe, T nMicrometers )
    {
        T nB = ( nIor - (T)1.0 ) /
               ( nAbbe * ( ( (T)1.0 / ( (T)FRAUNHOFER_F * (T)FRAUNHOFER_F ) ) - ( (T)1.0 / ( (T)FRAUNHOFER_C * (T)FRAUNHOFER_C ) ) ) );
        T nA = nIor - ( nB / ( (T)FRAUNHOFER_D * (T)FRAUNHOFER_D ) );

        return nA + ( nB / ( nMicrometers * nMicrometers ) );
    }

        /// Glass's index in a ray's channel (CLens::DispersedIndex).
    template <class T>
    RAY_HD_INLINE T DispersedIndex( T nIor, T nAbbe, int nChannel )
    {
        if ( nChannel == CHANNEL_ALL || nChannel == CHANNEL_GREEN || ! ( nAbbe > (T)0.0 ) || nIor == (T)1.0 )
            return nIor;
        if ( nChannel >= CHANNEL_SPECTRAL )
            return AbbeIndexAt<T>( nIor, nAbbe, ChannelWavelength<T>( nChannel ) / (T)1000.0 );
        return AbbeIndexAt<T>( nIor, nAbbe, ( nChannel == CHANNEL_RED ) ? (T)FRAUNHOFER_C : (T)FRAUNHOFER_F );
    }
}

#endif
