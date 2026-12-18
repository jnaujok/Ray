// wxWidgets first: on Windows it must include <windows.h> with GDI (for
// OpenGL), before IASLib includes a lean one.
#include <wx/wx.h>

#include "FilmDialog.h"

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/statbox.h>
#include <wx/stattext.h>

#include <map>

using namespace RayEditor;

CFilmDialog::CFilmDialog( wxWindow *pParent, const SFilm &oFilm )
    : wxDialog( pParent, wxID_ANY, "Film and Lab", wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER )
{
    const std::vector<SFilmSetting>    &aoSettings = FilmSettings();
    wxBoxSizer                         *pSizer = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer                         *pStockRow = new wxBoxSizer( wxHORIZONTAL );
    wxArrayString                       astrChoices;
    int                                 nSelected = 0;

    FilmStocks( m_astrStocks, m_astrDescriptions );
    for ( size_t nIndex = 0; nIndex < m_astrStocks.size(); nIndex++ )
    {
        astrChoices.Add( wxString::FromUTF8( m_astrStocks[ nIndex ].c_str() ) );
        if ( m_astrStocks[ nIndex ] == oFilm.strStock )
            nSelected = (int)nIndex;
    }

    m_pFilm = new wxCheckBox( this, wxID_ANY, "Record on film (the camera's color model)" );
    m_pFilm->SetValue( oFilm.bFilm );
    pSizer->Add( m_pFilm, 0, wxALL, 8 );

    m_pStock = new wxChoice( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, astrChoices );
    m_pStock->SetSelection( nSelected );
    pStockRow->Add( new wxStaticText( this, wxID_ANY, "Stock" ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8 );
    pStockRow->Add( m_pStock, 1 );
    pSizer->Add( pStockRow, 0, wxEXPAND | wxLEFT | wxRIGHT, 8 );
    m_pDescription = new wxStaticText( this, wxID_ANY, wxEmptyString );
    pSizer->Add( m_pDescription, 0, wxEXPAND | wxALL, 8 );

        // A box of spin controls for each group, in the table's order.
    std::map<std::string, wxFlexGridSizer *> mapGroups;

    for ( size_t nIndex = 0; nIndex < aoSettings.size(); nIndex++ )
    {
        const SFilmSetting &oSetting = aoSettings[ nIndex ];
        wxFlexGridSizer    *pGrid = mapGroups[ oSetting.strGroup ];

        if ( ! pGrid )
        {
            wxStaticBoxSizer *pBox = new wxStaticBoxSizer( wxVERTICAL, this, oSetting.strGroup );

            pGrid = new wxFlexGridSizer( 2, 4, 8 );
            pGrid->AddGrowableCol( 1 );
            pBox->Add( pGrid, 0, wxEXPAND | wxALL, 6 );
            pSizer->Add( pBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8 );
            mapGroups[ oSetting.strGroup ] = pGrid;
        }

        double              nStep = ( oSetting.nHigh > 10.0 ) ? 1.0 : 0.05;
        double              nValue = ( nIndex < oFilm.anValues.size() ) ? oFilm.anValues[ nIndex ] : oSetting.nDefault;
        wxSpinCtrlDouble   *pValue = new wxSpinCtrlDouble( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                                           wxSP_ARROW_KEYS, oSetting.nLow, oSetting.nHigh, nValue, nStep );
        wxStaticText       *pLabel = new wxStaticText( this, wxID_ANY, oSetting.strLabel );

        pValue->SetDigits( ( nStep < 1.0 ) ? 2 : 0 );
        pLabel->SetToolTip( wxString::FromUTF8( oSetting.strHelp ) );
        pValue->SetToolTip( wxString::FromUTF8( oSetting.strHelp ) );
        pGrid->Add( pLabel, 0, wxALIGN_CENTER_VERTICAL );
        pGrid->Add( pValue, 1, wxEXPAND );
        m_apValues.push_back( pValue );
    }

    wxBoxSizer *pButtons = new wxBoxSizer( wxHORIZONTAL );
    wxButton   *pReset = new wxButton( this, wxID_ANY, "As the Stock Comes" );

    pButtons->Add( pReset, 0, wxRIGHT, 8 );
    pButtons->AddStretchSpacer();
    pButtons->Add( CreateButtonSizer( wxOK | wxCANCEL ), 0 );
    pSizer->Add( pButtons, 0, wxEXPAND | wxALL, 8 );
    SetSizerAndFit( pSizer );

    m_pFilm->Bind( wxEVT_CHECKBOX, [ this ]( wxCommandEvent & ) { Enable(); } );
    m_pStock->Bind( wxEVT_CHOICE, [ this ]( wxCommandEvent & ) { Enable(); } );
    pReset->Bind( wxEVT_BUTTON, &CFilmDialog::OnReset, this );
    Enable();
}

void CFilmDialog::Enable( void )
{
    bool    bFilm = m_pFilm->GetValue();
    int     nStock = m_pStock->GetSelection();

    m_pStock->Enable( bFilm );
    for ( wxSpinCtrlDouble *pValue : m_apValues )
        pValue->Enable( bFilm );
    m_pDescription->SetLabel( ( nStock >= 0 && nStock < (int)m_astrDescriptions.size() ) ?
                              wxString::FromUTF8( m_astrDescriptions[ nStock ].c_str() ) : wxString() );
    m_pDescription->Wrap( 420 );
    Layout();
}

void CFilmDialog::OnReset( wxCommandEvent & )
{
    const std::vector<SFilmSetting> &aoSettings = FilmSettings();

    for ( size_t nIndex = 0; nIndex < aoSettings.size() && nIndex < m_apValues.size(); nIndex++ )
        m_apValues[ nIndex ]->SetValue( aoSettings[ nIndex ].nDefault );
}

SFilm CFilmDialog::GetFilm( void ) const
{
    SFilm   oFilm;
    int     nStock = m_pStock->GetSelection();

    oFilm.bFilm = m_pFilm->GetValue();
    oFilm.strStock = ( nStock >= 0 && nStock < (int)m_astrStocks.size() ) ? m_astrStocks[ nStock ] : std::string();
    for ( wxSpinCtrlDouble *pValue : m_apValues )
        oFilm.anValues.push_back( pValue->GetValue() );
    return oFilm;
}
