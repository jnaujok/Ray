/*************************************************************************
*   CAnimated                                                            *
*                                                                        *
*   Objects that follow keyframes. See Animated.h.                       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Animated.h"
#include "SceneJson.h"

#include "JSON/ArrayNode.h"
#include "JSON/ObjectNode.h"

#include <math.h>

DYNAMIC_IMPLEMENTS( CAnimated, "animated" )

namespace
{
    const int   DEFAULT_STEPS = 16;
    const int   MAXIMUM_STEPS = 1024;
}

CAnimated::CAnimated( void ) :
    m_nInterpolation( RayKeys::SMOOTH ),
    m_nFrame( 0.0 ),
    m_nShutter( 0.0 )
{
    m_nSteps = DEFAULT_STEPS;
}

CAnimated::~CAnimated( void )
{
}

int CAnimated::StepsToBuild( void ) const
{
    return ( m_nShutter > 0.0 ) ? m_nSteps : 1;
}

SPlacement CAnimated::PlacementAtFrame( FLT nFrame ) const
{
    RayKeys::CTrack oMoves( 3 );
    RayKeys::CTrack oTurns( 3 );

    for ( const SKey &oKey : m_aoKeys )
    {
        CVector oMove( oKey.oMove ), oTurn( oKey.oTurn );
        FLT     anMove[ 3 ] = { oMove.GetX(), oMove.GetY(), oMove.GetZ() };
        FLT     anTurn[ 3 ] = { oTurn.GetX(), oTurn.GetY(), oTurn.GetZ() };

        if ( oKey.bMove )
            oMoves.Add( oKey.nFrame, anMove, oKey.bEase );
        if ( oKey.bTurn )
            oTurns.Add( oKey.nFrame, anTurn, oKey.bEase );
    }

    FLT anMove[ 3 ], anTurn[ 3 ];

    oMoves.At( nFrame, m_nInterpolation, anMove );
    oTurns.At( nFrame, m_nInterpolation, anTurn );
    return SPlacement::Make( CVector( anTurn[ 0 ], anTurn[ 1 ], anTurn[ 2 ] ), m_oPivot,
                             CVector( anMove[ 0 ], anMove[ 1 ], anMove[ 2 ] ) );
}

SPlacement CAnimated::PlacementAt( FLT nTime ) const
{
    return PlacementAtFrame( m_nFrame + ( m_nShutter * nTime ) );
}

BOOL CAnimated::SetKeys( const std::vector<SKey> &aoKeys, RayKeys::EInterpolation nInterpolation, const CVector *pPivot, int nSteps )
{
    m_aoKeys = aoKeys;
    m_nInterpolation = nInterpolation;
    m_nSteps = nSteps;
    m_bPivotGiven = pPivot ? TRUE : FALSE;
    if ( pPivot )
        m_oPivot = *pPivot;
    if ( m_aoKeys.empty() )
        return RayJson::Fail( "an animated object needs keys" );
    return Build();
}

BOOL CAnimated::SetFrame( FLT nFrame, FLT nShutter )
{
    m_nFrame = nFrame;
    m_nShutter = ( nShutter > 0.0 ) ? nShutter : 0.0;
    return Build();
}

void CAnimated::ToJson( IASLib::CObjectNode &oNode )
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

    IASLib::CArrayNode *pKeys = oNode.putArray( "keys" );

    for ( const SKey &oKey : m_aoKeys )
    {
        IASLib::CObjectNode *pKey = pKeys->addObject();

        RayJson::PutNumber( *pKey, "frame", oKey.nFrame );
        if ( oKey.bMove )
            RayJson::PutVector( *pKey, "move", oKey.oMove );
        if ( oKey.bTurn )
            RayJson::PutVector( *pKey, "turn", oKey.oTurn );
        if ( oKey.bEase )
            RayJson::PutBool( *pKey, "ease", TRUE );
    }
    if ( m_nInterpolation != RayKeys::SMOOTH )
        oNode.put( "interpolation", RayKeys::InterpolationName( m_nInterpolation ) );
    if ( m_bPivotGiven )
        RayJson::PutVector( oNode, "pivot", m_oPivot );
    if ( m_nSteps != DEFAULT_STEPS )
        oNode.put( "steps", m_nSteps );
}

BOOL CAnimated::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "objects", "keys", "interpolation", "pivot", "steps", NULL };
    static const char *const astrKeyFields[] = { "frame", "move", "turn", "ease", NULL };
    CVector                  oPivot( 0.0, 0.0, 0.0 );
    int                      nSteps = DEFAULT_STEPS;
    std::string              strInterpolation = "smooth";
    RayKeys::EInterpolation  nInterpolation = RayKeys::SMOOTH;
    std::vector<SKey>        aoKeys;

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetVector( oNode, "pivot", oPivot, FALSE ) ||
         ! RayJson::GetInt( oNode, "steps", nSteps, 1, MAXIMUM_STEPS, FALSE ) ||
         ! RayJson::GetString( oNode, "interpolation", strInterpolation, FALSE ) )
        return FALSE;
    {
        RayJson::CWhere oWhere( "interpolation" );

        if ( ! RayKeys::ParseInterpolation( strInterpolation, nInterpolation ) )
            return FALSE;
    }

    const IASLib::CJsonNode *pKeys = RayJson::Field( oNode, "keys", TRUE );

    if ( pKeys == NULL )
        return FALSE;
    {
        RayJson::CWhere oWhere( "keys" );

        if ( ! pKeys->isArray() || pKeys->size() < 1 )
            return RayJson::Fail( "must be an array of keyframes" );
        for ( int nIndex = 0; nIndex < pKeys->size(); nIndex++ )
        {
            RayJson::CWhere          oElement( "", nIndex );
            const IASLib::CJsonNode &oKeyNode = *pKeys->get( nIndex );
            SKey                     oKey;

            if ( ! oKeyNode.isObject() )
                return RayJson::Fail( "a keyframe is an object" );
            if ( ! RayJson::OnlyFields( oKeyNode, astrKeyFields ) ||
                 ! RayJson::GetNumber( oKeyNode, "frame", oKey.nFrame, TRUE ) ||
                 ! RayJson::GetVector( oKeyNode, "move", oKey.oMove, FALSE ) ||
                 ! RayJson::GetVector( oKeyNode, "turn", oKey.oTurn, FALSE ) ||
                 ! RayJson::GetBool( oKeyNode, "ease", oKey.bEase, FALSE ) )
                return FALSE;
            oKey.bMove = oKeyNode.get( "move" ) ? TRUE : FALSE;
            oKey.bTurn = oKeyNode.get( "turn" ) ? TRUE : FALSE;
            if ( ! isfinite( (double)oKey.nFrame ) || ( ! aoKeys.empty() && ! ( oKey.nFrame > aoKeys.back().nFrame ) ) )
                return RayJson::Fail( "keyframes go in order of their frames, each after the last" );
            aoKeys.push_back( oKey );
        }
    }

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

            if ( pObject == NULL || dynamic_cast<CMoving *>( pObject ) )
            {
                delete pObject;
                for ( CObjects *pRead : apRead )
                    delete pRead;
                return pObject ? RayJson::Fail( "an animated object can't hold a moving or animated one" ) : FALSE;
            }
            apRead.push_back( pObject );
        }
    }

    Clear();
    for ( CObjects *pObject : m_apObjects )
        delete pObject;
    m_apObjects = apRead;

    const IASLib::CJsonNode *pPivot = oNode.get( "pivot" );

    return SetKeys( aoKeys, nInterpolation, pPivot ? &oPivot : NULL, nSteps );
}
