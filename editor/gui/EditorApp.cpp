/*************************************************************************
*   ray-editor                                                           *
*                                                                        *
*   The cross-platform scene editor: wxWidgets on Windows, Linux (GTK)   *
*   and macOS. ray-editor [scene.ray] opens a scene at start.            *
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

class CEditorApp : public wxApp
{
    public:
        virtual bool OnInit( void ) override
        {
            if ( ! wxApp::OnInit() )
                return false;
            wxInitAllImageHandlers();

            CMainFrame *pFrame = new CMainFrame;

            pFrame->Show();
            if ( ! m_strScene.IsEmpty() )
                pFrame->OpenAtStart( m_strScene );
            return true;
        }

            // The scene to open is the only argument, and optional. (A
            // parser with no parameters declared refuses any argument, so
            // until 2026-alpha-0.35.3 "ray-editor scene.ray" quit with
            // "Unexpected parameter".)
        virtual void OnInitCmdLine( wxCmdLineParser &oParser ) override
        {
            oParser.AddParam( "scene", wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL );
        }
        virtual bool OnCmdLineParsed( wxCmdLineParser &oParser ) override
        {
            if ( oParser.GetParamCount() > 0 )
                m_strScene = oParser.GetParam( 0 );
            return true;
        }

    private:
        wxString    m_strScene;
};

wxIMPLEMENT_APP( CEditorApp );
