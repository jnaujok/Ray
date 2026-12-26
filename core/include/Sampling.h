/*************************************************************************
*   Sampling                                                             *
*                                                                        *
*   Helpers for the effects that trace a ray (or a shadow ray) in one of *
*   many directions: rough glass and mirrors, and area lights. Nothing   *
*   here is random: each ray carries a sample point and a key            *
*   (CRay::SamplePoint), worked out from where its primary ray fell in   *
*   its pixel, so the same scene always gives the same image, and        *
*   networked engines give exactly what threads do. The math is the      *
*   shared code's (core/shared/SharedSampling.h), which the GPU uses too. *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SAMPLING_H__
#define __SAMPLING_H__

#include "Globals.h"
#include "Vector.h"
#include "SharedBridge.h"
#include "SharedSampling.h"

#include <math.h>
#include <stdint.h>

namespace RaySampling
{
        // What a sample is for, so each use gets its own shift of the
        // ray's sample point.
    enum EPurpose
    {
        PURPOSE_REFLECT = 0x5245464CULL,        // a rough mirror's direction
        PURPOSE_REFRACT = 0x52465241ULL,        // rough glass's direction
        PURPOSE_LIGHT = 0x4C494748ULL,          // plus the light's index: a point on an area light
        PURPOSE_ENVIRONMENT = 0x454E5649ULL,    // a direction toward the sky, for the environment's light
        PURPOSE_WAVELENGTH = 0x57415645ULL,     // the wavelengths white light splits into (spectral dispersion)
        PURPOSE_INDIRECT = 0x494E4449ULL,       // a direction to gather bounced light from (indirect light)
        PURPOSE_VOLUME = 0x564F4C55ULL,         // where in each step a textured absorption is read (glass)
        PURPOSE_GLOW = 0x474C4F57ULL,           // plus the object's place among the glowing: a direction toward it
        PURPOSE_HAZE = 0x48415A45ULL,           // plus the light's index: where along a ray the haze scatters its light
        PURPOSE_PICK = 0x5049434BULL,           // which lights a point is shaded from (weighted light sampling)
        PURPOSE_SHUTTER = 0x53485554ULL,        // when in the shutter a camera sample is traced (motion blur)
        PURPOSE_COAT = 0x434F4154ULL,           // a layered material's coat: its rough reflection's direction
        PURPOSE_SUBSURFACE = 0x53554253ULL,     // plus twice the probe: where a subsurface material probes, and what it finds there
        PURPOSE_PATH = 0x50415448ULL,           // the path integrator: the direction a path leaves a matte surface in
        PURPOSE_ROULETTE = 0x524F554CULL,       // the path integrator: whether a path ends at a surface (Russian roulette)
        PURPOSE_HAIR = 0x48414952ULL            // plus 0 to 3: the direction a hair scatters light from, where across it, and where in the sky it looks for light
    };

        /// SplitMix64's finalizer.
    inline uint64_t Mix( uint64_t nValue ) { return RayShared::Mix( nValue ); }

        /// The noise seed of the tile this thread is tracing (0: none, the
        /// usual), from the scene's "noiseFrame" and "noiseSample" settings
        /// (CSettings::NoiseKey), so each frame and sample of a sequence
        /// can have noise of its own and still be reproducible. CTileTracer
        /// arms it for each tile; the samplers, the lens and the camera
        /// ray's sample key mix it in through Seeded.
    inline uint64_t &NoiseSeedSlot( void )
    {
        static thread_local uint64_t s_nSeed = 0;

        return s_nSeed;
    }
    inline uint64_t NoiseSeed( void ) { return NoiseSeedSlot(); }
    inline void ArmNoiseSeed( uint64_t nSeed ) { NoiseSeedSlot() = nSeed; }

        /// nKey with the armed noise seed mixed in; nKey itself when there is
        /// none, so a scene with no seed traces exactly as before.
    inline uint64_t Seeded( uint64_t nKey )
    {
        uint64_t nSeed = NoiseSeed();

        return ( nSeed == 0 ) ? nKey : Mix( nKey ^ nSeed );
    }

        /// A number from 0 up to 1 from a hash's top bits.
    inline FLT Unit( uint64_t nValue ) { return (FLT)RayShared::Unit( nValue ); }

        /// Where index nIndex (0 up to nCount) goes in a shuffle of 0 up to
        /// nCount picked by nSeed: Kensler's stateless permutation
        /// ("Correlated Multi-Jittered Sampling", 2013).
    inline uint32_t Permute( uint32_t nIndex, uint32_t nCount, uint32_t nSeed )
    {
        return RayShared::Permute( nIndex, nCount, nSeed );
    }

        /// The fractional part, from 0 up to 1.
    inline FLT Wrap( FLT nValue ) { return RayShared::Wrap<FLT>( nValue ); }

        /// The kth of several points spread over the unit square from
        /// (nU, nV): Roberts's R2 sequence, shifted to start there, so a few
        /// points cover it evenly and k = 0 is (nU, nV) itself.
    inline void Spread( FLT nU, FLT nV, int nK, FLT &nOutU, FLT &nOutV )
    {
        RayShared::Spread<FLT>( nU, nV, nK, nOutU, nOutV );
    }

        /// Shirley and Chiu's concentric map from the unit square to the
        /// unit disc, which keeps evenly spread points evenly spread.
    inline void ConcentricDisc( FLT nU, FLT nV, FLT &nX, FLT &nY )
    {
        RayShared::ConcentricDisc<FLT>( nU, nV, nX, nY );
    }

        /// Two unit vectors at right angles to the unit vector oAxis and to
        /// each other.
    inline void Basis( CVector oAxis, CVector &oFirst, CVector &oSecond )
    {
        RayBridge::SVec oSharedFirst;
        RayBridge::SVec oSharedSecond;

        RayShared::Basis<FLT>( RayBridge::Vec( oAxis ), oSharedFirst, oSharedSecond );
        oFirst = RayBridge::Vector( oSharedFirst );
        oSecond = RayBridge::Vector( oSharedSecond );
    }

        /// A direction in the cone about the unit vector oAxis whose edge
        /// is at cosine 1 - nSpan (nSpan 2: every direction), even over its
        /// solid angle (2 pi nSpan), from the point (nU, nV) of the unit
        /// square.
    inline CVector Cone( CVector oAxis, FLT nSpan, FLT nU, FLT nV )
    {
        return RayBridge::Vector( RayShared::Cone<FLT>( RayBridge::Vec( oAxis ), nSpan, nU, nV ) );
    }

        /// A microfacet normal about the unit normal oNormal, drawn from the
        /// GGX (Trowbridge-Reitz) distribution of roughness nAlpha from the
        /// point (nU, nV) of the unit square: tilted from the normal by
        /// atan( alpha sqrt( u / ( 1 - u ) ) ), turned 2 pi v round it.
    inline CVector Microfacet( CVector oNormal, FLT nAlpha, FLT nU, FLT nV )
    {
        return RayBridge::Vector( RayShared::Microfacet<FLT>( RayBridge::Vec( oNormal ), nAlpha, nU, nV ) );
    }
}

#endif // __SAMPLING_H__
