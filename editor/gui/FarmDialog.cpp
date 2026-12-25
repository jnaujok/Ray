// wxWidgets first: on Windows it must include <windows.h> with GDI (for
// OpenGL), before IASLib includes a lean one.
#include <wx/wx.h>

#include "FarmDialog.h"
#include "Farm.h"

#include <wx/config.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

CFarmDialog::CFarmDialog( wxWindow *pParent, const SFarmRequest &oFarm )
    : wxDialog( pParent, wxID_ANY, "Render Farm", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
      m_oFarm( oFarm )
{
    wxBoxSizer      *pSizer = new wxBoxSizer( wxVERTICAL );
    wxFlexGridSizer *pGrid = new wxFlexGridSizer( 2, 6, 10 );
    wxStaticText    *pHelp = new wxStaticText( this, wxID_ANY,
        "Renders go to every machine on the local network that runs \"rayengine --serve\" for this farm and has the same farm key." );

    m_pName = new wxTextCtrl( this, wxID_ANY, wxString::FromUTF8( oFarm.strFarm.empty() ? RAY_FARM_DEFAULT : oFarm.strFarm.c_str() ) );
    m_pPriority = new wxSpinCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, RAY_FARM_MOST_PRIORITY,
                                  ( oFarm.nPriority > 0 ) ? oFarm.nPriority : RAY_FARM_PRIORITY );
    m_pEngines = new wxTextCtrl( this, wxID_ANY, wxString::FromUTF8( oFarm.strEngines.c_str() ), wxDefaultPosition, wxSize( 320, -1 ) );
    m_pPriority->SetToolTip( "This editor's share of a machine that has other renders too: 10 gets twice what 5 does" );
    m_pEngines->SetToolTip( "Machines the farm's name doesn't find, such as those beyond a router: host or host:port, with spaces between" );

    pGrid->AddGrowableCol( 1 );
    pGrid->Add( new wxStaticText( this, wxID_ANY, "Farm" ), 0, wxALIGN_CENTER_VERTICAL );
    pGrid->Add( m_pName, 1, wxEXPAND );
    pGrid->Add( new wxStaticText( this, wxID_ANY, "Priority (1 to 10)" ), 0, wxALIGN_CENTER_VERTICAL );
    pGrid->Add( m_pPriority, 0 );
    pGrid->Add( new wxStaticText( this, wxID_ANY, "Other machines" ), 0, wxALIGN_CENTER_VERTICAL );
    pGrid->Add( m_pEngines, 1, wxEXPAND );

    pHelp->Wrap( 440 );
    pSizer->Add( pHelp, 0, wxALL, 10 );
    pSizer->Add( pGrid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10 );
    pSizer->Add( CreateButtonSizer( wxOK | wxCANCEL ), 0, wxEXPAND | wxALL, 10 );
    SetSizerAndFit( pSizer );
}

SFarmRequest CFarmDialog::GetFarm( void ) const
{
    SFarmRequest oFarm = m_oFarm;

    oFarm.strFarm = std::string( wxString( m_pName->GetValue() ).Trim( true ).Trim( false ).ToUTF8() );
    oFarm.nPriority = m_pPriority->GetValue();
    oFarm.strEngines = std::string( m_pEngines->GetValue().ToUTF8() );
    return oFarm;
}

bool CFarmDialog::Validate( void )
{
    SFarmRequest        oFarm = GetFarm();
    CSocketTaskMaster   oMaster;
    std::string         strError;

    if ( ! oFarm.strFarm.empty() && ! RayFarm::IsFarmName( oFarm.strFarm ) )
        strError = "A farm's name is up to 32 letters, digits, - and _.";
    else if ( oMaster.AddEngines( oFarm.strEngines, strError ) )
        return true;
    wxMessageBox( wxString::FromUTF8( strError.c_str() ), "Render Farm", wxOK | wxICON_ERROR, this );
    return false;
}

SFarmRequest CFarmDialog::Load( void )
{
    wxConfigBase   *pConfig = wxConfigBase::Get();
    SFarmRequest    oFarm;

    oFarm.strFarm = std::string( pConfig->Read( "/Farm/Name", wxString() ).ToUTF8() );
    oFarm.strEngines = std::string( pConfig->Read( "/Farm/Engines", wxString() ).ToUTF8() );
    oFarm.nPriority = (int)(std::max)( 0L, (std::min)( pConfig->ReadLong( "/Farm/Priority", 0 ), (long)RAY_FARM_MOST_PRIORITY ) );
    return oFarm;
}

void CFarmDialog::Save( const SFarmRequest &oFarm )
{
    wxConfigBase *pConfig = wxConfigBase::Get();

    pConfig->Write( "/Farm/Name", wxString::FromUTF8( oFarm.strFarm.c_str() ) );
    pConfig->Write( "/Farm/Engines", wxString::FromUTF8( oFarm.strEngines.c_str() ) );
    pConfig->Write( "/Farm/Priority", (long)oFarm.nPriority );
    pConfig->Flush();
}
