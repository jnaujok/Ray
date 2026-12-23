/*************************************************************************
*   ray-editor                                                           *
*                                                                        *
*   The cross-platform scene editor: wxWidgets on Windows, Linux (GTK)   *
*   and macOS. ray-editor [scene.ray] opens a scene at start.            *
*   ray-editor --warm-up scene.ray only compiles the GPU's program for   *
*   the scene and ends: the editor runs itself so, in the background     *
*   (1.1.4), since a compile can't be stopped but by ending its process. *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

// wxWidgets first: on Windows it must include <windows.h> with GDI (for
// OpenGL), before IASLib includes a lean one.
#include <wx/wx.h>
#include <wx/app.h>
#include <wx/image.h>
#include <wx/cmdline.h>

#include "Globals.h"
#include "MainFrame.h"
#include "ProcessPriority.h"
#include "RenderBackend.h"
#include "Scene.h"

class CEditorApp : public wxApp
{
    public:
        virtual bool OnInit( void ) override
        {
            if ( ! wxApp::OnInit() )
                return false;
            if ( m_bWarmUp )
                return true;
            wxInitAllImageHandlers();

            CMainFrame *pFrame = new CMainFrame;

            pFrame->Show();
            if ( ! m_strScene.IsEmpty() )
                pFrame->OpenAtStart( m_strScene );
            return true;
        }

        virtual int OnRun( void ) override
        {
            if ( ! m_bWarmUp )
                return wxApp::OnRun();

            CScene      oScene;
            std::string strError;

            RayPriority::SetNice( RayPriority::DEFAULT_NICE );
            if ( oScene.Load( m_strScene.ToUTF8() ) != NO_SER_ERROR )
                strError = oScene.GetLoadError();
            else if ( RayDevice::WarmUp( oScene, strError ) )
                return 0;
            fprintf( stderr, "Can't compile for the GPU: %s\n", strError.c_str() );
            return 1;
        }

            // The scene to open is the only argument, and optional. (A
            // parser with no parameters declared refuses any argument, so
            // until 2026-alpha-0.35.3 "ray-editor scene.ray" quit with
            // "Unexpected parameter".)
        virtual void OnInitCmdLine( wxCmdLineParser &oParser ) override
        {
            oParser.AddSwitch( wxEmptyString, "warm-up", "compile the GPU's program for the scene, and end" );
            oParser.AddParam( "scene", wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL );
        }
        virtual bool OnCmdLineParsed( wxCmdLineParser &oParser ) override
        {
            if ( oParser.GetParamCount() > 0 )
                m_strScene = oParser.GetParam( 0 );
            m_bWarmUp = oParser.Found( "warm-up" ) && ! m_strScene.IsEmpty();
            return true;
        }

    private:
        wxString    m_strScene;
        bool        m_bWarmUp = false;
};

wxIMPLEMENT_APP( CEditorApp );
