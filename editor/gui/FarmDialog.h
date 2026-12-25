/*************************************************************************
*   CFarmDialog                                                          *
*                                                                        *
*   Which render farm the scene editor renders on (Render > On the       *
*   Render Farm, 1.7.2): its name, this editor's priority on engines     *
*   that have other renders, and engines to ask by address, for machines *
*   beyond a router. Kept from one run of the editor to the next.        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __FARMDIALOG_H__
#define __FARMDIALOG_H__

#include "SocketTaskMaster.h"

#include <wx/dialog.h>

class wxSpinCtrl;
class wxTextCtrl;

class CFarmDialog : public wxDialog
{
    protected:
        SFarmRequest            m_oFarm;
        wxTextCtrl             *m_pName;
        wxSpinCtrl             *m_pPriority;
        wxTextCtrl             *m_pEngines;

            /// Whether what was typed will do; says why not.
        virtual bool            Validate( void ) override;

    public:
                                CFarmDialog( wxWindow *pParent, const SFarmRequest &oFarm );

        SFarmRequest            GetFarm( void ) const;

            /// The user's settings, from the last run.
        static SFarmRequest     Load( void );
        static void             Save( const SFarmRequest &oFarm );
};

#endif // __FARMDIALOG_H__
