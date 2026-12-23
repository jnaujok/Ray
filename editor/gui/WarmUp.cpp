/*************************************************************************
*   CWarmUp                                                              *
*                                                                        *
*   Compiling the GPU's program in the background (see WarmUp.h).        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

// wxWidgets first: on Windows it must include <windows.h> with GDI before
// IASLib includes a lean one.
#include <wx/wx.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/process.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include "Globals.h"
#include "ProgramMix.h"
#include "WarmUp.h"

namespace
{
        // How long the scene must go unchanged before it is compiled for, in
        // thousandths of a second.
    const int PAUSE = 700;
}

    // The compile's process and the scene file it reads. It deletes itself
    // when the process ends, after its CWarmUp if need be.
class CWarmUpProcess : public wxProcess
{
    public:
        CWarmUp    *m_pOwner;
        wxString    m_strFile;

        CWarmUpProcess( CWarmUp *pOwner, const wxString &strFile ) : m_pOwner( pOwner ), m_strFile( strFile ) {}
        virtual void OnTerminate( int nProcess, int nStatus ) override
        {
            (void)nProcess;
            wxRemoveFile( m_strFile );
            if ( m_pOwner )
                m_pOwner->Ended( nStatus );
            delete this;
        }
};

CWarmUp::CWarmUp( RayEditor::CEditorDocument &oDocument )
    : m_oTimer( this ), m_bOn( false ), m_oDocument( oDocument ), m_pProcess( NULL )
{
    Bind( wxEVT_TIMER, &CWarmUp::OnTimer, this );
}

CWarmUp::~CWarmUp( void )
{
    Stop();
}

void CWarmUp::SceneChanged( void )
{
    if ( m_bOn )
        m_oTimer.StartOnce( PAUSE );
}

void CWarmUp::SetOn( bool bOn )
{
    m_bOn = bOn;
    if ( m_bOn )
        SceneChanged();
    else
        Stop();
}

void CWarmUp::Stop( void )
{
    m_oTimer.Stop();
    if ( m_pProcess == NULL )
        return;

    CWarmUpProcess *pProcess = m_pProcess;

    m_pProcess = NULL;
    pProcess->m_pOwner = NULL;
        // It only writes to the driver's cache, which is made to survive it.
    wxProcess::Kill( (int)pProcess->GetPid(), wxSIGKILL );
    wxRemoveFile( pProcess->m_strFile );
    if ( m_fnStatus )
        m_fnStatus( "" );
}

void CWarmUp::OnTimer( wxTimerEvent & )
{
    if ( ! m_bOn )
        return;

    std::string strScene = m_oDocument.Scene().ToJson( TRUE );
    std::string strMix = RayEditor::ProgramMix( strScene );

    if ( strMix.empty() || m_astrDone.count( strMix ) || ( m_pProcess && strMix == m_strMix ) )
        return;
    Stop();
    Start( strScene, strMix );
}

void CWarmUp::Start( const std::string &strScene, const std::string &strMix )
{
    wxString    strFile = wxFileName::CreateTempFileName( "ray-warm-up" );

    if ( strFile.IsEmpty() )
        return;

    wxFFile     oFile( strFile, "wb" );
    bool        bWritten = oFile.IsOpened() && oFile.Write( strScene.data(), strScene.size() ) == strScene.size() && oFile.Close();

    if ( ! bWritten )
    {
        wxRemoveFile( strFile );
        return;
    }

    CWarmUpProcess *pProcess = new CWarmUpProcess( this, strFile );
    wxString        strProgram = wxStandardPaths::Get().GetExecutablePath();
    const wchar_t  *astrCommand[ 4 ];
    std::wstring    strProgramWide = strProgram.ToStdWstring();
    std::wstring    strFileWide = strFile.ToStdWstring();

    astrCommand[ 0 ] = strProgramWide.c_str();
    astrCommand[ 1 ] = L"--warm-up";
    astrCommand[ 2 ] = strFileWide.c_str();
    astrCommand[ 3 ] = NULL;
    if ( wxExecute( astrCommand, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, pProcess ) == 0 )
    {
        wxRemoveFile( strFile );
        delete pProcess;
        return;
    }
    m_pProcess = pProcess;
    m_strMix = strMix;
    if ( m_fnStatus )
        m_fnStatus( "Compiling the GPU's program for this scene in the background..." );
}

void CWarmUp::Ended( int nStatus )
{
    m_pProcess = NULL;
        // One that failed (no GPU, or a scene it can't render) isn't tried
        // again until the scene changes in kind.
    m_astrDone.insert( m_strMix );
    if ( m_fnStatus )
        m_fnStatus( ( nStatus == 0 ) ? wxString( "The GPU's program for this scene is ready" ) : wxString() );
}
