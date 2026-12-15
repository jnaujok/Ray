#include "Globals.h"
#include "SharedBridge.h"
#include "SharedTextures.h"

#include "NoiseTexture.h"

namespace
{
    const FLT s_anGray[] =
    {
        0.0, 0.0, 0.0,
        1.0, 1.0, 1.0,
    };
}

CNoiseTexture::CNoiseTexture( void ) :
    CSolidTexture( s_anGray, 2, 0.0 )
{
}

FLT CNoiseTexture::Pattern( FLT nX, FLT nY, FLT nZ ) const
{
        // The shared code's (SharedTextures.h), as the GPU works it out.
    return RayShared::NoisePattern<FLT>( m_anPermute, m_nOctaves, m_nTurbulence, nX, nY, nZ );
}
