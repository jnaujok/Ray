/*************************************************************************
*   CFilmDialog                                                          *
*                                                                        *
*   ray-editor's Film and Lab dialog (2026-alpha-0.38.4.22.2): whether   *
*   the scene's camera records on film, its stock, a color print's       *
*   layers and the lab's processes. The logic is RayEditor's             *
*   FilmSettings, which editor_test checks.                              *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __FILMDIALOG_H__
#define __FILMDIALOG_H__

#include "FilmSettings.h"

#include <wx/dialog.h>

#include <vector>

class wxCheckBox;
class wxChoice;
class wxSpinCtrlDouble;
class wxStaticText;

class CFilmDialog : public wxDialog
{
    protected:
        wxCheckBox                     *m_pFilm;
        wxChoice                       *m_pStock;
        wxStaticText                   *m_pDescription;
        std::vector<wxSpinCtrlDouble *> m_apValues;
        std::vector<std::string>        m_astrStocks;
        std::vector<std::string>        m_astrDescriptions;

        void                            Enable( void );
        void                            OnReset( wxCommandEvent &oEvent );

    public:
                                        CFilmDialog( wxWindow *pParent, const RayEditor::SFilm &oFilm );

        RayEditor::SFilm                GetFilm( void ) const;
};

#endif // __FILMDIALOG_H__
