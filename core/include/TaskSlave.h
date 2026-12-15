#ifndef __TASKSLAVE_H__
#define __TASKSLAVE_H__

#include "Globals.h"
#include "TileTracer.h"
#include "RenderBackend.h"

#include "Threading/Mutex.h"
#include "Threading/Semaphore.h"

#include <memory>
#include <stdint.h>
#include <vector>

class CScene;

    // Steps a scene shared by several tasks to another frame (CScene::
    // SetFrame) once none of them traces it: each task Passes the gate, and
    // the last to come steps the scene while the others wait, so no ray is
    // ever traced in a scene being changed.
class CFrameGate
{
    protected:
        IASLib::CMutex          m_mutex;
        IASLib::CSemaphore      m_semStepped;
        int                     m_nExpected;
        int                     m_nArrived;
        BOOL                    m_bStepped;

    public:
        explicit                CFrameGate( int nExpected ) :
                                    m_semStepped( 0 ), m_nExpected( nExpected ), m_nArrived( 0 ), m_bStepped( FALSE ) {}
            /// Waits for the other tasks, then FALSE if the scene couldn't
            /// step there.
        BOOL                    Pass( CScene &oScene, FLT nFrame );
};

    // A tracing task. It pulls its work from the master: once it has the
    // scene it asks for a tile, traces it, sends the pixels back and asks
    // for the next, until the master tells it to stop. A new scene can come
    // at any time; the task answers it with a request.
class CTaskSlave
{
    public:
            // What FromMaster got.
        enum EMessage
        {
            FROM_MASTER_ERROR,      // the connection failed, or the message was bad
            FROM_MASTER_SCENE,
            FROM_MASTER_TILE,
            FROM_MASTER_STOP,
            FROM_MASTER_FRAME       // the scene steps to another frame (m_nFrame, through m_pGate)
        };

    protected:
            // What FROM_MASTER_FRAME brings: the frame, and the gate the
            // engine's tasks pass together.
        FLT                         m_nFrame = 0.0;
        std::shared_ptr<CFrameGate> m_pGate;
        long long           m_nTilesTraced;
        long long           m_nRaysTraced;

    public:
                            CTaskSlave( void ) : m_nTilesTraced( 0 ), m_nRaysTraced( 0 ) {}
        virtual            ~CTaskSlave( void ) {}

            /// Pulls and traces tiles until told to stop. Returns FALSE if it
            /// stopped because something failed.
        virtual BOOL        RunEngine( void );

            /// Waits for the master's next message. A scene comes in pScene,
            /// read and prepared to trace (CScene::PrepareToTrace), and may be
            /// shared with other tasks: tracing only reads it. A tile comes in
            /// oTile and nTrace.
        virtual EMessage    FromMaster( std::shared_ptr<CScene> &pScene, STile &oTile, uint32_t &nTrace ) = 0;
            /// Asks the master for a tile.
        virtual BOOL        RequestWork( void ) = 0;
            /// Sends a traced tile's pixels.
        virtual BOOL        PixelsToMaster( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors ) = 0;
            /// What traces this task's tiles: the CPU tracer, unless a
            /// subclass gives the task the GPU (RenderBackend.h).
        virtual IRenderBackend *MakeBackend( void ) { return new CCpuBackend; }

        long long           GetTilesTraced( void ) const { return m_nTilesTraced; }
        long long           GetRaysTraced( void ) const { return m_nRaysTraced; }
};

#endif
