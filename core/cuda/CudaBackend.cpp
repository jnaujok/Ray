/*************************************************************************
*   CCudaBackend                                                         *
*                                                                        *
*   The GPU backend (2026-alpha-0.38.2): traces a task's tiles with      *
*   OptiX on an NVIDIA GPU. Prepare flattens the scene (SSceneSnapshot), *
*   uploads it in float, builds the acceleration structures (mesh        *
*   triangles on the hardware's tree, the analytic shapes as custom      *
*   primitives over the shared hit tests) and the pipeline from the      *
*   embedded PTX (PathTracer.cu); TraceTile launches one thread a pixel  *
*   and hands the pixels back as CTileTracer does.                       *
*                                                                        *
*   Built only with -DRAY_CUDA=ON; it registers itself with RayDevice    *
*   (RenderBackend.h) from a static constructor. OptiX comes with the    *
*   NVIDIA driver; its headers are NVIDIA's (fetched by CMake, not kept  *
*   in the repository).                                                  *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "RenderBackend.h"
#include "SceneSnapshot.h"
#include "Passes.h"
#include "Parallel.h"
#include "Scene.h"
#include "GpuTypes.h"
#include "Camera.h"
#include "Sampling.h"
#include "SharedSampling.h"
#include "SharedAdaptive.h"
#include "SharedSpectrum.h"
#include "SharedLocalShapes.h"
#include "Lens.h"
#include "Spectrum.h"
#include "Denoise.h"

#include <cuda_runtime.h>
#include <optix.h>
#include <optix_stubs.h>
#include <optix_function_table_definition.h>
#include <optix_stack_size.h>

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

    // The path tracer's PTX, embedded at build time (PathTracerPtx.cpp).
extern const char   g_acRayPathTracerPtx[];
extern const size_t g_nRayPathTracerPtx;

namespace
{
        // The most threads compiling the GPU's program, and the most tasks
        // one of OptiX's compile tasks may add (it gives about ten).
    const int COMPILE_THREADS = 10;
    const int COMPILE_TASKS = 32;

        // Launches start at this many pixels at a time, so no one launch runs
        // long enough to trip a display's watchdog. While they come back
        // quickly they double, up to the most (1.1.2): the GPU idles at the
        // end of each, waiting for its slowest pixels, so fewer is faster.
    const long long LAUNCH_PIXELS = 32768;
    const long long LAUNCH_PIXELS_MOST = 131072;
    const double    LAUNCH_QUICK = 0.25;    // seconds: a launch under this lets the next be twice as big
    const double    LAUNCH_SLOW = 1.0;      // and one over this, half

        // A launch whose pixels took this long each (the last launch's did)
        // has this many threads at most, which take its pixels one after
        // another (1.3.0); one of fewer pixels than twice the fewest goes as
        // before, a thread a pixel.
    const double    PULL_PIXEL_SECONDS = 2.0e-6;
    const int       PULL_THREADS = 16384;
    const long long PULL_FEWEST = 4096;

    std::string CudaError( const char *strWhat, cudaError_t nError )
    {
        return std::string( strWhat ) + ": " + cudaGetErrorString( nError );
    }

    std::string OptixError( const char *strWhat, OptixResult nResult )
    {
        return std::string( strWhat ) + ": " + optixGetErrorName( nResult );
    }

#define RAY_CUDA_TRY( call, what ) do { cudaError_t nError_ = ( call ); if ( nError_ != cudaSuccess ) { strError = CudaError( what, nError_ ); return FALSE; } } while ( 0 )
#define RAY_OPTIX_TRY( call, what ) do { OptixResult nResult_ = ( call ); if ( nResult_ != OPTIX_SUCCESS ) { strError = OptixError( what, nResult_ ); return FALSE; } } while ( 0 )

        // A buffer on the device.
    struct SDeviceBuffer
    {
        void   *pData = NULL;
        size_t  nBytes = 0;

        ~SDeviceBuffer( void ) { Free(); }
        void    Free( void )
        {
            if ( pData )
                cudaFree( pData );
            pData = NULL;
            nBytes = 0;
        }
        BOOL    Alloc( size_t nSize, std::string &strError )
        {
            Free();
            if ( nSize == 0 )
                return TRUE;
            RAY_CUDA_TRY( cudaMalloc( &pData, nSize ), "cudaMalloc" );
            nBytes = nSize;
            return TRUE;
        }
        BOOL    Upload( const void *pFrom, size_t nSize, std::string &strError )
        {
            if ( ! Alloc( nSize, strError ) )
                return FALSE;
            if ( nSize )
                RAY_CUDA_TRY( cudaMemcpy( pData, pFrom, nSize, cudaMemcpyHostToDevice ), "cudaMemcpy" );
            return TRUE;
        }
        CUdeviceptr Pointer( void ) const { return (CUdeviceptr)pData; }
    };

    template <class T> BOOL UploadVector( SDeviceBuffer &oBuffer, const std::vector<T> &aoFrom, std::string &strError )
    {
        return oBuffer.Upload( aoFrom.empty() ? NULL : &aoFrom[ 0 ], aoFrom.size() * sizeof( T ), strError );
    }

        // Adds how long it lived to a total.
    struct STimer
    {
        double                               &dTotal;
        std::chrono::steady_clock::time_point oStart = std::chrono::steady_clock::now();

        explicit STimer( double &dTo ) : dTotal( dTo ) {}
        ~STimer( void ) { dTotal += std::chrono::duration<double>( std::chrono::steady_clock::now() - oStart ).count(); }
    };

    struct alignas( OPTIX_SBT_RECORD_ALIGNMENT ) SRecord
    {
        char    acHeader[ OPTIX_SBT_RECORD_HEADER_SIZE ];
    };

    RayGpu::GScalar Scalar( const RaySnapshot::SScalar &oFrom )
    {
        RayGpu::GScalar oTo;

        oTo.nValue = (float)oFrom.nValue;
        oTo.nTexture = oFrom.nTexture;
        oTo.nChannel = oFrom.nChannel;
        oTo.nScale = (float)oFrom.nScale;
        oTo.nOffset = (float)oFrom.nOffset;
        oTo.nMin = (float)( ( oFrom.nMin < -3e38 ) ? -3e38 : oFrom.nMin );
        oTo.nMax = (float)( ( oFrom.nMax > 3e38 ) ? 3e38 : oFrom.nMax );
        return oTo;
    }

    void Copy3( float anTo[ 3 ], const double anFrom[ 3 ] )
    {
        for ( int nIndex = 0; nIndex < 3; nIndex++ )
            anTo[ nIndex ] = (float)anFrom[ nIndex ];
    }

        // OptiX is started once a process.
    std::mutex  s_oStartLock;
    int         s_nStarted = 0;     // 1: started, -1: failed
    std::string s_strStartError;

    BOOL StartOptix( std::string &strError )
    {
        std::lock_guard<std::mutex> oLock( s_oStartLock );

        if ( s_nStarted == 0 )
        {
            int         nDevices = 0;
            cudaError_t nError = cudaGetDeviceCount( &nDevices );

            if ( nError != cudaSuccess || nDevices == 0 )
            {
                s_strStartError = ( nError != cudaSuccess ) ? CudaError( "no CUDA device", nError ) : "no CUDA device";
                s_nStarted = -1;
            }
            else
            {
                    // Waiting on the GPU sleeps, rather than spinning a CPU
                    // core that CPU tasks tracing beside it could use.
                cudaSetDeviceFlags( cudaDeviceScheduleBlockingSync );

                OptixResult nResult = optixInit();

                if ( nResult != OPTIX_SUCCESS )
                {
                    s_strStartError = OptixError( "OptiX didn't start (the driver may be too old for OptiX 9.0, which needs R570)", nResult );
                    s_nStarted = -1;
                }
                else
                    s_nStarted = 1;
            }
        }
        strError = s_strStartError;
        return ( s_nStarted > 0 ) ? TRUE : FALSE;
    }
}

class CCudaBackend : public IRenderBackend
{
    protected:
        OptixDeviceContext      m_pContext = NULL;
        OptixModule             m_pModule = NULL;
        OptixModule             m_pCurveModule = NULL;      // OptiX's own curve test, in a scene with curves (1.8.1)
        OptixProgramGroup       m_apGroups[ 5 ] = { NULL, NULL, NULL, NULL, NULL };   // raygen, miss, triangles, analytic, curves
        BOOL                    m_bCurves = FALSE;          // the scene has curves: the pipeline takes them
        BOOL                    m_bCurvePipeline = FALSE;   // and the pipeline made does
        OptixPipeline           m_pPipeline = NULL;
        std::string             m_strBound;                 // the settings compiled into it (BoundValues)
        CUstream                m_pStream = NULL;
        SDeviceBuffer           m_oRaygen;
        SDeviceBuffer           m_oMiss;
        SDeviceBuffer           m_oHits;
        OptixShaderBindingTable m_oTable;

            // The scene.
        SDeviceBuffer           m_oShapes;
        SDeviceBuffer           m_oMaterials;
        SDeviceBuffer           m_oTriangles;
        SDeviceBuffer           m_oPoints;
        SDeviceBuffer           m_oFaceNormals;
        SDeviceBuffer           m_oPointNormals;
        SDeviceBuffer           m_oAreaSums;
        SDeviceBuffer           m_oSpines;
        SDeviceBuffer           m_oCsgParts;
        SDeviceBuffer           m_oLathes;
        SDeviceBuffer           m_oLathePieces;
        SDeviceBuffer           m_oLatheRegion;
        SDeviceBuffer           m_oBlobs;
        SDeviceBuffer           m_oBlobBalls;
        SDeviceBuffer           m_oImplicits;
        SDeviceBuffer           m_oImplicitOps;
        SDeviceBuffer           m_oBeziers;
        SDeviceBuffer           m_oBezierPatches;
        SDeviceBuffer           m_oBezierPoints;
        SDeviceBuffer           m_oBezierPointsF;
        SDeviceBuffer           m_oBezierPieces;
        SDeviceBuffer           m_oBezierNodes;
        SDeviceBuffer           m_oBezierOrder;
        SDeviceBuffer           m_oCurves;
        SDeviceBuffer           m_oCurvePoints;
        SDeviceBuffer           m_oCurveStrand;
        SDeviceBuffer           m_oCurveHairs;
        float                   m_anCurveLow[ 3 ];      // what the curves' trees hold
        float                   m_anCurveHigh[ 3 ];
        std::vector< std::unique_ptr<SDeviceBuffer> > m_apCurveTrees;  // one, or for very many, several
        SDeviceBuffer           m_oTriangleShape;
        SDeviceBuffer           m_oPointUVs;
        SDeviceBuffer           m_oSkyPixels;
        SDeviceBuffer           m_oImages;
        SDeviceBuffer           m_oSkyMap;
        SDeviceBuffer           m_oAimRows;
        SDeviceBuffer           m_oAimCells;
        SDeviceBuffer           m_oCurveRoots;
        SDeviceBuffer           m_oAnalytic;
        SDeviceBuffer           m_oAnalyticPiece;
        SDeviceBuffer           m_oLights;
        SDeviceBuffer           m_oGlowing;
        SDeviceBuffer           m_oObjects;
        SDeviceBuffer           m_oPhotonsAt;
        SDeviceBuffer           m_oStackBlocks;     // rays still to trace past a thread's own few (1.1.14)
        SDeviceBuffer           m_oStackTaken;
        SDeviceBuffer           m_oTaken;               // a pulled launch's next, and whether each of its pixels is taken
        SDeviceBuffer           m_oPhotons;
        SDeviceBuffer           m_oPhotonCells;
        SDeviceBuffer           m_oTextures;
        SDeviceBuffer           m_oBumps;
        SDeviceBuffer           m_oScalars;
        SDeviceBuffer           m_oHazes;
        SDeviceBuffer           m_oColorSettings;
        SDeviceBuffer           m_oMaterialSets;
        SDeviceBuffer           m_oTriangleSets;
        SDeviceBuffer           m_oCavityPairs;
        SDeviceBuffer           m_oCavityValues;
        SDeviceBuffer           m_oMipPixels;
        SDeviceBuffer           m_oFaceColors;
        SDeviceBuffer           m_oCutouts;
        SDeviceBuffer           m_oModelImages;
        SDeviceBuffer           m_oFaceImages;
        SDeviceBuffer           m_oFaceImageUVs;
        SDeviceBuffer           m_oFaceFactors;
        SDeviceBuffer           m_oFaceAlpha;
        SDeviceBuffer           m_oRestPoints;
        SDeviceBuffer           m_oTextureChildren;
        SDeviceBuffer           m_oFilmWavelengths;
        SDeviceBuffer           m_oFilmWeights;
        SDeviceBuffer           m_oSheenTable;
        SDeviceBuffer           m_oAdaptiveFactor;
        SDeviceBuffer           m_oTextureWeights;
        SDeviceBuffer           m_oPermute;
        SDeviceBuffer           m_oRampColors;
        SDeviceBuffer           m_oProfileTables;
        SDeviceBuffer           m_oTriangleTree;
        SDeviceBuffer           m_oAnalyticTree;
        SDeviceBuffer           m_oAabbs;
        SDeviceBuffer           m_oInstances;
        SDeviceBuffer           m_oTopTree;
        SDeviceBuffer           m_oParams;
        SDeviceBuffer           m_oColors;
        SDeviceBuffer           m_oPasses;
        SDeviceBuffer           m_oPixels;
        SDeviceBuffer           m_oCounts;
        SDeviceBuffer           m_oPrimary;
        SDeviceBuffer           m_oLens;            // a real lens traced on the GPU: its record and lists
        SDeviceBuffer           m_oLensSurfaces;
        SDeviceBuffer           m_oLensPupils;
        SDeviceBuffer           m_aoLensPass[ 4 ];
        BOOL                    m_bLens = FALSE;
        int                     m_nChannels = 1;
        int                     m_nHazes = 0;
        int                     m_bHaze = 0;
        RayGpu::GLaunch         m_oLaunch;
        BOOL                    m_bPrepared = FALSE;
            // What another frame of the scene's animation may have (BoundValues):
            // a camera moving while the shutter is open, and photons (the
            // caustics are on, and an animated object may bring some).
        BOOL                    m_bMayMove = FALSE;
        BOOL                    m_bMayFocus = FALSE;

        BOOL                    MakeContext( std::string &strError );
        void                    BoundValues( std::vector<OptixModuleCompileBoundValueEntry> &aoBound );
        void                    DropPipeline( void );
        OptixResult             CompileModule( const OptixModuleCompileOptions &oModuleOptions, const OptixPipelineCompileOptions &oPipelineOptions,
                                               char *strLog, size_t &nLog );
        BOOL                    MakePipeline( std::string &strError );
        BOOL                    MakeStackBlocks( std::string &strError );
        BOOL                    BuildTree( OptixBuildInput &oInput, SDeviceBuffer &oTree, OptixTraversableHandle &nHandle, std::string &strError );
        BOOL                    BuildCurveTree( const SSceneSnapshot &oSnapshot, const std::vector<RayShared::SCurveRecord> &aoCurves, size_t nFirst,
                                                size_t nCount, SDeviceBuffer &oTree, OptixTraversableHandle &nHandle, std::string &strError );
        BOOL                    UploadHairs( const SSceneSnapshot &oSnapshot, std::vector<RayShared::SCurveRecord> &aoCurves, std::string &strError );
        BOOL                    Upload( const SSceneSnapshot &oSnapshot, std::string &strError );
        BOOL                    UploadScene( CScene &oScene, std::string &strError );
        BOOL                    MakeProgram( std::string &strError );
        BOOL                    Launch( long long nLaunch, std::string &strError );
        void                    LensRays( CScene &oScene, const std::vector<int> &anPixels, int nFirstRay, int nRays, std::vector<float> &anRays );
        BOOL                    TraceAdaptiveRounds( CScene &oScene, const std::vector<int> &anTilePixels, long long nPixels, std::string &strError );
            // How long the GPU ran, and the host waited for it (RAY_GPU_TIMES).
        BOOL                    m_bTimes = FALSE;
        double                  m_dLaunchSeconds = 0.0;
        double                  m_dTileSeconds = 0.0;
        double                  m_dLensSeconds = 0.0;
        long long               m_nLaunches = 0;
        double                  m_dPixelSeconds = 0.0;              // what a pixel of the last launch took
        long long               m_nLaunchPixels = LAUNCH_PIXELS;    // the next launch's most (Launch)
        long long               m_nTiles = 0;
        cudaEvent_t             m_apTimes[ 2 ] = { NULL, NULL };
        SDeviceBuffer           m_oActive;
        SDeviceBuffer           m_oAdaptiveStates;
        SDeviceBuffer           m_oSettled;

    public:
                                CCudaBackend( void ) { memset( &m_oTable, 0, sizeof( m_oTable ) ); memset( &m_oLaunch, 0, sizeof( m_oLaunch ) ); }
        virtual                ~CCudaBackend( void );
        virtual const char     *Name( void ) const { return "cuda"; }
        virtual BOOL            Prepare( CScene &oScene, std::string &strError );
        virtual BOOL            WarmUp( CScene &oScene, std::string &strError );
        virtual long long       TraceTile( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts );
        virtual void            Forget( void );
};

CCudaBackend::~CCudaBackend( void )
{
    Forget();
    DropPipeline();
    if ( m_pContext )
        optixDeviceContextDestroy( m_pContext );
    for ( int nTime = 0; nTime < 2; nTime++ )
    {
        if ( m_apTimes[ nTime ] )
            cudaEventDestroy( m_apTimes[ nTime ] );
    }
    if ( m_pStream )
        cudaStreamDestroy( m_pStream );
}

void CCudaBackend::Forget( void )
{
    SDeviceBuffer *apBuffers[] = { &m_oShapes, &m_oMaterials, &m_oTriangles, &m_oPoints, &m_oFaceNormals, &m_oPointNormals, &m_oAreaSums, &m_oSpines, &m_oCsgParts, &m_oLathes, &m_oLathePieces, &m_oLatheRegion, &m_oBlobs, &m_oBlobBalls, &m_oImplicits, &m_oImplicitOps, &m_oBeziers, &m_oBezierPatches, &m_oBezierPoints, &m_oBezierPointsF, &m_oBezierPieces, &m_oBezierNodes, &m_oBezierOrder, &m_oCurves, &m_oCurvePoints, &m_oCurveStrand, &m_oCurveHairs,
                                   &m_oTriangleShape, &m_oPointUVs, &m_oSkyPixels, &m_oSkyMap, &m_oAimRows, &m_oAimCells, &m_oCurveRoots, &m_oImages, &m_oAnalytic, &m_oAnalyticPiece, &m_oLights, &m_oGlowing, &m_oObjects, &m_oPhotonsAt, &m_oStackBlocks, &m_oStackTaken, &m_oTaken, &m_oPhotons, &m_oPhotonCells, &m_oTextures, &m_oBumps, &m_oScalars, &m_oHazes, &m_oColorSettings, &m_oMaterialSets, &m_oTriangleSets, &m_oCavityPairs, &m_oCavityValues, &m_oMipPixels, &m_oFaceColors, &m_oCutouts, &m_oModelImages, &m_oFaceImages, &m_oFaceImageUVs, &m_oFaceFactors, &m_oFaceAlpha, &m_oRestPoints, &m_oTextureChildren, &m_oFilmWavelengths, &m_oFilmWeights, &m_oSheenTable, &m_oAdaptiveFactor, &m_oTextureWeights, &m_oPermute, &m_oRampColors,
                                   &m_oProfileTables, &m_oTriangleTree, &m_oAnalyticTree,
                                   &m_oAabbs, &m_oInstances, &m_oTopTree, &m_oColors, &m_oPasses, &m_oPixels, &m_oPrimary, &m_oLens, &m_oLensSurfaces, &m_oLensPupils, &m_aoLensPass[ 0 ], &m_aoLensPass[ 1 ], &m_aoLensPass[ 2 ], &m_aoLensPass[ 3 ], &m_oActive, &m_oAdaptiveStates, &m_oSettled };

    for ( size_t nBuffer = 0; nBuffer < sizeof( apBuffers ) / sizeof( apBuffers[ 0 ] ); nBuffer++ )
        apBuffers[ nBuffer ]->Free();
    m_apCurveTrees.clear();
    if ( m_bTimes && m_nTiles > 0 )
        fprintf( stderr, "GPU times: %lld tiles, %.3f s (%lld launches, %.3f s on the GPU; the host's lens rays, %.3f s)\n", m_nTiles,
                 m_dTileSeconds, m_nLaunches, m_dLaunchSeconds, m_dLensSeconds );
    m_dLaunchSeconds = m_dTileSeconds = m_dLensSeconds = 0.0;
    m_nLaunches = m_nTiles = 0;
    m_bPrepared = FALSE;
}

BOOL CCudaBackend::MakeContext( std::string &strError )
{
    if ( m_pContext )
        return TRUE;
    if ( ! StartOptix( strError ) )
        return FALSE;
    RAY_CUDA_TRY( cudaFree( 0 ), "cudaFree" );
    RAY_CUDA_TRY( cudaStreamCreate( &m_pStream ), "cudaStreamCreate" );
    m_bTimes = ( getenv( "RAY_GPU_TIMES" ) != NULL ) ? TRUE : FALSE;
    if ( m_bTimes )
    {
        RAY_CUDA_TRY( cudaEventCreate( &m_apTimes[ 0 ] ), "cudaEventCreate" );
        RAY_CUDA_TRY( cudaEventCreate( &m_apTimes[ 1 ] ), "cudaEventCreate" );
    }

    OptixDeviceContextOptions oOptions;

    memset( &oOptions, 0, sizeof( oOptions ) );
    RAY_OPTIX_TRY( optixDeviceContextCreate( 0, &oOptions, &m_pContext ), "optixDeviceContextCreate" );
    return TRUE;
}

    // The launch's settings to compile into the program as constants, so OptiX
    // leaves out the code for what the scene doesn't have (1.1.1): the kinds
    // of things it has, and the features it leaves off (one it uses is read
    // as the program runs, so changing its number doesn't mean compiling
    // again). The program is compiled once for each such set, and the driver
    // keeps them all. RAY_GPU_WHOLE_PROGRAM in the environment compiles
    // everything in instead, to check one against the other.
void CCudaBackend::BoundValues( std::vector<OptixModuleCompileBoundValueEntry> &aoBound )
{
    if ( getenv( "RAY_GPU_WHOLE_PROGRAM" ) )
        return;

        // (sometimes: another frame of the animation may have it, so it is
        // read as the program runs even when this one doesn't.)
    #define RAY_BOUND( field, always ) RAY_BOUND_UNLESS( field, always, false )
    #define RAY_BOUND_UNLESS( field, always, sometimes )                                                                            \
        if ( always || ( ! m_oLaunch.field && ! ( sometimes ) ) )                                                                   \
        {                                                                                                                           \
            OptixModuleCompileBoundValueEntry oEntry;                                                                               \
                                                                                                                                    \
            oEntry.pipelineParamOffsetInBytes = offsetof( RayGpu::GLaunch, field );                                                 \
            oEntry.sizeInBytes = sizeof( m_oLaunch.field );                                                                         \
            oEntry.boundValuePtr = &m_oLaunch.field;                                                                                \
            oEntry.annotation = #field;                                                                                             \
            aoBound.push_back( oEntry );                                                                                            \
        }

    RAY_BOUND( nShapeKinds, true )
    RAY_BOUND( nLocalKinds, true )
    RAY_BOUND( nMaterialKinds, true )
    RAY_BOUND( nLightKinds, true )
    RAY_BOUND( nTextureKinds, true )
    RAY_BOUND( bPath, true )
    RAY_BOUND( nChannels, true )
    RAY_BOUND( bAdaptive, true )
    RAY_BOUND( bLens, true )
    RAY_BOUND( bHaze, false )
    RAY_BOUND( nHazes, false )
    RAY_BOUND( bSpectral, false )
    RAY_BOUND_UNLESS( bMotion, false, m_bMayMove )
    RAY_BOUND( bTextureFiltering, false )
    RAY_BOUND( nConeSpread, false )
    RAY_BOUND( bEnvironment, false )
    RAY_BOUND( bEnvironmentImage, false )
    RAY_BOUND( nSkySamples, false )
    RAY_BOUND( nAimWidth, false )
    RAY_BOUND( nCurveRoots, false )
    RAY_BOUND( nCurveReach, false )
    RAY_BOUND( nIndirectBounces, false )
    RAY_BOUND_UNLESS( nPhotons, false, m_bMayFocus )
    RAY_BOUND( nLights, false )
    RAY_BOUND( nGlowing, false )
    RAY_BOUND( nLightPicks, false )
    RAY_BOUND( nClamp, false )
    #undef RAY_BOUND
    #undef RAY_BOUND_UNLESS
}

void CCudaBackend::DropPipeline( void )
{
    if ( m_pPipeline )
        optixPipelineDestroy( m_pPipeline );
    m_pPipeline = NULL;
    for ( int nGroup = 0; nGroup < 5; nGroup++ )
    {
        if ( m_apGroups[ nGroup ] )
            optixProgramGroupDestroy( m_apGroups[ nGroup ] );
        m_apGroups[ nGroup ] = NULL;
    }
    if ( m_pCurveModule )
        optixModuleDestroy( m_pCurveModule );
    m_pCurveModule = NULL;
    if ( m_pModule )
        optixModuleDestroy( m_pModule );
    m_pModule = NULL;
}

    // Compiles the module (m_pModule) as the tasks OptiX splits it into, on
    // up to COMPILE_THREADS threads (1.1.4): about half the time of
    // optixModuleCreate for a simple scene. The first task is on its own, and
    // gives about ten more.
OptixResult CCudaBackend::CompileModule( const OptixModuleCompileOptions &oModuleOptions, const OptixPipelineCompileOptions &oPipelineOptions,
                                         char *strLog, size_t &nLog )
{
    OptixTask   pFirst = NULL;
    OptixResult nResult = optixModuleCreateWithTasks( m_pContext, &oModuleOptions, &oPipelineOptions, g_acRayPathTracerPtx,
                                                      g_nRayPathTracerPtx, strLog, &nLog, &m_pModule, &pFirst );

    if ( nResult != OPTIX_SUCCESS || pFirst == NULL )
        return nResult;

    std::mutex               oLock;
    std::condition_variable  oChanged;
    std::vector<OptixTask>   apTasks( 1, pFirst );
    std::vector<std::thread> aoThreads;
    int                      nRunning = 0;
    int                      nThreads = (std::min)( (int)std::thread::hardware_concurrency(), COMPILE_THREADS );

    auto fnWork = [ & ]( void )
    {
        std::unique_lock<std::mutex> oHeld( oLock );

        for ( ;; )
        {
                // More may come from the tasks still running.
            oChanged.wait( oHeld, [ & ]() { return ! apTasks.empty() || nRunning == 0; } );
            if ( apTasks.empty() || nResult != OPTIX_SUCCESS )
                break;

            OptixTask    pTask = apTasks.back();
            OptixTask    apMore[ COMPILE_TASKS ];
            unsigned int nMore = 0;

            apTasks.pop_back();
            nRunning++;
            oHeld.unlock();

            OptixResult nTask = optixTaskExecute( pTask, apMore, COMPILE_TASKS, &nMore );

            oHeld.lock();
            nRunning--;
            if ( nTask != OPTIX_SUCCESS )
                nResult = nTask;
            apTasks.insert( apTasks.end(), apMore, apMore + nMore );
            oChanged.notify_all();
        }
        oChanged.notify_all();
    };

    for ( int nThread = 1; nThread < nThreads; nThread++ )
        aoThreads.push_back( std::thread( fnWork ) );
    fnWork();
    for ( std::thread &oThread : aoThreads )
        oThread.join();
    return nResult;
}

BOOL CCudaBackend::MakePipeline( std::string &strError )
{
    std::vector<OptixModuleCompileBoundValueEntry> aoBound;
    std::string                                    strBound;

    BoundValues( aoBound );
    for ( size_t nBound = 0; nBound < aoBound.size(); nBound++ )
    {
        strBound += aoBound[ nBound ].annotation;
        strBound += '=';
        strBound.append( (const char *)aoBound[ nBound ].boundValuePtr, aoBound[ nBound ].sizeInBytes );
    }
    if ( m_pPipeline && strBound == m_strBound && m_bCurvePipeline == m_bCurves )
        return TRUE;
    DropPipeline();
    m_strBound = strBound;
    m_bCurvePipeline = m_bCurves;

    int nGroups = m_bCurves ? 5 : 4;

    OptixModuleCompileOptions   oModuleOptions;
    OptixPipelineCompileOptions oPipelineOptions;
    char                        acLog[ 4096 ];
    size_t                      nLog = sizeof( acLog );

    memset( &oModuleOptions, 0, sizeof( oModuleOptions ) );
    oModuleOptions.optLevel = OPTIX_COMPILE_OPTIMIZATION_DEFAULT;
    oModuleOptions.debugLevel = OPTIX_COMPILE_DEBUG_LEVEL_NONE;
    if ( ! aoBound.empty() )
    {
        oModuleOptions.boundValues = aoBound.data();
        oModuleOptions.numBoundValues = (unsigned int)aoBound.size();
    }
    memset( &oPipelineOptions, 0, sizeof( oPipelineOptions ) );
    oPipelineOptions.usesMotionBlur = 0;
    oPipelineOptions.traversableGraphFlags = OPTIX_TRAVERSABLE_GRAPH_FLAG_ALLOW_SINGLE_LEVEL_INSTANCING;
    oPipelineOptions.numPayloadValues = 2;
    oPipelineOptions.numAttributeValues = 5;
    oPipelineOptions.exceptionFlags = OPTIX_EXCEPTION_FLAG_NONE;
    oPipelineOptions.pipelineLaunchParamsVariableName = "params";
    oPipelineOptions.usesPrimitiveTypeFlags = OPTIX_PRIMITIVE_TYPE_FLAGS_TRIANGLE | OPTIX_PRIMITIVE_TYPE_FLAGS_CUSTOM;
        // Curves (1.8.1) only in a scene that has them, so every other
        // scene's program is what it was.
    if ( m_bCurves )
        oPipelineOptions.usesPrimitiveTypeFlags |= OPTIX_PRIMITIVE_TYPE_FLAGS_ROUND_CUBIC_BEZIER;

    OptixResult nResult = CompileModule( oModuleOptions, oPipelineOptions, acLog, nLog );

    if ( nResult != OPTIX_SUCCESS )
    {
        strError = OptixError( "optixModuleCreate", nResult ) + "\n" + acLog;
        return FALSE;
    }

        // OptiX's own test for a round cubic Bezier curve, built as the
        // curves' tree is (BuildTree's flags).
    if ( m_bCurves )
    {
        OptixModuleCompileOptions oPlain;
        OptixBuiltinISOptions     oBuiltin;

        memset( &oPlain, 0, sizeof( oPlain ) );
        oPlain.optLevel = OPTIX_COMPILE_OPTIMIZATION_DEFAULT;
        oPlain.debugLevel = OPTIX_COMPILE_DEBUG_LEVEL_NONE;
        memset( &oBuiltin, 0, sizeof( oBuiltin ) );
        oBuiltin.builtinISModuleType = OPTIX_PRIMITIVE_TYPE_ROUND_CUBIC_BEZIER;
        oBuiltin.usesMotionBlur = 0;
        oBuiltin.buildFlags = OPTIX_BUILD_FLAG_PREFER_FAST_TRACE | OPTIX_BUILD_FLAG_ALLOW_COMPACTION;
        oBuiltin.curveEndcapFlags = OPTIX_CURVE_ENDCAP_DEFAULT;
        nResult = optixBuiltinISModuleGet( m_pContext, &oPlain, &oPipelineOptions, &oBuiltin, &m_pCurveModule );
        if ( nResult != OPTIX_SUCCESS )
        {
            strError = OptixError( "optixBuiltinISModuleGet", nResult );
            return FALSE;
        }
    }

    OptixProgramGroupDesc   aoDesc[ 5 ];
    OptixProgramGroupOptions oGroupOptions;

    memset( aoDesc, 0, sizeof( aoDesc ) );
    memset( &oGroupOptions, 0, sizeof( oGroupOptions ) );
    aoDesc[ 0 ].kind = OPTIX_PROGRAM_GROUP_KIND_RAYGEN;
    aoDesc[ 0 ].raygen.module = m_pModule;
    aoDesc[ 0 ].raygen.entryFunctionName = "__raygen__pixel";
    aoDesc[ 1 ].kind = OPTIX_PROGRAM_GROUP_KIND_MISS;
    aoDesc[ 1 ].miss.module = m_pModule;
    aoDesc[ 1 ].miss.entryFunctionName = "__miss__nothing";
    aoDesc[ 2 ].kind = OPTIX_PROGRAM_GROUP_KIND_HITGROUP;
    aoDesc[ 2 ].hitgroup.moduleCH = m_pModule;
    aoDesc[ 2 ].hitgroup.entryFunctionNameCH = "__closesthit__triangle";
    aoDesc[ 2 ].hitgroup.moduleAH = m_pModule;
    aoDesc[ 2 ].hitgroup.entryFunctionNameAH = "__anyhit__triangle";
    aoDesc[ 3 ].kind = OPTIX_PROGRAM_GROUP_KIND_HITGROUP;
    aoDesc[ 3 ].hitgroup.moduleCH = m_pModule;
    aoDesc[ 3 ].hitgroup.entryFunctionNameCH = "__closesthit__analytic";
    aoDesc[ 3 ].hitgroup.moduleAH = m_pModule;
    aoDesc[ 3 ].hitgroup.entryFunctionNameAH = "__anyhit__analytic";
    aoDesc[ 3 ].hitgroup.moduleIS = m_pModule;
    aoDesc[ 3 ].hitgroup.entryFunctionNameIS = "__intersection__analytic";
    aoDesc[ 4 ].kind = OPTIX_PROGRAM_GROUP_KIND_HITGROUP;
    aoDesc[ 4 ].hitgroup.moduleCH = m_pModule;
    aoDesc[ 4 ].hitgroup.entryFunctionNameCH = "__closesthit__curve";
    aoDesc[ 4 ].hitgroup.moduleAH = m_pModule;
    aoDesc[ 4 ].hitgroup.entryFunctionNameAH = "__anyhit__curve";
    aoDesc[ 4 ].hitgroup.moduleIS = m_pCurveModule;
    aoDesc[ 4 ].hitgroup.entryFunctionNameIS = NULL;
    nLog = sizeof( acLog );
    nResult = optixProgramGroupCreate( m_pContext, aoDesc, (unsigned int)nGroups, &oGroupOptions, acLog, &nLog, m_apGroups );
    if ( nResult != OPTIX_SUCCESS )
    {
        strError = OptixError( "optixProgramGroupCreate", nResult ) + "\n" + acLog;
        return FALSE;
    }

    OptixPipelineLinkOptions oLinkOptions;

    memset( &oLinkOptions, 0, sizeof( oLinkOptions ) );
    oLinkOptions.maxTraceDepth = 1;
    nLog = sizeof( acLog );
    nResult = optixPipelineCreate( m_pContext, &oPipelineOptions, &oLinkOptions, m_apGroups, (unsigned int)nGroups, acLog, &nLog, &m_pPipeline );
    if ( nResult != OPTIX_SUCCESS )
    {
        strError = OptixError( "optixPipelineCreate", nResult ) + "\n" + acLog;
        return FALSE;
    }

    OptixStackSizes oSizes;
    unsigned int    nFromTraversal;
    unsigned int    nFromState;
    unsigned int    nContinuation;

    memset( &oSizes, 0, sizeof( oSizes ) );
    for ( int nGroup = 0; nGroup < nGroups; nGroup++ )
        RAY_OPTIX_TRY( optixUtilAccumulateStackSizes( m_apGroups[ nGroup ], &oSizes, m_pPipeline ), "optixUtilAccumulateStackSizes" );
    RAY_OPTIX_TRY( optixUtilComputeStackSizes( &oSizes, 1, 0, 0, &nFromTraversal, &nFromState, &nContinuation ),
                   "optixUtilComputeStackSizes" );
    RAY_OPTIX_TRY( optixPipelineSetStackSize( m_pPipeline, nFromTraversal, nFromState, nContinuation, 2 ), "optixPipelineSetStackSize" );

        // The shader binding table: no data, only each program's header.
    SRecord oRaygen;
    SRecord oMiss;
    SRecord aoHits[ 3 ];

    RAY_OPTIX_TRY( optixSbtRecordPackHeader( m_apGroups[ 0 ], &oRaygen ), "optixSbtRecordPackHeader" );
    RAY_OPTIX_TRY( optixSbtRecordPackHeader( m_apGroups[ 1 ], &oMiss ), "optixSbtRecordPackHeader" );
    RAY_OPTIX_TRY( optixSbtRecordPackHeader( m_apGroups[ 2 ], &aoHits[ 0 ] ), "optixSbtRecordPackHeader" );
    RAY_OPTIX_TRY( optixSbtRecordPackHeader( m_apGroups[ 3 ], &aoHits[ 1 ] ), "optixSbtRecordPackHeader" );
    memset( &aoHits[ 2 ], 0, sizeof( aoHits[ 2 ] ) );
    if ( m_bCurves )
        RAY_OPTIX_TRY( optixSbtRecordPackHeader( m_apGroups[ 4 ], &aoHits[ 2 ] ), "optixSbtRecordPackHeader" );
    if ( ! m_oRaygen.Upload( &oRaygen, sizeof( oRaygen ), strError ) || ! m_oMiss.Upload( &oMiss, sizeof( oMiss ), strError ) ||
         ! m_oHits.Upload( aoHits, sizeof( aoHits ), strError ) ||
         ! m_oParams.Alloc( sizeof( RayGpu::GLaunch ), strError ) ||
         ! m_oCounts.Alloc( sizeof( unsigned long long ) * RayGpu::COUNT_KINDS, strError ) )
        return FALSE;
    m_oTable.raygenRecord = m_oRaygen.Pointer();
    m_oTable.missRecordBase = m_oMiss.Pointer();
    m_oTable.missRecordStrideInBytes = sizeof( SRecord );
    m_oTable.missRecordCount = 1;
    m_oTable.hitgroupRecordBase = m_oHits.Pointer();
    m_oTable.hitgroupRecordStrideInBytes = sizeof( SRecord );
    m_oTable.hitgroupRecordCount = m_bCurves ? 3 : 2;
    return TRUE;
}

    // How many threads the GPU can run at once: 1,024 on each of its
    // processors since Volta, 2,048 before.
static size_t GpuThreads( const cudaDeviceProp &oProperties )
{
    return (size_t)oProperties.multiProcessorCount * ( ( oProperties.major >= 7 ) ? 1024 : 2048 );
}

    // A block of the rays past its own few for every thread.
BOOL CCudaBackend::MakeStackBlocks( std::string &strError )
{
    cudaDeviceProp oProperties;

    RAY_CUDA_TRY( cudaGetDeviceProperties( &oProperties, 0 ), "cudaGetDeviceProperties" );

    size_t nBlocks = GpuThreads( oProperties );

    if ( ! m_oStackBlocks.Alloc( nBlocks * RayGpu::STACK_FAR * RayGpu::STACK_RAY_BYTES, strError ) ||
         ! m_oStackTaken.Alloc( nBlocks * sizeof( unsigned int ), strError ) )
        return FALSE;
    RAY_CUDA_TRY( cudaMemset( m_oStackTaken.pData, 0, m_oStackTaken.nBytes ), "cudaMemset" );
    return TRUE;
}

BOOL CCudaBackend::BuildTree( OptixBuildInput &oInput, SDeviceBuffer &oTree, OptixTraversableHandle &nHandle, std::string &strError )
{
    OptixAccelBuildOptions  oOptions;
    OptixAccelBufferSizes   oSizes;
    SDeviceBuffer           oScratch;
    SDeviceBuffer           oLoose;
    SDeviceBuffer           oSize;
    OptixAccelEmitDesc      oEmit;
    uint64_t                nCompact = 0;

    memset( &oOptions, 0, sizeof( oOptions ) );
    memset( &oEmit, 0, sizeof( oEmit ) );
    oOptions.buildFlags = OPTIX_BUILD_FLAG_PREFER_FAST_TRACE | OPTIX_BUILD_FLAG_ALLOW_COMPACTION;
    oOptions.operation = OPTIX_BUILD_OPERATION_BUILD;
    RAY_OPTIX_TRY( optixAccelComputeMemoryUsage( m_pContext, &oOptions, &oInput, 1, &oSizes ), "optixAccelComputeMemoryUsage" );
    if ( ! oScratch.Alloc( oSizes.tempSizeInBytes, strError ) || ! oLoose.Alloc( oSizes.outputSizeInBytes, strError ) ||
         ! oSize.Alloc( sizeof( nCompact ), strError ) )
        return FALSE;
    oEmit.type = OPTIX_PROPERTY_TYPE_COMPACTED_SIZE;
    oEmit.result = oSize.Pointer();
    RAY_OPTIX_TRY( optixAccelBuild( m_pContext, m_pStream, &oOptions, &oInput, 1, oScratch.Pointer(), oScratch.nBytes, oLoose.Pointer(),
                                    oLoose.nBytes, &nHandle, &oEmit, 1 ), "optixAccelBuild" );
    RAY_CUDA_TRY( cudaStreamSynchronize( m_pStream ), "building the tree" );
    oScratch.Free();

        // The build leaves room for the worst case, so the tree is copied into
        // just what it takes (1.1.13), if that is less and there is room for
        // both while it is copied.
    RAY_CUDA_TRY( cudaMemcpy( &nCompact, oSize.pData, sizeof( nCompact ), cudaMemcpyDeviceToHost ), "cudaMemcpy" );

    std::string strNoRoom;

    if ( nCompact > 0 && nCompact < oLoose.nBytes && oTree.Alloc( (size_t)nCompact, strNoRoom ) )
    {
        RAY_OPTIX_TRY( optixAccelCompact( m_pContext, m_pStream, nHandle, oTree.Pointer(), oTree.nBytes, &nHandle ), "optixAccelCompact" );
        RAY_CUDA_TRY( cudaStreamSynchronize( m_pStream ), "compacting the tree" );
    }
    else
    {
        oTree.Free();
        std::swap( oTree.pData, oLoose.pData );
        std::swap( oTree.nBytes, oLoose.nBytes );
    }
    return TRUE;
}

    // Grown hairs' points (2.3.1): twelve bytes each, those of objects with
    // the same hairs once, and where each object's start in its record. In
    // stretches, so millions of hairs need no second copy of them here.
BOOL CCudaBackend::UploadHairs( const SSceneSnapshot &oSnapshot, std::vector<RayShared::SCurveRecord> &aoCurves, std::string &strError )
{
    std::map<const void *, size_t>  oPlaces;
    size_t                          nAll = 0;

    for ( size_t n = 0; n < aoCurves.size(); n++ )
    {
        if ( aoCurves[ n ].nPoints == 0 )
            continue;

        const std::vector<double>  &anHairs = *oSnapshot.apCurveHairs[ n ];
        auto                        oPlace = oPlaces.insert( std::make_pair( (const void *)&anHairs, nAll ) );

        if ( oPlace.second )
            nAll += anHairs.size();
        aoCurves[ n ].nFirst = (unsigned long long)( oPlace.first->second / 3 );
    }
    if ( ! m_oCurveHairs.Alloc( nAll * sizeof( float ), strError ) )
        return FALSE;

    std::vector<float>  anStretch;
    const size_t        STRETCH = (size_t)1 << 22;

    for ( const auto &oPlace : oPlaces )
    {
        const std::vector<double> &anHairs = *(const std::vector<double> *)oPlace.first;

        for ( size_t n = 0; n < anHairs.size(); n += STRETCH )
        {
            const size_t nCount = (std::min)( STRETCH, anHairs.size() - n );

            anStretch.assign( anHairs.begin() + (std::ptrdiff_t)n, anHairs.begin() + (std::ptrdiff_t)( n + nCount ) );
            RAY_CUDA_TRY( cudaMemcpy( (float *)m_oCurveHairs.pData + oPlace.second + n, anStretch.data(), nCount * sizeof( float ), cudaMemcpyHostToDevice ),
                          "cudaMemcpy" );
        }
    }
    return TRUE;
}

namespace
{
        // The four points (placed in the scene; a curves' frame only turns
        // and moves it) and radii of each of a tree's pieces, from piece
        // nFirst on, as many as there is room for.
    void CurveVertices( const SSceneSnapshot &oSnapshot, const std::vector<RayShared::SCurveRecord> &aoCurves, size_t nFirst,
                        std::vector<float> &anVertices, std::vector<float> &anRadii )
    {
        const size_t    nCount = anRadii.size() / 4;
        const size_t    BLOCK = 16384;

        RayParallel::For( (int)( ( nCount + BLOCK - 1 ) / BLOCK ), [ & ]( int nBlock )
        {
            for ( size_t n = (size_t)nBlock * BLOCK; n < (std::min)( nCount, (size_t)( nBlock + 1 ) * BLOCK ); n++ )
            {
                const int                       nCurve = RayShared::CurveOfSegment( aoCurves.data(), (int)aoCurves.size(), (int)( nFirst + n ) );
                const RayShared::SCurveRecord  &oRecord = aoCurves[ (size_t)nCurve ];
                const RaySnapshot::SShape      &oFrom = oSnapshot.aoShapes[ (size_t)oRecord.nShape ];
                const size_t                    nIn = nFirst + n - (size_t)oRecord.nFirstSegment;
                double                          anPiece[ 16 ];

                if ( oRecord.nPoints )
                {
                    const size_t nPieces = (size_t)oRecord.nPoints - 1;

                    RayShared::CurveGrownPiece( &( *oSnapshot.apCurveHairs[ (size_t)nCurve ] )[ ( nIn / nPieces ) * (size_t)oRecord.nPoints * 3 ], oRecord.nPoints,
                                                (int)( nIn % nPieces ), oRecord.nRootRadius, oRecord.nTipRadius, anPiece );
                }
                else
                    memcpy( anPiece, &oSnapshot.anCurvePoints[ ( (size_t)oRecord.nFirst + nIn ) * 16 ], sizeof( anPiece ) );
                for ( size_t nPoint = 0; nPoint < 4; nPoint++ )
                {
                    const double *pnLocal = &anPiece[ nPoint * 4 ];

                    for ( size_t c = 0; c < 3; c++ )
                        anVertices[ ( ( ( n * 4 ) + nPoint ) * 3 ) + c ] =
                            (float)( oFrom.anCenter[ c ] + ( pnLocal[ 0 ] * oFrom.anAxes[ c ] ) + ( pnLocal[ 1 ] * oFrom.anAxes[ 3 + c ] ) +
                                     ( pnLocal[ 2 ] * oFrom.anAxes[ 6 + c ] ) );
                    anRadii[ ( n * 4 ) + nPoint ] = (float)pnLocal[ 3 ];
                }
            }
        } );
    }
}

    // Builds the tree of nCount of the curves' pieces from nFirst on. The
    // vertices, radii and indices are needed only while it is built, and are
    // made for it from the strands (2.3.1).
BOOL CCudaBackend::BuildCurveTree( const SSceneSnapshot &oSnapshot, const std::vector<RayShared::SCurveRecord> &aoCurves, size_t nFirst, size_t nCount,
                                   SDeviceBuffer &oTree, OptixTraversableHandle &nHandle, std::string &strError )
{
    const size_t              nPoints = nCount * 4;
    std::vector<float>        anVertices( nPoints * 3 );
    std::vector<float>        anRadii( nPoints );
    std::vector<unsigned int> anIndex( nCount );
    OptixBuildInput           oInput;
    SDeviceBuffer             oVertices;
    SDeviceBuffer             oRadii;
    SDeviceBuffer             oIndex;

    CurveVertices( oSnapshot, aoCurves, nFirst, anVertices, anRadii );
    for ( size_t n = 0; n < nPoints; n++ )
        for ( size_t c = 0; c < 3; c++ )
        {
            m_anCurveLow[ c ] = (std::min)( m_anCurveLow[ c ], anVertices[ ( n * 3 ) + c ] - anRadii[ n ] );
            m_anCurveHigh[ c ] = (std::max)( m_anCurveHigh[ c ], anVertices[ ( n * 3 ) + c ] + anRadii[ n ] );
        }
    for ( size_t n = 0; n < nCount; n++ )
        anIndex[ n ] = (unsigned int)( n * 4 );
    if ( ! UploadVector( oVertices, anVertices, strError ) || ! UploadVector( oRadii, anRadii, strError ) || ! UploadVector( oIndex, anIndex, strError ) )
        return FALSE;

    CUdeviceptr nVertices = oVertices.Pointer();
    CUdeviceptr nRadii = oRadii.Pointer();

    memset( &oInput, 0, sizeof( oInput ) );
    oInput.type = OPTIX_BUILD_INPUT_TYPE_CURVES;
    oInput.curveArray.curveType = OPTIX_PRIMITIVE_TYPE_ROUND_CUBIC_BEZIER;
    oInput.curveArray.numPrimitives = (unsigned int)nCount;
    oInput.curveArray.vertexBuffers = &nVertices;
    oInput.curveArray.numVertices = (unsigned int)nPoints;
    oInput.curveArray.vertexStrideInBytes = sizeof( float ) * 3;
    oInput.curveArray.widthBuffers = &nRadii;
    oInput.curveArray.widthStrideInBytes = sizeof( float );
    oInput.curveArray.indexBuffer = oIndex.Pointer();
    oInput.curveArray.indexStrideInBytes = sizeof( unsigned int );
    oInput.curveArray.flag = OPTIX_GEOMETRY_FLAG_NONE;
    oInput.curveArray.primitiveIndexOffset = (unsigned int)nFirst;
    oInput.curveArray.endcapFlags = OPTIX_CURVE_ENDCAP_DEFAULT;
    return BuildTree( oInput, oTree, nHandle, strError );
}

BOOL CCudaBackend::Upload( const SSceneSnapshot &oSnapshot, std::string &strError )
{
    std::vector<RayGpu::GShape>     aoShapes( oSnapshot.aoShapes.size() );
    std::vector<RayGpu::GMaterial>  aoMaterials( oSnapshot.aoMaterials.size() );
    std::vector<RayGpu::GLight>     aoLights( oSnapshot.aoLights.size() );
    std::vector<RayGpu::GObject>    aoObjects( oSnapshot.aoObjects.size() );

    for ( size_t nObject = 0; nObject < aoObjects.size(); nObject++ )
    {
        const RaySnapshot::SObject &oFrom = oSnapshot.aoObjects[ nObject ];
        RayGpu::GObject            &oTo = aoObjects[ nObject ];

        memset( &oTo, 0, sizeof( oTo ) );
        oTo.bBounded = oFrom.bBounded;
        oTo.bPlane = oFrom.bPlane;
        oTo.bClosed = oFrom.bClosed;
        Copy3( oTo.anMinimum, oFrom.anMinimum );
        Copy3( oTo.anMaximum, oFrom.anMaximum );
        Copy3( oTo.anPoint, oFrom.anPoint );
        Copy3( oTo.anNormal, oFrom.anNormal );
    }
        // The caustics photon map: the same layout as the snapshot's.
    std::vector<RayGpu::GPhoton>     aoPhotons( oSnapshot.aoPhotons.size() );
    std::vector<RayGpu::GPhotonAt>   aoPhotonsAt( oSnapshot.aoPhotons.size() );
    std::vector<RayGpu::GPhotonCell> aoPhotonCells( oSnapshot.aoPhotonCells.size() );

    for ( size_t nPhoton = 0; nPhoton < aoPhotons.size(); nPhoton++ )
    {
        memset( &aoPhotons[ nPhoton ], 0, sizeof( aoPhotons[ nPhoton ] ) );
        memset( &aoPhotonsAt[ nPhoton ], 0, sizeof( aoPhotonsAt[ nPhoton ] ) );
        memcpy( aoPhotonsAt[ nPhoton ].anAt, oSnapshot.aoPhotons[ nPhoton ].anAt, sizeof( oSnapshot.aoPhotons[ nPhoton ].anAt ) );
        memcpy( aoPhotons[ nPhoton ].anPower, oSnapshot.aoPhotons[ nPhoton ].anPower, sizeof( oSnapshot.aoPhotons[ nPhoton ].anPower ) );
        memcpy( aoPhotons[ nPhoton ].anWay, oSnapshot.aoPhotons[ nPhoton ].anWay, sizeof( oSnapshot.aoPhotons[ nPhoton ].anWay ) );
    }
    for ( size_t nCell = 0; nCell < aoPhotonCells.size(); nCell++ )
    {
        aoPhotonCells[ nCell ].nKey = oSnapshot.aoPhotonCells[ nCell ].nKey;
        aoPhotonCells[ nCell ].nFirst = oSnapshot.aoPhotonCells[ nCell ].nFirst;
        aoPhotonCells[ nCell ].nCount = oSnapshot.aoPhotonCells[ nCell ].nCount;
    }
    std::vector<OptixAabb>          aoAabbs;
    std::vector<int>                anAnalytic;
    std::vector<int>                anAnalyticPiece;
        // The curves objects, each with its shape.
    std::vector<RayShared::SCurveRecord> aoCurves( oSnapshot.aoCurves );

    for ( size_t nShape = 0; nShape < aoShapes.size(); nShape++ )
    {
        const RaySnapshot::SShape  &oFrom = oSnapshot.aoShapes[ nShape ];
        RayGpu::GShape             &oTo = aoShapes[ nShape ];

        memset( &oTo, 0, sizeof( oTo ) );
        oTo.nKind = oFrom.nKind;
        oTo.nObject = oFrom.nObject;
        oTo.nFirstMaterial = oFrom.nFirstMaterial;
        oTo.nMaterials = oFrom.nMaterials;
        oTo.bClosed = oFrom.bClosed;
        oTo.nMotionStep = oFrom.nMotionStep;
        oTo.nMotionSteps = oFrom.nMotionSteps;
        Copy3( oTo.anCenter, oFrom.anCenter );
        oTo.nRadius = (float)oFrom.nRadius;
        Copy3( oTo.anNormal, oFrom.anNormal );
        for ( int nIndex = 0; nIndex < 9; nIndex++ )
            oTo.anAxes[ nIndex ] = (float)oFrom.anAxes[ nIndex ];
        Copy3( oTo.anHalf, oFrom.anHalf );
        oTo.nFirstTriangle = oFrom.nFirstTriangle;
        oTo.nTriangles = oFrom.nTriangles;
        oTo.bDoubleSided = oFrom.bDoubleSided;
        oTo.bSmooth = oFrom.bSmooth;
        oTo.nGlowing = oFrom.nGlowing;
        oTo.nGlowSamples = oFrom.nGlowSamples;
        Copy3( oTo.anMinimum, oFrom.anMinimum );
        Copy3( oTo.anMaximum, oFrom.anMaximum );
        oTo.bTextureFrame = oFrom.bTextureFrame;
        oTo.bHasUV = oFrom.bHasUV;
        oTo.nHeight = (float)oFrom.nHeight;
        oTo.nTopRadius = (float)oFrom.nTopRadius;
        oTo.nSlope = (float)oFrom.nSlope;
        oTo.bCapped = oFrom.bCapped;
        oTo.nMinimumT = (float)oFrom.nMinimumT;
        oTo.nLocalKind = oFrom.nLocalKind;
        oTo.nBump = oFrom.nBump;
        oTo.nTriangleSets = oFrom.nTriangleSets;
        oTo.nFirstCavity = oFrom.nFirstCavity;
        oTo.nCavities = oFrom.nCavities;
        oTo.nFirstColor = oFrom.nFirstColor;
        oTo.nCutout = oFrom.nCutout;
        oTo.nFirstFace = oFrom.nFirstFace;
        oTo.nFirstRest = oFrom.nFirstRest;
        oTo.nFirstPoint = oFrom.nFirstPoint;
        oTo.nFirstSpine = oFrom.nFirstSpine;
        oTo.nSpinePoints = oFrom.nSpinePoints;
        oTo.nSweepRadius = (float)oFrom.nSweepRadius;
        oTo.nSweepSegments = oFrom.nSweepSegments;
        oTo.nCsgRoot = oFrom.nCsgRoot;
        oTo.nCsgOperation = oFrom.nCsgOperation;
        oTo.nFirstPart = oFrom.nFirstPart;
        oTo.nParts = oFrom.nParts;
        oTo.nCurveSegment = -1;
        oTo.nCurveRoot = 0;
        oTo.nHairAcross = 0.0f;
            // A csg's crossings, past each other by its hair or, where that is
            // below float's resolution, a few of float's steps at its size.
        if ( oFrom.nKind == RaySnapshot::SHAPE_CSG )
        {
            double nSize = fabs( oFrom.anMaximum[ 0 ] - oFrom.anMinimum[ 0 ] ) + fabs( oFrom.anMaximum[ 1 ] - oFrom.anMinimum[ 1 ] ) +
                           fabs( oFrom.anMaximum[ 2 ] - oFrom.anMinimum[ 2 ] ) + fabs( oFrom.anMinimum[ 0 ] ) + fabs( oFrom.anMinimum[ 1 ] ) +
                           fabs( oFrom.anMinimum[ 2 ] );

            oTo.nCsgStep = (float)(std::max)( oFrom.nCsgEpsilon, 2e-6 * ( 1.0 + nSize ) );
        }
        for ( int nIndex = 0; nIndex < 8; nIndex++ )
            oTo.anLocal[ nIndex ] = (float)oFrom.anLocal[ nIndex ];
        for ( int nIndex = 0; nIndex < 12; nIndex++ )
            oTo.anTextureFrame[ nIndex ] = (float)oFrom.anTextureFrame[ nIndex ];
            // A patch surface outside a csg: each of its pieces a box of its
            // own, so the hardware's tree finds the pieces a ray meets, in
            // place of a walk of the surface's own tree in each ray's thread
            // (2026-alpha-0.38.4.25).
        int nBezier = ( oFrom.nKind == RaySnapshot::SHAPE_LOCAL && oFrom.nLocalKind == RayShared::LOCAL_BEZIER && oFrom.nCsgRoot < 0 ) ?
                      (int)oFrom.anLocal[ 0 ] : -1;

        if ( nBezier >= 0 && nBezier < (int)oSnapshot.aoBeziers.size() )
        {
            const RayShared::SBezierRecord &oRecord = oSnapshot.aoBeziers[ (size_t)nBezier ];
            size_t                          nPieceEnd = ( (size_t)nBezier + 1 < oSnapshot.aoBeziers.size() ) ?
                                                        (size_t)oSnapshot.aoBeziers[ (size_t)nBezier + 1 ].nFirstPiece : oSnapshot.aoBezierPieces.size();

            for ( size_t nPiece = (size_t)oRecord.nFirstPiece; nPiece < nPieceEnd; nPiece++ )
            {
                const RayShared::SBezierPiece &oPiece = oSnapshot.aoBezierPieces[ nPiece ];
                double                         anLow[ 3 ] = { 1e300, 1e300, 1e300 };
                double                         anHigh[ 3 ] = { -1e300, -1e300, -1e300 };

                for ( int nCorner = 0; nCorner < 8; nCorner++ )
                {
                    double anLocal[ 3 ] = { ( nCorner & 1 ) ? oPiece.anHigh[ 0 ] : oPiece.anLow[ 0 ], ( nCorner & 2 ) ? oPiece.anHigh[ 1 ] : oPiece.anLow[ 1 ],
                                            ( nCorner & 4 ) ? oPiece.anHigh[ 2 ] : oPiece.anLow[ 2 ] };

                    for ( int c = 0; c < 3; c++ )
                    {
                        double nWorld = oFrom.anCenter[ c ] + ( anLocal[ 0 ] * oFrom.anAxes[ c ] ) + ( anLocal[ 1 ] * oFrom.anAxes[ 3 + c ] ) +
                                        ( anLocal[ 2 ] * oFrom.anAxes[ 6 + c ] );

                        anLow[ c ] = (std::min)( anLow[ c ], nWorld );
                        anHigh[ c ] = (std::max)( anHigh[ c ], nWorld );
                    }
                }

                double    nPad = 1e-4 * ( oRecord.nSize + fabs( oFrom.anCenter[ 0 ] ) + fabs( oFrom.anCenter[ 1 ] ) + fabs( oFrom.anCenter[ 2 ] ) );
                OptixAabb oBox;

                oBox.minX = (float)( anLow[ 0 ] - nPad );
                oBox.minY = (float)( anLow[ 1 ] - nPad );
                oBox.minZ = (float)( anLow[ 2 ] - nPad );
                oBox.maxX = (float)( anHigh[ 0 ] + nPad );
                oBox.maxY = (float)( anHigh[ 1 ] + nPad );
                oBox.maxZ = (float)( anHigh[ 2 ] + nPad );
                aoAabbs.push_back( oBox );
                anAnalytic.push_back( (int)nShape );
                anAnalyticPiece.push_back( (int)( nPiece - (size_t)oRecord.nFirstPiece ) );
            }
        }
        else if ( oFrom.nKind == RaySnapshot::SHAPE_LOCAL && oFrom.nLocalKind == RayShared::LOCAL_CURVES )
        {
                // Curves (1.8.1): each piece a curve of OptiX's own, in trees
                // of their own below.
            int nCurve = (int)oFrom.anLocal[ 0 ];

            if ( nCurve >= 0 && nCurve < (int)aoCurves.size() )
                aoCurves[ (size_t)nCurve ].nShape = (int)nShape;
        }
        else if ( oFrom.nKind != RaySnapshot::SHAPE_MESH && oFrom.nCsgRoot < 0 )
        {
                // Its box for the tree: its bounds, or (a plane) all but
                // everywhere.
            OptixAabb oBox;
            float     nFar = ( oFrom.nKind == RaySnapshot::SHAPE_PLANE ) ? 1e18f : 0.0f;

            oBox.minX = ( nFar > 0.0f ) ? -nFar : oTo.anMinimum[ 0 ];
            oBox.minY = ( nFar > 0.0f ) ? -nFar : oTo.anMinimum[ 1 ];
            oBox.minZ = ( nFar > 0.0f ) ? -nFar : oTo.anMinimum[ 2 ];
            oBox.maxX = ( nFar > 0.0f ) ? nFar : oTo.anMaximum[ 0 ];
            oBox.maxY = ( nFar > 0.0f ) ? nFar : oTo.anMaximum[ 1 ];
            oBox.maxZ = ( nFar > 0.0f ) ? nFar : oTo.anMaximum[ 2 ];
                // A little larger, for float rounding.
            if ( nFar == 0.0f )
            {
                float nPad = 1e-4f * ( 1.0f + ( oBox.maxX - oBox.minX ) + ( oBox.maxY - oBox.minY ) + ( oBox.maxZ - oBox.minZ ) );

                oBox.minX -= nPad;
                oBox.minY -= nPad;
                oBox.minZ -= nPad;
                oBox.maxX += nPad;
                oBox.maxY += nPad;
                oBox.maxZ += nPad;
            }
            aoAabbs.push_back( oBox );
            anAnalytic.push_back( (int)nShape );
            anAnalyticPiece.push_back( -1 );
        }
    }
    std::vector<RayGpu::GScalar>       aoScalars;
    std::vector<RayGpu::GColorSetting> aoColorSettings;

    for ( size_t nMaterial = 0; nMaterial < aoMaterials.size(); nMaterial++ )
    {
        const RaySnapshot::SMaterial   &oFrom = oSnapshot.aoMaterials[ nMaterial ];
        RayGpu::GMaterial              &oTo = aoMaterials[ nMaterial ];

        memset( &oTo, 0, sizeof( oTo ) );
        oTo.nKind = oFrom.nKind;
        oTo.nInfluence = (float)oFrom.nInfluence;
        Copy3( oTo.anColor, oFrom.anColor );
        oTo.nRoughness = (float)oFrom.nRoughness;
        oTo.nIndex = (float)oFrom.nIndex;
        oTo.nAbbe = (float)oFrom.nAbbe;
        oTo.bFilter = oFrom.bFilter;
        Copy3( oTo.anAttenuation, oFrom.anAttenuation );
        oTo.nAttenuationDistance = (float)oFrom.nAttenuationDistance;
        oTo.nIntensity = (float)oFrom.nIntensity;
        oTo.nEdge = (float)oFrom.nEdge;
        oTo.nSamples = oFrom.nSamples;
        oTo.nPower = (float)oFrom.nPower;
        Copy3( oTo.anN, oFrom.anN );
        Copy3( oTo.anK, oFrom.anK );
        oTo.nTexture = oFrom.nTexture;
        oTo.nTextureScale = (float)oFrom.nTextureScale;
        oTo.nTextureOffset = (float)oFrom.nTextureOffset;
        for ( int nSetting = 0; nSetting < 8; nSetting++ )
            oTo.anSettings[ nSetting ] = (float)oFrom.anSettings[ nSetting ];
        oTo.nFirstScalar = -1;
        oTo.nFirstColorSetting = -1;
        oTo.nInfluenceScalar = -1;
        if ( oFrom.oInfluence.nTexture >= 0 )
        {
            oTo.nInfluenceScalar = (int)aoScalars.size();
            aoScalars.push_back( Scalar( oFrom.oInfluence ) );
        }
        if ( oFrom.nKind == RaySnapshot::MATERIAL_PBR || oFrom.nKind == RaySnapshot::MATERIAL_LAYERED || oFrom.nKind == RaySnapshot::MATERIAL_HAIR )
        {
            int nScalars = ( oFrom.nKind == RaySnapshot::MATERIAL_PBR ) ? 3 :
                           ( oFrom.nKind == RaySnapshot::MATERIAL_HAIR ) ? (int)RaySnapshot::HAIR_SCALARS : (int)RaySnapshot::SCALARS;

            oTo.nFirstScalar = (int)aoScalars.size();
            for ( int nScalar = 0; nScalar < nScalars; nScalar++ )
                aoScalars.push_back( Scalar( oFrom.aoScalars[ nScalar ] ) );
        }
        if ( oFrom.nKind == RaySnapshot::MATERIAL_LAYERED || oFrom.nKind == RaySnapshot::MATERIAL_SUBSURFACE || oFrom.nKind == RaySnapshot::MATERIAL_HAIR )
        {
            oTo.nFirstColorSetting = (int)aoColorSettings.size();
            for ( int nColor = 0; nColor < RaySnapshot::COLORS; nColor++ )
            {
                RayGpu::GColorSetting oSetting;

                Copy3( oSetting.anColor, oFrom.aoColors[ nColor ].anColor );
                oSetting.nTexture = oFrom.aoColors[ nColor ].nTexture;
                oSetting.nScale = (float)oFrom.aoColors[ nColor ].nScale;
                oSetting.nOffset = (float)oFrom.aoColors[ nColor ].nOffset;
                aoColorSettings.push_back( oSetting );
            }
        }
        oTo.nFirstBase = oFrom.nFirstBase;
        oTo.nBases = oFrom.nBases;
        oTo.nLayers = oFrom.nLayers;
        oTo.nIndexScalar = -1;
        if ( oFrom.oIndex.nTexture >= 0 )
        {
            oTo.nIndexScalar = (int)aoScalars.size();
            aoScalars.push_back( Scalar( oFrom.oIndex ) );
        }
        oTo.nRoughnessScalar = -1;
        if ( oFrom.oRoughness.nTexture >= 0 )
        {
            oTo.nRoughnessScalar = (int)aoScalars.size();
            aoScalars.push_back( Scalar( oFrom.oRoughness ) );
        }
        oTo.bVolume = oFrom.bVolume;
        if ( oFrom.bVolume )
        {
            RayGpu::GColorSetting oSetting;

            Copy3( oSetting.anColor, oFrom.oVolumeColor.anColor );
            oSetting.nTexture = oFrom.oVolumeColor.nTexture;
            oSetting.nScale = (float)oFrom.oVolumeColor.nScale;
            oSetting.nOffset = (float)oFrom.oVolumeColor.nOffset;
            oTo.nVolumeColor = (int)aoColorSettings.size();
            aoColorSettings.push_back( oSetting );
            oTo.nVolumeDistanceScalar = (int)aoScalars.size();
            aoScalars.push_back( Scalar( oFrom.oVolumeDistance ) );
            oTo.nVolumeStep = (float)oFrom.nVolumeStep;
        }
    }
    for ( size_t nLight = 0; nLight < aoLights.size(); nLight++ )
    {
        const RaySnapshot::SLight  &oFrom = oSnapshot.aoLights[ nLight ];
        RayGpu::GLight             &oTo = aoLights[ nLight ];

        memset( &oTo, 0, sizeof( oTo ) );
        oTo.nKind = oFrom.nKind;
        oTo.nLight = oFrom.nLight;
        Copy3( oTo.anPosition, oFrom.anPosition );
        Copy3( oTo.anColor, oFrom.anColor );
        oTo.nRadius = (float)oFrom.nRadius;
        Copy3( oTo.anEdge1, oFrom.anEdge1 );
        Copy3( oTo.anEdge2, oFrom.anEdge2 );
        oTo.nSamples = oFrom.nSamples;
        oTo.nAttenuation = oFrom.nAttenuation;
        oTo.nDistance = (float)oFrom.nDistance;
        Copy3( oTo.anDirection, oFrom.anDirection );
        oTo.nAngle = (float)oFrom.nAngle;
        oTo.nFalloff = (float)oFrom.nFalloff;
        oTo.nProfile = oFrom.nProfile;
        oTo.nExponent = (float)oFrom.nExponent;
        oTo.nSpread = (float)oFrom.nSpread;
        oTo.nHotspot = (float)oFrom.nHotspot;
        oTo.nRim = (float)oFrom.nRim;
        oTo.nFirstTable = oFrom.nFirstTable;
        oTo.nTable = oFrom.nTable;
        oTo.nFilter = oFrom.nFilter;
        oTo.nFilterKind = oFrom.nFilterKind;
        oTo.nFilterSize = (float)oFrom.nFilterSize;
        oTo.nIntensityScalar = -1;
        oTo.nTintSetting = -1;
        if ( oFrom.oTint.nTexture >= 0 )
        {
            RayGpu::GColorSetting oSetting;

            Copy3( oSetting.anColor, oFrom.oTint.anColor );
            oSetting.nTexture = oFrom.oTint.nTexture;
            oSetting.nScale = (float)oFrom.oTint.nScale;
            oSetting.nOffset = (float)oFrom.oTint.nOffset;
            oTo.nTintSetting = (int)aoColorSettings.size();
            aoColorSettings.push_back( oSetting );
        }
        if ( oFrom.oIntensity.nTexture >= 0 )
        {
            oTo.nIntensityScalar = (int)aoScalars.size();
            aoScalars.push_back( Scalar( oFrom.oIntensity ) );
        }
    }

    std::vector<RayGpu::GTexture> aoTextures( oSnapshot.aoTextures.size() );

    for ( size_t nTexture = 0; nTexture < aoTextures.size(); nTexture++ )
    {
        const RaySnapshot::STexture    &oFrom = oSnapshot.aoTextures[ nTexture ];
        RayGpu::GTexture               &oTo = aoTextures[ nTexture ];

        memset( &oTo, 0, sizeof( oTo ) );
        oTo.nKind = oFrom.nKind;
        oTo.nScale = (float)oFrom.nScale;
        Copy3( oTo.anOrigin, oFrom.anOrigin );
        Copy3( oTo.anStretch, oFrom.anStretch );
        oTo.nTurbulence = (float)oFrom.nTurbulence;
        oTo.nOctaves = oFrom.nOctaves;
        oTo.nPermute = oFrom.nPermute;
        oTo.nFirstColor = oFrom.nFirstColor;
        oTo.nColors = oFrom.nColors;
        Copy3( oTo.anAxis, oFrom.anAxis );
        oTo.nMode = oFrom.nMode;
        oTo.nImage = oFrom.nImage;
        oTo.nWidth = oFrom.nWidth;
        oTo.nHeight = oFrom.nHeight;
        oTo.bRepeat = oFrom.bRepeat;
        oTo.bSrgb = oFrom.bSrgb;
        oTo.anUVScale[ 0 ] = (float)oFrom.anUVScale[ 0 ];
        oTo.anUVScale[ 1 ] = (float)oFrom.anUVScale[ 1 ];
        oTo.anUVOffset[ 0 ] = (float)oFrom.anUVOffset[ 0 ];
        oTo.anUVOffset[ 1 ] = (float)oFrom.anUVOffset[ 1 ];
        oTo.nMap = oFrom.nMap;
        oTo.bUV = oFrom.bUV;
        oTo.nFirstChild = oFrom.nFirstChild;
        oTo.nChildren = oFrom.nChildren;
        oTo.bAdd = oFrom.bAdd;
        oTo.nLineWidth = (float)oFrom.nLineWidth;
        oTo.nCavityKey = oFrom.nCavityKey;
        oTo.nFirstMip = oFrom.nFirstMip;
        oTo.nMipLevels = oFrom.nMipLevels;
        for ( int nAt = 0; nAt < 6; nAt++ )
            oTo.anCavity[ nAt ] = (float)oFrom.anCavity[ nAt ];
    }

    static_assert( (int)RayGpu::HAZES == (int)RaySnapshot::HAZES, "the GPU traces through as many hazes as the snapshot carries" );
    std::vector<RayGpu::GHaze> aoHazes( oSnapshot.aoHazes.size() );

    for ( size_t nHaze = 0; nHaze < aoHazes.size(); nHaze++ )
    {
        const RayShared::THaze<double> &oFrom = oSnapshot.aoHazes[ nHaze ].oHaze;
        RayShared::THaze<float>        &oTo = aoHazes[ nHaze ].oHaze;

        memset( &aoHazes[ nHaze ], 0, sizeof( aoHazes[ nHaze ] ) );
        oTo.oColor = RayShared::Color<float>( (float)oFrom.oColor.r, (float)oFrom.oColor.g, (float)oFrom.oColor.b );
        oTo.nDensity = (float)oFrom.nDensity;
        oTo.nHeightFalloff = (float)oFrom.nHeightFalloff;
        oTo.nBaseHeight = (float)oFrom.nBaseHeight;
        oTo.bMapped = oFrom.bMapped;
        oTo.nStep = (float)oFrom.nStep;
        oTo.bBounded = oFrom.bBounded;
        oTo.oMin = RayShared::Vec3<float>( (float)oFrom.oMin.x, (float)oFrom.oMin.y, (float)oFrom.oMin.z );
        oTo.oMax = RayShared::Vec3<float>( (float)oFrom.oMax.x, (float)oFrom.oMax.y, (float)oFrom.oMax.z );
        oTo.bEllipsoid = oFrom.bEllipsoid;
        oTo.nFade = (float)oFrom.nFade;
        oTo.nAnisotropy = (float)oFrom.nAnisotropy;
        oTo.nScatter = (float)oFrom.nScatter;
        oTo.nSteps = oFrom.nSteps;
        oTo.nScatterDepth = oFrom.nScatterDepth;
        aoHazes[ nHaze ].oDensity = Scalar( oSnapshot.aoHazes[ nHaze ].oDensity );
    }
    m_nHazes = (int)aoHazes.size();
    m_bHaze = oSnapshot.bHaze;

    std::vector<RayGpu::GBump> aoBumps( oSnapshot.aoBumps.size() );

    for ( size_t nBump = 0; nBump < aoBumps.size(); nBump++ )
    {
        const RaySnapshot::SBump &oFrom = oSnapshot.aoBumps[ nBump ];
        RayGpu::GBump            &oTo = aoBumps[ nBump ];

        oTo.nTexture = oFrom.nTexture;
        oTo.nMode = oFrom.nMode;
        oTo.oDepth = Scalar( oFrom.oDepth );
        oTo.oStrength = Scalar( oFrom.oStrength );
        oTo.nStep = (float)oFrom.nStep;
    }

    std::vector<RayGpu::GMaterialSet> aoMaterialSets( oSnapshot.aoMaterialSets.size() );

    for ( size_t nSet = 0; nSet < aoMaterialSets.size(); nSet++ )
    {
        aoMaterialSets[ nSet ].nFirst = oSnapshot.aoMaterialSets[ nSet ].nFirst;
        aoMaterialSets[ nSet ].nCount = oSnapshot.aoMaterialSets[ nSet ].nCount;
        aoMaterialSets[ nSet ].nBump = oSnapshot.aoMaterialSets[ nSet ].nBump;
    }

    std::vector<RayGpu::GModelImage> aoModelImages( oSnapshot.aoModelImages.size() );

    for ( size_t nImage = 0; nImage < aoModelImages.size(); nImage++ )
    {
        aoModelImages[ nImage ].nImage = oSnapshot.aoModelImages[ nImage ].nImage;
        aoModelImages[ nImage ].nAlpha = oSnapshot.aoModelImages[ nImage ].nAlpha;
        aoModelImages[ nImage ].nWidth = oSnapshot.aoModelImages[ nImage ].nWidth;
        aoModelImages[ nImage ].nHeight = oSnapshot.aoModelImages[ nImage ].nHeight;
    }

    std::vector<float> anFaceImageUVs( oSnapshot.anFaceImageUVs.begin(), oSnapshot.anFaceImageUVs.end() );
    std::vector<float> anFaceFactors( oSnapshot.anFaceFactors.begin(), oSnapshot.anFaceFactors.end() );
    std::vector<float> anFaceAlpha( oSnapshot.anFaceAlpha.begin(), oSnapshot.anFaceAlpha.end() );
    std::vector<float> anFilmWavelengths( oSnapshot.anFilmWavelengths.begin(), oSnapshot.anFilmWavelengths.end() );
    std::vector<float> anFilmWeights( oSnapshot.anFilmWeights.begin(), oSnapshot.anFilmWeights.end() );
    std::vector<float> anSheenTable( oSnapshot.anSheenTable.begin(), oSnapshot.anSheenTable.end() );
    std::vector<float> anTextureWeights( oSnapshot.anTextureWeights.begin(), oSnapshot.anTextureWeights.end() );
    std::vector<float> anCavityValues( oSnapshot.anCavityValues.begin(), oSnapshot.anCavityValues.end() );
    std::vector<RayGpu::GCutout> aoCutouts( oSnapshot.aoCutouts.size() );

    for ( size_t nCut = 0; nCut < aoCutouts.size(); nCut++ )
    {
        const RaySnapshot::SCutout &oFrom = oSnapshot.aoCutouts[ nCut ];
        RayGpu::GCutout            &oTo = aoCutouts[ nCut ];

        oTo.nImage = oFrom.nImage;
        oTo.nAlpha = oFrom.nAlpha;
        oTo.nWidth = oFrom.nWidth;
        oTo.nHeight = oFrom.nHeight;
        oTo.nChannel = oFrom.nChannel;
        oTo.nCutoff = (float)oFrom.nCutoff;
        for ( int nAxis = 0; nAxis < 2; nAxis++ )
        {
            oTo.anUVScale[ nAxis ] = (float)oFrom.anUVScale[ nAxis ];
            oTo.anUVOffset[ nAxis ] = (float)oFrom.anUVOffset[ nAxis ];
        }
        oTo.bRepeat = oFrom.bRepeat;
    }

    std::vector<float> anFaceColors( oSnapshot.anFaceColors.begin(), oSnapshot.anFaceColors.end() );
    std::vector<float> anRampColors( oSnapshot.anRampColors.begin(), oSnapshot.anRampColors.end() );
    std::vector<float> anProfileTables( oSnapshot.anProfileTables.begin(), oSnapshot.anProfileTables.end() );

    std::vector<float> anAreaSums( oSnapshot.anAreaSums.begin(), oSnapshot.anAreaSums.end() );
    std::vector<float> anSpines( oSnapshot.anSpines.begin(), oSnapshot.anSpines.end() );

        // Will it fit? The scene's arrays, about twice the triangles again
        // for their tree, the colors of the largest launch, and what the
        // threads keep: their shared stacks and 8 KB each of their own, which
        // the driver takes at the first launch (and fails it if it can't).
    cudaDeviceProp oProperties;

    RAY_CUDA_TRY( cudaGetDeviceProperties( &oProperties, 0 ), "cudaGetDeviceProperties" );
    size_t nFree = 0;
    size_t nTotal = 0;
    size_t nNeeded = oSnapshot.abImages.size() + aoShapes.size() * sizeof( RayGpu::GShape ) + aoMaterials.size() * sizeof( RayGpu::GMaterial ) +
                     ( oSnapshot.anTriangles.size() + oSnapshot.anTriangleShape.size() ) * sizeof( int ) +
                     ( oSnapshot.anPoints.size() + oSnapshot.anPointNormals.size() + oSnapshot.anPointUVs.size() + oSnapshot.anRestPoints.size() +
                       oSnapshot.anFaceNormals.size() + anAreaSums.size() + anSpines.size() ) * sizeof( float ) +
                     ( oSnapshot.anTriangles.size() / 3 ) * 72 + aoPhotons.size() * ( sizeof( RayGpu::GPhoton ) + sizeof( RayGpu::GPhotonAt ) ) +
                     aoPhotonCells.size() * sizeof( RayGpu::GPhotonCell ) + ( 64u << 20 ) +
                     GpuThreads( oProperties ) * ( (size_t)RayGpu::STACK_FAR * RayGpu::STACK_RAY_BYTES + 8192 );

    RAY_CUDA_TRY( cudaMemGetInfo( &nFree, &nTotal ), "cudaMemGetInfo" );
    if ( nNeeded > nFree )
    {
        char acMessage[ 200 ];

        snprintf( acMessage, sizeof( acMessage ), "the scene needs about %.0f MB on the GPU, which has %.0f MB free",
                  (double)nNeeded / 1048576.0, (double)nFree / 1048576.0 );
        strError = acMessage;
        return FALSE;
    }

        // The patch surfaces' float copies (SharedBezier.h), their boxes
        // widened by a millionth of each surface's size.
    std::vector<float>                    anBezierPointsF( oSnapshot.anBezierPoints.begin(), oSnapshot.anBezierPoints.end() );
    std::vector<RayShared::SBezierPieceF> aoBezierPiecesF( oSnapshot.aoBezierPieces.size() );
    std::vector<RayShared::SBezierNodeF>  aoBezierNodesF( oSnapshot.aoBezierNodes.size() );

    for ( size_t nRecord = 0; nRecord < oSnapshot.aoBeziers.size(); nRecord++ )
    {
        const RayShared::SBezierRecord &oRecord = oSnapshot.aoBeziers[ nRecord ];
        size_t                          nPieceEnd = ( nRecord + 1 < oSnapshot.aoBeziers.size() ) ? (size_t)oSnapshot.aoBeziers[ nRecord + 1 ].nFirstPiece
                                                                                                  : oSnapshot.aoBezierPieces.size();
        double                          nPad = 1e-6 * oRecord.nSize;

        for ( size_t n = (size_t)oRecord.nFirstPiece; n < nPieceEnd; n++ )
            aoBezierPiecesF[ n ] = RayShared::BezierPieceF( oSnapshot.aoBezierPieces[ n ], nPad );
        for ( int n = 0; n < oRecord.nNodes; n++ )
            aoBezierNodesF[ (size_t)( oRecord.nFirstNode + n ) ] = RayShared::BezierNodeF( oSnapshot.aoBezierNodes[ (size_t)( oRecord.nFirstNode + n ) ], nPad );
    }
    std::vector<float> anCurvePointsF( oSnapshot.anCurvePoints.begin(), oSnapshot.anCurvePoints.end() );
    std::vector<float> anAimRowsF( oSnapshot.oEnvironment.anAimRows.begin(), oSnapshot.oEnvironment.anAimRows.end() );
    std::vector<float> anAimCellsF( oSnapshot.oEnvironment.anAimCells.begin(), oSnapshot.oEnvironment.anAimCells.end() );

    const size_t       nCurvePieces = aoCurves.empty() ? 0 : (size_t)aoCurves.back().nFirstSegment + (size_t)aoCurves.back().nSegments;

    m_bCurves = ( nCurvePieces == 0 ) ? FALSE : TRUE;
    if ( ! UploadHairs( oSnapshot, aoCurves, strError ) )
        return FALSE;
    if ( ! UploadVector( m_oShapes, aoShapes, strError ) || ! UploadVector( m_oMaterials, aoMaterials, strError ) ||
         ! UploadVector( m_oLights, aoLights, strError ) || ! UploadVector( m_oTriangles, oSnapshot.anTriangles, strError ) || ! UploadVector( m_oPoints, oSnapshot.anPoints, strError ) ||
         ! UploadVector( m_oFaceNormals, oSnapshot.anFaceNormals, strError ) || ! UploadVector( m_oPointNormals, oSnapshot.anPointNormals, strError ) ||
         ! UploadVector( m_oAreaSums, anAreaSums, strError ) || ! UploadVector( m_oSpines, anSpines, strError ) ||
         ! UploadVector( m_oCsgParts, oSnapshot.anCsgParts, strError ) ||
         ! UploadVector( m_oLathes, oSnapshot.aoLathes, strError ) || ! UploadVector( m_oLathePieces, oSnapshot.aoLathePieces, strError ) ||
         ! UploadVector( m_oLatheRegion, oSnapshot.anLatheRegion, strError ) ||
         ! UploadVector( m_oBlobs, oSnapshot.aoBlobs, strError ) || ! UploadVector( m_oBlobBalls, oSnapshot.aoBlobBalls, strError ) ||
         ! UploadVector( m_oImplicits, oSnapshot.aoImplicits, strError ) || ! UploadVector( m_oImplicitOps, oSnapshot.aoImplicitOps, strError ) ||
         ! UploadVector( m_oBeziers, oSnapshot.aoBeziers, strError ) ||
         ! UploadVector( m_oBezierPatches, oSnapshot.aoBezierPatches, strError ) ||
         ! UploadVector( m_oBezierPoints, oSnapshot.anBezierPoints, strError ) ||
         ! UploadVector( m_oBezierPointsF, anBezierPointsF, strError ) ||
         ! UploadVector( m_oBezierPieces, aoBezierPiecesF, strError ) ||
         ! UploadVector( m_oBezierNodes, aoBezierNodesF, strError ) ||
         ! UploadVector( m_oBezierOrder, oSnapshot.anBezierOrder, strError ) ||
         ! UploadVector( m_oCurves, aoCurves, strError ) ||
         ! UploadVector( m_oCurvePoints, anCurvePointsF, strError ) ||
         ! UploadVector( m_oCurveStrand, oSnapshot.anCurveStrand, strError ) ||
         ! UploadVector( m_oCurveRoots, oSnapshot.anCurveRoots, strError ) ||
         ! UploadVector( m_oAimRows, anAimRowsF, strError ) ||
         ! UploadVector( m_oAimCells, anAimCellsF, strError ) ||
         ! UploadVector( m_oTriangleShape, oSnapshot.anTriangleShape, strError ) ||
         ! UploadVector( m_oAnalytic, anAnalytic, strError ) || ! UploadVector( m_oAnalyticPiece, anAnalyticPiece, strError ) || ! UploadVector( m_oGlowing, oSnapshot.anGlowing, strError ) ||
         ! UploadVector( m_oObjects, aoObjects, strError ) ||
         ! MakeStackBlocks( strError ) || ! UploadVector( m_oPhotonsAt, aoPhotonsAt, strError ) || ! UploadVector( m_oPhotons, aoPhotons, strError ) || ! UploadVector( m_oPhotonCells, aoPhotonCells, strError ) ||
         ! UploadVector( m_oAabbs, aoAabbs, strError ) || ! UploadVector( m_oTextures, aoTextures, strError ) ||
         ! UploadVector( m_oBumps, aoBumps, strError ) ||
         ! UploadVector( m_oScalars, aoScalars, strError ) || ! UploadVector( m_oHazes, aoHazes, strError ) ||
         ! UploadVector( m_oColorSettings, aoColorSettings, strError ) ||
         ! UploadVector( m_oMaterialSets, aoMaterialSets, strError ) ||
         ! UploadVector( m_oTriangleSets, oSnapshot.anTriangleSets, strError ) ||
         ! UploadVector( m_oCavityPairs, oSnapshot.anCavityPairs, strError ) || ! UploadVector( m_oCavityValues, anCavityValues, strError ) ||
         ! UploadVector( m_oMipPixels, oSnapshot.anMipPixels, strError ) ||
         ! UploadVector( m_oFaceColors, anFaceColors, strError ) ||
         ! UploadVector( m_oCutouts, aoCutouts, strError ) ||
         ! UploadVector( m_oModelImages, aoModelImages, strError ) ||
         ! UploadVector( m_oFaceImages, oSnapshot.anFaceImages, strError ) ||
         ! UploadVector( m_oFaceImageUVs, anFaceImageUVs, strError ) ||
         ! UploadVector( m_oFaceFactors, anFaceFactors, strError ) ||
         ! UploadVector( m_oFaceAlpha, anFaceAlpha, strError ) ||
         ! UploadVector( m_oRestPoints, oSnapshot.anRestPoints, strError ) ||
         ! UploadVector( m_oTextureChildren, oSnapshot.anTextureChildren, strError ) ||
         ! UploadVector( m_oFilmWavelengths, anFilmWavelengths, strError ) ||
         ! UploadVector( m_oFilmWeights, anFilmWeights, strError ) ||
         ! UploadVector( m_oSheenTable, anSheenTable, strError ) ||
         ! UploadVector( m_oTextureWeights, anTextureWeights, strError ) ||
         ! UploadVector( m_oPermute, oSnapshot.abPermute, strError ) || ! UploadVector( m_oRampColors, anRampColors, strError ) ||
         ! UploadVector( m_oProfileTables, anProfileTables, strError ) ||
         ! UploadVector( m_oPointUVs, oSnapshot.anPointUVs, strError ) ||
         ! UploadVector( m_oSkyPixels, oSnapshot.oEnvironment.anPixels, strError ) ||
         ! UploadVector( m_oSkyMap, oSnapshot.oEnvironment.anMap, strError ) ||
         ! UploadVector( m_oImages, oSnapshot.abImages, strError ) )
        return FALSE;

        // The trees: the triangles on the hardware's, the analytic shapes
        // as custom primitives, under one instance each.
    std::vector<OptixInstance> aoInstances;
    unsigned int               nFlags = OPTIX_GEOMETRY_FLAG_NONE;

    if ( ! oSnapshot.anTriangles.empty() )
    {
        OptixBuildInput        oInput;
        CUdeviceptr            nVertices = m_oPoints.Pointer();
        OptixTraversableHandle nHandle = 0;

        memset( &oInput, 0, sizeof( oInput ) );
        oInput.type = OPTIX_BUILD_INPUT_TYPE_TRIANGLES;
        oInput.triangleArray.vertexFormat = OPTIX_VERTEX_FORMAT_FLOAT3;
        oInput.triangleArray.vertexStrideInBytes = sizeof( float ) * 3;
        oInput.triangleArray.numVertices = (unsigned int)( oSnapshot.anPoints.size() / 3 );
        oInput.triangleArray.vertexBuffers = &nVertices;
        oInput.triangleArray.indexFormat = OPTIX_INDICES_FORMAT_UNSIGNED_INT3;
        oInput.triangleArray.indexStrideInBytes = sizeof( int ) * 3;
        oInput.triangleArray.numIndexTriplets = (unsigned int)( oSnapshot.anTriangles.size() / 3 );
        oInput.triangleArray.indexBuffer = m_oTriangles.Pointer();
        oInput.triangleArray.flags = &nFlags;
        oInput.triangleArray.numSbtRecords = 1;
        if ( ! BuildTree( oInput, m_oTriangleTree, nHandle, strError ) )
            return FALSE;

        OptixInstance oInstance;

        memset( &oInstance, 0, sizeof( oInstance ) );
        oInstance.transform[ 0 ] = oInstance.transform[ 5 ] = oInstance.transform[ 10 ] = 1.0f;
        oInstance.instanceId = 0;
        oInstance.sbtOffset = 0;
        oInstance.visibilityMask = RayGpu::MASK_SOLID;
        oInstance.flags = OPTIX_INSTANCE_FLAG_NONE;
        oInstance.traversableHandle = nHandle;
        aoInstances.push_back( oInstance );
    }
    if ( ! aoAabbs.empty() )
    {
        OptixBuildInput        oInput;
        CUdeviceptr            nBoxes = m_oAabbs.Pointer();
        OptixTraversableHandle nHandle = 0;

        memset( &oInput, 0, sizeof( oInput ) );
        oInput.type = OPTIX_BUILD_INPUT_TYPE_CUSTOM_PRIMITIVES;
        oInput.customPrimitiveArray.aabbBuffers = &nBoxes;
        oInput.customPrimitiveArray.numPrimitives = (unsigned int)aoAabbs.size();
        oInput.customPrimitiveArray.flags = &nFlags;
        oInput.customPrimitiveArray.numSbtRecords = 1;
        if ( ! BuildTree( oInput, m_oAnalyticTree, nHandle, strError ) )
            return FALSE;

        OptixInstance oInstance;

        memset( &oInstance, 0, sizeof( oInstance ) );
        oInstance.transform[ 0 ] = oInstance.transform[ 5 ] = oInstance.transform[ 10 ] = 1.0f;
        oInstance.instanceId = 1;
        oInstance.sbtOffset = 1;
        oInstance.visibilityMask = RayGpu::MASK_SOLID;
        oInstance.flags = OPTIX_INSTANCE_FLAG_NONE;
        oInstance.traversableHandle = nHandle;
        aoInstances.push_back( oInstance );
    }

        // The curves in one tree; or very many (fur blurred by its skin's
        // motion has every hair once a step) in several, as building a tree
        // takes far more room than it does once it is built (2.2). When there
        // is no room to build one, half as many are tried (2.3.1), so the
        // last of millions of hairs fit in what the others left; several
        // trees trace as fast as one.
    const size_t    LEAST_IN_A_TREE = 100000;
    size_t          nInTree = 2500000;

    m_apCurveTrees.clear();
    for ( size_t c = 0; c < 3; c++ )
    {
        m_anCurveLow[ c ] = FLT_MAX;
        m_anCurveHigh[ c ] = -FLT_MAX;
    }

    for ( size_t nFirst = 0; nFirst < nCurvePieces; )
    {
        OptixTraversableHandle  nHandle = 0;
        size_t                  nCount = 0;

        m_apCurveTrees.emplace_back( new SDeviceBuffer );
        for ( ;; )
        {
            nCount = (std::min)( nInTree, nCurvePieces - nFirst );
            if ( BuildCurveTree( oSnapshot, aoCurves, nFirst, nCount, *m_apCurveTrees.back(), nHandle, strError ) )
                break;
            if ( nCount <= LEAST_IN_A_TREE )
                return FALSE;
            strError.clear();
            nInTree = nCount / 2;
            m_apCurveTrees.back()->Free();
        }
        nFirst += nCount;

        OptixInstance oInstance;

        memset( &oInstance, 0, sizeof( oInstance ) );
        oInstance.transform[ 0 ] = oInstance.transform[ 5 ] = oInstance.transform[ 10 ] = 1.0f;
        oInstance.instanceId = 2;
        oInstance.sbtOffset = 2;
        oInstance.visibilityMask = RayGpu::MASK_CURVES;
        oInstance.flags = OPTIX_INSTANCE_FLAG_NONE;
        oInstance.traversableHandle = nHandle;
        aoInstances.push_back( oInstance );
    }

    OptixTraversableHandle nTop = 0;

    if ( ! aoInstances.empty() )
    {
        OptixBuildInput oInput;

        if ( ! UploadVector( m_oInstances, aoInstances, strError ) )
            return FALSE;
        memset( &oInput, 0, sizeof( oInput ) );
        oInput.type = OPTIX_BUILD_INPUT_TYPE_INSTANCES;
        oInput.instanceArray.instances = m_oInstances.Pointer();
        oInput.instanceArray.numInstances = (unsigned int)aoInstances.size();
        if ( ! BuildTree( oInput, m_oTopTree, nTop, strError ) )
            return FALSE;
    }

        // The launch's scene and settings; the tile is filled in for each.
    const RaySnapshot::SCamera &oCamera = oSnapshot.oCamera;
    RayGpu::GLaunch            &oLaunch = m_oLaunch;

    memset( &oLaunch, 0, sizeof( oLaunch ) );
    oLaunch.nTraversable = (unsigned long long)nTop;
    oLaunch.pShapes = (const RayGpu::GShape *)m_oShapes.pData;
    oLaunch.pMaterials = (const RayGpu::GMaterial *)m_oMaterials.pData;
    oLaunch.pTriangles = (const int *)m_oTriangles.pData;
    oLaunch.pPoints = (const float *)m_oPoints.pData;
    oLaunch.pFaceNormals = (const float *)m_oFaceNormals.pData;
    oLaunch.pPointNormals = (const float *)m_oPointNormals.pData;
    oLaunch.pAreaSums = (const float *)m_oAreaSums.pData;
    oLaunch.pSpines = (const float *)m_oSpines.pData;
    oLaunch.pCsgParts = (const int *)m_oCsgParts.pData;
    oLaunch.pLathes = (const RayShared::SLatheRecord *)m_oLathes.pData;
    oLaunch.pLathePieces = (const RayShared::SLathePiece *)m_oLathePieces.pData;
    oLaunch.pLatheRegion = (const double *)m_oLatheRegion.pData;
    oLaunch.pBlobs = (const RayShared::SBlobRecord *)m_oBlobs.pData;
    oLaunch.pBlobBalls = (const RayShared::SBlobBall *)m_oBlobBalls.pData;
    oLaunch.pImplicits = (const RayShared::SImplicitRecord *)m_oImplicits.pData;
    oLaunch.pImplicitOps = (const RayShared::SExprOp *)m_oImplicitOps.pData;
    oLaunch.pBeziers = (const RayShared::SBezierRecord *)m_oBeziers.pData;
    oLaunch.pBezierPatches = (const RayShared::SBezierPatch *)m_oBezierPatches.pData;
    oLaunch.pBezierPoints = (const double *)m_oBezierPoints.pData;
    oLaunch.pBezierPointsF = (const float *)m_oBezierPointsF.pData;
    oLaunch.pBezierPieces = (const RayShared::SBezierPieceF *)m_oBezierPieces.pData;
    oLaunch.pBezierNodes = (const RayShared::SBezierNodeF *)m_oBezierNodes.pData;
    oLaunch.pBezierOrder = (const int *)m_oBezierOrder.pData;
    oLaunch.pCurves = (const RayShared::SCurveRecord *)m_oCurves.pData;
    oLaunch.pCurvePoints = (const float *)m_oCurvePoints.pData;
    oLaunch.pCurveStrand = (const int *)m_oCurveStrand.pData;
    oLaunch.pCurveHairs = (const float *)m_oCurveHairs.pData;
    oLaunch.nCurves = (int)aoCurves.size();
    oLaunch.nCurveReach = 0.0f;
    if ( nCurvePieces > 0 )
    {
        float anHalf[ 3 ];

        for ( size_t c = 0; c < 3; c++ )
            anHalf[ c ] = 0.5f * ( m_anCurveHigh[ c ] - m_anCurveLow[ c ] );
        oLaunch.oCurveCenter = RayShared::Vec3<float>( m_anCurveLow[ 0 ] + anHalf[ 0 ], m_anCurveLow[ 1 ] + anHalf[ 1 ], m_anCurveLow[ 2 ] + anHalf[ 2 ] );
        oLaunch.nCurveReach = 1.001f * sqrtf( ( anHalf[ 0 ] * anHalf[ 0 ] ) + ( anHalf[ 1 ] * anHalf[ 1 ] ) + ( anHalf[ 2 ] * anHalf[ 2 ] ) );
    }
    oLaunch.pCurveRoots = (const float *)m_oCurveRoots.pData;
    oLaunch.nCurveRoots = (int)( oSnapshot.anCurveRoots.size() / 6 );
    oLaunch.pTriangleShape = (const int *)m_oTriangleShape.pData;
    oLaunch.pPointUVs = (const float *)m_oPointUVs.pData;
    oLaunch.pAnalytic = (const int *)m_oAnalytic.pData;
    oLaunch.pAnalyticPiece = (const int *)m_oAnalyticPiece.pData;
    oLaunch.pLights = (const RayGpu::GLight *)m_oLights.pData;
    oLaunch.pGlowing = (const int *)m_oGlowing.pData;
    oLaunch.pObjects = (const RayGpu::GObject *)m_oObjects.pData;
    oLaunch.nObjects = (int)oSnapshot.aoObjects.size();
    oLaunch.pStackBlocks = m_oStackBlocks.pData;
    oLaunch.pStackTaken = (unsigned int *)m_oStackTaken.pData;
    oLaunch.nStackBlocks = (int)( m_oStackTaken.nBytes / sizeof( unsigned int ) );
    oLaunch.pPhotonsAt = (const RayGpu::GPhotonAt *)m_oPhotonsAt.pData;
    oLaunch.pPhotons = (const RayGpu::GPhoton *)m_oPhotons.pData;
    oLaunch.pPhotonCells = (const RayGpu::GPhotonCell *)m_oPhotonCells.pData;
    oLaunch.nPhotons = (int)oSnapshot.aoPhotons.size();
    oLaunch.nPhotonSlots = (int)oSnapshot.aoPhotonCells.size();
    oLaunch.nCausticRadius = oSnapshot.nCausticRadius;
    oLaunch.pTextures = (const RayGpu::GTexture *)m_oTextures.pData;
    oLaunch.pBumps = (const RayGpu::GBump *)m_oBumps.pData;
    oLaunch.pScalars = (const RayGpu::GScalar *)m_oScalars.pData;
    oLaunch.pHazes = (const RayGpu::GHaze *)m_oHazes.pData;
    oLaunch.nHazes = m_nHazes;
    oLaunch.bHaze = m_bHaze;
    oLaunch.pColorSettings = (const RayGpu::GColorSetting *)m_oColorSettings.pData;
    oLaunch.pMaterialSets = (const RayGpu::GMaterialSet *)m_oMaterialSets.pData;
    oLaunch.pTriangleSets = (const int *)m_oTriangleSets.pData;
    oLaunch.pCavityPairs = (const int *)m_oCavityPairs.pData;
    oLaunch.pCavityValues = (const float *)m_oCavityValues.pData;
    oLaunch.pMipPixels = (const float *)m_oMipPixels.pData;
    oLaunch.bTextureFiltering = oSnapshot.bTextureFiltering ? 1 : 0;
    oLaunch.nConeSpread = oSnapshot.bTextureFiltering ? (float)oSnapshot.oCamera.nConeSpread : 0.0f;
    oLaunch.bMotion = oSnapshot.oCamera.bMotion;
    oLaunch.bSpectral = oSnapshot.oCamera.bSpectral;
    for ( int nIndex = 0; nIndex < 3; nIndex++ )
        oLaunch.anSpectrumAverage[ nIndex ] = (float)oSnapshot.oCamera.anSpectrumAverage[ nIndex ];
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
        oLaunch.anMove[ nAxis ] = (float)oSnapshot.oCamera.anMove[ nAxis ];
    oLaunch.pFaceColors = (const float *)m_oFaceColors.pData;
    oLaunch.pCutouts = (const RayGpu::GCutout *)m_oCutouts.pData;
    oLaunch.pModelImages = (const RayGpu::GModelImage *)m_oModelImages.pData;
    oLaunch.pFaceImages = (const int *)m_oFaceImages.pData;
    oLaunch.pFaceImageUVs = (const float *)m_oFaceImageUVs.pData;
    oLaunch.pFaceFactors = (const float *)m_oFaceFactors.pData;
    oLaunch.pFaceAlpha = (const float *)m_oFaceAlpha.pData;
    oLaunch.pRestPoints = (const float *)m_oRestPoints.pData;
    oLaunch.pTextureChildren = (const int *)m_oTextureChildren.pData;
    oLaunch.pFilmWavelengths = (const float *)m_oFilmWavelengths.pData;
    oLaunch.pFilmWeights = (const float *)m_oFilmWeights.pData;
    oLaunch.pSheenTable = (const float *)m_oSheenTable.pData;
    oLaunch.pTextureWeights = (const float *)m_oTextureWeights.pData;
    oLaunch.pPermute = (const unsigned char *)m_oPermute.pData;
    oLaunch.pRampColors = (const float *)m_oRampColors.pData;
    oLaunch.pImages = (const unsigned char *)m_oImages.pData;
    oLaunch.pProfileTables = (const float *)m_oProfileTables.pData;
    oLaunch.nShapes = (int)aoShapes.size();
    oLaunch.nLights = (int)aoLights.size();
    oLaunch.nGlowing = (int)oSnapshot.anGlowing.size();
    oLaunch.nLightPicks = oSnapshot.nLightPicks;
    oLaunch.nTriangles = (int)( oSnapshot.anTriangles.size() / 3 );
    for ( const RayGpu::GShape &oShape : aoShapes )
    {
        oLaunch.nShapeKinds |= 1 << oShape.nKind;
        if ( oShape.nKind == RaySnapshot::SHAPE_LOCAL )
            oLaunch.nLocalKinds |= 1 << oShape.nLocalKind;
    }
    for ( const RayGpu::GMaterial &oMaterial : aoMaterials )
        oLaunch.nMaterialKinds |= 1 << oMaterial.nKind;
    for ( const RayGpu::GLight &oLight : aoLights )
        oLaunch.nLightKinds |= 1 << oLight.nKind;
    for ( const RayGpu::GTexture &oTexture : aoTextures )
        oLaunch.nTextureKinds |= 1 << oTexture.nKind;
    Copy3( oLaunch.anPosition, oCamera.anPosition );
    Copy3( oLaunch.anForward, oCamera.anForward );
    Copy3( oLaunch.anRight, oCamera.anRight );
    Copy3( oLaunch.anTop, oCamera.anTop );

        // CCamera::RayDirection's half sizes, in double as it works them out.
    double nHalfHeight = tan( oCamera.nVerticalAngle / 2.0 );
    double nAspect = ( oCamera.nWidth > 0 && oCamera.nHeight > 0 ) ? (double)oCamera.nWidth / (double)oCamera.nHeight : 1.0;

    oLaunch.nHalfHeight = (float)nHalfHeight;
    oLaunch.nHalfWidth = (float)( nHalfHeight * nAspect );
    oLaunch.nWidth = ( oCamera.nWidth > 0 ) ? oCamera.nWidth : 1;
    oLaunch.nHeight = ( oCamera.nHeight > 0 ) ? oCamera.nHeight : 1;
    oLaunch.nGrid = oCamera.nGrid;
    oLaunch.bAdaptive = oCamera.bAdaptive;
    oLaunch.nAdaptiveMinimum = oCamera.nAdaptiveMinimum;
    oLaunch.nAdaptiveMaximum = oCamera.nAdaptiveMaximum;
    oLaunch.dAdaptiveThreshold = oCamera.nAdaptiveThreshold;
    oLaunch.bAdaptiveChannels = oCamera.bAdaptiveChannels;
    oLaunch.pAdaptiveFactor = NULL;
    if ( ! oCamera.adAdaptiveFactor.empty() )
    {
        if ( ! UploadVector( m_oAdaptiveFactor, oCamera.adAdaptiveFactor, strError ) )
            return FALSE;
        oLaunch.pAdaptiveFactor = (const double *)m_oAdaptiveFactor.pData;
    }
    oLaunch.nSeedKey = oCamera.nSeedKey;
    oLaunch.nNoiseSeed = oCamera.nNoiseSeed;
    oLaunch.nClamp = (float)oCamera.nClamp;
    Copy3( oLaunch.anBackground, oSnapshot.anBackground );

    const RaySnapshot::SEnvironment &oSky = oSnapshot.oEnvironment;

    oLaunch.bEnvironment = oSky.bOn;
    oLaunch.bEnvironmentImage = oSky.bImage;
    Copy3( oLaunch.anZenith, oSky.anZenith );
    Copy3( oLaunch.anHorizon, oSky.anHorizon );
    Copy3( oLaunch.anGround, oSky.anGround );
    oLaunch.nSkyExponent = (float)oSky.nExponent;
    oLaunch.nSkyIntensity = (float)oSky.nIntensity;
    oLaunch.nSkyRotation = (float)oSky.nRotation;
    oLaunch.nSkySamples = oSky.nSamples;
    oLaunch.nSkyWidth = oSky.nWidth;
    oLaunch.nSkyHeight = oSky.nHeight;
    oLaunch.pSkyPixels = (const float *)m_oSkyPixels.pData;
    oLaunch.nMapWidth = oSky.nMapWidth;
    oLaunch.nMapHeight = oSky.nMapHeight;
    oLaunch.pSkyMap = (const float *)m_oSkyMap.pData;
    oLaunch.nAimWidth = oSky.bImage ? oSky.nAimWidth : 0;
    oLaunch.nAimHeight = oSky.bImage ? oSky.nAimHeight : 0;
    oLaunch.pAimRows = (const float *)m_oAimRows.pData;
    oLaunch.pAimCells = (const float *)m_oAimCells.pData;
    oLaunch.bPath = oSnapshot.bPath;
    oLaunch.nIndirectBounces = oSnapshot.nIndirectBounces;
    oLaunch.nIndirectSamples = oSnapshot.nIndirectSamples;
    oLaunch.nIndirectMethod = oSnapshot.nIndirectMethod;
    oLaunch.nIndirectObjects = oSnapshot.nIndirectObjects;
    oLaunch.nIndirectDistance = (float)oSnapshot.nIndirectDistance;
    oLaunch.nIndirectStrength = (float)oSnapshot.nIndirectStrength;
    oLaunch.nPathBounces = oSnapshot.nPathBounces;
    oLaunch.nPathRoulette = oSnapshot.nPathRoulette;
    oLaunch.nMaximumDepth = oSnapshot.nMaximumDepth;
    oLaunch.nDepthThreshold = (float)oSnapshot.nDepthThreshold;
    oLaunch.pCounts = (unsigned long long *)m_oCounts.pData;
    return TRUE;
}

    // Everything a launch of the scene needs on the GPU but its program.
BOOL CCudaBackend::UploadScene( CScene &oScene, std::string &strError )
{
    SSceneSnapshot oSnapshot;

    Forget();
    m_nLaunchPixels = LAUNCH_PIXELS;
    m_dPixelSeconds = 0.0;
    m_bMayMove = ( oScene.GetCamera().HasKeys() && oScene.GetSettings().GetAnimation().nShutter > 0.0 ) ? TRUE : FALSE;
    m_bMayFocus = ( oScene.IsAnimated() && oScene.GetSettings().GetCausticPhotons() > 0 && ! oScene.GetSettings().IsPathTracing() ) ? TRUE : FALSE;
    if ( ! MakeContext( strError ) )
        return FALSE;
    if ( ! oSnapshot.Build( oScene ) )
    {
        strError = "the GPU can't render " + oSnapshot.Unsupported() + " yet";
        return FALSE;
    }
    if ( ! Upload( oSnapshot, strError ) )
        return FALSE;
    m_bLens = oSnapshot.oCamera.bLens ? TRUE : FALSE;
        // A chromatic lens's three channels, or traced spectrally, its four
        // wavelengths (RaySpectrum::PARTS), made on the host.
    m_nChannels = ( oSnapshot.oCamera.nChannels == 3 ) ? ( oSnapshot.oCamera.bSpectral ? RayShared::SPECTRUM_PARTS : 3 ) : 1;
    m_oLaunch.nChannels = m_nChannels;
    m_oLaunch.pLens = NULL;
    m_oLaunch.bLens = 0;
    for ( int nSlot = 0; nSlot < 4; nSlot++ )
        m_oLaunch.apLensPass[ nSlot ] = NULL;
    if ( m_bLens )
    {
            // A lens the shared code traces makes its camera rays on the
            // GPU; any other (ghosts, or a mirrored camera without a lens)
            // has them made on the host.
        std::vector<RayShared::SLensRecord>  aoLens( 1 );
        std::vector<RayShared::SLensSurface> aoSurfaces;
        std::vector<RayShared::SLensPupil>   aoPupils;
        std::vector<double>                  aanPass[ 4 ];

        if ( m_nChannels != RayShared::SPECTRUM_PARTS && oScene.GetCamera().LensSnapshot( oScene.GetSettings().NoiseKey(), aoLens[ 0 ], aoSurfaces, aoPupils, aanPass ) )
        {
                // In float, as the GPU traces it.
            std::vector<RayShared::TLensRecord<float>>  aoLensF( 1, RayShared::LensRecordAs<float>( aoLens[ 0 ] ) );
            std::vector<RayShared::TLensSurface<float>> aoSurfacesF;
            std::vector<RayShared::TLensPupil<float>>   aoPupilsF;

            for ( size_t n = 0; n < aoSurfaces.size(); n++ )
                aoSurfacesF.push_back( RayShared::LensSurfaceAs<float>( aoSurfaces[ n ] ) );
            for ( size_t n = 0; n < aoPupils.size(); n++ )
                aoPupilsF.push_back( RayShared::LensPupilAs<float>( aoPupils[ n ] ) );
            if ( ! UploadVector( m_oLens, aoLensF, strError ) || ! UploadVector( m_oLensSurfaces, aoSurfacesF, strError ) ||
                 ! UploadVector( m_oLensPupils, aoPupilsF, strError ) )
                return FALSE;
            for ( int nSlot = 0; nSlot < 4; nSlot++ )
            {
                if ( ! aanPass[ nSlot ].empty() )
                {
                    std::vector<float> anPassF( aanPass[ nSlot ].begin(), aanPass[ nSlot ].end() );

                    if ( ! UploadVector( m_aoLensPass[ nSlot ], anPassF, strError ) )
                        return FALSE;
                    m_oLaunch.apLensPass[ nSlot ] = (const float *)m_aoLensPass[ nSlot ].pData;
                }
            }
            m_oLaunch.bLens = 1;
            m_oLaunch.pLens = (const RayShared::TLensRecord<float> *)m_oLens.pData;
            m_oLaunch.pLensSurfaces = (const RayShared::TLensSurface<float> *)m_oLensSurfaces.pData;
            m_oLaunch.pLensPupils = aoPupils.empty() ? NULL : (const RayShared::TLensPupil<float> *)m_oLensPupils.pData;
            m_bLens = FALSE;
        }
    }
    return TRUE;
}

    // The program for the scene, once its launch is filled in.
BOOL CCudaBackend::MakeProgram( std::string &strError )
{
    double dMaking = 0.0;
    BOOL   bMade;

    {
        STimer oTimer( dMaking );

        bMade = MakePipeline( strError );
    }
    if ( ! bMade )
    {
        DropPipeline();
        return FALSE;
    }
    if ( m_bTimes )
        fprintf( stderr, "GPU program made in %.1f s\n", dMaking );
    return TRUE;
}

BOOL CCudaBackend::Prepare( CScene &oScene, std::string &strError )
{
    if ( ! UploadScene( oScene, strError ) || ! MakeProgram( strError ) )
        return FALSE;
    m_oLaunch.pCounts = (unsigned long long *)m_oCounts.pData;
    m_bPrepared = TRUE;
    return TRUE;
}

BOOL CCudaBackend::WarmUp( CScene &oScene, std::string &strError )
{
    if ( ! UploadScene( oScene, strError ) )
        return FALSE;
        // The launch is filled in: the scene needn't hold the GPU's memory
        // while its program compiles.
    Forget();
    return MakeProgram( strError );
}

    // A real lens's camera rays for some pixels (x, y pairs), as the tile
    // tracer makes them (CRay::CreateRayAt through CCamera::PrimaryRay), on
    // the host: the lens is traced in double by the CPU's own code, so the
    // GPU's camera rays are the CPU's. Each pixel's rays nFirstRay on (the
    // adaptive sampler's round; 0 for the others), nRays of them. Eight
    // numbers a ray: origin, direction, weight, and a negative last for a ray
    // the lens blocks. Spread over the host's threads.
void CCudaBackend::LensRays( CScene &oScene, const std::vector<int> &anPixels, int nFirstRay, int nRays, std::vector<float> &anRays )
{
    size_t      nCount = anPixels.size() / 2;
    CCamera    &oCamera = oScene.GetCamera();
    FLT         nWidth = (FLT)m_oLaunch.nWidth;
    FLT         nHeight = (FLT)m_oLaunch.nHeight;
    uint64_t    nNoise = oScene.GetSettings().NoiseKey();
    unsigned    nThreads = std::thread::hardware_concurrency();

    anRays.assign( nCount * (size_t)nRays * (size_t)m_nChannels * 8, 0.0f );
    if ( nThreads < 1 )
        nThreads = 1;

    STimer                   oTimer( m_dLensSeconds );

    auto Work = [ & ]( size_t nFrom, size_t nTo )
    {
        std::vector<FLT> anImageX( (size_t)nRays );
        std::vector<FLT> anImageY( (size_t)nRays );

        RaySampling::ArmNoiseSeed( nNoise );
        for ( size_t nPixel = nFrom; nPixel < nTo; nPixel++ )
        {
            int         nX = anPixels[ nPixel * 2 ];
            int         nY = anPixels[ nPixel * 2 + 1 ];
            uint64_t    nPixelKey = RayShared::StratifiedPixelKey( m_oLaunch.nSeedKey, nX, nY );
            double      dShiftU = 0.0;
            double      dShiftV = 0.0;

            if ( m_oLaunch.bAdaptive )
                RayShared::AdaptiveShift( m_oLaunch.nSeedKey, nX, nY, dShiftU, dShiftV );
            for ( int nRay = 0; nRay < nRays; nRay++ )
            {
                double dU = 0.5;
                double dV = 0.5;

                if ( m_oLaunch.bAdaptive )
                    RayShared::AdaptivePoint( dShiftU, dShiftV, nFirstRay + nRay, dU, dV );
                else if ( m_oLaunch.nGrid > 0 )
                    RayShared::StratifiedPoint( nPixelKey, nRay, m_oLaunch.nGrid, dU, dV );
                else if ( m_oLaunch.nGrid < 0 && nRay < 4 )
                {
                    dU = (double)( nRay & 1 );
                    dV = (double)( nRay >> 1 );
                }
                anImageX[ (size_t)nRay ] = nX + (FLT)dU;
                anImageY[ (size_t)nRay ] = nY + (FLT)dV;
            }
                // The pixel's rays through the lens together, in SIMD lanes,
                // as the stratified sampler has them traced (the same rays).
            oCamera.PrepareLensRays( oScene, nRays, &anImageX[ 0 ], &anImageY[ 0 ] );
            for ( int nRay = 0; nRay < nRays; nRay++ )
            {
                FLT nImageX = anImageX[ (size_t)nRay ];
                FLT nImageY = anImageY[ (size_t)nRay ];

                    // Traced spectrally, the sample's four wavelengths, where
                    // its place among the pixel's samples puts them
                    // (CRay::WavelengthOffset; the sampler's index as the
                    // GPU has it).
                FLT nWhere = 0.0;

                if ( m_nChannels == RayShared::SPECTRUM_PARTS )
                {
                    FLT      nPixelX = (FLT)floor( (double)nImageX );
                    FLT      nPixelY = (FLT)floor( (double)nImageY );
                    uint64_t nKey = RaySampling::Seeded( RayShared::PixelKey( (int)nPixelX, (int)nPixelY ) );
                    int      nIndex = m_oLaunch.bAdaptive ? nFirstRay + nRay : nRay;
                    int      nSamples = m_oLaunch.bAdaptive ? m_oLaunch.nAdaptiveMaximum : ( m_oLaunch.nGrid > 0 ) ? m_oLaunch.nGrid * m_oLaunch.nGrid : 0;

                    if ( nSamples <= 0 || nIndex >= nSamples )
                        nIndex = nSamples = 0;
                    nWhere = RayShared::SampleStratum<FLT>( nKey, (uint64_t)RaySampling::PURPOSE_WAVELENGTH, (uint32_t)nIndex, (uint32_t)nSamples,
                                                            (double)( nImageX - nPixelX ), (double)( nImageY - nPixelY ), 1, true );
                }
                for ( int nChannel = 0; nChannel < m_nChannels; nChannel++ )
                {
                    CVector oOrigin;
                    CVector oDirection;
                    FLT     nWeight = 1.0;
                    int     nLensChannel = ( m_nChannels == 3 ) ? nChannel + 1 :
                                           ( m_nChannels == RayShared::SPECTRUM_PARTS ) ?
                                           CLens::WavelengthChannel( RaySpectrum::PartWavelength( nChannel, nWhere ) ) : 0;
                    BOOL    bMade = oCamera.PrimaryRay( ( ( nImageX * 2.0 ) / nWidth ) - 1.0, 1.0 - ( ( nImageY * 2.0 ) / nHeight ), nWidth / nHeight,
                                                        nImageX, nImageY, oOrigin, oDirection, nLensChannel, &nWeight );
                    float  *pnRay = &anRays[ ( ( nPixel * (size_t)nRays + (size_t)nRay ) * (size_t)m_nChannels + (size_t)nChannel ) * 8 ];

                    pnRay[ 0 ] = (float)oOrigin.GetX();
                    pnRay[ 1 ] = (float)oOrigin.GetY();
                    pnRay[ 2 ] = (float)oOrigin.GetZ();
                    pnRay[ 3 ] = (float)oDirection.GetX();
                    pnRay[ 4 ] = (float)oDirection.GetY();
                    pnRay[ 5 ] = (float)oDirection.GetZ();
                    pnRay[ 6 ] = (float)nWeight;
                    pnRay[ 7 ] = bMade ? 1.0f : -1.0f;
                }
            }
        }
        RaySampling::ArmNoiseSeed( 0 );
    };

    std::vector<std::thread> aoThreads;
    size_t                   nShare = ( nCount + nThreads - 1 ) / nThreads;

    for ( unsigned nThread = 0; nThread < nThreads; nThread++ )
    {
        size_t nFrom = nThread * nShare;
        size_t nTo = ( nFrom + nShare < nCount ) ? nFrom + nShare : nCount;

        if ( nFrom < nTo )
            aoThreads.emplace_back( Work, nFrom, nTo );
    }
    for ( size_t nThread = 0; nThread < aoThreads.size(); nThread++ )
        aoThreads[ nThread ].join();
}

    // Launches the program over nLaunch of the tile's pixels, a share at a
    // time, and waits for them.
BOOL CCudaBackend::Launch( long long nLaunch, std::string &strError )
{
    long long nCount = 0;

    for ( long long nFirst = 0; nFirst < nLaunch; nFirst += nCount )
    {
        std::chrono::steady_clock::time_point oStart = std::chrono::steady_clock::now();

        nCount = ( nLaunch - nFirst < m_nLaunchPixels ) ? nLaunch - nFirst : m_nLaunchPixels;

        m_oLaunch.nFirst = (int)nFirst;

        long long nThreads = nCount;

            // Where pixels are slow, fewer threads than pixels, each taking
            // the next pixel when its own is done (1.3.0): as many pixels as
            // a second takes, and no fewer than a launch had anyway.
        m_oLaunch.nPull = 0;
        if ( m_dPixelSeconds >= PULL_PIXEL_SECONDS && m_oLaunch.nRoundRays == 0 )
        {
            long long nSecond = (long long)( LAUNCH_SLOW / m_dPixelSeconds );

            if ( nCount < nSecond )
                nCount = ( nLaunch - nFirst < nSecond ) ? nLaunch - nFirst : nSecond;
            if ( nCount >= 2 * PULL_FEWEST )
            {
                nThreads = ( nCount / 2 < PULL_THREADS ) ? nCount / 2 : PULL_THREADS;
                m_oLaunch.nPull = (int)nCount;
                if ( m_oTaken.nBytes < (size_t)( nCount + 1 ) * sizeof( unsigned int ) && ! m_oTaken.Alloc( (size_t)( nCount + 1 ) * sizeof( unsigned int ), strError ) )
                    return FALSE;
                m_oLaunch.pNext = (unsigned int *)m_oTaken.pData;
                RAY_CUDA_TRY( cudaMemsetAsync( m_oLaunch.pNext, 0, (size_t)( nCount + 1 ) * sizeof( unsigned int ), m_pStream ), "cudaMemsetAsync" );
            }
        }
        RAY_CUDA_TRY( cudaMemcpyAsync( m_oParams.pData, &m_oLaunch, sizeof( m_oLaunch ), cudaMemcpyHostToDevice, m_pStream ), "cudaMemcpyAsync" );
        if ( m_bTimes )
            RAY_CUDA_TRY( cudaEventRecord( m_apTimes[ 0 ], m_pStream ), "cudaEventRecord" );
        RAY_OPTIX_TRY( optixLaunch( m_pPipeline, m_pStream, m_oParams.Pointer(), sizeof( m_oLaunch ), &m_oTable, (unsigned int)nThreads, 1, 1 ),
                       "optixLaunch" );
        if ( m_bTimes )
            RAY_CUDA_TRY( cudaEventRecord( m_apTimes[ 1 ], m_pStream ), "cudaEventRecord" );
        RAY_CUDA_TRY( cudaStreamSynchronize( m_pStream ), "a launch" );
        if ( m_bTimes )
        {
            float nMilliseconds = 0.0f;

            cudaEventElapsedTime( &nMilliseconds, m_apTimes[ 0 ], m_apTimes[ 1 ] );
            m_dLaunchSeconds += (double)nMilliseconds / 1000.0;
            m_nLaunches++;
        }

            // (A short last launch, or an adaptive round's few pixels, says
            // nothing of a full one.)
        double dSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - oStart ).count();

        if ( nCount >= PULL_FEWEST )
            m_dPixelSeconds = dSeconds / (double)nCount;
        if ( m_oLaunch.nPull > 0 )
            continue;
        if ( dSeconds > LAUNCH_SLOW && m_nLaunchPixels > LAUNCH_PIXELS )
            m_nLaunchPixels /= 2;
        else if ( dSeconds < LAUNCH_QUICK && nCount == m_nLaunchPixels && m_nLaunchPixels < LAUNCH_PIXELS_MOST )
            m_nLaunchPixels *= 2;
    }
    return TRUE;
}

    // The adaptive sampler through a lens, round by round: each round the
    // host traces the lens for the next rays of the pixels still settling,
    // and the GPU adds them to each pixel's sums (kept on the GPU), saying
    // which have enough. The first round is the sampler's least rays.
BOOL CCudaBackend::TraceAdaptiveRounds( CScene &oScene, const std::vector<int> &anTilePixels, long long nPixels, std::string &strError )
{
    const int        ROUND_RAYS = 8;
    std::vector<int> anActive( (size_t)nPixels );
    std::vector<int> anPixels( anTilePixels );
    std::vector<unsigned char> anSettled( (size_t)nPixels, 0 );
    std::vector<float> anLens;
    int              nFirstRay = 0;
    int              nRays = ( m_oLaunch.nAdaptiveMinimum > 0 ) ? m_oLaunch.nAdaptiveMinimum : 1;

    for ( long long nPixel = 0; nPixel < nPixels; nPixel++ )
        anActive[ (size_t)nPixel ] = (int)nPixel;
    if ( ! m_oAdaptiveStates.Alloc( (size_t)nPixels * sizeof( RayShared::SAdaptiveState ), strError ) ||
         ! m_oSettled.Alloc( (size_t)nPixels, strError ) )
        return FALSE;
    m_oLaunch.pAdaptiveStates = (RayShared::SAdaptiveState *)m_oAdaptiveStates.pData;
    m_oLaunch.pSettled = (unsigned char *)m_oSettled.pData;
    while ( ! anActive.empty() && nFirstRay < m_oLaunch.nAdaptiveMaximum )
    {
        if ( nFirstRay + nRays > m_oLaunch.nAdaptiveMaximum )
            nRays = m_oLaunch.nAdaptiveMaximum - nFirstRay;
        LensRays( oScene, anPixels, nFirstRay, nRays, anLens );
        if ( ! UploadVector( m_oPrimary, anLens, strError ) || ! UploadVector( m_oActive, anActive, strError ) )
            return FALSE;
        m_oLaunch.pPrimary = (const float *)m_oPrimary.pData;
        m_oLaunch.pActive = (const int *)m_oActive.pData;
        m_oLaunch.nActive = (int)anActive.size();
        m_oLaunch.nRoundFirst = nFirstRay;
        m_oLaunch.nRoundRays = nRays;
        if ( ! Launch( (long long)anActive.size(), strError ) )
            return FALSE;
        if ( cudaMemcpy( &anSettled[ 0 ], m_oSettled.pData, anSettled.size(), cudaMemcpyDeviceToHost ) != cudaSuccess )
            return FALSE;

            // The pixels still settling, for the next round.
        std::vector<int> anNext;
        std::vector<int> anNextPixels;

        for ( size_t nAt = 0; nAt < anActive.size(); nAt++ )
        {
            if ( ! anSettled[ (size_t)anActive[ nAt ] ] )
            {
                anNext.push_back( anActive[ nAt ] );
                anNextPixels.push_back( anPixels[ nAt * 2 ] );
                anNextPixels.push_back( anPixels[ nAt * 2 + 1 ] );
            }
        }
        anActive.swap( anNext );
        anPixels.swap( anNextPixels );
        nFirstRay += nRays;
        nRays = ( nFirstRay > ROUND_RAYS ) ? nFirstRay : ROUND_RAYS;     // doubling: few rounds, at most twice the rays a pixel takes
    }
    m_oLaunch.pActive = NULL;
    m_oLaunch.nActive = 0;
    m_oLaunch.nRoundRays = 0;
    m_oLaunch.nRoundFirst = 0;
    return TRUE;
}

long long CCudaBackend::TraceTile( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts )
{
    std::string         strError;
    long long           nPixels = oTile.Pixels();
    STimer              oTimer( m_dTileSeconds );
    std::vector<int>    anPixels;
    std::vector<float>  anOut( (size_t)nPixels * 3, 0.0f );
    std::vector<float>  anLens;
    unsigned long long  anCounts[ RayGpu::COUNT_KINDS ];
    long long           nLaunch = nPixels;      // pixels for the one launch
    BOOL                bPasses = oScene.GetSettings().GetPasses();
    std::vector<double> anPassSums;

    anColors.assign( (size_t)nPixels * 3, 0.0 );
    if ( pCounts )
        pCounts->Clear();
    if ( ! m_bPrepared )
        return -1;
    if ( nPixels <= 0 )
        return 0;
    m_nTiles++;

        // A sparse tile (a progressive pass) goes as a list of its pixels.
    if ( oTile.nStep != 1 || oTile.nSkip )
    {
        anPixels.reserve( (size_t)nPixels * 2 );
        oTile.ForEach( [ & ]( int nX, int nY ) { anPixels.push_back( nX ); anPixels.push_back( nY ); } );
        if ( ! UploadVector( m_oPixels, anPixels, strError ) )
            goto Failed;
    }
    if ( ! m_oColors.Alloc( (size_t)nPixels * 3 * sizeof( float ), strError ) )
        goto Failed;
    m_oLaunch.pPrimary = NULL;
    m_oLaunch.nRoundFirst = 0;
    m_oLaunch.nRoundRays = 0;
    m_oLaunch.pActive = NULL;
    m_oLaunch.nActive = 0;
    if ( cudaMemsetAsync( m_oCounts.pData, 0, sizeof( anCounts ), m_pStream ) != cudaSuccess )
        goto Failed;
    m_oLaunch.nLeft = oTile.nLeft;
    m_oLaunch.nTop = oTile.nTop;
    m_oLaunch.nTileWidth = oTile.nWidth;
    m_oLaunch.nTileHeight = oTile.nHeight;
    m_oLaunch.pPixels = anPixels.empty() ? NULL : (const int *)m_oPixels.pData;
    m_oLaunch.nPixels = (int)nPixels;
    m_oLaunch.pColors = (float *)m_oColors.pData;
    m_oLaunch.pPasses = NULL;
    if ( bPasses )
    {
            // The passes' sums, zeroed: rounds of the adaptive sampler add on.
        if ( ! m_oPasses.Alloc( (size_t)nPixels * 9 * sizeof( double ), strError ) ||
             cudaMemsetAsync( m_oPasses.pData, 0, (size_t)nPixels * 9 * sizeof( double ), m_pStream ) != cudaSuccess )
            goto Failed;
        m_oLaunch.pPasses = (double *)m_oPasses.pData;
    }
    if ( m_bLens && m_oLaunch.bAdaptive )
    {
            // The adaptive sampler through a lens goes in rounds, so the host
            // traces the lens only for the rays the pixels take.
        std::vector<int> anTilePixels;

        anTilePixels.reserve( (size_t)nPixels * 2 );
        oTile.ForEach( [ & ]( int nX, int nY ) { anTilePixels.push_back( nX ); anTilePixels.push_back( nY ); } );
        if ( ! TraceAdaptiveRounds( oScene, anTilePixels, nPixels, strError ) )
            goto Failed;
        nLaunch = 0;        // (launched, round by round)
    }
    else if ( m_bLens )
    {
        std::vector<int> anTilePixels;
        int              nRays = ( m_oLaunch.nGrid > 0 ) ? m_oLaunch.nGrid * m_oLaunch.nGrid : ( m_oLaunch.nGrid < 0 ) ? 5 : 1;

        anTilePixels.reserve( (size_t)nPixels * 2 );
        oTile.ForEach( [ & ]( int nX, int nY ) { anTilePixels.push_back( nX ); anTilePixels.push_back( nY ); } );
        LensRays( oScene, anTilePixels, 0, nRays, anLens );
        if ( ! UploadVector( m_oPrimary, anLens, strError ) )
            goto Failed;
        m_oLaunch.pPrimary = (const float *)m_oPrimary.pData;
    }
    if ( ! Launch( nLaunch, strError ) )
        goto Failed;
    if ( cudaMemcpy( &anOut[ 0 ], m_oColors.pData, anOut.size() * sizeof( float ), cudaMemcpyDeviceToHost ) != cudaSuccess ||
         cudaMemcpy( anCounts, m_oCounts.pData, sizeof( anCounts ), cudaMemcpyDeviceToHost ) != cudaSuccess )
        goto Failed;
    for ( size_t nAt = 0; nAt < anOut.size(); nAt++ )
        anColors[ nAt ] = (double)anOut[ nAt ];
    if ( bPasses )
    {
            // After the colors, each pixel's passes, as CTileTracer gives
            // them: albedo and normal averaged over all its samples, depth
            // over those that met a surface (NO_DEPTH if none did).
        anPassSums.resize( (size_t)nPixels * 9 );
        if ( cudaMemcpy( &anPassSums[ 0 ], m_oPasses.pData, anPassSums.size() * sizeof( double ), cudaMemcpyDeviceToHost ) != cudaSuccess )
            goto Failed;
        anColors.resize( (size_t)nPixels * ( 3 + RayPasses::VALUES ), 0.0 );
        for ( size_t nPixel = 0; nPixel < (size_t)nPixels; nPixel++ )
        {
            const double *pSums = &anPassSums[ nPixel * 9 ];
            double       *pOut = &anColors[ ( (size_t)nPixels * 3 ) + ( nPixel * RayPasses::VALUES ) ];

            for ( int nValue = 0; nValue < 6; nValue++ )
                pOut[ nValue ] = ( pSums[ 7 ] > 0.0 ) ? pSums[ nValue ] / pSums[ 7 ] : 0.0;
            pOut[ 6 ] = ( pSums[ 8 ] > 0.0 ) ? pSums[ 6 ] / pSums[ 8 ] : RayPasses::NO_DEPTH;
        }
    }
    if ( pCounts )
    {
        for ( int nKind = 0; nKind < RayGpu::COUNT_KINDS && nKind < CRayCounts::KINDS; nKind++ )
            pCounts->anCounts[ nKind ] = (uint64_t)anCounts[ nKind ];
    }
    if ( m_oLaunch.bAdaptive )
        return (long long)anCounts[ 0 ];        // the camera rays it took
    return ( m_oLaunch.nGrid > 0 ) ? nPixels * (long long)m_oLaunch.nGrid * (long long)m_oLaunch.nGrid : ( m_oLaunch.nGrid < 0 ) ? nPixels * 5 : nPixels;

Failed:
    fprintf( stderr, "The GPU failed a tile: %s (%s)\n", strError.empty() ? "a launch failed" : strError.c_str(),
             cudaGetErrorString( cudaGetLastError() ) );
    return -1;
}

namespace
{
    IRenderBackend *MakeCudaBackend( void )
    {
        return new CCudaBackend;
    }

    BOOL ProbeCudaDevice( std::string &strDevice )
    {
        if ( ! StartOptix( strDevice ) )
            return FALSE;

        cudaDeviceProp oProperties;
        size_t         nFree = 0;
        size_t         nTotal = 0;

        if ( cudaGetDeviceProperties( &oProperties, 0 ) != cudaSuccess )
        {
            strDevice = "couldn't read the GPU's properties";
            return FALSE;
        }
        cudaMemGetInfo( &nFree, &nTotal );

        char acName[ 300 ];

        snprintf( acName, sizeof( acName ), "%s, %.0f of %.0f MB free, OptiX %d.%d", oProperties.name, (double)nFree / 1048576.0,
                  (double)nTotal / 1048576.0, OPTIX_VERSION / 10000, ( OPTIX_VERSION / 100 ) % 100 );
        strDevice = acName;
        return TRUE;
    }

        // The OptiX AI denoiser (2026-alpha-0.38.5.2): its AOV model on the
        // image, with the albedo and world-space normals as guides, in one
        // context and stream kept for the process. A denoiser is made for
        // each image.
    BOOL OptixDenoise( std::vector<float> &anColor, const std::vector<float> &anAlbedo, const std::vector<float> &anNormal,
                       int nWidth, int nHeight, std::string &strError )
    {
        static std::mutex           s_oLock;
        static OptixDeviceContext   s_pContext = NULL;
        static cudaStream_t         s_pStream = NULL;
        std::lock_guard<std::mutex> oLock( s_oLock );

        if ( nWidth <= 0 || nHeight <= 0 )
            return TRUE;
        if ( ! StartOptix( strError ) )
            return FALSE;
        if ( s_pContext == NULL )
        {
            OptixDeviceContextOptions oOptions;

            memset( &oOptions, 0, sizeof( oOptions ) );
            RAY_CUDA_TRY( cudaFree( 0 ), "cudaFree" );
            RAY_CUDA_TRY( cudaStreamCreate( &s_pStream ), "cudaStreamCreate" );
            RAY_OPTIX_TRY( optixDeviceContextCreate( 0, &oOptions, &s_pContext ), "optixDeviceContextCreate" );
        }

        OptixDenoiserOptions oOptions;
        OptixDenoiser        pDenoiser = NULL;

        memset( &oOptions, 0, sizeof( oOptions ) );
        oOptions.guideAlbedo = 1;
        oOptions.guideNormal = 1;
        oOptions.denoiseAlpha = OPTIX_DENOISER_ALPHA_MODE_COPY;
        RAY_OPTIX_TRY( optixDenoiserCreate( s_pContext, OPTIX_DENOISER_MODEL_KIND_AOV, &oOptions, &pDenoiser ), "optixDenoiserCreate" );

        struct SDestroy
        {
            OptixDenoiser p;
            ~SDestroy( void ) { if ( p ) optixDenoiserDestroy( p ); }
        } oDestroy = { pDenoiser };

        OptixDenoiserSizes oSizes;
        size_t             nBytes = (size_t)nWidth * (size_t)nHeight * 3 * sizeof( float );
        SDeviceBuffer      oState, oScratch, oIn, oOut, oAlbedo, oNormal;

        memset( &oSizes, 0, sizeof( oSizes ) );
        RAY_OPTIX_TRY( optixDenoiserComputeMemoryResources( pDenoiser, (unsigned)nWidth, (unsigned)nHeight, &oSizes ),
                       "optixDenoiserComputeMemoryResources" );
        if ( ! oState.Alloc( oSizes.stateSizeInBytes, strError ) || ! oScratch.Alloc( oSizes.withoutOverlapScratchSizeInBytes, strError ) ||
             ! oIn.Upload( anColor.data(), nBytes, strError ) || ! oAlbedo.Upload( anAlbedo.data(), nBytes, strError ) ||
             ! oNormal.Upload( anNormal.data(), nBytes, strError ) || ! oOut.Alloc( nBytes, strError ) )
            return FALSE;
        RAY_OPTIX_TRY( optixDenoiserSetup( pDenoiser, (CUstream)s_pStream, (unsigned)nWidth, (unsigned)nHeight,
                                           (CUdeviceptr)oState.pData, oSizes.stateSizeInBytes,
                                           (CUdeviceptr)oScratch.pData, oSizes.withoutOverlapScratchSizeInBytes ),
                       "optixDenoiserSetup" );

        auto Image = [ & ]( const SDeviceBuffer &oBuffer )
        {
            OptixImage2D oImage;

            memset( &oImage, 0, sizeof( oImage ) );
            oImage.data = (CUdeviceptr)oBuffer.pData;
            oImage.width = (unsigned)nWidth;
            oImage.height = (unsigned)nHeight;
            oImage.rowStrideInBytes = (unsigned)( (size_t)nWidth * 3 * sizeof( float ) );
            oImage.pixelStrideInBytes = (unsigned)( 3 * sizeof( float ) );
            oImage.format = OPTIX_PIXEL_FORMAT_FLOAT3;
            return oImage;
        };

        OptixDenoiserParams     oParams;
        OptixDenoiserGuideLayer oGuide;
        OptixDenoiserLayer      oLayer;

        memset( &oParams, 0, sizeof( oParams ) );
        memset( &oGuide, 0, sizeof( oGuide ) );
        memset( &oLayer, 0, sizeof( oLayer ) );
        oGuide.albedo = Image( oAlbedo );
        oGuide.normal = Image( oNormal );
        oLayer.input = Image( oIn );
        oLayer.output = Image( oOut );
        oLayer.type = OPTIX_DENOISER_AOV_TYPE_BEAUTY;
        RAY_OPTIX_TRY( optixDenoiserInvoke( pDenoiser, (CUstream)s_pStream, &oParams, (CUdeviceptr)oState.pData, oSizes.stateSizeInBytes,
                                            &oGuide, &oLayer, 1, 0, 0, (CUdeviceptr)oScratch.pData,
                                            oSizes.withoutOverlapScratchSizeInBytes ),
                       "optixDenoiserInvoke" );
        RAY_CUDA_TRY( cudaStreamSynchronize( s_pStream ), "cudaStreamSynchronize" );
        RAY_CUDA_TRY( cudaMemcpy( anColor.data(), oOut.pData, nBytes, cudaMemcpyDeviceToHost ), "cudaMemcpy" );
        return TRUE;
    }

    struct SRegister
    {
        SRegister( void )
        {
            RayDevice::RegisterCuda( MakeCudaBackend, ProbeCudaDevice );
            CDenoise::RegisterOptix( OptixDenoise );
        }
    } s_oRegister;
}
