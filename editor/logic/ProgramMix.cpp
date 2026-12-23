/*************************************************************************
*   ProgramMix                                                           *
*                                                                        *
*   What kinds of things a scene is made of (see ProgramMix.h).          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"
#include "SceneJson.h"
#include "ProgramMix.h"

#include <memory>
#include <set>

namespace
{
        // Words longer than this are data (a file's contents, a formula).
    const size_t LONGEST_WORD = 40;

    void Gather( const IASLib::CJsonNode &oNode, const std::string &strPath, std::set<std::string> &astrFound )
    {
        if ( oNode.isObject() )
        {
            const IASLib::CObjectNode &oObject = static_cast<const IASLib::CObjectNode &>( oNode );

            astrFound.insert( strPath );
            for ( int nIndex = 0; nIndex < oObject.size(); nIndex++ )
            {
                const std::string &strKey = oObject.fieldNameString( nIndex );

                    // What an object is called is not what it is.
                if ( strKey != "name" )
                    Gather( *oObject.get( strKey ), strPath + "/" + strKey, astrFound );
            }
        }
        else if ( oNode.isArray() )
        {
            astrFound.insert( strPath );
            for ( int nIndex = 0; nIndex < oNode.size(); nIndex++ )
            {
                const IASLib::CJsonNode *pChild = oNode.get( nIndex );

                if ( pChild && ! pChild->isNumber() )
                    Gather( *pChild, strPath, astrFound );
            }
        }
        else if ( oNode.isNumber() )
            astrFound.insert( strPath + ( ( oNode.asDouble() == 0.0 ) ? "=0" : "=n" ) );
        else if ( oNode.isTextual() )
        {
            const std::string &strText = oNode.textString();

            astrFound.insert( strPath + "=" + ( ( strText.size() <= LONGEST_WORD ) ? strText : std::string( "..." ) ) );
        }
        else
            astrFound.insert( strPath + ( oNode.asBoolean() ? "=true" : "=false" ) );
    }
}

std::string RayEditor::ProgramMix( const std::string &strScene )
{
    std::unique_ptr<IASLib::CJsonNode>  pScene( RayJson::Parse( strScene ) );
    std::set<std::string>               astrFound;
    std::string                         strMix;

    if ( ! pScene )
    {
        RayJson::ClearError();
        return std::string();
    }
    Gather( *pScene, std::string(), astrFound );
    for ( const std::string &strFound : astrFound )
        strMix += strFound + "\n";
    return strMix;
}
