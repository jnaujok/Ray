/*************************************************************************
*   IRenderBackend                                                       *
*                                                                        *
*   What traces a task's tiles (2026-alpha-0.38.1): the CPU tracer       *
*   (CCpuBackend, CTileTracer behind it) or, in a build with             *
*   -DRAY_CUDA=ON, the GPU. A task (CTaskSlave) gets its scene, has its  *
*   backend prepare for it, then has it trace each tile it is given;     *
*   either backend hands back the tile's pixels as CTileTracer does      *
*   (linear doubles, row by row), so the master writes them the same     *
*   way, and CPU threads and a GPU can share one frame.                  *
*                                                                        *
*   RayDevice picks the backend: "cpu" (the default), "cuda", or "auto"  *
*   (the GPU when the build has it, a device is there and the scene's    *
*   snapshot carries everything it needs; else the CPU).                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __RENDERBACKEND_H__
#define __RENDERBACKEND_H__

#include "Globals.h"
#include "TileTracer.h"
#include "RayCounts.h"

#include <memory>
#include <string>
#include <vector>

class CScene;

class IRenderBackend
{
    public:
        virtual                ~IRenderBackend( void ) {}
            /// Its name ("cpu", "cuda").
        virtual const char     *Name( void ) const = 0;
            /// Gets ready to trace oScene (prepared to trace, and only read
            /// from now on). FALSE, with strError, if it can't.
        virtual BOOL            Prepare( CScene &oScene, std::string &strError ) = 0;
            /// Does what Prepare does once for a scene like this one (the
            /// GPU compiles its program for it, and the driver keeps it), so
            /// that a later Prepare is quick, and lets go of the scene.
            /// FALSE, with strError, if it can't.
        virtual BOOL            WarmUp( CScene &oScene, std::string &strError ) { (void)oScene; (void)strError; return TRUE; }
            /// Traces oTile of the scene it was prepared for: anColors gets
            /// its pixels as CTileTracer::Trace gives them. Returns the
            /// number of camera rays, or -1 if it failed (having said why on
            /// stderr); *pCounts, if given, every ray by kind.
        virtual long long       TraceTile( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts ) = 0;
            /// Lets go of the scene it was prepared for (a new one is coming).
        virtual void            Forget( void ) = 0;
};

    // The CPU tracer.
class CCpuBackend : public IRenderBackend
{
    protected:
        CTileTracer             m_oTracer;
    public:
        virtual const char     *Name( void ) const { return "cpu"; }
        virtual BOOL            Prepare( CScene &oScene, std::string &strError ) { (void)oScene; (void)strError; return TRUE; }
        virtual long long       TraceTile( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts )
                                { return m_oTracer.Trace( oScene, oTile, anColors, pCounts ); }
        virtual void            Forget( void ) { m_oTracer.Forget(); }
};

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

        /// Makes a GPU backend: the CUDA module registers it when the build
        /// has one (RAY_CUDA).
    typedef IRenderBackend *( *FMakeBackend )( void );
        /// Whether a GPU can be used: strDevice gets its name, or why not.
    typedef BOOL ( *FProbe )( std::string &strDevice );
    void            RegisterCuda( FMakeBackend fnMake, FProbe fnProbe );
        /// Whether the build has the CUDA backend.
    BOOL            HasCuda( void );
        /// Whether a GPU is there to use: strDevice gets its name, or why not.
    BOOL            ProbeCuda( std::string &strDevice );
        /// A new GPU backend, or NULL (strError says why).
    IRenderBackend *MakeCuda( std::string &strError );
        /// Compiles the GPU's program for a scene as a render of it would,
        /// so the first render needn't wait for it (1.1.4); if the driver has
        /// it already this is quick. Prepares the scene to trace. FALSE, with
        /// strError, if the GPU can't be used or can't render the scene.
    BOOL            WarmUp( CScene &oScene, std::string &strError );
        /// The device a scene is traced on when nAsked is asked for: the CPU
        /// or the GPU. For "cuda" that can't be had (no backend, no device,
        /// a scene it can't carry) it is -1, and for "auto" the CPU; strWhy
        /// says why. "hybrid" is DEVICE_HYBRID when the GPU can trace the
        /// scene, else the CPU alone (strWhy says why).
    int             Choose( int nAsked, CScene &oScene, std::string &strWhy );
}

#endif // __RENDERBACKEND_H__
