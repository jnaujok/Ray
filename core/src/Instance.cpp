#include "Globals.h"

#include "Instance.h"
#include "SceneJson.h"

DYNAMIC_IMPLEMENTS( CInstance, "instance" );

CInstance::CInstance( void ) :
    m_nInstanceScale( 1.0 ),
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
    m_strOf = strOf;
    m_nInstanceScale = nScale;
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
    CopyOf( pSource, SPlace::Make( m_nInstanceScale, m_oInstanceRotation, m_oPosition ) );
}

void CInstance::ToJson( IASLib::CObjectNode &oNode )
{
    oNode.put( "of", m_strOf.c_str() );
    if ( m_nInstanceScale != 1.0 )
        RayJson::PutNumber( oNode, "scale", m_nInstanceScale );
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
         ! RayJson::GetNumber( oNode, "scale", m_nInstanceScale, FALSE ) ||
         ! RayJson::GetVector( oNode, "rotation", m_oInstanceRotation, FALSE ) ||
         ! RayJson::GetVector( oNode, "position", m_oPosition, FALSE ) )
        return FALSE;
    if ( m_strOf.empty() )
        return RayJson::Fail( "\"of\" must name a mesh" );
    if ( ! ( m_nInstanceScale > 0.0 ) )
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
