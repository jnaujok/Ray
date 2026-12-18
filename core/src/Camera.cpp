    #include "Globals.h"

#include "Camera.h"
#include "Scene.h"
#include "SimdLevel.h"
#include "FilmColorModel.h"
#include "TubeColorModel.h"
#include "CenterSampler.h"
#include "Sampling.h"
#include "ClipColorModel.h"
#include "SceneJson.h"

#include <math.h>

namespace
{
        // CCamera::SetAimOnly, for each thread.
    thread_local BOOL t_bAimOnly = FALSE;
}

void CCamera::SetAimOnly( BOOL bAimOnly )
{
    t_bAimOnly = bAimOnly;
}




#define CAMERA_VERSION      ((DWORD)1)

CCamera::CCamera( void )
{
    m_oPosition.Set( -2.0, 1.5, -7.0 );
    m_oPointAt.Set( 0.0, 0.0, 1.0 );
    m_oUp.Set( 0.0, 1.0, 0.0 );
    m_nVerticalAngle = 30.0 * RADIANS;
    m_nHorizontalAngle = 40.0 * RADIANS;
    m_nAspectRatio = 4.0 / 3.0;
    CalcRotate();
}

CCamera::CCamera( CVector oPosition, CVector oPointAt, FLT nVerticalAngle, FLT nHorizontalAngle, FLT nAspectRatio, CVector *poUp )
{
    m_oPosition = oPosition;
    m_oPointAt = oPointAt;
    m_nVerticalAngle = nVerticalAngle;
    m_nHorizontalAngle = nHorizontalAngle;
    if ( nAspectRatio == 0.0 )
        m_nAspectRatio = m_nHorizontalAngle / m_nVerticalAngle;
    else
        m_nAspectRatio = nAspectRatio;
    if ( poUp )
        m_oUp = *poUp;
    else
        m_oUp.Set( 0.0, 1.0, 0.0 );
    CalcRotate();
}

CCamera::CCamera( const CCamera &oSource )
{
    m_oPosition = oSource.m_oPosition;
    m_oPointAt = oSource.m_oPointAt;
    m_oUp = oSource.m_oUp;
    m_oMove = oSource.m_oMove;
    m_nVerticalAngle = oSource.m_nVerticalAngle;
    m_nHorizontalAngle = oSource.m_nHorizontalAngle;
    m_nAspectRatio = oSource.m_nAspectRatio;
    m_nClamp = oSource.m_nClamp;
    m_oBloom = oSource.m_oBloom;
    m_oDenoise = oSource.m_oDenoise;
    m_oFilters = oSource.m_oFilters;
    m_bSpectral = oSource.m_bSpectral;
    m_bPanorama = oSource.m_bPanorama;
    m_oReseau = oSource.m_oReseau;
    m_bMirror = oSource.m_bMirror;
    m_nClearance = oSource.m_nClearance;
    m_aoKeys = oSource.m_aoKeys;
    m_nInterpolation = oSource.m_nInterpolation;
    m_oBasePosition = oSource.m_oBasePosition;
    m_oBaseLookAt = oSource.m_oBaseLookAt;
    m_oBaseUp = oSource.m_oBaseUp;
    m_nBaseAngle = oSource.m_nBaseAngle;
    m_pSampler.reset( oSource.m_pSampler ? oSource.m_pSampler->Clone() : NULL );
    m_pColorModel.reset( oSource.m_pColorModel ? oSource.m_pColorModel->Clone() : NULL );
    m_pLens.reset( oSource.m_pLens ? oSource.m_pLens->Clone() : NULL );
    CalcRotate();
}

CCamera &CCamera::operator =( const CCamera &oSource )
{
    m_oPosition = oSource.m_oPosition;
    m_oPointAt = oSource.m_oPointAt;
    m_oUp = oSource.m_oUp;
    m_oMove = oSource.m_oMove;
    m_nVerticalAngle = oSource.m_nVerticalAngle;
    m_nHorizontalAngle = oSource.m_nHorizontalAngle;
    m_nAspectRatio = oSource.m_nAspectRatio;
    m_nClamp = oSource.m_nClamp;
    m_oBloom = oSource.m_oBloom;
    m_oDenoise = oSource.m_oDenoise;
    m_oFilters = oSource.m_oFilters;
    m_bSpectral = oSource.m_bSpectral;
    m_bPanorama = oSource.m_bPanorama;
    m_oReseau = oSource.m_oReseau;
    m_bMirror = oSource.m_bMirror;
    m_nClearance = oSource.m_nClearance;
    m_aoKeys = oSource.m_aoKeys;
    m_nInterpolation = oSource.m_nInterpolation;
    m_oBasePosition = oSource.m_oBasePosition;
    m_oBaseLookAt = oSource.m_oBaseLookAt;
    m_oBaseUp = oSource.m_oBaseUp;
    m_nBaseAngle = oSource.m_nBaseAngle;
    if ( this != &oSource )
    {
        m_pSampler.reset( oSource.m_pSampler ? oSource.m_pSampler->Clone() : NULL );
        m_pColorModel.reset( oSource.m_pColorModel ? oSource.m_pColorModel->Clone() : NULL );
        m_pLens.reset( oSource.m_pLens ? oSource.m_pLens->Clone() : NULL );
    }
    CalcRotate();
    return *this;
}


CCamera::~CCamera( void )
{
}

CPixelSampler &CCamera::GetSampler( void )
{
    if ( ! m_pSampler )
        m_pSampler.reset( new CCenterSampler );
    return *m_pSampler;
}

void CCamera::SetSampler( CPixelSampler *pSampler )
{
    m_pSampler.reset( pSampler );
}

CColorModel &CCamera::GetColorModel( void )
{
    if ( ! m_pColorModel )
        m_pColorModel.reset( new CClipColorModel );
    return *m_pColorModel;
}

void CCamera::SetColorModel( CColorModel *pColorModel )
{
    m_pColorModel.reset( pColorModel );
}

BOOL CCamera::SetLens( CLens *pLens )
{
    m_pLens.reset( pLens );
    CalcRotate();
    return m_strLensError.empty();
}

void CCamera::LensPoint( FLT nImageX, FLT nImageY, FLT &nLensU, FLT &nLensV ) const
{
    RayShared::LensPoint( RaySampling::Seeded( RayShared::LensMix( (uint64_t)(uint32_t)m_pLens->GetSeed() ) ), nImageX, nImageY, nLensU, nLensV );
}

BOOL CCamera::LensSnapshot( uint64_t nNoise, RayShared::SLensRecord &oRecord, std::vector<RayShared::SLensSurface> &aoSurfaces,
                            std::vector<RayShared::SLensPupil> &aoPupils, std::vector<double> aanPass[ 4 ] ) const
{
    if ( ! m_pLens || m_bPanorama || ! m_pLens->Snapshot( oRecord, aoSurfaces, aoPupils, aanPass ) )
        return FALSE;

    uint64_t nArmed = RaySampling::NoiseSeed();

    RaySampling::ArmNoiseSeed( nNoise );
    oRecord.nSeedBase = RaySampling::Seeded( RayShared::LensMix( (uint64_t)(uint32_t)m_pLens->GetSeed() ) );
    RaySampling::ArmNoiseSeed( nArmed );
    oRecord.bMirror = m_bMirror ? 1 : 0;
    oRecord.bReseau = m_oReseau.bOn ? 1 : 0;
    oRecord.nReseauCount = m_oReseau.nCount;
    oRecord.nReseauSpacing = m_oReseau.nSpacing;
    oRecord.nReseauSize = m_oReseau.nSize;
    oRecord.nReseauLine = m_oReseau.nLineWidth;
    oRecord.nScale = 1.0 / m_pLens->GetMillimetersPerUnit();
    auto Put = []( CVector oVector, double anTo[ 3 ] )
    {
        anTo[ 0 ] = oVector.GetX();
        anTo[ 1 ] = oVector.GetY();
        anTo[ 2 ] = oVector.GetZ();
    };

    Put( m_oPosition, oRecord.anPosition );
    Put( m_oRight, oRecord.anRight );
    Put( m_oTop, oRecord.anTop );
    Put( m_oForward, oRecord.anForward );
    return TRUE;
}

namespace
{
        // The lens rays a sampler asked for ahead (PrepareLensRays), for this
        // thread: the next pixel's samples, in each channel the tile tracer
        // will ask for, traced through the lens together.
    struct SLensAhead
    {
        const CLens                *pLens = NULL;
        FLT                         nAspect = 0.0;
        size_t                      nNext = 0;
        std::vector<int>            anChannel;
        std::vector<FLT>            anScreenX, anScreenY, anLensU, anLensV, anOrigins, anDirections, anWeights;
        std::vector<unsigned char>  abMade;
    };
    thread_local SLensAhead t_oAhead;
}

void CCamera::PrepareLensRays( CScene &oScene, int nRays, const FLT *anImageX, const FLT *anImageY )
{
    SLensAhead &oAhead = t_oAhead;

    oAhead.pLens = NULL;
    if ( ! m_pLens || m_bPanorama || nRays <= 0 || RaySimd::Active() == RaySimd::LEVEL_OFF )
        return;

        // The channels the tile tracer remakes each sample's ray in: one,
        // or a chromatic lens's three. A spectral camera's wavelengths are
        // picked as each sample is traced, so they aren't traced ahead.
    std::vector<int> anChannels;

    if ( GetChannels() == 1 )
        anChannels.push_back( 0 );
    else if ( ! IsSpectral() )
        anChannels = { 1, 2, 3 };
    else
        return;

        // The screen point and the lens point as CRay::CreateRayAt and
        // PrimaryRay work them out.
    CSettings  &oSettings = oScene.GetSettings();
    FLT         nWidth = (FLT)oSettings.GetImageWidth();
    FLT         nHeight = (FLT)oSettings.GetImageHeight();

    if ( ( nWidth <= 0.0 ) || ( nHeight <= 0.0 ) )
        nWidth = nHeight = 1.0;

    FLT                         nAspect = nWidth / nHeight;
    std::vector<FLT>            anScreenX( (size_t)nRays ), anScreenY( (size_t)nRays ), anLensU( (size_t)nRays ), anLensV( (size_t)nRays );
    std::vector<FLT>            anOrigins( (size_t)nRays * 3 ), anDirections( (size_t)nRays * 3 ), anWeights( (size_t)nRays );
    std::vector<unsigned char>  abMade( (size_t)nRays );
    size_t                      nEntries = (size_t)nRays * anChannels.size();

    for ( int nRay = 0; nRay < nRays; nRay++ )
    {
        FLT nScreenX = ( ( anImageX[ nRay ] * 2.0 ) / nWidth ) - 1.0;
        FLT nScreenY = 1.0 - ( ( anImageY[ nRay ] * 2.0 ) / nHeight );

        if ( m_bMirror )
            nScreenX = -nScreenX;
        anScreenX[ (size_t)nRay ] = nScreenX;
        anScreenY[ (size_t)nRay ] = nScreenY;
        LensPoint( anImageX[ nRay ], anImageY[ nRay ], anLensU[ (size_t)nRay ], anLensV[ (size_t)nRay ] );
    }
    oAhead.anChannel.resize( nEntries );
    oAhead.anScreenX.resize( nEntries );
    oAhead.anScreenY.resize( nEntries );
    oAhead.anLensU.resize( nEntries );
    oAhead.anLensV.resize( nEntries );
    oAhead.anOrigins.resize( nEntries * 3 );
    oAhead.anDirections.resize( nEntries * 3 );
    oAhead.anWeights.resize( nEntries );
    oAhead.abMade.resize( nEntries );
    for ( size_t nChannel = 0; nChannel < anChannels.size(); nChannel++ )
    {
        m_pLens->RayForMany( nRays, &anScreenX[ 0 ], &anScreenY[ 0 ], nAspect, &anLensU[ 0 ], &anLensV[ 0 ], anChannels[ nChannel ],
                             &anOrigins[ 0 ], &anDirections[ 0 ], &anWeights[ 0 ], &abMade[ 0 ] );

            // Kept sample by sample, each sample's channels in turn, the
            // order the tile tracer asks for them.
        for ( size_t nRay = 0; nRay < (size_t)nRays; nRay++ )
        {
            size_t nAt = ( nRay * anChannels.size() ) + nChannel;

            oAhead.anChannel[ nAt ] = anChannels[ nChannel ];
            oAhead.anScreenX[ nAt ] = anScreenX[ nRay ];
            oAhead.anScreenY[ nAt ] = anScreenY[ nRay ];
            oAhead.anLensU[ nAt ] = anLensU[ nRay ];
            oAhead.anLensV[ nAt ] = anLensV[ nRay ];
            oAhead.anWeights[ nAt ] = anWeights[ nRay ];
            oAhead.abMade[ nAt ] = abMade[ nRay ];
            for ( size_t nAxis = 0; nAxis < 3; nAxis++ )
            {
                oAhead.anOrigins[ ( nAt * 3 ) + nAxis ] = anOrigins[ ( nRay * 3 ) + nAxis ];
                oAhead.anDirections[ ( nAt * 3 ) + nAxis ] = anDirections[ ( nRay * 3 ) + nAxis ];
            }
        }
    }
    oAhead.pLens = m_pLens.get();
    oAhead.nAspect = nAspect;
    oAhead.nNext = 0;
}

BOOL CCamera::LensRay( FLT nScreenX, FLT nScreenY, FLT nAspect, FLT nLensU, FLT nLensV, FLT anOrigin[ 3 ], FLT anDirection[ 3 ],
                       int nChannel, FLT *pnWeight ) const
{
    SLensAhead &oAhead = t_oAhead;

        // Traced ahead with the pixel's other samples, if it was.
    if ( oAhead.pLens == m_pLens.get() && oAhead.nAspect == nAspect )
    {
        size_t nCount = oAhead.anScreenX.size();

        for ( size_t nLook = 0; nLook < nCount; nLook++ )
        {
            size_t nAt = ( oAhead.nNext + nLook ) % nCount;

            if ( oAhead.anChannel[ nAt ] == nChannel && oAhead.anScreenX[ nAt ] == nScreenX && oAhead.anScreenY[ nAt ] == nScreenY &&
                 oAhead.anLensU[ nAt ] == nLensU && oAhead.anLensV[ nAt ] == nLensV )
            {
                oAhead.nNext = nAt + 1;
                if ( pnWeight )
                    *pnWeight = oAhead.anWeights[ nAt ];
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                {
                    anOrigin[ nAxis ] = oAhead.anOrigins[ ( nAt * 3 ) + (size_t)nAxis ];
                    anDirection[ nAxis ] = oAhead.anDirections[ ( nAt * 3 ) + (size_t)nAxis ];
                }
                return oAhead.abMade[ nAt ] ? TRUE : FALSE;
            }
        }
    }
    return m_pLens->RayFor( nScreenX, nScreenY, nAspect, nLensU, nLensV, anOrigin, anDirection, nChannel, pnWeight );
}

BOOL CCamera::PrimaryRay( FLT nScreenX, FLT nScreenY, FLT nAspect, FLT nImageX, FLT nImageY, CVector &oOrigin, CVector &oDirection,
                          int nChannel, FLT *pnWeight )
{
    if ( pnWeight )
        *pnWeight = 1.0;
        // A direct positive is seen from the side the light fell on.
    if ( m_bMirror )
        nScreenX = -nScreenX;
    if ( m_bPanorama )
    {
            // Longitude across the image (the look-at direction in the
            // middle, right a quarter of the way round to the right), from
            // straight up at the top to straight down at the bottom: an
            // environment image's layout in the camera's own frame.
        FLT     nLongitude = nScreenX * PI;
        FLT     nPolar = ( ( 1.0 - nScreenY ) * 0.5 ) * PI;
        FLT     nAcross = (FLT)sin( (double)nPolar );
        CVector oUp( m_oUp );
        CVector oForward( m_oForward );

        oUp.Normalize();
        CVector oAlongUp( oUp * oUp.Dot( oForward ) );

        oForward = oForward - oAlongUp;
        if ( oForward.Magnitude() < 1e-9 )
            oForward = m_oTop;
        oForward.Normalize();

        CVector oRight( oUp.Cross( oForward ) );
        CVector oA( oRight * ( (FLT)sin( (double)nLongitude ) * nAcross ) );
        CVector oB( oUp * (FLT)cos( (double)nPolar ) );
        CVector oC( oForward * ( (FLT)cos( (double)nLongitude ) * nAcross ) );

        oOrigin = m_oPosition;
        oDirection = oA + oB;
        oDirection = oDirection + oC;
        oDirection.Normalize();
        return TRUE;
    }
    if ( ! m_pLens || t_bAimOnly )
    {
        oOrigin = m_oPosition;
        oDirection = RayDirection( nScreenX, nScreenY, nAspect );
        return TRUE;
    }

        // Where the ray falls in its pixel picks where it crosses the rear
        // element, so rays spread evenly over a pixel spread evenly over the
        // lens. A shift for each pixel (wrapping round) keeps neighboring
        // pixels from using the same points, which would show in the blur.
    FLT         nLensU, nLensV;
    FLT         anOrigin[ 3 ];
    FLT         anDirection[ 3 ];

    LensPoint( nImageX, nImageY, nLensU, nLensV );
        // A Reseau cross lies on the film itself: no light reaches the film
        // under it, whatever the lens does.
    if ( m_oReseau.bOn )
    {
        FLT nHalf = m_pLens->GetSensorWidth() * 0.5;

        if ( OnReseau( nScreenX * nHalf, nScreenY * nHalf / nAspect ) )
        {
            oOrigin = m_oPosition;
            oDirection = m_oForward;
            return FALSE;
        }
    }
    if ( ! LensRay( nScreenX, nScreenY, nAspect, nLensU, nLensV, anOrigin, anDirection, nChannel, pnWeight ) )
    {
        oOrigin = m_oPosition;
        oDirection = m_oForward;
        return FALSE;
    }

        // From the lens frame (mm, light toward +z) to the scene: +z is
        // backward, x right and y up.
    FLT     nScale = 1.0 / m_pLens->GetMillimetersPerUnit();
    CVector oRight( m_oRight * ( anOrigin[ 0 ] * nScale ) );
    CVector oTop( m_oTop * ( anOrigin[ 1 ] * nScale ) );
    CVector oBack( m_oForward * ( -anOrigin[ 2 ] * nScale ) );

    oOrigin = m_oPosition + oRight;
    oOrigin = oOrigin + oTop;
    oOrigin = oOrigin + oBack;

    CVector oDirRight( m_oRight * anDirection[ 0 ] );
    CVector oDirTop( m_oTop * anDirection[ 1 ] );
    CVector oDirBack( m_oForward * -anDirection[ 2 ] );

    oDirection = oDirRight + oDirTop;
    oDirection = oDirection + oDirBack;
    oDirection.Normalize();
    return TRUE;
}

BOOL CCamera::OnReseau( FLT nX, FLT nY ) const
{
    if ( ! m_oReseau.bOn || m_oReseau.nCount <= 0 )
        return FALSE;

    FLT nFirst = -0.5 * (FLT)( m_oReseau.nCount - 1 ) * m_oReseau.nSpacing;
    FLT nArm = 0.5 * m_oReseau.nSize;
    FLT nLine = 0.5 * m_oReseau.nLineWidth;

        // The nearest cross in each direction.
    int nColumn = (int)floor( (double)( ( nX - nFirst ) / m_oReseau.nSpacing ) + 0.5 );
    int nRow = (int)floor( (double)( ( nY - nFirst ) / m_oReseau.nSpacing ) + 0.5 );

    if ( nColumn < 0 || nColumn >= m_oReseau.nCount || nRow < 0 || nRow >= m_oReseau.nCount )
        return FALSE;

    FLT nDX = ABS( nX - ( nFirst + (FLT)nColumn * m_oReseau.nSpacing ) );
    FLT nDY = ABS( nY - ( nFirst + (FLT)nRow * m_oReseau.nSpacing ) );

    return ( ( nDX <= nArm && nDY <= nLine ) || ( nDY <= nArm && nDX <= nLine ) ) ? TRUE : FALSE;
}

namespace
{
        // The Apollo Hasselblads, and historic bodies.
    const CCamera::SBody s_aoBodies[] =
    {
        { "hasselblad-hec", "Hasselblad Electric Camera (500EL): 80 mm Planar, 6x6 on 70 mm film",
          "planar-80mm", 55.0, 8.0, FALSE },
        { "hasselblad-hdc", "Hasselblad Data Camera (500EL): 60 mm Biogon and Reseau plate, the lunar surface camera",
          "biogon-60mm-reseau", 53.0, 11.0, TRUE },
        { "hasselblad-lswc", "Hasselblad Lunar Surface Super-Wide-Angle Camera (SWC): fixed 38 mm Biogon",
          "biogon-38mm", 55.0, 11.0, FALSE },
        { "mitchell-bnc", "Mitchell BNC (1934): 35 mm, the Academy frame 22 mm wide, with the Cooke Speed Panchro 50 mm; "
          "its shutter needs about 10 mm behind the lens (estimated)",
          "speed-panchro-50mm", 22.0, 4.0, FALSE, 10.0, FALSE },
        { "mitchell-bnc-lyndon", "Mitchell BNC as Ed DiGiulio cut it back for Barry Lyndon (1974): the Zeiss Planar 50 mm f/0.7's "
          "rear element 4 mm from the film",
          "planar-50mm-f0.7", 22.0, 1.4, FALSE, 2.5, FALSE },
        { "leica-m3", "Leica M3 (1954): 24 x 36 mm on 35 mm film, a rangefinder (no mirror), with the 1958 Summicron 35 mm",
          "summicron-35mm", 36.0, 8.0, FALSE, 0.0, FALSE },
        { "nikon-f2", "Nikon F2 (1971): 24 x 36 mm on 35 mm film, a single-lens reflex, with the Nikkor-P Auto 105 mm f/2.5 "
          "redesigned that year (a Xenotar type, single-coated; multicoated as the Nikkor-P.C from 1973)",
          "nikkor-105mm", 36.0, 8.0, FALSE, 0.0, FALSE },
        { "view-4x5", "4 x 5 inch view camera, 120 mm across the sheet, on a bellows with the Zeiss Protar 200 mm",
          "zeiss-protar-200mm", 120.0, 22.0, FALSE, 0.0, FALSE },
        { "view-8x10", "8 x 10 inch view camera, 245 mm across the sheet, with the Cooke Series XV at 312 mm",
          "cooke-xv-312mm", 245.0, 32.0, FALSE, 0.0, FALSE },
        { "giroux-daguerreotype", "Giroux daguerreotype camera (1839): the Chevalier landscape lens on a whole plate, 216 mm "
          "across, a direct positive seen mirrored",
          "chevalier-landscape", 216.0, 16.0, FALSE, 0.0, TRUE, "daguerreotype", 900.0 },
        { "image-orthicon", "Studio television camera with a 3-inch image orthicon (1950s): the 32 mm wide raster on its "
          "photocathode, with the Cooke Speed Panchro 50 mm",
          "speed-panchro-50mm", 32.0, 5.6, FALSE, 0.0, FALSE, "image-orthicon", 0.0 },
        { "pye-mk3", "Pye Mk III studio camera (1955), the BBC's at Lime Grove, where Studio D made Doctor Who's first "
          "episode in 1963: a 3-inch image orthicon on the BBC's 405 lines, its 32 mm wide raster behind a four-lens turret "
          "of Taylor Hobson Cooke Ortals (50, 75, 127 and 203 mm), the 50 mm in place",
          "cooke-ortal-50mm", 32.0, 5.6, FALSE, 0.0, FALSE, "image-orthicon", 0.0, 405 },
            // 2026-alpha-0.29.10: Polaroid cameras. Each makes the whole print, frame
            // and all, so its format is the print's width; their lenses are
            // reconstructions (no prescription is published).
        { "polaroid-swinger", "Polaroid Swinger Model 20 (1965): a single-element plastic lens, 100 mm, on Type 20 "
          "roll film, a wallet-sized print 83 mm across; one shutter speed, the aperture set by its YES meter",
          "swinger-100mm", 83.0, 64.0, FALSE, 0.0, FALSE, "type-20", 1.0 / 200.0 },
        { "polaroid-colorpack", "Polaroid Colorpack (1969): a three-element 114 mm f/8.8 lens on 100-series pack film, "
          "Polacolor, a print 108 mm across",
          "colorpack-114mm", 108.0, 8.8, FALSE, 0.0, FALSE, "polacolor", 1.0 / 250.0 },
        { "polaroid-big-shot", "Polaroid Big Shot (1971): Andy Warhol's portrait camera, a single-element plastic 220 mm "
          "f/29 lens focused at about 1 m (give the lens that focusDistance), a flashcube at 1/50 s, on Polacolor",
          "big-shot-220mm", 108.0, 29.0, FALSE, 0.0, FALSE, "polacolor", 1.0 / 50.0 },
        { "polaroid-sx-70", "Polaroid SX-70 (1972): the folding SLR, a four-element glass 116 mm f/8 lens focused by "
          "its front element, its mirrors turning the picture right way round onto integral film, an 88 mm wide print",
          "sx-70-116mm", 88.0, 16.0, FALSE, 0.0, FALSE, "sx-70", 1.0 / 150.0 },
    };
}

const CCamera::SBody *CCamera::GetBodies( int &nCount )
{
    nCount = (int)( sizeof( s_aoBodies ) / sizeof( s_aoBodies[ 0 ] ) );
    return s_aoBodies;
}

DYNAMIC_IMPLEMENTS( CCamera, "camera" );


void CCamera::CalcRotate( void )
{
    CVector oCenterRay( m_oPointAt - m_oPosition );
    CVector oAxisX( 1.0, 0.0, 0.0 );
    CVector oAxisY( 0.0, 1.0, 0.0 );
    CVector oAxisZ( 0.0, 0.0, 1.0 );

    oCenterRay.Normalize();
    m_nXRotate = -ASIN( oAxisY.Dot( oCenterRay ) );
    m_nYRotate = -ASIN( oAxisX.Dot( oCenterRay ) );

    if ( oAxisZ.Dot( oCenterRay ) < 0 )
        m_nYRotate += PI;

        // The viewing basis. The scenes use left-handed coordinates: looking
        // down +Z with +Y up, +X is to the right.
    m_oForward = oCenterRay;
    if ( m_oForward.Magnitude() == 0.0 )
        m_oForward = oAxisZ;            // the camera looks at its own position

    CVector oUp( m_oUp );
    m_oRight = oUp.Cross( m_oForward );
    if ( m_oRight.Magnitude() < 1e-9 )
    {
            // Looking straight along the up vector: let the top of the image
            // face +Z when looking down and -Z when looking up, so +X stays
            // to the right.
        oUp.Set( 0.0, 0.0, ( m_oForward.GetY() < 0.0 ) ? 1.0 : -1.0 );
        m_oRight = oUp.Cross( m_oForward );
    }
    m_oRight.Normalize();
    m_oTop = m_oForward.Cross( m_oRight );
    m_oTop.Normalize();

        // A lens focuses at the look-at point unless it says otherwise.
    m_strLensError.clear();
    if ( m_pLens )
    {
        CVector     oToLookAt( m_oPointAt - m_oPosition );
        FLT         nThickness = 0.0, nGap = 0.0;
        std::string strGlass;

            // A filter behind the lens is a plate in the light's path.
        if ( m_oFilters.GetRearPlate( nThickness, nGap, strGlass ) )
            m_pLens->SetRearPlate( nThickness, nGap, strGlass );
        else
            m_pLens->SetRearPlate( 0.0, 0.0, "" );
        if ( m_pLens->Prepare( oToLookAt.Magnitude(), m_strLensError ) )
        {
                // The body's shutter or mirror needs room behind the lens.
            if ( m_nClearance > 0.0 && m_pLens->GetFilmDistance() < m_nClearance )
            {
                char achBuffer[ 256 ];

                snprintf( achBuffer, sizeof( achBuffer ),
                          "the lens's rear element would be %.1f mm from the film, but the body needs %.1f mm behind the lens",
                          (double)m_pLens->GetFilmDistance(), (double)m_nClearance );
                m_strLensError = achBuffer;
            }

                // Film exposed at the lens's working stop.
            if ( m_pColorModel && m_pColorModel->UsesLensStop() )
                m_pColorModel->SetWorkingStop( m_pLens->GetWorkingStop() );
        }
    }
}

BOOL CCamera::GetPolarizer( RayPolarizer::SState &oState ) const
{
    FLT nAngle;
    FLT nEfficiency;

    if ( ! m_oFilters.GetPolarizer( nAngle, nEfficiency ) )
        return FALSE;

        // Across the picture at 0 degrees, turning counterclockwise as the
        // picture is seen (a direct positive's picture is mirrored).
    FLT     nTurn = nAngle * PI / 180.0;
    CVector oRight( m_oRight );
    CVector oTop( m_oTop );

    if ( m_bMirror )
        oRight = oRight * -1.0;
    CVector oAcross( oRight * (FLT)cos( (double)nTurn ) );
    CVector oUpward( oTop * (FLT)sin( (double)nTurn ) );

    oState.oAxis = oAcross + oUpward;
    oState.oAxis.Normalize();
    oState.nEfficiency = nEfficiency;
    return TRUE;
}

CVector CCamera::RayDirection( FLT nScreenX, FLT nScreenY, FLT nAspect )
{
    FLT     nHalfHeight = TAN( m_nVerticalAngle / 2.0 );
    FLT     nHalfWidth = nHalfHeight * nAspect;
    CVector oRight( m_oRight * ( nScreenX * nHalfWidth ) );
    CVector oTop( m_oTop * ( nScreenY * nHalfHeight ) );
    CVector oDirection( m_oForward + oRight );

    oDirection = oDirection + oTop;
    oDirection.Normalize();

    return oDirection;
}

    // A sampler or color model: just its name when it has no settings, else
    // an object with its "type" and settings.
template <class T> static void PutModel( IASLib::CObjectNode &oNode, const char *strKey, const T &oModel )
{
    IASLib::CObjectNode *pModel = new IASLib::CObjectNode;

    pModel->put( "type", oModel.GetName() );
    oModel.ToJson( *pModel );
    if ( pModel->size() == 1 )
    {
        delete pModel;
        oNode.put( strKey, oModel.GetName() );
    }
    else
        oNode.set( strKey, pModel );
}

    // Reads oNode[ strKey ], if it is there, as a T made by T::Create.
template <class T> static BOOL GetModel( const IASLib::CJsonNode &oNode, const char *strKey, T *&pModel, const char *strWhat )
{
    const IASLib::CJsonNode *pField = oNode.get( strKey );
    std::string              strType;

    pModel = NULL;
    if ( pField == NULL )
        return TRUE;

    RayJson::CWhere oWhere( strKey );

    if ( ! RayJson::GetType( *pField, strType ) )
        return FALSE;

    pModel = T::Create( strType.c_str() );
    if ( pModel == NULL )
        return RayJson::Fail( std::string( "unknown " ) + strWhat + " \"" + strType + "\"" );
    if ( ! pModel->FromJson( *pField ) )
    {
        delete pModel;
        pModel = NULL;
        return FALSE;
    }
    return TRUE;
}

void CCamera::ToJson( IASLib::CObjectNode &oNode )
{
    RayJson::PutVector( oNode, "position", m_oPosition );
    RayJson::PutVector( oNode, "lookAt", m_oPointAt );
    RayJson::PutVector( oNode, "up", m_oUp );
    if ( Moves() && m_aoKeys.empty() )
        RayJson::PutVector( oNode, "move", m_oMove );
    RayJson::PutAngle( oNode, "verticalAngle", m_nVerticalAngle );
    if ( ! m_aoKeys.empty() )
    {
        IASLib::CArrayNode *pKeys = oNode.putArray( "keys" );

        for ( const SKey &oKey : m_aoKeys )
        {
            IASLib::CObjectNode *pKey = pKeys->addObject();

            RayJson::PutNumber( *pKey, "frame", oKey.nFrame );
            if ( oKey.bPosition )
                RayJson::PutVector( *pKey, "position", oKey.oPosition );
            if ( oKey.bLookAt )
                RayJson::PutVector( *pKey, "lookAt", oKey.oLookAt );
            if ( oKey.bUp )
                RayJson::PutVector( *pKey, "up", oKey.oUp );
            if ( oKey.bAngle )
                RayJson::PutAngle( *pKey, "verticalAngle", oKey.nAngle );
            if ( oKey.bEase )
                RayJson::PutBool( *pKey, "ease", TRUE );
        }
        if ( m_nInterpolation != RayKeys::SMOOTH )
            oNode.put( "interpolation", RayKeys::InterpolationName( m_nInterpolation ) );
    }
    RayJson::PutAngle( oNode, "horizontalAngle", m_nHorizontalAngle );
    RayJson::PutNumber( oNode, "aspectRatio", m_nAspectRatio );
    PutModel( oNode, "sampler", GetSampler() );
    PutModel( oNode, "colorModel", GetColorModel() );
    if ( m_nClamp > 0.0 )
        RayJson::PutNumber( oNode, "clamp", m_nClamp );
    if ( m_oBloom.IsOn() )
        m_oBloom.ToJson( *oNode.putObject( "bloom" ) );
    if ( m_oDenoise.IsOn() )
        m_oDenoise.ToJson( *oNode.putObject( "denoise" ) );
    if ( m_bSpectral )
        oNode.put( "dispersion", "spectral" );
    m_oFilters.ToJson( oNode );
    if ( m_bPanorama )
        oNode.put( "projection", "equirectangular" );
    if ( m_bMirror )
        RayJson::PutBool( oNode, "mirror", TRUE );
    if ( m_nClearance > 0.0 )
        RayJson::PutNumber( oNode, "clearance", m_nClearance );
    if ( m_pLens )
        m_pLens->ToJson( *oNode.putObject( "lens" ) );
    if ( m_oReseau.bOn )
    {
        IASLib::CObjectNode *pReseau = oNode.putObject( "reseau" );

        pReseau->put( "count", m_oReseau.nCount );
        RayJson::PutNumber( *pReseau, "spacing", m_oReseau.nSpacing );
        RayJson::PutNumber( *pReseau, "size", m_oReseau.nSize );
        RayJson::PutNumber( *pReseau, "lineWidth", m_oReseau.nLineWidth );
    }
}

BOOL CCamera::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "position", "lookAt", "up", "verticalAngle",
                                              "horizontalAngle", "aspectRatio",
                                              "sampler", "colorModel", "clamp", "dispersion", "lens",
                                              "body", "reseau", "projection", "bloom", "denoise", "move", "mirror",
                                              "clearance", "filters", "spectrum", "whiteBalance", "filterCompensation", "keys",
                                              "interpolation", NULL };
    CPixelSampler  *pSampler;
    CColorModel    *pColorModel;
    FLT             nClamp = 0.0;
    std::string     strDispersion = "rgb";
    std::string     strProjection = "perspective";

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetString( oNode, "projection", strProjection, FALSE ) ||
         ! RayJson::GetNumber( oNode, "clamp", nClamp, FALSE ) ||
         ! RayJson::GetString( oNode, "dispersion", strDispersion, FALSE ) ||
         ! RayJson::GetVector( oNode, "position", m_oPosition, TRUE ) ||
         ! RayJson::GetVector( oNode, "lookAt", m_oPointAt, TRUE ) ||
         ! RayJson::GetVector( oNode, "up", m_oUp, FALSE ) ||
         ! RayJson::GetVector( oNode, "move", m_oMove, FALSE ) ||
         ! RayJson::GetAngle( oNode, "verticalAngle", m_nVerticalAngle, FALSE ) ||
         ! RayJson::GetAngle( oNode, "horizontalAngle", m_nHorizontalAngle, FALSE ) ||
         ! RayJson::GetNumber( oNode, "aspectRatio", m_nAspectRatio, FALSE ) )
        return FALSE;

    if ( ! ( m_nVerticalAngle > 0.0 ) || ! ( m_nVerticalAngle < PI ) )
        return RayJson::Fail( "verticalAngle must be between 0 and 180 degrees" );
    if ( ! ReadKeys( oNode ) )
        return FALSE;
    if ( nClamp < 0.0 || nClamp != nClamp )
        return RayJson::Fail( "clamp can't be negative (0 doesn't clamp)" );
    m_nClamp = nClamp;

    const IASLib::CJsonNode *pBloom = oNode.get( "bloom" );
    CBloom                   oBloom;

    if ( pBloom )
    {
        RayJson::CWhere oWhere( "bloom" );

        if ( ! oBloom.FromJson( *pBloom ) )
            return FALSE;
    }
    m_oBloom = oBloom;
    if ( ! m_oFilters.FromJson( oNode ) )
        return FALSE;

    const IASLib::CJsonNode *pDenoise = oNode.get( "denoise" );
    CDenoise                 oDenoise;

    if ( pDenoise )
    {
        RayJson::CWhere oWhere( "denoise" );

        if ( ! oDenoise.FromJson( *pDenoise ) )
            return FALSE;
    }
    m_oDenoise = oDenoise;
    if ( strDispersion != "rgb" && strDispersion != "spectral" )
    {
        RayJson::CWhere oWhere( "dispersion" );

        return RayJson::Fail( "unknown dispersion \"" + strDispersion + "\" (rgb or spectral)" );
    }
    m_bSpectral = ( strDispersion == "spectral" ) ? TRUE : FALSE;
    if ( strProjection != "perspective" && strProjection != "equirectangular" )
    {
        RayJson::CWhere oWhere( "projection" );

        return RayJson::Fail( "unknown projection \"" + strProjection + "\" (perspective or equirectangular)" );
    }
    m_bPanorama = ( strProjection == "equirectangular" ) ? TRUE : FALSE;

    if ( ! GetModel( oNode, "sampler", pSampler, "sampler" ) )
        return FALSE;
    if ( pSampler )
        SetSampler( pSampler );

        // A body fills in what the scene doesn't give: the lens's
        // prescription and format, a film, and the Reseau plate.
    std::string     strBody;
    const SBody    *pBody = NULL;

    if ( ! RayJson::GetString( oNode, "body", strBody, FALSE ) )
        return FALSE;
    if ( oNode.get( "body" ) != NULL )
    {
        int         nCount;
        const SBody *aoBodies = GetBodies( nCount );

        for ( int nIndex = 0; nIndex < nCount; nIndex++ )
        {
            if ( strBody == aoBodies[ nIndex ].strName )
                pBody = &aoBodies[ nIndex ];
        }
        if ( pBody == NULL )
        {
            RayJson::CWhere oWhere( "body" );

            return RayJson::Fail( "unknown camera body \"" + strBody + "\"" );
        }
    }

    if ( ! GetModel( oNode, "colorModel", pColorModel, "color model" ) )
        return FALSE;
    if ( pColorModel )
        SetColorModel( pColorModel );
    else if ( pBody )
    {
            // The body's own medium: a film stock or plate, or a camera tube.
        CTubeColorModel oTube;

        if ( pBody->strMedium && oTube.SetTube( pBody->strMedium ) )
        {
            CTubeColorModel *pTube = new CTubeColorModel( oTube );

            pTube->SetExposure( pBody->nShutter, pBody->nFStop );
            if ( pBody->nLines > 0 )
                pTube->SetLines( pBody->nLines );
            SetColorModel( pTube );
        }
        else
        {
            CFilmColorModel *pFilm = new CFilmColorModel;

            if ( pBody->strMedium )
                pFilm->SetStock( pBody->strMedium );
            pFilm->SetWidth( pBody->nFormat );
            pFilm->SetExposure( ( pBody->nShutter > 0.0 ) ? pBody->nShutter : 1.0 / 250.0, pBody->nFStop );
            SetColorModel( pFilm );
        }
    }

    const IASLib::CJsonNode *pLens = oNode.get( "lens" );

    if ( pLens || pBody )
    {
        RayJson::CWhere         oWhere( "lens" );
        std::unique_ptr<CLens>  pNewLens( new CLens );

        if ( pBody )
        {
            pNewLens->SetPrescription( pBody->strLens );
            pNewLens->SetSensorWidth( pBody->nFormat );
        }
        if ( pLens && ! pNewLens->FromJson( *pLens, pBody != NULL ) )
            return FALSE;
        m_pLens.reset( pNewLens.release() );
    }
    else
        m_pLens.reset();

    const IASLib::CJsonNode *pReseau = oNode.get( "reseau" );

    m_oReseau = SReseau();
    if ( pBody && pBody->bReseau )
        m_oReseau.bOn = TRUE;
    m_bMirror = ( pBody && pBody->bMirror ) ? TRUE : FALSE;
    m_nClearance = pBody ? pBody->nClearance : 0.0;
    if ( ! RayJson::GetBool( oNode, "mirror", m_bMirror, FALSE ) ||
         ! RayJson::GetNumber( oNode, "clearance", m_nClearance, FALSE ) )
        return FALSE;
    if ( ! ( m_nClearance >= 0.0 ) || ! isfinite( (double)m_nClearance ) )
    {
        RayJson::CWhere oWhere( "clearance" );

        return RayJson::Fail( "clearance (mm the body leaves behind the lens) can't be negative" );
    }
    if ( pReseau )
    {
        static const char *const astrReseau[] = { "count", "spacing", "size", "lineWidth", NULL };
        RayJson::CWhere oWhere( "reseau" );

        m_oReseau.bOn = TRUE;
        if ( ! RayJson::OnlyFields( *pReseau, astrReseau ) ||
             ! RayJson::GetInt( *pReseau, "count", m_oReseau.nCount, 1, 99, FALSE ) ||
             ! RayJson::GetNumber( *pReseau, "spacing", m_oReseau.nSpacing, FALSE ) ||
             ! RayJson::GetNumber( *pReseau, "size", m_oReseau.nSize, FALSE ) ||
             ! RayJson::GetNumber( *pReseau, "lineWidth", m_oReseau.nLineWidth, FALSE ) )
            return FALSE;
        if ( ! ( m_oReseau.nSpacing > 0.0 ) || ! ( m_oReseau.nSize > 0.0 ) || ! ( m_oReseau.nLineWidth > 0.0 ) )
            return RayJson::Fail( "spacing, size and lineWidth (in mm on the film) must be positive" );
        if ( m_oReseau.nLineWidth >= m_oReseau.nSize )
            return RayJson::Fail( "a cross's lineWidth must be less than its size" );
    }
    {
        if ( m_pColorModel && m_pColorModel->UsesLensStop() && ! m_pLens )
        {
            RayJson::CWhere oWhere( "colorModel" );

            return RayJson::Fail( "film exposed at the lens's stop (\"fStop\": \"lens\") needs a lens" );
        }
    }
    if ( m_oReseau.bOn && ! m_pLens )
    {
        RayJson::CWhere oWhere( "reseau" );

        return RayJson::Fail( "a Reseau plate needs a lens (its crosses are placed in mm on the film)" );
    }

    if ( m_bPanorama && ( m_pLens || m_oReseau.bOn ) )
    {
        RayJson::CWhere oWhere( "projection" );

        return RayJson::Fail( "an equirectangular panorama is a pinhole all the way round: it can't have a lens, a body or a Reseau plate" );
    }
    CalcRotate();
    if ( ! m_strLensError.empty() )
    {
        RayJson::CWhere oWhere( "lens" );
        return RayJson::Fail( m_strLensError );
    }
    return TRUE;
}

CColor CCamera::ClampSample( const CColor &oColor ) const
{
    if ( ! ( m_nClamp > 0.0 ) )
        return oColor;

    CColor  oCopy( oColor );
    FLT     anChannel[ 3 ] = { oCopy.GetR(), oCopy.GetG(), oCopy.GetB() };

    for ( int nIndex = 0; nIndex < 3; nIndex++ )
    {
        if ( anChannel[ nIndex ] > m_nClamp )
            anChannel[ nIndex ] = m_nClamp;
    }
    return CColor( anChannel[ 0 ], anChannel[ 1 ], anChannel[ 2 ] );
}

BOOL CCamera::ReadKeys( const IASLib::CJsonNode &oNode )
{
    static const char *const astrKeyFields[] = { "frame", "position", "lookAt", "up", "verticalAngle", "ease", NULL };
    std::vector<SKey>        aoKeys;
    std::string              strInterpolation = "smooth";
    RayKeys::EInterpolation  nInterpolation = RayKeys::SMOOTH;
    const IASLib::CJsonNode *pKeys = oNode.get( "keys" );

    if ( ! RayJson::GetString( oNode, "interpolation", strInterpolation, FALSE ) )
        return FALSE;
    {
        RayJson::CWhere oWhere( "interpolation" );

        if ( ! RayKeys::ParseInterpolation( strInterpolation, nInterpolation ) )
            return FALSE;
    }
    if ( pKeys )
    {
        RayJson::CWhere oWhere( "keys" );

        if ( ! pKeys->isArray() || pKeys->size() < 1 )
            return RayJson::Fail( "must be an array of keyframes" );
        if ( oNode.get( "move" ) )
            return RayJson::Fail( "a camera with keys moves by them: leave out \"move\"" );
        for ( int nIndex = 0; nIndex < pKeys->size(); nIndex++ )
        {
            RayJson::CWhere          oElement( "", nIndex );
            const IASLib::CJsonNode &oKeyNode = *pKeys->get( nIndex );
            SKey                     oKey;

            if ( ! oKeyNode.isObject() )
                return RayJson::Fail( "a keyframe is an object" );
            if ( ! RayJson::OnlyFields( oKeyNode, astrKeyFields ) ||
                 ! RayJson::GetNumber( oKeyNode, "frame", oKey.nFrame, TRUE ) ||
                 ! RayJson::GetVector( oKeyNode, "position", oKey.oPosition, FALSE ) ||
                 ! RayJson::GetVector( oKeyNode, "lookAt", oKey.oLookAt, FALSE ) ||
                 ! RayJson::GetVector( oKeyNode, "up", oKey.oUp, FALSE ) ||
                 ! RayJson::GetAngle( oKeyNode, "verticalAngle", oKey.nAngle, FALSE ) ||
                 ! RayJson::GetBool( oKeyNode, "ease", oKey.bEase, FALSE ) )
                return FALSE;
            oKey.bPosition = oKeyNode.get( "position" ) ? TRUE : FALSE;
            oKey.bLookAt = oKeyNode.get( "lookAt" ) ? TRUE : FALSE;
            oKey.bUp = oKeyNode.get( "up" ) ? TRUE : FALSE;
            oKey.bAngle = oKeyNode.get( "verticalAngle" ) ? TRUE : FALSE;
            if ( oKey.bAngle && ( ! ( oKey.nAngle > 0.0 ) || ! ( oKey.nAngle < PI ) ) )
                return RayJson::Fail( "verticalAngle must be between 0 and 180 degrees" );
            if ( ! isfinite( (double)oKey.nFrame ) || ( ! aoKeys.empty() && ! ( oKey.nFrame > aoKeys.back().nFrame ) ) )
                return RayJson::Fail( "keyframes go in order of their frames, each after the last" );
            aoKeys.push_back( oKey );
        }
    }
    m_aoKeys = aoKeys;
    m_nInterpolation = nInterpolation;
    m_oBasePosition = m_oPosition;
    m_oBaseLookAt = m_oPointAt;
    m_oBaseUp = m_oUp;
    m_nBaseAngle = m_nVerticalAngle;
    if ( ! m_aoKeys.empty() )
        m_oMove = CVector( 0.0, 0.0, 0.0 );
    return TRUE;
}

void CCamera::SetFrame( FLT nFrame, FLT nShutter )
{
    if ( m_aoKeys.empty() )
        return;

    RayKeys::CTrack aoTracks[ 4 ] = { RayKeys::CTrack( 3 ), RayKeys::CTrack( 3 ), RayKeys::CTrack( 3 ), RayKeys::CTrack( 1 ) };

    for ( const SKey &oKey : m_aoKeys )
    {
        CVector oPosition( oKey.oPosition ), oLookAt( oKey.oLookAt ), oUp( oKey.oUp );
        FLT     anPosition[ 3 ] = { oPosition.GetX(), oPosition.GetY(), oPosition.GetZ() };
        FLT     anLookAt[ 3 ] = { oLookAt.GetX(), oLookAt.GetY(), oLookAt.GetZ() };
        FLT     anUp[ 3 ] = { oUp.GetX(), oUp.GetY(), oUp.GetZ() };

        if ( oKey.bPosition )
            aoTracks[ 0 ].Add( oKey.nFrame, anPosition, oKey.bEase );
        if ( oKey.bLookAt )
            aoTracks[ 1 ].Add( oKey.nFrame, anLookAt, oKey.bEase );
        if ( oKey.bUp )
            aoTracks[ 2 ].Add( oKey.nFrame, anUp, oKey.bEase );
        if ( oKey.bAngle )
            aoTracks[ 3 ].Add( oKey.nFrame, &oKey.nAngle, oKey.bEase );
    }

    FLT anValue[ 3 ];

    m_oPosition = m_oBasePosition;
    m_oPointAt = m_oBaseLookAt;
    m_oUp = m_oBaseUp;
    m_nVerticalAngle = m_nBaseAngle;
    m_oMove = CVector( 0.0, 0.0, 0.0 );
    if ( ! aoTracks[ 0 ].IsEmpty() )
    {
        aoTracks[ 0 ].At( nFrame, m_nInterpolation, anValue );
        m_oPosition = CVector( anValue[ 0 ], anValue[ 1 ], anValue[ 2 ] );
        if ( nShutter > 0.0 )
        {
            FLT     anLater[ 3 ];
            CVector oNow( m_oPosition );

            aoTracks[ 0 ].At( nFrame + nShutter, m_nInterpolation, anLater );
            m_oMove = CVector( anLater[ 0 ] - oNow.GetX(), anLater[ 1 ] - oNow.GetY(), anLater[ 2 ] - oNow.GetZ() );
        }
    }
    if ( ! aoTracks[ 1 ].IsEmpty() )
    {
        aoTracks[ 1 ].At( nFrame, m_nInterpolation, anValue );
        m_oPointAt = CVector( anValue[ 0 ], anValue[ 1 ], anValue[ 2 ] );
    }
    if ( ! aoTracks[ 2 ].IsEmpty() )
    {
        aoTracks[ 2 ].At( nFrame, m_nInterpolation, anValue );
        m_oUp = CVector( anValue[ 0 ], anValue[ 1 ], anValue[ 2 ] );
    }
    if ( ! aoTracks[ 3 ].IsEmpty() )
    {
        aoTracks[ 3 ].At( nFrame, m_nInterpolation, anValue );
        if ( anValue[ 0 ] > 0.0 && anValue[ 0 ] < PI )
            m_nVerticalAngle = anValue[ 0 ];
    }
    CalcRotate();
}
