/*************************************************************************
*   CThreadTaskMaster                                                    *
*                                                                        *
*   Traces on this machine with one worker thread per task. The workers  *
*   share one copy of the scene (read once a trace from its JSON, with   *
*   its large files beside it), then ask for tiles and trace them        *
*   (making their own camera rays, so the lens's work is spread over the *
*   threads too). Tracing only reads the scene; each task's state (its   *
*   sampler, ray counts) is its own.                                     *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __THREADTASKMASTER_H__
#define __THREADTASKMASTER_H__

#include "TaskMaster.h"
#include "TaskSlave.h"
#include "SceneJson.h"

#include <memory>
#include <string>
#include <vector>

class CThreadTaskMaster : public CTaskMaster
{
    public:
        class CWorker;

    protected:
        std::vector<CWorker *>              m_apWorkers;
        std::shared_ptr<CScene>             m_pScene;           // the workers' one copy of the scene, for trace m_nSceneTrace
        uint32_t                            m_nSceneTrace;
        int                                 m_nGpuTasks = 0;    // the first this many workers trace on the GPU

        virtual BOOL    SceneToTask( int nTask, CScene &oScene );
        virtual BOOL    TileToTask( int nTask, uint32_t nTrace, const STile &oTile );
            // The workers step their one copy to the frame together.
        virtual BOOL    FrameToTask( int nTask, FLT nFrame );
        std::shared_ptr<CFrameGate>         m_pGate;            // this trace's, once one is stepping

            // GPU and CPU workers both (2026-alpha-0.38.5.1).
        virtual BOOL    TaskOnGpu( int nTask ) const { return ( nTask >= 0 && nTask < m_nGpuTasks ) ? TRUE : FALSE; }
        virtual BOOL    TileHasPatches( const STile &oTile );
        virtual int     EngineOf( int nTask ) const;
        virtual std::string EngineName( int nEngine ) const;
        virtual int     EngineTasks( int nEngine ) const;
            // Which blocks of PROBE_BLOCK pixels show a patch surface, found
            // with a ray through each block's middle (and next to such a
            // block, in case it shows at the edge), for the scene of trace
            // m_nProbeTrace; empty if not known.
        static const int                    PROBE_BLOCK = 8;
        std::vector<unsigned char>          m_abPatchBlocks;
        int                                 m_nProbeAcross = 0;
        int                                 m_nProbeDown = 0;
        uint32_t                            m_nProbeTrace = 0;
        long long                           m_nProbeRays = 0;

    public:
            /// The rays the last patch probe traced, and how many of its
            /// blocks show a patch surface.
        long long       GetProbeRays( void ) const { return m_nProbeRays; }
        long long       GetPatchBlocks( void ) const;

    public:
                        CThreadTaskMaster( void );
        virtual        ~CThreadTaskMaster( void );

        virtual BOOL    SpawnTasks( int nTasksToSpawn );
            /// The first nTasks workers SpawnTasks starts trace on the GPU
            /// (RayDevice::MakeCuda), the rest on the CPU. Set it first.
        void            SetGpuTasks( int nTasks ) { m_nGpuTasks = ( nTasks > 0 ) ? nTasks : 0; }
        virtual BOOL    EndTasks( void );

    private:
                        CThreadTaskMaster( const CThreadTaskMaster & );
        CThreadTaskMaster &operator =( const CThreadTaskMaster & );
};

#endif
