/*************************************************************************
*   CMoving                                                              *
*                                                                        *
*   Objects that move while the shutter is open. See Moving.h, and       *
*   RayMotion and SPlacement (Motion.h), which live here too.            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Moving.h"
#include "Fur.h"
#include "Motion.h"
#include "LocalShape.h"
#include "SceneJson.h"
#include "Instance.h"

#include <algorithm>
#include <math.h>
#include <string>

DYNAMIC_IMPLEMENTS( CMoving, "moving" )

namespace
{
    thread_local FLT    s_nTime = 0.0;

        // The most steps a moving object may be copied into.
    const int           MAXIMUM_STEPS = 1024;
}

FLT RayMotion::Time( void )
{
    return s_nTime;
}

void RayMotion::SetTime( FLT nTime )
{
    s_nTime = nTime;
}

SPlacement::SPlacement( void )
{
    for ( int i = 0; i < 3; i++ )
    {
        for ( int j = 0; j < 3; j++ )
            anTurn[ i ][ j ] = ( i == j ) ? 1.0 : 0.0;
    }
}

SPlacement SPlacement::Make( const CVector &oTurnDegrees, const CVector &oPivot, const CVector &oMove )
{
    SPlacement  oPlace;
    CVector     oTurn( oTurnDegrees );
    FLT         nToRadians = PI / 180.0;

        // Each column is where an axis goes.
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        FLT anAxis[ 3 ] = { 0.0, 0.0, 0.0 };

        anAxis[ nAxis ] = 1.0;
        CLocalShape::RotateXYZ( anAxis, oTurn.GetX() * nToRadians, oTurn.GetY() * nToRadians, oTurn.GetZ() * nToRadians );
        for ( int nRow = 0; nRow < 3; nRow++ )
            oPlace.anTurn[ nRow ][ nAxis ] = anAxis[ nRow ];
    }
    oPlace.oPivot = oPivot;
    oPlace.oMove = oMove;
    return oPlace;
}

CVector SPlacement::Direction( const CVector &oDirection ) const
{
    CVector oIn( oDirection );
    FLT     anIn[ 3 ] = { oIn.GetX(), oIn.GetY(), oIn.GetZ() };
    FLT     anOut[ 3 ];

    for ( int nRow = 0; nRow < 3; nRow++ )
        anOut[ nRow ] = ( anTurn[ nRow ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ nRow ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ nRow ][ 2 ] * anIn[ 2 ] );
    return CVector( anOut[ 0 ], anOut[ 1 ], anOut[ 2 ] );
}

CVector SPlacement::Point( const CVector &oPoint ) const
{
    CVector oIn( oPoint );
    CVector oPivot( this->oPivot );
    CVector oMove( this->oMove );

    if ( ! Turns() )
        return CVector( oIn.GetX() + oMove.GetX(), oIn.GetY() + oMove.GetY(), oIn.GetZ() + oMove.GetZ() );

    CVector oTurned( Direction( CVector( oIn.GetX() - oPivot.GetX(), oIn.GetY() - oPivot.GetY(), oIn.GetZ() - oPivot.GetZ() ) ) );

    return CVector( oTurned.GetX() + oPivot.GetX() + oMove.GetX(), oTurned.GetY() + oPivot.GetY() + oMove.GetY(),
                    oTurned.GetZ() + oPivot.GetZ() + oMove.GetZ() );
}

CVector SPlacement::Unpoint( const CVector &oPoint ) const
{
    CVector oIn( oPoint );
    CVector oPivot( this->oPivot );
    CVector oMove( this->oMove );
    FLT     anOff[ 3 ] = { oIn.GetX() - oMove.GetX() - oPivot.GetX(), oIn.GetY() - oMove.GetY() - oPivot.GetY(),
                           oIn.GetZ() - oMove.GetZ() - oPivot.GetZ() };
    FLT     anOut[ 3 ];

        // The turn's inverse is its transpose.
    for ( int nRow = 0; nRow < 3; nRow++ )
        anOut[ nRow ] = ( anTurn[ 0 ][ nRow ] * anOff[ 0 ] ) + ( anTurn[ 1 ][ nRow ] * anOff[ 1 ] ) + ( anTurn[ 2 ][ nRow ] * anOff[ 2 ] );
    return CVector( anOut[ 0 ] + oPivot.GetX(), anOut[ 1 ] + oPivot.GetY(), anOut[ 2 ] + oPivot.GetZ() );
}

BOOL SPlacement::Turns( void ) const
{
    for ( int i = 0; i < 3; i++ )
    {
        for ( int j = 0; j < 3; j++ )
        {
            if ( anTurn[ i ][ j ] != ( ( i == j ) ? 1.0 : 0.0 ) )
                return TRUE;
        }
    }
    return FALSE;
}

CMoving::CMoving( void ) :
    m_oMove( 0.0, 0.0, 0.0 ),
    m_oTurn( 0.0, 0.0, 0.0 ),
    m_oPivot( 0.0, 0.0, 0.0 ),
    m_bPivotGiven( FALSE ),
    m_nSteps( 32 ),
    m_bHasBounds( FALSE )
{
}

CMoving::~CMoving( void )
{
    Clear();
    for ( CObjects *pObject : m_apObjects )
        delete pObject;
}

void CMoving::Clear( void )
{
    for ( std::vector<CObjects *> &apStep : m_aapSteps )
    {
        for ( CObjects *pObject : apStep )
            delete pObject;
    }
    m_aapSteps.clear();
    m_bHasBounds = FALSE;
}

BOOL CMoving::SetMotion( const CVector &oMove, const CVector &oTurn, int nSteps, const CVector *pPivot )
{
    m_oMove = oMove;
    m_oTurn = oTurn;
    m_nSteps = nSteps;
    m_bPivotGiven = pPivot ? TRUE : FALSE;
    if ( pPivot )
        m_oPivot = *pPivot;
    return Build();
}

int CMoving::StepAt( FLT nTime ) const
{
    int nStep = (int)floor( (double)nTime * (double)m_nSteps );

    return ( nStep < 0 ) ? 0 : ( nStep >= m_nSteps ) ? m_nSteps - 1 : nStep;
}

BOOL CMoving::Build( void )
{
    Clear();
    if ( m_apObjects.empty() )
        return RayJson::Fail( "a moving object needs objects" );
    if ( m_nSteps < 1 || m_nSteps > MAXIMUM_STEPS )
        return RayJson::Fail( "steps must be from 1 to 1024" );

        // The pivot, unless given: the middle of the box around the objects.
    if ( ! m_bPivotGiven )
    {
        BOOL    bAny = FALSE;
        CVector oLow, oHigh;

        for ( CObjects *pObject : m_apObjects )
        {
            CVector oMinimum, oMaximum;

            CMesh  *pMesh = dynamic_cast<CMesh *>( pObject );

            CFur   *pFur = dynamic_cast<CFur *>( pObject );

            if ( ! ( pMesh ? pMesh->GetPivotBounds( oMinimum, oMaximum ) : pFur ? pFur->GetPivotBounds( oMinimum, oMaximum ) :
                     pObject->GetBounds( oMinimum, oMaximum ) ) )
                continue;
            if ( ! bAny )
            {
                oLow = oMinimum;
                oHigh = oMaximum;
                bAny = TRUE;
                continue;
            }
            oLow.Set( (std::min)( oLow.GetX(), oMinimum.GetX() ), (std::min)( oLow.GetY(), oMinimum.GetY() ),
                      (std::min)( oLow.GetZ(), oMinimum.GetZ() ) );
            oHigh.Set( (std::max)( oHigh.GetX(), oMaximum.GetX() ), (std::max)( oHigh.GetY(), oMaximum.GetY() ),
                       (std::max)( oHigh.GetZ(), oMaximum.GetZ() ) );
        }
        m_oPivot = bAny ? CVector( ( oLow.GetX() + oHigh.GetX() ) * 0.5, ( oLow.GetY() + oHigh.GetY() ) * 0.5,
                                   ( oLow.GetZ() + oHigh.GetZ() ) * 0.5 )
                        : CVector( 0.0, 0.0, 0.0 );
    }

    int nSteps = StepsToBuild();

    m_aapSteps.resize( (size_t)nSteps );
    m_bHasBounds = TRUE;

    BOOL bFirstBounds = TRUE;

    for ( int nStep = 0; nStep < nSteps; nStep++ )
    {
            // Where the objects are at the middle of the step's time.
        FLT         nTime = ( (FLT)nStep + 0.5 ) / (FLT)nSteps;
        SPlacement  oPlace( PlacementAt( nTime ) );

        for ( size_t nIndex = 0; nIndex < m_apObjects.size(); nIndex++ )
        {
            BOOL      bPending = FALSE;
            CObjects *pCopy = PlacedCopy( m_apObjects[ nIndex ], oPlace, (int)nIndex, bPending );

            if ( pCopy == NULL )
            {
                if ( ! bPending )
                    return FALSE;
                continue;       // an instance whose mesh the scene hasn't found yet
            }
            m_aapSteps[ (size_t)nStep ].push_back( pCopy );

            CVector oMinimum, oMaximum;

            if ( ! pCopy->GetBounds( oMinimum, oMaximum ) )
                m_bHasBounds = FALSE;
            else if ( bFirstBounds )
            {
                m_oMinimum = oMinimum;
                m_oMaximum = oMaximum;
                bFirstBounds = FALSE;
            }
            else
            {
                m_oMinimum.Set( (std::min)( m_oMinimum.GetX(), oMinimum.GetX() ), (std::min)( m_oMinimum.GetY(), oMinimum.GetY() ),
                                (std::min)( m_oMinimum.GetZ(), oMinimum.GetZ() ) );
                m_oMaximum.Set( (std::max)( m_oMaximum.GetX(), oMaximum.GetX() ), (std::max)( m_oMaximum.GetY(), oMaximum.GetY() ),
                                (std::max)( m_oMaximum.GetZ(), oMaximum.GetZ() ) );
            }
        }
    }
        // Nothing placed (every object an instance not found yet): no box.
    if ( bFirstBounds )
    {
        m_oMinimum = m_oMaximum = CVector( 0.0, 0.0, 0.0 );
    }
    return TRUE;
}

SPlacement CMoving::PlacementAt( FLT nTime ) const
{
    CVector oTurn( m_oTurn );
    CVector oMove( m_oMove );

    return SPlacement::Make( oTurn * nTime, m_oPivot, oMove * nTime );
}

CObjects *CMoving::PlacedCopy( CObjects *pObject, const SPlacement &oPlace, int nIndex, BOOL &bPending )
{
    bPending = FALSE;
    RayJson::CWhere oWhere( "objects" );
    RayJson::CWhere oElement( "", nIndex );
    LPCSTR          strType = g_pDynamicList->JsonTypeOf( pObject->ClassType() );

        // A mesh (or an instance of one) moves as an instance, sharing its
        // geometry.
    if ( CMesh *pMesh = dynamic_cast<CMesh *>( pObject ) )
    {
        CInstance *pInstance = dynamic_cast<CInstance *>( pObject );

        if ( pInstance && pInstance->GetSource() == NULL )
        {
            bPending = TRUE;
            return NULL;
        }

        CInstance *pCopy = CInstance::PlacedCopy( pMesh, oPlace );

        if ( pCopy == NULL )
            RayJson::Fail( "this mesh can't move" );
        return pCopy;
    }

        // A copy, made by writing the object and reading it back (but fur
        // has the same hairs, not grown again). It carries its files, such as
        // a texture's picture: at a later frame the scene's own folder or
        // archive is no longer there to read them from.
    CFur::CKeep         oKeep;
    CFur::CSharing      oSharing( dynamic_cast<CFur *>( pObject ) );
    IASLib::CObjectNode oNode;
    RayJson::SDataSet   oData;

    oNode.put( "type", strType ? strType : pObject->ClassType() );
    {
        RayJson::CDataCollector oCollect( oData );
        RayJson::CEmbedData     oEmbed;

        pObject->ToJson( oNode );
    }

    RayJson::CDataSource    oSource( oData );
    CObjects               *pCopy = CObjects::ReadJson( oNode, FALSE );

    if ( pCopy == NULL )
        return NULL;
    if ( ! pCopy->Place( oPlace ) )
    {
        delete pCopy;
        RayJson::Fail( std::string( "a \"" ) + ( strType ? strType : pObject->ClassType() ) + "\" can't move (lights can't yet)" );
        return NULL;
    }
    return pCopy;
}

BOOL CMoving::ResolveInstances( const std::map<std::string, CMesh *> &oMeshes, BOOL bStrict )
{
    BOOL bAny = FALSE;

    for ( size_t nIndex = 0; nIndex < m_apObjects.size(); nIndex++ )
    {
        CInstance *pInstance = dynamic_cast<CInstance *>( m_apObjects[ nIndex ] );

        if ( pInstance == NULL )
            continue;
        bAny = TRUE;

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
    return bAny ? Build() : TRUE;
}

std::vector<CObjects *> &CMoving::Now( void )
{
    if ( m_aapSteps.size() == 1 )
        return m_aapSteps[ 0 ];

    int nStep = (int)floor( (double)RayMotion::Time() * (double)m_aapSteps.size() );

    nStep = ( nStep < 0 ) ? 0 : ( nStep >= (int)m_aapSteps.size() ) ? (int)m_aapSteps.size() - 1 : nStep;
    return m_aapSteps[ (size_t)nStep ];
}

CObjects *CMoving::ShadedCopy( void ) const
{
    const CRay     *pRay = CRay::Shading();
    const SRayHit  *pHit = pRay ? pRay->HitOf( this ) : NULL;

    return pHit ? pHit->pPart : NULL;
}

CObjects *CMoving::Current( void )
{
    CObjects *pShaded = ShadedCopy();

    if ( pShaded )
        return pShaded;
    if ( m_aapSteps.empty() || m_aapSteps[ 0 ].empty() )
        return NULL;
    return Now().empty() ? NULL : Now()[ 0 ];
}

void CMoving::ToJson( IASLib::CObjectNode &oNode )
{
    IASLib::CArrayNode *pObjects = oNode.putArray( "objects" );

    for ( CObjects *pObject : m_apObjects )
    {
        IASLib::CObjectNode    *pNode = pObjects->addObject();
        LPCSTR                  strType = g_pDynamicList->JsonTypeOf( pObject->ClassType() );

        pNode->put( "type", strType ? strType : pObject->ClassType() );
        if ( ! pObject->GetName().empty() )
            pNode->put( "name", pObject->GetName().c_str() );
        pObject->ToJson( *pNode );
    }
    if ( m_oMove.GetX() != 0.0 || m_oMove.GetY() != 0.0 || m_oMove.GetZ() != 0.0 )
        RayJson::PutVector( oNode, "move", m_oMove );
    if ( m_oTurn.GetX() != 0.0 || m_oTurn.GetY() != 0.0 || m_oTurn.GetZ() != 0.0 )
        RayJson::PutVector( oNode, "turn", m_oTurn );
    if ( m_bPivotGiven )
        RayJson::PutVector( oNode, "pivot", m_oPivot );
    if ( m_nSteps != 32 )
        oNode.put( "steps", m_nSteps );
}

BOOL CMoving::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "objects", "move", "turn", "pivot", "steps", NULL };
    CVector oMove( 0.0, 0.0, 0.0 );
    CVector oTurn( 0.0, 0.0, 0.0 );
    CVector oPivot( 0.0, 0.0, 0.0 );
    int     nSteps = 32;

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetVector( oNode, "move", oMove, FALSE ) ||
         ! RayJson::GetVector( oNode, "turn", oTurn, FALSE ) ||
         ! RayJson::GetVector( oNode, "pivot", oPivot, FALSE ) ||
         ! RayJson::GetInt( oNode, "steps", nSteps, 1, MAXIMUM_STEPS, FALSE ) )
        return FALSE;

    const IASLib::CJsonNode *pArray = RayJson::Field( oNode, "objects", TRUE );

    if ( pArray == NULL )
        return FALSE;

    std::vector<CObjects *> apRead;

    {
        RayJson::CWhere oWhere( "objects" );

        if ( ! pArray->isArray() || pArray->size() < 1 )
            return RayJson::Fail( "must be an array of objects" );
        for ( int nIndex = 0; nIndex < pArray->size(); nIndex++ )
        {
            RayJson::CWhere oElement( "", nIndex );
            CObjects       *pObject = CObjects::ReadJson( *pArray->get( nIndex ), FALSE );

            if ( pObject == NULL )
            {
                for ( CObjects *pRead : apRead )
                    delete pRead;
                return FALSE;
            }
            apRead.push_back( pObject );
        }
    }

    Clear();
    for ( CObjects *pObject : m_apObjects )
        delete pObject;
    m_apObjects = apRead;

    const IASLib::CJsonNode *pPivot = oNode.get( "pivot" );

    return SetMotion( oMove, oTurn, nSteps, pPivot ? &oPivot : NULL );
}

BOOL CMoving::Intersect( CRay &oRay, CVector &oIntersect )
{
    return Intersect( oRay, oIntersect, NULL );
}

BOOL CMoving::Intersect( CRay &oRay, CVector &oIntersect, CObjects *pIgnore )
{
    BOOL bHit = FALSE;

        // Each hit shortens the ray, so the last object hit is the closest
        // (and of two at the same distance, the first). The copies record
        // their own hits on the ray as they go.
    CObjects *pHit = NULL;

    for ( CObjects *pObject : Now() )
    {
        if ( pObject->Intersect( oRay, oIntersect, pIgnore ) )
        {
            pHit = pObject;
            bHit = TRUE;
        }
    }
    if ( bHit )
    {
        SRayHit oRecord = { this, pHit, NULL, -1, FALSE, { 0.0, 0.0, 0.0, 0.0, 0.0 } };

        oRay.RecordHit( oRecord );
    }
    return bHit;
}

BOOL CMoving::Occludes( CRay &oRay, CObjects *pIgnore )
{
    for ( CObjects *pObject : Now() )
    {
        if ( pObject->Occludes( oRay, pIgnore ) )
            return TRUE;
    }
    return FALSE;
}

BOOL CMoving::GetBounds( CVector &oMinimum, CVector &oMaximum )
{
    if ( ! m_bHasBounds )
        return FALSE;
    oMinimum = m_oMinimum;
    oMaximum = m_oMaximum;
    return TRUE;
}

BOOL CMoving::SurfaceCoords( CVector &oPoint, FLT &nU, FLT &nV )
{
    CObjects *pObject = Current();

    if ( pObject == NULL )
    {
        nU = nV = 0.0;
        return FALSE;
    }
    return pObject->SurfaceCoords( oPoint, nU, nV );
}

BOOL CMoving::SurfaceColor( CVector &oPoint, CColor &oColor )
{
    CObjects *pObject = Current();

    return pObject ? pObject->SurfaceColor( oPoint, oColor ) : FALSE;
}

BOOL CMoving::SurfaceImage( CVector &oPoint, int nMap, CColor &oColor )
{
    CObjects *pObject = Current();

    return pObject ? pObject->SurfaceImage( oPoint, nMap, oColor ) : FALSE;
}

CVector CMoving::TextureSpace( const CVector &oPoint ) const
{
    CObjects *pShaded = ShadedCopy();

    return pShaded ? pShaded->TextureSpace( oPoint ) : CObjects::TextureSpace( oPoint );
}

BOOL CMoving::SurfaceNormal( CVector &oPoint, CVector &oNormal )
{
    CObjects *pObject = Current();

    return pObject ? pObject->SurfaceNormal( oPoint, oNormal ) : FALSE;
}

CObjects *CMoving::HitPart( CRay &oRay, BOOL &bFlip, int &nFace )
{
    const SRayHit *pHit = oRay.HitOf( this );

    if ( pHit && pHit->pPart )
        return pHit->pPart->HitPart( oRay, bFlip, nFace );
    bFlip = FALSE;
    nFace = -1;
    return this;
}

BOOL CMoving::IsClosed( void )
{
    for ( CObjects *pObject : m_apObjects )
    {
        if ( ! pObject->IsClosed() )
            return FALSE;
    }
    return TRUE;
}

int CMoving::MeshFaceOf( const CObjects *pMesh ) const
{
    CObjects *pShaded = ShadedCopy();

    return pShaded ? pShaded->MeshFaceOf( pMesh ) : -1;
}

BOOL CMoving::SameSurface( const CObjects *pOther ) const
{
    if ( pOther == this )
        return TRUE;
    CObjects *pShaded = ShadedCopy();

    return pShaded ? pShaded->SameSurface( pOther ) : FALSE;
}

CColor CMoving::Shade( CScene &oScene, CRay &oRay, CVector &oIntersect )
{
        // The copy hit (recorded on the ray) shades itself, where it is.
    const SRayHit  *pHit = oRay.HitOf( this );
    CObjects       *pObject = pHit ? pHit->pPart : NULL;

    if ( pObject == NULL )
        return CColor( 0, 0, 0 );
    return pObject->Shade( oScene, oRay, oIntersect );
}

BOOL CMoving::Place( const SPlacement &oPlace )
{
        // A moving object inside another: every step's copies move along.
    BOOL bFirst = TRUE;

    m_bHasBounds = TRUE;
    for ( std::vector<CObjects *> &apStep : m_aapSteps )
    {
        for ( CObjects *pObject : apStep )
        {
            CVector oMinimum, oMaximum;

            if ( ! pObject->Place( oPlace ) )
                return FALSE;
            if ( ! pObject->GetBounds( oMinimum, oMaximum ) )
                m_bHasBounds = FALSE;
            else if ( bFirst )
            {
                m_oMinimum = oMinimum;
                m_oMaximum = oMaximum;
                bFirst = FALSE;
            }
            else
            {
                m_oMinimum.Set( (std::min)( m_oMinimum.GetX(), oMinimum.GetX() ), (std::min)( m_oMinimum.GetY(), oMinimum.GetY() ),
                                (std::min)( m_oMinimum.GetZ(), oMinimum.GetZ() ) );
                m_oMaximum.Set( (std::max)( m_oMaximum.GetX(), oMaximum.GetX() ), (std::max)( m_oMaximum.GetY(), oMaximum.GetY() ),
                                (std::max)( m_oMaximum.GetZ(), oMaximum.GetZ() ) );
            }
        }
    }
    return TRUE;
}

void CMoving::PrepareToTrace( void )
{
        // Meshes' copies share their geometry and wear their materials.
    for ( CObjects *pObject : m_apObjects )
    {
        if ( dynamic_cast<CMesh *>( pObject ) && dynamic_cast<CInstance *>( pObject ) == NULL )
            pObject->PrepareToTrace();
    }
    for ( std::vector<CObjects *> &apStep : m_aapSteps )
    {
        for ( CObjects *pObject : apStep )
            pObject->PrepareToTrace();
    }
}
