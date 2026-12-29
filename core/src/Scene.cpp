/*************************************************************************
*   CScene                                                               *
*                                                                        *
*       This class is the heart of the raytracer engine. It contains all *
* of the objects within the 3-space that comprise the scene. It also     *
* performs all of the actual ray-tracing. The trace routine is totally   *
* thread-safe and reentrant.                                             *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "RaySettings.h"
#include "Scene.h"
#include "SharedHaze.h"
#include "Simd.h"
#include "Polarizer.h"
#include "DirectionalLight.h"
#include <string.h>
#include "Sampling.h"

#include <algorithm>
#include <cmath>
#include "Globals.h"
#include "SceneJson.h"
#include "Parallel.h"
#include "Scratch.h"
#include "Include.h"
#include "Instance.h"
#include "Animated.h"
#include "Fur.h"
#include "Cloth.h"

#include "Exceptions/Exception.h"
#include "Files/File.h"
#include "Streams/FileStream.h"
#include "Streams/StringStream.h"
#include "Resources/Resource.h"
#include "Resources/ResourceFile.h"

#include <filesystem>
#include <map>
#include <set>

#include <stdio.h>
#include <memory>
#include <string>
#include <vector>
#include <atomic>

namespace
{
        // Each thread's ray counts (CScene::ArmRayCounts).
    thread_local CRayCounts *t_pRayCounts = NULL;

        // What last blocked a shadow ray on this thread, in the scene whose
        // tree has the id: a scene is shared by the tasks tracing it, so
        // each keeps its own. The id, not the scene's address, names the
        // scene, since a later scene may be given the same address.
    struct SLastOccluder
    {
        unsigned long long  nTreeId = 0;
        CObjects           *pObject = NULL;
    };
    thread_local SLastOccluder t_oLastOccluder;

    unsigned long long NextTreeId( void )
    {
        static std::atomic<unsigned long long>  s_nNext( 1 );

        return s_nNext++;
    }
}

void CScene::CountRay( int nKind )
{
    if ( t_pRayCounts )
        t_pRayCounts->Count( nKind );
}

CRayCounts *CScene::ArmRayCounts( CRayCounts *pCounts )
{
    CRayCounts *pBefore = t_pRayCounts;

    t_pRayCounts = pCounts;
    return pBefore;
}



    // The binary scene files of 1996-1999 began with this.
#define MAGIC_NUMBER    "\x12\x27\x71\xF3"

    // JSON scene files say what they are, and their version follows on from
    // the two binary versions.
    // Saved scenes are IASLib resource archives: the scene's JSON, and the
    // files it uses, each under the name the scene gives it.
#define ARCHIVE_MAGIC       "IASRES\r\n"
#define FOLDER_SCENE        1
#define FOLDER_FILES        2
#define RESOURCE_SCENE      1
#define TYPE_SCENE          1
#define TYPE_FILE           2
#define SCENE_RESOURCE_NAME "scene.json"

#define JSON_FORMAT     "Ray scene"
#define JSON_VERSION    3

CScene::CScene( void ) :
    m_nOnlyObject( -1 ),
    m_bTreeBuilt( FALSE ),
    m_nTreeId( NextTreeId() )
{
    m_oObjects.RemoveAll();
    m_oLights.RemoveAll();
    m_oBackgroundColor.Set( 1, 1, 1 );
}

CScene::~CScene( void )
{
    m_oObjects.RemoveAll();
    m_oPrototypes.RemoveAll();
    m_oLights.RemoveAll();
}


void CScene::AddLight( CLight *pLight )
{
    m_oLights.Add( pLight );
}

void CScene::AddObject( CObjects *pObject )
{
    m_oObjects.Add( pObject );
    ForgetTree();
    if ( dynamic_cast<CMesh *>( pObject ) )
        ResolveInstances();
}

void CScene::AddPrototype( CObjects *pObject )
{
    m_oPrototypes.Add( pObject );
    ResolveInstances();
}

BOOL CScene::ResolveInstances( const std::vector<CObjects *> &apObjects, const std::vector<CObjects *> &apPrototypes, BOOL bStrict )
{
    std::map<std::string, CMesh *> oMeshes;

        // By name, the first of each: prototypes, then objects.
    for ( int nList = 0; nList < 2; nList++ )
    {
        for ( CObjects *pObject : ( nList == 0 ) ? apPrototypes : apObjects )
        {
            CMesh *pMesh = dynamic_cast<CMesh *>( pObject );

            if ( pMesh && ! pObject->GetName().empty() && dynamic_cast<CInstance *>( pObject ) == NULL &&
                 oMeshes.find( pObject->GetName() ) == oMeshes.end() )
                oMeshes[ pObject->GetName() ] = pMesh;
        }
    }
    for ( size_t nIndex = 0; nIndex < apObjects.size(); nIndex++ )
    {
        CInstance *pInstance = dynamic_cast<CInstance *>( apObjects[ nIndex ] );

            // Instances inside a moving or animated object.
        if ( CMoving *pMoving = dynamic_cast<CMoving *>( apObjects[ nIndex ] ) )
        {
            RayJson::CWhere oWhere( "objects", (int)nIndex );

            if ( ! pMoving->ResolveInstances( oMeshes, bStrict ) && bStrict )
                return FALSE;
            continue;
        }
        if ( pInstance == NULL )
            continue;

        auto itFound = oMeshes.find( pInstance->GetOf() );

        if ( itFound == oMeshes.end() )
        {
            pInstance->Resolve( NULL );
            if ( bStrict )
            {
                RayJson::CWhere oWhere( "objects", (int)nIndex );

                return RayJson::Fail( "an instance's \"of\" names \"" + pInstance->GetOf() +
                                      "\", which is no mesh in the scene's objects or prototypes" );
            }
            continue;
        }
        pInstance->Resolve( itFound->second );
    }
    return TRUE;
}

void CScene::ResolveInstances( void )
{
    std::vector<CObjects *> apObjects;
    std::vector<CObjects *> apPrototypes;

    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
        apObjects.push_back( m_oObjects[ nIndex ] );
    for ( int nIndex = 0; nIndex < m_oPrototypes.GetSize(); nIndex++ )
        apPrototypes.push_back( m_oPrototypes[ nIndex ] );
    ResolveInstances( apObjects, apPrototypes, FALSE );
    ForgetTree();
}


BOOL CScene::Intersect( CRay &oRay, CObjects *pIgnore )
{
    if ( ! m_bTreeBuilt )
        BuildTree();

        // Any hit will do. What blocked the last shadow ray is the likeliest
        // to block this one (the next point along, toward the same light).
    SLastOccluder &oLast = t_oLastOccluder;

    if ( oLast.nTreeId != m_nTreeId )
    {
        oLast.nTreeId = m_nTreeId;
        oLast.pObject = NULL;
    }

    CObjects *&m_pLastOccluder = oLast.pObject;

    if ( m_pLastOccluder && m_pLastOccluder->Occludes( oRay, pIgnore ) )
        return TRUE;

    for ( size_t nIndex = 0; nIndex < m_anUnbounded.size(); nIndex++ )
    {
        CObjects *pObject = m_oObjects[ m_anUnbounded[ nIndex ] ];

        if ( pObject != m_pLastOccluder && pObject->Occludes( oRay, pIgnore ) )
        {
            m_pLastOccluder = pObject;
            return TRUE;
        }
    }

    if ( m_aoTree.empty() )
        return FALSE;

    FLT anOrigin[ 3 ] = { oRay.GetX(), oRay.GetY(), oRay.GetZ() };
    FLT anDirection[ 3 ] = { oRay.GetI(), oRay.GetJ(), oRay.GetK() };
    FLT nLimit = oRay.GetT();
    int anStack[ 128 ];
    int nStack = 0;

        // Each node's children are tested together when it is reached
        // (RaySimd), and only those the ray passes through go on the stack:
        // the objects come in the order testing each node as it comes off
        // the stack gives.
    if ( ! RayHitsBox( m_aoTree[ 0 ].anMin, m_aoTree[ 0 ].anMax, anOrigin, anDirection, nLimit ) )
        return FALSE;
    anStack[ nStack++ ] = 0;
    while ( nStack > 0 )
    {
        const STreeNode &oNode = m_aoTree[ (size_t)anStack[ --nStack ] ];

        if ( oNode.nCount == 0 )
        {
            const STreeNode &oLeft = m_aoTree[ (size_t)oNode.nLeft ];
            const STreeNode &oRight = m_aoTree[ (size_t)oNode.nRight ];
            FLT              anChild[ 2 ];
            int              nHits = RaySimd::HitsTwoBoxes( oLeft.anMin, oLeft.anMax, oRight.anMin, oRight.anMax,
                                                            anOrigin, anDirection, nLimit, anChild );

            if ( nHits & 2 )
                anStack[ nStack++ ] = oNode.nRight;
            if ( nHits & 1 )
                anStack[ nStack++ ] = oNode.nLeft;
            continue;
        }
        for ( int nIndex = oNode.nFirst; nIndex < oNode.nFirst + oNode.nCount; nIndex++ )
        {
            CObjects *pObject = m_oObjects[ m_anTreeObjects[ (size_t)nIndex ] ];

            if ( pObject != m_pLastOccluder && pObject->Occludes( oRay, pIgnore ) )
            {
                m_pLastOccluder = pObject;
                return TRUE;
            }
        }
    }
    return FALSE;
}

    // The next number above a distance: std::nextafter's answer without the
    // library call, which the closest hit made for every object tried.
static inline FLT NextUp( FLT nT )
{
#if defined( __NUMERIC_COPROCESSOR )
    return std::nextafter( nT, nT * 2.0 + 1.0 );
#else
    uint64_t nBits;

    if ( ! ( nT > 0.0 ) || ! ( nT < 1.0e300 ) )
        return std::nextafter( nT, nT * 2.0 + 1.0 );
    memcpy( &nBits, &nT, sizeof( nBits ) );
    nBits++;
    memcpy( &nT, &nBits, sizeof( nBits ) );
    return nT;
#endif
}

CObjects *CScene::ClosestHit( CRay &oRay, CVector &oIntersect, CObjects *pDeny )
{
    if ( ! m_bTreeBuilt )
        BuildTree();

        // The closest hit, and of objects hit at exactly the same distance
        // the first in the scene, which is what testing every object in
        // order finds. Each object is tested against a copy of the ray
        // limited to just past the closest hit so far, so a tie still shows.
        // Each object records what it found on its copy (CRay::RecordHit):
        // the copies take turns, the winner's kept while the other is tried
        // next, and the winner's records go on the ray.
    FLT     nBest = oRay.GetT();
    FLT     nJustPast = nBest;
    int     nWinner = -1;
    CRay    aoTry[ 2 ];
    int     nFree = 0;
    auto    Try = [ & ]( int nObject )
    {
        CRay   &oTry = aoTry[ nFree ];
        CVector oHit;

        oTry.SetFrom( oRay );
        if ( nWinner >= 0 )
            oTry.SetT( nJustPast );
        if ( m_oObjects[ nObject ]->Intersect( oTry, oHit, pDeny ) )
        {
            FLT nT = oTry.GetT();

            if ( nWinner < 0 || nT < nBest || ( nT == nBest && nObject < nWinner ) )
            {
                nBest = nT;
                nJustPast = NextUp( nBest );
                nWinner = nObject;
                oIntersect = oHit;
                nFree = 1 - nFree;
            }
        }
    };

    for ( size_t nIndex = 0; nIndex < m_anUnbounded.size(); nIndex++ )
        Try( m_anUnbounded[ nIndex ] );

    if ( ! m_aoTree.empty() )
    {
        FLT anOrigin[ 3 ] = { oRay.GetX(), oRay.GetY(), oRay.GetZ() };
        FLT anDirection[ 3 ] = { oRay.GetI(), oRay.GetJ(), oRay.GetK() };
        int anStack[ 128 ];
        FLT anEntry[ 128 ];     // where the ray enters each node on the stack
        int nStack = 0;

            // Each node's children are tested together when it is reached
            // (RaySimd) and go on the stack with where the ray enters them;
            // one whose entry is past the closest hit by the time it comes
            // off is skipped, which is just what testing its box then against
            // that hit would decide. The nodes come off in the same order.
        if ( RayHitsBox( m_aoTree[ 0 ].anMin, m_aoTree[ 0 ].anMax, anOrigin, anDirection, nBest ) )
        {
            anStack[ nStack ] = 0;
            anEntry[ nStack++ ] = 0.0;
        }
        while ( nStack > 0 )
        {
            nStack--;
            if ( anEntry[ nStack ] > nBest )
                continue;

            const STreeNode &oNode = m_aoTree[ (size_t)anStack[ nStack ] ];

            if ( oNode.nCount == 0 )
            {
                const STreeNode &oLeft = m_aoTree[ (size_t)oNode.nLeft ];
                const STreeNode &oRight = m_aoTree[ (size_t)oNode.nRight ];
                FLT              anChild[ 2 ];
                int              nHits = RaySimd::HitsTwoBoxes( oLeft.anMin, oLeft.anMax, oRight.anMin, oRight.anMax,
                                                                anOrigin, anDirection, nBest, anChild );

                if ( nHits & 2 )
                {
                    anStack[ nStack ] = oNode.nRight;
                    anEntry[ nStack++ ] = anChild[ 1 ];
                }
                if ( nHits & 1 )
                {
                    anStack[ nStack ] = oNode.nLeft;
                    anEntry[ nStack++ ] = anChild[ 0 ];
                }
                continue;
            }
            for ( int nIndex = oNode.nFirst; nIndex < oNode.nFirst + oNode.nCount; nIndex++ )
                Try( m_anTreeObjects[ (size_t)nIndex ] );
        }
    }

    if ( nWinner < 0 )
        return NULL;
    oRay.SetT( nBest );
    oRay.TakeHits( aoTry[ 1 - nFree ] );
    return m_oObjects[ nWinner ];
}

    // The object that last stood in front of a target on this thread.
struct SLastBlocker
{
    unsigned long long  nTreeId = 0;
    int                 nObject = -1;
};

static thread_local SLastBlocker t_oLastBlocker;

BOOL CScene::HitsFirst( CRay &oRay, CVector &oIntersect, int nTarget, CObjects *pDeny )
{
    if ( ! m_bTreeBuilt )
        BuildTree();

    CRay    oFound;
    CVector oHit;

    oFound.SetFrom( oRay );
    if ( ! m_oObjects[ nTarget ]->Intersect( oFound, oHit, pDeny ) )
        return FALSE;

        // Another object is found instead of the target if it is hit nearer,
        // or as near and it comes first in the scene, so each is tried on a
        // ray that ends just past the target.
    FLT     nBest = oFound.GetT();
    FLT     nJustPast = NextUp( nBest );
    CRay    oTry;
    BOOL    bTried = FALSE;
    auto    Blocks = [ & ]( int nObject ) -> BOOL
    {
        CVector oAt;

        if ( nObject == nTarget )
            return FALSE;
        if ( bTried )
            oTry.ClearHits();
        else
        {
            oTry.SetFrom( oRay );
            bTried = TRUE;
        }
        oTry.SetT( nJustPast );
        if ( ! m_oObjects[ nObject ]->Intersect( oTry, oAt, pDeny ) )
            return FALSE;
        return ( oTry.GetT() < nBest || ( oTry.GetT() == nBest && nObject < nTarget ) ) ? TRUE : FALSE;
    };

        // What blocked the last ray is the likeliest to block this one.
    SLastBlocker &oLast = t_oLastBlocker;

    if ( oLast.nTreeId != m_nTreeId )
    {
        oLast.nTreeId = m_nTreeId;
        oLast.nObject = -1;
    }

    int nLast = oLast.nObject;

    if ( nLast >= 0 && Blocks( nLast ) )
        return FALSE;

    for ( size_t nIndex = 0; nIndex < m_anUnbounded.size(); nIndex++ )
    {
        int nObject = m_anUnbounded[ nIndex ];

        if ( nObject != nLast && Blocks( nObject ) )
        {
            oLast.nObject = nObject;
            return FALSE;
        }
    }

    if ( ! m_aoTree.empty() )
    {
        FLT anOrigin[ 3 ] = { oRay.GetX(), oRay.GetY(), oRay.GetZ() };
        FLT anDirection[ 3 ] = { oRay.GetI(), oRay.GetJ(), oRay.GetK() };
        int anStack[ 128 ];
        int nStack = 0;

        if ( RayHitsBox( m_aoTree[ 0 ].anMin, m_aoTree[ 0 ].anMax, anOrigin, anDirection, nBest ) )
            anStack[ nStack++ ] = 0;
        while ( nStack > 0 )
        {
            const STreeNode &oNode = m_aoTree[ (size_t)anStack[ --nStack ] ];

            if ( oNode.nCount == 0 )
            {
                const STreeNode &oLeft = m_aoTree[ (size_t)oNode.nLeft ];
                const STreeNode &oRight = m_aoTree[ (size_t)oNode.nRight ];
                FLT              anChild[ 2 ];
                int              nHits = RaySimd::HitsTwoBoxes( oLeft.anMin, oLeft.anMax, oRight.anMin, oRight.anMax,
                                                                anOrigin, anDirection, nBest, anChild );

                if ( nHits & 2 )
                    anStack[ nStack++ ] = oNode.nRight;
                if ( nHits & 1 )
                    anStack[ nStack++ ] = oNode.nLeft;
                continue;
            }
            for ( int nIndex = oNode.nFirst; nIndex < oNode.nFirst + oNode.nCount; nIndex++ )
            {
                int nObject = m_anTreeObjects[ (size_t)nIndex ];

                if ( nObject != nLast && Blocks( nObject ) )
                {
                    oLast.nObject = nObject;
                    return FALSE;
                }
            }
        }
    }

    oRay.SetT( nBest );
    oRay.TakeHits( oFound );
    oIntersect = oHit;
    return TRUE;
}

void CScene::Nearby( const CVector &oPoint, FLT nDistance, std::vector<int> &anObjects )
{
    if ( ! m_bTreeBuilt )
        BuildTree();

    CVector oAt( oPoint );
    FLT     anAt[ 3 ] = { oAt.GetX(), oAt.GetY(), oAt.GetZ() };
    FLT     nLimit = nDistance * nDistance;
    auto    Within = [ & ]( const FLT anMin[ 3 ], const FLT anMax[ 3 ] )
    {
        FLT nSum = 0.0;

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            FLT nOut = ( anAt[ nAxis ] < anMin[ nAxis ] ) ? anMin[ nAxis ] - anAt[ nAxis ] :
                       ( anAt[ nAxis ] > anMax[ nAxis ] ) ? anAt[ nAxis ] - anMax[ nAxis ] : 0.0;

            nSum += nOut * nOut;
        }
        return nSum <= nLimit;
    };

    anObjects.clear();
    for ( size_t nIndex = 0; nIndex < m_anUnbounded.size(); nIndex++ )
        anObjects.push_back( m_anUnbounded[ nIndex ] );
    if ( ! m_aoTree.empty() )
    {
        int anStack[ 128 ];
        int nStack = 0;

        anStack[ nStack++ ] = 0;
        while ( nStack > 0 )
        {
            const STreeNode &oNode = m_aoTree[ (size_t)anStack[ --nStack ] ];

            if ( ! Within( oNode.anMin, oNode.anMax ) )
                continue;
            if ( oNode.nCount == 0 )
            {
                anStack[ nStack++ ] = oNode.nRight;
                anStack[ nStack++ ] = oNode.nLeft;
                continue;
            }
            for ( int nIndex = oNode.nFirst; nIndex < oNode.nFirst + oNode.nCount; nIndex++ )
            {
                int nObject = m_anTreeObjects[ (size_t)nIndex ];

                if ( Within( &m_anObjectBounds[ (size_t)nObject * 6 ], &m_anObjectBounds[ (size_t)nObject * 6 + 3 ] ) )
                    anObjects.push_back( nObject );
            }
        }
    }
        // In scene order, whatever order the tree gave them in.
    std::sort( anObjects.begin(), anObjects.end() );
}

CObjects *CScene::ClosestHitByEachObject( CRay &oRay, CVector &oIntersect, CObjects *pDeny )
{
    CObjects *pIntersection = NULL;

    for ( int nObject = 0; nObject < m_oObjects.GetSize(); nObject++ )
    {
        if ( m_oObjects[ nObject ]->Intersect( oRay, oIntersect, pDeny ) )
            pIntersection = m_oObjects[ nObject ];
    }
    return pIntersection;
}

BOOL CScene::IntersectEachObject( CRay &oRay, CObjects *pIgnore )
{
    CVector oIntersect;

    for ( int nObject = 0; nObject < m_oObjects.GetSize(); nObject++ )
    {
        if ( m_oObjects[ nObject ]->Intersect( oRay, oIntersect, pIgnore ) )
            return TRUE;
    }
    return FALSE;
}

void CScene::ForgetTree( void )
{
    m_aoTree.clear();
    m_anTreeObjects.clear();
    m_anUnbounded.clear();
    m_anObjectBounds.clear();
    m_anGlowing.clear();
    m_bTreeBuilt = FALSE;
    m_nTreeId = NextTreeId();
}

BOOL CScene::RayHitsBox( const FLT anMin[ 3 ], const FLT anMax[ 3 ], const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit )
{
    FLT nNear = 0.0;
    FLT nFar = nLimit;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        if ( anDirection[ nAxis ] == 0.0 )
        {
            if ( anOrigin[ nAxis ] < anMin[ nAxis ] || anOrigin[ nAxis ] > anMax[ nAxis ] )
                return FALSE;
            continue;
        }

        FLT nT1 = ( anMin[ nAxis ] - anOrigin[ nAxis ] ) / anDirection[ nAxis ];
        FLT nT2 = ( anMax[ nAxis ] - anOrigin[ nAxis ] ) / anDirection[ nAxis ];

        if ( nT1 > nT2 )
        {
            FLT nSwap = nT1;

            nT1 = nT2;
            nT2 = nSwap;
        }
        if ( nT1 > nNear )
            nNear = nT1;
        if ( nT2 < nFar )
            nFar = nT2;
        if ( nNear > nFar )
            return FALSE;
    }
    return TRUE;
}

void CScene::BuildTree( void )
{
    ForgetTree();
    m_anObjectBounds.assign( (size_t)m_oObjects.GetSize() * 6, 0.0 );
    for ( int nObject = 0; nObject < m_oObjects.GetSize(); nObject++ )
    {
        CVector oMinimum, oMaximum;

        if ( m_oObjects[ nObject ]->GetBounds( oMinimum, oMaximum ) )
        {
            FLT *pnBounds = &m_anObjectBounds[ (size_t)nObject * 6 ];

            pnBounds[ 0 ] = oMinimum.GetX();
            pnBounds[ 1 ] = oMinimum.GetY();
            pnBounds[ 2 ] = oMinimum.GetZ();
            pnBounds[ 3 ] = oMaximum.GetX();
            pnBounds[ 4 ] = oMaximum.GetY();
            pnBounds[ 5 ] = oMaximum.GetZ();
            m_anTreeObjects.push_back( nObject );
            if ( m_oObjects[ nObject ]->GlowSamples() > 0 )
                m_anGlowing.push_back( nObject );
        }
        else
            m_anUnbounded.push_back( nObject );
    }
    if ( ! m_anTreeObjects.empty() )
        BuildTreeNode( 0, (int)m_anTreeObjects.size() );
    m_bTreeBuilt = TRUE;
}

int CScene::BuildTreeNode( int nFirst, int nCount )
{
    int         nNode = (int)m_aoTree.size();
    STreeNode   oNode;
    FLT         anLow[ 3 ] = { 1e300, 1e300, 1e300 };       // the objects' centers' extent
    FLT         anHigh[ 3 ] = { -1e300, -1e300, -1e300 };

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        oNode.anMin[ nAxis ] = 1e300;
        oNode.anMax[ nAxis ] = -1e300;
    }
    for ( int nIndex = nFirst; nIndex < nFirst + nCount; nIndex++ )
    {
        const FLT *pnBounds = &m_anObjectBounds[ (size_t)m_anTreeObjects[ (size_t)nIndex ] * 6 ];

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            FLT nCenter = ( pnBounds[ nAxis ] + pnBounds[ nAxis + 3 ] ) / 2.0;

            oNode.anMin[ nAxis ] = ( pnBounds[ nAxis ] < oNode.anMin[ nAxis ] ) ? pnBounds[ nAxis ] : oNode.anMin[ nAxis ];
            oNode.anMax[ nAxis ] = ( pnBounds[ nAxis + 3 ] > oNode.anMax[ nAxis ] ) ? pnBounds[ nAxis + 3 ] : oNode.anMax[ nAxis ];
            anLow[ nAxis ] = ( nCenter < anLow[ nAxis ] ) ? nCenter : anLow[ nAxis ];
            anHigh[ nAxis ] = ( nCenter > anHigh[ nAxis ] ) ? nCenter : anHigh[ nAxis ];
        }
    }
    oNode.nFirst = nFirst;
    oNode.nCount = nCount;
    oNode.nLeft = oNode.nRight = -1;
    m_aoTree.push_back( oNode );
    if ( nCount <= 2 )
        return nNode;

        // Split at the median center along the axis the centers spread
        // furthest on.
    int nSplitAxis = 0;

    for ( int nAxis = 1; nAxis < 3; nAxis++ )
    {
        if ( anHigh[ nAxis ] - anLow[ nAxis ] > anHigh[ nSplitAxis ] - anLow[ nSplitAxis ] )
            nSplitAxis = nAxis;
    }

    int nHalf = nCount / 2;

    std::nth_element( m_anTreeObjects.begin() + nFirst, m_anTreeObjects.begin() + nFirst + nHalf,
                      m_anTreeObjects.begin() + nFirst + nCount, [ & ]( int nA, int nB )
                      {
                          FLT nCenterA = m_anObjectBounds[ (size_t)nA * 6 + nSplitAxis ] + m_anObjectBounds[ (size_t)nA * 6 + nSplitAxis + 3 ];
                          FLT nCenterB = m_anObjectBounds[ (size_t)nB * 6 + nSplitAxis ] + m_anObjectBounds[ (size_t)nB * 6 + nSplitAxis + 3 ];

                          return ( nCenterA != nCenterB ) ? ( nCenterA < nCenterB ) : ( nA < nB );
                      } );

    int nLeft = BuildTreeNode( nFirst, nHalf );
    int nRight = BuildTreeNode( nFirst + nHalf, nCount - nHalf );

    m_aoTree[ (size_t)nNode ].nLeft = nLeft;
    m_aoTree[ (size_t)nNode ].nRight = nRight;
    m_aoTree[ (size_t)nNode ].nCount = 0;
    return nNode;
}


BOOL CScene::TraceRay( CRay &oRay, CColor &oResult, CObjects *pDeny, int nKind )
{
    int     nCount;
        // Object pointer
    CObjects    *pObject;

        // The closest intersecting object
    CObjects    *pIntersection;

        // The intersection point of the ray with the object
    CVector oIntersect;

    CColor      oPixel( 0, 0, 0 );

    BOOL        bRetVal;

    oRay.Increment();

    if ( ( oRay.GetInfluence() < m_oSettings.GetDepthThreshold() ) || ( oRay.GetDepth() > m_oSettings.GetMaximumDepth() ) )
    {
        oResult = oPixel;
        return TRUE;
    }
    CountRay( nKind );

    (void)nCount;
    (void)pObject;
    pIntersection = ClosestHit( oRay, oIntersect, pDeny );

    if ( pIntersection )
    {
        CShadingRay oShading( oRay );

        oPixel = pIntersection->Shade( *this, oRay, oIntersect );
        bRetVal = TRUE;
    }
    else
    {
        CVector oDirection( oRay.GetI(), oRay.GetJ(), oRay.GetK() );

            // A path leaving a matte surface (the path integrator) has
            // already had the sky's light, when the environment lights
            // surfaces itself (its samples): it isn't counted again.
        if ( oRay.IsPathDiffuse() && m_pEnvironment && m_pEnvironment->GetSamples() > 0 )
            oPixel.Set( 0, 0, 0 );
        else
            oPixel = Escaped( oDirection );
            // The sky through a polarizer, for the camera's own rays.
        if ( m_pEnvironment && oRay.GetDepth() == RayPolarizer::CAMERA_DEPTH && ! oRay.IsGather() )
        {
            const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();

            if ( pPolarizer )
                oPixel = oPixel * SkyPolarized( *pPolarizer, oDirection );
        }
#ifdef _DEBUG
            // This should set the scene to a funky gradient
        if ( ! m_pEnvironment )
            oPixel.Set( oPixel.GetR() * ABS(oRay.GetI()), oPixel.GetG() * ABS(oRay.GetJ()), oPixel.GetB() * ABS(oRay.GetK()) );
#endif
        bRetVal = FALSE;
    }
    if ( HasAtmosphere() )
    {
            // What the ray saw, through the haze between: as far as the hit,
            // or RAY_FAR_AWAY for a ray that left the scene.
        CVector oOrigin( oRay.GetX(), oRay.GetY(), oRay.GetZ() );
        CVector oDirection( oRay.GetI(), oRay.GetJ(), oRay.GetK() );
        FLT     nLength = oDirection.Magnitude();
        FLT     nDistance = RAY_FAR_AWAY;

        if ( nLength > 0.0 )
        {
            oDirection = oDirection * ( 1.0 / nLength );
            if ( pIntersection )
            {
                CVector oPath( oIntersect - oOrigin );

                nDistance = oPath.Magnitude();
            }

            FLT  nJitter = 0.5;
            BOOL bMarched = ( m_pHaze && m_pHaze->IsMarched() ) ? TRUE : FALSE;

            for ( size_t nVolume = 0; nVolume < m_apVolumes.size() && ! bMarched; nVolume++ )
                bMarched = m_apVolumes[ nVolume ]->IsMarched();
                // A marched haze is read at a place in each step that
                // differs from ray to ray of a pixel.
            if ( bMarched )
            {
                FLT nOther;

                oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_HAZE + 0xFFFFFFULL, nJitter, nOther );
                (void)nOther;
            }
            oPixel = ThroughAir( oPixel, oOrigin, oDirection, nDistance, nJitter );
                // And the light of the scene's lamps the haze scatters toward
                // the eye along the way (not for gathering rays, which want
                // only what surfaces send back).
            if ( ! oRay.IsGather() )
            {
                for ( size_t nVolume = 0; nVolume <= m_apVolumes.size(); nVolume++ )
                {
                    const CHaze *pHaze = ( nVolume == 0 ) ? m_pHaze.get() : m_apVolumes[ nVolume - 1 ].get();

                    if ( pHaze && pHaze->GetScatter() > 0.0 &&
                         ( pHaze->GetScatterDepth() <= 0 || oRay.GetDepth() <= pHaze->GetScatterDepth() ) )
                        oPixel = oPixel + ScatteredAlong( oRay, pHaze, (uint64_t)nVolume, oOrigin, oDirection, nDistance );
                }
            }
        }
    }
    oResult = oPixel;
    return bRetVal;
}

const std::vector<int> &CScene::GetGlowing( void )
{
    if ( ! m_bTreeBuilt )
        BuildTree();
    return m_anGlowing;
}

void CScene::PrepareToTrace( void )
{
        // The image's size or the camera may have changed since the frame.
    if ( ! FitMeshes() || ! FitFur() )
        fprintf( stderr, "What is as fine as it is seen keeps the detail it had: %s\n", m_strLoadError.c_str() );
    if ( ! m_bTreeBuilt )
        BuildTree();
    for ( int nIndex = 0; nIndex < m_oPrototypes.GetSize(); nIndex++ )
        m_oPrototypes[ nIndex ]->PrepareToTrace();
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
        m_oObjects[ nIndex ]->PrepareToTrace();
    for ( int nIndex = 0; nIndex < m_oLights.GetSize(); nIndex++ )
        m_oLights[ nIndex ]->PrepareToTrace();
        // Photons are followed through the scene as it will be traced, so
        // they go last.
    RayPhotons::Build( *this, m_oCaustics );
}

void CScene::PrepareForShadows( void )
{
    if ( ! m_bTreeBuilt )
        BuildTree();
    for ( int nIndex = 0; nIndex < m_oPrototypes.GetSize(); nIndex++ )
        m_oPrototypes[ nIndex ]->PrepareToTrace();
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
        m_oObjects[ nIndex ]->PrepareToTrace();
    for ( int nIndex = 0; nIndex < m_oLights.GetSize(); nIndex++ )
        m_oLights[ nIndex ]->PrepareToTrace();
}

namespace
{
        // Whether an object is a mesh, or fur on one, whose pose plays; and
        // how many shapes it has while the shutter is open.
    BOOL PosePlays( CObjects *pObject )
    {
        CMesh  *pMesh = dynamic_cast<CMesh *>( pObject );
        CFur   *pFur = dynamic_cast<CFur *>( pObject );

        return ( ( pMesh && pMesh->PosePlays() ) || ( pFur && pFur->PosePlays() ) ) ? TRUE : FALSE;
    }

    int BlurSteps( CObjects *pObject )
    {
        CMesh  *pMesh = dynamic_cast<CMesh *>( pObject );
        CFur   *pFur = dynamic_cast<CFur *>( pObject );

        return pMesh ? pMesh->GetBlurSteps() : pFur ? pFur->GetBlurSteps() : 1;
    }
}

BOOL CScene::HasMotion( void )
{
    if ( GetCamera().Moves() )
        return TRUE;
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        if ( strcmp( m_oObjects[ nIndex ]->ClassType(), "CMoving" ) == 0 )
            return TRUE;

        CAnimated *pAnimated = dynamic_cast<CAnimated *>( m_oObjects[ nIndex ] );

        if ( pAnimated && pAnimated->Blurs() )
            return TRUE;

        if ( BlurSteps( m_oObjects[ nIndex ] ) > 1 )
            return TRUE;
    }
    return FALSE;
}

BOOL CScene::SetFrame( FLT nFrame )
{
    m_oSettings.GetAnimation().nFrame = nFrame;
    return ApplyFrame();
}

BOOL CScene::ApplyFrame( void )
{
    const RayKeys::SAnimation &oAnimation = m_oSettings.GetAnimation();
    BOOL                       bAnimated = m_oCamera.HasKeys();

    m_oCamera.SetFrame( oAnimation.nFrame, oAnimation.nShutter );
    if ( ! PoseMeshes() )
        return FALSE;
    if ( ! FitMeshes() || ! FitFur() || ! SettleFur() )
        return FALSE;
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        CAnimated *pAnimated = dynamic_cast<CAnimated *>( m_oObjects[ nIndex ] );

        if ( pAnimated == NULL )
            continue;
        bAnimated = TRUE;

        RayJson::CWhere oWhere( "objects", nIndex );

        if ( ! pAnimated->SetFrame( oAnimation.nFrame, oAnimation.nShutter ) )
        {
            m_strLoadError = RayJson::GetError();
            RayJson::ClearError();
            return FALSE;
        }
    }
    if ( bAnimated )
        ForgetTree();
    return TRUE;
}

BOOL CScene::PoseMeshes( void )
{
    const RayKeys::SAnimation  &oAnimation = m_oSettings.GetAnimation();
    BOOL                        bAny = FALSE;

    for ( int nList = 0; nList < 2; nList++ )
    {
        CObjectsArray &oList = ( nList == 0 ) ? m_oPrototypes : m_oObjects;

        for ( int nIndex = 0; nIndex < oList.GetSize(); nIndex++ )
        {
                // A mesh, or those a moving or animated object carries.
            CMoving        *pMoving = dynamic_cast<CMoving *>( oList[ nIndex ] );
            BOOL            bCarried = FALSE;

            for ( int n = 0; n < ( pMoving ? pMoving->GetObjectCount() : 1 ); n++ )
            {
                CMesh          *pMesh = dynamic_cast<CMesh *>( pMoving ? pMoving->GetObject( n ) : oList[ nIndex ] );
                CFur           *pFur = dynamic_cast<CFur *>( pMoving ? pMoving->GetObject( n ) : oList[ nIndex ] );
                BOOL            bChanged = FALSE;
                std::string     strError;

                if ( pFur )
                {
                    RayJson::CWhere oWhere( ( nList == 0 ) ? "prototypes" : "objects", nIndex );

                    if ( ! pFur->PoseAt( oAnimation.nFrame, oAnimation.nFps, oAnimation.nShutter, bChanged ) )
                    {
                        m_strLoadError = RayJson::GetError();
                        RayJson::ClearError();
                        return FALSE;
                    }
                    bAny = ( bAny || bChanged ) ? TRUE : FALSE;
                    bCarried = ( bCarried || bChanged ) ? TRUE : FALSE;
                    continue;
                }

                if ( pMesh == NULL )
                    continue;
                if ( ! pMesh->PoseAt( oAnimation.nFrame, oAnimation.nFps, oAnimation.nShutter, bChanged, strError ) )
                {
                    m_strLoadError = ( nList == 0 ? "prototypes[" : "objects[" ) + std::to_string( nIndex ) + "]: the model " + strError;
                    return FALSE;
                }
                bAny = ( bAny || bChanged ) ? TRUE : FALSE;
                bCarried = ( bCarried || bChanged ) ? TRUE : FALSE;
            }
                // An animated object is put at its frame after this, which
                // copies what it carries.
            if ( pMoving && bCarried && dynamic_cast<CAnimated *>( pMoving ) == NULL && ! pMoving->Rebuild() )
            {
                m_strLoadError = RayJson::GetError();
                RayJson::ClearError();
                return FALSE;
            }
        }
    }
        // Its instances draw the mesh as it is now.
    if ( bAny )
        ResolveInstances();
    return TRUE;
}

BOOL CScene::FitMeshes( void )
{
    const RayKeys::SAnimation              &oAnimation = m_oSettings.GetAnimation();
    std::vector< std::pair<CMesh *, int> >  aoMeshes;       // and its list: 0 for a prototype
    std::map<CMesh *, std::vector<CMesh::SSeen> > oSeen;

    for ( int nList = 0; nList < 2; nList++ )
    {
        CObjectsArray &oList = ( nList == 0 ) ? m_oPrototypes : m_oObjects;

        for ( int nIndex = 0; nIndex < oList.GetSize(); nIndex++ )
        {
            CMoving    *pMoving = dynamic_cast<CMoving *>( oList[ nIndex ] );

            for ( int n = 0; n < ( pMoving ? pMoving->GetObjectCount() : 1 ); n++ )
            {
                CMesh *pMesh = dynamic_cast<CMesh *>( pMoving ? pMoving->GetObject( n ) : oList[ nIndex ] );

                if ( pMesh && pMesh->HasSize() && dynamic_cast<CInstance *>( pMesh ) == NULL )
                {
                    aoMeshes.push_back( std::make_pair( pMesh, nIndex * 2 + nList ) );
                    oSeen[ pMesh ];
                }
            }
        }
    }
    if ( aoMeshes.empty() )
        return TRUE;

        // Where the camera is over the whole film, so that a mesh is cut
        // once for all of it: as each frame's shutter opens, halfway and as
        // it shuts.
    struct SMoment
    {
        FLT     nFrame, nTime;
        CVector oAt, oForward;
        FLT     nView, nPixel;
    };
    std::vector<SMoment>    aoMoments;
    std::vector<FLT>        anFrames;
    CCamera                 oCamera( m_oCamera );
    const int               nTimes = ( oAnimation.nShutter > 0.0 ) ? 3 : 1;
    const int               nWidth = (std::max)( (int)m_oSettings.GetImageWidth(), 1 );
    const FLT               nAspect = (FLT)nWidth / (FLT)(std::max)( (int)m_oSettings.GetImageHeight(), 1 );

    for ( int n = 0; oAnimation.bOn && n < oAnimation.FrameCount(); n++ )
        anFrames.push_back( oAnimation.FrameAt( n ) );
    if ( std::find( anFrames.begin(), anFrames.end(), oAnimation.nFrame ) == anFrames.end() )
        anFrames.push_back( oAnimation.nFrame );
    for ( FLT nFrame : anFrames )
    {
        for ( int nTime = 0; nTime < nTimes; nTime++ )
        {
            SMoment oMoment;

            oMoment.nTime = nTime * 0.5;
            oMoment.nFrame = nFrame + ( oAnimation.nShutter * oMoment.nTime );
            oCamera.SetFrame( oMoment.nFrame, 0.0 );
            oMoment.oAt = oCamera.GetPosition();
            oMoment.oForward = oCamera.RayDirection( 0.0, 0.0, nAspect );

            CVector oNext( oCamera.RayDirection( 2.0 / (FLT)nWidth, 0.0, nAspect ) );
            CVector oCorner( oCamera.RayDirection( 1.0, 1.0, nAspect ) );
            CVector oApart( oNext - oMoment.oForward );

            oMoment.nPixel = oApart.Magnitude();
                // A little past the corner, for what a lens bends in.
            oMoment.nView = ( acos( (std::max)( (FLT)-1.0, (std::min)( (FLT)1.0, oCorner.Dot( oMoment.oForward ) ) ) ) * 1.1 ) + 0.05;
            aoMoments.push_back( oMoment );
        }
    }

        // And where that is from each mesh, and from each copy of it.
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        CMoving    *pMoving = dynamic_cast<CMoving *>( m_oObjects[ nIndex ] );
        CAnimated  *pAnimated = dynamic_cast<CAnimated *>( m_oObjects[ nIndex ] );

        for ( int n = 0; n < ( pMoving ? pMoving->GetObjectCount() : 1 ); n++ )
        {
            CMesh      *pMesh = dynamic_cast<CMesh *>( pMoving ? pMoving->GetObject( n ) : m_oObjects[ nIndex ] );
            CInstance  *pInstance = dynamic_cast<CInstance *>( pMesh );
            auto        itSeen = oSeen.find( pInstance ? pInstance->GetSource() : pMesh );

            if ( itSeen == oSeen.end() )
                continue;
            for ( const SMoment &oMoment : aoMoments )
            {
                CMesh::SSeen oAs;
                auto         Local = [ & ]( const CVector &oPoint )
                {
                    CVector oAt( oPoint );

                    if ( pAnimated )
                        oAt = pAnimated->PlacementAtFrame( oMoment.nFrame ).Unpoint( oAt );
                    else if ( pMoving )
                        oAt = pMoving->PlacementNow( oMoment.nTime ).Unpoint( oAt );
                    if ( pInstance && pInstance->GetPlace() )
                        oAt = pInstance->GetPlace()->Unpoint( oAt );
                    return oAt;
                };
                CVector      oAt( oMoment.oAt ), oForward( oMoment.oForward );

                oAs.nFrame = oMoment.nFrame;
                oAs.oEye.oAt = Local( oAt );
                oAs.oEye.oForward = Local( oAt + oForward ) - oAs.oEye.oAt;
                oAs.oEye.oForward.Normalize();
                oAs.oEye.nView = oMoment.nView;
                oAs.oEye.nPixel = oMoment.nPixel;
                itSeen->second.push_back( oAs );
            }
        }
    }

    BOOL                bAny = FALSE;
    std::set<CMoving *> oCarriers;

    for ( const std::pair<CMesh *, int> &oMesh : aoMeshes )
    {
        const BOOL  bPrototype = ( oMesh.second % 2 == 0 ) ? TRUE : FALSE;
        const int   nIndex = oMesh.second / 2;
        BOOL        bChanged = FALSE;
        std::string strError;

        if ( ! oMesh.first->FitDetail( oSeen[ oMesh.first ], oAnimation.nFps, bChanged, strError ) )
        {
            m_strLoadError = ( bPrototype ? "prototypes[" : "objects[" ) + std::to_string( nIndex ) + "]: the mesh " + strError;
            return FALSE;
        }
        bAny = ( bAny || bChanged ) ? TRUE : FALSE;

        CMoving *pMoving = dynamic_cast<CMoving *>( bPrototype ? m_oPrototypes[ nIndex ] : m_oObjects[ nIndex ] );

        if ( bChanged && pMoving )
            oCarriers.insert( pMoving );
    }
    if ( ! bAny )
        return TRUE;
    ResolveInstances();
    for ( CMoving *pMoving : oCarriers )
    {
        if ( ! pMoving->Rebuild() )
        {
            m_strLoadError = RayJson::GetError();
            RayJson::ClearError();
            return FALSE;
        }
    }
    ForgetTree();
    return TRUE;
}

BOOL CScene::FitFur( void )
{
    const RayKeys::SAnimation  &oAnimation = m_oSettings.GetAnimation();
    BOOL                        bAny = FALSE;
    FLT                         nPixel = -1.0;

    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        CMoving    *pMoving = dynamic_cast<CMoving *>( m_oObjects[ nIndex ] );
        CAnimated  *pAnimated = dynamic_cast<CAnimated *>( m_oObjects[ nIndex ] );
        BOOL        bCarried = FALSE;

        for ( int n = 0; n < ( pMoving ? pMoving->GetObjectCount() : 1 ); n++ )
        {
            CFur                   *pFur = dynamic_cast<CFur *>( pMoving ? pMoving->GetObject( n ) : m_oObjects[ nIndex ] );
            std::vector<CVector>    aoEyes;
            BOOL                    bChanged = FALSE;

            if ( pFur == NULL || ! pFur->HasAutoDetail() )
                continue;
            if ( nPixel < 0.0 )
            {
                    // How wide a pixel is, a step away, in the image's middle.
                int     nWidth = (std::max)( (int)m_oSettings.GetImageWidth(), 1 );
                FLT     nAspect = (FLT)nWidth / (FLT)(std::max)( (int)m_oSettings.GetImageHeight(), 1 );
                CVector oMiddle( m_oCamera.RayDirection( 0.0, 0.0, nAspect ) );
                CVector oNext( m_oCamera.RayDirection( 2.0 / (FLT)nWidth, 0.0, nAspect ) );
                CVector oApart( oNext - oMiddle );

                nPixel = oApart.Magnitude();
            }
                // Where the camera is from an object that is carried: as it
                // is when the shutter opens, halfway and when it shuts.
            for ( int nTime = 0; nTime < ( pMoving ? 3 : 1 ); nTime++ )
            {
                CVector oEye( m_oCamera.GetPosition() );

                if ( pAnimated )
                    oEye = pAnimated->PlacementAtFrame( oAnimation.nFrame + ( oAnimation.nShutter * nTime * 0.5 ) ).Unpoint( oEye );
                else if ( pMoving )
                    oEye = pMoving->PlacementNow( nTime * 0.5 ).Unpoint( oEye );
                aoEyes.push_back( oEye );
            }

            RayJson::CWhere oWhere( "objects", nIndex );

            if ( ! pFur->FitDetail( aoEyes, nPixel, bChanged ) )
            {
                m_strLoadError = RayJson::GetError();
                RayJson::ClearError();
                return FALSE;
            }
            bCarried = ( bCarried || bChanged ) ? TRUE : FALSE;
        }
        if ( ! bCarried )
            continue;
        bAny = TRUE;
        if ( pMoving && ! pMoving->Rebuild() )
        {
            m_strLoadError = RayJson::GetError();
            RayJson::ClearError();
            return FALSE;
        }
    }
    if ( bAny )
        ForgetTree();
    return TRUE;
}

BOOL CScene::HasMovingFur( void )
{
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        CFur      *pFur = dynamic_cast<CFur *>( m_oObjects[ nIndex ] );
        CAnimated *pCarrier = dynamic_cast<CAnimated *>( m_oObjects[ nIndex ] );

        if ( pFur && pFur->HasMotion() )
            return TRUE;
        for ( int n = 0; pCarrier && n < pCarrier->GetObjectCount(); n++ )
        {
            pFur = dynamic_cast<CFur *>( pCarrier->GetObject( n ) );
            if ( pFur && pFur->HasMotion() )
                return TRUE;
        }
    }
    return FALSE;
}

BOOL CScene::SettleFur( void )
{
    const RayKeys::SAnimation  &oAnimation = m_oSettings.GetAnimation();
    std::vector<CObjects *>     apObjects;

    if ( ! HasMovingFur() )
        return TRUE;
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
        apObjects.push_back( m_oObjects[ nIndex ] );
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        RayJson::CWhere oWhere( "objects", nIndex );
        CFur           *pFur = dynamic_cast<CFur *>( m_oObjects[ nIndex ] );
        CAnimated      *pCarrier = dynamic_cast<CAnimated *>( m_oObjects[ nIndex ] );
        BOOL            bDone = pFur ? pFur->Settle( oAnimation, apObjects, NULL ) : TRUE;

        for ( int n = 0; bDone && pCarrier && n < pCarrier->GetObjectCount(); n++ )
        {
            pFur = dynamic_cast<CFur *>( pCarrier->GetObject( n ) );
            if ( pFur )
                bDone = pFur->Settle( oAnimation, apObjects, pCarrier );
        }
        if ( ! bDone )
        {
            m_strLoadError = RayJson::GetError();
            RayJson::ClearError();
            return FALSE;
        }
    }
    ForgetTree();
    return TRUE;
}

BOOL CScene::IsAnimated( void )
{
    if ( m_oCamera.HasKeys() )
        return TRUE;
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        if ( dynamic_cast<CAnimated *>( m_oObjects[ nIndex ] ) || PosePlays( m_oObjects[ nIndex ] ) )
            return TRUE;
        if ( CMoving *pMoving = dynamic_cast<CMoving *>( m_oObjects[ nIndex ] ) )
        {
            for ( int n = 0; n < pMoving->GetObjectCount(); n++ )
            {
                if ( PosePlays( pMoving->GetObject( n ) ) )
                    return TRUE;
            }
        }
    }
    for ( int nIndex = 0; nIndex < m_oPrototypes.GetSize(); nIndex++ )
    {
        if ( PosePlays( m_oPrototypes[ nIndex ] ) )
            return TRUE;
    }
    return FALSE;
}

CColor CScene::GlowAt( CRay &oRay, CObjects *pObject, CVector &oHit )
{
    CRay    oGlow( oRay );

    oGlow.SetGlowOnly( TRUE );

    CShadingRay oShading( oGlow );

    return pObject->Shade( *this, oGlow, oHit );
}

CColor CScene::ThroughAir( const CColor &oColor, const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const
{
    CColor oSeen( oColor );

    if ( m_pHaze )
        oSeen = m_pHaze->Through( oSeen, m_pHaze->Transmittance( oOrigin, oDirection, nLength, nJitter ) );
    if ( m_apVolumes.empty() )
        return oSeen;

        // The volumes the ray goes through, farthest first, each over what
        // is behind it.
    TScratch<std::pair<FLT, size_t>>        oCrossed;
    std::vector<std::pair<FLT, size_t>>    &aoCrossed = *oCrossed;

    for ( size_t nVolume = 0; nVolume < m_apVolumes.size(); nVolume++ )
    {
        FLT nStart;
        FLT nEnd;

        if ( m_apVolumes[ nVolume ]->Clip( oOrigin, oDirection, nLength, nStart, nEnd ) )
            aoCrossed.push_back( std::make_pair( nStart, nVolume ) );
    }
    std::sort( aoCrossed.begin(), aoCrossed.end(),
               []( const std::pair<FLT, size_t> &oA, const std::pair<FLT, size_t> &oB )
               { return oA.first > oB.first || ( oA.first == oB.first && oA.second < oB.second ); } );
    for ( size_t nIndex = 0; nIndex < aoCrossed.size(); nIndex++ )
    {
        const CHaze *pVolume = m_apVolumes[ aoCrossed[ nIndex ].second ].get();

        oSeen = pVolume->Through( oSeen, pVolume->Transmittance( oOrigin, oDirection, nLength, nJitter ) );
    }
    return oSeen;
}

namespace
{
    RayShared::TVec3<double> HazeVec( const CVector &oVector )
    {
        CVector oCopy( oVector );

        return RayShared::Vec3<double>( (double)oCopy.GetX(), (double)oCopy.GetY(), (double)oCopy.GetZ() );
    }
}

CColor CScene::ScatteredAlong( CRay &oRay, const CHaze *pHaze, uint64_t nWhich, const CVector &oOrigin, const CVector &oDirection,
                               FLT nLength )
{
    CColor      oScattered( 0, 0, 0 );

    if ( pHaze == NULL || ! ( pHaze->GetScatter() > 0.0 ) || ! pHaze->HasDensity() || ! ( nLength > 0.0 ) )
        return oScattered;

        // Haze in a box scatters only along the stretch of the ray inside
        // it, and the air before it lets everything through.
    FLT         nInside;
    FLT         nOutside;

    if ( ! pHaze->Clip( oOrigin, oDirection, nLength, nInside, nOutside ) )
        return oScattered;

    int         nSteps = pHaze->GetSteps();
    FLT         nScatter = pHaze->GetScatter();
    CVector     oAlong( oDirection );
    CVector     oSkip( oAlong * nInside );
    CVector     oStart( oOrigin );

    oStart = oStart + oSkip;

    nLength = nOutside - nInside;
    int         nLights = m_oLights.GetSize();
    const std::vector<int> &anGlowing = GetGlowing();
    int         nSources = nLights + (int)anGlowing.size();

    for ( int nSource = 0; nSource < nSources; nSource++ )
    {
        CLight     *pLight = ( nSource < nLights ) ? m_oLights[ nSource ] : NULL;
        CObjects   *pGlowing = ( nSource < nLights ) ? NULL : m_oObjects[ anGlowing[ (size_t)( nSource - nLights ) ] ];
        FLT         nFirstU;
        FLT         nFirstV;
        FLT         nFirstA;
        FLT         nFirstB;
        CVector     oCenter;
        BOOL        bSun = FALSE;

            // One point of the unit square picks where along the ray each
            // step falls, another the point of an area light (or the
            // direction toward a glowing object) it is lit from.
        oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_HAZE + (uint64_t)nSource + ( nWhich << 48 ), nFirstU, nFirstV );
        oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_HAZE + ( (uint64_t)nSource << 24 ) + 0x10000ULL + ( nWhich << 48 ), nFirstA, nFirstB );

        if ( pLight )
        {
            CVector oFrom( oStart );
            CVector oToLight( pLight->ToLight( oFrom ) );

                // Sunlight, and a lamp whose light doesn't weaken with
                // distance, light the haze the same far along the ray as
                // near: their steps follow the light the haze lets through.
            bSun = ( oToLight.Magnitude() >= RAY_FAR_AWAY * 0.5 || ! pLight->Fades() ) ? TRUE : FALSE;
            oCenter = oStart + oToLight;
        }
        else
        {
            CVector oMinimum;
            CVector oMaximum;

            if ( ! pGlowing->GetBounds( oMinimum, oMaximum ) )
                continue;

            CVector oSum( oMinimum + oMaximum );

            oCenter = oSum * 0.5;
        }

            // Where along the ray each step goes, and one over the chance of
            // picking it there. Sunlight (and a lamp that doesn't fade) is
            // the same all along, so its steps follow the light the haze lets
            // through; a fading lamp's, and a glowing object's, crowd toward
            // the place nearest it, evenly by the angle they make there.
        FLT     nThrough = 1.0;
        FLT     nOffset = 0.0;
        FLT     nNearest = 0.0;
        FLT     nAngleA = 0.0;
        FLT     nAngleB = 0.0;

        if ( bSun )
        {
            nThrough = pHaze->Transmittance( oStart, oAlong, nLength );
            if ( ! ( nThrough < 1.0 ) )
                continue;
        }
        else
        {
            if ( ! RayShared::HazeEquiangular<double>( HazeVec( oStart ), HazeVec( oAlong ), HazeVec( oCenter ), nLength, nOffset, nNearest,
                                                       nAngleA, nAngleB ) )
                continue;
        }

        for ( int nStep = 0; nStep < nSteps; nStep++ )
        {
            FLT     nU;
            FLT     nV;
            FLT     nA;
            FLT     nB;
            FLT     nT;
            FLT     nFactor;        // the haze's scattering there over the chance of the step being there

            RaySampling::Spread( nFirstU, nFirstV, nStep, nU, nV );
            RaySampling::Spread( nFirstA, nFirstB, nStep, nA, nB );
            (void)nV;
            if ( bSun )
            {
                    // Picked by the share of the light let through: the
                    // haze's scattering over that chance is the scatter
                    // times all the haze holds back along the ray.
                FLT nDepth = RayShared::HazeSunDepth<double>( nU, nThrough );

                nT = pHaze->DistanceForDepth( oStart, oAlong, nDepth );
                if ( nT > nLength )
                    nT = nLength;
                nFactor = nScatter * ( 1.0 - nThrough );
            }
            else
            {
                FLT     nChance;

                RayShared::HazeEquiangularStep<double>( nU, nOffset, nNearest, nAngleA, nAngleB, nLength, nT, nChance );

                CVector oStep( oAlong * nT );
                CVector oAt( oStart + oStep );

                nFactor = nScatter * pHaze->DensityAt( oAt ) * pHaze->Transmittance( oStart, oAlong, nT ) / nChance;
            }
            if ( ! ( nFactor > 0.0 ) )
                continue;

            CVector oStep( oAlong * nT );
            CVector oAt( oStart + oStep );
            CVector oToLight;
            CColor  oLight;

            if ( pLight )
            {
                CVector oFrom( oAt );
                CVector oPoint;

                if ( pLight->GetSampleCount() > 0 )
                {
                    if ( ! pLight->SampleAt( oFrom, nA, nB, oPoint ) )
                        continue;
                    oToLight = oPoint - oAt;
                }
                else
                    oToLight = pLight->ToLight( oFrom );

                    // Outside a spot light's cone the haze gets nothing from
                    // it: no shadow ray.
                CColor  oShade( pLight->ShadeAt( oAt, oToLight ) );

                if ( oShade.GetR() == 0.0 && oShade.GetG() == 0.0 && oShade.GetB() == 0.0 )
                    continue;

                CRay    oShadow;

                oShadow.CreateRay( oToLight, oAt, 1.0, -1, -1 );
                CountRay( CRayCounts::SHADOW_HAZE );
                if ( Intersect( oShadow, NULL ) )
                    continue;
                oLight = oShade * LightThrough( oAt, oToLight );
            }
            else
            {
                CVector oFrom( oAt );
                CVector oAim;
                FLT     nWeight;
                FLT     nReach;

                if ( ! pGlowing->AimAt( oFrom, nA, nB, oAim, nWeight, nReach ) )
                    continue;

                CVector     oReach( oAim * nReach );
                CRay        oShadow;
                CVector     oHit;

                oShadow.CreateRay( oReach, oAt, 1.0, -1, -1 );
                CountRay( CRayCounts::SHADOW_HAZE );
                if ( ! HitsFirst( oShadow, oHit, anGlowing[ (size_t)( nSource - nLights ) ], NULL ) )
                    continue;
                nWeight = pGlowing->AimWeight( oShadow, oAt, oAim, oHit, nWeight );
                if ( ! ( nWeight > 0.0 ) )
                    continue;
                oToLight = oHit - oAt;
                oLight = GlowAt( oShadow, pGlowing, oHit ) * ( nWeight / PI ) * LightThrough( oAt, oToLight );
            }

            CVector oUnit( oToLight );
            FLT     nDistance = oUnit.Magnitude();

            if ( ! ( nDistance > 0.0 ) )
                continue;
            oUnit = oUnit * ( 1.0 / nDistance );

                // A lamp of color c lights the haze as it would a matte white
                // surface facing it, which sends on c: the haze sends on pi c
                // times the phase function.
            FLT nPhase = pHaze->Phase( oUnit.Dot( oAlong ) );

            oScattered = oScattered + ( oLight * ( nFactor * nPhase * PI / (FLT)nSteps ) );
        }
    }
    return oScattered;
}


FLT CScene::SkyPolarized( const RayPolarizer::SState &oPolarizer, const CVector &oDirection )
{
    CVector oSun;

    if ( ! m_pEnvironment->GetSun( oSun ) )
    {
        BOOL bFound = FALSE;

        for ( int nIndex = 0; nIndex < m_oLights.GetSize() && ! bFound; nIndex++ )
        {
            CDirectionalLight *pSun = dynamic_cast<CDirectionalLight *>( m_oLights[ nIndex ] );

            if ( pSun )
            {
                CVector oTravels( pSun->GetDirection() );

                oSun = oTravels * -1.0;
                if ( oSun.Magnitude() > 0.0 )
                {
                    oSun.Normalize();
                    bFound = TRUE;
                }
            }
        }
        if ( ! bFound )
            return 1.0;
    }

    CVector oWay( oDirection );

    oWay.Normalize();

        // Polarized across the plane through the sun and the way looked.
    CVector oAcross( oWay.Cross( oSun ) );

    return RayPolarizer::Factor( oPolarizer, oWay, oAcross, RayPolarizer::SkyDegree( oWay, oSun, m_pEnvironment->GetPolarization() ) );
}

CColor CScene::Escaped( CVector &oDirection )
{
    if ( m_pEnvironment )
        return m_pEnvironment->ColorIn( oDirection );
    return m_oBackgroundColor;
}

FLT CScene::LightThrough( const CVector &oPoint, const CVector &oToLight )
{
    if ( ! HasAtmosphere() )
        return 1.0;

    CVector oPath( oToLight );
    FLT     nDistance = oPath.Magnitude();
    FLT     nThrough = 1.0;

    if ( ! ( nDistance > 0.0 ) )
        return 1.0;
    oPath = oPath * ( 1.0 / nDistance );
    for ( size_t nVolume = 0; nVolume <= m_apVolumes.size(); nVolume++ )
    {
        const CHaze *pHaze = ( nVolume == 0 ) ? m_pHaze.get() : m_apVolumes[ nVolume - 1 ].get();

        if ( pHaze == NULL )
            continue;
            // A directional light's vector is RAY_FAR_AWAY long: sunlight. In
            // haze that is the same everywhere its path never ends, so it isn't
            // dimmed (see Haze.h).
        if ( nDistance >= RAY_FAR_AWAY * 0.5 && pHaze->GetHeightFalloff() <= 0.0 && ! pHaze->IsBounded() )
            continue;
        nThrough *= pHaze->Transmittance( oPoint, oPath, nDistance );
    }
    return nThrough;
}

CLight  *CScene::GetLight( int nIndex )
{
    if ( ( nIndex >= 0 ) && ( nIndex < m_oLights.GetSize() ) )
    {
        return m_oLights[ nIndex ];
    }
    return NULL;
}


DWORD CScene::Load( const char *strFileName )
{
    std::string strData;

    try
    {
            // Binary: in text mode Windows would translate line breaks and
            // stop at the first 0x1A byte.
        IASLib::CFileStream oFile( new IASLib::CFile( strFileName, IASLib::CFile::READ | IASLib::CFile::BINARY ) );
        char                achBuffer[ 8192 ];
        int                 nRead;

        if ( ! oFile.IsOpen() )
        {
            m_strLoadError = "the file can't be opened";
            return BAD_FILE;
        }
        while ( ( nRead = oFile.GetBuffer( achBuffer, (int)sizeof( achBuffer ) ) ) > 0 )
            strData.append( achBuffer, (size_t)nRead );
    }
    catch ( IASLib::CException & )
    {
            // IASLib's CFile throws when the file isn't there.
        m_strLoadError = "the file can't be opened";
        return BAD_FILE;
    }

        // A JSON scene starts with "{", perhaps after white space or a UTF-8
        // byte order mark. A binary one starts with its magic number.
    size_t nStart = ( strData.compare( 0, 3, "\xEF\xBB\xBF" ) == 0 ) ? 3 : 0;

    while ( nStart < strData.size() && ( strData[ nStart ] == ' ' || strData[ nStart ] == '\t' ||
                                         strData[ nStart ] == '\r' || strData[ nStart ] == '\n' ) )
        nStart++;
    if ( nStart < strData.size() && strData[ nStart ] == '{' )
    {
            // Files the scene names are relative to the scene file.
        std::string             strName( strFileName );
        size_t                  nSlash = strName.find_last_of( "/\\" );
        RayJson::CBaseDirectory oBase( ( nSlash == std::string::npos ) ? std::string() : strName.substr( 0, nSlash ) );

        return FromJson( strData.substr( nStart ) );
    }

    if ( strData.compare( 0, 8, ARCHIVE_MAGIC, 8 ) == 0 )
    {
        IASLib::CResourceFile oArchive;

        if ( ! oArchive.Open( strFileName, IASLib::CResourceFile::READ_ONLY ) )
        {
            m_strLoadError = std::string( "the scene archive can't be read: " ) + (const char *)oArchive.GetLastError();
            return BAD_FILE;
        }

        std::shared_ptr<const IASLib::CResource> pScene = oArchive.Get( FOLDER_SCENE, RESOURCE_SCENE );

        if ( ! pScene || pScene->GetResourceType() != TYPE_SCENE )
        {
            m_strLoadError = "the archive has no scene in it";
            return BAD_FILE;
        }

            // Files the scene names come from the archive (or else the disk,
            // relative to the archive).
        std::string             strName( strFileName );
        size_t                  nSlash = strName.find_last_of( "/\\" );
        RayJson::CBaseDirectory oBase( ( nSlash == std::string::npos ) ? std::string() : strName.substr( 0, nSlash ) );
        RayJson::CArchiveSource oSource( oArchive );

        return FromJson( std::string( (const char *)pScene->GetData(), pScene->GetLength() ) );
    }

    if ( strData.compare( 0, 4, MAGIC_NUMBER, 4 ) == 0 )
        m_strLoadError = "it is a binary scene from 1996-1999, which is no longer read; "
                         "the sample scenes have JSON versions in scenes/";
    else
        m_strLoadError = "it is not a scene file (a scene archive or JSON)";
    return BAD_FILE;
}

DWORD CScene::Save( const char *strFileName )
{
    RayJson::CFileCollector oFiles;
    std::string             strScene = ToJson( FALSE );
    std::string             strTemporary = std::string( strFileName ) + ".saving";

    m_strLoadError.clear();

        // Written beside the file and then put in its place, so a failed save
        // leaves the old file as it was.
    {
        IASLib::CResourceFile oArchive;
        IASLib::CResource     oScene( FOLDER_SCENE, RESOURCE_SCENE );
        bool                  bWritten;

        if ( ! oArchive.Open( strTemporary.c_str(), IASLib::CResourceFile::CREATE ) )
        {
            m_strLoadError = (const char *)oArchive.GetLastError();
            return BAD_FILE;
        }
        oArchive.SetAutoFlush( false );

        oScene.SetName( SCENE_RESOURCE_NAME );
        oScene.SetModifiedBy( "Ray" );
        oScene.SetResourceType( TYPE_SCENE );
        oScene.SetData( strScene.data(), strScene.size() );
        bWritten = oArchive.Put( oScene );

        for ( size_t nIndex = 0; bWritten && nIndex < oFiles.Files().size(); nIndex++ )
        {
            IASLib::CResource oFile( FOLDER_FILES, (short)( nIndex + 1 ) );

            oFile.SetName( oFiles.Files()[ nIndex ].first.c_str() );
            oFile.SetModifiedBy( "Ray" );
            oFile.SetResourceType( TYPE_FILE );
            oFile.SetData( oFiles.Files()[ nIndex ].second->data(), oFiles.Files()[ nIndex ].second->size() );
            bWritten = oArchive.Put( oFile );
        }
        if ( oFiles.Files().size() > 32767 )
            bWritten = false;
        if ( ! bWritten || ! oArchive.Flush() || ! oArchive.Close() )
        {
            m_strLoadError = (const char *)oArchive.GetLastError();
            oArchive.Close();
            remove( strTemporary.c_str() );
            return BAD_FILE;
        }
    }

    std::error_code oError;

    std::filesystem::rename( strTemporary, strFileName, oError );
    if ( oError )
    {
        m_strLoadError = oError.message();
        remove( strTemporary.c_str() );
        return BAD_FILE;
    }
    return 0;
}

DWORD CScene::SaveJson( const char *strFileName )
{
    RayJson::CFileCollector oFiles;
    std::string             strData;
    std::filesystem::path   oDirectory = std::filesystem::path( strFileName ).parent_path();

    m_strLoadError.clear();
    strData = ToJson( FALSE );

        // The files the scene uses go beside it, under the names it gives them.
    for ( size_t nIndex = 0; nIndex < oFiles.Files().size(); nIndex++ )
    {
        std::filesystem::path   oPath = oDirectory / oFiles.Files()[ nIndex ].first;
        std::error_code         oError;

        if ( oPath.has_parent_path() )
            std::filesystem::create_directories( oPath.parent_path(), oError );

        FILE *pFile = fopen( oPath.string().c_str(), "wb" );

        if ( pFile == NULL ||
             fwrite( oFiles.Files()[ nIndex ].second->data(), 1, oFiles.Files()[ nIndex ].second->size(), pFile ) !=
                 oFiles.Files()[ nIndex ].second->size() )
        {
            if ( pFile )
                fclose( pFile );
            m_strLoadError = "can't write " + oPath.string();
            return BAD_FILE;
        }
        fclose( pFile );
    }

    FILE *pFile = fopen( strFileName, "wb" );
    if ( pFile == NULL )
        return BAD_FILE;

    bool bWritten = fwrite( strData.data(), 1, strData.size(), pFile ) == strData.size();

    if ( fclose( pFile ) != 0 || ! bWritten )
        return BAD_FILE;
    return 0;
}

int CScene::FindObject( const std::string &strName )
{
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        if ( ! m_oObjects[ nIndex ]->GetName().empty() && m_oObjects[ nIndex ]->GetName() == strName )
            return nIndex;
    }

    char  *pEnd = NULL;
    long   nNumber = strtol( strName.c_str(), &pEnd, 10 );

    if ( ! strName.empty() && pEnd && *pEnd == '\0' && nNumber >= 1 && nNumber <= m_oObjects.GetSize() )
        return (int)nNumber - 1;
    return -1;
}

DWORD CScene::SaveObject( int nIndex, const char *strFileName, BOOL bJson )
{
    if ( nIndex < 0 || nIndex >= m_oObjects.GetSize() )
    {
        m_strLoadError = "there is no such object";
        return BAD_FILE;
    }
    if ( m_oObjects[ nIndex ]->IncludedBy() )
    {
        m_strLoadError = "that object came in with an include; save the include's file instead";
        return BAD_FILE;
    }
    m_nOnlyObject = nIndex;

    DWORD nResult = bJson ? SaveJson( strFileName ) : Save( strFileName );

    m_nOnlyObject = -1;
    return nResult;
}

std::string CScene::ToJson( BOOL bCompact )
{
        // A compact copy goes to a task, which may not have the scene's
        // files, so it carries their data.
    std::unique_ptr<RayJson::CEmbedData>    pEmbed( bCompact ? new RayJson::CEmbedData : NULL );
    std::unique_ptr<IASLib::CObjectNode>    pRoot( ToJsonTree() );

    return bCompact ? pRoot->toJson( -1 ) : RayJson::Write( *pRoot );
}

    // An object or light as its JSON node: its type, its name (if any) and
    // its fields.
static void ObjectToJson( CObjects *pObject, IASLib::CObjectNode &oNode )
{
    LPCSTR strType = g_pDynamicList->JsonTypeOf( pObject->ClassType() );

    oNode.put( "type", strType ? strType : pObject->ClassType() );
    if ( ! pObject->GetName().empty() )
        oNode.put( "name", pObject->GetName().c_str() );
    pObject->ToJson( oNode );
}

IASLib::CObjectNode *CScene::ToJsonTree( void )
{
    IASLib::CObjectNode    *pRoot = new IASLib::CObjectNode;
    IASLib::CObjectNode    &oRoot = *pRoot;

    oRoot.put( "format", JSON_FORMAT );
    oRoot.put( "version", JSON_VERSION );
    m_oSettings.ToJson( *oRoot.putObject( "settings" ) );
    RayJson::PutColor( oRoot, "background", m_oBackgroundColor );
    if ( m_pEnvironment )
        m_pEnvironment->ToJson( *oRoot.putObject( "environment" ) );
    if ( m_pHaze )
        m_pHaze->ToJson( *oRoot.putObject( "haze" ) );
    if ( ! m_apVolumes.empty() )
    {
        IASLib::CArrayNode *pVolumes = oRoot.putArray( "volumes" );

        for ( size_t nVolume = 0; nVolume < m_apVolumes.size(); nVolume++ )
            m_apVolumes[ nVolume ]->ToJson( *pVolumes->addObject() );
    }
    m_oCamera.ToJson( *oRoot.putObject( "camera" ) );

        // Prototypes, if any, first, so the instances that copy them come
        // after them in the file. What an include brought in is saved as
        // the include.
    if ( m_oPrototypes.GetSize() > 0 && m_nOnlyObject < 0 )
    {
        IASLib::CArrayNode *pPrototypes = oRoot.putArray( "prototypes" );

        for ( int nIndex = 0; nIndex < m_oPrototypes.GetSize(); nIndex++ )
        {
            if ( ! m_oPrototypes[ nIndex ]->IncludedBy() )
                ObjectToJson( m_oPrototypes[ nIndex ], *pPrototypes->addObject() );
        }
    }

    IASLib::CArrayNode *apArrays[ 2 ] = { oRoot.putArray( "objects" ), oRoot.putArray( "lights" ) };

    for ( int nList = 0; nList < 2; nList++ )
    {
        int nCount = ( nList == 0 ) ? m_oObjects.GetSize() : m_oLights.GetSize();

        for ( int nIndex = 0; nIndex < nCount; nIndex++ )
        {
            CObjects               *pObject = ( nList == 0 ) ? m_oObjects[ nIndex ] : (CObjects *)m_oLights[ nIndex ];

                // What an include brought in is saved as the include; with
                // m_nOnlyObject set, only that object is (--save-object).
            if ( nList == 0 && ( pObject->IncludedBy() || ( m_nOnlyObject >= 0 && nIndex != m_nOnlyObject ) ) )
                continue;

            ObjectToJson( pObject, *apArrays[ nList ]->addObject() );
        }
    }

    return pRoot;
}

    // Reads the array oRoot[ strKey ] of objects (bLights FALSE) or lights.
    // Meshes, which read model files and build their trees, are read first,
    // at once on every core (each on its own, as the one thread would); the
    // rest then in order. The objects come out in the file's order, and an
    // error is the first in the file's order, as reading it all in order gives.
static BOOL ReadObjects( const IASLib::CJsonNode &oRoot, const char *strKey, BOOL bLights, std::vector<CObjects *> &apRead )
{
    const IASLib::CJsonNode *pArray = RayJson::Field( oRoot, strKey, FALSE );

    if ( pArray == NULL )
        return TRUE;

    RayJson::CWhere oWhere( strKey );

    if ( ! pArray->isArray() )
        return RayJson::Fail( bLights ? "must be an array of lights" : "must be an array of objects" );

    std::vector<int>    anMeshes;

    for ( int nIndex = 0; ! bLights && nIndex < pArray->size(); nIndex++ )
    {
        const IASLib::CJsonNode *pNode = pArray->get( nIndex );
        const IASLib::CJsonNode *pType = ( pNode && pNode->isObject() ) ? pNode->get( "type" ) : NULL;

        if ( pType && pType->isTextual() && pType->textString() == "mesh" )
            anMeshes.push_back( nIndex );
    }

    std::vector<CObjects *>     apMeshes( anMeshes.size(), NULL );
    std::vector<std::string>    astrErrors( anMeshes.size() );

    if ( anMeshes.size() > 1 )
    {
        RayJson::CReadContext oContext;

        RayParallel::For( (int)anMeshes.size(), [ & ]( int nJob )
        {
            RayJson::CUseReadContext    oUse( oContext );
            RayJson::CWhere             oElement( "", anMeshes[ (size_t)nJob ] );

            apMeshes[ (size_t)nJob ] = CObjects::ReadJson( *pArray->get( anMeshes[ (size_t)nJob ] ), bLights );
            if ( apMeshes[ (size_t)nJob ] == NULL )
                astrErrors[ (size_t)nJob ] = RayJson::GetError();
        } );
    }
    else
        anMeshes.clear();

    size_t  nMesh = 0;
    BOOL    bRead = TRUE;

    for ( int nIndex = 0; bRead && nIndex < pArray->size(); nIndex++ )
    {
        CObjects *pObject;

        if ( nMesh < anMeshes.size() && anMeshes[ nMesh ] == nIndex )
        {
            pObject = apMeshes[ nMesh ];
            apMeshes[ nMesh ] = NULL;
            if ( pObject == NULL )
                RayJson::KeepError( astrErrors[ nMesh ] );
            nMesh++;
        }
        else
        {
            RayJson::CWhere oElement( "", nIndex );

            pObject = CObjects::ReadJson( *pArray->get( nIndex ), bLights );
        }
        if ( pObject == NULL )
        {
            bRead = FALSE;
            break;
        }
        apRead.push_back( pObject );

        CInclude *pInclude = dynamic_cast<CInclude *>( pObject );

        if ( pInclude )
            pInclude->TakeObjects( apRead );
    }
        // Meshes past an error are not wanted.
    for ( size_t nIndex = 0; nIndex < apMeshes.size(); nIndex++ )
        delete apMeshes[ nIndex ];
    return bRead;
}

    // Splits "objects/3" into "objects" and 3 ("+" is -1). FALSE if the part
    // isn't a list entry.
static BOOL SplitPart( const std::string &strPart, std::string &strList, int &nIndex )
{
    size_t nSlash = strPart.find( '/' );

    if ( nSlash == std::string::npos )
        return FALSE;
    strList = strPart.substr( 0, nSlash );
    if ( strList != "objects" && strList != "lights" )
        return FALSE;

    std::string strIndex = strPart.substr( nSlash + 1 );

    if ( strIndex == "+" )
    {
        nIndex = -1;
        return TRUE;
    }
    if ( strIndex.empty() || strIndex.find_first_not_of( "0123456789" ) != std::string::npos || strIndex.size() > 9 )
        return FALSE;
    nIndex = atoi( strIndex.c_str() );
    return TRUE;
}

int CScene::RemoveIncluded( CObjects *pInclude, int nBefore )
{
    int nRemovedBefore = 0;

    for ( int nIndex = m_oObjects.GetSize() - 1; nIndex >= 0; nIndex-- )
    {
        CObjects *pObject = m_oObjects[ nIndex ];

        if ( pObject->IncludedBy() == pInclude )
        {
            m_oObjects.Delete( nIndex );
            delete pObject;
            if ( nIndex < nBefore )
                nRemovedBefore++;
        }
    }
    return nRemovedBefore;
}

std::string CScene::PartToJson( const std::string &strPart )
{
    std::unique_ptr<IASLib::CObjectNode>    pRoot( ToJsonTree() );
    const IASLib::CJsonNode                *pNode = NULL;
    std::string                             strList;
    int                                     nIndex;

    if ( strPart == "settings" || strPart == "camera" || strPart == "environment" || strPart == "haze" )
        pNode = pRoot->get( strPart.c_str() );
    else if ( SplitPart( strPart, strList, nIndex ) && nIndex >= 0 )
    {
            // By the scene's own lists, which hold what includes brought in
            // (the saved tree leaves those out).
        BOOL bLights = ( strList == "lights" );

        if ( nIndex < ( bLights ? m_oLights.GetSize() : m_oObjects.GetSize() ) )
        {
            IASLib::CObjectNode oNode;

            ObjectToJson( bLights ? (CObjects *)m_oLights[ nIndex ] : m_oObjects[ nIndex ], oNode );
            return RayJson::Write( oNode );
        }
    }
    return pNode ? RayJson::Write( *pNode ) : std::string();
}

int CScene::IndexOfObject( CObjects *pObject )
{
    for ( int nIndex = 0; nIndex < m_oObjects.GetSize(); nIndex++ )
    {
        if ( m_oObjects[ nIndex ] == pObject )
            return nIndex;
    }
    return -1;
}

int CScene::IndexOfLight( CObjects *pLight )
{
    for ( int nIndex = 0; nIndex < m_oLights.GetSize(); nIndex++ )
    {
        if ( (CObjects *)m_oLights[ nIndex ] == pLight )
            return nIndex;
    }
    return -1;
}

DWORD CScene::EditPart( const std::string &strPart, const std::string &strText, const std::string &strDirectory,
                        const std::string &strArchive )
{
    std::string strList;
    int         nIndex = 0;
    BOOL        bList = SplitPart( strPart, strList, nIndex );
    BOOL        bLights = bList && strList == "lights";
    int         nCount = bLights ? m_oLights.GetSize() : m_oObjects.GetSize();
    BOOL        bEmpty = ( strText.find_first_not_of( " \t\r\n" ) == std::string::npos );

    RayJson::ClearError();
    m_strLoadError.clear();
    if ( ! bList && strPart != "settings" && strPart != "camera" && strPart != "environment" && strPart != "haze" )
    {
        m_strLoadError = "there is no part of a scene called \"" + strPart + "\"";
        return BAD_FILE;
    }
    if ( bList && nIndex >= nCount )
    {
        m_strLoadError = "there is no " + strPart;
        return BAD_FILE;
    }
    if ( bList && ! bLights && nIndex >= 0 && m_oObjects[ nIndex ]->IncludedBy() )
    {
        m_strLoadError = "that object came in with an include; edit the include, or its file";
        return BAD_FILE;
    }

        // Empty text removes the part, where it can be removed.
    if ( bEmpty )
    {
        if ( strPart == "environment" )
        {
            m_pEnvironment.reset();
            return 0;
        }
        if ( strPart == "haze" )
        {
            m_pHaze.reset();
            return 0;
        }
        if ( bList && nIndex >= 0 )
        {
            if ( bLights )
            {
                CLight *pOld = m_oLights[ nIndex ];

                m_oLights.Delete( nIndex );
                delete pOld;
            }
            else
            {
                CObjects *pOld = m_oObjects[ nIndex ];

                RemoveIncluded( pOld );
                m_oObjects.Delete( nIndex );
                delete pOld;
                ResolveInstances();
            }
            return 0;
        }
        m_strLoadError = "the " + strPart + " can't be left out";
        return BAD_FILE;
    }

    std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strText ) );

    if ( ! pNode )
    {
        m_strLoadError = RayJson::GetError();
        RayJson::ClearError();
        return BAD_FILE;
    }

        // Files are read from the archive, if it has them, else the disk.
    RayJson::CBaseDirectory                 oBase( strDirectory );
    IASLib::CResourceFile                   oArchive;
    std::unique_ptr<RayJson::CArchiveSource> pSource;
    BOOL                                    bRead = FALSE;

    if ( ! strArchive.empty() && oArchive.Open( strArchive.c_str(), IASLib::CResourceFile::READ_ONLY ) )
        pSource.reset( new RayJson::CArchiveSource( oArchive ) );

    if ( strPart == "settings" )
    {
        CSettings       oSettings;
        RayJson::CWhere oWhere( "settings" );

        if ( oSettings.FromJson( *pNode ) )
        {
            m_oSettings = oSettings;
            bRead = TRUE;
        }
    }
    else if ( strPart == "camera" )
    {
        CCamera         oCamera;
        RayJson::CWhere oWhere( "camera" );

        if ( oCamera.FromJson( *pNode ) )
        {
            m_oCamera = oCamera;
            bRead = TRUE;
        }
    }
    else if ( strPart == "environment" )
    {
        std::shared_ptr<CEnvironment>   pEnvironment( new CEnvironment );
        RayJson::CWhere                 oWhere( "environment" );

        if ( pEnvironment->FromJson( *pNode ) )
        {
            m_pEnvironment = pEnvironment;
            bRead = TRUE;
        }
    }
    else if ( strPart == "haze" )
    {
        std::shared_ptr<CHaze>  pHaze( new CHaze );
        RayJson::CWhere         oWhere( "haze" );

        if ( pHaze->FromJson( *pNode ) )
        {
            m_pHaze = pHaze;
            bRead = TRUE;
        }
    }
    else
    {
            // Read as the scene reads its lists, from a list of one.
        IASLib::CObjectNode     oRoot;
        std::vector<CObjects *> apRead;

        oRoot.putArray( strList.c_str() )->add( pNode.release() );
            // An include reads as itself and then what it brings in.
        if ( ReadObjects( oRoot, strList.c_str(), bLights, apRead ) &&
             ( apRead.size() == 1 || ( ! bLights && dynamic_cast<CInclude *>( apRead[ 0 ] ) ) ) )
        {
            if ( bLights )
            {
                if ( nIndex < 0 )
                    m_oLights.Add( (CLight *)apRead[ 0 ] );
                else
                {
                    CLight *pOld = m_oLights[ nIndex ];

                    m_oLights.Delete( nIndex );
                    m_oLights.Insert( (CLight *)apRead[ 0 ], nIndex );
                    delete pOld;
                }
            }
            else
            {
                if ( nIndex < 0 )
                {
                    for ( CObjects *pRead : apRead )
                        m_oObjects.Add( pRead );
                }
                else
                {
                    CObjects *pOld = m_oObjects[ nIndex ];

                    nIndex -= RemoveIncluded( pOld, nIndex );
                    m_oObjects.Delete( nIndex );
                    for ( size_t nRead = 0; nRead < apRead.size(); nRead++ )
                        m_oObjects.Insert( apRead[ nRead ], nIndex + (int)nRead );
                    delete pOld;
                }
                ResolveInstances();
            }
            apRead.clear();
            bRead = TRUE;
        }
        for ( size_t nRead = 0; nRead < apRead.size(); nRead++ )
            delete apRead[ nRead ];
    }

    if ( ! bRead )
    {
        m_strLoadError = RayJson::GetError();
        RayJson::ClearError();
        return BAD_FILE;
    }
    return 0;
}

DWORD CScene::FromJson( const std::string &strText )
{
    RayJson::ClearError();

    std::unique_ptr<IASLib::CJsonNode> pRoot( RayJson::Parse( strText ) );

    if ( ! pRoot )
    {
        m_strLoadError = RayJson::GetError();
        RayJson::ClearError();
        return BAD_FILE;
    }
    return FromJsonTree( *pRoot );
}

DWORD CScene::FromJsonTree( const IASLib::CJsonNode &oRoot )
{
    static const char *const astrFields[] = { "format", "version", "settings", "background", "environment", "haze", "volumes", "camera", "prototypes",
                                              "objects", "lights", NULL };
    const IASLib::CJsonNode            *pRoot = &oRoot;
    std::vector<CObjects *>             apPrototypes;
    std::vector<CObjects *>             apObjects;
    std::vector<CObjects *>             apLights;
    CSettings                           oSettings;
    CCamera                             oCamera;
    CColor                              oBackground( 1, 1, 1 );
    std::shared_ptr<CEnvironment>       pEnvironment;
    std::shared_ptr<CHaze>              pHaze;
    std::vector<std::shared_ptr<const CHaze>> apVolumes;
    std::string                         strFormat;
    int                                 nVersion = 0;
    BOOL                                bRead = FALSE;
        // Cloths read from here on are baked once the objects are in; a
        // load inside another's keeps the outer one's list.
    std::vector<CCloth *>               apOuterCloths = CCloth::TakeUnbaked();
    std::vector<CCloth *>               apCloths;
    CFur::CLoading                      oFurs;
    CMesh::CPlaying                     oPlaying;

    RayJson::ClearError();

    {
        if ( ! RayJson::GetString( *pRoot, "format", strFormat, TRUE ) )
            ;
        else if ( strFormat != JSON_FORMAT )
            RayJson::Fail( "\"format\" must be \"" JSON_FORMAT "\"" );
        else if ( ! RayJson::GetInt( *pRoot, "version", nVersion, 1, 1000000, TRUE ) )
            ;
        else if ( nVersion > JSON_VERSION )
        {
            m_strLoadError = "it was saved by a newer version of the ray tracer (scene version " +
                             std::to_string( nVersion ) + ")";
            CCloth::RestoreUnbaked( apOuterCloths );
            return WRONG_VERSION;
        }
        else if ( nVersion < JSON_VERSION )
            RayJson::Fail( "JSON scenes start at version " + std::to_string( JSON_VERSION ) );
        else if ( RayJson::OnlyFields( *pRoot, astrFields ) )
        {
            const IASLib::CJsonNode *pSettings = pRoot->get( "settings" );
            const IASLib::CJsonNode *pCamera = RayJson::Field( *pRoot, "camera", TRUE );
            BOOL                     bSettings = TRUE;
            BOOL                     bCamera = FALSE;

            if ( pSettings )
            {
                RayJson::CWhere oWhere( "settings" );
                bSettings = oSettings.FromJson( *pSettings );
            }
            if ( bSettings && pCamera )
            {
                RayJson::CWhere oWhere( "camera" );
                bCamera = oCamera.FromJson( *pCamera );
            }

            const IASLib::CJsonNode *pEnvironmentNode = pRoot->get( "environment" );
            BOOL                     bEnvironment = TRUE;

            if ( bSettings && bCamera && pEnvironmentNode )
            {
                RayJson::CWhere oWhere( "environment" );

                pEnvironment.reset( new CEnvironment );
                bEnvironment = pEnvironment->FromJson( *pEnvironmentNode );
            }

            const IASLib::CJsonNode *pHazeNode = pRoot->get( "haze" );
            BOOL                     bHaze = TRUE;

            if ( bSettings && bCamera && bEnvironment && pHazeNode )
            {
                RayJson::CWhere oWhere( "haze" );

                pHaze.reset( new CHaze );
                bHaze = pHaze->FromJson( *pHazeNode );
            }

            const IASLib::CJsonNode *pVolumesNode = pRoot->get( "volumes" );

            if ( bSettings && bCamera && bEnvironment && bHaze && pVolumesNode )
            {
                if ( ! pVolumesNode->isArray() )
                {
                    RayJson::CWhere oWhere( "volumes" );

                    bHaze = RayJson::Fail( "must be an array of volumes" );
                }
                for ( int nVolume = 0; bHaze && nVolume < (int)pVolumesNode->size(); nVolume++ )
                {
                    RayJson::CWhere         oItem( "volumes", nVolume );
                    std::shared_ptr<CHaze>  pVolume( new CHaze );

                    bHaze = pVolume->FromJson( *pVolumesNode->get( nVolume ) );
                    if ( bHaze && ! pVolume->IsBounded() )
                        bHaze = RayJson::Fail( "a volume needs boundsMin and boundsMax" );
                    if ( bHaze )
                        apVolumes.push_back( pVolume );
                }
            }

            bRead = bSettings && bCamera && bEnvironment && bHaze &&
                    RayJson::GetColor( *pRoot, "background", oBackground, FALSE ) &&
                    ReadObjects( *pRoot, "prototypes", FALSE, apPrototypes ) &&
                    ReadObjects( *pRoot, "objects", FALSE, apObjects ) &&
                    ReadObjects( *pRoot, "lights", TRUE, apLights );
            for ( size_t nIndex = 0; bRead && nIndex < apPrototypes.size(); nIndex++ )
            {
                if ( dynamic_cast<CInstance *>( apPrototypes[ nIndex ] ) )
                {
                    RayJson::CWhere oWhere( "prototypes", (int)nIndex );

                    bRead = RayJson::Fail( "a prototype can't be an instance: name the mesh it copies instead" );
                }
            }
            bRead = bRead && ResolveInstances( apObjects, apPrototypes, TRUE );
        }
    }

        // A cloth is worked out among the scene's objects, so it must be one
        // of them.
    apCloths = CCloth::TakeUnbaked();
    CCloth::RestoreUnbaked( apOuterCloths );
    for ( size_t nCloth = 0; bRead && nCloth < apCloths.size(); nCloth++ )
    {
        BOOL bTop = FALSE;

        for ( size_t nIndex = 0; ! bTop && nIndex < apObjects.size(); nIndex++ )
            bTop = ( apObjects[ nIndex ] == apCloths[ nCloth ] ) ? TRUE : FALSE;
        if ( ! bTop )
            bRead = RayJson::Fail( "a cloth must be one of the scene's objects, not in a csg, an include, a moving object or the prototypes" );
    }

        // So is a mesh whose pose plays, or it is a prototype.
    for ( size_t nMesh = 0; bRead && nMesh < oPlaying.GetMeshes().size(); nMesh++ )
    {
        BOOL bTop = FALSE;

        for ( int nList = 0; nList < 2; nList++ )
        {
            for ( CObjects *pObject : ( nList == 0 ) ? apObjects : apPrototypes )
            {
                CMoving *pMoving = ( nList == 0 ) ? dynamic_cast<CMoving *>( pObject ) : NULL;

                bTop = ( bTop || pObject == oPlaying.GetMeshes()[ nMesh ] ) ? TRUE : FALSE;
                for ( int n = 0; pMoving && n < pMoving->GetObjectCount(); n++ )
                    bTop = ( bTop || pMoving->GetObject( n ) == oPlaying.GetMeshes()[ nMesh ] ) ? TRUE : FALSE;
            }
        }
        if ( ! bTop )
            bRead = RayJson::Fail( "a mesh whose pose has a \"play\" must be one of the scene's objects or prototypes, or in a moving or animated one of them, not in a csg" );
    }

        // So is moving fur, which an animated object of the scene may carry,
        // and fur on a mesh whose pose plays, which a moving one may too.
    for ( size_t nFur = 0; bRead && nFur < oFurs.GetFurs().size(); nFur++ )
    {
        CFur *pFur = oFurs.GetFurs()[ nFur ];
        BOOL  bFound = FALSE;

        for ( size_t nIndex = 0; ! bFound && nIndex < apObjects.size(); nIndex++ )
        {
            CMoving *pCarrier = pFur->HasMotion() ? dynamic_cast<CAnimated *>( apObjects[ nIndex ] ) : dynamic_cast<CMoving *>( apObjects[ nIndex ] );

            bFound = ( apObjects[ nIndex ] == pFur ) ? TRUE : FALSE;
            for ( int n = 0; pCarrier && ! bFound && n < pCarrier->GetObjectCount(); n++ )
                bFound = ( pCarrier->GetObject( n ) == pFur ) ? TRUE : FALSE;
            if ( pCarrier && bFound && pFur->HasMotion() && ! pCarrier->HasPivot() && ! pFur->PosePlays() )
                bRead = RayJson::Fail( "an animated object that carries fur with a motion needs a pivot" );
        }
        if ( bRead && ! bFound )
            bRead = RayJson::Fail( pFur->HasMotion() ? "fur with a motion must be one of the scene's objects, or in one of its animated objects"
                                                     : pFur->PosePlays()
                                                     ? "fur on a mesh whose pose has a \"play\" must be one of the scene's objects, or in a moving or animated one of them"
                                                     : "fur whose detail is \"auto\" must be one of the scene's objects, or in a moving or animated one of them" );
    }

    if ( ! bRead )
    {
        for ( size_t nIndex = 0; nIndex < apPrototypes.size(); nIndex++ )
            delete apPrototypes[ nIndex ];
        for ( size_t nIndex = 0; nIndex < apObjects.size(); nIndex++ )
            delete apObjects[ nIndex ];
        for ( size_t nIndex = 0; nIndex < apLights.size(); nIndex++ )
            delete apLights[ nIndex ];
        m_strLoadError = RayJson::GetError();
        RayJson::ClearError();
        return BAD_FILE;
    }

    m_oObjects.RemoveAll();
    m_oPrototypes.RemoveAll();
    m_oLights.RemoveAll();
    ForgetTree();
    m_oSettings = oSettings;
    m_oCamera = oCamera;
    m_oBackgroundColor = oBackground;
    m_pEnvironment = pEnvironment;
    m_pHaze = pHaze;
    m_apVolumes = apVolumes;
    for ( size_t nIndex = 0; nIndex < apPrototypes.size(); nIndex++ )
        m_oPrototypes.Add( apPrototypes[ nIndex ] );
    for ( size_t nIndex = 0; nIndex < apObjects.size(); nIndex++ )
        m_oObjects.Add( apObjects[ nIndex ] );
    ForgetTree();
    for ( size_t nIndex = 0; nIndex < apLights.size(); nIndex++ )
        AddLight( (CLight *)apLights[ nIndex ] );

        // Meshes cut, and fur grown, as fine as the camera sees them, which
        // cloths may fall on; they must be where FitMeshes and FitFur look.
    m_oCamera.SetFrame( m_oSettings.GetAnimation().nFrame, m_oSettings.GetAnimation().nShutter );
    if ( ! FitMeshes() || ! FitFur() )
        return BAD_FILE;

        // Cloths that weren't given baked, worked out in the scene's order
        // among its other objects (and the cloths before them).
    for ( size_t nCloth = 0; nCloth < apCloths.size(); nCloth++ )
    {
        std::string strError;

        if ( ! apCloths[ nCloth ]->Bake( this, strError ) )
        {
            m_strLoadError = "a cloth " + strError;
            return BAD_FILE;
        }
        ForgetTree();
    }
        // Animated objects and a keyed camera go where the scene's frame
        // has them.
    if ( ! ApplyFrame() )
        return BAD_FILE;
    m_strLoadError.clear();
    return 0;
}
