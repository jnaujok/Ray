/*************************************************************************
*   CWarmUp                                                              *
*                                                                        *
*   Compiles the GPU's program for the scene in the background as it is  *
*   edited (1.1.4), so a render on the GPU needn't wait for it. When an  *
*   edit has changed the kinds of things in the scene (ProgramMix), and  *
*   no other has followed for a moment, it runs ray-editor --warm-up on  *
*   a copy of the scene, ending the one before if it is still going. The *
*   driver keeps the program for the editor's render to find.            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __WARMUP_H__
#define __WARMUP_H__

#include "EditorDocument.h"

#include <wx/event.h>
#include <wx/string.h>
#include <wx/timer.h>

#include <functional>
#include <set>
#include <string>

class CWarmUpProcess;

class CWarmUp : public wxEvtHandler
{
    protected:
        wxTimer                 m_oTimer;
        bool                    m_bOn;              // the menu's switch, and the GPU picked to render on
        RayEditor::CEditorDocument &m_oDocument;
        CWarmUpProcess         *m_pProcess;         // the one going, or NULL
        std::string             m_strMix;           // what it is compiling for
        std::set<std::string>   m_astrDone;         // the mixes compiled since the editor started

        void            OnTimer( wxTimerEvent &oEvent );
        void            Start( const std::string &strScene, const std::string &strMix );

    public:
                        CWarmUp( RayEditor::CEditorDocument &oDocument );
        virtual        ~CWarmUp( void );

            /// The document's scene was changed (or is another): compiles for
            /// it once the edits pause.
        void            SceneChanged( void );
            /// Turns it on or off; off ends the compile going.
        void            SetOn( bool bOn );
            /// Ends the compile going, if any.
        void            Stop( void );
            /// The process ended (CWarmUpProcess).
        void            Ended( int nStatus );

            /// Told what it is doing, for the status bar.
        std::function<void( const wxString & )> m_fnStatus;
};

#endif // __WARMUP_H__
