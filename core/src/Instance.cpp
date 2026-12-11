#include "Globals.h"

#include "Instance.h"
#include "SceneJson.h"
#include "Motion.h"

#include "JSON/ObjectNode.h"

DYNAMIC_IMPLEMENTS( CInstance, "instance" );

CInstance::CInstance( void ) :
    m_oInstanceScale( 1.0, 1.0, 1.0 ),
    m_oInstanceRotation( 0.0, 0.0, 0.0 ),
    m_oPosition( 0.0, 0.0, 0.0 )
{
    m_bOwnMaterials = FALSE;
}

CInstance::~CInstance( void )
{
}

void CInstance::Set( const std::string &strOf, FLT nScale, const CVector &oRotation, const CVector &oPosition )
{
    Set( strOf, CVector( nScale, nScale, nScale ), oRotation, oPosition );
}

void CInstance::Set( const std::string &strOf, const CVector &oScale, const CVector &oRotation, const CVector &oPosition )
{
    m_strOf = strOf;
    m_oInstanceScale = oScale;
    m_oInstanceRotation = oRotation;
    m_oPosition = oPosition;
}

void CInstance::Resolve( CMesh *pSource )
{
    if ( pSource == NULL || pSource == this || dynamic_cast<CInstance *>( pSource ) )
    {
        ForgetGeometry();
        return;
    }
    CopyOf( pSource, SPlace::Make( m_oInstanceScale, m_oInstanceRotation, m_oPosition ) );
}

void CInstance::ToJson( IASLib::CObjectNode &oNode )
{
    oNode.put( "of", m_strOf.c_str() );
    FLT nX = m_oInstanceScale.GetX();
    FLT nY = m_oInstanceScale.GetY();
    FLT nZ = m_oInstanceScale.GetZ();

    if ( nX != nY || nY != nZ )
        RayJson::PutVector( oNode, "scale", m_oInstanceScale );
    else if ( nX != 1.0 )
        RayJson::PutNumber( oNode, "scale", nX );
    if ( m_oInstanceRotation.Magnitude() != 0.0 )
        RayJson::PutVector( oNode, "rotation", m_oInstanceRotation );
    RayJson::PutVector( oNode, "position", m_oPosition );
    if ( m_bOwnMaterials )
    {
        m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
        BumpToJson( oNode );
    }
}

BOOL CInstance::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "of", "scale", "rotation", "position", "materials", "bump", NULL };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetString( oNode, "of", m_strOf, TRUE ) ||
         ! RayJson::GetVector( oNode, "rotation", m_oInstanceRotation, FALSE ) ||
         ! RayJson::GetVector( oNode, "position", m_oPosition, FALSE ) )
        return FALSE;
    if ( m_strOf.empty() )
        return RayJson::Fail( "\"of\" must name a mesh" );
    if ( const IASLib::CJsonNode *pScale = oNode.get( "scale" ) )
    {
        RayJson::CWhere oWhere( "scale" );

        if ( pScale->isNumber() )
        {
            FLT nScale = (FLT)pScale->doubleValue();

            m_oInstanceScale.Set( nScale, nScale, nScale );
        }
        else if ( ! RayJson::ToVector( *pScale, m_oInstanceScale ) )
            return RayJson::Fail( "must be a number, or [x, y, z]" );
    }
    if ( ! ( m_oInstanceScale.GetX() > 0.0 ) || ! ( m_oInstanceScale.GetY() > 0.0 ) || ! ( m_oInstanceScale.GetZ() > 0.0 ) )
        return RayJson::Fail( "\"scale\" must be more than 0" );
    if ( oNode.get( "bump" ) && ! oNode.get( "materials" ) )
        return RayJson::Fail( "an instance's \"bump\" goes with \"materials\" of its own" );
    if ( oNode.get( "materials" ) )
    {
        if ( ! m_oMaterials.FromJson( oNode, "materials" ) || ! BumpFromJson( oNode ) )
            return FALSE;
        m_bOwnMaterials = TRUE;
    }
    return TRUE;
}

BOOL CInstance::Place( const SPlacement &oPlace )
{
    if ( ! m_pPlace || m_pFaceSource == NULL )
        return FALSE;

        // A point of the geometry goes to Turn( Scale( p ) ) + Move, and
        // then oPlace turns it about its pivot and moves it: the turns
        // multiply, and the move is where oPlace takes the old one.
    SPlace oNew( *m_pPlace );

    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
        {
            FLT nSum = 0.0;

            for ( int nK = 0; nK < 3; nK++ )
                nSum += oPlace.anTurn[ nRow ][ nK ] * m_pPlace->anTurn[ nK ][ nColumn ];
            oNew.anTurn[ nRow ][ nColumn ] = nSum;
        }
    }
    oNew.oMove = oPlace.Point( m_pPlace->oMove );
    CopyOf( m_pFaceSource, oNew );
    return TRUE;
}

CInstance *CInstance::PlacedCopy( CMesh *pFrom, const SPlacement &oPlace )
{
    CInstance *pFromInstance = dynamic_cast<CInstance *>( pFrom );
    CInstance *pCopy = NULL;

    if ( pFromInstance )
    {
        if ( pFromInstance->GetSource() == NULL )
            return NULL;

            // Its own settings and materials, by writing it and reading it
            // back, then the same mesh.
        IASLib::CObjectNode oNode;

        oNode.put( "type", "instance" );
        pFromInstance->ToJson( oNode );
        pCopy = dynamic_cast<CInstance *>( CObjects::ReadJson( oNode, FALSE ) );
        if ( pCopy == NULL )
            return NULL;
        pCopy->Resolve( pFromInstance->m_pFaceSource );
    }
    else
    {
        pCopy = new CInstance;
        pCopy->m_strOf = pFrom->GetName();
        pCopy->Resolve( pFrom );
    }
    if ( ! pCopy->Place( oPlace ) )
    {
        delete pCopy;
        return NULL;
    }
    return pCopy;
}
