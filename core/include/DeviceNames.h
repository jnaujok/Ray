/*************************************************************************
*   RayDevice: the names                                                 *
*                                                                        *
*   The devices a scene can ask to be traced on, by name, as the         *
*   settings read and write them ("device"). Only the names: which of    *
*   them this machine and build can use, and the backends themselves,    *
*   are the renderer's (RenderBackend.h).                                *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __DEVICENAMES_H__
#define __DEVICENAMES_H__

#include "Globals.h"

namespace RayDevice
{
    enum EDevice
    {
        DEVICE_CPU = 0,
        DEVICE_CUDA = 1,
        DEVICE_AUTO = 2,
        DEVICE_HYBRID = 3,      // the GPU as one tile engine beside CPU threads (2026-alpha-0.38.5.1)
        DEVICE_FARM = 4         // other machines' standing engines (1.7.2): for CFrameRenderer and the editor, whose
                                // task master it is; Parse and Choose don't take it
    };

        /// "cpu", "cuda", "auto" or "hybrid" into nDevice; FALSE for
        /// anything else.
    BOOL            Parse( const char *strName, int &nDevice );
    const char     *Name( int nDevice );
}

#endif // __DEVICENAMES_H__
