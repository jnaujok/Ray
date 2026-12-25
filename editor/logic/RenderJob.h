/*************************************************************************
*   CRenderJob                                                           *
*                                                                        *
*   The scene editor's Render button: ray-traces the editor's view (or   *
*   the scene's own camera) on worker threads with the tracer's own      *
*   task master, progressively: a pixel in every 16 by 16 block first,   *
*   drawn as the whole block, then 8 by 8, 4 by 4, 2 by 2 and every      *
*   pixel, each with the scene's own sampler, so the whole picture shows *
*   at once and sharpens. The window copies the pixels as they arrive    *
*   and shows them over the view.                                        *
*   Stopping it (when the view moves or the scene changes) ends the      *
*   trace within a tile.                                                 *
*   It renders on the CPU's threads, the GPU, or the GPU beside the      *
*   threads (2026-alpha-0.38.5.3), where the build has the GPU backend   *
*   and the GPU can render the scene; else on the CPU, saying why. Or on *
*   the render farm (1.7.2), its engines drawing the same passes; with   *
*   no engine to be had, on the CPU, saying why.                         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __RENDERJOB_H__
#define __RENDERJOB_H__

#include "EditorMath.h"
#include "SocketTaskMaster.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class CScene;

namespace RayEditor
{
    class CViewCamera;

    class CRenderJob
    {
        public:
            struct SRequest
            {
                bool        bSceneCamera = false;   // the scene's camera (and lens), not the view's
                SVec3       oEye, oTarget, oUp;     // the view, when not the scene's camera
                double      nFovY = 40.0;
                int         nWidth = 320;
                int         nHeight = 240;
                bool        bProgressive = true;    // coarse to fine; false: top-down tiles
                int         nThreads = 0;           // 0: one a processor
                int         nDevice = 0;            // RayDevice::EDevice: cpu, cuda, hybrid, auto or farm
                SFarmRequest oFarm;                 // with farm: which, and how
            };

                /// Fills a request for a view of a size.
            static SRequest ForView( const CViewCamera &oView, int nWidth, int nHeight );

        protected:
            std::string                 m_strScene;         // the scene as compact JSON, with its files' data
            SRequest                    m_oRequest;
            std::thread                 m_oThread;
            std::atomic<bool>           m_bStop;
            std::atomic<bool>           m_bRunning;
            std::atomic<bool>           m_bDone;
            std::atomic<int>            m_nPass;            // the pass being traced, from 1 (0 before the first)
            std::atomic<int>            m_nPasses;          // how many there are
            std::atomic<unsigned>       m_nVersion;         // goes up with every pixel written

            mutable std::mutex          m_oPixelsLock;
            std::vector<unsigned char>  m_abPixels;         // the full image, three bytes a pixel
            std::string                 m_strError;
            std::string                 m_strDevice;        // what the render runs on, and why

            std::mutex                  m_oMasterLock;
            CTaskMaster                *m_pMaster;          // while a trace runs

            void                        Run( void );
            void                        SetDevice( const std::string &strDevice );
                // Builds the scene to trace: the editor's view put in and the
                // image size set.
            bool                        TraceScene( CScene &oScene, std::string &strError );

        public:
                                        CRenderJob( void );
                                       ~CRenderJob( void );

                /// Starts a render of oScene (copied now, so the editor can go
                /// on changing it). Stops any render already going.
            bool                        Start( CScene &oScene, const SRequest &oRequest, std::string &strError );
                /// Stops the render, waiting for its threads to finish.
            void                        Stop( void );

            bool                        IsRunning( void ) const { return m_bRunning; }
                /// Whether every pass finished.
            bool                        IsDone( void ) const { return m_bDone; }
                /// The pass being traced (the last once done), from 1, of
                /// GetPassCount: 16 by 16 blocks first, every pixel last.
            int                         GetPass( void ) const { return m_nPass; }
            int                         GetPassCount( void ) const { return m_nPasses; }
                /// The size of the blocks pass nPass draws (1: every pixel).
            static int                  PassBlock( int nPass, int nPasses ) { return 1 << ( nPasses - nPass ); }
            unsigned                    GetVersion( void ) const { return m_nVersion; }
            int                         GetWidth( void ) const { return m_oRequest.nWidth; }
            int                         GetHeight( void ) const { return m_oRequest.nHeight; }
            std::string                 GetError( void ) const;
                /// What the render runs on: "CPU", "GPU", "GPU and CPU" or
                /// "the farm (2 engines, 24 threads)",
                /// and, if it isn't what was asked for, why ("CPU (...)").
            std::string                 GetDevice( void ) const;
                /// A copy of the image so far, three bytes a pixel, rows from
                /// the top.
            void                        CopyPixels( std::vector<unsigned char> &abOut ) const;

                /// For the image file the passes write into.
            void                        PutPixel( int nX, int nY, unsigned char nR, unsigned char nG, unsigned char nB );
    };

        /// The scene object (its number) under a pixel of the view, or -1:
        /// the tracer's own hit test, so it picks what a render shows there.
    int     PickObject( CScene &oScene, const CViewCamera &oView, double nX, double nY, int nWidth, int nHeight );
        /// The same, and where its ray meets the object (oPoint), for a
        /// drag to start from.
    int     PickObject( CScene &oScene, const CViewCamera &oView, double nX, double nY, int nWidth, int nHeight, SVec3 &oPoint );

        /// Where the ray through pixel (nX, nY) meets the plane a drag moves
        /// an object in: level through oAnchor (bVertical false), so the
        /// object slides over the floor, or upright through oAnchor and
        /// facing the view (bVertical true), so it goes straight up or down
        /// (oPoint then differs from oAnchor in y only). FALSE where the ray
        /// misses the plane, runs nearly along it or meets it behind the eye
        /// or further than nMaximum away.
    bool    DragPoint( const CViewCamera &oView, double nX, double nY, int nWidth, int nHeight, const SVec3 &oAnchor,
                       bool bVertical, double nMaximum, SVec3 &oPoint );
}

#endif // __RENDERJOB_H__
