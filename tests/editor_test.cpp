/*************************************************************************
*   editor_test                                                          *
*                                                                        *
*   Checks the scene editor's logic, which needs no display: editing a   *
*   scene's parts as JSON with undo and redo, the new-object templates,  *
*   tessellation for the shaded view, the view's camera math against the *
*   tracer's own camera, picking, model import, saving, the progressive  *
*   render, and the in-memory image file it renders into.                *
*                                                                        *
*       editor_test <scenes directory> <scratch directory>               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"
#include "EditorDocument.h"
#include "FilmSettings.h"
#include "ProgramMix.h"
#include "RenderJob.h"
#include "RenderBackend.h"
#include "Tessellator.h"
#include "ViewCamera.h"

#include "Camera.h"
#include "Color.h"
#include "ImageFile.h"
#include "Mesh.h"
#include "Scene.h"
#include "SceneJson.h"

#include <chrono>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

using namespace RayEditor;

static int  g_nFailures = 0;
static int  g_nChecks = 0;

#define CHECK( x )  do { g_nChecks++; if ( ! ( x ) ) { g_nFailures++; printf( "FAILED: %s (line %d)\n", #x, __LINE__ ); } } while ( 0 )

static int CountParts( CEditorDocument &oDoc, const char *strPrefix )
{
    int n = 0;

    for ( const SPart &oPart : oDoc.Parts() )
    {
        if ( oPart.strPart.compare( 0, strlen( strPrefix ), strPrefix ) == 0 )
            n++;
    }
    return n;
}

static void TestDocument( void )
{
    CEditorDocument oDoc;
    std::string     strError, strPart;

        // A new scene: settings, camera, a floor, a ball and a light.
    CHECK( oDoc.Scene().GetObjectCount() == 2 );
    CHECK( oDoc.Scene().GetLightCount() == 1 );
    CHECK( CountParts( oDoc, "objects/" ) == 2 );
    CHECK( oDoc.Parts().size() == 5 );
    CHECK( oDoc.Parts()[ 2 ].strType == "plane" );
    CHECK( oDoc.Parts()[ 3 ].astrMaterials.size() == 3 );
    CHECK( ! oDoc.IsDirty() && ! oDoc.CanUndo() );

        // Every template is a part the scene accepts.
    for ( const std::string &strType : CEditorDocument::ObjectTypes() )
    {
        std::string strList, strText = CEditorDocument::NewPartJson( strType, strList );

        CHECK( strList == "objects" );
        CHECK( oDoc.Add( strList, strText, strPart, strError ) );
        if ( ! strError.empty() )
            printf( "  %s: %s\n", strType.c_str(), strError.c_str() );
        strError.clear();
    }
    for ( const std::string &strType : CEditorDocument::LightTypes() )
    {
        std::string strList, strText = CEditorDocument::NewPartJson( strType, strList );

        CHECK( strList == "lights" );
        CHECK( oDoc.Add( strList, strText, strPart, strError ) );
        if ( ! strError.empty() )
            printf( "  %s: %s\n", strType.c_str(), strError.c_str() );
        strError.clear();
    }
    CHECK( oDoc.Scene().GetObjectCount() == 2 + (int)CEditorDocument::ObjectTypes().size() );
    CHECK( oDoc.Scene().GetLightCount() == 1 + (int)CEditorDocument::LightTypes().size() );
    CHECK( strPart == "lights/" + std::to_string( oDoc.Scene().GetLightCount() - 1 ) );
    CHECK( oDoc.IsDirty() && oDoc.CanUndo() );

        // A bad edit is refused, says why, and changes nothing.
    unsigned    nRevision = oDoc.Revision();
    std::string strBefore = oDoc.PartJson( "objects/1" );

    CHECK( ! oDoc.SetPart( "objects/1", "{ \"type\": \"sphere\", \"center\": [0, 1, 0], \"radius\": 1, \"colour\": [1, 0, 0] }", strError ) );
    CHECK( ! strError.empty() );
    CHECK( oDoc.Revision() == nRevision );
    CHECK( oDoc.PartJson( "objects/1" ) == strBefore );
    CHECK( ! oDoc.SetPart( "objects/1", "{ not json", strError ) );

        // A good edit takes, and undo and redo walk it back and forth.
    std::string strText = strBefore;
    size_t      nAt = strText.find( "\"radius\": 1.0" );

    CHECK( nAt != std::string::npos );
    strText.replace( nAt, 13, "\"radius\": 2.5" );
    CHECK( oDoc.SetPart( "objects/1", strText, strError ) );
    CHECK( oDoc.PartJson( "objects/1" ).find( "\"radius\": 2.5" ) != std::string::npos );
    CHECK( oDoc.Undo() );
    CHECK( oDoc.PartJson( "objects/1" ) == strBefore );
    CHECK( oDoc.CanRedo() );
    CHECK( oDoc.Redo() );
    CHECK( oDoc.PartJson( "objects/1" ).find( "\"radius\": 2.5" ) != std::string::npos );

        // Duplicate and delete.
    int nObjects = oDoc.Scene().GetObjectCount();

    CHECK( oDoc.Duplicate( "objects/1", strPart, strError ) );
    CHECK( oDoc.Scene().GetObjectCount() == nObjects + 1 );
    CHECK( oDoc.PartJson( strPart ) == oDoc.PartJson( "objects/1" ) );
    CHECK( oDoc.Delete( strPart, strError ) );
    CHECK( oDoc.Scene().GetObjectCount() == nObjects );
    CHECK( ! oDoc.Delete( "camera", strError ) );
    CHECK( oDoc.Undo() );
    CHECK( oDoc.Scene().GetObjectCount() == nObjects + 1 );

        // Undo all the way back to the new scene.
    while ( oDoc.CanUndo() )
        CHECK( oDoc.Undo() );
    CHECK( oDoc.Scene().GetObjectCount() == 2 && oDoc.Scene().GetLightCount() == 1 );
    CHECK( ! oDoc.Undo() );

    std::string strList;

    CHECK( CEditorDocument::NewPartJson( "teapot", strList ).empty() && strList.empty() );
}

static void TestFiles( const std::string &strScenes, const std::string &strScratch )
{
    CEditorDocument oDoc;
    std::string     strError, strPart;

        // A model file imports as a mesh with faces.
    CHECK( oDoc.ImportModel( strScenes + "/models/ring.obj", strPart, strError ) );
    if ( ! strError.empty() )
        printf( "  import: %s\n", strError.c_str() );

    CMesh *pMesh = dynamic_cast<CMesh *>( oDoc.Scene().GetObjectAt( oDoc.Scene().GetObjectCount() - 1 ) );

    CHECK( pMesh != NULL && pMesh->GetFaceCount() > 0 );
    CHECK( ! oDoc.ImportModel( strScenes + "/models/no_such_model.stl", strPart, strError ) );

        // Saved as an archive and as JSON, it reads back the same.
    std::string strArchive = strScratch + "/editor_test_scene.ray";
    std::string strJson = strScratch + "/editor_test_scene.json";

    CHECK( oDoc.Save( strArchive, strError ) );
    CHECK( ! oDoc.IsDirty() && oDoc.Path() == strArchive );
    CHECK( oDoc.Save( strJson, strError ) );

    for ( const std::string &strFile : { strArchive, strJson } )
    {
        CEditorDocument oBack;

        CHECK( oBack.Load( strFile, strError ) );
        CHECK( oBack.Scene().GetObjectCount() == oDoc.Scene().GetObjectCount() );
        CHECK( oBack.Scene().GetLightCount() == oDoc.Scene().GetLightCount() );

        CMesh *pBack = dynamic_cast<CMesh *>( oBack.Scene().GetObjectAt( oBack.Scene().GetObjectCount() - 1 ) );

        CHECK( pBack != NULL && pMesh != NULL && pBack->GetFaceCount() == pMesh->GetFaceCount() );

            // Editing a loaded archive scene still finds its model.
        std::string strText = oBack.PartJson( "objects/2" );

        CHECK( oBack.SetPart( "objects/2", strText, strError ) );
    }

        // One object exports as a scene of its own, which an include brings
        // back in; the document itself is left alone.
    std::string strObject = strScratch + "/editor_test_object.ray";
    std::string strPrefab = "objects/" + std::to_string( oDoc.Scene().GetObjectCount() - 1 );

    CHECK( oDoc.ExportObject( strPrefab, strObject, strError ) );
    CHECK( oDoc.Path() == strJson );
    CHECK( ! oDoc.ExportObject( "camera", strObject, strError ) && ! strError.empty() );
    CHECK( ! oDoc.ExportObject( "objects/99", strObject, strError ) );
    {
        CEditorDocument oExported;

        CHECK( oExported.Load( strObject, strError ) && oExported.Scene().GetObjectCount() == 1 );

        std::string strInclude = "{\"type\": \"include\", \"file\": \"editor_test_object.ray\", \"position\": [2, 0, 0]}";
        int         nBefore = oDoc.Scene().GetObjectCount();

        CHECK( oDoc.Add( "objects", strInclude, strPart, strError ) );
        CHECK( oDoc.Scene().GetObjectCount() == nBefore + 2 && strPart == "objects/" + std::to_string( nBefore ) );
        CHECK( dynamic_cast<CMesh *>( oDoc.Scene().GetObjectAt( nBefore + 1 ) ) != NULL );

            // What it brought in shows, but is edited through the include,
            // and goes with it.
        std::string strIncluded = "objects/" + std::to_string( nBefore + 1 );

        CHECK( oDoc.PartJson( strIncluded ).find( "\"mesh\"" ) != std::string::npos );
        CHECK( ! oDoc.SetPart( strIncluded, oDoc.PartJson( strIncluded ), strError ) );
        CHECK( oDoc.SetPart( strPart, strInclude, strError ) && oDoc.Scene().GetObjectCount() == nBefore + 2 );
        CHECK( oDoc.Undo() && oDoc.Scene().GetObjectCount() == nBefore + 2 );
        CHECK( oDoc.Delete( strPart, strError ) && oDoc.Scene().GetObjectCount() == nBefore );
    }

        // A character is drawn in its pose, carried to where an animated
        // object has it at the scene's frame.
    CEditorDocument oWalker;
    SSceneDrawing   oWalk;

    CHECK( oWalker.Load( strScenes + "/arrive_test.ray", strError ) );
    CHECK( oWalker.Scene().SetFrame( 28.0 ) );
    TessellateScene( oWalker.Scene(), oWalk );

    float   nLow = 1e9f, nHigh = -1e9f;
    CVector oWalkLow, oWalkHigh;

    for ( const SDrawMesh &oMesh : oWalk.aoMeshes )
    {
        for ( size_t n = 0; oMesh.nObject == 1 && n < oMesh.anPositions.size(); n += 3 )
        {
            nLow = (std::min)( nLow, oMesh.anPositions[ n ] );
            nHigh = (std::max)( nHigh, oMesh.anPositions[ n ] );
        }
    }
    CHECK( oWalker.Scene().GetObjectAt( 1 )->GetBounds( oWalkLow, oWalkHigh ) );
    CHECK( nLow > -1.6f && nLow < -1.0f && nHigh > nLow + 0.4f );
    CHECK( nLow >= (float)oWalkLow.GetX() - 1e-3f && nHigh <= (float)oWalkHigh.GetX() + 0.1f );

    CEditorDocument oMissing;

    CHECK( ! oMissing.Load( strScratch + "/no_such_scene.ray", strError ) && ! strError.empty() );

        // The torture test loads, and every object in it draws.
    CEditorDocument oTorture;
    SSceneDrawing   oDrawing;

    CHECK( oTorture.Load( strScenes + "/torture_test.ray", strError ) );
    TessellateScene( oTorture.Scene(), oDrawing );

    std::vector<bool> abDrawn( (size_t)oTorture.Scene().GetObjectCount(), false );

    for ( const SDrawMesh &oMesh : oDrawing.aoMeshes )
    {
        if ( oMesh.nObject >= 0 && (size_t)oMesh.nObject < abDrawn.size() )
            abDrawn[ (size_t)oMesh.nObject ] = true;
    }
    for ( size_t i = 0; i < abDrawn.size(); i++ )
    {
        CHECK( abDrawn[ i ] );
        if ( ! abDrawn[ i ] )
            printf( "  torture object %d not drawn\n", (int)i );
    }
        // Every light and the camera have icons.
    CHECK( (int)oDrawing.aoLines.size() == oTorture.Scene().GetLightCount() + 1 );
    CHECK( oDrawing.bHasBounds );
}

static void TestTessellation( void )
{
    std::vector<SDrawMesh>              aoMeshes;
    std::unique_ptr<IASLib::CJsonNode>  pSphere( RayJson::Parse( "{ \"type\": \"sphere\", \"center\": [1, 2, 3], \"radius\": 2, "
                                                                 "\"materials\": [ { \"type\": \"diffuse\", \"influence\": 1, \"color\": [0.2, 0.4, 0.6] } ] }" ) );

    CHECK( TessellateObject( *pSphere, NULL, 7, 10.0, aoMeshes, 16 ) );
    CHECK( aoMeshes.size() == 1 && aoMeshes[ 0 ].nObject == 7 );
    CHECK( std::fabs( aoMeshes[ 0 ].anColor[ 2 ] - 0.6f ) < 1e-6 );

        // Hair shows in its pigment's color: black hair dark, blond hair
        // light and yellow; a color of its own as given.
    std::unique_ptr<IASLib::CJsonNode>  pBlack( RayJson::Parse( "{ \"materials\": [ { \"type\": \"hair\", \"melanin\": 8 } ], \"color\": [1, 1, 1] }" ) );
    std::unique_ptr<IASLib::CJsonNode>  pBlond( RayJson::Parse( "{ \"materials\": [ { \"type\": \"hair\", \"melanin\": 0.25 } ] }" ) );
    std::unique_ptr<IASLib::CJsonNode>  pDyed( RayJson::Parse( "{ \"materials\": [ { \"type\": \"hair\", \"color\": [0.1, 0.2, 0.7] } ] }" ) );
    float                               anHair[ 4 ];

    PreviewColor( *pBlack, anHair );
    CHECK( anHair[ 0 ] < 0.05f && anHair[ 2 ] < anHair[ 0 ] );
    PreviewColor( *pBlond, anHair );
    CHECK( anHair[ 0 ] > 0.1f && anHair[ 0 ] > anHair[ 1 ] && anHair[ 1 ] > anHair[ 2 ] );
    PreviewColor( *pDyed, anHair );
    CHECK( std::fabs( anHair[ 2 ] - 0.7f ) < 1e-6 );

    bool bOnSphere = true, bUnit = true;

    for ( size_t i = 0; i + 2 < aoMeshes[ 0 ].anPositions.size(); i += 3 )
    {
        SVec3 p( aoMeshes[ 0 ].anPositions[ i ], aoMeshes[ 0 ].anPositions[ i + 1 ], aoMeshes[ 0 ].anPositions[ i + 2 ] );
        SVec3 n( aoMeshes[ 0 ].anNormals[ i ], aoMeshes[ 0 ].anNormals[ i + 1 ], aoMeshes[ 0 ].anNormals[ i + 2 ] );

        if ( std::fabs( ( p - SVec3( 1, 2, 3 ) ).Length() - 2.0 ) > 1e-5 )
            bOnSphere = false;
        if ( std::fabs( n.Length() - 1.0 ) > 1e-5 || ( p - SVec3( 1, 2, 3 ) ).Normalized().Dot( n ) < 0.999 )
            bUnit = false;
    }
    CHECK( bOnSphere && bUnit );

        // A box has twelve triangles, its corners turned as the tracer turns them.
    aoMeshes.clear();

    std::unique_ptr<IASLib::CJsonNode> pBox( RayJson::Parse( "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": [2, 4, 6], \"rotation\": [0, 90, 0] }" ) );

    CHECK( TessellateObject( *pBox, NULL, 0, 10.0, aoMeshes ) );
    CHECK( aoMeshes.size() == 1 && aoMeshes[ 0 ].TriangleCount() == 12 );

    double nMaxX = 0.0, nMaxZ = 0.0;

    for ( size_t i = 0; i + 2 < aoMeshes[ 0 ].anPositions.size(); i += 3 )
    {
        nMaxX = (std::max)( nMaxX, (double)aoMeshes[ 0 ].anPositions[ i ] );
        nMaxZ = (std::max)( nMaxZ, (double)aoMeshes[ 0 ].anPositions[ i + 2 ] );
    }
        // Turned 90 degrees about y, the box's 6 deep side lies along x.
    CHECK( std::fabs( nMaxX - 3.0 ) < 1e-6 && std::fabs( nMaxZ - 1.0 ) < 1e-6 );

        // Glass is translucent, and a csg's parts are ghosts.
    aoMeshes.clear();

    std::unique_ptr<IASLib::CJsonNode> pCsg( RayJson::Parse( "{ \"type\": \"csg\", \"operation\": \"difference\", \"objects\": ["
        "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 1 }, { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 0.6 } ],"
        "\"materials\": [ { \"type\": \"transparent\", \"influence\": 0.9, \"color\": [1, 1, 1], \"attenuationColor\": [0.2, 0.8, 0.3] } ] }" ) );

    CHECK( TessellateObject( *pCsg, NULL, 3, 10.0, aoMeshes ) );
    CHECK( aoMeshes.size() == 2 && aoMeshes[ 0 ].bGhost && aoMeshes[ 1 ].bGhost );
    CHECK( aoMeshes[ 0 ].anColor[ 3 ] < 0.5f && std::fabs( aoMeshes[ 0 ].anColor[ 1 ] - 0.8f ) < 1e-6 );

        // A plane is a large square; cones and cylinders close their ends.
    aoMeshes.clear();

    std::unique_ptr<IASLib::CJsonNode> pPlane( RayJson::Parse( "{ \"type\": \"plane\", \"position\": [0, -1, 0], \"normal\": [0, 1, 0] }" ) );
    std::unique_ptr<IASLib::CJsonNode> pCone( RayJson::Parse( "{ \"type\": \"cone\", \"base\": [0, 0, 0], \"top\": [0, 2, 0], \"baseRadius\": 1, \"topRadius\": 0 }" ) );
    std::unique_ptr<IASLib::CJsonNode> pUnknown( RayJson::Parse( "{ \"type\": \"teapot\" }" ) );

    CHECK( TessellateObject( *pPlane, NULL, 0, 50.0, aoMeshes ) && aoMeshes.back().bPlane && aoMeshes.back().TriangleCount() == 2 );
    CHECK( TessellateObject( *pCone, NULL, 0, 50.0, aoMeshes, 8 ) && aoMeshes.back().TriangleCount() == 8 * 3 );
    CHECK( ! TessellateObject( *pUnknown, NULL, 0, 50.0, aoMeshes ) );

        // Light icons.
    SDrawLines                          oLines;
    std::unique_ptr<IASLib::CJsonNode>  pSun( RayJson::Parse( "{ \"type\": \"directional\", \"direction\": [0, -1, 0], \"color\": [1, 1, 1] }" ) );

    CHECK( LightIcon( *pSun, 2, SVec3(), 10.0, oLines ) && oLines.nLight == 2 && oLines.LineCount() == 9 );
}

static void TestCamera( void )
{
        // The view aims rays as the tracer's camera does.
    std::unique_ptr<IASLib::CJsonNode> pCamera( RayJson::Parse(
        "{ \"position\": [1, 2, -10], \"lookAt\": [0.5, 1, 0], \"up\": [0, 1, 0], \"verticalAngle\": 35 }" ) );
    CCamera     oCamera;
    CViewCamera oView;

    CHECK( oCamera.FromJson( *pCamera ) );
    oCamera.CalcRotate();
    oView.Set( SVec3( 1, 2, -10 ), SVec3( 0.5, 1, 0 ), SVec3( 0, 1, 0 ), 35.0 );

    double nWorst = 0.0;

    for ( double x = -1.0; x <= 1.0; x += 0.5 )
    {
        for ( double y = -1.0; y <= 1.0; y += 0.5 )
        {
            CVector oTracer = oCamera.RayDirection( x, y, 1.5 );
            SVec3   oMine = oView.RayDirection( x, y, 1.5 );

            nWorst = (std::max)( nWorst, ( SVec3( oTracer.GetX(), oTracer.GetY(), oTracer.GetZ() ) - oMine ).Length() );
        }
    }
    CHECK( nWorst < 1e-9 );

        // The OpenGL matrices put a point where the ray through it lands.
    double  anProjection[ 16 ], anView[ 16 ];
    SVec3   oDirection = oView.RayDirection( 0.5, -0.25, 1.5 );
    SVec3   oPoint = oView.GetEye() + ( oDirection * 7.0 );
    double  anEye[ 4 ], anClip[ 4 ];

    oView.View( anView );
    oView.Projection( 1.5, 0.1, 100.0, anProjection );
    for ( int r = 0; r < 4; r++ )
        anEye[ r ] = ( anView[ r ] * oPoint.x ) + ( anView[ 4 + r ] * oPoint.y ) + ( anView[ 8 + r ] * oPoint.z ) + anView[ 12 + r ];
    for ( int r = 0; r < 4; r++ )
        anClip[ r ] = ( anProjection[ r ] * anEye[ 0 ] ) + ( anProjection[ 4 + r ] * anEye[ 1 ] ) + ( anProjection[ 8 + r ] * anEye[ 2 ] ) + ( anProjection[ 12 + r ] * anEye[ 3 ] );
    CHECK( std::fabs( anClip[ 0 ] / anClip[ 3 ] - 0.5 ) < 1e-9 );
    CHECK( std::fabs( anClip[ 1 ] / anClip[ 3 ] + 0.25 ) < 1e-9 );

        // Orbiting keeps the distance to the target; zoom and pan work.
    double nDistance = ( oView.GetEye() - oView.GetTarget() ).Length();

    oView.Orbit( 40.0, 20.0 );
    CHECK( std::fabs( ( oView.GetEye() - oView.GetTarget() ).Length() - nDistance ) < 1e-9 );
    oView.Orbit( 0.0, 200.0 );     // stops short of straight up
    CHECK( ( oView.GetEye() - oView.GetTarget() ).Normalized().y < 0.9999 );
    oView.Zoom( 0.5 );
    CHECK( std::fabs( ( oView.GetEye() - oView.GetTarget() ).Length() - nDistance * 0.5 ) < 1e-9 );

    SVec3 oTarget = oView.GetTarget();

    oView.Pan( 0.1, 0.0 );
    CHECK( ( oView.GetTarget() - oTarget ).Length() > 0.0 );
    oView.Frame( SVec3( -1, -1, -1 ), SVec3( 1, 1, 1 ) );
    CHECK( ( oView.GetTarget() - SVec3( 0, 0, 0 ) ).Length() < 1e-12 );
}

static void TestPicking( void )
{
    CEditorDocument oDoc;
    CViewCamera     oView;

        // Looking at the new scene's ball from the front.
    oView.Set( SVec3( 0, 1, -8 ), SVec3( 0, 1, 0 ), SVec3( 0, 1, 0 ), 30.0 );
    CHECK( PickObject( oDoc.Scene(), oView, 100, 75, 200, 150 ) == 1 );      // the ball, in the middle
    CHECK( PickObject( oDoc.Scene(), oView, 100, 148, 200, 150 ) == 0 );     // the floor, at the bottom
    CHECK( PickObject( oDoc.Scene(), oView, 100, 1, 200, 150 ) == -1 );      // the sky, at the top
}

    // The middle of an object's bounds (FALSE if it has none).
static bool MiddleOf( CScene &oScene, int nObject, SVec3 &oMiddle )
{
    CVector oMinimum, oMaximum;

    if ( ! oScene.GetObjectAt( nObject )->GetBounds( oMinimum, oMaximum ) )
        return false;
    oMiddle = SVec3( ( oMinimum.GetX() + oMaximum.GetX() ) * 0.5, ( oMinimum.GetY() + oMaximum.GetY() ) * 0.5,
                     ( oMinimum.GetZ() + oMaximum.GetZ() ) * 0.5 );
    return true;
}

static void TestMoving( const std::string &strScenes )
{
    CEditorDocument oDoc;
    CViewCamera     oView;
    std::string     strError, strPart;
    SVec3           oPoint, oBefore, oAfter;
    const SVec3     oBy( 1.25, 0.5, -2.0 );

        // A click on the ball finds where on it the ray meets it: its front.
    oView.Set( SVec3( 0, 1, -8 ), SVec3( 0, 1, 0 ), SVec3( 0, 1, 0 ), 30.0 );
    CHECK( PickObject( oDoc.Scene(), oView, 100, 75, 200, 150, oPoint ) == 1 );
    CHECK( std::fabs( oPoint.z + 1.0 ) < 0.02 && std::fabs( oPoint.y - 1.0 ) < 0.02 );

        // Dragging over the floor stays level with where it started; dragging
        // upright moves only up and down.
    oView.Set( SVec3( 0, 6, -10 ), SVec3( 0, 0, 0 ), SVec3( 0, 1, 0 ), 30.0 );
    CHECK( DragPoint( oView, 120, 80, 200, 150, SVec3( 0, 1, 0 ), false, 1000.0, oPoint ) );
    CHECK( std::fabs( oPoint.y - 1.0 ) < 1e-9 && oPoint.x > 0.0 );
    CHECK( DragPoint( oView, 120, 40, 200, 150, SVec3( 0, 1, 0 ), true, 1000.0, oPoint ) );
    CHECK( oPoint.x == 0.0 && oPoint.z == 0.0 && oPoint.y > 1.0 );
        // A ray that runs off over the horizon doesn't drag the object to it.
    oView.Set( SVec3( 0, 1, -10 ), SVec3( 0, 1, 0 ), SVec3( 0, 1, 0 ), 30.0 );
    CHECK( ! DragPoint( oView, 100, 74, 200, 150, SVec3( 0, 0, 0 ), false, 50.0, oPoint ) );

        // The ball moves by just that much, as one change that undo takes back.
    std::string strBall = oDoc.PartJson( "objects/1" );

    CHECK( MiddleOf( oDoc.Scene(), 1, oBefore ) );
    CHECK( oDoc.Move( "objects/1", oBy, strError ) );
    CHECK( MiddleOf( oDoc.Scene(), 1, oAfter ) );
    CHECK( ( oAfter - oBefore - oBy ).Length() < 1e-9 );
    CHECK( oDoc.Undo() && oDoc.PartJson( "objects/1" ) == strBall );

        // Every kind of object the editor adds moves, whatever places it.
    for ( const std::string &strType : CEditorDocument::ObjectTypes() )
    {
        std::string strList, strText = CEditorDocument::NewPartJson( strType, strList );

        CHECK( oDoc.Add( strList, strText, strPart, strError ) );

        int  nObject = oDoc.Scene().GetObjectCount() - 1;
        bool bBounded = MiddleOf( oDoc.Scene(), nObject, oBefore );

        CHECK( oDoc.Move( strPart, oBy, strError ) );
        if ( ! strError.empty() )
            printf( "  move %s: %s\n", strType.c_str(), strError.c_str() );
        if ( bBounded )
        {
            CHECK( MiddleOf( oDoc.Scene(), nObject, oAfter ) );
            if ( ( oAfter - oBefore - oBy ).Length() > 1e-6 )
                printf( "  %s moved by %g, %g, %g\n", strType.c_str(), oAfter.x - oBefore.x, oAfter.y - oBefore.y, oAfter.z - oBefore.z );
            CHECK( ( oAfter - oBefore - oBy ).Length() < 1e-6 );
        }
    }

        // Text in a font file, moved by its position.
    CHECK( oDoc.Add( "objects", CEditorDocument::NewTextJson( strScenes + "/fonts/Lato-Bold.ttf", "A \"quoted\" word" ), strPart, strError ) );
    if ( ! strError.empty() )
        printf( "  text: %s\n", strError.c_str() );
    CHECK( MiddleOf( oDoc.Scene(), oDoc.Scene().GetObjectCount() - 1, oBefore ) );
    CHECK( oDoc.Move( strPart, oBy, strError ) );
    CHECK( MiddleOf( oDoc.Scene(), oDoc.Scene().GetObjectCount() - 1, oAfter ) );
    CHECK( ( oAfter - oBefore - oBy ).Length() < 1e-6 );
    CHECK( ! oDoc.Add( "objects", CEditorDocument::NewTextJson( strScenes + "/fonts/no_such_font.ttf" ), strPart, strError ) );

        // A model mesh moves by its translation, an include by its position.
    CHECK( oDoc.ImportModel( strScenes + "/models/ring.obj", strPart, strError ) );
    CHECK( MiddleOf( oDoc.Scene(), oDoc.Scene().GetObjectCount() - 1, oBefore ) );
    CHECK( oDoc.Move( strPart, oBy, strError ) );
    CHECK( MiddleOf( oDoc.Scene(), oDoc.Scene().GetObjectCount() - 1, oAfter ) );
    CHECK( ( oAfter - oBefore - oBy ).Length() < 1e-6 );

        // Lights move by their position; a sun has none.
    std::string strLight = oDoc.PartJson( "lights/0" );

    CHECK( oDoc.Move( "lights/0", oBy, strError ) );
    CHECK( oDoc.PartJson( "lights/0" ).find( "[-4.75, 10.5, -10" ) != std::string::npos );     // from [-6, 10, -8]
    CHECK( oDoc.Undo() && oDoc.PartJson( "lights/0" ) == strLight );

    std::string strList;

    CHECK( oDoc.Add( "lights", CEditorDocument::NewPartJson( "directional", strList ), strPart, strError ) );

    unsigned nRevision = oDoc.Revision();

    CHECK( ! oDoc.Move( strPart, oBy, strError ) && ! strError.empty() );
    CHECK( ! oDoc.Move( "camera", oBy, strError ) );
    CHECK( oDoc.Revision() == nRevision );
}

static void TestRender( void )
{
    CEditorDocument         oDoc;
    CViewCamera             oView;
    CRenderJob              oJob;
    std::string             strError;
    std::vector<unsigned char> abPixels;

    oView.Set( SVec3( 0, 1, -8 ), SVec3( 0, 1, 0 ), SVec3( 0, 1, 0 ), 30.0 );

    CRenderJob::SRequest oRequest = CRenderJob::ForView( oView, 40, 30 );

    oRequest.nThreads = 2;
    CHECK( oJob.Start( oDoc.Scene(), oRequest, strError ) );
    for ( int i = 0; i < 6000 && oJob.IsRunning(); i++ )
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    CHECK( ! oJob.IsRunning() && oJob.IsDone() && oJob.GetPassCount() == 5 && oJob.GetPass() == 5 );
    CHECK( CRenderJob::PassBlock( 1, 5 ) == 16 && CRenderJob::PassBlock( 5, 5 ) == 1 );
    CHECK( oJob.GetError().empty() );
    oJob.CopyPixels( abPixels );
    CHECK( abPixels.size() == 40 * 30 * 3 );

        // The ball is red in the middle; the sky is the background color.
    size_t nMiddle = ( ( 15 * 40 ) + 20 ) * 3, nTop = ( ( 0 * 40 ) + 20 ) * 3;

    CHECK( abPixels[ nMiddle ] > abPixels[ nMiddle + 1 ] + 40 );
    CHECK( abPixels[ nTop + 2 ] > 200 && abPixels[ nTop ] < 160 );

        // The last pass overwrites every block the coarser ones drew:
        // rendering top-down gives the same image.
    CRenderJob::SRequest oTracer = oRequest;

    {
        oTracer.bProgressive = false;
        oTracer.bSceneCamera = false;
        CHECK( oJob.Start( oDoc.Scene(), oTracer, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );

        std::vector<unsigned char> abFull;

        oJob.CopyPixels( abFull );
        CHECK( abFull == abPixels );
    }

        // On the GPU, or the GPU beside the threads (2026-alpha-0.38.5.3).
        // This scene uses Ray's own integrator, which the GPU traces too
        // (2026-alpha-0.39.1): the red ball and the sky as the threads drew
        // them, as bright. Without a GPU the CPU renders the same image and
        // says why.
    CHECK( oJob.GetDevice() == "CPU" );
    {
        CRenderJob::SRequest oGpu = oTracer;

        oGpu.nDevice = RayDevice::DEVICE_CUDA;
        CHECK( oJob.Start( oDoc.Scene(), oGpu, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );

        std::vector<unsigned char> abGpu;

        oJob.CopyPixels( abGpu );
        CHECK( oJob.IsDone() && abGpu.size() == abPixels.size() );
        if ( oJob.GetDevice().compare( 0, 5, "CPU (" ) == 0 )
            CHECK( abGpu == abPixels );
        else if ( abGpu.size() == abPixels.size() )
        {
            double nCpu = 0.0, nOnGpu = 0.0;

            CHECK( oJob.GetDevice() == "GPU" );
            CHECK( abGpu[ nMiddle ] > abGpu[ nMiddle + 1 ] + 40 );
            CHECK( abGpu[ nTop + 2 ] > 200 && abGpu[ nTop ] < 160 );
            for ( size_t nAt = 0; nAt < abGpu.size(); nAt++ )
            {
                nCpu += abPixels[ nAt ];
                nOnGpu += abGpu[ nAt ];
            }
            CHECK( nOnGpu > 0.95 * nCpu && nOnGpu < 1.05 * nCpu );
        }
        printf( "  editor's Whitted render asked of the GPU: %s\n", oJob.GetDevice().c_str() );

            // A scene that gathers bounce light, which the GPU traces too
            // (2026-alpha-0.39.2): as bright as the threads drew it, and
            // brighter than without it. Without a GPU the CPU renders the
            // same image and says why.
        CSettings  &oSettings = oDoc.Scene().GetSettings();
        int         nBounces = oSettings.GetIndirectBounces();
        int         nSamples = oSettings.GetIndirectSamples();
        std::vector<unsigned char> abGathered;
        std::vector<unsigned char> abGatheredGpu;

        oSettings.SetIndirect( 1, 4, oSettings.GetIndirectDistance(), oSettings.GetIndirectStrength() );
        CHECK( oJob.Start( oDoc.Scene(), oTracer, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        oJob.CopyPixels( abGathered );
        CHECK( oJob.Start( oDoc.Scene(), oGpu, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        oJob.CopyPixels( abGatheredGpu );
        CHECK( oJob.IsDone() && abGatheredGpu.size() == abGathered.size() );
        if ( oJob.GetDevice().compare( 0, 5, "CPU (" ) == 0 )
            CHECK( abGatheredGpu == abGathered );
        else if ( abGatheredGpu.size() == abGathered.size() )
        {
            double nCpu = 0.0, nOnGpu = 0.0, nPlain = 0.0;

            CHECK( oJob.GetDevice() == "GPU" );
            for ( size_t nAt = 0; nAt < abGathered.size(); nAt++ )
            {
                nCpu += abGathered[ nAt ];
                nOnGpu += abGatheredGpu[ nAt ];
                nPlain += abPixels[ nAt ];
            }
            CHECK( nOnGpu > 0.95 * nCpu && nOnGpu < 1.05 * nCpu );
            CHECK( nCpu > nPlain );
        }
        printf( "  gathering bounce light, asked of the GPU: %s\n", oJob.GetDevice().c_str() );
        oSettings.SetIndirect( nBounces, nSamples, oSettings.GetIndirectDistance(), oSettings.GetIndirectStrength() );

            // Photon mapped caustics, which the GPU traces too
            // (2026-alpha-0.39.3) from the map the scene built: as bright as
            // the threads drew them. Without a GPU the CPU renders the same
            // image and says why.
        std::vector<unsigned char> abCaustics;
        std::vector<unsigned char> abCausticsGpu;
        int         nPhotons = oSettings.GetCausticPhotons();
        int         nCausticBounces = oSettings.GetCausticBounces();
        FLT         nRadius = oSettings.GetCausticRadius();
        FLT         nStrength = oSettings.GetCausticStrength();

        oSettings.SetCaustics( 2000, 4, 0.5, 1.0 );
        CHECK( oJob.Start( oDoc.Scene(), oTracer, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        oJob.CopyPixels( abCaustics );
        CHECK( oJob.Start( oDoc.Scene(), oGpu, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        oJob.CopyPixels( abCausticsGpu );
        CHECK( oJob.IsDone() && abCausticsGpu.size() == abCaustics.size() );
        if ( oJob.GetDevice().compare( 0, 5, "CPU (" ) == 0 )
            CHECK( abCausticsGpu == abCaustics );
        else if ( abCausticsGpu.size() == abCaustics.size() )
        {
            double nCpu = 0.0, nOnGpu = 0.0;

            CHECK( oJob.GetDevice() == "GPU" );
            for ( size_t nAt = 0; nAt < abCaustics.size(); nAt++ )
            {
                nCpu += abCaustics[ nAt ];
                nOnGpu += abCausticsGpu[ nAt ];
            }
            CHECK( nOnGpu > 0.95 * nCpu && nOnGpu < 1.05 * nCpu );
        }
        printf( "  photon mapped caustics, asked of the GPU: %s\n", oJob.GetDevice().c_str() );
        oSettings.SetCaustics( nPhotons, nCausticBounces, nRadius, nStrength );
    }

        // Stopping straight away leaves no thread behind and no finished image.
        // The image is big enough that the render can't finish before Stop
        // is called, even on a busy machine that holds this thread back
        // (at 400 by 300 it once did, on a CI runner, and the job was done).
    oRequest.nWidth = 4000;
    oRequest.nHeight = 3000;
    CHECK( oJob.Start( oDoc.Scene(), oRequest, strError ) );
    oJob.Stop();
    CHECK( ! oJob.IsRunning() && ! oJob.IsDone() );
    CHECK( ! oJob.Start( oDoc.Scene(), CRenderJob::ForView( oView, 0, 10 ), strError ) );

        // The in-memory image file.
    CImageFile oImage( 3, 2 );

    CHECK( oImage.IsOpen() && oImage.GetMemory().size() == 18 );
    CHECK( oImage.PutRGB( 2, 1, 255, 0, 51 ) );
    CHECK( ! oImage.PutRGB( 3, 1, 1, 2, 3 ) );

    CColor oColor = oImage.GetPoint( 2, 1 );

    CHECK( std::fabs( oColor.GetR() - 1.0 ) < 1e-9 && std::fabs( oColor.GetB() - 0.2 ) < 1e-9 );
    CHECK( oImage.GetMemory()[ 15 ] == 255 );
}

    // The Film and Lab dialog's logic (2026-alpha-0.38.4.22.2): a camera
    // with no film gets one, settings at their defaults stay out of the
    // scene, the rest round-trip, a bad value is refused, and turning film
    // off takes the color model away.
static void TestFilm( void )
{
    const std::vector<SFilmSetting> &aoSettings = FilmSettings();
    std::string                     strCamera = "{ \"position\": [ 0, 1, -5 ], \"lookAt\": [ 0, 0, 0 ], \"colorModel\": \"srgb\" }";
    std::string                     strOut;
    std::string                     strError;
    SFilm                           oFilm;
    std::vector<std::string>        astrNames, astrDescriptions;

    FilmStocks( astrNames, astrDescriptions );
    CHECK( std::find( astrNames.begin(), astrNames.end(), "technicolor" ) != astrNames.end() );
    CHECK( ReadFilm( strCamera, oFilm, strError ) && ! oFilm.bFilm && oFilm.anValues.size() == aoSettings.size() );

    oFilm.bFilm = true;
    oFilm.strStock = "technicolor";
    for ( size_t nIndex = 0; nIndex < aoSettings.size(); nIndex++ )
    {
        if ( std::string( aoSettings[ nIndex ].strName ) == "key" )
            oFilm.anValues[ nIndex ] = 0.5;
        else if ( std::string( aoSettings[ nIndex ].strName ) == "bleachBypass" )
            oFilm.anValues[ nIndex ] = 0.25;
        else if ( std::string( aoSettings[ nIndex ].strName ) == "printerBlue" )
            oFilm.anValues[ nIndex ] = 28.0;
    }
    CHECK( WriteFilm( strCamera, oFilm, strOut, strError ) );
    CHECK( strOut.find( "\"key\"" ) != std::string::npos && strOut.find( "\"printerBlue\"" ) != std::string::npos );
    CHECK( strOut.find( "\"cyan\"" ) == std::string::npos && strOut.find( "\"cross\"" ) == std::string::npos );

    SFilm oBack;

    CHECK( ReadFilm( strOut, oBack, strError ) && oBack.bFilm && oBack.strStock == "technicolor" );
    CHECK( oBack.anValues == oFilm.anValues );

    SFilm oBad = oFilm;

    oBad.anValues[ 0 ] = 9.0;
    CHECK( ! WriteFilm( strCamera, oBad, strOut, strError ) && ! strError.empty() );

    std::string strFilm;

    CHECK( WriteFilm( strCamera, oFilm, strFilm, strError ) );
    oBack.bFilm = false;
    CHECK( WriteFilm( strFilm, oBack, strOut, strError ) && strOut.find( "colorModel" ) == std::string::npos );
}

    // The editor's render on the GPU (2026-alpha-0.38.5.3): a path-traced
    // scene, progressively, on the GPU and on the GPU beside the threads.
    // Where the build or the machine has no GPU, the CPU renders it and
    // says why, with the CPU's image; where it has one, the image is close
    // to the CPU's (the same scene, other random numbers).
static void TestGpuRender( const std::string &strScenes )
{
    CEditorDocument             oDoc;
    CRenderJob                  oJob;
    std::string                 strError;
    std::vector<unsigned char>  abCpu;

    CHECK( oDoc.Load( strScenes + "/cornell_path.ray", strError ) );

    CRenderJob::SRequest oRequest;

    oRequest.bSceneCamera = true;
    oRequest.nWidth = 64;
    oRequest.nHeight = 64;
    oRequest.nThreads = 2;
    CHECK( oJob.Start( oDoc.Scene(), oRequest, strError ) );
    while ( oJob.IsRunning() )
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
    CHECK( oJob.IsDone() && oJob.GetDevice() == "CPU" );
    oJob.CopyPixels( abCpu );

    for ( int nDevice : { (int)RayDevice::DEVICE_CUDA, (int)RayDevice::DEVICE_HYBRID } )
    {
        CRenderJob::SRequest        oGpu = oRequest;
        std::vector<unsigned char>  abGpu;

        oGpu.nDevice = nDevice;
        CHECK( oJob.Start( oDoc.Scene(), oGpu, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        CHECK( oJob.IsDone() && oJob.GetError().empty() && oJob.GetPass() == 5 );
        oJob.CopyPixels( abGpu );

        std::string strDevice = oJob.GetDevice();

        if ( strDevice.compare( 0, 5, "CPU (" ) == 0 )
            CHECK( abGpu == abCpu );
        else
        {
            double nCpu = 0.0, nGpu = 0.0;

            CHECK( strDevice == ( ( nDevice == RayDevice::DEVICE_CUDA ) ? "GPU" : "GPU and CPU" ) );
            CHECK( abGpu.size() == abCpu.size() );
            for ( size_t nAt = 0; nAt < abGpu.size() && nAt < abCpu.size(); nAt++ )
            {
                nCpu += abCpu[ nAt ];
                nGpu += abGpu[ nAt ];
            }
                // As bright as the CPU's, within 5%.
            CHECK( nGpu > 0.95 * nCpu && nGpu < 1.05 * nCpu );
        }
        printf( "  editor render on %s: %s\n", RayDevice::Name( nDevice ), strDevice.c_str() );
    }
}

    // The kinds of things in a scene, which the GPU's program is compiled for
    // (1.1.4): the same when an object moves, changes size or color or is
    // copied; another when a new kind of object, material, light or feature
    // comes in.
static void TestProgramMix( void )
{
    CEditorDocument oDoc;
    std::string     strError, strPart, strList;
    auto            fnMix = [ & ]() { return ProgramMix( oDoc.Scene().ToJson( TRUE ) ); };
    std::string     strFirst = fnMix();

    CHECK( ! strFirst.empty() );
    CHECK( ProgramMix( "not JSON" ).empty() );
    CHECK( oDoc.Move( "objects/1", SVec3( 1.5, 0.25, -2.0 ), strError ) );
    CHECK( fnMix() == strFirst );
    CHECK( oDoc.Duplicate( "objects/1", strPart, strError ) );
    CHECK( fnMix() == strFirst );

    std::string strNew = CEditorDocument::NewPartJson( "cone", strList );

    CHECK( oDoc.Add( strList, strNew, strPart, strError ) );

    std::string strCone = fnMix();

    CHECK( strCone != strFirst );
    CHECK( oDoc.Add( strList, strNew, strPart, strError ) );
    CHECK( fnMix() == strCone );
    strNew = CEditorDocument::NewPartJson( "spot", strList );
    CHECK( oDoc.Add( strList, strNew, strPart, strError ) );
    CHECK( fnMix() != strCone );
    CHECK( oDoc.Undo() && oDoc.Undo() && oDoc.Undo() );
    CHECK( fnMix() == strFirst );

    CSettings &oSettings = oDoc.Scene().GetSettings();

    oSettings.SetIndirect( oSettings.GetIndirectBounces() > 0 ? 0 : 1, 4, oSettings.GetIndirectDistance(), oSettings.GetIndirectStrength() );
    CHECK( fnMix() != strFirst );
}

    // The view's render on a farm (1.7.2), whose engine farm_clients_test.py
    // starts: the threads' image, byte for byte; on the threads, saying why,
    // with no engine; and a stop while it looks for one.
static int TestFarm( char *argv[] )
{
    CEditorDocument             oDoc;
    CRenderJob                  oJob;
    CRenderJob::SRequest        oRequest;
    std::vector<unsigned char>  abCpu, abFarm;
    std::string                 strError, strDevice;
    auto                        fnRender = [ & ]( std::vector<unsigned char> &abPixels )
    {
        CHECK( oJob.Start( oDoc.Scene(), oRequest, strError ) );
        while ( oJob.IsRunning() )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        CHECK( oJob.IsDone() && oJob.GetError().empty() && oJob.GetPass() == 5 );
        oJob.CopyPixels( abPixels );
        strDevice = oJob.GetDevice();
        printf( "  editor render on %s\n", strDevice.c_str() );
    };

    CHECK( oDoc.Load( argv[ 2 ], strError ) );
    oRequest.bSceneCamera = true;
    oRequest.nWidth = 64;
    oRequest.nHeight = 48;
    oRequest.nThreads = 2;
    fnRender( abCpu );
    CHECK( strDevice == "CPU" );

    oRequest.nDevice = RayDevice::DEVICE_FARM;
    oRequest.oFarm.strEngines = argv[ 3 ];
    oRequest.oFarm.strFarm = argv[ 4 ];
    oRequest.oFarm.strKeyFile = argv[ 5 ];
    fnRender( abFarm );
    CHECK( strDevice.compare( 0, 20, "the farm (1 engine, " ) == 0 );
    CHECK( ! abCpu.empty() && abFarm == abCpu );

    oRequest.oFarm.strEngines.clear();
    oRequest.oFarm.strFarm = "nobody-is-in-this-farm";
    fnRender( abFarm );
    CHECK( strDevice.compare( 0, 5, "CPU (" ) == 0 && strDevice.find( '\n' ) == std::string::npos );
    CHECK( abFarm == abCpu );

    auto tStart = std::chrono::steady_clock::now();

    CHECK( oJob.Start( oDoc.Scene(), oRequest, strError ) );
    std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
    CHECK( oJob.GetDevice() == "the farm (looking for engines)" );
    oJob.Stop();
    CHECK( ! oJob.IsRunning() && ! oJob.IsDone() );
    CHECK( std::chrono::steady_clock::now() - tStart < std::chrono::milliseconds( 1900 ) );

    printf( "%d checks, %d failed\n", g_nChecks, g_nFailures );
    return ( g_nFailures == 0 ) ? 0 : 1;
}

int main( int argc, char *argv[] )
{
    if ( argc == 6 && ! strcmp( argv[ 1 ], "--farm" ) )
        return TestFarm( argv );

    std::string strScenes = ( argc > 1 ) ? argv[ 1 ] : "scenes";
    std::string strScratch = ( argc > 2 ) ? argv[ 2 ] : ".";

    TestDocument();
    TestTessellation();
    TestCamera();
    TestPicking();
    TestMoving( strScenes );
    TestFiles( strScenes, strScratch );
    TestRender();
    TestGpuRender( strScenes );
    TestProgramMix();
    TestFilm();

    printf( "%d checks, %d failed\n", g_nChecks, g_nFailures );
    return ( g_nFailures == 0 ) ? 0 : 1;
}
