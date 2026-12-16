/*************************************************************************
*   SharedAdaptive                                                       *
*                                                                        *
*   The adaptive sampler as shared code (2026-alpha-0.38.4.6): where a  *
*   pixel's rays fall (the R2 sequence from a shift of the pixel's own), *
*   the running sums it keeps, and when the pixel has enough: its least  *
*   rays, then the error in its mean brightness (or its worst channel's, *
*   times Student's t at a confidence) under the threshold, or its most. *
*   CAdaptiveSampler calls these, and so does the GPU, both in double.   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_ADAPTIVE_H
#define RAY_SHARED_ADAPTIVE_H

#include "RayShared.h"
#include "SharedSampling.h"

namespace RayShared
{
        /// A pixel's sums so far.
    struct SAdaptiveState
    {
        double      adSum[ 3 ];
        double      dBrightness;
        double      dSquares;
        double      adChannel[ 3 ];
        double      adChannelSquares[ 3 ];
        int         nRays;
    };

    RAY_HD_INLINE void AdaptiveStart( SAdaptiveState &oState )
    {
        oState.nRays = 0;
        oState.adSum[ 0 ] = oState.adSum[ 1 ] = oState.adSum[ 2 ] = 0.0;
        oState.dBrightness = oState.dSquares = 0.0;
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            oState.adChannel[ nChannel ] = oState.adChannelSquares[ nChannel ] = 0.0;
    }

        /// The pixel's shift of the sequence, from the sampler's seeded key.
    RAY_HD_INLINE void AdaptiveShift( uint64_t nSeedKey, int nX, int nY, double &dShiftU, double &dShiftV )
    {
        uint64_t nKey = Mix( Mix( nSeedKey ^ (uint64_t)(uint32_t)nX ) ^ (uint64_t)(uint32_t)nY );

        dShiftU = Unit( nKey );
        dShiftV = Unit( Mix( nKey ) );
    }

        /// Where ray nRay falls in its pixel: the R2 sequence's steps, 1 / g
        /// and 1 / g^2 where g^3 = g + 1, from the shift.
    RAY_HD_INLINE void AdaptivePoint( double dShiftU, double dShiftV, int nRay, double &dU, double &dV )
    {
        dU = AddD( dShiftU, MulD( 0.75487766624669276005, (double)( nRay + 1 ) ) );
        dV = AddD( dShiftV, MulD( 0.56984029099805326591, (double)( nRay + 1 ) ) );
        dU -= floor( dU );
        dV -= floor( dV );
    }

        /// A brightness or channel above this counts as this, so a pixel
        /// with a tiny, very bright highlight in it still settles.
    RAY_HD_INLINE double AdaptiveCap( double dValue )
    {
        if ( ! ( dValue > 0.0 ) )
            return 0.0;
        return ( dValue > 4.0 ) ? 4.0 : dValue;
    }

        /// Adds a ray's color; TRUE once the pixel has enough. adFactor (nMaximum
        /// + 1 of them, or NULL) is Student's t by ray count.
    RAY_HD_INLINE bool AdaptiveAdd( SAdaptiveState &oState, double dR, double dG, double dB, int nMinimum, int nMaximum, double dThreshold,
                                    bool bChannels, const double *adFactor )
    {
        double dBrightness = AdaptiveCap( AddD( AddD( MulD( 0.2126, dR ), MulD( 0.7152, dG ) ), MulD( 0.0722, dB ) ) );

        oState.adSum[ 0 ] += dR;
        oState.adSum[ 1 ] += dG;
        oState.adSum[ 2 ] += dB;
        oState.dBrightness += dBrightness;
        oState.dSquares = AddD( oState.dSquares, MulD( dBrightness, dBrightness ) );
        if ( bChannels )
        {
            double adValue[ 3 ] = { dR, dG, dB };

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                double dValue = AdaptiveCap( adValue[ nChannel ] );

                oState.adChannel[ nChannel ] += dValue;
                oState.adChannelSquares[ nChannel ] = AddD( oState.adChannelSquares[ nChannel ], MulD( dValue, dValue ) );
            }
        }
        oState.nRays++;

            // Done once it has its least, and the error in its average
            // brightness, sqrt( variance / n ), is under the threshold, or it
            // has its most.
        int  nRays = oState.nRays;
        bool bDone = ( nRays >= nMaximum );

        if ( ! bDone && nRays >= nMinimum )
        {
            if ( ! bChannels && ! adFactor )
            {
                    // The original rule, kept exactly.
                double dMean = oState.dBrightness / nRays;
                double dVariance = ( oState.dSquares - MulD( dMean, oState.dBrightness ) ) / ( nRays - 1 );

                if ( dVariance < 0.0 )
                    dVariance = 0.0;
                bDone = ( sqrt( dVariance / nRays ) <= dThreshold );
            }
            else
            {
                    // The largest variance among the measured values, times
                    // Student's t when a confidence is set.
                double dWorst = 0.0;
                int    nValues = bChannels ? 3 : 1;

                for ( int nValue = 0; nValue < nValues; nValue++ )
                {
                    double dSum = bChannels ? oState.adChannel[ nValue ] : oState.dBrightness;
                    double dSquares = bChannels ? oState.adChannelSquares[ nValue ] : oState.dSquares;
                    double dMean = dSum / nRays;
                    double dVariance = ( dSquares - MulD( dMean, dSum ) ) / ( nRays - 1 );

                    if ( dVariance > dWorst )
                        dWorst = dVariance;
                }

                double dError = sqrt( dWorst / nRays );

                if ( adFactor )
                    dError *= adFactor[ nRays ];
                bDone = ( dError <= dThreshold );
            }
        }
        return bDone;
    }
}

#endif // RAY_SHARED_ADAPTIVE_H
