/*************************************************************************
*   CRay                                                                 *
*                                                                        *
*       This class defines a single ray to be cast into the scene. A ray *
* consists of a direction (the i, j, k values) and a starting point (the *
* x, y, z values). It also has the time of closest intersection stored   *
* in it to make the depth queueing of rays much simpler since we are     *
* only ever worried about the closest intersection with the ray.         *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Objects.h"
#include "Transform.h"
#include "Rays.h"
#include "Camera.h"
#include "Scene.h"
#include "Sampling.h"
#include "Motion.h"

#include "MemoryManager/MemoryFixedHeap.h"

#include <string.h>



CRay::CRay( void ) :
    m_pHits( NULL )
{
    m_nI = 0.0;
    m_nJ = 0.0;
    m_nK = 0.0;
    m_nX = 0.0;
    m_nY = 0.0;
    m_nZ = 0.0;
    m_nT = 1e100;       // effective infinity
    m_nInfluence = 0.0;
    m_nWeight = 1.0;
    m_nPixelX = 0;
    m_nPixelY = 0;
    m_nDepth = 0;
    m_nImageX = 0.0;
    m_nImageY = 0.0;
    m_pInside = NULL;
    m_nSampleU = 0.5;
    m_nSampleV = 0.5;
    m_nSampleKey = 0;
    m_nSampleIndex = 0;
    m_nSampleCount = 0;
    m_nChannel = 0;
    m_nBounce = 0;
    m_bGather = FALSE;
    m_bGlowOnly = FALSE;
    m_bPathDiffuse = FALSE;
    m_nConeWidth = 0.0;
    m_nConeSpread = 0.0;
    m_bAnyHit = FALSE;
}

namespace
{
    thread_local CRay *t_pShading = NULL;

    // Each thread's heap for hit records: only its own rays use it, so it
    // takes no lock. Rays are made and gone on the thread that traces them,
    // before the thread (and this heap) ends.
    thread_local IASLib::CMemoryFixedHeap t_oHitBlocks( sizeof( SRayHit ), 256, NULL, IASLib::CMemoryFixedHeap::ONE_THREAD );
}

void CRay::RecordHit( const SRayHit &oHit )
{
    SRayHit *pHit = (SRayHit *)t_oHitBlocks.AllocateBlock();

    *pHit = oHit;
    pHit->pNext = m_pHits;
    m_pHits = pHit;
}

void CRay::ClearHits( void )
{
    while ( m_pHits != NULL )
    {
        SRayHit *pBefore = m_pHits->pNext;

        t_oHitBlocks.ReleaseBlock( m_pHits );
        m_pHits = pBefore;
    }
}

void CRay::TakeHits( CRay &oFrom )
{
    if ( oFrom.m_pHits == NULL || &oFrom == this )
        return;

    SRayHit *pOldest = oFrom.m_pHits;

    while ( pOldest->pNext != NULL )
        pOldest = pOldest->pNext;
    pOldest->pNext = m_pHits;
    m_pHits = oFrom.m_pHits;
    oFrom.m_pHits = NULL;
}

CRay *CRay::Shading( void )
{
    return t_pShading;
}

void CRay::SetShading( CRay *pRay )
{
    t_pShading = pRay;
}

void CRay::CopyHits( const CRay &oSource )
{
    if ( this == &oSource )
        return;
    ClearHits();

        // Copied in the source's order, newest first: each copy goes after
        // the last one made.
    SRayHit **ppNext = &m_pHits;

    for ( const SRayHit *pHit = oSource.m_pHits; pHit != NULL; pHit = pHit->pNext )
    {
        SRayHit *pCopy = (SRayHit *)t_oHitBlocks.AllocateBlock();

        *pCopy = *pHit;
        pCopy->pNext = NULL;
        *ppNext = pCopy;
        ppNext = &pCopy->pNext;
    }
}

SRayHit *CRay::HitOf( const CObjects *pObject )
{
    for ( SRayHit *pHit = m_pHits; pHit != NULL; pHit = pHit->pNext )
    {
        if ( pHit->pObject == pObject )
            return pHit;
    }
    return NULL;
}

const SRayHit *CRay::HitOf( const CObjects *pObject ) const
{
    for ( const SRayHit *pHit = m_pHits; pHit != NULL; pHit = pHit->pNext )
    {
        if ( pHit->pObject == pObject )
            return pHit;
    }
    return NULL;
}

void CRay::CopyRay( const CRay &oRay )
{
    m_nI = oRay.m_nI;
    m_nJ = oRay.m_nJ;
    m_nK = oRay.m_nK;
    m_nX = oRay.m_nX;
    m_nY = oRay.m_nY;
    m_nZ = oRay.m_nZ;
    m_nT = oRay.m_nT;
    m_nInfluence = oRay.m_nInfluence;
    m_nWeight = oRay.m_nWeight;
    m_nPixelX = oRay.m_nPixelX;
    m_nPixelY = oRay.m_nPixelY;
    m_nDepth = oRay.m_nDepth;
    m_nImageX = oRay.m_nImageX;
    m_nImageY = oRay.m_nImageY;
    m_pInside = oRay.m_pInside;
    m_nSampleU = oRay.m_nSampleU;
    m_nSampleV = oRay.m_nSampleV;
    m_nSampleKey = oRay.m_nSampleKey;
    m_nSampleIndex = oRay.m_nSampleIndex;
    m_nSampleCount = oRay.m_nSampleCount;
    m_nChannel = oRay.m_nChannel;
    m_nBounce = oRay.m_nBounce;
    m_bGather = oRay.m_bGather;
    m_bGlowOnly = oRay.m_bGlowOnly;
    m_bPathDiffuse = oRay.m_bPathDiffuse;
    m_nConeWidth = oRay.m_nConeWidth;
    m_nConeSpread = oRay.m_nConeSpread;
    m_bAnyHit = oRay.m_bAnyHit;
}

    // A copy's records are copies, in nodes of this thread's own heap.
CRay::CRay( const CRay &oRay ) :
    m_pHits( NULL )
{
    CopyRay( oRay );
    CopyHits( oRay );
}

CRay::~CRay( void )
{
    ClearHits();
}

CRay &CRay::operator =( const CRay &oRay )
{
    if ( this != &oRay )
    {
        CopyRay( oRay );
        CopyHits( oRay );
    }
    return *this;
}

void CRay::CreateRay( CVector &oVector, CVector &oOrigin, FLT nInfluence, int nX, int nY )
{
    CVector     oNormal( oVector );

    ClearHits();
    m_bAnyHit = FALSE;
    oNormal.Normalize();

    m_nX = oOrigin.GetX();
    m_nY = oOrigin.GetY();
    m_nZ = oOrigin.GetZ();
    m_nI = oNormal.GetX();
    m_nJ = oNormal.GetY();
    m_nK = oNormal.GetZ();
    m_nT = oVector.Magnitude();
    m_nInfluence = nInfluence;
    m_nWeight = 1.0;
    m_nPixelX = nX;
    m_nPixelY = nY;
    m_nDepth = 0;
    m_pInside = NULL;
    m_nSampleU = 0.5;
    m_nSampleV = 0.5;
    m_nSampleKey = 0;
    m_nSampleIndex = 0;
    m_nSampleCount = 0;
    m_nChannel = 0;
    m_nBounce = 0;
    m_bGather = FALSE;
    m_bGlowOnly = FALSE;
    m_bPathDiffuse = FALSE;
    m_nConeWidth = 0.0;
    m_nConeSpread = 0.0;
}

    // The primary ray from the camera through the center of pixel (nX, nY),
    // where (0, 0) is the top left corner of the image.
void CRay::CreateRay( CScene &oScene, int nX, int nY, FLT nInfluence )
{
    CreateRayAt( oScene, nX + 0.5, nY + 0.5, nX, nY, nInfluence );
}

    // The primary ray from the camera through the point (nImageX, nImageY) on
    // the image, measured in pixels from its top left corner: (0, 0) is that
    // corner and (width, height) the bottom right one. The ray is labeled
    // with (nTagX, nTagY), which comes back with its color. nChannel picks
    // the wavelength a chromatic lens traces it at (CLens::EChannel).
void CRay::CreateRayAt( CScene &oScene, FLT nImageX, FLT nImageY, int nTagX, int nTagY, FLT nInfluence, int nChannel )
{
    ClearHits();
    m_bAnyHit = FALSE;
    CCamera        &oCamera = oScene.GetCamera();
    CSettings      &oSettings = oScene.GetSettings();
    FLT             nWidth = (FLT)oSettings.GetImageWidth();
    FLT             nHeight = (FLT)oSettings.GetImageHeight();
    CVector         oStartPos;
    CVector         oDirection;

    if ( ( nWidth <= 0.0 ) || ( nHeight <= 0.0 ) )
        nWidth = nHeight = 1.0;

        // A ray the camera's lens blocks gets no influence, so it traces as
        // black.
    m_nWeight = 1.0;
    if ( ! oCamera.PrimaryRay( ( ( nImageX * 2.0 ) / nWidth ) - 1.0, 1.0 - ( ( nImageY * 2.0 ) / nHeight ),
                               nWidth / nHeight, nImageX, nImageY, oStartPos, oDirection, nChannel, &m_nWeight ) )
        nInfluence = 0.0;
    m_nImageX = nImageX;
    m_nImageY = nImageY;

        // A camera that moves over the shutter starts the ray from where it
        // is at the time this thread traces at.
    if ( oCamera.Moves() && RayMotion::Time() != 0.0 )
    {
        CVector oMove( oCamera.GetMove() );
        FLT     nTime = RayMotion::Time();

        oStartPos.Set( oStartPos.GetX() + ( oMove.GetX() * nTime ), oStartPos.GetY() + ( oMove.GetY() * nTime ),
                       oStartPos.GetZ() + ( oMove.GetZ() * nTime ) );
    }

    m_nX = oStartPos.GetX();
    m_nY = oStartPos.GetY();
    m_nZ = oStartPos.GetZ();
    m_nI = oDirection.GetX();
    m_nJ = oDirection.GetY();
    m_nK = oDirection.GetZ();

    m_nT = 1e100;

    m_nInfluence = nInfluence;
    m_nPixelX = nTagX;
    m_nPixelY = nTagY;
    m_nDepth = 0;
    m_pInside = NULL;

        // The sample point is where the ray falls in its pixel; the key is
        // the pixel's, so every ray of a pixel is shifted alike.
    FLT nPixelX = (FLT)floor( (double)nImageX );
    FLT nPixelY = (FLT)floor( (double)nImageY );

    m_nSampleU = nImageX - nPixelX;
    m_nSampleV = nImageY - nPixelY;
    m_nSampleKey = RaySampling::Seeded( RaySampling::Mix( RaySampling::Mix( (uint64_t)(int64_t)nPixelX ) ^ (uint64_t)(int64_t)nPixelY ) );
    m_nSampleIndex = 0;
    m_nSampleCount = 0;
    m_nChannel = nChannel;
    m_nBounce = 0;
    m_bGather = FALSE;
    m_bGlowOnly = FALSE;
    m_bPathDiffuse = FALSE;

        // The footprint starts at the camera and spreads by the angle one
        // pixel takes up at the middle of the image (a pinhole's view of
        // it, whatever the lens: a footprint only needs to be about right).
    CVector oMiddle( oCamera.RayDirection( 0.0, 0.0, nWidth / nHeight ) );
    CVector oNext( oCamera.RayDirection( 2.0 / nWidth, 0.0, nWidth / nHeight ) );
    CVector oApart( oNext - oMiddle );

    m_nConeWidth = 0.0;
    m_nConeSpread = oApart.Magnitude();
}

void CRay::Set( FLT nX, FLT nY, FLT nZ, FLT nI, FLT nJ, FLT nK, FLT nT, FLT nInfluence, int nPixelX, int nPixelY )
{
    ClearHits();
    m_bAnyHit = FALSE;
    m_nX = nX;
    m_nY = nY;
    m_nZ = nZ;
    m_nI = nI;
    m_nJ = nJ;
    m_nK = nK;
    m_nT = nT;
    m_nInfluence = nInfluence;
    m_nWeight = 1.0;
    m_nPixelX = nPixelX;
    m_nPixelY = nPixelY;
    m_nDepth = 0;
    m_pInside = NULL;
    m_nSampleU = 0.5;
    m_nSampleV = 0.5;
    m_nSampleKey = 0;
    m_nSampleIndex = 0;
    m_nSampleCount = 0;
    m_nChannel = 0;
    m_nBounce = 0;
    m_bGather = FALSE;
    m_bGlowOnly = FALSE;
    m_bPathDiffuse = FALSE;
    m_nConeWidth = 0.0;
    m_nConeSpread = 0.0;
}

void CRay::SetT( FLT nNewT )
{
    m_nT = nNewT;
}

void CRay::InheritSample( const CRay &oParent, uint64_t nBranch )
{
        // The new ray's point is a hash of its parent's, not the same point:
        // the same one (only shifted) would tie each bounce's choice to the
        // one before in a way fixed for the pixel, and a pixel's rough glass
        // would blur by its own kernel, which more rays never smooth out.
        // Hashed, it is independent of the parent's (and still the same on
        // every run, from the parent's exact bits).
    uint64_t    nBitsU;
    uint64_t    nBitsV;
    double      dU = (double)oParent.m_nSampleU;
    double      dV = (double)oParent.m_nSampleV;

    memcpy( &nBitsU, &dU, sizeof( nBitsU ) );
    memcpy( &nBitsV, &dV, sizeof( nBitsV ) );
    m_nSampleKey = RaySampling::Mix( oParent.m_nSampleKey ^ RaySampling::Mix( nBranch + ( (uint64_t)oParent.m_nDepth << 40 ) ) );

    uint64_t    nHash = RaySampling::Mix( RaySampling::Mix( m_nSampleKey ^ nBitsU ) ^ nBitsV );

    m_nSampleU = RaySampling::Unit( nHash );
    m_nSampleV = RaySampling::Unit( RaySampling::Mix( nHash ) );
        // A ray made from another keeps its wavelength, and which of its
        // pixel's samples it came from.
    m_nChannel = oParent.m_nChannel;
    m_nBounce = oParent.m_nBounce;
    m_bGather = FALSE;
    m_bGlowOnly = FALSE;
    m_bPathDiffuse = FALSE;
        // Its footprint starts as wide as its parent's had grown here.
    CVector oHere( m_nX, m_nY, m_nZ );

    m_nConeWidth = oParent.FootprintAt( oHere );
    m_nConeSpread = oParent.m_nConeSpread;
    m_nSampleIndex = oParent.m_nSampleIndex;
    m_nSampleCount = oParent.m_nSampleCount;
}

FLT CRay::FootprintAt( const CVector &oPoint ) const
{
    if ( m_nConeSpread == 0.0 && m_nConeWidth == 0.0 )
        return 0.0;

    CVector oFrom( m_nX, m_nY, m_nZ );
    CVector oTo( oPoint );
    CVector oPath( oTo - oFrom );

    return m_nConeWidth + ( m_nConeSpread * oPath.Magnitude() );
}

void CRay::SamplePoint( uint64_t nPurpose, FLT &nU, FLT &nV ) const
{
    uint64_t    nHash = RaySampling::Mix( m_nSampleKey ^ RaySampling::Mix( nPurpose + ( (uint64_t)m_nDepth << 40 ) ) );
    uint64_t    nTurn = RaySampling::Mix( RaySampling::Mix( nHash ) );
    FLT         nShiftedU = RaySampling::Wrap( m_nSampleU + RaySampling::Unit( nHash ) );
    FLT         nShiftedV = RaySampling::Wrap( m_nSampleV + RaySampling::Unit( RaySampling::Mix( nHash ) ) );

        // Turning and mirroring the square too, differently for each
        // purpose, keeps one use's points from lining up with another's.
    if ( nTurn & 1 )
        nShiftedU = ( nShiftedU > 0.0 ) ? 1.0 - nShiftedU : 0.0;
    if ( nTurn & 2 )
        nShiftedV = ( nShiftedV > 0.0 ) ? 1.0 - nShiftedV : 0.0;
    if ( nTurn & 4 )
    {
        nU = nShiftedV;
        nV = nShiftedU;
    }
    else
    {
        nU = nShiftedU;
        nV = nShiftedV;
    }
}

void CRay::SetSampleIndex( int nIndex, int nCount )
{
    if ( nCount > 0 && nIndex >= 0 && nIndex < nCount )
    {
        m_nSampleIndex = (uint32_t)nIndex;
        m_nSampleCount = (uint32_t)nCount;
    }
    else
    {
        m_nSampleIndex = 0;
        m_nSampleCount = 0;
    }
}

FLT CRay::WavelengthOffset( void ) const
{
        // The pixel's own shuffle: its key (not the ray's depth, so a
        // primary ray and the rays it makes agree on a sample's stratum).
    uint64_t    nHash = RaySampling::Mix( m_nSampleKey ^ RaySampling::Mix( (uint64_t)RaySampling::PURPOSE_WAVELENGTH ) );

    if ( m_nSampleCount > 1 )
    {
        uint32_t    nStratum = RaySampling::Permute( m_nSampleIndex, m_nSampleCount, (uint32_t)( nHash >> 32 ) );
        FLT         nJitter = RaySampling::Unit( RaySampling::Mix( nHash ^ RaySampling::Mix( (uint64_t)m_nSampleIndex + 1 ) ) );

        return ( (FLT)nStratum + nJitter ) / (FLT)m_nSampleCount;
    }

    uint64_t    nBitsU;
    uint64_t    nBitsV;
    double      dU = (double)m_nSampleU;
    double      dV = (double)m_nSampleV;

    memcpy( &nBitsU, &dU, sizeof( nBitsU ) );
    memcpy( &nBitsV, &dV, sizeof( nBitsV ) );
    return RaySampling::Unit( RaySampling::Mix( RaySampling::Mix( nHash ^ nBitsU ) ^ nBitsV ) );
}

FLT CRay::ShutterTime( void ) const
{
    uint64_t    nHash = RaySampling::Mix( m_nSampleKey ^ RaySampling::Mix( (uint64_t)RaySampling::PURPOSE_SHUTTER ) );

    if ( m_nSampleCount > 1 )
    {
        uint32_t    nStratum = RaySampling::Permute( m_nSampleIndex, m_nSampleCount, (uint32_t)( nHash >> 32 ) );
        FLT         nJitter = RaySampling::Unit( RaySampling::Mix( nHash ^ RaySampling::Mix( (uint64_t)m_nSampleIndex + 7 ) ) );

        return ( (FLT)nStratum + nJitter ) / (FLT)m_nSampleCount;
    }

    uint64_t    nBitsU;
    uint64_t    nBitsV;
    double      dU = (double)m_nSampleU;
    double      dV = (double)m_nSampleV;

    memcpy( &nBitsU, &dU, sizeof( nBitsU ) );
    memcpy( &nBitsV, &dV, sizeof( nBitsV ) );
    return RaySampling::Unit( RaySampling::Mix( RaySampling::Mix( nHash ^ nBitsV ) ^ nBitsU ) );
}

void CRay::MoveOrigin( const CVector &oMove, FLT nTime )
{
    CVector oBy( oMove );

    m_nX = m_nX + ( oBy.GetX() * nTime );
    m_nY = m_nY + ( oBy.GetY() * nTime );
    m_nZ = m_nZ + ( oBy.GetZ() * nTime );
}
