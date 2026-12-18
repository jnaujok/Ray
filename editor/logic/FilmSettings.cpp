#include "Globals.h"
#include "FilmSettings.h"

#include "FilmColorModel.h"
#include "SceneJson.h"

#include <memory>

namespace RayEditor
{
    const std::vector<SFilmSetting> &FilmSettings( void )
    {
        static const std::vector<SFilmSetting> s_aoSettings = {
            { "cyan", "Cyan", "Print layers", 0.0, 4.0, 1.0, "The print's cyan dye (from the red record), as a share of the stock's own" },
            { "magenta", "Magenta", "Print layers", 0.0, 4.0, 1.0, "The print's magenta dye (from the green record)" },
            { "yellow", "Yellow", "Print layers", 0.0, 4.0, 1.0, "The print's yellow dye (from the blue record)" },
            { "key", "Silver key", "Print layers", 0.0, 4.0, 1.0, "A dye-transfer print's silver key (Technicolor's): 0 lifts the shadows, more deepens them" },
            { "development", "Development", "Lab", 0.5, 2.0, 1.0, "Push (over 1) or pull (under 1) processing: a scale on the stock's contrast" },
            { "flash", "Pre-flash", "Lab", 0.0, 1.0, 0.0, "A faint even exposure before the picture, as a share of mid gray's: lifts the shadows" },
            { "printerRed", "Printer light red", "Lab", 0.0, 50.0, 25.0, "Print timing in points (25 neutral, 12 a stop): more prints the print cooler" },
            { "printerGreen", "Printer light green", "Lab", 0.0, 50.0, 25.0, "More prints the print more magenta" },
            { "printerBlue", "Printer light blue", "Lab", 0.0, 50.0, 25.0, "More prints the print warmer (yellower)" },
            { "bleachBypass", "Bleach bypass", "Lab", 0.0, 1.0, 0.0, "Silver left beside the dyes: dense blacks, more contrast, muted colors" },
            { "enr", "ENR", "Lab", 0.0, 1.0, 0.0, "Technicolor's partial bleach bypass: silver mostly in the shadows" },
            { "cross", "Cross-process", "Lab", 0.0, 1.0, 0.0, "A slide film developed as a negative: steep, yellow-green highlights, blue shadows" },
        };

        return s_aoSettings;
    }

    void FilmStocks( std::vector<std::string> &astrNames, std::vector<std::string> &astrDescriptions )
    {
        int                                 nCount = 0;
        const CFilmColorModel::SStock      *aoStocks = CFilmColorModel::GetStocks( nCount );

        astrNames.clear();
        astrDescriptions.clear();
        for ( int nIndex = 0; nIndex < nCount; nIndex++ )
        {
            astrNames.push_back( aoStocks[ nIndex ].strName );
            astrDescriptions.push_back( aoStocks[ nIndex ].strDescription );
        }
    }

    namespace
    {
        IASLib::CObjectNode *ParseCamera( const std::string &strCamera, std::unique_ptr<IASLib::CJsonNode> &pCamera, std::string &strError )
        {
            pCamera.reset( RayJson::Parse( strCamera ) );
            if ( ! pCamera || ! pCamera->isObject() )
            {
                strError = "the camera isn't a JSON object";
                return NULL;
            }
            return static_cast<IASLib::CObjectNode *>( pCamera.get() );
        }
    }

    bool ReadFilm( const std::string &strCamera, SFilm &oFilm, std::string &strError )
    {
        std::unique_ptr<IASLib::CJsonNode>  pCamera;
        IASLib::CObjectNode                *pObject = ParseCamera( strCamera, pCamera, strError );
        const std::vector<SFilmSetting>    &aoSettings = FilmSettings();
        CFilmColorModel                     oDefault;

        if ( ! pObject )
            return false;
        oFilm.bFilm = false;
        oFilm.strStock = oDefault.GetStock().strName;
        oFilm.anValues.clear();
        for ( const SFilmSetting &oSetting : aoSettings )
            oFilm.anValues.push_back( oSetting.nDefault );

        const IASLib::CJsonNode *pModel = pObject->get( "colorModel" );

        if ( ! pModel || ! pModel->isObject() )
            return true;

        const IASLib::CJsonNode *pType = pModel->get( "type" );
        const IASLib::CJsonNode *pStock = pModel->get( "stock" );

        if ( ! pType || ! pType->isTextual() || std::string( pType->asText().c_str() ) != "film" )
            return true;
        oFilm.bFilm = true;
        if ( pStock && pStock->isTextual() )
            oFilm.strStock = pStock->asText().c_str();
        for ( size_t nIndex = 0; nIndex < aoSettings.size(); nIndex++ )
        {
            const IASLib::CJsonNode *pValue = pModel->get( aoSettings[ nIndex ].strName );

            if ( pValue && pValue->isNumber() )
                oFilm.anValues[ nIndex ] = pValue->asDouble();
        }
        return true;
    }

    bool WriteFilm( const std::string &strCamera, const SFilm &oFilm, std::string &strOut, std::string &strError )
    {
        std::unique_ptr<IASLib::CJsonNode>  pCamera;
        IASLib::CObjectNode                *pObject = ParseCamera( strCamera, pCamera, strError );
        const std::vector<SFilmSetting>    &aoSettings = FilmSettings();

        if ( ! pObject )
            return false;
        if ( ! oFilm.bFilm )
        {
                // Back to the plain color model.
            const IASLib::CJsonNode *pModel = pObject->get( "colorModel" );
            const IASLib::CJsonNode *pType = pModel ? pModel->get( "type" ) : NULL;

            if ( pType && pType->isTextual() && std::string( pType->asText().c_str() ) == "film" )
                pObject->remove( "colorModel" );
            strOut = RayJson::Write( *pObject );
            return true;
        }

        const IASLib::CJsonNode *pOld = pObject->get( "colorModel" );
        const IASLib::CJsonNode *pOldType = ( pOld && pOld->isObject() ) ? pOld->get( "type" ) : NULL;
        IASLib::CObjectNode     *pModel;

        if ( pOldType && pOldType->isTextual() && std::string( pOldType->asText().c_str() ) == "film" )
            pModel = static_cast<IASLib::CObjectNode *>( const_cast<IASLib::CJsonNode *>( pOld ) );
        else
        {
            pModel = new IASLib::CObjectNode();
            pModel->put( "type", "film" );
            pObject->set( "colorModel", pModel );
        }
        pModel->put( "stock", oFilm.strStock );
        for ( size_t nIndex = 0; nIndex < aoSettings.size() && nIndex < oFilm.anValues.size(); nIndex++ )
        {
            if ( oFilm.anValues[ nIndex ] == aoSettings[ nIndex ].nDefault )
                pModel->remove( aoSettings[ nIndex ].strName );
            else
                pModel->put( aoSettings[ nIndex ].strName, oFilm.anValues[ nIndex ] );
        }

            // Check it as the tracer will read it.
        CFilmColorModel oCheck;

        RayJson::ClearError();
        if ( ! oCheck.FromJson( *pModel ) )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
            return false;
        }
        strOut = RayJson::Write( *pObject );
        return true;
    }
}
