/*************************************************************************
*   PathTracer.cu                                                        *
*                                                                        *
*   Ray's path integrator on the GPU (2026-alpha-0.38.2): the OptiX      *
*   programs the CUDA backend (CudaBackend.cpp) launches over a tile.    *
*   It follows the CPU's CObjects::Shade, PathBounce and the materials   *
*   step for step, with the shared code (core/shared/) in float, and     *
*   draws the CPU's sample numbers (kept in double), so its images match *
*   the CPU's closely; they differ only by float rounding and by the     *
*   order sums are taken in.                                             *
*                                                                        *
*   The CPU's recursion (a mirror's or glass's ray, a path's next        *
*   bounce, each traced from inside the shading of the last) becomes a   *
*   stack of rays still to trace, each with the weight its color is      *
*   multiplied by on the way to the pixel: every step is linear in what  *
*   the next ray brings back, so the sum is the same.                    *
*                                                                        *
*   Compiled to PTX by nvcc and embedded in the program.                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include <optix.h>

#include "GpuTypes.h"
#include "RayShared.h"
#include "SharedSampling.h"
#include "SharedShapes.h"
#include "SharedMaterials.h"
#include "SharedLights.h"
#include "SharedRelief.h"
#include "SharedTextures.h"
#include "SharedEnvironment.h"
#include "SharedHaze.h"
#include "SharedLathe.h"
#include "SharedLocalShapes.h"
#include "SharedBump.h"
#include "SharedLayers.h"
#include "SharedAdaptive.h"
#include "SharedSpectrum.h"
#include "SharedHair.h"

using namespace RayShared;
using namespace RayGpu;

extern "C"
{
    __constant__ GLaunch params;
}

namespace
{
    typedef TVec3<float>    V3;
    typedef TColor<float>   C3;

        // The snapshot's kinds (SceneSnapshot.h).
    enum { SHAPE_SPHERE = 0, SHAPE_PLANE = 1, SHAPE_BOX = 2, SHAPE_MESH = 3, SHAPE_CONE = 4, SHAPE_LOCAL = 5, SHAPE_CSG = 6 };

        // Not a shape: a light's filter read at a point of its slide, its
        // surface coordinates in anCenter (2026-alpha-0.38.4.21).
    enum { SHAPE_LIGHT_FILTER = 1000 };
        // A csg's surface seen from its other side: the hit's triangle
        // (no csg part is a mesh).
    enum { CSG_FLIPPED = -2 };
    enum { MATERIAL_DIFFUSE = 0, MATERIAL_REFLECTIVE = 1, MATERIAL_TRANSPARENT = 2, MATERIAL_GLOW = 3, MATERIAL_AMBIENT = 4,
           MATERIAL_SPECULAR = 5, MATERIAL_METAL = 6, MATERIAL_PBR = 7, MATERIAL_LAYERED = 8, MATERIAL_REGOLITH = 9,
           MATERIAL_PRINTED = 10, MATERIAL_SUBSURFACE = 11, MATERIAL_HAIR = 12 };
        // A hair material's numbers (SceneSnapshot.h).
    enum { SCALAR_HAIR_MELANIN = 0, SCALAR_HAIR_PHEOMELANIN = 1, SCALAR_HAIR_ROUGHNESS = 2, SCALAR_HAIR_AROUND = 3 };
    enum { HAIR_MODEL = 0, HAIR_COLORED = 1, HAIR_TILT = 2, HAIR_INDEX = 3, HAIR_SHININESS = 4 };
    enum { LIGHT_POINT = 0, LIGHT_SPHERE = 1, LIGHT_RECTANGLE = 2, LIGHT_SUN = 3, LIGHT_SPOT = 4 };
    enum { TEXTURE_NOISE = 0, TEXTURE_MARBLE = 1, TEXTURE_WOOD = 2, TEXTURE_CELLS = 3, TEXTURE_CHECKER = 4, TEXTURE_IMAGE = 5, TEXTURE_FACE_COLORS = 6, TEXTURE_COMBINE = 7,
           TEXTURE_CAUSTICS = 8, TEXTURE_CAVITY = 9, TEXTURE_LAYERS = 10, TEXTURE_BRICKS = 11, TEXTURE_STRATA = 12,
           TEXTURE_BARK = 13 };

        // Whether a kind is the one asked about, false at once for one the
        // scene has none of: with the masks bound as constants
        // (CCudaBackend::BoundValues) the code for the kinds a scene
        // doesn't use is compiled away.
    __device__ __forceinline__ bool IsShape( int nKind, int nAsked ) { return ( params.nShapeKinds & ( 1 << nAsked ) ) && nKind == nAsked; }
    __device__ __forceinline__ bool IsLocal( int nKind, int nAsked ) { return ( params.nLocalKinds & ( 1 << nAsked ) ) && nKind == nAsked; }
    __device__ __forceinline__ bool IsMaterial( int nKind, int nAsked ) { return ( params.nMaterialKinds & ( 1 << nAsked ) ) && nKind == nAsked; }
    __device__ __forceinline__ bool IsLight( int nKind, int nAsked ) { return ( params.nLightKinds & ( 1 << nAsked ) ) && nKind == nAsked; }
    __device__ __forceinline__ bool IsTexture( int nKind, int nAsked ) { return ( params.nTextureKinds & ( 1 << nAsked ) ) && nKind == nAsked; }

        // The shared code's local shapes, each kind's own part of it.
    __device__ __forceinline__ bool LocalHitOf( int nKind, const float *anShape, const float o[ 3 ], const float d[ 3 ], float nLow, float nHigh, float &nT )
    {
        if ( IsLocal( nKind, LOCAL_FRACTAL ) )
            return LocalHit<float>( LOCAL_FRACTAL, anShape, o, d, nLow, nHigh, nT );
        if ( IsLocal( nKind, LOCAL_TORUS ) )
            return LocalHit<float>( LOCAL_TORUS, anShape, o, d, nLow, nHigh, nT );
        if ( IsLocal( nKind, LOCAL_SUPERQUADRIC ) )
            return LocalHit<float>( LOCAL_SUPERQUADRIC, anShape, o, d, nLow, nHigh, nT );
        if ( IsLocal( nKind, LOCAL_ROUNDED_BOX ) )
            return LocalHit<float>( LOCAL_ROUNDED_BOX, anShape, o, d, nLow, nHigh, nT );
        if ( IsLocal( nKind, LOCAL_DISC ) )
            return LocalHit<float>( LOCAL_DISC, anShape, o, d, nLow, nHigh, nT );
        if ( IsLocal( nKind, LOCAL_PARABOLOID ) )
            return LocalHit<float>( LOCAL_PARABOLOID, anShape, o, d, nLow, nHigh, nT );
        if ( IsLocal( nKind, LOCAL_HYPERBOLOID ) )
            return LocalHit<float>( LOCAL_HYPERBOLOID, anShape, o, d, nLow, nHigh, nT );
        return false;
    }
    __device__ __forceinline__ void LocalNormalOf( int nKind, const float *anShape, const float anPoint[ 3 ], float anNormal[ 3 ] )
    {
        if ( IsLocal( nKind, LOCAL_FRACTAL ) )
            LocalNormal<float>( LOCAL_FRACTAL, anShape, anPoint, anNormal );
        else if ( IsLocal( nKind, LOCAL_TORUS ) )
            LocalNormal<float>( LOCAL_TORUS, anShape, anPoint, anNormal );
        else if ( IsLocal( nKind, LOCAL_SUPERQUADRIC ) )
            LocalNormal<float>( LOCAL_SUPERQUADRIC, anShape, anPoint, anNormal );
        else if ( IsLocal( nKind, LOCAL_ROUNDED_BOX ) )
            LocalNormal<float>( LOCAL_ROUNDED_BOX, anShape, anPoint, anNormal );
        else if ( IsLocal( nKind, LOCAL_DISC ) )
            LocalNormal<float>( LOCAL_DISC, anShape, anPoint, anNormal );
        else if ( IsLocal( nKind, LOCAL_PARABOLOID ) )
            LocalNormal<float>( LOCAL_PARABOLOID, anShape, anPoint, anNormal );
        else if ( IsLocal( nKind, LOCAL_HYPERBOLOID ) )
            LocalNormal<float>( LOCAL_HYPERBOLOID, anShape, anPoint, anNormal );
    }
    __device__ __forceinline__ void LocalCoordsOf( int nKind, const float *anShape, const float anPoint[ 3 ], float &nU, float &nV )
    {
        if ( IsLocal( nKind, LOCAL_FRACTAL ) )
            LocalCoords<float>( LOCAL_FRACTAL, anShape, anPoint, nU, nV );
        else if ( IsLocal( nKind, LOCAL_TORUS ) )
            LocalCoords<float>( LOCAL_TORUS, anShape, anPoint, nU, nV );
        else if ( IsLocal( nKind, LOCAL_SUPERQUADRIC ) )
            LocalCoords<float>( LOCAL_SUPERQUADRIC, anShape, anPoint, nU, nV );
        else if ( IsLocal( nKind, LOCAL_ROUNDED_BOX ) )
            LocalCoords<float>( LOCAL_ROUNDED_BOX, anShape, anPoint, nU, nV );
        else if ( IsLocal( nKind, LOCAL_DISC ) )
            LocalCoords<float>( LOCAL_DISC, anShape, anPoint, nU, nV );
        else if ( IsLocal( nKind, LOCAL_PARABOLOID ) )
            LocalCoords<float>( LOCAL_PARABOLOID, anShape, anPoint, nU, nV );
        else if ( IsLocal( nKind, LOCAL_HYPERBOLOID ) )
            LocalCoords<float>( LOCAL_HYPERBOLOID, anShape, anPoint, nU, nV );
    }
        // A sun is this far off (RAY_FAR_AWAY).
    constexpr float SUN_DISTANCE = 1.0e6f;
        // CRayCounts::EKind.
    enum { KIND_CAMERA = 0, KIND_SHADOW_POINT = 1, KIND_SHADOW_SPOT = 2, KIND_SHADOW_AREA = 3, KIND_SHADOW_SUN = 4, KIND_SHADOW_SKY = 5, KIND_SHADOW_GLOW = 6, KIND_SHADOW_HAZE = 7, KIND_INDIRECT = 8,
           KIND_REFLECTION = 9, KIND_REFRACTION = 10, KIND_SUBSURFACE = 11,
               // A subsurface probe's point, to be lit as white matte: not
               // counted (its rays were), and traced only against its shape
               // (nInsideShape) (2026-alpha-0.38.4.24).
           KIND_PROBE = 100,
               // Gathered bounce light's place: a point gathering, which
               // makes its rays one at a time (GatherNext); not traced
               // (2026-alpha-0.39.2).
           KIND_GATHER = 101 };
        // RaySampling::EPurpose.
    const uint64_t PURPOSE_REFLECT = 0x5245464CULL;
    const uint64_t PURPOSE_REFRACT = 0x52465241ULL;
    const uint64_t PURPOSE_COAT = 0x434F4154ULL;
    const uint64_t PURPOSE_LIGHT = 0x4C494748ULL;
    const uint64_t PURPOSE_ENVIRONMENT = 0x454E5649ULL;
    const uint64_t PURPOSE_GLOW = 0x474C4F57ULL;
    const uint64_t PURPOSE_PATH = 0x50415448ULL;
    const uint64_t PURPOSE_INDIRECT = 0x494E4449ULL;
    const uint64_t PURPOSE_SUBSURFACE = 0x53554253ULL;
    const uint64_t PURPOSE_ROULETTE = 0x524F554CULL;
    const uint64_t PURPOSE_HAZE = 0x48415A45ULL;
    const uint64_t PURPOSE_VOLUME = 0x564F4C55ULL;
    const uint64_t PURPOSE_PICK = 0x5049434BULL;
    const uint64_t PURPOSE_SHUTTER = 0x53485554ULL;
    const uint64_t PURPOSE_WAVELENGTH = 0x57415645ULL;
    const uint64_t PURPOSE_HAIR = 0x48414952ULL;       // plus 0 to 3 (CHairMaterial)
        // CTransparentMaterial's step past the surface.
    constexpr float TRANSMIT_STEP = 0.01f;
        // How far a path leaving a closed object starts off it, in its
        // coordinates' size: the CPU's 1e-7 is below float's resolution.
    constexpr float NUDGE = 2e-5f;
    constexpr float FAR_LIMIT = 1e30f;
        // A ray from this many times the curves' reach off is far (Trace).
    constexpr float FAR_FROM_CURVES = 32.0f;
        // Rays waiting to be traced, at most.
    const int STACK_NEAR = 8;                   // on its thread's own stack, the rest in a shared block (SStack)

    __device__ __forceinline__ V3 Load3( const float *pn ) { return Vec3<float>( pn[ 0 ], pn[ 1 ], pn[ 2 ] ); }
        // A corner of a mesh's face: a point its faces share.
    __device__ __forceinline__ V3 PointAt( int nPoint ) { return Load3( params.pPoints + (size_t)nPoint * 3 ); }
    __device__ __forceinline__ void Store3( float *pn, const V3 &oFrom ) { pn[ 0 ] = oFrom.x; pn[ 1 ] = oFrom.y; pn[ 2 ] = oFrom.z; }
    __device__ __forceinline__ C3 LoadC( const float *pn ) { return Color<float>( pn[ 0 ], pn[ 1 ], pn[ 2 ] ); }
    __device__ __forceinline__ float3 F3( const V3 &o ) { return make_float3( o.x, o.y, o.z ); }

        // What a ray met.
    struct SHit
    {
        float   nT;
        int     nShape;             // -1: nothing
        int     nTriangle;          // a mesh's triangle (global), else -1
        int     nDenyShape;         // left out: this shape (or only its triangle nDenyTriangle, if a mesh's)
        int     nDenyTriangle;
        int     bAny;               // a shadow ray: any hit will do
        double  dTime;              // its time in the shutter (motion blur)
        int     nOnlyShape;         // only this shape (a subsurface probe's), or -1: any
        int     nPatch;             // a patch surface's patch where it met it, or -1
        float   nU;                 // and where on the patch
        float   nV;
    };

        // Whether a shape is there at a ray's time in the shutter: a moving
        // object's copy only in its own step (CMoving::Now).
    __device__ __forceinline__ bool ThereAt( const GShape &oShape, double dTime )
    {
        if ( oShape.nMotionSteps <= 1 )
            return true;

        int nStep = (int)floor( dTime * (double)oShape.nMotionSteps );

        nStep = ( nStep < 0 ) ? 0 : ( nStep >= oShape.nMotionSteps ) ? oShape.nMotionSteps - 1 : nStep;
        return nStep == oShape.nMotionStep;
    }

    __device__ __forceinline__ SHit *HitOf( void )
    {
        unsigned int        nLow = optixGetPayload_0();
        unsigned int        nHigh = optixGetPayload_1();

        return reinterpret_cast<SHit *>( ( (unsigned long long)nHigh << 32 ) | nLow );
    }

        // Traces one ray: the nearest hit (or any, for a shadow ray) closer
        // than nLimit, leaving out the denied shape or triangle. OptiX widens
        // its boxes by what a float loses that far from the ray's start, so a
        // ray from far off (a floor's horizon) would test every hair of a fur
        // (2.3.1); it looks for them from close by, after everything else.
    __device__ void Trace( const V3 &oOrigin, const V3 &oDirection, float nLimit, int nDenyShape, int nDenyTriangle, bool bAny, double dTime,
                           SHit &oHit, int nOnlyShape = -1 )
    {
        unsigned long long nPointer = reinterpret_cast<unsigned long long>( &oHit );
        unsigned int       nLow = (unsigned int)nPointer;
        unsigned int       nHigh = (unsigned int)( nPointer >> 32 );

        oHit.nT = nLimit;
        oHit.nShape = -1;
        oHit.nTriangle = -1;
        oHit.nDenyShape = nDenyShape;
        oHit.nDenyTriangle = nDenyTriangle;
        oHit.bAny = bAny ? 1 : 0;
        oHit.dTime = dTime;
        oHit.nOnlyShape = nOnlyShape;
        oHit.nPatch = -1;

        V3    oStart = oOrigin;
        V3    oToCurves = Sub( params.oCurveCenter, oOrigin );
        float nAway = Dot( oToCurves, oToCurves );
        float nReach = params.nCurveReach;
        bool  bFar = nReach > 0.0f && nAway > ( FAR_FROM_CURVES * FAR_FROM_CURVES ) * nReach * nReach;
        float nMoved = 0.0f;
        int   nMask = bFar ? RayGpu::MASK_SOLID : 255;

        for ( ;; )
        {
            optixTrace( (OptixTraversableHandle)params.nTraversable, F3( oStart ), F3( oDirection ), 0.0f, nLimit, 0.0f, OptixVisibilityMask( nMask ),
                        bAny ? OPTIX_RAY_FLAG_TERMINATE_ON_FIRST_HIT : OPTIX_RAY_FLAG_NONE, 0, 1, 0, nLow, nHigh );
            if ( ! bFar || nMask == RayGpu::MASK_CURVES || ( bAny && oHit.nShape >= 0 ) )
                break;

                // Does it come near the curves (the ball about them) at all?
            float nSquare = Dot( oDirection, oDirection );
            float nNearest = Dot( oToCurves, oDirection ) / nSquare;
            V3    oPast = Sub( oToCurves, Scale( oDirection, nNearest ) );
            float nWide = nReach + ( 4.0e-6f * sqrtf( nAway ) );

            nMoved = nNearest - ( ( 2.0f * nWide ) / sqrtf( nSquare ) );
            nLimit = oHit.nT;
            if ( nNearest <= 0.0f || nMoved >= nLimit || Dot( oPast, oPast ) > nWide * nWide )
                break;
            oStart = Add( oOrigin, Scale( oDirection, nMoved ) );
            nMask = RayGpu::MASK_CURVES;
            oHit.nT = -1.0f;
            nLimit -= nMoved;
        }
        if ( nMask == RayGpu::MASK_CURVES )
            oHit.nT = ( ( oHit.nT < 0.0f ) ? nLimit : oHit.nT ) + nMoved;
    }

    __device__ __forceinline__ void Count( unsigned long long *pnCounts, int nKind ) { pnCounts[ nKind ]++; }

        // A ray still to trace (CScene::TraceRay's arguments and the CRay's
        // state), with the weight its color takes to the pixel.
    struct SPending
    {
            // Widest fields first and the small ones packed at the end (1.1.14):
            // each ray is copied onto its thread's stack and off again.
        V3              oOrigin;
        V3              oDirection;
        C3              oWeight;
        float           nInfluence;
        SSampleState    oSample;
        double          dTime;              // its camera sample's time in the shutter (motion blur)
        int             nDenyShape;
        int             nDenyTriangle;
        int             nInsideShape;       // the shape (and triangle) it is inside, or -1
        int             nInsideTriangle;
        float           nConeWidth;         // texture filtering: its footprint's width at its origin
        float           nConeSpread;        // and its growth with distance (CRay's)
        int             nSampleIndex;       // which of its pixel's samples it came from (CRay::SetSampleIndex)
        int             nSampleCount;       // of these (0: none)
            // Gathered bounce light (Ray's own integrator, 2026-alpha-0.39.2):
            // a ray gathering it (bGather, CRay::IsGather), the object it must
            // meet first (-1: any), and how far it reaches (0: as far as it
            // goes); and a point gathering (KIND_GATHER): the target
            // (nGatherTarget) and ray to make next.
        int             nAimAt = -1;
        float           nReach = 0.0f;
            // In the gathering's place, which a hair's ray never needs (1.8):
            // a ray a hair scattered (KIND_INDIRECT, not bGather) whose
            // light a ray aimed at the sky's picture looked for too carries
            // the chance the hair had of sending it this way (0: no such
            // ray), for its share if it gets out to the sky.
        union
        {
            int         nGatherStep = 0;
            float       nHairChance;
        };
            // The wavelengths it carries (CLens::EChannel: all, a color, or
            // one, which takes more than 16 bits: CHANNEL_SPECTRAL and up).
        int             nChannel;
        short           nDepth;             // before TraceRay counts it
        short           nBounce;            // matte surfaces left so far
        signed char     nKind;              // what it counts as
        signed char     bPathDiffuse;       // left a matte surface (the path integrator)
        signed char     bGather = 0;
        signed char     nGatherTarget = 0;
    };

        // The rays a pixel has still to trace. The first few are the thread's
        // own; the rest, which few pixels ever need, go to a block of the
        // launch's shared ones (GpuTypes.h), taken at the first (1.1.14): a
        // smaller stack of its own makes every thread faster.
    struct SStack
    {
        SPending        aoNear[ STACK_NEAR ];
        int             nBlock = -1;        // the shared block it has taken
    };

        // Room for the ray at nAt, taking a block if it needs its first. There
        // is a block for every thread the GPU can run at once, so one is always
        // free or about to be.
    __device__ __noinline__ SPending *StackFar( int &nBlock, int nAt )
    {
        static_assert( sizeof( SPending ) == RayGpu::STACK_RAY_BYTES, "SPending and STACK_RAY_BYTES differ" );
        if ( nBlock < 0 )
        {
            unsigned int nTry = ( optixGetLaunchIndex().x * 2654435761u ) % (unsigned int)params.nStackBlocks;

            while ( atomicExch( &params.pStackTaken[ nTry ], 1u ) != 0u )
                nTry = ( nTry + 1 ) % (unsigned int)params.nStackBlocks;
            nBlock = (int)nTry;
        }
        return (SPending *)params.pStackBlocks + ( (size_t)nBlock * RayGpu::STACK_FAR ) + ( nAt - STACK_NEAR );
    }

    __device__ __forceinline__ SPending &StackAt( SStack &oStack, int nAt )
    {
        return ( nAt < STACK_NEAR ) ? oStack.aoNear[ nAt ] : *StackFar( oStack.nBlock, nAt );
    }

        // Where in each part of the range a split's wavelengths fall, for a
        // ray's sample (CRay::WavelengthOffset).
    __device__ __forceinline__ double WavelengthOffset( const SPending &oRay )
    {
        return SampleStratum<double>( oRay.oSample.nKey, PURPOSE_WAVELENGTH, (uint32_t)oRay.nSampleIndex, (uint32_t)oRay.nSampleCount,
                                      oRay.oSample.nU, oRay.oSample.nV, 1, true );
    }

        // How a part of a spectral split looks (RaySpectrum::PartWeights):
        // its wavelength's channel, and its weights.
    __device__ __forceinline__ int SpectralPart( int nPart, double nWhere, C3 &oWeights )
    {
        double dNanometers = SpectrumPartWavelength<double>( nPart, nWhere );
        double adRGB[ 3 ];

        SpectrumLinearRGB( dNanometers, adRGB );
        oWeights = Color<float>( (float)( adRGB[ 0 ] / (double)params.anSpectrumAverage[ 0 ] ),
                                 (float)( adRGB[ 1 ] / (double)params.anSpectrumAverage[ 1 ] ),
                                 (float)( adRGB[ 2 ] / (double)params.anSpectrumAverage[ 2 ] ) );
        return WavelengthChannel<double>( dNanometers );
    }

        // The materials (and bump) a shape's face wears: a part's, or the
        // shape's own (CMesh::FaceMaterials).
    __device__ GMaterialSet SetOf( const GShape &oShape, int nTriangle )
    {
        if ( oShape.nTriangleSets >= 0 && nTriangle >= 0 )
        {
            int nSet = params.pTriangleSets[ oShape.nTriangleSets + ( nTriangle - oShape.nFirstTriangle ) ];

            if ( nSet >= 0 )
                return params.pMaterialSets[ nSet ];
        }

        GMaterialSet oSet;

        oSet.nFirst = oShape.nFirstMaterial;
        oSet.nCount = oShape.nMaterials;
        oSet.nBump = oShape.nBump;
        return oSet;
    }

        // A shape's normal at a point on it (each shape's Shade), and for a
        // mesh the side seen.
    __device__ V3 ShapeNormal( const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oDirection, int nPatch = -1, float nPatchU = 0.0f,
                               float nPatchV = 0.0f );

        // A lathe (SharedLathe.h), its profile's pieces solved in double.
    __device__ __forceinline__ SLathe LatheView( const GShape &oShape )
    {
        return LatheOf( params.pLathes[ (int)oShape.anLocal[ 0 ] ], params.pLathePieces, params.pLatheRegion );
    }

        // A blob (SharedFields.h): its events sorted by insertion, and each
        // stretch's polynomial's roots found in float and polished by
        // Newton's steps in double, as a lathe's are.
    struct SBlobGpu
    {
        __device__ void Sort( SBlobEvent *pEvents, int nEvents ) const
        {
            for ( int i = 1; i < nEvents; i++ )
            {
                SBlobEvent oEvent = pEvents[ i ];
                int        j = i - 1;

                while ( j >= 0 && BlobEarlier( oEvent, pEvents[ j ] ) )
                {
                    pEvents[ j + 1 ] = pEvents[ j ];
                    j--;
                }
                pEvents[ j + 1 ] = oEvent;
            }
        }

        __device__ int Roots( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots ) const
        {
            float anC[ 7 ], anFound[ 7 ];
            int   nFound;

            for ( int i = 0; i <= nDegree; i++ )
                anC[ i ] = (float)anCoeffs[ i ];
            nFound = TLatheRoots<float, 6>::Find( anC, nDegree, (float)nLow, (float)nHigh, anFound, 1e-6f * (float)( nHigh - nLow ) );
            for ( int i = 0; i < nFound; i++ )
            {
                double s = anFound[ i ];

                for ( int nStep = 0; nStep < 4; nStep++ )
                {
                    double f = PolynomialAt( anCoeffs, nDegree, s ), d = 0.0;

                    for ( int k = nDegree; k >= 1; k-- )
                        d = ( d * s ) + ( k * anCoeffs[ k ] );
                    if ( d == 0.0 )
                        break;
                    s -= f / d;
                }
                anRoots[ i ] = s;
            }
            return nFound;
        }
    };

    __device__ __forceinline__ SBlob BlobView( const GShape &oShape, double &nScale )
    {
        const SBlobRecord &oRecord = params.pBlobs[ (int)oShape.anLocal[ 0 ] ];

        nScale = oRecord.nScale;
        return BlobOf( oRecord, params.pBlobBalls );
    }

    __device__ __forceinline__ TImplicit<float> ImplicitView( const GShape &oShape, float &nScale )
    {
        const SImplicitRecord &oRecord = params.pImplicits[ (int)oShape.anLocal[ 0 ] ];

        nScale = (float)oRecord.nScale;
        return ImplicitOf<float>( oRecord, params.pImplicitOps );
    }

    __device__ __forceinline__ SBezierFast BezierView( const GShape &oShape )
    {
        return BezierFastOf( params.pBeziers[ (int)oShape.anLocal[ 0 ] ], params.pBezierPatches, params.pBezierPoints, params.pBezierPointsF,
                             params.pBezierPieces, params.pBezierNodes, params.pBezierOrder );
    }

        // A curves shape's record; one of its pieces' sixteen numbers, kept
        // so or (2.3.1) worked out from its hair's points; and its place in
        // its strand, and how many pieces that has.
    __device__ __forceinline__ const SCurveRecord &CurveOf( const GShape &oShape ) { return params.pCurves[ (int)oShape.anLocal[ 0 ] ]; }

    __device__ __forceinline__ void CurvePiece( const SCurveRecord &oCurve, int nSegment, float anPiece[ 16 ] )
    {
        int nIn = nSegment - oCurve.nFirstSegment;

        if ( oCurve.nPoints )
        {
            int nPieces = oCurve.nPoints - 1;

            CurveGrownPiece<float>( params.pCurveHairs + ( ( oCurve.nFirst + ( (size_t)( nIn / nPieces ) * (size_t)oCurve.nPoints ) ) * 3 ), oCurve.nPoints,
                                    nIn % nPieces, (float)oCurve.nRootRadius, (float)oCurve.nTipRadius, anPiece );
            return;
        }

        const float *pnFrom = params.pCurvePoints + ( ( (size_t)oCurve.nFirst + (size_t)nIn ) * 16 );

        for ( int n = 0; n < 16; n++ )
            anPiece[ n ] = pnFrom[ n ];
    }

    __device__ __forceinline__ int CurveInStrand( const SCurveRecord &oCurve, int nSegment, int &nOfStrand )
    {
        int nIn = nSegment - oCurve.nFirstSegment;

        if ( oCurve.nPoints )
        {
            nOfStrand = oCurve.nPoints - 1;
            return nIn % nOfStrand;
        }

        const int *pnStrand = params.pCurveStrand + ( ( (size_t)oCurve.nFirst + (size_t)nIn ) * 2 );

        nOfStrand = pnStrand[ 1 ];
        return pnStrand[ 0 ];
    }

    __device__ V3 NormalAt( const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oDirection, int nPatch = -1, float nPatchU = 0.0f,
                            float nPatchV = 0.0f )
    {
            // A csg's part, where it is subtracted (or its own part is
            // turned): inside out (CCsg::SurfaceNormal).
        if ( nTriangle == CSG_FLIPPED )
            return Scale( ShapeNormal( oShape, -1, oPoint, oDirection ), -1.0f );
        return ShapeNormal( oShape, nTriangle, oPoint, oDirection, nPatch, nPatchU, nPatchV );
    }

    __device__ V3 ShapeNormal( const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oDirection, int nPatch, float nPatchU, float nPatchV )
    {
        if ( IsShape( oShape.nKind, SHAPE_SPHERE ) )
            return Normalized( Sub( oPoint, Load3( oShape.anCenter ) ) );
        if ( IsShape( oShape.nKind, SHAPE_PLANE ) )
            return Load3( oShape.anNormal );
        if ( IsShape( oShape.nKind, SHAPE_BOX ) )
        {
            V3 aoAxes[ 3 ] = { Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ), Load3( oShape.anAxes + 6 ) };

            return BoxNormal<float>( oPoint, Load3( oShape.anCenter ), aoAxes, oShape.anHalf );
        }
        if ( IsShape( oShape.nKind, SHAPE_LOCAL ) )
        {
                // In its frame, turned back (CLocalShape::NormalAt); an open
                // shape shows the side the ray sees (CLocalShape::Shade).
            float anAt[ 3 ];
            float anNormal[ 3 ];

            ToLocal<float>( oPoint, Load3( oShape.anCenter ), oShape.anAxes, anAt );
            if ( IsLocal( oShape.nLocalKind, LOCAL_BEZIER ) )
            {
                    // Where the point is on the surface: met again by a short
                    // ray through it (the CPU keeps what its ray found; here
                    // only the point is kept), else CBezier::Locate's search.
                    // Then the patch's normal there, in double.
                SBezierFast oBezier = BezierView( oShape );
                double                     anPoint[ 3 ] = { anAt[ 0 ], anAt[ 1 ], anAt[ 2 ] };
                double                     anWay[ 3 ] = { 0.0, 1.0, 0.0 };
                double                     u = nPatchU, v = nPatchV;

                float  anWayIn[ 3 ];
                double anBack[ 3 ], anGo[ 3 ], nAt;
                double nNear = 1e-4 * oBezier.nSize;
                bool   bFound;

                DirectionToLocal<float>( oDirection, oShape.anAxes, anWayIn );

                double nWay = sqrt( ( (double)anWayIn[ 0 ] * anWayIn[ 0 ] ) + ( (double)anWayIn[ 1 ] * anWayIn[ 1 ] ) + ( (double)anWayIn[ 2 ] * anWayIn[ 2 ] ) );

                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                {
                    anGo[ nAxis ] = anWayIn[ nAxis ] / nWay;
                    anBack[ nAxis ] = anPoint[ nAxis ] - ( nNear * anGo[ nAxis ] );
                }
                    // The patch and place the hit found, when it kept them
                    // (2026-alpha-0.38.4.25).
                bFound = ( nPatch >= 0 ) || ( ( nWay > 0.0 ) && BezierHitFast( oBezier, anBack, anGo, 0.0, 2.0 * nNear, nAt, nPatch, u, v ) );
                if ( ! bFound )
                    bFound = BezierLocateFast( oBezier, anPoint, nPatch, u, v );
                if ( bFound )
                    BezierNormal( oBezier.pPatches[ nPatch ].nDegreeU, oBezier.pPatches[ nPatch ].nDegreeV,
                                  oBezier.pPoints + ( (size_t)oBezier.pPatches[ nPatch ].nFirstPoint * 4 ), u, v, anWay );
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    anNormal[ nAxis ] = (float)anWay[ nAxis ];
            }
            else if ( IsLocal( oShape.nLocalKind, LOCAL_CURVES ) )
            {
                    // The piece the ray met and where along it, kept on the
                    // copy of the shape it is shaded with (CCurves::
                    // LocalNormal's record on its ray); without them, facing
                    // the ray.
                float anToward[ 3 ];
                float anTangent[ 3 ];

                DirectionToLocal<float>( oDirection, oShape.anAxes, anToward );
                if ( oShape.nCurveSegment >= 0 )
                {
                    float anPiece[ 16 ];

                    CurvePiece( CurveOf( oShape ), oShape.nCurveSegment, anPiece );
                    CurveFrame<float>( anPiece, oShape.nCurveAt, anAt, anToward, false, anTangent, anNormal );
                }
                else
                {
                    float nLength = sqrtf( ( anToward[ 0 ] * anToward[ 0 ] ) + ( anToward[ 1 ] * anToward[ 1 ] ) + ( anToward[ 2 ] * anToward[ 2 ] ) );

                    for ( int nAxis = 0; nAxis < 3; nAxis++ )
                        anNormal[ nAxis ] = ( nLength > 0.0f ) ? -anToward[ nAxis ] / nLength : ( ( nAxis == 1 ) ? 1.0f : 0.0f );
                }
            }
            else if ( IsLocal( oShape.nLocalKind, LOCAL_IMPLICIT ) )
            {
                float            nScale;
                TImplicit<float> oImplicit = ImplicitView( oShape, nScale );
                float            anUnit[ 3 ] = { anAt[ 0 ] / nScale, anAt[ 1 ] / nScale, anAt[ 2 ] / nScale };

                ImplicitNormal( oImplicit, anUnit, anNormal );
                if ( ! ( ( anNormal[ 0 ] * anNormal[ 0 ] ) + ( anNormal[ 1 ] * anNormal[ 1 ] ) + ( anNormal[ 2 ] * anNormal[ 2 ] ) > 0.0f ) )
                {
                    anNormal[ 0 ] = 0.0f;
                    anNormal[ 1 ] = 1.0f;
                    anNormal[ 2 ] = 0.0f;
                }
            }
            else if ( IsLocal( oShape.nLocalKind, LOCAL_BLOB ) )
            {
                double nScale;
                SBlob  oBlob = BlobView( oShape, nScale );
                double anPoint[ 3 ] = { anAt[ 0 ] / nScale, anAt[ 1 ] / nScale, anAt[ 2 ] / nScale };
                double anWay[ 3 ];

                BlobNormal( oBlob, anPoint, anWay );
                if ( ! ( ( anWay[ 0 ] * anWay[ 0 ] ) + ( anWay[ 1 ] * anWay[ 1 ] ) + ( anWay[ 2 ] * anWay[ 2 ] ) > 0.0 ) )
                {
                    anWay[ 0 ] = 0.0;
                    anWay[ 1 ] = 1.0;
                    anWay[ 2 ] = 0.0;
                }
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    anNormal[ nAxis ] = (float)anWay[ nAxis ];
            }
            else if ( IsLocal( oShape.nLocalKind, LOCAL_LATHE ) )
            {
                SLatheRoots oRoots;
                double      anPoint[ 3 ] = { anAt[ 0 ], anAt[ 1 ], anAt[ 2 ] };
                double      anWay[ 3 ];

                LatheNormal( oRoots, LatheView( oShape ), anPoint, anWay );
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    anNormal[ nAxis ] = (float)anWay[ nAxis ];
            }
            else
                LocalNormalOf( oShape.nLocalKind, oShape.anLocal, anAt, anNormal );

            V3 oNormal = Normalized( FromLocalDirection<float>( oShape.anAxes, anNormal ) );

            if ( ! oShape.bClosed && Dot( oNormal, oDirection ) > 0.0f )
                oNormal = Scale( oNormal, -1.0f );
            return oNormal;
        }
        if ( IsShape( oShape.nKind, SHAPE_CONE ) )
            return ConeNormal<float>( oPoint, Load3( oShape.anCenter ), Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ), Load3( oShape.anAxes + 6 ),
                                      oShape.nHeight, oShape.nRadius, oShape.nTopRadius, oShape.nSlope, oShape.bCapped != 0 );

            // A mesh face (CTriangle::NormalAt): its own, or its corners'
            // blended by the point's barycentric weights.
        const int   *pnCorners = params.pTriangles + (size_t)nTriangle * 3;
        V3           oSurface = Load3( params.pFaceNormals + (size_t)nTriangle * 3 );
        V3           oNormal = oSurface;

        if ( oShape.bSmooth )
        {
            V3    oA = PointAt( pnCorners[ 0 ] );
            V3    oEdge1 = Sub( PointAt( pnCorners[ 1 ] ), oA );
            V3    oEdge2 = Sub( PointAt( pnCorners[ 2 ] ), oA );
            V3    oToHit = Sub( oPoint, oA );
            float n11 = Dot( oEdge1, oEdge1 );
            float n12 = Dot( oEdge1, oEdge2 );
            float n22 = Dot( oEdge2, oEdge2 );
            float nH1 = Dot( oToHit, oEdge1 );
            float nH2 = Dot( oToHit, oEdge2 );
            float nDenom = ( n11 * n22 ) - ( n12 * n12 );

            if ( nDenom != 0.0f )
            {
                float        nW2 = ( ( n22 * nH1 ) - ( n12 * nH2 ) ) / nDenom;
                float        nW3 = ( ( n11 * nH2 ) - ( n12 * nH1 ) ) / nDenom;
                float        nW1 = 1.0f - nW2 - nW3;
                
                oNormal = Add( Add( Scale( Load3( params.pPointNormals + (size_t)pnCorners[ 0 ] * 3 ), nW1 ), Scale( Load3( params.pPointNormals + (size_t)pnCorners[ 1 ] * 3 ), nW2 ) ),
                               Scale( Load3( params.pPointNormals + (size_t)pnCorners[ 2 ] * 3 ), nW3 ) );
                Normalize( oNormal );
            }
        }
        if ( oShape.bDoubleSided && Dot( oSurface, oDirection ) > 0.0f )
            oNormal = Scale( oNormal, -1.0f );
        return oNormal;
    }

    __device__ C3 ColorOf( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint );
    __device__ float Influence( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint );

        // What a glowing shape's glow materials give at a point, seen from
        // oEye (CScene::GlowAt).
    __device__ C3 GlowOf( const GShape &oShape, int nTriangle, const V3 &oEye, const V3 &oPoint, const V3 &oDirection )
    {
        C3 oGlow = Color<float>( 0.0f, 0.0f, 0.0f );
        V3 oNormal = NormalAt( oShape, nTriangle, oPoint, oDirection );

        GMaterialSet oSet = SetOf( oShape, nTriangle );

        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f || ! IsMaterial( oMaterial.nKind, MATERIAL_GLOW ) )
                continue;

            float nIntensity = GlowEdge<float>( oMaterial.nIntensity, oMaterial.nEdge, Sub( oPoint, oEye ), oNormal );

            oGlow = Add( oGlow, Scale( Scale( ColorOf( oMaterial, oShape, nTriangle, oPoint ), nIntensity ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
        }
        return oGlow;
    }

        // A shape's surface coordinates at a point on it (CObjects::
        // SurfaceCoords): FALSE where it has none.
    __device__ bool SurfaceUV( const GShape &oShape, int nTriangle, const V3 &oPoint, float &nU, float &nV )
    {
        nU = nV = 0.0f;
        if ( oShape.nKind == SHAPE_LIGHT_FILTER )
        {
            nU = oShape.anCenter[ 0 ];
            nV = oShape.anCenter[ 1 ];
            return true;
        }
        if ( ! oShape.bHasUV )
            return false;
        if ( IsShape( oShape.nKind, SHAPE_SPHERE ) )
            SphereCoords<float>( oPoint, Load3( oShape.anCenter ), nU, nV );
        else if ( IsShape( oShape.nKind, SHAPE_PLANE ) )
            PlaneCoords<float>( oPoint, Load3( oShape.anCenter ), Load3( oShape.anNormal ), nU, nV );
        else if ( IsShape( oShape.nKind, SHAPE_BOX ) )
        {
            V3 aoAxes[ 3 ] = { Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ), Load3( oShape.anAxes + 6 ) };

            BoxCoords<float>( oPoint, Load3( oShape.anCenter ), aoAxes, oShape.anHalf, nU, nV );
        }
        else if ( IsShape( oShape.nKind, SHAPE_LOCAL ) )
        {
            float anAt[ 3 ];

            ToLocal<float>( oPoint, Load3( oShape.anCenter ), oShape.anAxes, anAt );
            if ( IsLocal( oShape.nLocalKind, LOCAL_BLOB ) || IsLocal( oShape.nLocalKind, LOCAL_IMPLICIT ) )
                FieldCoords<float>( anAt, nU, nV );
            else if ( IsLocal( oShape.nLocalKind, LOCAL_BEZIER ) )
            {
                SBezierFast oBezier = BezierView( oShape );
                double                     anPoint[ 3 ] = { anAt[ 0 ], anAt[ 1 ], anAt[ 2 ] };
                double                     u, v;
                int                        nPatch;

                nU = nV = 0.0f;
                if ( BezierLocateFast( oBezier, anPoint, nPatch, u, v ) )
                {
                    const double *anUV = oBezier.pPatches[ nPatch ].anUV;

                    nU = (float)( anUV[ 0 ] + ( u * ( anUV[ 2 ] - anUV[ 0 ] ) ) );
                    nV = (float)( anUV[ 1 ] + ( v * ( anUV[ 3 ] - anUV[ 1 ] ) ) );
                }
            }
            else if ( IsLocal( oShape.nLocalKind, LOCAL_CURVES ) )
            {
                    // Around the strand, and root to tip along it
                    // (CCurves::LocalCoords).
                nU = nV = 0.0f;
                if ( params.nCurveRoots > 0 && oShape.nCurveRoot > 0 )
                {
                        // Fur textured by its skin (CFur::TextureAt): the
                        // skin's coordinates where the hair grows.
                    const float *pnRoot = params.pCurveRoots + ( (size_t)( oShape.nCurveRoot - 1 ) * 6 );

                    nU = pnRoot[ 3 ];
                    nV = pnRoot[ 4 ];
                    return pnRoot[ 5 ] != 0.0f;
                }
                if ( oShape.nCurveSegment >= 0 )
                {
                    const SCurveRecord &oCurve = CurveOf( oShape );
                    float               anPiece[ 16 ];
                    float               anTangent[ 3 ];
                    float               anNormal[ 3 ];
                    int                 nOfStrand;
                    int                 nInStrand = CurveInStrand( oCurve, oShape.nCurveSegment, nOfStrand );

                    CurvePiece( oCurve, oShape.nCurveSegment, anPiece );
                    CurveFrame<float>( anPiece, oShape.nCurveAt, anAt, (const float *)NULL, false, anTangent, anNormal );
                    nU = CurveAround<float>( anTangent, anNormal );
                    nV = ( (float)nInStrand + oShape.nCurveAt ) / (float)nOfStrand;
                }
            }
            else if ( IsLocal( oShape.nLocalKind, LOCAL_LATHE ) )
            {
                SLatheRoots oRoots;
                double      anPoint[ 3 ] = { anAt[ 0 ], anAt[ 1 ], anAt[ 2 ] };
                double      nAtU, nAtV;

                LatheCoords( oRoots, LatheView( oShape ), anPoint, nAtU, nAtV );
                nU = (float)nAtU;
                nV = (float)nAtV;
            }
            else
                LocalCoordsOf( oShape.nLocalKind, oShape.anLocal, anAt, nU, nV );
        }
        else if ( IsShape( oShape.nKind, SHAPE_CONE ) )
            ConeCoords<float>( oPoint, Load3( oShape.anCenter ), Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ), Load3( oShape.anAxes + 6 ),
                               oShape.nHeight, oShape.nRadius, oShape.nTopRadius, oShape.nSlope, oShape.bCapped != 0, nU, nV );
        else
        {
                // A mesh face's corners' coordinates, by the point's
                // barycentric weights (CTriangle::SurfaceCoords).
            if ( nTriangle < 0 )
                return false;

            const int   *pnCorners = params.pTriangles + (size_t)nTriangle * 3;
            V3           oA = PointAt( pnCorners[ 0 ] );
            V3           oEdge1 = Sub( PointAt( pnCorners[ 1 ] ), oA );
            V3           oEdge2 = Sub( PointAt( pnCorners[ 2 ] ), oA );
            V3           oToHit = Sub( oPoint, oA );
            float        n11 = Dot( oEdge1, oEdge1 );
            float        n12 = Dot( oEdge1, oEdge2 );
            float        n22 = Dot( oEdge2, oEdge2 );
            float        nH1 = Dot( oToHit, oEdge1 );
            float        nH2 = Dot( oToHit, oEdge2 );
            float        nDenom = ( n11 * n22 ) - ( n12 * n12 );

            if ( nDenom == 0.0f )
                return false;

            float        nW2 = ( ( n22 * nH1 ) - ( n12 * nH2 ) ) / nDenom;
            float        nW3 = ( ( n11 * nH2 ) - ( n12 * nH1 ) ) / nDenom;
            float        nW1 = 1.0f - nW2 - nW3;
            const float *pnUVA = params.pPointUVs + (size_t)pnCorners[ 0 ] * 2;
            const float *pnUVB = params.pPointUVs + (size_t)pnCorners[ 1 ] * 2;
            const float *pnUVC = params.pPointUVs + (size_t)pnCorners[ 2 ] * 2;

            nU = ( nW1 * pnUVA[ 0 ] ) + ( nW2 * pnUVB[ 0 ] ) + ( nW3 * pnUVC[ 0 ] );
            nV = ( nW1 * pnUVA[ 1 ] ) + ( nW2 * pnUVB[ 1 ] ) + ( nW3 * pnUVC[ 1 ] );
        }
        return true;
    }

        // A point in a shape's texture space (CObjects::TextureSpace).
    __device__ V3 TextureSpace( const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
            // Fur textured by its skin (1.8): where the hair grows.
        if ( params.nCurveRoots > 0 && oShape.nCurveRoot > 0 )
            return Load3( params.pCurveRoots + ( (size_t)( oShape.nCurveRoot - 1 ) * 6 ) );
            // A posed mesh (2.0.0): where the spot was before it was bent.
        if ( oShape.nFirstRest > 0 && nTriangle >= 0 )
        {
                // The point's weights at the face's corners, and those corners
                // where they were.
            const int   *pnCorners = params.pTriangles + (size_t)nTriangle * 3;
            V3           oA = PointAt( pnCorners[ 0 ] );
            V3           oEdge1 = Sub( PointAt( pnCorners[ 1 ] ), oA );
            V3           oEdge2 = Sub( PointAt( pnCorners[ 2 ] ), oA );
            V3           oToHit = Sub( oPoint, oA );
            float        n11 = Dot( oEdge1, oEdge1 );
            float        n12 = Dot( oEdge1, oEdge2 );
            float        n22 = Dot( oEdge2, oEdge2 );
            float        nH1 = Dot( oToHit, oEdge1 );
            float        nH2 = Dot( oToHit, oEdge2 );
            float        nDenom = ( n11 * n22 ) - ( n12 * n12 );
            const float *pnRest = params.pRestPoints + ( (size_t)( oShape.nFirstRest - 1 ) * 3 );
            V3           oWas = Load3( pnRest + (size_t)( pnCorners[ 0 ] - oShape.nFirstPoint ) * 3 );

            if ( ! ( nDenom > 0.0f ) )
                return oWas;

            V3    oWas1 = Sub( Load3( pnRest + (size_t)( pnCorners[ 1 ] - oShape.nFirstPoint ) * 3 ), oWas );
            V3    oWas2 = Sub( Load3( pnRest + (size_t)( pnCorners[ 2 ] - oShape.nFirstPoint ) * 3 ), oWas );
            V3    oWasUp = Cross( oWas1, oWas2 );
            float nWasArea = Magnitude( oWasUp );
                // Off the face (where a bump looks), as much as the face
                // itself has grown or shrunk (CMesh::SGeometry::RestFrame).
            float nOff = ( nWasArea > 0.0f ) ? Dot( oToHit, Cross( oEdge1, oEdge2 ) ) / sqrtf( nDenom * sqrtf( nDenom ) * nWasArea ) : 0.0f;

            return Add( Add( oWas, Scale( oWasUp, nOff ) ),
                        Add( Scale( oWas1, ( ( n22 * nH1 ) - ( n12 * nH2 ) ) / nDenom ), Scale( oWas2, ( ( n11 * nH2 ) - ( n12 * nH1 ) ) / nDenom ) ) );
        }
        if ( ! oShape.bTextureFrame )
            return oPoint;

        const float *m = oShape.anTextureFrame;

        return Vec3<float>( ( m[ 0 ] * oPoint.x ) + ( m[ 1 ] * oPoint.y ) + ( m[ 2 ] * oPoint.z ) + m[ 3 ],
                            ( m[ 4 ] * oPoint.x ) + ( m[ 5 ] * oPoint.y ) + ( m[ 6 ] * oPoint.z ) + m[ 7 ],
                            ( m[ 8 ] * oPoint.x ) + ( m[ 9 ] * oPoint.y ) + ( m[ 10 ] * oPoint.z ) + m[ 11 ] );
    }

        // Texture filtering (2026-alpha-0.38.4.22): how far the footprint of
        // the ray being shaded reaches across its shape where it met it, in
        // texture space and surface coordinates (0 where the shape has none)
        // (CObjects::FootprintAt), worked out once there and kept on the copy
        // of the shape the hit is shaded with, for its textures to average
        // over. (Kept on the shape, not looked up by the thread's launch
        // index: OptiX inlines every function that asks for that, and the
        // textures' code inlined at each of their calls made the program's
        // first-start compile several times longer.)
    __device__ __noinline__ void SetFootprint( const SPending &oRay, GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oSmooth )
    {
        constexpr float MAXIMUM_STRETCH = 16.0f;
        float         nCone = ( oRay.nConeSpread == 0.0f && oRay.nConeWidth == 0.0f ) ? 0.0f
                                  : oRay.nConeWidth + ( oRay.nConeSpread * Magnitude( Sub( oPoint, oRay.oOrigin ) ) );
        float         nDirection = Magnitude( oRay.oDirection );
        float         nNormalSize = Magnitude( oSmooth );

        oShape.bFootprint = 0;
        if ( ! ( nCone > 0.0f && nDirection > 0.0f && nNormalSize > 0.0f ) )
            return;

        V3    oNormal = Scale( oSmooth, 1.0f / nNormalSize );
        V3    oDirection = Scale( oRay.oDirection, 1.0f / nDirection );
        float nCos = Dot( oDirection, oNormal );
        V3    oAlong = Sub( oDirection, Scale( oNormal, nCos ) );
        float nAlong = Magnitude( oAlong );

        if ( nAlong < 1e-9f )
        {
            V3 oAxis = ( fabsf( oNormal.x ) < 0.9f ) ? Vec3<float>( 1.0f, 0.0f, 0.0f ) : Vec3<float>( 0.0f, 1.0f, 0.0f );

            oAlong = Sub( oAxis, Scale( oNormal, Dot( oAxis, oNormal ) ) );
            nAlong = Magnitude( oAlong );
        }
        oAlong = Scale( oAlong, 1.0f / nAlong );

        V3    oAcross = Cross( oNormal, oAlong );
        float nStretch = ( fabsf( nCos ) * MAXIMUM_STRETCH > 1.0f ) ? 1.0f / fabsf( nCos ) : MAXIMUM_STRETCH;
        V3    aoStep[ 2 ] = { Scale( oAlong, nCone * nStretch * 0.5f ), Scale( oAcross, nCone * 0.5f ) };
        V3    oSpace = TextureSpace( oShape, nTriangle, oPoint );
        float nWidth = 0.0f;

        for ( int nAxis = 0; nAxis < 2; nAxis++ )
        {
            V3 oPlus = Add( oPoint, aoStep[ nAxis ] );
            V3 oMinus = Sub( oPoint, aoStep[ nAxis ] );

            nWidth = fmaxf( nWidth, 2.0f * fminf( Magnitude( Sub( TextureSpace( oShape, nTriangle, oPlus ), oSpace ) ),
                                                  Magnitude( Sub( oSpace, TextureSpace( oShape, nTriangle, oMinus ) ) ) ) );
            oShape.anFootStep[ ( nAxis * 3 ) + 0 ] = aoStep[ nAxis ].x;
            oShape.anFootStep[ ( nAxis * 3 ) + 1 ] = aoStep[ nAxis ].y;
            oShape.anFootStep[ ( nAxis * 3 ) + 2 ] = aoStep[ nAxis ].z;
        }
        oShape.bFootprint = 1;
        oShape.nFootWidth = nWidth;
        oShape.anFootPoint[ 0 ] = oPoint.x;
        oShape.anFootPoint[ 1 ] = oPoint.y;
        oShape.anFootPoint[ 2 ] = oPoint.z;
    }

        // The footprint's widths on a shape: false with none on it. Its
        // widths in surface coordinates (0 where the shape has none) only
        // when bUV asks for them.
    __device__ __noinline__ bool FootprintWidths( const GShape &oShape, int nTriangle, bool bWantUV, float &nWidth, float &nDU, float &nDV )
    {
        nWidth = nDU = nDV = 0.0f;
        if ( ! oShape.bFootprint )
            return false;
        nWidth = oShape.nFootWidth;
        if ( ! bWantUV )
            return true;

        V3    oPoint = Load3( oShape.anFootPoint );
        float nU;
        float nV;
        bool  bUV = SurfaceUV( oShape, nTriangle, oPoint, nU, nV );

        for ( int nAxis = 0; nAxis < 2 && bUV; nAxis++ )
        {
            V3    oStep = Load3( oShape.anFootStep + ( nAxis * 3 ) );
            float nUPlus, nVPlus, nUMinus, nVMinus;

            if ( ! SurfaceUV( oShape, nTriangle, Add( oPoint, oStep ), nUPlus, nVPlus ) ||
                 ! SurfaceUV( oShape, nTriangle, Sub( oPoint, oStep ), nUMinus, nVMinus ) )
                bUV = false;
            else
            {
                nDU = fmaxf( nDU, 2.0f * fminf( fabsf( nUPlus - nU ), fabsf( nU - nUMinus ) ) );
                nDV = fmaxf( nDV, 2.0f * fminf( fabsf( nVPlus - nV ), fabsf( nV - nVMinus ) ) );
            }
        }
        if ( ! bUV )
            nDU = nDV = 0.0f;
        return true;
    }

        // How much of [x - width / 2, x + width / 2] lies in odd squares
        // (CCheckerTexture's OddShare).
    __device__ float OddUpTo( float nX )
    {
        float nPairs = floorf( nX / 2.0f );

        return nPairs + fmaxf( nX - ( 2.0f * nPairs ) - 1.0f, 0.0f );
    }

    __device__ float OddShare( float nX, float nWidth )
    {
        return ( OddUpTo( nX + ( nWidth / 2.0f ) ) - OddUpTo( nX - ( nWidth / 2.0f ) ) ) / nWidth;
    }

        // A filtered image's mipmap level (1 on, CImageTexture::Bilinear),
        // bilinear.
    __device__ C3 MipBilinear( const GTexture &oTexture, int nLevel, float nU, float nV )
    {
        int       nWidth = oTexture.nWidth;
        int       nHeight = oTexture.nHeight;
        long long nAt = oTexture.nFirstMip;

        for ( int nStep = 1; nStep <= nLevel; nStep++ )
        {
            if ( nStep > 1 )
                nAt += (long long)nWidth * nHeight * 3;
            nWidth = ( nWidth + 1 ) / 2;
            nHeight = ( nHeight + 1 ) / 2;
        }

        const float *pnPixels = params.pMipPixels + nAt;
        float        nX = ( nU * nWidth ) - 0.5f;
        float        nY = ( ( 1.0f - nV ) * nHeight ) - 0.5f;
        float        nX0 = floorf( nX );
        float        nY0 = floorf( nY );
        float        nFX = nX - nX0;
        float        nFY = nY - nY0;
        C3           aoCorner[ 4 ];

        for ( int nCorner = 0; nCorner < 4; nCorner++ )
        {
            int nPX = (int)nX0 + ( nCorner & 1 );
            int nPY = (int)nY0 + ( nCorner >> 1 );

            if ( oTexture.bRepeat )
            {
                nPX = ( ( nPX % nWidth ) + nWidth ) % nWidth;
                nPY = ( ( nPY % nHeight ) + nHeight ) % nHeight;
            }
            else
            {
                nPX = ( nPX < 0 ) ? 0 : ( nPX >= nWidth ) ? nWidth - 1 : nPX;
                nPY = ( nPY < 0 ) ? 0 : ( nPY >= nHeight ) ? nHeight - 1 : nPY;
            }
            aoCorner[ nCorner ] = LoadC( pnPixels + ( ( (size_t)nPY * (size_t)nWidth ) + (size_t)nPX ) * 3 );
        }

        C3 oUpper = Add( Scale( aoCorner[ 0 ], 1.0f - nFX ), Scale( aoCorner[ 1 ], nFX ) );
        C3 oLower = Add( Scale( aoCorner[ 2 ], 1.0f - nFX ), Scale( aoCorner[ 3 ], nFX ) );

        return Add( Scale( oUpper, 1.0f - nFY ), Scale( oLower, nFY ) );
    }

    __device__ C3 ImageLevel( const GTexture &oTexture, int nLevel, float nU, float nV )
    {
        if ( nLevel <= 0 )
            return ImageBilinear<float>( params.pImages + oTexture.nImage, oTexture.nWidth, oTexture.nHeight, oTexture.bRepeat != 0,
                                         oTexture.bSrgb != 0, nU, nV );
        return MipBilinear( oTexture, nLevel, nU, nV );
    }

        // The patterns made for height (SharedRelief.h): bricks, layered rock
        // and bark, apart from the shorter ones (CSolidTexture's kinds).
    __device__ __noinline__ float ReliefPattern( const GTexture &oTexture, const unsigned char *anPermute, float nX, float nY, float nZ )
    {
        if ( IsTexture( oTexture.nKind, TEXTURE_BRICKS ) )
            return BricksPattern<float>( anPermute, oTexture.nTurbulence, oTexture.anCavity, oTexture.nMode >> 1, oTexture.nMode & 1, nX, nY, nZ );
        if ( IsTexture( oTexture.nKind, TEXTURE_STRATA ) )
            return StrataPattern<float>( anPermute, oTexture.nOctaves, oTexture.nTurbulence, oTexture.anCavity[ 0 ], Load3( oTexture.anAxis ),
                                         oTexture.nMode, nX, nY, nZ );
        if ( IsTexture( oTexture.nKind, TEXTURE_BARK ) )
            return BarkPattern<float>( anPermute, oTexture.nTurbulence, oTexture.anCavity[ 0 ], oTexture.anCavity[ 1 ], Load3( oTexture.anAxis ), nX, nY, nZ );
        return 0.0f;
    }

        // A texture's color at a point of a shape: oAt in its texture
        // space, oPoint in the scene (CSolidTexture::ColorAt and the kinds'
        // patterns, CCheckerTexture::ColorAt).
    __device__ __noinline__ C3 TextureLeaf( const GTexture &oTexture, const GShape &oShape, int nTriangle, const V3 &oAt, const V3 &oPoint )
    {
        if ( IsTexture( oTexture.nKind, TEXTURE_CHECKER ) )
        {
            float nU;
            float nV;
            bool  bUV = ( oTexture.nMode == 0 ) && SurfaceUV( oShape, nTriangle, oPoint, nU, nV );
            float nWidth;
            float nDU;
            float nDV;

                // With a footprint, the share of the patch it covers in the
                // second color's squares, over a box as wide as it
                // (CCheckerTexture::ColorAt).
            if ( FootprintWidths( oShape, nTriangle, bUV, nWidth, nDU, nDV ) &&
                 ( ! bUV ? ( nWidth / oTexture.nScale > 1e-6f ) : ( fmaxf( nDU, nDV ) / oTexture.nScale > 1e-6f ) ) )
            {
                float nEven;

                if ( ! bUV )
                {
                    float nBox = nWidth / oTexture.nScale;

                    nEven = ( 1.0f - 2.0f * OddShare( ( oAt.x / oTexture.nScale ) + 1e-6f, nBox ) ) *
                            ( 1.0f - 2.0f * OddShare( ( oAt.y / oTexture.nScale ) + 1e-6f, nBox ) ) *
                            ( 1.0f - 2.0f * OddShare( ( oAt.z / oTexture.nScale ) + 1e-6f, nBox ) );
                }
                else
                {
                    float nSU = nU / oTexture.nScale, nWU = nDU / oTexture.nScale;
                    float nSV = nV / oTexture.nScale, nWV = nDV / oTexture.nScale;
                    float nShareU = ( nWU > 1e-6f ) ? OddShare( nSU, nWU ) : (float)( (long long)floorf( nSU ) & 1 );
                    float nShareV = ( nWV > 1e-6f ) ? OddShare( nSV, nWV ) : (float)( (long long)floorf( nSV ) & 1 );

                    nEven = ( 1.0f - 2.0f * nShareU ) * ( 1.0f - 2.0f * nShareV );
                }

                float nOdd = ( 1.0f - nEven ) / 2.0f;

                return Add( Scale( LoadC( params.pRampColors + oTexture.nFirstColor * 3 ), 1.0f - nOdd ),
                            Scale( LoadC( params.pRampColors + ( oTexture.nFirstColor + 1 ) * 3 ), nOdd ) );
            }

            int   nSquare = CheckerSquare<float>( ! bUV, oAt, nU, nV, oTexture.nScale );

            return LoadC( params.pRampColors + ( oTexture.nFirstColor + nSquare ) * 3 );
        }

        if ( IsTexture( oTexture.nKind, TEXTURE_FACE_COLORS ) )
        {
                // A model's image on the face through its image coordinates
                // (CMeshFace::SurfaceImage), else the face's own color, else
                // the default (CFaceColorTexture::ColorAt).
            if ( ( oTexture.bUV || oTexture.nMap != 0 ) && oShape.nFirstFace >= 0 && nTriangle >= 0 )
            {
                size_t nFace = (size_t)( oShape.nFirstFace + ( nTriangle - oShape.nFirstTriangle ) );
                int    nImage = params.pFaceImages[ nFace * 4 + (size_t)oTexture.nMap ];
                float  nWA;
                float  nWB;
                float  nWC;
                const int   *pnCorners = params.pTriangles + (size_t)nTriangle * 3;

                if ( nImage >= 0 && FaceWeights<float>( PointAt( pnCorners[ 0 ] ), PointAt( pnCorners[ 1 ] ), PointAt( pnCorners[ 2 ] ), oPoint, nWA, nWB, nWC ) )
                {
                    const GModelImage &oImage = params.pModelImages[ nImage ];
                    const float       *pnUV = params.pFaceImageUVs + nFace * 6;
                    float              nU = nWA * pnUV[ 0 ] + nWB * pnUV[ 2 ] + nWC * pnUV[ 4 ];
                    float              nV = nWA * pnUV[ 1 ] + nWB * pnUV[ 3 ] + nWC * pnUV[ 5 ];
                    C3                 oSum = ModelImageColor<float>( params.pImages + oImage.nImage, oImage.nWidth, oImage.nHeight, nU, nV,
                                                                      oTexture.nMap == 0 || oTexture.nMap == 3 );

                    if ( oTexture.nMap != 0 )
                        return oSum;
                    return Mul( LoadC( params.pFaceFactors + nFace * 3 ), oSum );
                }
            }
            if ( oTexture.nMap != 0 )
                return LoadC( params.pRampColors + oTexture.nFirstColor * 3 );
            if ( oShape.nFirstColor >= 0 && nTriangle >= 0 )
            {
                const float *pnColor = params.pFaceColors + (size_t)( oShape.nFirstColor + ( nTriangle - oShape.nFirstTriangle ) ) * 4;

                if ( pnColor[ 3 ] != 0.0f )
                    return LoadC( pnColor );
            }
            return LoadC( params.pRampColors + oTexture.nFirstColor * 3 );
        }

        if ( IsTexture( oTexture.nKind, TEXTURE_IMAGE ) )
        {
                // A picture by the surface coordinates, scaled and moved
                // (CImageTexture::ColorAt, unfiltered).
            float nU;
            float nV;
            float nWidth;
            float nDU;
            float nDV;
            bool  bUV = SurfaceUV( oShape, nTriangle, oPoint, nU, nV );

            if ( ! bUV )
                nU = nV = 0.0f;

                // A footprint wider than a pixel of the image is looked up
                // in the mipmap levels either side of its width, blended.
            if ( oTexture.nFirstMip >= 0 && bUV && FootprintWidths( oShape, nTriangle, true, nWidth, nDU, nDV ) &&
                 ( nDU > 0.0f || nDV > 0.0f ) )
            {
                float nTexels = fmaxf( nDU * fabsf( oTexture.anUVScale[ 0 ] ) * oTexture.nWidth, nDV * fabsf( oTexture.anUVScale[ 1 ] ) * oTexture.nHeight );

                if ( nTexels > 1.0f )
                {
                    float nLevel = log2f( nTexels );

                    nU = nU * oTexture.anUVScale[ 0 ] + oTexture.anUVOffset[ 0 ];
                    nV = nV * oTexture.anUVScale[ 1 ] + oTexture.anUVOffset[ 1 ];
                    if ( nLevel >= (float)oTexture.nMipLevels )
                        return ImageLevel( oTexture, oTexture.nMipLevels, nU, nV );

                    int   nLower = (int)floorf( nLevel );
                    float nBlend = nLevel - (float)nLower;

                    return Add( Scale( ImageLevel( oTexture, nLower, nU, nV ), 1.0f - nBlend ), Scale( ImageLevel( oTexture, nLower + 1, nU, nV ), nBlend ) );
                }
            }
            nU = nU * oTexture.anUVScale[ 0 ] + oTexture.anUVOffset[ 0 ];
            nV = nV * oTexture.anUVScale[ 1 ] + oTexture.anUVOffset[ 1 ];
            return ImageBilinear<float>( params.pImages + oTexture.nImage, oTexture.nWidth, oTexture.nHeight, oTexture.bRepeat != 0,
                                         oTexture.bSrgb != 0, nU, nV );
        }

        const unsigned char *anPermute = params.pPermute + oTexture.nPermute;
            // Printed layers in the scene's space are found from the hit
            // point itself (CLayersTexture::ColorAt).
        V3                   oSolid = ( IsTexture( oTexture.nKind, TEXTURE_LAYERS ) && oTexture.nMode == 0 ) ? oPoint : oAt;

            // Bricks on the surface: u along the wall and v up it
            // (CBricksTexture::ColorAt).
        if ( IsTexture( oTexture.nKind, TEXTURE_BRICKS ) && oTexture.bUV )
        {
            float nU;
            float nV;

            if ( SurfaceUV( oShape, nTriangle, oPoint, nU, nV ) )
                oSolid = ( oTexture.nMode < 2 ) ? Vec3<float>( nV, nU, 0.0f ) : ( oTexture.nMode < 4 ) ? Vec3<float>( nU, nV, 0.0f ) : Vec3<float>( nU, 0.0f, nV );
        }

        float                nX = ( oSolid.x - oTexture.anOrigin[ 0 ] ) / ( oTexture.nScale * oTexture.anStretch[ 0 ] );
        float                nY = ( oSolid.y - oTexture.anOrigin[ 1 ] ) / ( oTexture.nScale * oTexture.anStretch[ 1 ] );
        float                nZ = ( oSolid.z - oTexture.anOrigin[ 2 ] ) / ( oTexture.nScale * oTexture.anStretch[ 2 ] );
        float                nPattern;

        if ( IsTexture( oTexture.nKind, TEXTURE_LAYERS ) )
            nPattern = LayersPattern<float>( anPermute, oTexture.nTurbulence, Load3( oTexture.anAxis ), nX, nY, nZ );
        else if ( IsTexture( oTexture.nKind, TEXTURE_MARBLE ) )
            nPattern = MarblePattern<float>( anPermute, oTexture.nOctaves, oTexture.nTurbulence, Load3( oTexture.anAxis ), nX, nY, nZ );
        else if ( IsTexture( oTexture.nKind, TEXTURE_WOOD ) )
            nPattern = WoodPattern<float>( anPermute, oTexture.nOctaves, oTexture.nTurbulence, Load3( oTexture.anAxis ), nX, nY, nZ );
        else if ( IsTexture( oTexture.nKind, TEXTURE_CELLS ) )
            nPattern = CellsPattern<float>( anPermute, oTexture.nTurbulence, oTexture.nMode, nX, nY, nZ );
        else if ( IsTexture( oTexture.nKind, TEXTURE_CAUSTICS ) )
            nPattern = CausticsPattern<float>( anPermute, oTexture.nTurbulence, oTexture.nLineWidth, oTexture.nMode, nX, nY, nZ );
        else if ( oTexture.nKind >= TEXTURE_BRICKS && ( params.nTextureKinds >> TEXTURE_BRICKS ) )
            nPattern = ReliefPattern( oTexture, anPermute, nX, nY, nZ );
        else
            nPattern = NoisePattern<float>( anPermute, oTexture.nOctaves, oTexture.nTurbulence, nX, nY, nZ );
        return Ramp<float>( params.pRampColors + oTexture.nFirstColor * 3, oTexture.nColors, nPattern );
    }

    __device__ C3 TextureColor( const GTexture &oTexture, const GShape &oShape, int nTriangle, const V3 &oAt, const V3 &oPoint );
    __device__ float ScalarAt( const GScalar &oScalar, const GShape &oShape, int nTriangle, const V3 &oPoint );

        // A shape's normal tilted by its bump map, if it has one
        // (CBumpMap::Perturb): its texture read near the point, through the
        // shared code.
    __device__ void BumpNormal( const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oDirection, V3 &oNormal )
    {
        int nBump = SetOf( oShape, nTriangle ).nBump;

        if ( nBump < 0 )
            return;

        const GBump    &oBump = params.pBumps[ nBump ];
        const GTexture &oTexture = params.pTextures[ oBump.nTexture ];

        float nDepth = ( oBump.nMode == 0 ) ? ScalarAt( oBump.oDepth, oShape, nTriangle, oPoint ) : 0.0f;
        float nStrength = ( oBump.nMode == 0 ) ? 0.0f : ScalarAt( oBump.oStrength, oShape, nTriangle, oPoint );

        BumpTilt<float>( oBump.nMode, nDepth, nStrength, oBump.nStep, oPoint, oDirection, oNormal,
                         [ & ]( const V3 &oNear, bool &bHasUV, float &nU, float &nV )
                         {
                             bHasUV = SurfaceUV( oShape, nTriangle, oNear, nU, nV );
                             return TextureColor( oTexture, oShape, nTriangle, TextureSpace( oShape, nTriangle, oNear ), oNear );
                         } );
    }

        // How hollow a mesh is at a point on a face, by its corners' values
        // of a kind (CMeshFace::SurfaceCavity): false where it has none.
    __device__ bool SurfaceCavity( const GShape &oShape, int nTriangle, int nKey, const V3 &oPoint, float &nCavity )
    {
        if ( nTriangle < 0 || oShape.nFirstCavity < 0 )
            return false;

        int nStart = -1;

        for ( int nPair = 0; nPair < oShape.nCavities; nPair++ )
        {
            if ( params.pCavityPairs[ ( oShape.nFirstCavity + nPair ) * 2 ] == nKey )
                nStart = params.pCavityPairs[ ( oShape.nFirstCavity + nPair ) * 2 + 1 ];
        }
        if ( nStart < 0 )
            return false;

        const int   *pnCorners = params.pTriangles + (size_t)nTriangle * 3;
        V3           oA = PointAt( pnCorners[ 0 ] );
        V3           oEdge1 = Sub( PointAt( pnCorners[ 1 ] ), oA );
        V3           oEdge2 = Sub( PointAt( pnCorners[ 2 ] ), oA );
        V3           oToHit = Sub( oPoint, oA );
        float        n11 = Dot( oEdge1, oEdge1 );
        float        n12 = Dot( oEdge1, oEdge2 );
        float        n22 = Dot( oEdge2, oEdge2 );
        float        nH1 = Dot( oToHit, oEdge1 );
        float        nH2 = Dot( oToHit, oEdge2 );
        float        nDenom = ( n11 * n22 ) - ( n12 * n12 );

        if ( nDenom == 0.0f )
            return false;

        float        nW2 = ( ( n22 * nH1 ) - ( n12 * nH2 ) ) / nDenom;
        float        nW3 = ( ( n11 * nH2 ) - ( n12 * nH1 ) ) / nDenom;
        float        nW1 = 1.0f - nW2 - nW3;
        const float *pnValues = params.pCavityValues + (size_t)nStart + (size_t)( nTriangle - oShape.nFirstTriangle ) * 3;

        nCavity = ( nW1 * pnValues[ 0 ] ) + ( nW2 * pnValues[ 1 ] ) + ( nW3 * pnValues[ 2 ] );
        return true;
    }

        // A mesh's hollows (CCavityTexture::ColorAt): the surface's color
        // blended toward the hollows' color by how hollow it is there.
    __device__ __noinline__ C3 CavityColor( const GTexture &oTexture, const GShape &oShape, int nTriangle, const V3 &oAt, const V3 &oPoint )
    {
        const float *pnColors = params.pRampColors + oTexture.nFirstColor * 3;
        int          nChild = oTexture.nFirstChild;
        C3           oBase = ( oTexture.bAdd & 1 ) ? TextureLeaf( params.pTextures[ params.pTextureChildren[ nChild++ ] ], oShape, nTriangle, oAt, oPoint )
                                                   : LoadC( pnColors );
        float        nCavity = 0.0f;
        float        nLow = oTexture.anCavity[ 0 ];
        float        nHigh = oTexture.anCavity[ 1 ];

        if ( ! SurfaceCavity( oShape, nTriangle, oTexture.nCavityKey, oPoint, nCavity ) )
            return oBase;
        if ( oTexture.bAdd & 2 )
        {
            C3    oNoise = TextureLeaf( params.pTextures[ params.pTextureChildren[ nChild ] ], oShape, nTriangle, oAt, oPoint );
            float nShift = oTexture.anCavity[ 3 ] * ( 2.0f * ( oNoise.r + oNoise.g + oNoise.b ) / 3.0f - 1.0f );

            nLow += nShift;
            nHigh += nShift;
        }

        float nT = ( nHigh > nLow ) ? ( nCavity - nLow ) / ( nHigh - nLow ) : ( nCavity >= nHigh ? 1.0f : 0.0f );

        nT = fmaxf( 0.0f, fminf( 1.0f, nT ) );
        nT = nT * nT * ( 3.0f - 2.0f * nT ) * oTexture.anCavity[ 2 ];
        if ( oTexture.anCavity[ 5 ] != 0.0f )
        {
            float nW;
            float nWornTo = oTexture.anCavity[ 4 ];

            if ( oTexture.nMode == 2 )
            {
                float nTo = ( nWornTo >= 0.0f ) ? nWornTo : fmaxf( nHigh, 0.0f );

                nW = ( nTo > 0.0f ) ? fmaxf( 0.0f, fminf( 1.0f, -nCavity / nTo ) ) : ( nCavity < 0.0f ? 1.0f : 0.0f );
            }
            else
            {
                float nTo = ( nWornTo >= 0.0f ) ? nWornTo : nLow;

                nW = ( nTo > 0.0f ) ? 1.0f - fmaxf( 0.0f, fminf( 1.0f, nCavity / nTo ) ) : ( nCavity <= 0.0f ? 1.0f : 0.0f );
            }

            C3 oWorn = LoadC( pnColors + 6 );

            nW = nW * nW * ( 3.0f - 2.0f * nW );
            oBase = Color<float>( oBase.r * ( 1.0f + nW * ( oWorn.r - 1.0f ) ), oBase.g * ( 1.0f + nW * ( oWorn.g - 1.0f ) ),
                                  oBase.b * ( 1.0f + nW * ( oWorn.b - 1.0f ) ) );
        }

        C3 oColor = LoadC( pnColors + 3 );

        return Color<float>( oBase.r + nT * ( oColor.r - oBase.r ), oBase.g + nT * ( oColor.g - oBase.g ), oBase.b + nT * ( oColor.b - oBase.b ) );
    }

        // A texture's color: a combine's parts multiplied (or weighed and
        // added) and tinted (CCombineTexture::ColorAt), a mesh's hollows,
        // else its own.
    __device__ C3 TextureColor( const GTexture &oTexture, const GShape &oShape, int nTriangle, const V3 &oAt, const V3 &oPoint )
    {
        if ( IsTexture( oTexture.nKind, TEXTURE_CAVITY ) )
            return CavityColor( oTexture, oShape, nTriangle, oAt, oPoint );
        if ( ! IsTexture( oTexture.nKind, TEXTURE_COMBINE ) )
            return TextureLeaf( oTexture, oShape, nTriangle, oAt, oPoint );

        float nStart = oTexture.bAdd ? 0.0f : 1.0f;
        C3    oResult = Color<float>( nStart, nStart, nStart );

        for ( int nChild = 0; nChild < oTexture.nChildren; nChild++ )
        {
            int nAt = oTexture.nFirstChild + nChild;
            C3  oPart = TextureLeaf( params.pTextures[ params.pTextureChildren[ nAt ] ], oShape, nTriangle, oAt, oPoint );

            if ( oTexture.bAdd )
                oResult = Add( oResult, Scale( oPart, params.pTextureWeights[ nAt ] ) );
            else
                oResult = Mul( oResult, oPart );
        }
        return Mul( oResult, LoadC( params.pRampColors + oTexture.nFirstColor * 3 ) );
    }

        // A number setting at a point: its constant, or its texture's channel
        // there, scaled, moved and kept within its range (CScalarMap::At).
    __device__ float ScalarAt( const GScalar &oScalar, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( oScalar.nTexture < 0 )
            return oScalar.nValue;

        C3    oColor = TextureColor( params.pTextures[ oScalar.nTexture ], oShape, nTriangle, TextureSpace( oShape, nTriangle, oPoint ), oPoint );
        float nRead;

        if ( oScalar.nChannel == 1 )
            nRead = ( 0.2126f * oColor.r ) + ( 0.7152f * oColor.g ) + ( 0.0722f * oColor.b );
        else if ( oScalar.nChannel == 2 )
            nRead = oColor.r;
        else if ( oScalar.nChannel == 3 )
            nRead = oColor.g;
        else if ( oScalar.nChannel == 4 )
            nRead = oColor.b;
        else
            nRead = ( oColor.r + oColor.g + oColor.b ) / 3.0f;

        float nValue = oScalar.nOffset + ( oScalar.nScale * nRead );

        return fminf( oScalar.nMax, fmaxf( oScalar.nMin, nValue ) );
    }

        // A material's share at a point: its constant, or the texture driving
        // it (CMaterialList::InfluenceAt).
    __device__ float Influence( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        return ( oMaterial.nInfluenceScalar < 0 ) ? oMaterial.nInfluence : ScalarAt( params.pScalars[ oMaterial.nInfluenceScalar ], oShape, nTriangle, oPoint );
    }

        // A metallic-roughness material lit along oToLight (CPbrMaterial::
        // GetColor with a light), through the shared code.
        // (bGather: for a ray gathering bounced light, which wants no
        // highlight: CRay::IsGather.)
    __device__ bool LitBySky( const GMaterial &oMaterial );
    __device__ C3 HairLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight, const V3 &oToLight,
                             const V3 &oPoint, const V3 &oNormal );
    __device__ C3 PbrLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight, const V3 &oToLight,
                            const V3 &oPoint, const V3 &oNormal, bool bGather = false )
    {
        V3    oView;
        V3    oToLt;
        V3    oFacing;
        float nNDotL;
        float nNDotV;

        if ( IsBlack( oLight ) || ! PbrFacing<float>( oEye, oToLight, oPoint, oNormal, oView, oToLt, oFacing, nNDotL, nNDotV ) )
            return Color<float>( 0.0f, 0.0f, 0.0f );
        return PbrLit<float>( oView, oToLt, oFacing, nNDotL, nNDotV, oLight, ColorOf( oMaterial, oShape, nTriangle, oPoint ),
                              ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 0 ], oShape, nTriangle, oPoint ), ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 1 ], oShape, nTriangle, oPoint ),
                              ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 2 ], oShape, nTriangle, oPoint ), bGather,
                              [] ( const V3 &, const V3 &, float ) { return 1.0f; } );
    }

        // A material's color at a point of a shape: its own, or its
        // texture's there (CMaterial::ColorAt, a color map's scale and offset).
    __device__ C3 ColorOf( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( oMaterial.nTexture < 0 )
            return LoadC( oMaterial.anColor );

        C3 oColor = TextureColor( params.pTextures[ oMaterial.nTexture ], oShape, nTriangle, TextureSpace( oShape, nTriangle, oPoint ), oPoint );

        if ( oMaterial.nTextureScale == 1.0f && oMaterial.nTextureOffset == 0.0f )
            return oColor;
        return Color<float>( oMaterial.nTextureOffset + ( oMaterial.nTextureScale * oColor.r ),
                             oMaterial.nTextureOffset + ( oMaterial.nTextureScale * oColor.g ),
                             oMaterial.nTextureOffset + ( oMaterial.nTextureScale * oColor.b ) );
    }

        // Lunar soil lit (CRegolithMaterial::GetColor with a light,
        // 2026-alpha-0.38.4.24).
    __device__ __noinline__ C3 RegolithLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight,
                                              const V3 &oToLight, const V3 &oPoint, const V3 &oNormal )
    {
        if ( IsBlack( oLight ) )
            return Color<float>( 0.0f, 0.0f, 0.0f );
        return RegolithLit<float>( oEye, oLight, oToLight, oPoint, oNormal, ColorOf( oMaterial, oShape, nTriangle, oPoint ), oMaterial.anSettings[ 0 ],
                                   oMaterial.anSettings[ 1 ], oMaterial.anSettings[ 2 ], oMaterial.anSettings[ 3 ] );
    }

        // What one material sends back of a light along oToLight at oPoint,
        // seen from oEye (its GetColor with a light: the matte ones and
        // highlights answer it).
    __device__ __noinline__ C3 MaterialLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight, const V3 &oToLight,
                                 const V3 &oPoint, const V3 &oNormal, bool bGather = false )
    {
        V3 oMaterialNormal = oNormal;

        if ( bGather && ! LitBySky( oMaterial ) )
            return Color<float>( 0.0f, 0.0f, 0.0f );

        if ( IsMaterial( oMaterial.nKind, MATERIAL_DIFFUSE ) )
            return DiffuseLit<float>( oEye, oLight, oToLight, oPoint, oMaterialNormal, ColorOf( oMaterial, oShape, nTriangle, oPoint ) );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_SPECULAR ) && ! IsBlack( oLight ) )
        {
            V3    oH;
            V3    oView;
            float nVDotH;
            float nNDotL;
            float nRs;

            if ( ! Highlight<float>( oEye, oToLight, oPoint, oMaterialNormal, oMaterial.nPower, oMaterial.nIndex, oH, nVDotH, oView, nNDotL, nRs ) )
                return Color<float>( 0.0f, 0.0f, 0.0f );
            return Mul( Scale( oLight, nNDotL * nRs ), ColorOf( oMaterial, oShape, nTriangle, oPoint ) );
        }
        if ( IsMaterial( oMaterial.nKind, MATERIAL_PBR ) )
            return PbrLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oMaterialNormal, bGather );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_REGOLITH ) )
            return RegolithLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oMaterialNormal );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_HAIR ) )
            return HairLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oMaterialNormal );
        return Color<float>( 0.0f, 0.0f, 0.0f );
    }

        // A printed surface's normal tilted by its bead (CPrintedMaterial::
        // Tilted, 2026-alpha-0.38.4.24): its layers measured in the scene, or
        // in the shape's texture space, whose columns give the axis back in
        // the scene.
    __device__ __noinline__ V3 PrintedNormal( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oNormal )
    {
        float nBead = oMaterial.anSettings[ 1 ];

        if ( ! ( nBead > 0.0f ) )
            return oNormal;

        V3 oAxis = Vec3<float>( oMaterial.anSettings[ 2 ], oMaterial.anSettings[ 3 ], oMaterial.anSettings[ 4 ] );
        V3 oAt = oPoint;
        V3 oSceneAxis = oAxis;

        if ( oMaterial.anSettings[ 5 ] != 0.0f )
        {
            V3    oTexture = TextureSpace( oShape, nTriangle, oPoint );
            float anAxis[ 3 ];

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                V3 oStep = Vec3<float>( oPoint.x + ( nAxis == 0 ? 1.0f : 0.0f ), oPoint.y + ( nAxis == 1 ? 1.0f : 0.0f ),
                                        oPoint.z + ( nAxis == 2 ? 1.0f : 0.0f ) );

                anAxis[ nAxis ] = Dot( Sub( TextureSpace( oShape, nTriangle, oStep ), oTexture ), oAxis );
            }
            oSceneAxis = Vec3<float>( anAxis[ 0 ], anAxis[ 1 ], anAxis[ 2 ] );
            oAt = oTexture;
            if ( Magnitude( oSceneAxis ) == 0.0f )
                return oNormal;
            Normalize( oSceneAxis );
        }
        return PrintedTilt<float>( oAt, oAxis, oSceneAxis, oMaterial.anSettings[ 0 ], nBead, oNormal );
    }

        // A printed material lit (CPrintedMaterial::GetColor with a light):
        // its parts' light under the tilted normal.
    __device__ __noinline__ C3 PrintedLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight,
                                             const V3 &oToLight, const V3 &oPoint, const V3 &oNormal, bool bGather = false )
    {
        V3 oTilted = PrintedNormal( oMaterial, oShape, nTriangle, oPoint, oNormal );
        C3 oSum = Color<float>( 0.0f, 0.0f, 0.0f );

        for ( int nPart = 0; nPart < oMaterial.nBases; nPart++ )
        {
            const GMaterial &oPart = params.pMaterials[ oMaterial.nFirstBase + nPart ];
            float            nInfluence = Influence( oPart, oShape, nTriangle, oPoint );

            if ( nInfluence == 0.0f )
                continue;
            oSum = Add( oSum, Scale( MaterialLight( oPart, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oTilted, bGather ), nInfluence ) );
        }
        return oSum;
    }

        // Its albedo (CPrintedMaterial::AlbedoAt): its matte part's.
    __device__ __noinline__ C3 PrintedAlbedo( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        C3 oSum = Color<float>( 0.0f, 0.0f, 0.0f );

        for ( int nPart = 0; nPart < oMaterial.nBases; nPart++ )
        {
            const GMaterial &oPart = params.pMaterials[ oMaterial.nFirstBase + nPart ];

            if ( IsMaterial( oPart.nKind, MATERIAL_DIFFUSE ) )
                oSum = Add( oSum, Scale( ColorOf( oPart, oShape, nTriangle, oPoint ), Influence( oPart, oShape, nTriangle, oPoint ) ) );
        }
        return oSum;
    }

        // A color setting at a point: its own, or its texture's there, scaled
        // and moved (CMaterial::ColorAt with a color map).
    __device__ C3 SettingColor( const GColorSetting &oSetting, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( oSetting.nTexture < 0 )
            return LoadC( oSetting.anColor );

        C3 oColor = TextureColor( params.pTextures[ oSetting.nTexture ], oShape, nTriangle, TextureSpace( oShape, nTriangle, oPoint ), oPoint );

        if ( oSetting.nScale == 1.0f && oSetting.nOffset == 0.0f )
            return oColor;
        return Color<float>( oSetting.nOffset + ( oSetting.nScale * oColor.r ), oSetting.nOffset + ( oSetting.nScale * oColor.g ),
                             oSetting.nOffset + ( oSetting.nScale * oColor.b ) );
    }

        // What a ray from a point on a shape leaves out besides the shape's
        // near surface: for a strand that light goes through (hair), the
        // piece it starts on, so the any-hit program knows the ray's own
        // strand (see __anyhit__curve); else the mesh's triangle.
    __device__ __forceinline__ int DenyFrom( const GShape &oShape, int nTriangle )
    {
        if ( IsShape( oShape.nKind, SHAPE_LOCAL ) && IsLocal( oShape.nLocalKind, LOCAL_CURVES ) && oShape.nCurveSegment >= 0 &&
             oShape.anLocal[ 1 ] != 0.0f )
            return oShape.nCurveSegment;
        return nTriangle;
    }

        // Hair (1.8; CHairMaterial). The frame a hair is shaded in
        // (CHairMaterial::Frame): along the strand, across it, and toward
        // the viewer square to it; the viewer's direction in it; and where
        // across the strand the ray fell, -1 to 1.
    struct SHairFrame
    {
        V3      oAlong;
        V3      oAcross;
        V3      oToward;
        float   anOut[ 3 ];
        float   nH;
    };

    __device__ __noinline__ void HairFrameAt( const GShape &oShape, const V3 &oEye, const V3 &oPoint, const V3 &oNormal, SHairFrame &oFrame )
    {
        V3    oOut = Normalized( Sub( oEye, oPoint ) );
        V3    oAlong;
        V3    oCenter = oPoint;
        float nRadius = 0.0f;
        bool  bStrand = IsShape( oShape.nKind, SHAPE_LOCAL ) && IsLocal( oShape.nLocalKind, LOCAL_CURVES ) && oShape.nCurveSegment >= 0;

        if ( bStrand )
        {
                // The strand's axis where the ray met it (CCurves::AxisAt).
            float        anPiece[ 16 ];
            float        anAt[ 3 ];
            float        anOn[ 4 ];
            float        anSlope[ 4 ];
            float        anTangent[ 3 ];
            float        anOutward[ 3 ];

            CurvePiece( CurveOf( oShape ), oShape.nCurveSegment, anPiece );
            ToLocal<float>( oPoint, Load3( oShape.anCenter ), oShape.anAxes, anAt );
            CurveFrame<float>( anPiece, oShape.nCurveAt, anAt, (const float *)NULL, false, anTangent, anOutward );
            CurvePoint<float>( anPiece, oShape.nCurveAt, anOn, anSlope );
            oAlong = FromLocalDirection<float>( oShape.anAxes, anTangent );
            oCenter = Add( Load3( oShape.anCenter ), FromLocalDirection<float>( oShape.anAxes, anOn ) );
            nRadius = anOn[ 3 ];
        }
        else
        {
                // Not a strand: the surface is taken to be combed hair lying
                // along it, turned toward the scene's up where it can be.
            V3 oUp = Normalized( oNormal );
            V3 oAxis = ( fabsf( oUp.y ) > 0.9f ) ? Vec3<float>( 1.0f, 0.0f, 0.0f ) : Vec3<float>( 0.0f, 1.0f, 0.0f );

            oAlong = Sub( oAxis, Scale( oUp, Dot( oAxis, oUp ) ) );
        }
        oAlong = Normalized( oAlong );

            // Toward the viewer, square to the hair.
        V3 oToward = Sub( oOut, Scale( oAlong, Dot( oOut, oAlong ) ) );

        if ( ! ( Magnitude( oToward ) > 1e-9f ) )
        {
                // Seen end on: any direction square to the hair.
            V3 oAny = ( fabsf( oAlong.x ) < 0.9f ) ? Vec3<float>( 1.0f, 0.0f, 0.0f ) : Vec3<float>( 0.0f, 1.0f, 0.0f );

            oToward = Sub( oAny, Scale( oAlong, Dot( oAny, oAlong ) ) );
        }
        oToward = Normalized( oToward );

        V3 oAcross = Normalized( Cross( oToward, oAlong ) );

            // Where across it: off the strand's axis, or (a combed surface)
            // the place the ray's sample chose, kept on the shape's copy.
        float nH = oShape.nHairAcross;

        if ( bStrand && nRadius > 0.0f )
            nH = Dot( Sub( oPoint, oCenter ), oAcross ) / nRadius;
        else if ( bStrand )
            nH = 0.0f;
        oFrame.nH = fminf( 1.0f, fmaxf( -1.0f, nH ) );
        oFrame.oAlong = oAlong;
        oFrame.oAcross = oAcross;
        oFrame.oToward = oToward;
        oFrame.anOut[ 0 ] = Dot( oOut, oAlong );
        oFrame.anOut[ 1 ] = Dot( oOut, oAcross );
        oFrame.anOut[ 2 ] = Dot( oOut, oToward );
    }

        // The pigment's absorption at a point (CHairMaterial::Absorption),
        // from the hair's color or its melanin.
    __device__ void HairAbsorption( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint, float nBetaN, float anSigmaA[ 3 ] )
    {
        if ( oMaterial.anSettings[ HAIR_COLORED ] != 0.0f )
        {
            C3    oColor = ColorOf( oMaterial, oShape, nTriangle, oPoint );
            float anColor[ 3 ] = { oColor.r, oColor.g, oColor.b };

            HairAbsorptionForColor<float>( anColor, nBetaN, anSigmaA );
            return;
        }
        HairAbsorptionForMelanin<float>( ScalarAt( params.pScalars[ oMaterial.nFirstScalar + SCALAR_HAIR_MELANIN ], oShape, nTriangle, oPoint ),
                                         ScalarAt( params.pScalars[ oMaterial.nFirstScalar + SCALAR_HAIR_PHEOMELANIN ], oShape, nTriangle, oPoint ),
                                         anSigmaA );
    }

        // The color a thick head of the hair has (CHairMaterial::AlbedoAt).
    __device__ __noinline__ C3 HairAlbedo( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( oMaterial.anSettings[ HAIR_COLORED ] != 0.0f )
            return ColorOf( oMaterial, oShape, nTriangle, oPoint );

        float anSigmaA[ 3 ];
        float anColor[ 3 ];

        HairAbsorptionForMelanin<float>( ScalarAt( params.pScalars[ oMaterial.nFirstScalar + SCALAR_HAIR_MELANIN ], oShape, nTriangle, oPoint ),
                                         ScalarAt( params.pScalars[ oMaterial.nFirstScalar + SCALAR_HAIR_PHEOMELANIN ], oShape, nTriangle, oPoint ),
                                         anSigmaA );
        HairColorForAbsorption<float>( anSigmaA, ScalarAt( params.pScalars[ oMaterial.nFirstScalar + SCALAR_HAIR_AROUND ], oShape, nTriangle, oPoint ),
                                       anColor );
        return Color<float>( anColor[ 0 ], anColor[ 1 ], anColor[ 2 ] );
    }

        // Chiang's hair at a point, ready to scatter (the CPU's HairSetup).
    __device__ __noinline__ void HairAt( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint, float nH, THair<float> &oHair )
    {
        float nBetaN = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + SCALAR_HAIR_AROUND ], oShape, nTriangle, oPoint );
        float anSigmaA[ 3 ];

        HairAbsorption( oMaterial, oShape, nTriangle, oPoint, nBetaN, anSigmaA );
        HairSetup<float>( oHair, nH, oMaterial.anSettings[ HAIR_INDEX ], anSigmaA,
                          ScalarAt( params.pScalars[ oMaterial.nFirstScalar + SCALAR_HAIR_ROUGHNESS ], oShape, nTriangle, oPoint ), nBetaN,
                          oMaterial.anSettings[ HAIR_TILT ] );
    }

        // The cheap model (Kajiya and Kay): what a light of color 1 along
        // anIn adds (CHairMaterial::Lit's first half).
    __device__ __noinline__ C3 HairDrawn( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint, const SHairFrame &oFrame,
                                          const float anIn[ 3 ] )
    {
        C3    oColor = HairAlbedo( oMaterial, oShape, nTriangle, oPoint );
        C3    oHighlight = SettingColor( params.pColorSettings[ oMaterial.nFirstColorSetting ], oShape, nTriangle, oPoint );
        float nSinIn = sqrtf( fmaxf( 0.0f, 1.0f - ( anIn[ 0 ] * anIn[ 0 ] ) ) );
        float nSinOut = sqrtf( fmaxf( 0.0f, 1.0f - ( oFrame.anOut[ 0 ] * oFrame.anOut[ 0 ] ) ) );
        float nMirror = ( nSinIn * nSinOut ) - ( anIn[ 0 ] * oFrame.anOut[ 0 ] );
        float nGlint = ( nMirror > 0.0f ) ? powf( nMirror, oMaterial.anSettings[ HAIR_SHININESS ] ) * nSinIn : 0.0f;

        return Color<float>( ( oColor.r * nSinIn / Pi<float>() ) + ( oHighlight.r * nGlint ), ( oColor.g * nSinIn / Pi<float>() ) + ( oHighlight.g * nGlint ),
                             ( oColor.b * nSinIn / Pi<float>() ) + ( oHighlight.b * nGlint ) );
    }

        // Hair lit along oToLight (CHairMaterial::GetColor with a light): a
        // light's color is what it adds to a matte white surface facing it,
        // so pi times the scattering function and the cosine.
    __device__ __noinline__ C3 HairLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight,
                                          const V3 &oToLight, const V3 &oPoint, const V3 &oNormal )
    {
        if ( IsBlack( oLight ) )
            return Color<float>( 0.0f, 0.0f, 0.0f );

        SHairFrame oFrame;
        V3         oIn = Normalized( oToLight );

        HairFrameAt( oShape, oEye, oPoint, oNormal, oFrame );

        float anIn[ 3 ] = { Dot( oIn, oFrame.oAlong ), Dot( oIn, oFrame.oAcross ), Dot( oIn, oFrame.oToward ) };

        if ( oMaterial.anSettings[ HAIR_MODEL ] != 0.0f )
            return Mul( oLight, HairDrawn( oMaterial, oShape, nTriangle, oPoint, oFrame, anIn ) );

        THair<float> oHair;
        float        anLit[ 3 ];

        HairAt( oMaterial, oShape, nTriangle, oPoint, oFrame.nH, oHair );
        HairScatter<float>( oHair, oFrame.anOut, anIn, anLit );
        return Color<float>( oLight.r * anLit[ 0 ] * Pi<float>(), oLight.g * anLit[ 1 ] * Pi<float>(), oLight.b * anLit[ 2 ] * Pi<float>() );
    }

        // A mirror's or glass's roughness at a point: its constant, or the
        // texture driving it (2026-alpha-0.38.4.21).
    __device__ __noinline__ float MaterialRoughness( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( oMaterial.nRoughnessScalar < 0 )
            return oMaterial.nRoughness;
        return ScalarAt( params.pScalars[ oMaterial.nRoughnessScalar ], oShape, nTriangle, oPoint );
    }

        // Glass's index of refraction at a point: its constant, or the
        // texture driving it (2026-alpha-0.38.4.21).
    __device__ __noinline__ float MaterialIndex( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( oMaterial.nIndexScalar < 0 )
            return oMaterial.nIndex;
        return ScalarAt( params.pScalars[ oMaterial.nIndexScalar ], oShape, nTriangle, oPoint );
    }

        // A layered material's settings at a point (CLayeredMaterial::Settings).
    __device__ __noinline__ TLayerAt<float> LayerSettings( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        TLayerAt<float> oAt;
        bool            bCoat = ( oMaterial.nLayers & 1 ) != 0;
        bool            bFilm = ( oMaterial.nLayers & 2 ) != 0;

        oAt.bCoat = bCoat ? 1 : 0;
        oAt.bFilm = bFilm ? 1 : 0;
        oAt.nTopWeight = 0.0f;
        oAt.nCoatIOR = 1.0f;
        oAt.nRoughness = 0.0f;
        oAt.nFilmWeight = 0.0f;
        oAt.nThickness = 0.0f;
        oAt.nFilmIOR = 1.0f;
        oAt.nOver = 1.0f;
        oAt.oTint = Color<float>( 1.0f, 1.0f, 1.0f );
        oAt.oSheen = Color<float>( 0.0f, 0.0f, 0.0f );
        oAt.nSheenRoughness = 0.0f;
        if ( bCoat )
        {
            float nWeight = LayerClamp01( ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 0 ], oShape, nTriangle, oPoint ) );

            oAt.nTopWeight = nWeight;
            oAt.nCoatIOR = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 1 ], oShape, nTriangle, oPoint );
            oAt.nRoughness = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 2 ], oShape, nTriangle, oPoint );
            if ( oMaterial.nLayers & 16 )
            {
                C3 oTint = SettingColor( params.pColorSettings[ oMaterial.nFirstColorSetting + 0 ], oShape, nTriangle, oPoint );

                oAt.oTint = Color<float>( ( 1.0f - nWeight ) + ( nWeight * oTint.r ), ( 1.0f - nWeight ) + ( nWeight * oTint.g ),
                                          ( 1.0f - nWeight ) + ( nWeight * oTint.b ) );
            }
        }
        if ( bFilm )
        {
            oAt.nFilmWeight = LayerClamp01( ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 3 ], oShape, nTriangle, oPoint ) );
            oAt.nThickness = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 4 ], oShape, nTriangle, oPoint );
            oAt.nFilmIOR = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 5 ], oShape, nTriangle, oPoint );
            oAt.nOver = bCoat ? oAt.nCoatIOR : ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 6 ], oShape, nTriangle, oPoint );
            if ( ! bCoat )
                oAt.nTopWeight = oAt.nFilmWeight;
        }
        if ( oMaterial.nLayers & 4 )
        {
            oAt.oSheen = SettingColor( params.pColorSettings[ oMaterial.nFirstColorSetting + 1 ], oShape, nTriangle, oPoint );
            oAt.nSheenRoughness = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 7 ], oShape, nTriangle, oPoint );
        }
        return oAt;
    }

        // A layered material lit (CLayeredMaterial::GetColor with a light):
        // its base materials' light, through the layers, with the sheen and
        // the top's highlight.
    __device__ __noinline__ C3 LayeredLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight, const V3 &oToLight,
                                const V3 &oPoint, const V3 &oNormal, bool bGather = false )
    {
        if ( IsBlack( oLight ) )
            return Color<float>( 0.0f, 0.0f, 0.0f );

        C3 oBase = Color<float>( 0.0f, 0.0f, 0.0f );

        for ( int nBase = 0; nBase < oMaterial.nBases; nBase++ )
        {
            const GMaterial &oPart = params.pMaterials[ oMaterial.nFirstBase + nBase ];

            if ( Influence( oPart, oShape, nTriangle, oPoint ) == 0.0f )
                continue;
            oBase = Add( oBase, Scale( MaterialLight( oPart, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal, bGather ), Influence( oPart, oShape, nTriangle, oPoint ) ) );
        }
        return LayerLit<float, float>( LayerSettings( oMaterial, oShape, nTriangle, oPoint ), oBase, oLight, oEye, oToLight, oPoint, oNormal,
                                       ( oMaterial.nLayers & 4 ) != 0, ( oMaterial.nLayers & 8 ) != 0, bGather, params.pFilmWavelengths,
                                       params.pFilmWeights, params.pSheenTable, [] ( const V3 &, const V3 & ) { return 1.0f; } );
    }

        // What the shape's materials send back of a light along oToLight at
        // oPoint, seen from oEye.
        // (bGather: for a ray gathering bounced light, only its matte
        // materials: CObjects::PointLightShade.)
        // (bGlow: the light is a glowing object's, which hair finds along
        // rays of its own: CMaterial::LitByGlows.)
    __device__ C3 Lit( const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight, const V3 &oToLight, const V3 &oPoint, const V3 &oNormal,
                       bool bGather = false, bool bGlow = false )
    {
        C3           oSum = Color<float>( 0.0f, 0.0f, 0.0f );
        GMaterialSet oSet = SetOf( oShape, nTriangle );

        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f || ( bGather && ! LitBySky( oMaterial ) ) )
                continue;
            V3 oMaterialNormal = oNormal;

            if ( IsMaterial( oMaterial.nKind, MATERIAL_DIFFUSE ) )
            {
                oSum = Add( oSum, Scale( DiffuseLit<float>( oEye, oLight, oToLight, oPoint, oMaterialNormal, ColorOf( oMaterial, oShape, nTriangle, oPoint ) ),
                                         Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
            }
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_SPECULAR ) && ! IsBlack( oLight ) )
            {
                V3    oH;
                V3    oView;
                float nVDotH;
                float nNDotL;
                float nRs;

                if ( ! Highlight<float>( oEye, oToLight, oPoint, oMaterialNormal, oMaterial.nPower, oMaterial.nIndex, oH, nVDotH, oView, nNDotL,
                                         nRs ) )
                    continue;
                oSum = Add( oSum, Scale( Mul( Scale( oLight, nNDotL * nRs ), ColorOf( oMaterial, oShape, nTriangle, oPoint ) ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
            }
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_PBR ) )
                oSum = Add( oSum, Scale( PbrLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oMaterialNormal, bGather ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_LAYERED ) )
                oSum = Add( oSum, Scale( LayeredLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal, bGather ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_REGOLITH ) )
                oSum = Add( oSum, Scale( RegolithLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) )
                oSum = Add( oSum, Scale( PrintedLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal, bGather ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_HAIR ) && ! bGlow )
                oSum = Add( oSum, Scale( HairLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
        }
        return oSum;
    }

        // The shape's materials lit, or (a subsurface probe's point) white
        // matte (RaySubsurface::White).
    __device__ C3 LitOrWhite( bool bWhite, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight, const V3 &oToLight, const V3 &oPoint,
                              const V3 &oNormal, bool bGather = false, bool bGlow = false )
    {
        if ( ! bWhite )
            return Lit( oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal, bGather, bGlow );

        V3 oWhiteNormal = oNormal;

        return DiffuseLit<float>( oEye, oLight, oToLight, oPoint, oWhiteNormal, Color<float>( 1.0f, 1.0f, 1.0f ) );
    }

        // Whether a material is lit by lights at all, and by the sky (and
        // bounced light: LitBySky), and its albedo for the path's roulette.
    __device__ __noinline__ bool LayeredIsLit( const GMaterial &oMaterial )
    {
        if ( oMaterial.nLayers & 4 )
            return true;
        if ( ( oMaterial.nLayers & 8 ) && ( oMaterial.nLayers & 3 ) )
            return true;
        for ( int nBase = 0; nBase < oMaterial.nBases; nBase++ )
        {
            int nKind = params.pMaterials[ oMaterial.nFirstBase + nBase ].nKind;

            if ( IsMaterial( nKind, MATERIAL_DIFFUSE ) || IsMaterial( nKind, MATERIAL_SPECULAR ) || IsMaterial( nKind, MATERIAL_PBR ) )
                return true;
        }
        return false;
    }

    __device__ bool IsLit( const GMaterial &oMaterial )
    {
        if ( IsMaterial( oMaterial.nKind, MATERIAL_DIFFUSE ) || IsMaterial( oMaterial.nKind, MATERIAL_SPECULAR ) || IsMaterial( oMaterial.nKind, MATERIAL_PBR ) ||
             IsMaterial( oMaterial.nKind, MATERIAL_REGOLITH ) || IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) || IsMaterial( oMaterial.nKind, MATERIAL_HAIR ) )
            return true;
        return ( IsMaterial( oMaterial.nKind, MATERIAL_LAYERED ) ) && LayeredIsLit( oMaterial );
    }

    __device__ bool LitBySky( const GMaterial &oMaterial )
    {
        return IsMaterial( oMaterial.nKind, MATERIAL_DIFFUSE ) || IsMaterial( oMaterial.nKind, MATERIAL_PBR ) || IsMaterial( oMaterial.nKind, MATERIAL_REGOLITH ) ||
               IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) ||
               ( IsMaterial( oMaterial.nKind, MATERIAL_LAYERED ) && ( oMaterial.nLayers & 32 ) );
    }

    __device__ __noinline__ C3 LayeredAlbedo( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        C3 oSum = Color<float>( 0.0f, 0.0f, 0.0f );

        for ( int nBase = 0; nBase < oMaterial.nBases; nBase++ )
        {
            const GMaterial &oPart = params.pMaterials[ oMaterial.nFirstBase + nBase ];

            if ( IsMaterial( oPart.nKind, MATERIAL_DIFFUSE ) || IsMaterial( oPart.nKind, MATERIAL_PBR ) )
                oSum = Add( oSum, Scale( ColorOf( oPart, oShape, nTriangle, oPoint ), Influence( oPart, oShape, nTriangle, oPoint ) ) );
        }
        return oSum;
    }

    __device__ C3 AlbedoOf( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( IsMaterial( oMaterial.nKind, MATERIAL_LAYERED ) )
            return LayeredAlbedo( oMaterial, oShape, nTriangle, oPoint );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) )
            return PrintedAlbedo( oMaterial, oShape, nTriangle, oPoint );
        return ColorOf( oMaterial, oShape, nTriangle, oPoint );
    }

        // A sky-lit or bounce-lit material's light (its GetColor with a light).
    __device__ C3 SkyLight( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oEye, const C3 &oLight, const V3 &oToLight,
                            const V3 &oPoint, const V3 &oNormal, bool bGather = false )
    {
        V3 oMaterialNormal = oNormal;

        if ( IsMaterial( oMaterial.nKind, MATERIAL_DIFFUSE ) )
            return DiffuseLit<float>( oEye, oLight, oToLight, oPoint, oMaterialNormal, ColorOf( oMaterial, oShape, nTriangle, oPoint ) );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_PBR ) )
            return PbrLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oMaterialNormal, bGather );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_REGOLITH ) )
            return RegolithLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oMaterialNormal );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) )
            return PrintedLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal, bGather );
        return LayeredLight( oMaterial, oShape, nTriangle, oEye, oLight, oToLight, oPoint, oNormal, bGather );
    }

        // Whether any of its materials a light shades (LitFromAny, loosely:
        // it only spares shadow rays that would add nothing).
    __device__ bool HasLit( const GShape &oShape, int nTriangle )
    {
        GMaterialSet oSet = SetOf( oShape, nTriangle );

        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( ( oMaterial.nInfluenceScalar >= 0 || oMaterial.nInfluence != 0.0f ) && IsLit( oMaterial ) )
                return true;
        }
        return false;
    }

        // A round tube's middle line, for SweepAim.
    struct SSpine
    {
        const float *pnPoints;

        __device__ V3 operator()( int nPoint ) const { return Load3( pnPoints + ( 3 * nPoint ) ); }
    };

        // A direction toward a glowing shape (CObjects::AimAt, CMesh::AimAt,
        // CSweep::AimAt).
    __device__ bool AimAt( const GShape &oShape, const V3 &oFrom, float nU, float nV, V3 &oDirection, float &nWeight, float &nReach )
    {
        if ( oShape.nFirstSpine >= 0 )
        {
            SSpine oSpine = { params.pSpines + ( 3 * oShape.nFirstSpine ) };

            return SweepAim<float>( oSpine, oShape.nSpinePoints, oShape.nSweepRadius, oShape.nSweepSegments, oFrom, nU, nV, oDirection, nWeight,
                                    nReach );
        }
        V3 oMinimum = Load3( oShape.anMinimum );
        V3 oMaximum = Load3( oShape.anMaximum );
        V3 oCenter = Scale( Add( oMinimum, oMaximum ), 0.5f );
        float nRadius = Magnitude( Sub( oMaximum, oMinimum ) ) * 0.5f;

        if ( ! IsShape( oShape.nKind, SHAPE_MESH ) )
        {
            AimAtBall<float>( oFrom, oCenter, nRadius, nU, nV, oDirection, nWeight, nReach );
            return true;
        }
        if ( oShape.nTriangles == 0 )
            return false;
        if ( nU < 0.5f )
        {
            AimAtBall<float>( oFrom, oCenter, nRadius, nU * 2.0f, nV, oDirection, nWeight, nReach );
            nWeight = 1.0f;
            return true;
        }

            // A point spread evenly over the faces by area.
        const float *pnSums = params.pAreaSums + oShape.nFirstTriangle;
        float        nTotal = pnSums[ oShape.nTriangles - 1 ];

        if ( ! ( nTotal > 0.0f ) )
            return false;

        float nPick = ( ( nU * 2.0f ) - 1.0f ) * nTotal;
        int   nLow = 0;
        int   nHigh = oShape.nTriangles;

            // upper_bound: the first sum past the pick.
        while ( nLow < nHigh )
        {
            int nMiddle = ( nLow + nHigh ) / 2;

            if ( pnSums[ nMiddle ] <= nPick )
                nLow = nMiddle + 1;
            else
                nHigh = nMiddle;
        }

        int   nFace = ( nLow >= oShape.nTriangles ) ? oShape.nTriangles - 1 : nLow;
        float nBefore = ( nFace > 0 ) ? pnSums[ nFace - 1 ] : 0.0f;
        float nArea = pnSums[ nFace ] - nBefore;
        float nS = ( nArea > 0.0f ) ? ( nPick - nBefore ) / nArea : 0.5f;

        nS = ( nS < 0.0f ) ? 0.0f : ( ( nS > 1.0f ) ? 1.0f : nS );

        float        nRoot = sqrtf( nS );
        const int   *pnCorners = params.pTriangles + (size_t)( oShape.nFirstTriangle + nFace ) * 3;
        V3           oPoint = Add( Add( Scale( PointAt( pnCorners[ 0 ] ), 1.0f - nRoot ), Scale( PointAt( pnCorners[ 1 ] ), nRoot * ( 1.0f - nV ) ) ),
                                   Scale( PointAt( pnCorners[ 2 ] ), nRoot * nV ) );
        V3           oTo = Sub( oPoint, oFrom );
        float        nDistance = Magnitude( oTo );

        if ( ! ( nDistance > 1e-6f * ( 1.0f + Magnitude( oFrom ) ) ) )
            return false;
        oDirection = Scale( oTo, 1.0f / nDistance );
        nReach = ( nDistance * 1.0001f ) + 1e-6f;
        nWeight = -nDistance;
        return true;
    }

        // The solid angle a direction AimAt picked stands for, once its ray
        // met the shape at oHit (CMesh::AimWeight: both ways of aiming,
        // weighed together).
    __device__ float AimWeight( const GShape &oShape, int nTriangle, const V3 &oFrom, const V3 &oDirection, const V3 &oHit, float nWeight )
    {
        if ( ! IsShape( oShape.nKind, SHAPE_MESH ) || oShape.nFirstSpine >= 0 )
            return nWeight;

        float nDistance = Magnitude( Sub( oHit, oFrom ) );

        if ( nTriangle < 0 || ! ( nDistance > 0.0f ) )
            return 0.0f;
        if ( nWeight < 0.0f && nDistance < ( -nWeight ) * ( 1.0f - 1e-4f ) - 1e-6f )
            return 0.0f;

        V3    oMinimum = Load3( oShape.anMinimum );
        V3    oMaximum = Load3( oShape.anMaximum );
        V3    oCenter = Scale( Add( oMinimum, oMaximum ), 0.5f );
        float nRadius = Magnitude( Sub( oMaximum, oMinimum ) ) * 0.5f;
        float nCone = BallDensity<float>( oFrom, oCenter, nRadius, oDirection );
        float nCosAt = fabsf( Dot( Load3( params.pFaceNormals + (size_t)nTriangle * 3 ), oDirection ) );
        float nTotal = params.pAreaSums[ oShape.nFirstTriangle + oShape.nTriangles - 1 ];

        if ( ! ( nCosAt > 1e-12f ) )
            return ( nCone > 0.0f ) ? 2.0f / nCone : 0.0f;

        float nArea = ( nDistance * nDistance ) / ( nTotal * nCosAt );
        float nChance = ( 0.5f * nCone ) + ( 0.5f * nArea );

        return ( nChance > 0.0f ) ? 1.0f / nChance : 0.0f;
    }

    __device__ __forceinline__ void SamplePointF( const SSampleState &oSample, int nDepth, uint64_t nPurpose, float &nU, float &nV )
    {
        double dU;
        double dV;

        SamplePoint( oSample, nDepth, nPurpose, dU, dV );
        nU = (float)dU;
        nV = (float)dV;
    }

        // A haze's textured density at a point in scene space
        // (CScalarMap::At, with no object).
    struct SHazeDensity
    {
        const GScalar  *pDensity;

        __device__ float operator()( const V3 &oAt ) const
        {
            GShape oNone;

            memset( &oNone, 0, sizeof( oNone ) );
            oNone.nTriangleSets = -1;
            return ScalarAt( *pDensity, oNone, -1, oAt );
        }
    };

    constexpr float RAY_FAR_AWAY_F = 1.0e6f;

        // How much of a light's light gets from it to oPoint through the
        // haze (CScene::LightThrough); oToLight is as long as the way there.
        // What is left of light that crossed glass whose absorption a texture
        // drives, from where the ray went in (TRANSMIT_STEP before it
        // started) to oPoint: Beer-Lambert a step at a time, each read at a
        // point the ray's sample shifts within it
        // (CTransparentMaterial::VolumeTransmittance, 2026-alpha-0.38.4.21).
    __device__ __noinline__ C3 VolumeThrough( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const SPending &oRay, int nDepth,
                                              const V3 &oPoint )
    {
        V3    oInside = Sub( oPoint, oRay.oOrigin );
        float nLength = Magnitude( oInside ) + TRANSMIT_STEP;
        V3    oDirection = Normalized( oInside );
        V3    oFrom = Sub( oRay.oOrigin, Scale( oDirection, TRANSMIT_STEP ) );
        float nJitter;
        float nUnused;

        SamplePointF( oRay.oSample, nDepth, PURPOSE_VOLUME, nJitter, nUnused );

        int nSteps = (int)ceilf( nLength / oMaterial.nVolumeStep );

        if ( nSteps < 1 )
            nSteps = 1;
        if ( nSteps > 100000 )
            nSteps = 100000;

        float nStep = nLength / (float)nSteps;
        float anDepth[ 3 ] = { 0.0f, 0.0f, 0.0f };

        for ( int nIndex = 0; nIndex < nSteps; nIndex++ )
        {
            V3    oAt = Add( oFrom, Scale( oDirection, ( (float)nIndex + nJitter ) * nStep ) );
            C3    oLeft = SettingColor( params.pColorSettings[ oMaterial.nVolumeColor ], oShape, nTriangle, oAt );
            float nDistance = ScalarAt( params.pScalars[ oMaterial.nVolumeDistanceScalar ], oShape, nTriangle, oAt );
            float anLeft[ 3 ] = { oLeft.r, oLeft.g, oLeft.b };

            if ( ! ( nDistance > 0.0f ) )
                continue;
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                anDepth[ nChannel ] -= logf( fminf( 1.0f, fmaxf( 1.0e-9f, anLeft[ nChannel ] ) ) ) * nStep / nDistance;
        }
        return Color<float>( expf( -anDepth[ 0 ] ), expf( -anDepth[ 1 ] ), expf( -anDepth[ 2 ] ) );
    }

        // A light's color reaching oPoint along oToLight (CLight::ShadeAt): a
        // spot's beam, its fall with distance, the slide it shines through
        // (read from its middle, oToMiddle away) and a mapped strength there.
    __device__ __noinline__ C3 LightShade( const GLight &oLight, const V3 &oPoint, const V3 &oToLight, const V3 &oToMiddle )
    {
        C3 oShade = LoadC( oLight.anColor );

        if ( IsLight( oLight.nKind, LIGHT_SPOT ) )
            oShade = Scale( oShade, ProfileFactor<float>( SpotCos<float>( Load3( oLight.anDirection ), oToLight ), oLight.nAngle, oLight.nFalloff,
                                                          oLight.nProfile, oLight.nExponent, oLight.nSpread, oLight.nHotspot, oLight.nRim,
                                                          params.pProfileTables + oLight.nFirstTable, oLight.nTable ) );
        oShade = Scale( oShade, Fade<float>( oLight.nAttenuation, oLight.nDistance, Magnitude( oToLight ) ) );
        if ( IsBlack( oShade ) )
            return oShade;
        if ( oLight.nFilter >= 0 )
        {
            GShape oSlide;
            V3     oAt;
            float  nU;
            float  nV;

            memset( &oSlide, 0, sizeof( oSlide ) );
            oSlide.nKind = SHAPE_LIGHT_FILTER;
            oSlide.nFirstColor = -1;
            oSlide.nFirstFace = -1;
            LightFilterPoint<float>( oLight.nFilterKind, oLight.nFilterSize, Load3( oLight.anDirection ), oLight.nAngle, oPoint, oToMiddle, oAt,
                                     nU, nV );
            oSlide.anCenter[ 0 ] = nU;
            oSlide.anCenter[ 1 ] = nV;
            oShade = Mul( oShade, TextureColor( params.pTextures[ oLight.nFilter ], oSlide, -1, oAt, oAt ) );
        }
        if ( oLight.nTintSetting >= 0 || oLight.nIntensityScalar >= 0 )
        {
                // Read at the lit point in the scene (CMapPoint::InSpace).
            GShape oSpace;

            memset( &oSpace, 0, sizeof( oSpace ) );
            oSpace.nKind = SHAPE_LIGHT_FILTER + 1;
            oSpace.nFirstColor = -1;
            oSpace.nFirstFace = -1;
            if ( oLight.nTintSetting >= 0 )
                oShade = Mul( oShade, SettingColor( params.pColorSettings[ oLight.nTintSetting ], oSpace, -1, oPoint ) );
            if ( oLight.nIntensityScalar >= 0 )
                oShade = Scale( oShade, ScalarAt( params.pScalars[ oLight.nIntensityScalar ], oSpace, -1, oPoint ) );
        }
        return oShade;
    }

        // From a point to a light's middle: its position, or far back along
        // the sun's direction (CLight::ToLight).
    __device__ V3 ToMiddle( const GLight &oLight, const V3 &oPoint )
    {
        if ( IsLight( oLight.nKind, LIGHT_SUN ) )
            return Scale( Normalized( Load3( oLight.anDirection ) ), -SUN_DISTANCE );
        return Sub( Load3( oLight.anPosition ), oPoint );
    }

    __device__ float LightThrough( const V3 &oPoint, const V3 &oToLight )
    {
        if ( params.nHazes == 0 )
            return 1.0f;

        float nDistance = Magnitude( oToLight );
        float nThrough = 1.0f;

        if ( ! ( nDistance > 0.0f ) )
            return 1.0f;

        V3 oPath = Scale( oToLight, 1.0f / nDistance );

        for ( int nHaze = 0; nHaze < params.nHazes; nHaze++ )
        {
            const GHaze &oHaze = params.pHazes[ nHaze ];

                // Sunlight in haze that is the same everywhere isn't dimmed
                // (Haze.h).
            if ( nDistance >= RAY_FAR_AWAY_F * 0.5f && oHaze.oHaze.nHeightFalloff <= 0.0f && ! oHaze.oHaze.bBounded )
                continue;

            SHazeDensity oMap = { &oHaze.oDensity };

            nThrough *= HazeTransmittance<float>( oHaze.oHaze, oPoint, oPath, nDistance, 0.5f, oMap );
        }
        return nThrough;
    }

        // What the haze does to what a ray sees nDistance along it
        // (CScene::ThroughAir): the seen color becomes it times nThrough,
        // plus oAdd. The scene's haze first, then its volumes, farthest
        // first.
    __device__ void ThroughAir( const SPending &oRay, int nDepth, float nDistance, C3 &oAdd, float &nThrough )
    {
        oAdd = Color<float>( 0.0f, 0.0f, 0.0f );
        nThrough = 1.0f;

        float nLength = Magnitude( oRay.oDirection );

        if ( params.nHazes == 0 || ! ( nLength > 0.0f ) )
            return;

        V3    oDirection = Scale( oRay.oDirection, 1.0f / nLength );
        float nJitter = 0.5f;
        bool  bMarched = false;

        for ( int nHaze = 0; nHaze < params.nHazes; nHaze++ )
            bMarched = bMarched || HazeIsMarched<float>( params.pHazes[ nHaze ].oHaze );
        if ( bMarched )
        {
            float nOther;

            SamplePointF( oRay.oSample, nDepth, PURPOSE_HAZE + 0xFFFFFFULL, nJitter, nOther );
        }
            // (A ray gathering bounced light reads it halfway: CScene::
            // ThroughAir's own.)
        if ( oRay.bGather )
            nJitter = 0.5f;

            // The volumes the ray crosses, by where it enters them, farthest
            // first (ties by their order).
        int   anOrder[ HAZES ];
        float anStart[ HAZES ];
        int   nCrossed = 0;

        for ( int nHaze = params.bHaze ? 1 : 0; nHaze < params.nHazes; nHaze++ )
        {
            float nStart;
            float nEnd;

            if ( ! HazeClip<float>( params.pHazes[ nHaze ].oHaze, oRay.oOrigin, oDirection, nDistance, nStart, nEnd ) )
                continue;

            int nAt = nCrossed++;

            while ( nAt > 0 && anStart[ nAt - 1 ] < nStart )
            {
                anStart[ nAt ] = anStart[ nAt - 1 ];
                anOrder[ nAt ] = anOrder[ nAt - 1 ];
                nAt--;
            }
            anStart[ nAt ] = nStart;
            anOrder[ nAt ] = nHaze;
        }
        for ( int nStep = params.bHaze ? -1 : 0; nStep < nCrossed; nStep++ )
        {
            const GHaze &oHaze = params.pHazes[ ( nStep < 0 ) ? 0 : anOrder[ nStep ] ];
            SHazeDensity oMap = { &oHaze.oDensity };
            float        nPast = HazeTransmittance<float>( oHaze.oHaze, oRay.oOrigin, oDirection, nDistance, nJitter, oMap );

            oAdd = HazeThrough<float>( oHaze.oHaze, oAdd, nPast );
            nThrough *= nPast;
        }
    }

        // The light of the scene's lamps and glowing objects a haze
        // scatters toward the eye along nLength of a ray from oOrigin along
        // the unit oDirection (CScene::ScatteredAlong); nWhich is the
        // haze's number there (0 the scene's, then its volumes from 1).
    __device__ C3 ScatteredAlong( const SPending &oRay, int nDepth, const GHaze &oHaze, uint64_t nWhich, const V3 &oOrigin, const V3 &oDirection,
                                  float nLength, unsigned long long *pnCounts )
    {
        C3 oScattered = Color<float>( 0.0f, 0.0f, 0.0f );

        if ( ! ( oHaze.oHaze.nScatter > 0.0f ) || ! HazeHasDensity<float>( oHaze.oHaze ) || ! ( nLength > 0.0f ) )
            return oScattered;

            // Haze in a box scatters only along the stretch of the ray inside
            // it, and the air before it lets everything through.
        float nInside;
        float nOutside;

        if ( ! HazeClip<float>( oHaze.oHaze, oOrigin, oDirection, nLength, nInside, nOutside ) )
            return oScattered;

        SHazeDensity oMap = { &oHaze.oDensity };
        int          nSteps = oHaze.oHaze.nSteps;
        float        nScatter = oHaze.oHaze.nScatter;
        V3           oStart = Add( oOrigin, Scale( oDirection, nInside ) );
        int          nSources = params.nLights + params.nGlowing;

        nLength = nOutside - nInside;
        for ( int nSource = 0; nSource < nSources; nSource++ )
        {
            bool  bLight = nSource < params.nLights;
            float nFirstU;
            float nFirstV;
            float nFirstA;
            float nFirstB;
            V3    oCenter;
            bool  bSun = false;
            int   nGlowShape = -1;

                // One point of the unit square picks where along the ray each
                // step falls, another the point of an area light (or the
                // direction toward a glowing object) it is lit from.
            SamplePointF( oRay.oSample, nDepth, PURPOSE_HAZE + (uint64_t)nSource + ( nWhich << 48 ), nFirstU, nFirstV );
            SamplePointF( oRay.oSample, nDepth, PURPOSE_HAZE + ( (uint64_t)nSource << 24 ) + 0x10000ULL + ( nWhich << 48 ), nFirstA, nFirstB );
            if ( bLight )
            {
                const GLight &oLamp = params.pLights[ nSource ];
                V3            oToLight = ( IsLight( oLamp.nKind, LIGHT_SUN ) ) ? Scale( Normalized( Load3( oLamp.anDirection ) ), -SUN_DISTANCE ) :
                                                                          Sub( Load3( oLamp.anPosition ), oStart );

                    // Sunlight, and a lamp whose light doesn't weaken with
                    // distance, light the haze the same far along the ray.
                bSun = Magnitude( oToLight ) >= RAY_FAR_AWAY_F * 0.5f || oLamp.nAttenuation == 0;
                oCenter = Add( oStart, oToLight );
            }
            else
            {
                nGlowShape = params.pGlowing[ nSource - params.nLights ];
                if ( nGlowShape < 0 )
                    continue;

                const GShape &oGlowing = params.pShapes[ nGlowShape ];

                oCenter = Scale( Add( Load3( oGlowing.anMinimum ), Load3( oGlowing.anMaximum ) ), 0.5f );
            }

            float nThrough = 1.0f;
            float nOffset = 0.0f;
            float nNearest = 0.0f;
            float nAngleA = 0.0f;
            float nAngleB = 0.0f;

            if ( bSun )
            {
                nThrough = HazeTransmittance<float>( oHaze.oHaze, oStart, oDirection, nLength, 0.5f, oMap );
                if ( ! ( nThrough < 1.0f ) )
                    continue;
            }
            else if ( ! HazeEquiangular<float>( oStart, oDirection, oCenter, nLength, nOffset, nNearest, nAngleA, nAngleB ) )
                continue;
            for ( int nStep = 0; nStep < nSteps; nStep++ )
            {
                float nU;
                float nV;
                float nA;
                float nB;
                float nT;
                float nFactor;

                Spread<float>( nFirstU, nFirstV, nStep, nU, nV );
                Spread<float>( nFirstA, nFirstB, nStep, nA, nB );
                if ( bSun )
                {
                    nT = HazeDistanceForDepth<float>( oHaze.oHaze, oStart, oDirection, HazeSunDepth<float>( nU, nThrough ), RAY_FAR_AWAY_F, oMap );
                    if ( nT > nLength )
                        nT = nLength;
                    nFactor = nScatter * ( 1.0f - nThrough );
                }
                else
                {
                    float nChance;

                    HazeEquiangularStep<float>( nU, nOffset, nNearest, nAngleA, nAngleB, nLength, nT, nChance );

                    V3 oAt = Add( oStart, Scale( oDirection, nT ) );

                    nFactor = nScatter * HazeDensityAt<float>( oHaze.oHaze, oAt, oMap ) *
                              HazeTransmittance<float>( oHaze.oHaze, oStart, oDirection, nT, 0.5f, oMap ) / nChance;
                }
                if ( ! ( nFactor > 0.0f ) )
                    continue;

                V3   oAt = Add( oStart, Scale( oDirection, nT ) );
                V3   oToLight;
                C3   oLight;
                SHit oHit;

                if ( bLight )
                {
                    const GLight &oLamp = params.pLights[ nSource ];

                    if ( oLamp.nSamples > 0 )
                    {
                        V3 oOn;

                        if ( IsLight( oLamp.nKind, LIGHT_SUN ) )
                            oOn = SunPoint<float>( oAt, Load3( oLamp.anDirection ), oLamp.nAngle, SUN_DISTANCE, nA, nB );
                        else if ( IsLight( oLamp.nKind, LIGHT_RECTANGLE ) )
                        {
                            if ( ! RectangleLightPoint<float>( oAt, Load3( oLamp.anPosition ), Load3( oLamp.anEdge1 ), Load3( oLamp.anEdge2 ), nA, nB,
                                                               oOn ) )
                                continue;
                        }
                        else
                            oOn = SphereLightPoint<float>( oAt, Load3( oLamp.anPosition ), oLamp.nRadius, nA, nB );
                        oToLight = Sub( oOn, oAt );
                    }
                    else if ( IsLight( oLamp.nKind, LIGHT_SUN ) )
                        oToLight = Scale( Normalized( Load3( oLamp.anDirection ) ), -SUN_DISTANCE );
                    else
                        oToLight = Sub( Load3( oLamp.anPosition ), oAt );

                        // Outside a spot light's cone the haze gets nothing
                        // from it: no shadow ray.
                    float nReach = Magnitude( oToLight );
                    C3    oShade = LightShade( oLamp, oAt, oToLight, ToMiddle( oLamp, oAt ) );
                    if ( IsBlack( oShade ) || ! ( nReach > 0.0f ) )
                        continue;
                    Count( pnCounts, KIND_SHADOW_HAZE );
                    Trace( oAt, Scale( oToLight, 1.0f / nReach ), nReach, -1, -1, true, oRay.dTime, oHit );
                    if ( oHit.nShape >= 0 )
                        continue;
                    oLight = Scale( oShade, LightThrough( oAt, oToLight ) );
                }
                else
                {
                    const GShape &oGlowing = params.pShapes[ nGlowShape ];
                    V3            oAim;
                    float         nWeight;
                    float         nReach;

                    if ( ! AimAt( oGlowing, oAt, nA, nB, oAim, nWeight, nReach ) )
                        continue;
                    Count( pnCounts, KIND_SHADOW_HAZE );
                    Trace( oAt, oAim, nReach, -1, -1, false, oRay.dTime, oHit );
                    if ( oHit.nShape != nGlowShape )
                        continue;

                    V3 oHitPoint = Add( oAt, Scale( oAim, oHit.nT ) );

                    nWeight = AimWeight( oGlowing, oHit.nTriangle, oAt, oAim, oHitPoint, nWeight );
                    if ( ! ( nWeight > 0.0f ) )
                        continue;
                    oToLight = Sub( oHitPoint, oAt );
                    oLight = Scale( Scale( GlowOf( oGlowing, oHit.nTriangle, oAt, oHitPoint, oAim ), nWeight / Pi<float>() ),
                                    LightThrough( oAt, oToLight ) );
                }

                float nDistance = Magnitude( oToLight );

                if ( ! ( nDistance > 0.0f ) )
                    continue;

                    // A lamp of color c lights the haze as it would a matte
                    // white surface facing it: the haze sends on pi c times
                    // the phase function.
                float nPhase = HazePhase<float>( oHaze.oHaze, Dot( Scale( oToLight, 1.0f / nDistance ), oDirection ) );

                oScattered = Add( oScattered, Scale( oLight, nFactor * nPhase * Pi<float>() / (float)nSteps ) );
            }
        }
        return oScattered;
    }

        // A color's brightness (luminance), for weighing lights.
    __device__ float Brightness( const C3 &oColor )
    {
        return ( 0.2126f * fabsf( oColor.r ) ) + ( 0.7152f * fabsf( oColor.g ) ) + ( 0.0722f * fabsf( oColor.b ) );
    }

        // Weighted light sampling (CObjects::PickedLightShade): a few of the
        // lights and glowing objects, picked by a guess at the light each
        // gives here, each weighted by its chance (2026-alpha-0.38.4.22):
        // anPick has each one's weight (0 if not picked) in its slot.
    const int MOST_EMITTERS = 64;

        // An emitter's slot in anPick: a light's index, or a glowing
        // object's after the lights'.
    __device__ __forceinline__ int Slot( int nWhich )
    {
        return ( nWhich >= 0 ) ? nWhich : params.nLights + ( -1 - nWhich );
    }

    __device__ __noinline__ void PickEmitters( const SPending &oRay, int nDepth, int nShape, const V3 &oPoint, const V3 &oNormal, bool bTilted,
                                               float *anPick )
    {
        constexpr float EVEN = 0.1f;
        const int   MOST = MOST_EMITTERS;
        float       anWeight[ MOST_EMITTERS ];
        int         anWhich[ MOST_EMITTERS ];
        int         nCount = 0;
        float       nTotal = 0.0f;
        V3          oUp = Normalized( oNormal );
        V3          oView = Sub( oPoint, oRay.oOrigin );

        if ( Dot( oUp, oView ) > 0.0f )
            oUp = Scale( oUp, -1.0f );
        for ( int nLight = 0; nLight < params.nLights && nCount < MOST; nLight++ )
        {
            const GLight &oLight = params.pLights[ nLight ];
            V3            oToLight = ( IsLight( oLight.nKind, LIGHT_SUN ) ) ? Scale( Normalized( Load3( oLight.anDirection ) ), -SUN_DISTANCE )
                                                                   : Sub( Load3( oLight.anPosition ), oPoint );
            float         nWeight = 0.0f;
            float         nLength = Magnitude( oToLight );

            if ( oLight.nSamples == 0 )
            {
                V3 oSide = oNormal;

                if ( IncidentCos<float>( oRay.oOrigin, oToLight, oPoint, oSide ) < 0.0f && ! bTilted )
                    continue;
            }
            if ( nLength > 0.0f )
            {
                C3 oShade = LightShade( oLight, oPoint, oToLight, ToMiddle( oLight, oPoint ) );

                if ( oLight.nSamples == 0 && IsBlack( oShade ) )
                    continue;
                nWeight = Brightness( oShade ) * fmaxf( Dot( oUp, Scale( oToLight, 1.0f / nLength ) ), 0.0f );
            }
            if ( ! ( nWeight >= 0.0f ) || nWeight > 1.0e30f )
                nWeight = 0.0f;
            nTotal += nWeight;
            anWeight[ nCount ] = nWeight;
            anWhich[ nCount++ ] = nLight;
        }
        for ( int nGlowing = 0; nGlowing < params.nGlowing && nCount < MOST; nGlowing++ )
        {
            int nGlowShape = params.pGlowing[ nGlowing ];

            if ( nGlowShape < 0 || nGlowShape == nShape || params.pShapes[ nGlowShape ].nGlowSamples == 0 )
                continue;

            const GShape &oGlowing = params.pShapes[ nGlowShape ];
            float         nWeight = 0.0f;
            float         nSolid;
            float         nReach;
            V3            oAim;

            if ( AimAt( oGlowing, oPoint, 0.5f, 0.5f, oAim, nSolid, nReach ) )
            {
                C3           oGlow = Color<float>( 0.0f, 0.0f, 0.0f );
                GMaterialSet oSet = SetOf( oGlowing, -1 );

                for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
                {
                    const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

                    if ( IsMaterial( oMaterial.nKind, MATERIAL_GLOW ) )
                        oGlow = Add( oGlow, Scale( LoadC( oMaterial.anColor ), oMaterial.nIntensity ) );
                }

                float nLength = Magnitude( oAim );
                float nCos = ( nSolid >= 4.0f * Pi<float>() ) ? 1.0f : ( nLength > 0.0f ? fmaxf( Dot( oUp, Scale( oAim, 1.0f / nLength ) ), 0.0f ) : 0.0f );

                nWeight = Brightness( oGlow ) * ( nSolid / Pi<float>() ) * nCos;
            }
            if ( ! ( nWeight >= 0.0f ) || nWeight > 1.0e30f )
                nWeight = 0.0f;
            nTotal += nWeight;
            anWeight[ nCount ] = nWeight;
            anWhich[ nCount++ ] = -1 - nGlowing;
        }
        for ( int nEmitter = 0; nEmitter < MOST_EMITTERS; nEmitter++ )
            anPick[ nEmitter ] = 0.0f;
        if ( nCount == 0 )
            return;

        int nPicks = params.nLightPicks;

            // No more of them than picks: every one, once.
        if ( nCount <= nPicks )
        {
            for ( int nEmitter = 0; nEmitter < nCount; nEmitter++ )
                if ( Slot( anWhich[ nEmitter ] ) < MOST_EMITTERS )
                    anPick[ Slot( anWhich[ nEmitter ] ) ] = 1.0f;
            return;
        }
        for ( int nEmitter = 0; nEmitter < nCount; nEmitter++ )
            anWeight[ nEmitter ] = ( nTotal > 0.0f ) ? ( ( 1.0f - EVEN ) * ( anWeight[ nEmitter ] / nTotal ) ) + ( EVEN / (float)nCount ) : 1.0f / (float)nCount;

        float nFirstU;
        float nFirstV;
        int   anPicked[ MOST_EMITTERS ];

        for ( int nEmitter = 0; nEmitter < nCount; nEmitter++ )
            anPicked[ nEmitter ] = 0;
        SamplePointF( oRay.oSample, nDepth, PURPOSE_PICK, nFirstU, nFirstV );
        for ( int nPick = 0; nPick < nPicks; nPick++ )
        {
            float nU;
            float nV;
            int   nChosen = nCount - 1;
            float nRunning = 0.0f;

            Spread<float>( nFirstU, nFirstV, nPick, nU, nV );
            for ( int nEmitter = 0; nEmitter < nCount - 1; nEmitter++ )
            {
                nRunning += anWeight[ nEmitter ];
                if ( nU < nRunning )
                {
                    nChosen = nEmitter;
                    break;
                }
            }
            anPicked[ nChosen ]++;
        }

            // The ones picked, each weighted by its chance; one picked twice
            // is shaded once and counted twice.
        for ( int nEmitter = 0; nEmitter < nCount; nEmitter++ )
        {
            if ( anPicked[ nEmitter ] != 0 && Slot( anWhich[ nEmitter ] ) < MOST_EMITTERS )
                anPick[ Slot( anWhich[ nEmitter ] ) ] = (float)anPicked[ nEmitter ] / ( (float)nPicks * anWeight[ nEmitter ] );
        }
    }

        // Light from the scene's lights at a point (CObjects::PointLightShade
        // and AreaLightShade), and from its glowing objects (GlowShade).
        // oShape is the hit's shape as it is shaded (with its footprint, for
        // texture filtering).
    __device__ C3 DirectLight( const SPending &oRay, int nDepth, int nShape, const GShape &oShape, int nTriangle, const V3 &oPoint,
                               const V3 &oNormal, unsigned long long *pnCounts, bool bWhite )
    {
        C3            oSum = Color<float>( 0.0f, 0.0f, 0.0f );
        SHit          oHit;

        if ( ! bWhite && ! HasLit( oShape, nTriangle ) )
            return oSum;

            // A printed surface's bead tilts its normal: it may be lit from
            // past the shape's own (CPrintedMaterial::LitFrom is always TRUE).
        bool          bTilted = false;
        GMaterialSet  oLitSet = SetOf( oShape, nTriangle );

        for ( int nMaterial = 0; nMaterial < oLitSet.nCount; nMaterial++ )
        {
            if ( IsMaterial( params.pMaterials[ oLitSet.nFirst + nMaterial ].nKind, MATERIAL_PRINTED ) && ! bWhite )
                bTilted = true;
                // And a hair is lit from all round (CHairMaterial keeps
                // CMaterial::LitFrom's TRUE).
            if ( IsMaterial( params.pMaterials[ oLitSet.nFirst + nMaterial ].nKind, MATERIAL_HAIR ) && ! bWhite )
                bTilted = true;
        }

            // Weighted light sampling: each light's and glowing object's
            // weight, 0 for one not picked (PickEmitters).
        float anPick[ MOST_EMITTERS ];
        bool  bPicks = ( params.nLightPicks > 0 );

        if ( bPicks )
            PickEmitters( oRay, nDepth, nShape, oPoint, oNormal, bTilted, anPick );
        for ( int nLight = 0; nLight < params.nLights; nLight++ )
        {
            const GLight &oLight = params.pLights[ nLight ];
            float         nPick = 1.0f;

            if ( bPicks )
            {
                nPick = ( nLight < MOST_EMITTERS ) ? anPick[ nLight ] : 0.0f;
                if ( nPick == 0.0f )
                    continue;
            }
            int           nKind = ( IsLight( oLight.nKind, LIGHT_SUN ) ) ? KIND_SHADOW_SUN :
                                  ( IsLight( oLight.nKind, LIGHT_SPOT ) ) ? KIND_SHADOW_SPOT :
                                  ( IsLight( oLight.nKind, LIGHT_POINT ) ) ? KIND_SHADOW_POINT : KIND_SHADOW_AREA;

                // A point light (or a sun or spot with no size): one shadow
                // ray toward it (CObjects::PointLightShade); an area light,
                // several, spread from the one the ray's sample picks, one
                // along a path past its first bounce (AreaLightShade).
            int   nSamples = oLight.nSamples;
            float nFirstU = 0.5f;
            float nFirstV = 0.5f;

            if ( nSamples > 0 )
            {
                if ( oRay.bPathDiffuse && nSamples > 1 )
                    nSamples = 1;
                SamplePointF( oRay.oSample, nDepth, PURPOSE_LIGHT + (uint64_t)oLight.nLight, nFirstU, nFirstV );
            }

            float nShare = ( nSamples > 0 ) ? 1.0f / (float)nSamples : 1.0f;

            for ( int nSample = 0; nSample < ( nSamples > 0 ? nSamples : 1 ); nSample++ )
            {
                V3 oToLight;

                if ( nSamples == 0 )
                {
                    if ( IsLight( oLight.nKind, LIGHT_SUN ) )
                        oToLight = Scale( Normalized( Load3( oLight.anDirection ) ), -SUN_DISTANCE );
                    else
                        oToLight = Sub( Load3( oLight.anPosition ), oPoint );
                }
                else
                {
                    float nU;
                    float nV;
                    V3    oOn;

                    Spread<float>( nFirstU, nFirstV, nSample, nU, nV );
                    if ( IsLight( oLight.nKind, LIGHT_SUN ) )
                        oOn = SunPoint<float>( oPoint, Load3( oLight.anDirection ), oLight.nAngle, SUN_DISTANCE, nU, nV );
                    else if ( IsLight( oLight.nKind, LIGHT_RECTANGLE ) )
                    {
                        if ( ! RectangleLightPoint<float>( oPoint, Load3( oLight.anPosition ), Load3( oLight.anEdge1 ), Load3( oLight.anEdge2 ), nU,
                                                           nV, oOn ) )
                            continue;
                    }
                    else
                        oOn = SphereLightPoint<float>( oPoint, Load3( oLight.anPosition ), oLight.nRadius, nU, nV );
                    oToLight = Sub( oOn, oPoint );
                }

                V3 oSide = oNormal;

                if ( IncidentCos<float>( oRay.oOrigin, oToLight, oPoint, oSide ) < 0.0f && ! bTilted )
                    continue;

                    // The light's color there (CLight::ShadeAt): a spot's beam,
                    // and its fall with distance.
                float nLength = Magnitude( oToLight );
                C3    oShade = LightShade( oLight, oPoint, oToLight, ToMiddle( oLight, oPoint ) );
                if ( IsBlack( oShade ) )
                    continue;
                Count( pnCounts, nKind );
                Trace( oPoint, Scale( oToLight, 1.0f / nLength ), nLength, nShape, DenyFrom( oShape, nTriangle ), true, oRay.dTime, oHit );
                if ( oHit.nShape >= 0 )
                    continue;
                oShade = Scale( oShade, LightThrough( oPoint, oToLight ) );
                oSum = Add( oSum, LitOrWhite( bWhite, oShape, nTriangle, oRay.oOrigin, Scale( oShade, nShare * nPick ), oToLight, oPoint, oNormal, oRay.bGather != 0 ) );
            }
        }

            // The glowing objects but this one, each from directions toward
            // it that find its glow.
        V3 oUp = Normalized( oNormal );
        V3 oView = Sub( oPoint, oRay.oOrigin );

        if ( Dot( oUp, oView ) > 0.0f )
            oUp = Scale( oUp, -1.0f );
        for ( int nGlowing = 0; nGlowing < params.nGlowing; nGlowing++ )
        {
            int nGlowShape = params.pGlowing[ nGlowing ];

            if ( nGlowShape < 0 || nGlowShape == nShape )
                continue;

            float nPick = 1.0f;

            if ( bPicks )
            {
                nPick = ( params.nLights + nGlowing < MOST_EMITTERS ) ? anPick[ params.nLights + nGlowing ] : 0.0f;
                if ( nPick == 0.0f )
                    continue;
            }

            const GShape &oGlowing = params.pShapes[ nGlowShape ];
            int           nSamples = ( oRay.bPathDiffuse && oGlowing.nGlowSamples > 1 ) ? 1 : oGlowing.nGlowSamples;
            float         nFirstU;
            float         nFirstV;

            if ( nSamples <= 0 )
                continue;
            SamplePointF( oRay.oSample, nDepth, PURPOSE_GLOW + (uint64_t)nGlowing, nFirstU, nFirstV );
            for ( int nSample = 0; nSample < nSamples; nSample++ )
            {
                float nU;
                float nV;
                float nWeight;
                float nReach;
                V3    oDirection;

                Spread<float>( nFirstU, nFirstV, nSample, nU, nV );
                if ( ! AimAt( oGlowing, oPoint, nU, nV, oDirection, nWeight, nReach ) )
                    continue;
                if ( Dot( oDirection, oUp ) <= 0.0f )
                    continue;
                Count( pnCounts, KIND_SHADOW_GLOW );
                Trace( oPoint, oDirection, nReach, nShape, nTriangle, false, oRay.dTime, oHit );
                if ( oHit.nShape != nGlowShape )
                    continue;

                V3 oHitPoint = Add( oPoint, Scale( oDirection, oHit.nT ) );

                nWeight = AimWeight( oGlowing, oHit.nTriangle, oPoint, oDirection, oHitPoint, nWeight );
                if ( ! ( nWeight > 0.0f ) )
                    continue;

                C3 oGlow = GlowOf( oGlowing, oHit.nTriangle, oPoint, oHitPoint, oDirection );

                if ( IsBlack( oGlow ) )
                    continue;

                V3 oToLight = Sub( oHitPoint, oPoint );
                C3 oLight = Scale( Scale( oGlow, nPick * nWeight / ( Pi<float>() * (float)nSamples ) ), LightThrough( oPoint, oToLight ) );

                oSum = Add( oSum, LitOrWhite( bWhite, oShape, nTriangle, oRay.oOrigin, oLight, oToLight, oPoint, oNormal, oRay.bGather != 0, true ) );
            }
        }

            // The sky's light (CObjects::EnvironmentShade): the share of
            // shadow rays spread by the cosine that reach it, times the light
            // the whole sky sends a surface facing this way, as a light along
            // the normal on the matte materials.
        if ( params.bEnvironment && params.nSkySamples > 0 && params.pSkyMap )
        {
            int   nSkySamples = ( oRay.bPathDiffuse && params.nSkySamples > 1 ) ? 1 : params.nSkySamples;
            int   nOpen = 0;
            float nFirstU;
            float nFirstV;
            V3    oFirst;
            V3    oSecond;

            Basis<float>( oUp, oFirst, oSecond );
            SamplePointF( oRay.oSample, nDepth, PURPOSE_ENVIRONMENT, nFirstU, nFirstV );
            for ( int nSample = 0; nSample < nSkySamples; nSample++ )
            {
                float nU;
                float nV;
                float nX;
                float nY;

                Spread<float>( nFirstU, nFirstV, nSample, nU, nV );
                ConcentricDisc<float>( nU, nV, nX, nY );

                float nRest = 1.0f - ( nX * nX ) - ( nY * nY );
                float nAlong = ( nRest > 0.0f ) ? sqrtf( nRest ) : 0.0f;
                V3    oDirection = Add( Add( Scale( oFirst, nX ), Scale( oSecond, nY ) ), Scale( oUp, nAlong ) );

                Count( pnCounts, KIND_SHADOW_SKY );
                Trace( oPoint, Normalized( oDirection ), SUN_DISTANCE, nShape, nTriangle, true, oRay.dTime, oHit );
                if ( oHit.nShape < 0 )
                    nOpen++;
            }
            if ( nOpen > 0 )
            {
                float nU;
                float nV;

                EnvironmentCoords<float>( oUp.x, oUp.y, oUp.z, params.nSkyRotation, nU, nV );

                C3 oSky = Scale( IrradianceColor<float>( params.pSkyMap, params.nMapWidth, params.nMapHeight, nU, nV ),
                                 (float)nOpen / (float)nSkySamples );

                GMaterialSet oSet = SetOf( oShape, nTriangle );

                if ( bWhite )
                {
                    V3 oWhiteNormal = oNormal;

                    oSum = Add( oSum, DiffuseLit<float>( oRay.oOrigin, oSky, oUp, oPoint, oWhiteNormal, Color<float>( 1.0f, 1.0f, 1.0f ) ) );
                    oSet.nCount = 0;
                }
                for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
                {
                    const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];
                    V3               oMaterialNormal = oNormal;

                    if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f || ! LitBySky( oMaterial ) )
                        continue;
                    oSum = Add( oSum, Scale( SkyLight( oMaterial, oShape, nTriangle, oRay.oOrigin, oSky, oUp, oPoint, oMaterialNormal, oRay.bGather != 0 ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
                }
            }
        }
        return oSum;
    }

        // Pushes a ray to trace, if there is room.
        // A ray made from oParent goes on the stack; its footprint starts as
        // wide as its parent's had grown where it starts (CRay::InheritSample).
    __device__ __forceinline__ void Push( SStack &oStack, int &nTop, const SPending &oRay, const SPending &oParent )
    {
        if ( nTop < STACK_NEAR + RayGpu::STACK_FAR )
        {
            SPending &oTo = StackAt( oStack, nTop );

            oTo = oRay;
            oTo.dTime = oParent.dTime;      // a camera sample's rays all trace at its time,
            oTo.nChannel = oParent.nChannel;    // in its wavelengths (CRay::InheritSample)
            oTo.nSampleIndex = oParent.nSampleIndex;
            oTo.nSampleCount = oParent.nSampleCount;
            if ( params.nConeSpread > 0.0f && ( oParent.nConeSpread != 0.0f || oParent.nConeWidth != 0.0f ) )
            {
                oTo.nConeWidth = oParent.nConeWidth + ( oParent.nConeSpread * Magnitude( Sub( oRay.oOrigin, oParent.oOrigin ) ) );
                oTo.nConeSpread = oParent.nConeSpread;
            }
            else
                oTo.nConeWidth = oTo.nConeSpread = 0.0f;
            nTop++;
        }
    }

        // The path integrator's next bounce off a matte surface
        // (CObjects::PathBounce).
    __device__ void PathBounce( const SPending &oRay, int nDepth, int nShape, const GShape &oShape, int nTriangle, const V3 &oPoint,
                                const V3 &oNormal, SStack &oStack, int &nTop )
    {
        float         anAlbedo[ 3 ] = { 0.0f, 0.0f, 0.0f };
        bool          bDiffuse = false;

        GMaterialSet  oSet = SetOf( oShape, nTriangle );

            // Ray's own integrator (2026-alpha-0.39.1) makes no path.
        if ( ! params.bPath || oRay.nBounce >= params.nPathBounces )
            return;

        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f || ! LitBySky( oMaterial ) )
                continue;
            C3 oAlbedo = AlbedoOf( oMaterial, oShape, nTriangle, oPoint );

            bDiffuse = true;
            anAlbedo[ 0 ] += fabsf( oAlbedo.r * Influence( oMaterial, oShape, nTriangle, oPoint ) );
            anAlbedo[ 1 ] += fabsf( oAlbedo.g * Influence( oMaterial, oShape, nTriangle, oPoint ) );
            anAlbedo[ 2 ] += fabsf( oAlbedo.b * Influence( oMaterial, oShape, nTriangle, oPoint ) );
        }
        if ( ! bDiffuse )
            return;

        float nCarry = 1.0f;

        if ( oRay.nBounce >= params.nPathRoulette )
        {
            float nGoOn = RouletteChance<float>( fmaxf( anAlbedo[ 0 ], fmaxf( anAlbedo[ 1 ], anAlbedo[ 2 ] ) ) );
            float nU;
            float nV;

            SamplePointF( oRay.oSample, nDepth, PURPOSE_ROULETTE, nU, nV );
            if ( nU >= nGoOn )
                return;
            nCarry = 1.0f / nGoOn;
        }

        V3    oUp = Normalized( oNormal );
        V3    oView = Sub( oPoint, oRay.oOrigin );
        V3    oFirst;
        V3    oSecond;
        float nU;
        float nV;

        if ( Dot( oUp, oView ) > 0.0f )
            oUp = Scale( oUp, -1.0f );
        Basis<float>( oUp, oFirst, oSecond );
        SamplePointF( oRay.oSample, nDepth, PURPOSE_PATH, nU, nV );

        V3    oDirection = CosineDirection<float>( oUp, oFirst, oSecond, nU, nV );
        float nCos = Dot( oDirection, oUp );

        if ( ! ( nCos > 1e-9f ) )
            return;

            // What the next bounce brings back, as each matte material takes
            // it: a light of L / cos along the direction.
        C3 oFactor = Color<float>( 0.0f, 0.0f, 0.0f );
        C3 oLight = Color<float>( nCarry / nCos, nCarry / nCos, nCarry / nCos );

        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f || ! LitBySky( oMaterial ) )
                continue;
            oFactor = Add( oFactor, Scale( SkyLight( oMaterial, oShape, nTriangle, oRay.oOrigin, oLight, oDirection, oPoint, oNormal ),
                                           Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
        }
        if ( IsBlack( oFactor ) )
            return;

        SPending oPath;

        oPath.oOrigin = oPoint;
        oPath.nDenyShape = nShape;
        oPath.nDenyTriangle = nTriangle;
        if ( oShape.bClosed && ! IsShape( oShape.nKind, SHAPE_MESH ) )
        {
            float nScale = 1.0f + fabsf( oPoint.x ) + fabsf( oPoint.y ) + fabsf( oPoint.z );

            oPath.oOrigin = Add( oPoint, Scale( oUp, NUDGE * nScale ) );
            oPath.nDenyShape = -1;
            oPath.nDenyTriangle = -1;
        }
        oPath.oDirection = Normalized( oDirection );
        oPath.oWeight = Mul( oRay.oWeight, oFactor );
        oPath.nInfluence = oRay.nInfluence;
        oPath.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_PATH );
        oPath.nDepth = nDepth;
        oPath.nBounce = oRay.nBounce + 1;
        oPath.bPathDiffuse = 1;
        oPath.nInsideShape = -1;
        oPath.nInsideTriangle = -1;
        oPath.nKind = KIND_INDIRECT;
        Push( oStack, nTop, oPath, oRay );
    }

        // Traces one ray (CScene::TraceRay) and shades what it meets
        // (CObjects::Shade): its light comes back as color added to oPixel;
        // the rays it makes go on the stack.
        // What a material does with a ray it doesn't need a light for (its
        // view: a mirror's, glass's or a metal's ray on, a glow's color),
        // its weight scaled by oScale and its influence by nInfluenceScale (a
        // layered material's base, under the layers).
    __device__ __noinline__ void ViewMaterial( const SPending &oRay, int nDepth, int nShape, int nTriangle, const GShape &oShape, const V3 &oPoint,
                                  const V3 &oNormal, const GMaterial &oMaterial, const C3 &oScale, float nInfluenceScale, bool bGlowSkipped,
                                  C3 &oPixel, SStack &oStack, int &nTop )
    {
        if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f )
            return;
            // (A ray gathering bounced light: only what glows.)
        if ( oRay.bGather && ! IsMaterial( oMaterial.nKind, MATERIAL_GLOW ) && ! IsMaterial( oMaterial.nKind, MATERIAL_AMBIENT ) )
            return;

        float nInfluence = oRay.nInfluence * fabsf( Influence( oMaterial, oShape, nTriangle, oPoint ) ) * nInfluenceScale;
        C3    oCarried = Mul( oRay.oWeight, oScale );

        if ( IsMaterial( oMaterial.nKind, MATERIAL_GLOW ) )
        {
            if ( bGlowSkipped )
                return;

            float nIntensity = GlowEdge<float>( oMaterial.nIntensity, oMaterial.nEdge, Sub( oPoint, oRay.oOrigin ), oNormal );

            oPixel = Add( oPixel, Mul( oCarried, Scale( Scale( ColorOf( oMaterial, oShape, nTriangle, oPoint ), nIntensity ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) ) );
        }
        else if ( IsMaterial( oMaterial.nKind, MATERIAL_AMBIENT ) )
        {
                // Under the layers its color shows (CAmbientMaterial::
                // GetColor); on its own it is left out of a path, and this
                // is reached only from LayeredView (2026-alpha-0.38.4.22).
            oPixel = Add( oPixel, Mul( oCarried, Scale( ColorOf( oMaterial, oShape, nTriangle, oPoint ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) ) );
        }
        else if ( IsMaterial( oMaterial.nKind, MATERIAL_REFLECTIVE ) )
        {
            V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
            V3       oUnit = Normalized( oNormal );
            V3       oReflection = MirrorDirection<float>( oView, oUnit );
            SPending oReflect;

            if ( MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ) > 0.0f )
            {
                float nU;
                float nV;

                SamplePointF( oRay.oSample, nDepth, PURPOSE_REFLECT, nU, nV );
                oReflection = RoughMirror<float>( oView, oUnit, oReflection, MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ), nU, nV );
            }

            C3 oWeight = Scale( oCarried, Influence( oMaterial, oShape, nTriangle, oPoint ) );

            if ( oMaterial.bFilter )
                oWeight = Mul( oWeight, ColorOf( oMaterial, oShape, nTriangle, oPoint ) );
            oReflect.oOrigin = oPoint;
            oReflect.oDirection = Normalized( oReflection );
            oReflect.oWeight = oWeight;
            oReflect.nInfluence = nInfluence;
            oReflect.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFLECT );
            oReflect.nDepth = nDepth;
            oReflect.nBounce = oRay.nBounce;
            oReflect.bPathDiffuse = 0;
            oReflect.nDenyShape = nShape;
            oReflect.nDenyTriangle = nTriangle;
            oReflect.nInsideShape = -1;
            oReflect.nInsideTriangle = -1;
            oReflect.nKind = KIND_REFLECTION;
            Push( oStack, nTop, oReflect, oRay );
        }
        else if ( IsMaterial( oMaterial.nKind, MATERIAL_PBR ) )
        {
                // A metallic-roughness surface's clear reflection
                // (CPbrMaterial::GetColor without a light).
            V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
            V3       oFacing = Normalized( oNormal );
            float    nRoughness = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 1 ], oShape, nTriangle, oPoint );
            float    nAlpha = nRoughness * nRoughness;
            V3       oMicro;
            SPending oReflect;

            if ( Dot( oFacing, oView ) > 0.0f )
                oFacing = Scale( oFacing, -1.0f );
            oMicro = oFacing;
            if ( nAlpha > 0.0f )
            {
                float nU;
                float nV;

                SamplePointF( oRay.oSample, nDepth, PURPOSE_REFLECT, nU, nV );
                oMicro = MetalMicro<float>( oView, oFacing, nAlpha, nU, nV );
            }

            float anF[ 3 ];
            float nDielectric;
            float nCos;
            float nMost = PbrMirror<float>( oView, oMicro, ColorOf( oMaterial, oShape, nTriangle, oPoint ),
                                            ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 0 ], oShape, nTriangle, oPoint ),
                                            ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 2 ], oShape, nTriangle, oPoint ), anF, nDielectric, nCos );

            if ( nMost <= 0.0f )
                return;
            oReflect.oOrigin = oPoint;
            oReflect.oDirection = Normalized( Sub( oView, Scale( oMicro, 2.0f * Dot( oMicro, oView ) ) ) );
            oReflect.oWeight = Mul( Scale( oCarried, Influence( oMaterial, oShape, nTriangle, oPoint ) ), Color<float>( anF[ 0 ], anF[ 1 ], anF[ 2 ] ) );
            oReflect.nInfluence = nInfluence * nMost;
            oReflect.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFLECT );
            oReflect.nDepth = nDepth;
            oReflect.nBounce = oRay.nBounce;
            oReflect.bPathDiffuse = 0;
            oReflect.nDenyShape = nShape;
            oReflect.nDenyTriangle = nTriangle;
            oReflect.nInsideShape = -1;
            oReflect.nInsideTriangle = -1;
            oReflect.nKind = KIND_REFLECTION;
            Push( oStack, nTop, oReflect, oRay );
        }
        else if ( IsMaterial( oMaterial.nKind, MATERIAL_METAL ) )
        {
                // A conductor (CMetalMaterial): the mirror direction about
                // its facing normal, or a microfacet when rough, each
                // color weighed by the metal's Fresnel reflectance there.
            V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
            V3       oFacing = Normalized( oNormal );
            V3       oMicro;
            SPending oReflect;

            if ( Dot( oFacing, oView ) > 0.0f )
                oFacing = Scale( oFacing, -1.0f );
            oMicro = oFacing;
            if ( MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ) > 0.0f )
            {
                float nU;
                float nV;

                SamplePointF( oRay.oSample, nDepth, PURPOSE_REFLECT, nU, nV );
                oMicro = MetalMicro<float>( oView, oFacing, MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ), nU, nV );
            }

            V3    oReflection = Sub( oView, Scale( oMicro, 2.0f * Dot( oMicro, oView ) ) );
            float nCos = -Dot( oMicro, oView );
            C3    oTint = ColorOf( oMaterial, oShape, nTriangle, oPoint );
            C3    oShare = Color<float>( ConductorReflectance<float>( nCos, oMaterial.anN[ 0 ], oMaterial.anK[ 0 ] ) * oTint.r,
                                         ConductorReflectance<float>( nCos, oMaterial.anN[ 1 ], oMaterial.anK[ 1 ] ) * oTint.g,
                                         ConductorReflectance<float>( nCos, oMaterial.anN[ 2 ], oMaterial.anK[ 2 ] ) * oTint.b );

            oReflect.oOrigin = oPoint;
            oReflect.oDirection = Normalized( oReflection );
            oReflect.oWeight = Mul( Scale( oCarried, Influence( oMaterial, oShape, nTriangle, oPoint ) ), oShare );
            oReflect.nInfluence = nInfluence;
            oReflect.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFLECT );
            oReflect.nDepth = nDepth;
            oReflect.nBounce = oRay.nBounce;
            oReflect.bPathDiffuse = 0;
            oReflect.nDenyShape = nShape;
            oReflect.nDenyTriangle = nTriangle;
            oReflect.nInsideShape = -1;
            oReflect.nInsideTriangle = -1;
            oReflect.nKind = KIND_REFLECTION;
            Push( oStack, nTop, oReflect, oRay );
        }
        else if ( IsMaterial( oMaterial.nKind, MATERIAL_TRANSPARENT ) )
        {
            V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
            V3       oUnit = Normalized( oNormal );
            bool     bLeaving = ( oRay.nInsideShape == nShape && oRay.nInsideTriangle == nTriangle );
            V3       oTransmit;
            bool     bPasses = Refract<float>( oView, oUnit, MaterialIndex( oMaterial, oShape, nTriangle, oPoint ), oTransmit );
            SPending oThrough;

            if ( MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ) > 0.0f )
            {
                float nU;
                float nV;
                V3    oRough;

                SamplePointF( oRay.oSample, nDepth, PURPOSE_REFRACT, nU, nV );

                V3    oMicro = Microfacet<float>( oUnit, MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ), nU, nV );
                float nSide = Dot( oUnit, oView );

                if ( ( Dot( oMicro, oView ) > 0.0f ) == ( nSide > 0.0f ) )
                {
                    bool  bRoughPasses = Refract<float>( oView, oMicro, MaterialIndex( oMaterial, oShape, nTriangle, oPoint ), oRough );
                    float nOut = Dot( oUnit, oRough );

                    if ( bRoughPasses ? ( ( nOut > 0.0f ) == ( nSide > 0.0f ) ) : ( ( nOut > 0.0f ) != ( nSide > 0.0f ) ) )
                    {
                        oTransmit = oRough;
                        bPasses = bRoughPasses;
                    }
                }
            }

            C3 oWeight = Mul( Scale( oCarried, Influence( oMaterial, oShape, nTriangle, oPoint ) ), ColorOf( oMaterial, oShape, nTriangle, oPoint ) );

            if ( bLeaving && oMaterial.bVolume )
                oWeight = Mul( oWeight, VolumeThrough( oMaterial, oShape, nTriangle, oRay, nDepth, oPoint ) );
            else if ( bLeaving && oMaterial.nAttenuationDistance > 0.0f )
                oWeight = Mul( oWeight, Attenuation<float>( LoadC( oMaterial.anAttenuation ),
                                                            Magnitude( Sub( oPoint, oRay.oOrigin ) ) + TRANSMIT_STEP,
                                                            oMaterial.nAttenuationDistance ) );
            oThrough.oOrigin = Add( oPoint, Scale( oTransmit, TRANSMIT_STEP ) );
            oThrough.oDirection = Normalized( oTransmit );
            oThrough.oWeight = oWeight;
            oThrough.nInfluence = nInfluence;
            oThrough.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFRACT );
            oThrough.nDepth = nDepth;
            oThrough.nBounce = oRay.nBounce;
            oThrough.bPathDiffuse = 0;
            oThrough.nDenyShape = -1;
            oThrough.nDenyTriangle = -1;
            oThrough.nInsideShape = ( bLeaving != bPasses ) ? nShape : -1;
            oThrough.nInsideTriangle = ( bLeaving != bPasses ) ? nTriangle : -1;
            oThrough.nKind = KIND_REFRACTION;
            Push( oStack, nTop, oThrough, oRay );
        }
    }

        // A layered material's view (CLayeredMaterial::GetColor without a
        // light): its base materials' rays on, through the top (and under the
        // sheen), then the top's own reflection.
    __device__ __noinline__ void LayeredView( const SPending &oRay, int nDepth, int nShape, int nTriangle, const GShape &oShape, const V3 &oPoint,
                                 const V3 &oNormal, const GMaterial &oMaterial, bool bGlowSkipped, C3 &oPixel, SStack &oStack, int &nTop )
    {
        if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f )
            return;

        TLayerAt<float> oAt = LayerSettings( oMaterial, oShape, nTriangle, oPoint );
        V3              oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
        V3              oFacing = Normalized( oNormal );

        if ( Dot( oFacing, oView ) > 0.0f )
            oFacing = Scale( oFacing, -1.0f );

        float nCosView = -Dot( oFacing, oView );
        float anView[ 3 ];

        TopReflectance<float, float>( oAt, nCosView, params.pFilmWavelengths, params.pFilmWeights, anView );

        float nThrough = 1.0f - ( ( anView[ 0 ] + anView[ 1 ] + anView[ 2 ] ) / 3.0f );
        float nSheenScale = 1.0f;

        if ( oMaterial.nLayers & 4 )
            nSheenScale = 1.0f - ( LayerMaxOf( oAt.oSheen ) * SheenAlbedo<float, float>( params.pSheenTable, nCosView, oAt.nSheenRoughness ) );

        C3 oUnder = Scale( Color<float>( ( 1.0f - anView[ 0 ] ) * oAt.oTint.r * nSheenScale, ( 1.0f - anView[ 1 ] ) * oAt.oTint.g * nSheenScale,
                                         ( 1.0f - anView[ 2 ] ) * oAt.oTint.b * nSheenScale ), Influence( oMaterial, oShape, nTriangle, oPoint ) );

        for ( int nBase = 0; nBase < oMaterial.nBases; nBase++ )
            ViewMaterial( oRay, nDepth, nShape, nTriangle, oShape, oPoint, oNormal, params.pMaterials[ oMaterial.nFirstBase + nBase ], oUnder,
                          fabsf( Influence( oMaterial, oShape, nTriangle, oPoint ) ) * nThrough, bGlowSkipped, oPixel, oStack, nTop );
        if ( oAt.nTopWeight <= 0.0f || oRay.bGather )
            return;

            // The coat's (or film's) reflection: the mirror direction, or
            // about a microfacet normal when rough.
        V3 oMicro = oFacing;

        if ( oAt.nRoughness > 0.0f )
        {
            float nU;
            float nV;

            SamplePointF( oRay.oSample, nDepth, PURPOSE_COAT, nU, nV );
            oMicro = MetalMicro<float>( oView, oFacing, oAt.nRoughness, nU, nV );
        }

        float nCosMicro = -Dot( oMicro, oView );
        float anMicro[ 3 ];

        TopReflectance<float, float>( oAt, nCosMicro, params.pFilmWavelengths, params.pFilmWeights, anMicro );

        float nMost = fmaxf( fmaxf( anMicro[ 0 ], anMicro[ 1 ] ), anMicro[ 2 ] );

        if ( nMost <= 0.0f )
            return;

        SPending oReflect;

        oReflect.oOrigin = oPoint;
        oReflect.oDirection = Normalized( Sub( oView, Scale( oMicro, 2.0f * Dot( oMicro, oView ) ) ) );
        oReflect.oWeight = Mul( Scale( oRay.oWeight, Influence( oMaterial, oShape, nTriangle, oPoint ) ), Color<float>( anMicro[ 0 ], anMicro[ 1 ], anMicro[ 2 ] ) );
        oReflect.nInfluence = oRay.nInfluence * fabsf( Influence( oMaterial, oShape, nTriangle, oPoint ) ) * nMost;
        oReflect.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_COAT );
        oReflect.nDepth = nDepth;
        oReflect.nBounce = oRay.nBounce;
        oReflect.bPathDiffuse = 0;
        oReflect.nDenyShape = nShape;
        oReflect.nDenyTriangle = nTriangle;
        oReflect.nInsideShape = -1;
        oReflect.nInsideTriangle = -1;
        oReflect.nKind = KIND_REFLECTION;
        Push( oStack, nTop, oReflect, oRay );
    }

        // (oRay is the caller's copy: its weight is dimmed by any haze.)
        // A sample's passes (Passes.h): its camera ray's first surface.
    struct SPassSample
    {
        bool bHit;
        C3   oAlbedo;
        V3   oNormal;
        float nDepth;
    };

        // A material's albedo for the passes (CMaterial::AlbedoAt): its
        // color, a metal's tint, a layered material's bases'; none for the
        // rest (a glow, ambient, a highlight).
    __device__ __noinline__ C3 PassAlbedo( const GMaterial &oMaterial, const GShape &oShape, int nTriangle, const V3 &oPoint )
    {
        if ( IsMaterial( oMaterial.nKind, MATERIAL_LAYERED ) )
        {
            C3 oSum = Color<float>( 0.0f, 0.0f, 0.0f );

            for ( int nBase = 0; nBase < oMaterial.nBases; nBase++ )
            {
                const GMaterial &oPart = params.pMaterials[ oMaterial.nFirstBase + nBase ];

                if ( IsMaterial( oPart.nKind, MATERIAL_DIFFUSE ) || IsMaterial( oPart.nKind, MATERIAL_REFLECTIVE ) || IsMaterial( oPart.nKind, MATERIAL_TRANSPARENT ) ||
                     IsMaterial( oPart.nKind, MATERIAL_METAL ) || IsMaterial( oPart.nKind, MATERIAL_PBR ) )
                    oSum = Add( oSum, Scale( ColorOf( oPart, oShape, nTriangle, oPoint ), Influence( oPart, oShape, nTriangle, oPoint ) ) );
            }
            return oSum;
        }
        if ( IsMaterial( oMaterial.nKind, MATERIAL_DIFFUSE ) || IsMaterial( oMaterial.nKind, MATERIAL_REFLECTIVE ) || IsMaterial( oMaterial.nKind, MATERIAL_TRANSPARENT ) ||
             IsMaterial( oMaterial.nKind, MATERIAL_METAL ) || IsMaterial( oMaterial.nKind, MATERIAL_PBR ) || IsMaterial( oMaterial.nKind, MATERIAL_REGOLITH ) ||
             IsMaterial( oMaterial.nKind, MATERIAL_SUBSURFACE ) )
            return ColorOf( oMaterial, oShape, nTriangle, oPoint );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) )
            return PrintedAlbedo( oMaterial, oShape, nTriangle, oPoint );
        if ( IsMaterial( oMaterial.nKind, MATERIAL_HAIR ) )
            return HairAlbedo( oMaterial, oShape, nTriangle, oPoint );
        return Color<float>( 0.0f, 0.0f, 0.0f );
    }

    __device__ __noinline__ void FillPass( SPassSample &oPass, const SPending &oRay, const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oNormal )
    {
        C3           oSum = Color<float>( 0.0f, 0.0f, 0.0f );
        GMaterialSet oSet = SetOf( oShape, nTriangle );
        float        nLength = Magnitude( oNormal );

        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];
            float            nInfluence = Influence( oMaterial, oShape, nTriangle, oPoint );

            if ( nInfluence != 0.0f )
                oSum = Add( oSum, Scale( PassAlbedo( oMaterial, oShape, nTriangle, oPoint ), nInfluence ) );
        }
        oPass.bHit = true;
        oPass.oAlbedo = Color<float>( fminf( fmaxf( oSum.r, 0.0f ), 1.0f ), fminf( fmaxf( oSum.g, 0.0f ), 1.0f ), fminf( fmaxf( oSum.b, 0.0f ), 1.0f ) );
        oPass.oNormal = ( nLength > 0.0f ) ? Scale( oNormal, 1.0f / nLength ) : oNormal;
        oPass.nDepth = Magnitude( Sub( oPoint, oRay.oOrigin ) );
    }

        // What a ray sees of the environment along a direction, or the
        // background (CScene::Escaped).
    __device__ __noinline__ C3 SkySeen( const V3 &oDirection )
    {
        C3 oSeen = LoadC( params.anBackground );

        if ( params.bEnvironment )
        {
            if ( params.bEnvironmentImage )
            {
                float nU;
                float nV;

                EnvironmentCoords<float>( oDirection.x, oDirection.y, oDirection.z, params.nSkyRotation, nU, nV );
                oSeen = PanoramaColor<float>( params.pSkyPixels, params.nSkyWidth, params.nSkyHeight, nU, nV );
            }
            else
                oSeen = SkyColor<float>( oDirection.x, oDirection.y, oDirection.z, LoadC( params.anZenith ),
                                         LoadC( params.anHorizon ), LoadC( params.anGround ), params.nSkyExponent );
            oSeen = Scale( oSeen, params.nSkyIntensity );
        }
        return oSeen;
    }

        // Hair without a light (CHairMaterial::GetColor, 1.8): everything
        // but the lights comes along one ray, sent where this hair would
        // scatter light from, weighed by how much of it the hair sends on to
        // the viewer over the chance of the direction; and a second ray is
        // aimed at the light of an image of the surroundings, each counting
        // for its share where both could find the same light (the power
        // heuristic).
    __device__ __noinline__ void HairView( const SPending &oRay, int nDepth, int nShape, int nTriangle, const GShape &oShape, const V3 &oPoint,
                                           const V3 &oNormal, const GMaterial &oMaterial, C3 &oPixel, SStack &oStack, int &nTop,
                                           unsigned long long *pnCounts )
    {
        if ( params.bPath && oRay.nBounce >= params.nPathBounces )
            return;

        float        nInfluence = Influence( oMaterial, oShape, nTriangle, oPoint );
        bool         bDrawn = ( oMaterial.anSettings[ HAIR_MODEL ] != 0.0f );
        SHairFrame   oFrame;
        THair<float> oHair;
        float        anU[ 4 ];
        float        anIn[ 3 ];
        float        anWeight[ 3 ];
        float        nChance;
        float        nAimed = 0.0f;

        HairFrameAt( oShape, oRay.oOrigin, oPoint, oNormal, oFrame );
        if ( ! bDrawn )
            HairAt( oMaterial, oShape, nTriangle, oPoint, oFrame.nH, oHair );

            // Aimed at the image's light; in haze or smoke only the hair's
            // own ray looks.
        if ( params.bEnvironment && params.nAimWidth > 0 && params.nHazes == 0 )
        {
            float nSkyU;
            float nSkyV;
            float anToSky[ 3 ];

            SamplePointF( oRay.oSample, nDepth, PURPOSE_HAIR + 3, nSkyU, nSkyV );
            if ( EnvironmentAim<float, float>( params.pAimRows, params.pAimCells, params.nAimWidth, params.nAimHeight, params.nSkyRotation, nSkyU, nSkyV,
                                               anToSky, nAimed ) )
            {
                V3    oToSky = Load3( anToSky );
                float anSky[ 3 ] = { Dot( oToSky, oFrame.oAlong ), Dot( oToSky, oFrame.oAcross ), Dot( oToSky, oFrame.oToward ) };
                float anLit[ 3 ];
                float nOwn = 1.0f / ( 4.0f * Pi<float>() );

                if ( ! bDrawn )
                {
                    HairScatter<float>( oHair, oFrame.anOut, anSky, anLit );
                    nOwn = HairChance<float>( oHair, oFrame.anOut, anSky );
                }
                else
                {
                    C3 oDrawn = HairDrawn( oMaterial, oShape, nTriangle, oPoint, oFrame, anSky );

                    anLit[ 0 ] = oDrawn.r / Pi<float>();
                    anLit[ 1 ] = oDrawn.g / Pi<float>();
                    anLit[ 2 ] = oDrawn.b / Pi<float>();
                }
                if ( anLit[ 0 ] > 0.0f || anLit[ 1 ] > 0.0f || anLit[ 2 ] > 0.0f )
                {
                    SHit oHit;

                    Count( pnCounts, KIND_SHADOW_SKY );
                    Trace( oPoint, oToSky, SUN_DISTANCE, nShape, DenyFrom( oShape, nTriangle ), true, oRay.dTime, oHit );
                    if ( oHit.nShape < 0 )
                    {
                        C3    oSky = SkySeen( oToSky );
                        float nShare = nAimed / ( ( nAimed * nAimed ) + ( nOwn * nOwn ) );

                        oPixel = Add( oPixel, Mul( oRay.oWeight, Scale( Color<float>( oSky.r * anLit[ 0 ] * nShare, oSky.g * anLit[ 1 ] * nShare,
                                                                                        oSky.b * anLit[ 2 ] * nShare ), nInfluence ) ) );
                    }
                }
            }
            else
                nAimed = 0.0f;
        }

        SamplePointF( oRay.oSample, nDepth, PURPOSE_HAIR, anU[ 0 ], anU[ 1 ] );
        SamplePointF( oRay.oSample, nDepth, PURPOSE_HAIR + 1, anU[ 2 ], anU[ 3 ] );
        if ( bDrawn )
        {
                // Any direction, each as likely as the next.
            float nZ = 1.0f - ( 2.0f * anU[ 0 ] );
            float nR = sqrtf( fmaxf( 0.0f, 1.0f - ( nZ * nZ ) ) );

            anIn[ 0 ] = nZ;
            anIn[ 1 ] = nR * cosf( 2.0f * Pi<float>() * anU[ 1 ] );
            anIn[ 2 ] = nR * sinf( 2.0f * Pi<float>() * anU[ 1 ] );

            C3 oDrawn = HairDrawn( oMaterial, oShape, nTriangle, oPoint, oFrame, anIn );

            anWeight[ 0 ] = oDrawn.r * 4.0f;
            anWeight[ 1 ] = oDrawn.g * 4.0f;
            anWeight[ 2 ] = oDrawn.b * 4.0f;
            nChance = 1.0f / ( 4.0f * Pi<float>() );
        }
        else
        {
            HairSample<float>( oHair, oFrame.anOut, anU, anIn );
            nChance = HairChance<float>( oHair, oFrame.anOut, anIn );
            if ( ! ( nChance > 0.0f ) )
                return;
            HairScatter<float>( oHair, oFrame.anOut, anIn, anWeight );
            for ( int c = 0; c < 3; c++ )
                anWeight[ c ] /= nChance;
        }

        float nMost = fmaxf( anWeight[ 0 ], fmaxf( anWeight[ 1 ], anWeight[ 2 ] ) );

        if ( ! ( nMost > 0.0f ) )
            return;

            // Russian roulette, as the path integrator plays it at a matte
            // surface.
        if ( params.bPath && oRay.nBounce >= params.nPathRoulette )
        {
            float nGoOn = RouletteChance<float>( nMost );
            float nU;
            float nV;

            SamplePointF( oRay.oSample, nDepth, PURPOSE_ROULETTE, nU, nV );
            if ( nU >= nGoOn )
                return;
            for ( int c = 0; c < 3; c++ )
                anWeight[ c ] /= nGoOn;
        }

        SPending oOn;

        oOn.oOrigin = oPoint;
        oOn.oDirection = Normalized( Add( Scale( oFrame.oAlong, anIn[ 0 ] ), Add( Scale( oFrame.oAcross, anIn[ 1 ] ), Scale( oFrame.oToward, anIn[ 2 ] ) ) ) );
        oOn.oWeight = Mul( Scale( oRay.oWeight, nInfluence ), Color<float>( anWeight[ 0 ], anWeight[ 1 ], anWeight[ 2 ] ) );
        oOn.nInfluence = oRay.nInfluence * fabsf( nInfluence ) * fminf( nMost, 1.0f );
        oOn.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_HAIR );
        oOn.nDepth = nDepth;
            // It counts as a bounce of its path, but what it meets is new to
            // it: no light or glow has lit this hair from there.
        oOn.nBounce = oRay.nBounce + 1;
        oOn.bPathDiffuse = 0;
        oOn.nDenyShape = nShape;
        oOn.nDenyTriangle = DenyFrom( oShape, nTriangle );
        oOn.nInsideShape = -1;
        oOn.nInsideTriangle = -1;
        oOn.nKind = KIND_INDIRECT;
        oOn.nHairChance = ( nAimed > 0.0f ) ? nChance : 0.0f;
        Push( oStack, nTop, oOn, oRay );
    }

        // A subsurface material's probes (CSubsurfaceMaterial::GetColor
        // without a light, 2026-alpha-0.38.4.24): each draws a distance from
        // the profile, a direction around one of three axes, and a probe
        // through the shape alone along that axis; each point it meets is
        // pushed, to be lit as white matte (TraceOne), weighed by the
        // profile at its distance over the chance of finding it.
    __device__ void SubsurfaceView( const SPending &oRay, int nDepth, int nShape, int nTriangle, const GShape &oShape, const V3 &oPoint,
                                    const V3 &oNormal, const GMaterial &oMaterial, SStack &oStack, int &nTop, unsigned long long *pnCounts )
    {
        const int anAxes[ 8 ] = { 0, 0, 0, 1, 0, 0, 0, 2 };
        int       nSamples = oMaterial.nSamples;

        if ( nSamples < 3 )
            return;

        float nInfluence = Influence( oMaterial, oShape, nTriangle, oPoint );
        C3    oAlbedo = ColorOf( oMaterial, oShape, nTriangle, oPoint );
        C3    oSpread = SettingColor( params.pColorSettings[ oMaterial.nFirstColorSetting ], oShape, nTriangle, oPoint );
        float anD[ 3 ] = { fmaxf( oSpread.r, 1e-9f ), fmaxf( oSpread.g, 1e-9f ), fmaxf( oSpread.b, 1e-9f ) };
        float nReach = 16.0f * fmaxf( anD[ 0 ], fmaxf( anD[ 1 ], anD[ 2 ] ) );
        V3    oUp = oNormal;
        V3    oView = Sub( oPoint, oRay.oOrigin );

        if ( ! ( Magnitude( oUp ) > 0.0f ) )
            return;
        Normalize( oUp );
        if ( Dot( oUp, oView ) > 0.0f )
            oUp = Scale( oUp, -1.0f );

        V3    aoAxes[ 3 ];

        aoAxes[ 0 ] = oUp;
        Basis<float>( oUp, aoAxes[ 1 ], aoAxes[ 2 ] );

            // The step past each point a probe meets: the CPU's 1e-7 of the
            // coordinates' size is below float's resolution.
        float nScale = 1.0f + fabsf( oPoint.x ) + fabsf( oPoint.y ) + fabsf( oPoint.z );
        float nStep = fmaxf( NUDGE * nScale, 1e-4f * nReach );
        int   nFirstAxis = 0;
        int   nFirstChannel = 0;

        for ( int nSample = 0; nSample < nSamples; nSample++ )
        {
            float nU;
            float nV;
            float nPick;
            float nWhich;

            SamplePointF( oRay.oSample, nDepth, PURPOSE_SUBSURFACE + ( 2 * (uint64_t)nSample ), nU, nV );
            SamplePointF( oRay.oSample, nDepth, PURPOSE_SUBSURFACE + ( 2 * (uint64_t)nSample ) + 1, nPick, nWhich );
            if ( nSample == 0 )
            {
                nFirstAxis = min( 7, (int)( nPick * 8.0f ) );
                nFirstChannel = min( 2, (int)( nWhich * 3.0f ) );
            }

            int   nAxis = anAxes[ ( nFirstAxis + nSample ) % 8 ];
            int   nChannel = ( nFirstChannel + nSample ) % 3;
            float nR = SubsurfaceSample<float>( nU, anD[ nChannel ] );

            if ( ! ( nR < nReach ) )
                continue;

            V3    oAxis = aoAxes[ nAxis ];
            float nTurn = 2.0f * Pi<float>() * nV;
            V3    oAcross = Add( Scale( aoAxes[ ( nAxis + 1 ) % 3 ], nR * cosf( nTurn ) ), Scale( aoAxes[ ( nAxis + 2 ) % 3 ], nR * sinf( nTurn ) ) );
            float nHalf = sqrtf( ( nReach * nReach ) - ( nR * nR ) );
            V3    oDown = Scale( oAxis, -1.0f );
            V3    aoHits[ 4 ];
            int   nHits = 0;
            V3    oFrom = Add( Add( oPoint, oAcross ), Scale( oAxis, nHalf ) );
            float nLeft = 2.0f * nHalf;

                // Every point along the probe where it meets the shape.
            while ( nHits < 4 && nLeft > nStep )
            {
                SHit oHit;

                Count( pnCounts, KIND_SUBSURFACE );
                Trace( oFrom, oDown, nLeft, -1, -1, false, oRay.dTime, oHit, nShape );
                if ( oHit.nShape < 0 )
                    break;
                aoHits[ nHits ] = Add( oFrom, Scale( oDown, oHit.nT ) );
                nLeft -= oHit.nT + nStep;
                oFrom = Add( aoHits[ nHits ], Scale( oDown, nStep ) );
                nHits++;
            }

                // Each of them: its normal, from a ray that meets it, and
                // seen from outside (a probe that reached it from inside
                // looks again from the other side).
            for ( int nChosen = 0; nChosen < nHits; nChosen++ )
            {
                V3   oNear = Add( aoHits[ nChosen ], Scale( oDown, -2.0f * nStep ) );
                SHit oLook;

                Count( pnCounts, KIND_SUBSURFACE );
                Trace( oNear, oDown, 4.0f * nStep, -1, -1, false, oRay.dTime, oLook, nShape );
                if ( oLook.nShape < 0 )
                    continue;

                V3   oSeenAt = Add( oNear, Scale( oDown, oLook.nT ) );
                V3   oThere = NormalAt( params.pShapes[ oLook.nShape ], oLook.nTriangle, oSeenAt, oDown );
                bool bNormal = Magnitude( oThere ) > 0.0f;
                V3   oEye = oNear;
                V3   oSeenWay = oDown;

                if ( ! bNormal )
                    oThere = oAxis;
                Normalize( oThere );
                if ( bNormal && Dot( oThere, oDown ) > 0.0f )
                {
                    V3   oOutside = Add( aoHits[ nChosen ], Scale( oDown, 2.0f * nStep ) );
                    SHit oBack;

                    Count( pnCounts, KIND_SUBSURFACE );
                    Trace( oOutside, oAxis, 4.0f * nStep, -1, -1, false, oRay.dTime, oBack, nShape );
                    if ( oBack.nShape < 0 )
                        continue;
                    oEye = oOutside;
                    oSeenWay = oAxis;
                    oSeenAt = Add( oOutside, Scale( oAxis, oBack.nT ) );
                }

                V3    oOff = Sub( oSeenAt, oPoint );
                float nDistance = Magnitude( oOff );
                float nChance = SubsurfaceProbeChance<float>( oOff, oThere, aoAxes, anD );

                if ( ! ( nChance > 0.0f ) )
                    continue;

                float    nShare = nInfluence / ( nChance * (float)nSamples );
                SPending oProbe;

                oProbe.oOrigin = oEye;
                oProbe.oDirection = oSeenWay;
                oProbe.oWeight = Mul( oRay.oWeight, Color<float>( oAlbedo.r * SubsurfaceProfile<float>( nDistance, anD[ 0 ] ) * nShare,
                                                                  oAlbedo.g * SubsurfaceProfile<float>( nDistance, anD[ 1 ] ) * nShare,
                                                                  oAlbedo.b * SubsurfaceProfile<float>( nDistance, anD[ 2 ] ) * nShare ) );
                oProbe.nInfluence = oRay.nInfluence;
                oProbe.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_SUBSURFACE + ( 2 * (uint64_t)nSample ) + ( (uint64_t)( nChosen + 1 ) << 32 ) );
                oProbe.nDepth = nDepth;
                oProbe.nBounce = oRay.nBounce + 1;
                oProbe.bPathDiffuse = 0;
                oProbe.nDenyShape = -1;
                oProbe.nDenyTriangle = -1;
                oProbe.nInsideShape = nShape;
                oProbe.nInsideTriangle = -1;
                oProbe.nKind = KIND_PROBE;
                Push( oStack, nTop, oProbe, oRay );
            }
        }
    }

        // Gathered bounce light (Ray's own integrator, CObjects::IndirectShade
        // and GatherAlong, 2026-alpha-0.39.2).
        // A point gathers over the half above it (the "hemisphere" method),
        // or aims at the objects near it (the "objects" method), the ones
        // that cover the most of its view. Its rays are made one at a time
        // (GatherNext), each traced, and shaded where it meets the object it
        // was aimed at, before the next: the stack holds a point and one ray
        // a bounce deep. A point's targets are kept for it in its bounce's
        // frame; only one point a bounce is gathering at a time, as each is
        // pushed last of what its surface makes, and its rays make only
        // gathering points a bounce deeper.
    const int MOST_TARGETS = 16;                // the "objects" setting's most on the GPU
    const int MOST_GATHERS = 4;                 // the bounces' most
    enum { INDIRECT_OBJECTS = 0, INDIRECT_HEMISPHERE = 1 };
    enum { AIM_CONE = 0, AIM_HALF = 1, AIM_DISC = 2, AIM_WIDE = 3 };

    struct STarget
    {
        int     nObject;            // -1: the object itself, from inside
        int     nAim;
        float   nSolidAngle;
        V3      oCenter;            // cone: the bounding box's middle; disc: its center on the plane
        float   nCenterDistance;
        float   nReach;             // cone and half: far enough to get past the object
    };

    struct SGatherFrame
    {
        V3      oUp;                // the point's normal, toward where it is seen from
        V3      oFirst;             // and two directions across it
        V3      oSecond;
        int     nSamples;
        int     nTargets;
        STarget aoTargets[ MOST_TARGETS ];
    };

        // The scene object a shape is (a csg's part: the csg's).
    __device__ __forceinline__ int ObjectOf( int nShape )
    {
        const GShape &oShape = params.pShapes[ nShape ];

        return ( oShape.nCsgRoot >= 0 ) ? params.pShapes[ oShape.nCsgRoot ].nObject : oShape.nObject;
    }

        // Whether the surface a point gathers from is closed, as the CPU's
        // shading object is (a csg's part shades as the csg; a mesh's face as
        // a triangle, which isn't).
    __device__ __forceinline__ bool GatherClosed( int nShape )
    {
        const GShape &oShape = params.pShapes[ nShape ];

        if ( IsShape( oShape.nKind, SHAPE_MESH ) )
            return false;
        return ( oShape.nCsgRoot >= 0 ) || oShape.bClosed;
    }

        // Adds a target among the ones that cover the most of the view, in
        // the order a stable sort by that leaves them, as many as "objects"
        // allows.
    __device__ void KeepTarget( SGatherFrame &oFrame, const STarget &oTarget )
    {
        int nLimit = ( params.nIndirectObjects < MOST_TARGETS ) ? params.nIndirectObjects : MOST_TARGETS;
        int nAt = oFrame.nTargets;

        while ( nAt > 0 && oFrame.aoTargets[ nAt - 1 ].nSolidAngle < oTarget.nSolidAngle )
            nAt--;
        if ( nAt >= nLimit )
            return;

        int nLast = ( oFrame.nTargets < nLimit - 1 ) ? oFrame.nTargets : nLimit - 1;

        for ( int nMove = nLast; nMove > nAt; nMove-- )
            oFrame.aoTargets[ nMove ] = oFrame.aoTargets[ nMove - 1 ];
        oFrame.aoTargets[ nAt ] = oTarget;
        if ( oFrame.nTargets < nLimit )
            oFrame.nTargets++;
    }

        // The objects near the point to aim at (IndirectShade's targets):
        // their bounding boxes, or the disc of a plane within reach.
        // (A mesh's face, or a moving object's copy, shades as itself on the
        // CPU, not as the scene's object: its own object is one more to aim
        // at. A closed one that the point is inside of lights itself, aimed
        // at over the whole half, bounded by oSelfMinimum and oSelfMaximum.)
    __device__ __noinline__ void GatherTargets( SGatherFrame &oFrame, int nOwn, bool bSkipOwn, bool bSelf, const V3 &oSelfMinimum,
                                                const V3 &oSelfMaximum, const V3 &oAt )
    {
        float nDistance = params.nIndirectDistance;
        float nTwoPi = 2.0f * Pi<float>();
        V3    oUp = oFrame.oUp;

        oFrame.nTargets = 0;
        for ( int nObject = 0; nObject < params.nObjects; nObject++ )
        {
            const GObject &oObject = params.pObjects[ nObject ];
            STarget        oTarget;

            if ( nObject == nOwn && bSkipOwn )
                continue;
            oTarget.nObject = nObject;
            if ( oObject.bBounded )
            {
                V3    oMinimum = Load3( oObject.anMinimum );
                V3    oMaximum = Load3( oObject.anMaximum );
                float anLow[ 3 ] = { oMinimum.x, oMinimum.y, oMinimum.z };
                float anHigh[ 3 ] = { oMaximum.x, oMaximum.y, oMaximum.z };
                float anPoint[ 3 ] = { oAt.x, oAt.y, oAt.z };
                float nOutside = 0.0f;

                    // Within reach of its box (CScene::Nearby).
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                {
                    float nOut = ( anPoint[ nAxis ] < anLow[ nAxis ] ) ? anLow[ nAxis ] - anPoint[ nAxis ] :
                                 ( anPoint[ nAxis ] > anHigh[ nAxis ] ) ? anPoint[ nAxis ] - anHigh[ nAxis ] : 0.0f;

                    nOutside += nOut * nOut;
                }
                if ( nOutside > nDistance * nDistance )
                    continue;

                V3    oSpan = Sub( oMaximum, oMinimum );
                float nRoom = 1e-6f * Magnitude( oSpan );
                bool  bInside = true;

                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    bInside = bInside && anPoint[ nAxis ] >= anLow[ nAxis ] - nRoom && anPoint[ nAxis ] <= anHigh[ nAxis ] + nRoom;
                oTarget.oCenter = Scale( Add( oMinimum, oMaximum ), 0.5f );

                float nRadius = Magnitude( oSpan ) * 0.5f;
                V3    oToCenter = Sub( oTarget.oCenter, oAt );

                oTarget.nCenterDistance = Magnitude( oToCenter );
                oTarget.nReach = oTarget.nCenterDistance + nRadius;
                if ( ! bInside && oTarget.nCenterDistance > 0.0f )
                {
                        // The narrowest cone about the line to the box's
                        // middle that holds its corners; nothing to gather
                        // if every corner is below the horizon.
                    V3    oAxis = Scale( oToCenter, 1.0f / oTarget.nCenterDistance );
                    float nCosLimit = 1.0f;
                    float nFarthest = 0.0f;
                    bool  bAbove = false;

                    for ( int nCorner = 0; nCorner < 8; nCorner++ )
                    {
                        V3    oCorner = Vec3<float>( ( nCorner & 1 ) ? anHigh[ 0 ] : anLow[ 0 ], ( nCorner & 2 ) ? anHigh[ 1 ] : anLow[ 1 ],
                                                     ( nCorner & 4 ) ? anHigh[ 2 ] : anLow[ 2 ] );
                        V3    oToCorner = Sub( oCorner, oAt );
                        float nLength = Magnitude( oToCorner );
                        float nCos = ( nLength > 0.0f ) ? Dot( oAxis, oToCorner ) / nLength : -1.0f;

                        nCosLimit = ( nCos < nCosLimit ) ? nCos : nCosLimit;
                        nFarthest = ( nLength > nFarthest ) ? nLength : nFarthest;
                        bAbove = bAbove || Dot( oUp, oToCorner ) > 0.0f;
                    }
                    if ( ! bAbove )
                        continue;
                    oTarget.nReach = nFarthest;
                    if ( nCosLimit > 1e-6f )
                    {
                        oTarget.nAim = AIM_CONE;
                        oTarget.nSolidAngle = nTwoPi * ( 1.0f - nCosLimit );
                    }
                    else
                    {
                        oTarget.nAim = AIM_WIDE;
                        oTarget.nSolidAngle = nTwoPi;
                    }
                }
                else
                {
                    oTarget.nAim = AIM_HALF;
                    oTarget.nSolidAngle = nTwoPi;
                }
            }
            else if ( oObject.bPlane )
            {
                V3    oPlaneNormal = Load3( oObject.anNormal );
                float nHeight = Dot( oPlaneNormal, Sub( oAt, Load3( oObject.anPoint ) ) );
                float nAbove = fabsf( nHeight );

                if ( nAbove < 1e-9f * ( 1.0f + Magnitude( oAt ) ) || nAbove >= nDistance )
                    continue;
                oTarget.nAim = AIM_DISC;
                oTarget.oCenter = Sub( oAt, Scale( oPlaneNormal, nHeight ) );
                oTarget.nCenterDistance = nAbove;
                oTarget.nReach = nDistance;
                oTarget.nSolidAngle = nTwoPi * ( 1.0f - ( nAbove / nDistance ) );
            }
            else
                continue;
            KeepTarget( oFrame, oTarget );
        }
            // A closed object lights itself from inside.
        if ( bSelf )
        {
            STarget oSelf;

            oSelf.nObject = -1;
            oSelf.nAim = AIM_HALF;
            oSelf.nSolidAngle = nTwoPi;
            oSelf.oCenter = oAt;
            oSelf.nCenterDistance = Magnitude( Sub( oSelfMaximum, oSelfMinimum ) );
            oSelf.nReach = oSelf.nCenterDistance;
            KeepTarget( oFrame, oSelf );
        }
    }

        // A surface's gathering: its matte materials lit by what its rays
        // bring back, along its normal (toward the viewer), as E / pi times
        // the strength. Light being linear, the materials' answer to white
        // light is worked out here, and each ray's color scales it.
        // Photon mapped caustics (2026-alpha-0.39.3): the photon map the CPU
        // built as it prepared the scene, read as CPhotonMap::Irradiance
        // reads it. A cell of the grid (one radius across), by its key.
        // (Worked out in float: a point a hair from a cell's edge may be put
        // in the cell beside it, which loses only photons at the radius,
        // where they weigh nothing.)
    __device__ __forceinline__ unsigned long long PhotonCellKey( int nX, int nY, int nZ )
    {
        const long long    nOffset = (long long)1 << 20;
        unsigned long long nKeyX = (unsigned long long)( ( (long long)nX + nOffset ) & 0x1FFFFF );
        unsigned long long nKeyY = (unsigned long long)( ( (long long)nY + nOffset ) & 0x1FFFFF );
        unsigned long long nKeyZ = (unsigned long long)( ( (long long)nZ + nOffset ) & 0x1FFFFF );

        return ( nKeyX << 42 ) | ( nKeyY << 21 ) | nKeyZ;
    }

        // The cell's slot in the table, or -1 (RaySnapshot::PhotonSlot).
    __device__ __forceinline__ int PhotonCellFind( unsigned long long nKey )
    {
        unsigned long long nSlots = (unsigned long long)params.nPhotonSlots;
        unsigned long long nMixed = ( nKey ^ ( nKey >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;

        nMixed = ( nMixed ^ ( nMixed >> 27 ) ) * 0x94D049BB133111EBULL;
        nMixed = nMixed ^ ( nMixed >> 31 );

        unsigned long long nSlot = nMixed & ( nSlots - 1 );

        for ( unsigned long long nTry = 0; nTry < nSlots; nTry++ )
        {
            unsigned long long nThere = __ldg( &params.pPhotonCells[ nSlot ].nKey );

            if ( nThere == nKey )
                return (int)nSlot;
            if ( nThere == ~0ULL )
                return -1;
            nSlot = ( nSlot + 1 ) & ( nSlots - 1 );
        }
        return -1;
    }

        // The irradiance the photons bring at oPoint on a surface facing
        // oUp, the side the eye sees (CPhotonMap::Irradiance).
    __device__ __noinline__ C3 PhotonIrradiance( const V3 &oPoint, const V3 &oUp )
    {
        float nRadius = (float)params.nCausticRadius;
        float nPer = 1.0f / nRadius;
        float nSlab = 0.25f * nRadius;
        float nMargin = 1e-3f * nRadius;
        float nHalf = 0.5f * nRadius * ( fabsf( oUp.x ) + fabsf( oUp.y ) + fabsf( oUp.z ) );
        float anSum[ 3 ] = { 0.0f, 0.0f, 0.0f };
        float anAt[ 3 ] = { oPoint.x * nPer, oPoint.y * nPer, oPoint.z * nPer };

            // A point farther off than the keys reach (2^20 cells, where the
            // CPU's keys wrap round) has no photons near it: no photon lands
            // that far out. (Its cell number would overflow, too.)
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            if ( ! ( fabsf( anAt[ nAxis ] ) < 1048000.0f ) )
                return Color<float>( 0.0f, 0.0f, 0.0f );
        }

        int   anCell[ 3 ] = { (int)floorf( anAt[ 0 ] ), (int)floorf( anAt[ 1 ] ), (int)floorf( anAt[ 2 ] ) };

        for ( int nX = anCell[ 0 ] - 1; nX <= anCell[ 0 ] + 1; nX++ )
        {
            float nLowX = (float)nX * nRadius;
            float nDX = fmaxf( fmaxf( nLowX - oPoint.x, oPoint.x - ( nLowX + nRadius ) ), 0.0f );

            for ( int nY = anCell[ 1 ] - 1; nY <= anCell[ 1 ] + 1; nY++ )
            {
                float nLowY = (float)nY * nRadius;
                float nDY = fmaxf( fmaxf( nLowY - oPoint.y, oPoint.y - ( nLowY + nRadius ) ), 0.0f );

                for ( int nZ = anCell[ 2 ] - 1; nZ <= anCell[ 2 ] + 1; nZ++ )
                {
                    float nLowZ = (float)nZ * nRadius;
                    float nDZ = fmaxf( fmaxf( nLowZ - oPoint.z, oPoint.z - ( nLowZ + nRadius ) ), 0.0f );

                        // A cell no photon in it could count from is passed
                        // over, unlooked at: one wholly beyond the radius, or
                        // wholly off the slab a quarter radius either side of
                        // the surface. (A hair of margin keeps every photon
                        // the CPU would count.)
                    if ( nDX * nDX + nDY * nDY + nDZ * nDZ > ( nRadius + nMargin ) * ( nRadius + nMargin ) )
                        continue;

                    float nCenter = ( nLowX + 0.5f * nRadius - oPoint.x ) * oUp.x + ( nLowY + 0.5f * nRadius - oPoint.y ) * oUp.y +
                                    ( nLowZ + 0.5f * nRadius - oPoint.z ) * oUp.z;

                    if ( nCenter - nHalf > nSlab + nMargin || nCenter + nHalf < -nSlab - nMargin )
                        continue;

                    int nSlot = PhotonCellFind( PhotonCellKey( nX, nY, nZ ) );

                    if ( nSlot < 0 )
                        continue;

                    unsigned int   nFirst = __ldg( &params.pPhotonCells[ nSlot ].nFirst );
                    unsigned int   nCount = __ldg( &params.pPhotonCells[ nSlot ].nCount );
                    const float4  *pAt = (const float4 *)( params.pPhotonsAt + nFirst );
                    const float4  *pPhotons = (const float4 *)( params.pPhotons + nFirst );

                    for ( unsigned int nIndex = 0; nIndex < nCount; nIndex++ )
                    {
                        float4 oAt = __ldg( &pAt[ nIndex ] );
                        float  nOffX = oAt.x - oPoint.x;
                        float  nOffY = oAt.y - oPoint.y;
                        float  nOffZ = oAt.z - oPoint.z;
                        float  nSquared = nOffX * nOffX + nOffY * nOffY + nOffZ * nOffZ;

                            // Within the radius, on this surface (not one
                            // just behind it), and arriving on the side the
                            // eye sees: each read only if the last held.
                        if ( nSquared >= nRadius * nRadius || fabsf( nOffX * oUp.x + nOffY * oUp.y + nOffZ * oUp.z ) > nSlab )
                            continue;

                        float4 oWay = __ldg( &pPhotons[ 2 * nIndex ] );

                        if ( oWay.x * oUp.x + oWay.y * oUp.y + oWay.z * oUp.z >= 0.0f )
                            continue;

                        float4 oPower = __ldg( &pPhotons[ 2 * nIndex + 1 ] );
                        float  nWeight = 1.0f - ( sqrtf( nSquared ) * nPer );

                        anSum[ 0 ] += oPower.x * nWeight;
                        anSum[ 1 ] += oPower.y * nWeight;
                        anSum[ 2 ] += oPower.z * nWeight;
                    }
                }
            }
        }

            // A cone filter's weights over a disc of the radius add up to a
            // third of its area.
        float nArea = Pi<float>() * nRadius * nRadius / 3.0f;

        return Color<float>( anSum[ 0 ] / nArea, anSum[ 1 ] / nArea, anSum[ 2 ] / nArea );
    }

        // A surface's diffuse materials lit by the caustics' irradiance E as
        // by a light of E along the normal (CObjects::CausticShade); a
        // subsurface probe's point as white matte.
    __device__ __noinline__ C3 CausticLight( const SPending &oRay, const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oNormal,
                                             bool bWhite )
    {
        C3           oSum = Color<float>( 0.0f, 0.0f, 0.0f );
        GMaterialSet oSet = SetOf( oShape, nTriangle );
        bool         bDiffuse = bWhite;

        for ( int nMaterial = 0; nMaterial < oSet.nCount && ! bDiffuse; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            bDiffuse = ( Influence( oMaterial, oShape, nTriangle, oPoint ) != 0.0f && LitBySky( oMaterial ) );
        }
        if ( ! bDiffuse )
            return oSum;

        V3 oUp = Normalized( oNormal );

        if ( Dot( oUp, Sub( oPoint, oRay.oOrigin ) ) > 0.0f )
            oUp = Scale( oUp, -1.0f );

        C3 oLight = PhotonIrradiance( oPoint, oUp );

        if ( ! ( oLight.r > 0.0f || oLight.g > 0.0f || oLight.b > 0.0f ) )
            return oSum;
        if ( bWhite )
        {
            V3 oWhiteNormal = oNormal;

            return DiffuseLit<float>( oRay.oOrigin, oLight, oUp, oPoint, oWhiteNormal, Color<float>( 1.0f, 1.0f, 1.0f ) );
        }
        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f || ! LitBySky( oMaterial ) )
                continue;
            oSum = Add( oSum, Scale( SkyLight( oMaterial, oShape, nTriangle, oRay.oOrigin, oLight, oUp, oPoint, oNormal, oRay.bGather != 0 ),
                                     Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
        }
        return oSum;
    }

    __device__ __noinline__ void GatherStart( const SPending &oRay, int nDepth, int nShape, const GShape &oShape, int nTriangle, const V3 &oPoint,
                                              const V3 &oNormal, SGatherFrame *aoFrames, SStack &oStack, int &nTop )
    {
        GMaterialSet oSet = SetOf( oShape, nTriangle );
        int          nSamples = ( oRay.nBounce == 0 ) ? params.nIndirectSamples : 1;
        float        nStrength = params.nIndirectStrength / Pi<float>();
        C3           oLight = Color<float>( nStrength, nStrength, nStrength );
        C3           oFactor = Color<float>( 0.0f, 0.0f, 0.0f );
        V3           oUp = Normalized( oNormal );
        bool         bFromInside = ( Dot( oUp, oRay.oDirection ) > 0.0f );

        if ( nSamples < 1 || oRay.nBounce >= MOST_GATHERS )
            return;
        if ( Dot( oUp, Sub( oPoint, oRay.oOrigin ) ) > 0.0f )
            oUp = Scale( oUp, -1.0f );
        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f || ! LitBySky( oMaterial ) )
                continue;
            oFactor = Add( oFactor, Scale( SkyLight( oMaterial, oShape, nTriangle, oRay.oOrigin, oLight, oUp, oPoint, oNormal, oRay.bGather != 0 ),
                                           Influence( oMaterial, oShape, nTriangle, oPoint ) ) );
        }
        if ( IsBlack( oFactor ) )
            return;

        SGatherFrame &oFrame = aoFrames[ oRay.nBounce ];

        oFrame.oUp = oUp;
        Basis<float>( oUp, oFrame.oFirst, oFrame.oSecond );
        oFrame.nSamples = nSamples;
        oFrame.nTargets = 0;
        if ( params.nIndirectMethod != INDIRECT_HEMISPHERE )
        {
            int  nOwn = ObjectOf( nShape );
            bool bOwn = ( nOwn >= 0 && nOwn < params.nObjects );
            bool bCopy = ( oShape.nMotionSteps > 1 );
            V3   oSelfMinimum = bCopy ? Load3( oShape.anMinimum ) : bOwn ? Load3( params.pObjects[ nOwn ].anMinimum ) : oPoint;
            V3   oSelfMaximum = bCopy ? Load3( oShape.anMaximum ) : bOwn ? Load3( params.pObjects[ nOwn ].anMaximum ) : oPoint;
            bool bSelf = bFromInside && bOwn && GatherClosed( nShape ) && params.pObjects[ nOwn ].bBounded;

            GatherTargets( oFrame, nOwn, ! IsShape( oShape.nKind, SHAPE_MESH ) && ! bCopy, bSelf, oSelfMinimum, oSelfMaximum, oPoint );
        }

        SPending oSource;

        oSource.oOrigin = oPoint;
        oSource.oDirection = oRay.oDirection;
        oSource.oWeight = Mul( oRay.oWeight, oFactor );
        oSource.nInfluence = oRay.nInfluence;
        oSource.oSample = oRay.oSample;
        oSource.nDepth = nDepth;                // the surface's: its rays' samples are read at it
        oSource.nBounce = oRay.nBounce;
        oSource.bPathDiffuse = 0;
        oSource.nDenyShape = nShape;
        oSource.nDenyTriangle = nTriangle;
        oSource.nInsideShape = -1;
        oSource.nInsideTriangle = -1;
        oSource.nKind = KIND_GATHER;
        oSource.bGather = 0;
        oSource.nAimAt = -1;
        oSource.nReach = 0.0f;
        oSource.nGatherTarget = 0;
        oSource.nGatherStep = 0;
        Push( oStack, nTop, oSource, oRay );
    }

        // A gathering point's next ray (GatherAlong): the point goes back on
        // the stack for the one after, and the ray on top of it.
        // The camera's sample clamp on gathered bounce light
        // (2026-alpha-0.39.4): the CPU clamps each gathering ray's light, its
        // own gathers included (CObjects::GatherAlong), before weighing it.
        // So a gathering ray then starts white, what it and the rays it
        // makes bring is summed at its bounce, and that sum, clamped and
        // weighed, goes to the bounce before (or the sample) when the point
        // makes its next ray.
    struct SGatherClamp
    {
        C3   aoSum[ MOST_GATHERS + 1 ];
        C3   aoScale[ MOST_GATHERS + 1 ];
        bool abPending[ MOST_GATHERS + 1 ];
    };

    __device__ __forceinline__ bool ClampingGathers( void )
    {
        return params.nClamp > 0.0f && params.nIndirectBounces > 0;
    }

        // Where light at nBounce goes: a gathering ray's bounce's sum, else
        // the sample's. (Only gathering rays use the sums: a subsurface
        // probe counts a bounce too, but its light is its parent's.)
    __device__ __forceinline__ C3 &GatherTarget( SGatherClamp &oClamp, int nBounce, C3 &oSeen )
    {
        if ( ClampingGathers() && nBounce > 0 && nBounce <= MOST_GATHERS )
            return oClamp.aoSum[ nBounce ];
        return oSeen;
    }

        // The ray gathered at nBounce, done: its light clamped, weighed and
        // handed on.
    __device__ __forceinline__ void GatherFold( SGatherClamp &oClamp, int nBounce, C3 &oSeen )
    {
        if ( nBounce < 1 || nBounce > MOST_GATHERS || ! oClamp.abPending[ nBounce ] )
            return;

        C3 oSum = oClamp.aoSum[ nBounce ];

        oSum.r = fminf( oSum.r, params.nClamp );
        oSum.g = fminf( oSum.g, params.nClamp );
        oSum.b = fminf( oSum.b, params.nClamp );

        C3 &oTo = GatherTarget( oClamp, nBounce - 1, oSeen );

        oTo = Add( oTo, Mul( oClamp.aoScale[ nBounce ], oSum ) );
        oClamp.aoSum[ nBounce ] = Color<float>( 0.0f, 0.0f, 0.0f );
        oClamp.abPending[ nBounce ] = false;
    }

    __device__ __noinline__ void GatherNext( const SPending &oSource, const SGatherFrame *aoFrames, SStack &oStack, int &nTop,
                                             SGatherClamp &oClamp, C3 &oSeen )
    {
        const SGatherFrame &oFrame = aoFrames[ oSource.nBounce ];

            // The last ray this point made is done.
        if ( ClampingGathers() )
            GatherFold( oClamp, oSource.nBounce + 1, oSeen );
        SPending            oNext = oSource;
        int                 nOwn = ObjectOf( oSource.nDenyShape );
        int                 nSamples = oFrame.nSamples;
        V3                  oDirection;
        float               nWeight;
        float               nReach;
        int                 nAimAt = -1;
        bool                bAtSelf = true;     // aimed anywhere, or at itself from inside
        uint64_t            nBranch;
        float               nFirstU;
        float               nFirstV;
        float               nU;
        float               nV;

        if ( params.nIndirectMethod == INDIRECT_HEMISPHERE )
        {
                // Over the half above, spread by the cosine: each ray's
                // light counts pi / n.
            int nSample = oNext.nGatherStep++;

            if ( nSample >= nSamples )
                return;
            SamplePointF( oSource.oSample, oSource.nDepth, PURPOSE_INDIRECT, nFirstU, nFirstV );
            Spread<float>( nFirstU, nFirstV, nSample, nU, nV );
            oDirection = CosineDirection<float>( oFrame.oUp, oFrame.oFirst, oFrame.oSecond, nU, nV );
            nWeight = Pi<float>() / (float)nSamples;
            nReach = params.nIndirectDistance;
            nBranch = (uint64_t)nSample;
        }
        else
        {
            for ( ;; )
            {
                if ( oNext.nGatherTarget >= oFrame.nTargets )
                    return;

                const STarget &oTarget = oFrame.aoTargets[ oNext.nGatherTarget ];
                    // An object whose bounds hold the point gets four times
                    // the rays.
                int            nRays = ( oTarget.nAim == AIM_HALF ) ? nSamples * 4 : nSamples;

                if ( oNext.nGatherStep >= nRays )
                {
                    oNext.nGatherTarget++;
                    oNext.nGatherStep = 0;
                    continue;
                }

                int      nSample = oNext.nGatherStep++;
                uint64_t nStream = ( (uint64_t)( oTarget.nObject + 1 ) << 20 );

                SamplePointF( oSource.oSample, oSource.nDepth, PURPOSE_INDIRECT + nStream, nFirstU, nFirstV );
                Spread<float>( nFirstU, nFirstV, nSample, nU, nV );
                nBranch = nStream + (uint64_t)nSample;
                nAimAt = ( oTarget.nObject < 0 ) ? nOwn : oTarget.nObject;
                bAtSelf = ( oTarget.nObject < 0 );
                if ( oTarget.nAim == AIM_HALF || oTarget.nAim == AIM_WIDE )
                {
                    oDirection = CosineDirection<float>( oFrame.oUp, oFrame.oFirst, oFrame.oSecond, nU, nV );
                    nReach = ( oTarget.nReach * 1.0001f ) + 1e-9f;
                    nWeight = Pi<float>() / (float)nRays;
                    break;
                }

                    // Evenly over the cone about the line to the box's
                    // middle (or straight down to the plane).
                V3    oAxis = Scale( Sub( oTarget.oCenter, oSource.oOrigin ), 1.0f / oTarget.nCenterDistance );
                V3    oAcrossA;
                V3    oAcrossB;
                float nCosLimit = 1.0f - ( oTarget.nSolidAngle / ( 2.0f * Pi<float>() ) );

                Basis<float>( oAxis, oAcrossA, oAcrossB );

                float nCos = 1.0f - ( nU * ( 1.0f - nCosLimit ) );
                float nSinSquared = 1.0f - ( nCos * nCos );
                float nSin = ( nSinSquared > 0.0f ) ? sqrtf( nSinSquared ) : 0.0f;
                float nTurn = 2.0f * Pi<float>() * nV;

                oDirection = Add( Add( Scale( oAxis, nCos ), Scale( oAcrossA, nSin * cosf( nTurn ) ) ), Scale( oAcrossB, nSin * sinf( nTurn ) ) );

                float nFacing = Dot( oDirection, oFrame.oUp );

                if ( nFacing <= 0.0f )
                    continue;
                nReach = ( ( oTarget.nAim == AIM_DISC ) ? oTarget.nCenterDistance / fmaxf( nCos, 1e-12f ) : oTarget.nReach ) * 1.0001f;
                nWeight = nFacing * oTarget.nSolidAngle / (float)nSamples;
                break;
            }
        }
        Push( oStack, nTop, oNext, oSource );

        SPending      oGather;
            // A closed object may light itself (from inside): the ray starts
            // just off it, and may meet it.
        bool          bSelf = bAtSelf && GatherClosed( oSource.nDenyShape );

        oGather.oOrigin = oSource.oOrigin;
        oGather.nDenyShape = oSource.nDenyShape;
        oGather.nDenyTriangle = oSource.nDenyTriangle;
        if ( bSelf )
        {
            float nScale = 1.0f + fabsf( oSource.oOrigin.x ) + fabsf( oSource.oOrigin.y ) + fabsf( oSource.oOrigin.z );

            oGather.oOrigin = Add( oSource.oOrigin, Scale( oFrame.oUp, NUDGE * nScale ) );
            oGather.nDenyShape = -1;
            oGather.nDenyTriangle = -1;
        }
        oGather.oDirection = Normalized( oDirection );
        oGather.oWeight = Scale( oSource.oWeight, nWeight );
        if ( ClampingGathers() && oSource.nBounce + 1 <= MOST_GATHERS )
        {
            oClamp.aoScale[ oSource.nBounce + 1 ] = oGather.oWeight;
            oClamp.aoSum[ oSource.nBounce + 1 ] = Color<float>( 0.0f, 0.0f, 0.0f );
            oClamp.abPending[ oSource.nBounce + 1 ] = true;
            oGather.oWeight = Color<float>( 1.0f, 1.0f, 1.0f );
        }
        oGather.nInfluence = oSource.nInfluence;
        oGather.oSample = Inherit( oSource.oSample, oSource.nDepth, PURPOSE_INDIRECT + nBranch );
        oGather.nDepth = oSource.nDepth;
        oGather.nBounce = oSource.nBounce + 1;
        oGather.bPathDiffuse = 0;
        oGather.nInsideShape = -1;
        oGather.nInsideTriangle = -1;
        oGather.nKind = KIND_INDIRECT;
        oGather.bGather = 1;
        oGather.nAimAt = nAimAt;
        oGather.nReach = nReach;
        Push( oStack, nTop, oGather, oSource );
    }

    __device__ void TraceOne( SPending &oRay, C3 &oPixel, SStack &oStack, int &nTop, unsigned long long *pnCounts, SPassSample *pPass,
                              SGatherFrame *aoFrames )
    {
        int  nDepth = oRay.nDepth + 1;
            // A subsurface probe's point (SubsurfaceView) is shaded straight
            // off its shape, as the CPU's CObjects::Shade, not traced.
        bool bProbe = ( oRay.nKind == KIND_PROBE );

        if ( ! bProbe && ( oRay.nInfluence < params.nDepthThreshold || nDepth > params.nMaximumDepth ) )
            return;
        if ( ! bProbe )
            Count( pnCounts, oRay.nKind );

        SHit oHit;

        Trace( oRay.oOrigin, oRay.oDirection, ( oRay.nReach > 0.0f ) ? oRay.nReach : FAR_LIMIT, oRay.nDenyShape, oRay.nDenyTriangle, false, oRay.dTime, oHit,
               bProbe ? oRay.nInsideShape : -1 );

            // A ray gathering bounced light counts only if it meets
            // something, and (aimed at an object) that object first: a
            // direction's light counts once, for the object it meets first
            // (CObjects::GatherAlong).
        if ( oRay.bGather && ( oHit.nShape < 0 || ( oRay.nAimAt >= 0 && ObjectOf( oHit.nShape ) != oRay.nAimAt ) ) )
            return;

            // What it sees, through any haze on the way: the haze's own
            // color added, and the ray's weight dimmed for what lies beyond.
        if ( params.nHazes > 0 && ! bProbe )
        {
            C3    oAdd;
            float nThrough;
            float nDistance = ( oHit.nShape < 0 ) ? RAY_FAR_AWAY_F :
                              Magnitude( Scale( oRay.oDirection, oHit.nT ) );

            ThroughAir( oRay, nDepth, nDistance, oAdd, nThrough );

                // And the lamps' light the haze scatters toward the eye on
                // the way.
            float nLength = Magnitude( oRay.oDirection );

            if ( nLength > 0.0f )
            {
                V3 oDirection = Scale( oRay.oDirection, 1.0f / nLength );

                for ( int nHaze = 0; nHaze < params.nHazes; nHaze++ )
                {
                    const GHaze &oHaze = params.pHazes[ nHaze ];

                    if ( oHaze.oHaze.nScatter > 0.0f && ( oHaze.oHaze.nScatterDepth <= 0 || nDepth <= oHaze.oHaze.nScatterDepth ) && ! oRay.bGather )
                        oAdd = Add( oAdd, ScatteredAlong( oRay, nDepth, oHaze, (uint64_t)( params.bHaze ? nHaze : nHaze + 1 ), oRay.oOrigin, oDirection,
                                                          nDistance, pnCounts ) );
                }
            }
            oPixel = Add( oPixel, Mul( oRay.oWeight, oAdd ) );
            oRay.oWeight = Scale( oRay.oWeight, nThrough );
        }
        if ( oHit.nShape < 0 && bProbe )
            return;
        if ( oHit.nShape < 0 )
        {
                // What it sees of the environment, or the background (CScene::
                // Escaped); a path off a matte surface had the sky's light
                // already when the environment lights surfaces itself.
            if ( params.bEnvironment && oRay.bPathDiffuse && params.nSkySamples > 0 )
                return;

            C3 oSeen = SkySeen( oRay.oDirection );

                // A hair's ray that got out to the sky, which the ray it
                // aimed at the sky's picture looks at too: its share
                // (CHairMaterial::GetColor).
            if ( params.nAimWidth > 0 && oRay.nKind == KIND_INDIRECT && ! oRay.bGather && oRay.nHairChance > 0.0f )
            {
                float nAlso = EnvironmentAimChance<float, float>( params.pAimRows, params.pAimCells, params.nAimWidth, params.nAimHeight,
                                                                  params.nSkyRotation, oRay.oDirection.x, oRay.oDirection.y, oRay.oDirection.z );
                float nOwn = oRay.nHairChance;

                oSeen = Scale( oSeen, ( nOwn * nOwn ) / ( ( nOwn * nOwn ) + ( nAlso * nAlso ) ) );
            }
            oPixel = Add( oPixel, Mul( oRay.oWeight, oSeen ) );
            return;
        }

        int           nShape = oHit.nShape;
        int           nTriangle = oHit.nTriangle;
        const GShape *pShape = &params.pShapes[ nShape ];
        V3            oPoint = Add( Scale( oRay.oDirection, oHit.nT ), oRay.oOrigin );
        GShape        oFiltered;

            // A curve's piece and where along it the ray met it, kept on a
            // copy of the shape for its normal and coordinates (1.8.1).
        if ( IsShape( pShape->nKind, SHAPE_LOCAL ) && IsLocal( pShape->nLocalKind, LOCAL_CURVES ) )
        {
            oFiltered = *pShape;
            oFiltered.nCurveSegment = oHit.nPatch;
            oFiltered.nCurveAt = oHit.nU;
            if ( params.nCurveRoots > 0 && oHit.nPatch >= 0 )
            {
                const SCurveRecord &oCurve = CurveOf( oFiltered );

                if ( oCurve.nFirstRoot >= 0 )
                    oFiltered.nCurveRoot = oCurve.nFirstRoot + ( ( oHit.nPatch - oCurve.nFirstSegment ) / ( oCurve.nPoints - 1 ) ) + 1;
            }
            pShape = &oFiltered;
        }
        else if ( ( params.nMaterialKinds & ( 1 << MATERIAL_HAIR ) ) && ! bProbe )
        {
                // A hair material on a shape that is no strand: where across
                // one of its combed hairs the ray fell, the same for all of
                // the shading's questions (CHairMaterial::Frame).
            GMaterialSet oHairSet = SetOf( *pShape, nTriangle );
            bool         bHair = false;

            for ( int nMaterial = 0; nMaterial < oHairSet.nCount; nMaterial++ )
                bHair = bHair || IsMaterial( params.pMaterials[ oHairSet.nFirst + nMaterial ].nKind, MATERIAL_HAIR );
            if ( bHair )
            {
                float nU;
                float nV;

                SamplePointF( oRay.oSample, nDepth, PURPOSE_HAIR + 2, nU, nV );
                oFiltered = *pShape;
                oFiltered.nHairAcross = ( 2.0f * nU ) - 1.0f;
                pShape = &oFiltered;
            }
        }

        V3            oNormal = NormalAt( *pShape, nTriangle, oPoint, oRay.oDirection, oHit.nPatch, oHit.nU, oHit.nV );

            // The ray's footprint here, for the textures to average over
            // (CObjects::Shade), if the scene filters them: kept on a copy of
            // the shape.
        if ( params.bTextureFiltering && ! bProbe && ! ( params.nCurveRoots > 0 && pShape->nCurveRoot > 0 ) )
        {
            if ( pShape != &oFiltered )
                oFiltered = *pShape;
            SetFootprint( oRay, oFiltered, nTriangle, oPoint, oNormal );
            pShape = &oFiltered;
        }

        const GShape &oShape = *pShape;

        BumpNormal( oShape, nTriangle, oPoint, oRay.oDirection, oNormal );

            // A camera ray's first surface fills in its sample's passes.
        if ( pPass && ! pPass->bHit && oRay.nKind == KIND_CAMERA )
            FillPass( *pPass, oRay, oShape, nTriangle, oPoint, oNormal );

            // Lit by the lights and glowing objects, then the path's next
            // bounce.
        C3 oDirect = DirectLight( oRay, nDepth, nShape, oShape, nTriangle, oPoint, oNormal, pnCounts, bProbe );

        oPixel = Add( oPixel, Mul( oRay.oWeight, oDirect ) );
            // Photon mapped caustics (2026-alpha-0.39.3), as the CPU adds them
            // after the light it gathers.
        if ( ! params.bPath && params.nPhotons > 0 )
            oPixel = Add( oPixel, Mul( oRay.oWeight, CausticLight( oRay, oShape, nTriangle, oPoint, oNormal, bProbe ) ) );
        if ( bProbe )
            return;
        PathBounce( oRay, nDepth, nShape, oShape, nTriangle, oPoint, oNormal, oStack, nTop );

            // The materials that need no light: mirrors, glass, glow (a
            // glow that lights the scene is left out of a path off a matte
            // surface, which had it already).
        bool bGlowSkipped = oRay.bPathDiffuse && oShape.nGlowSamples > 0;

        GMaterialSet oSet = SetOf( oShape, nTriangle );

        for ( int nMaterial = 0; nMaterial < oSet.nCount; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oSet.nFirst + nMaterial ];

            if ( Influence( oMaterial, oShape, nTriangle, oPoint ) == 0.0f )
                continue;
                // A ray gathering bounced light wants only what glows
                // (ambient too), and that only where the object doesn't
                // light the scene itself, which lit the gathering surface
                // already: no reflections or refraction (CObjects::Shade).
            if ( oRay.bGather && ( oShape.nGlowSamples > 0 ||
                                   ( ! IsMaterial( oMaterial.nKind, MATERIAL_GLOW ) && ! IsMaterial( oMaterial.nKind, MATERIAL_AMBIENT ) && ! IsMaterial( oMaterial.nKind, MATERIAL_LAYERED ) &&
                                     ! IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) ) ) )
                continue;
            if ( IsMaterial( oMaterial.nKind, MATERIAL_LAYERED ) )
            {
                LayeredView( oRay, nDepth, nShape, nTriangle, oShape, oPoint, oNormal, oMaterial, bGlowSkipped, oPixel, oStack, nTop );
                continue;
            }
            if ( IsMaterial( oMaterial.nKind, MATERIAL_SUBSURFACE ) )
            {
                SubsurfaceView( oRay, nDepth, nShape, nTriangle, oShape, oPoint, oNormal, oMaterial, oStack, nTop, pnCounts );
                continue;
            }
            if ( IsMaterial( oMaterial.nKind, MATERIAL_HAIR ) )
            {
                HairView( oRay, nDepth, nShape, nTriangle, oShape, oPoint, oNormal, oMaterial, oPixel, oStack, nTop, pnCounts );
                continue;
            }
            if ( ! params.bPath && IsMaterial( oMaterial.nKind, MATERIAL_AMBIENT ) )
            {
                    // Ray's own integrator (2026-alpha-0.39.1): the stand-in
                    // for light bounced between surfaces, its color
                    // (CAmbientMaterial::GetColor), which a path leaves out.
                ViewMaterial( oRay, nDepth, nShape, nTriangle, oShape, oPoint, oNormal, oMaterial, Color<float>( 1.0f, 1.0f, 1.0f ), 1.0f,
                              bGlowSkipped, oPixel, oStack, nTop );
                continue;
            }
            if ( ! params.bPath && IsMaterial( oMaterial.nKind, MATERIAL_PRINTED ) )
            {
                    // Its parts' own views about the bead's tilted normal
                    // (CPrintedMaterial::GetColor): an ambient part's color,
                    // a mirror's or glass's ray on.
                V3    oTilted = PrintedNormal( oMaterial, oShape, nTriangle, oPoint, oNormal );
                float nPrinted = Influence( oMaterial, oShape, nTriangle, oPoint );

                for ( int nPart = 0; nPart < oMaterial.nBases; nPart++ )
                    ViewMaterial( oRay, nDepth, nShape, nTriangle, oShape, oPoint, oTilted, params.pMaterials[ oMaterial.nFirstBase + nPart ],
                                  Color<float>( nPrinted, nPrinted, nPrinted ), fabsf( nPrinted ), bGlowSkipped, oPixel, oStack, nTop );
                continue;
            }

            float nInfluence = oRay.nInfluence * fabsf( Influence( oMaterial, oShape, nTriangle, oPoint ) );

            if ( IsMaterial( oMaterial.nKind, MATERIAL_GLOW ) )
            {
                if ( bGlowSkipped )
                    continue;

                float nIntensity = GlowEdge<float>( oMaterial.nIntensity, oMaterial.nEdge, Sub( oPoint, oRay.oOrigin ), oNormal );

                oPixel = Add( oPixel, Mul( oRay.oWeight, Scale( Scale( ColorOf( oMaterial, oShape, nTriangle, oPoint ), nIntensity ), Influence( oMaterial, oShape, nTriangle, oPoint ) ) ) );
            }
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_REFLECTIVE ) )
            {
                V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
                V3       oUnit = Normalized( oNormal );
                V3       oReflection = MirrorDirection<float>( oView, oUnit );
                SPending oReflect;

                if ( MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ) > 0.0f )
                {
                    float nU;
                    float nV;

                    SamplePointF( oRay.oSample, nDepth, PURPOSE_REFLECT, nU, nV );
                    oReflection = RoughMirror<float>( oView, oUnit, oReflection, MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ), nU, nV );
                }

                C3 oWeight = Scale( oRay.oWeight, Influence( oMaterial, oShape, nTriangle, oPoint ) );

                if ( oMaterial.bFilter )
                    oWeight = Mul( oWeight, ColorOf( oMaterial, oShape, nTriangle, oPoint ) );
                oReflect.oOrigin = oPoint;
                oReflect.oDirection = Normalized( oReflection );
                oReflect.oWeight = oWeight;
                oReflect.nInfluence = nInfluence;
                oReflect.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFLECT );
                oReflect.nDepth = nDepth;
                oReflect.nBounce = oRay.nBounce;
                oReflect.bPathDiffuse = 0;
                oReflect.nDenyShape = nShape;
                oReflect.nDenyTriangle = nTriangle;
                oReflect.nInsideShape = -1;
                oReflect.nInsideTriangle = -1;
                oReflect.nKind = KIND_REFLECTION;
                Push( oStack, nTop, oReflect, oRay );
            }
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_PBR ) )
            {
                    // A metallic-roughness surface's clear reflection
                    // (CPbrMaterial::GetColor without a light).
                V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
                V3       oFacing = Normalized( oNormal );
                float    nRoughness = ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 1 ], oShape, nTriangle, oPoint );
                float    nAlpha = nRoughness * nRoughness;
                V3       oMicro;
                SPending oReflect;

                if ( Dot( oFacing, oView ) > 0.0f )
                    oFacing = Scale( oFacing, -1.0f );
                oMicro = oFacing;
                if ( nAlpha > 0.0f )
                {
                    float nU;
                    float nV;

                    SamplePointF( oRay.oSample, nDepth, PURPOSE_REFLECT, nU, nV );
                    oMicro = MetalMicro<float>( oView, oFacing, nAlpha, nU, nV );
                }

                float anF[ 3 ];
                float nDielectric;
                float nCos;
                float nMost = PbrMirror<float>( oView, oMicro, ColorOf( oMaterial, oShape, nTriangle, oPoint ),
                                                ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 0 ], oShape, nTriangle, oPoint ),
                                                ScalarAt( params.pScalars[ oMaterial.nFirstScalar + 2 ], oShape, nTriangle, oPoint ), anF, nDielectric, nCos );

                if ( nMost <= 0.0f )
                    continue;
                oReflect.oOrigin = oPoint;
                oReflect.oDirection = Normalized( Sub( oView, Scale( oMicro, 2.0f * Dot( oMicro, oView ) ) ) );
                oReflect.oWeight = Mul( Scale( oRay.oWeight, Influence( oMaterial, oShape, nTriangle, oPoint ) ), Color<float>( anF[ 0 ], anF[ 1 ], anF[ 2 ] ) );
                oReflect.nInfluence = nInfluence * nMost;
                oReflect.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFLECT );
                oReflect.nDepth = nDepth;
                oReflect.nBounce = oRay.nBounce;
                oReflect.bPathDiffuse = 0;
                oReflect.nDenyShape = nShape;
                oReflect.nDenyTriangle = nTriangle;
                oReflect.nInsideShape = -1;
                oReflect.nInsideTriangle = -1;
                oReflect.nKind = KIND_REFLECTION;
                Push( oStack, nTop, oReflect, oRay );
            }
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_METAL ) )
            {
                    // A conductor (CMetalMaterial): the mirror direction about
                    // its facing normal, or a microfacet when rough, each
                    // color weighed by the metal's Fresnel reflectance there.
                V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
                V3       oFacing = Normalized( oNormal );
                V3       oMicro;
                SPending oReflect;

                if ( Dot( oFacing, oView ) > 0.0f )
                    oFacing = Scale( oFacing, -1.0f );
                oMicro = oFacing;
                if ( MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ) > 0.0f )
                {
                    float nU;
                    float nV;

                    SamplePointF( oRay.oSample, nDepth, PURPOSE_REFLECT, nU, nV );
                    oMicro = MetalMicro<float>( oView, oFacing, MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ), nU, nV );
                }

                V3    oReflection = Sub( oView, Scale( oMicro, 2.0f * Dot( oMicro, oView ) ) );
                float nCos = -Dot( oMicro, oView );
                C3    oTint = ColorOf( oMaterial, oShape, nTriangle, oPoint );
                C3    oShare = Color<float>( ConductorReflectance<float>( nCos, oMaterial.anN[ 0 ], oMaterial.anK[ 0 ] ) * oTint.r,
                                             ConductorReflectance<float>( nCos, oMaterial.anN[ 1 ], oMaterial.anK[ 1 ] ) * oTint.g,
                                             ConductorReflectance<float>( nCos, oMaterial.anN[ 2 ], oMaterial.anK[ 2 ] ) * oTint.b );

                oReflect.oOrigin = oPoint;
                oReflect.oDirection = Normalized( oReflection );
                oReflect.oWeight = Mul( Scale( oRay.oWeight, Influence( oMaterial, oShape, nTriangle, oPoint ) ), oShare );
                oReflect.nInfluence = nInfluence;
                oReflect.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFLECT );
                oReflect.nDepth = nDepth;
                oReflect.nBounce = oRay.nBounce;
                oReflect.bPathDiffuse = 0;
                oReflect.nDenyShape = nShape;
                oReflect.nDenyTriangle = nTriangle;
                oReflect.nInsideShape = -1;
                oReflect.nInsideTriangle = -1;
                oReflect.nKind = KIND_REFLECTION;
                Push( oStack, nTop, oReflect, oRay );
            }
            else if ( IsMaterial( oMaterial.nKind, MATERIAL_TRANSPARENT ) )
            {
                    // Dispersive glass bends each wavelength its own way
                    // (CTransparentMaterial::GetColor): a ray in every
                    // channel goes on as three, red, green and blue, each
                    // keeping only its own channel of what it sees, or
                    // traced spectrally as four single wavelengths, each
                    // weighed by how it looks. From here on each stays in
                    // its channel.
                bool    bSplit = ( oMaterial.nAbbe > 0.0f && oRay.nChannel == CHANNEL_ALL );
                int     nParts = bSplit ? ( params.bSpectral ? SPECTRUM_PARTS : 3 ) : 1;
                double  nWhere = ( bSplit && params.bSpectral ) ? WavelengthOffset( oRay ) : 0.0;

                for ( int nPart = 0; nPart < nParts; nPart++ )
                {
                    SPending oSplit = oRay;
                    C3       oPartWeight = Color<float>( 1.0f, 1.0f, 1.0f );

                    if ( bSplit && params.bSpectral )
                    {
                        oSplit.nChannel = SpectralPart( nPart, nWhere, oPartWeight );
                        oPartWeight = Scale( oPartWeight, 1.0f / (float)SPECTRUM_PARTS );
                    }
                    else if ( bSplit )
                    {
                        oSplit.nChannel = CHANNEL_RED + nPart;
                        oPartWeight = Color<float>( ( nPart == 0 ) ? 1.0f : 0.0f, ( nPart == 1 ) ? 1.0f : 0.0f, ( nPart == 2 ) ? 1.0f : 0.0f );
                    }

                    float    nGlassIndex = DispersedIndex<float>( MaterialIndex( oMaterial, oShape, nTriangle, oPoint ), oMaterial.nAbbe, oSplit.nChannel );
                    V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
                    V3       oUnit = Normalized( oNormal );
                    bool     bLeaving = ( oRay.nInsideShape == nShape && oRay.nInsideTriangle == nTriangle );
                    V3       oTransmit;
                    bool     bPasses = Refract<float>( oView, oUnit, nGlassIndex, oTransmit );
                    SPending oThrough;

                    if ( MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ) > 0.0f )
                    {
                        float nU;
                        float nV;
                        V3    oRough;

                        SamplePointF( oRay.oSample, nDepth, PURPOSE_REFRACT, nU, nV );

                        V3    oMicro = Microfacet<float>( oUnit, MaterialRoughness( oMaterial, oShape, nTriangle, oPoint ), nU, nV );
                        float nSide = Dot( oUnit, oView );

                        if ( ( Dot( oMicro, oView ) > 0.0f ) == ( nSide > 0.0f ) )
                        {
                            bool  bRoughPasses = Refract<float>( oView, oMicro, nGlassIndex, oRough );
                            float nOut = Dot( oUnit, oRough );

                            if ( bRoughPasses ? ( ( nOut > 0.0f ) == ( nSide > 0.0f ) ) : ( ( nOut > 0.0f ) != ( nSide > 0.0f ) ) )
                            {
                                oTransmit = oRough;
                                bPasses = bRoughPasses;
                            }
                        }
                    }

                    C3 oWeight = Mul( Mul( Scale( oRay.oWeight, Influence( oMaterial, oShape, nTriangle, oPoint ) ), ColorOf( oMaterial, oShape, nTriangle, oPoint ) ),
                                      oPartWeight );

                    if ( bLeaving && oMaterial.bVolume )
                        oWeight = Mul( oWeight, VolumeThrough( oMaterial, oShape, nTriangle, oRay, nDepth, oPoint ) );
                    else if ( bLeaving && oMaterial.nAttenuationDistance > 0.0f )
                        oWeight = Mul( oWeight, Attenuation<float>( LoadC( oMaterial.anAttenuation ),
                                                                    Magnitude( Sub( oPoint, oRay.oOrigin ) ) + TRANSMIT_STEP,
                                                                    oMaterial.nAttenuationDistance ) );
                    oThrough.oOrigin = Add( oPoint, Scale( oTransmit, TRANSMIT_STEP ) );
                    oThrough.oDirection = Normalized( oTransmit );
                    oThrough.oWeight = oWeight;
                    oThrough.nInfluence = nInfluence;
                    oThrough.oSample = Inherit( oRay.oSample, nDepth, PURPOSE_REFRACT );
                    oThrough.nDepth = nDepth;
                    oThrough.nBounce = oRay.nBounce;
                    oThrough.bPathDiffuse = 0;
                    oThrough.nDenyShape = -1;
                    oThrough.nDenyTriangle = -1;
                    oThrough.nInsideShape = ( bLeaving != bPasses ) ? nShape : -1;
                    oThrough.nInsideTriangle = ( bLeaving != bPasses ) ? nTriangle : -1;
                    oThrough.nKind = KIND_REFRACTION;
                    Push( oStack, nTop, oThrough, oSplit );
                }
            }
        }
            // Ray's own integrator's gathered bounce light (2026-alpha-0.39.2):
            // pushed last, so it gathers before what else the surface made.
        if ( ! params.bPath && oRay.nBounce < params.nIndirectBounces )
            GatherStart( oRay, nDepth, nShape, oShape, nTriangle, oPoint, oNormal, aoFrames, oStack, nTop );
    }
}

    // Whether a host-made camera ray was blocked by the lens (its channel
    // number is negative).
__device__ __forceinline__ bool LensBlocked( const float *pnPrimary, int nPixel, int nRays, int nRay, int nChannels, int nChannel )
{
    return pnPrimary[ ( ( ( (size_t)nPixel * nRays ) + nRay ) * nChannels + nChannel ) * 8 + 7 ] < 0.0f;
}

    // One camera ray through (nImageX, nImageY) and everything it leads to
    // (its channels, through a real lens), its color clamped.
__device__ C3 CameraRay( int nPixel, int nRays, int nRay, double nImageX, double nImageY, int nSampleIndex, int nSampleCount, SStack &oStack,
                         unsigned long long *pnCounts, SPassSample *pPass )
{
        // Gathering points' targets, a bounce deep each (GatherStart).
    SGatherFrame aoFrames[ MOST_GATHERS ];
    SGatherClamp oClamp;
    double nWidth = (double)params.nWidth;
    double nHeight = (double)params.nHeight;
    float  nScreenX = (float)( ( ( nImageX * 2.0 ) / nWidth ) - 1.0 );
    float  nScreenY = (float)( 1.0 - ( ( nImageY * 2.0 ) / nHeight ) );
    V3     oDirection = Add( Add( Load3( params.anForward ), Scale( Load3( params.anRight ), nScreenX * params.nHalfWidth ) ),
                             Scale( Load3( params.anTop ), nScreenY * params.nHalfHeight ) );
    C3       oColor = Color<float>( 0.0f, 0.0f, 0.0f );
    double   nPixelX = floor( nImageX );
    double   nPixelY = floor( nImageY );
    uint64_t nKey = PixelKey( (int)nPixelX, (int)nPixelY );

    Normalize( oDirection );

        // The sample's time in the shutter (CRay::ShutterTime), and, traced
        // spectrally through a chromatic lens, where its wavelengths fall
        // (CRay::WavelengthOffset).
    uint64_t nSampleKey = ( params.nNoiseSeed == 0 ) ? nKey : Mix( nKey ^ params.nNoiseSeed );
    double   dSampleU = nImageX - nPixelX;
    double   dSampleV = nImageY - nPixelY;
    double   dTime = 0.0;
    double   nWhere = 0.0;
    bool     bSpectral = ( params.nChannels == SPECTRUM_PARTS );

    if ( ! ( nSampleCount > 0 && nSampleIndex >= 0 && nSampleIndex < nSampleCount ) )
        nSampleIndex = nSampleCount = 0;     // as CRay::SetSampleIndex keeps it
    if ( params.bMotion )
        dTime = SampleStratum<double>( nSampleKey, PURPOSE_SHUTTER, (uint32_t)nSampleIndex, (uint32_t)nSampleCount, dSampleU, dSampleV, 7, false );
    if ( bSpectral )
        nWhere = SampleStratum<double>( nSampleKey, PURPOSE_WAVELENGTH, (uint32_t)nSampleIndex, (uint32_t)nSampleCount, dSampleU, dSampleV, 1,
                                        true );

        // Through a real lens, the camera's ray for each channel was made on
        // the host (CCamera::PrimaryRay); a chromatic lens's three each keep
        // only their own channel of what they see.
    for ( int nChannel = 0; nChannel < params.nChannels; nChannel++ )
    {
        SPending oCamera;
        int      nTop = 0;
        C3       oSeen = Color<float>( 0.0f, 0.0f, 0.0f );
        float    nWeight = 1.0f;

        oCamera.oOrigin = Load3( params.anPosition );
        oCamera.oDirection = oDirection;
        bool bBlocked = false;

        if ( params.bLens )
        {
                // A real lens, traced here in float by the CPU's own lens
                // code (SharedLens.h).
            TLensView<float> oView;
            float            anFrom[ 3 ], anGo[ 3 ], nLensWeight;

            oView.pLens = params.pLens;
            oView.pSurfaces = params.pLensSurfaces;
            oView.pPupils = params.pLensPupils;
            for ( int nSlot = 0; nSlot < 4; nSlot++ )
                oView.apPass[ nSlot ] = params.apLensPass[ nSlot ];
            bBlocked = ! LensCameraRay( oView, nImageX, nImageY, nWidth, nHeight, ( params.nChannels == 3 ) ? nChannel + 1 : 0, anFrom, anGo,
                                        nLensWeight );
            oCamera.oOrigin = Vec3<float>( anFrom[ 0 ], anFrom[ 1 ], anFrom[ 2 ] );
            oCamera.oDirection = Vec3<float>( anGo[ 0 ], anGo[ 1 ], anGo[ 2 ] );
            nWeight = nLensWeight;
        }
        else if ( params.pPrimary )
        {
            const float *pnRay = params.pPrimary + ( ( ( (size_t)nPixel * nRays ) + nRay ) * params.nChannels + nChannel ) * 8;

            oCamera.oOrigin = Load3( pnRay );
            oCamera.oDirection = Load3( pnRay + 3 );
            nWeight = pnRay[ 6 ];
        }
            // A camera that moves over the shutter starts the ray from
            // where it is at the sample's time (CRay::MoveOrigin).
        if ( dTime != 0.0 )
            oCamera.oOrigin = Add( oCamera.oOrigin, Scale( Load3( params.anMove ), (float)dTime ) );
        oCamera.dTime = dTime;
        oCamera.nSampleIndex = nSampleIndex;
        oCamera.nSampleCount = nSampleCount;

        C3 oPartWeights = Color<float>( 1.0f, 1.0f, 1.0f );

        oCamera.nChannel = bSpectral ? SpectralPart( nChannel, nWhere, oPartWeights ) : ( params.nChannels == 3 ) ? nChannel + 1 : CHANNEL_ALL;
        oCamera.oWeight = Color<float>( 1.0f, 1.0f, 1.0f );
            // A ray the lens blocks has no influence: it traces as black.
        oCamera.nInfluence = ( bBlocked || ( params.pPrimary && LensBlocked( params.pPrimary, nPixel, nRays, nRay, params.nChannels, nChannel ) ) )
                                 ? 0.0f : 1.0f;
        oCamera.oSample.nKey = nSampleKey;
        oCamera.oSample.nU = dSampleU;
        oCamera.oSample.nV = dSampleV;
        oCamera.nDepth = 0;
        oCamera.nBounce = 0;
        oCamera.bPathDiffuse = 0;
        oCamera.nDenyShape = -1;
        oCamera.nDenyTriangle = -1;
        oCamera.nInsideShape = -1;
        oCamera.nInsideTriangle = -1;
        oCamera.nKind = KIND_CAMERA;
        oCamera.nConeWidth = 0.0f;
        oCamera.nConeSpread = params.nConeSpread;
        oStack.aoNear[ nTop++ ] = oCamera;
        for ( int nLevel = 0; nLevel <= MOST_GATHERS; nLevel++ )
        {
            oClamp.aoSum[ nLevel ] = Color<float>( 0.0f, 0.0f, 0.0f );
            oClamp.abPending[ nLevel ] = false;
        }
        while ( nTop > 0 )
        {
            SPending oNext = StackAt( oStack, --nTop );

            if ( oNext.nKind == KIND_GATHER )
                GatherNext( oNext, aoFrames, oStack, nTop, oClamp, oSeen );
            else
                TraceOne( oNext, GatherTarget( oClamp, oNext.bGather ? oNext.nBounce : 0, oSeen ), oStack, nTop, pnCounts, pPass, aoFrames );
        }
            // (A point whose last ray the stack had no room for.)
        for ( int nLevel = MOST_GATHERS; nLevel >= 1; nLevel-- )
            GatherFold( oClamp, nLevel, oSeen );
        if ( bSpectral )
        {
                // Each wavelength weighed by how it looks, the four averaged
                // (CTileTracer).
            oColor.r += oSeen.r * oPartWeights.r * nWeight;
            oColor.g += oSeen.g * oPartWeights.g * nWeight;
            oColor.b += oSeen.b * oPartWeights.b * nWeight;
            if ( nChannel == SPECTRUM_PARTS - 1 )
                oColor = Scale( oColor, 1.0f / (float)SPECTRUM_PARTS );
        }
        else if ( params.nChannels == 1 )
            oColor = ( nWeight != 1.0f ) ? Scale( oSeen, nWeight ) : oSeen;
        else if ( nChannel == 0 )
            oColor.r = oSeen.r * nWeight;
        else if ( nChannel == 1 )
            oColor.g = oSeen.g * nWeight;
        else
            oColor.b = oSeen.b * nWeight;
    }
    if ( params.nClamp > 0.0f )
    {
        oColor.r = fminf( oColor.r, params.nClamp );
        oColor.g = fminf( oColor.g, params.nClamp );
        oColor.b = fminf( oColor.b, params.nClamp );
    }
    return oColor;
}

    // One thread a pixel: every ray of its sampler, averaged; the adaptive
    // sampler's until the pixel settles (CAdaptiveSampler, SharedAdaptive.h).
static __forceinline__ __device__ void TraceSlot( int nSlot )
{
    int   nPixel = nSlot;
    int   nX;
    int   nY;

        // A tile's pixels go in blocks of 8 by 4 rather than row by row
        // (1.1.2), so the 32 threads the GPU runs in step look at one spot
        // and their rays take much the same way. (Not with photon mapped
        // caustics, which are slower for it: docs/performance.md.) A tile's
        // last blocks may be narrower, or lower.
    if ( params.nPhotons == 0 && ! params.pActive && ! params.pPixels )
    {
        int nBand = nSlot / ( params.nTileWidth * 4 );
        int nLeft = nSlot - nBand * params.nTileWidth * 4;
        int nHigh = params.nTileHeight - nBand * 4;

        nHigh = ( nHigh < 4 ) ? nHigh : 4;

        int nBlock = nLeft / ( 8 * nHigh );
        int nWide = params.nTileWidth - nBlock * 8;

        nWide = ( nWide < 8 ) ? nWide : 8;
        nLeft -= nBlock * 8 * nHigh;
        nPixel = ( nBand * 4 + nLeft / nWide ) * params.nTileWidth + nBlock * 8 + nLeft % nWide;
        nSlot = nPixel;
    }

        // A round of the adaptive sampler through a lens: the pixels still
        // settling.
    if ( params.pActive )
    {
        if ( nSlot >= params.nActive )
            return;
        nPixel = params.pActive[ nSlot ];
    }
    if ( params.pPixels )
    {
        if ( nPixel >= params.nPixels )
            return;
        nX = params.pPixels[ nPixel * 2 ];
        nY = params.pPixels[ nPixel * 2 + 1 ];
    }
    else
    {
        if ( nPixel >= params.nTileWidth * params.nTileHeight )
            return;
        nX = params.nLeft + ( nPixel % params.nTileWidth );
        nY = params.nTop + ( nPixel / params.nTileWidth );
    }

    unsigned long long anCounts[ COUNT_KINDS ];
    SStack             oStack;
    float             *pnOut = params.pColors + (size_t)nPixel * 3;

    for ( int nKind = 0; nKind < COUNT_KINDS; nKind++ )
        anCounts[ nKind ] = 0;
        // One loop for every sampler, so the tracer is compiled once: the
        // stratified, none and corners samplers' fixed rays, or the adaptive
        // sampler's until the pixel settles (CAdaptiveSampler,
        // SharedAdaptive.h).
    int            nRays = ( params.nGrid > 0 ) ? params.nGrid * params.nGrid : ( params.nGrid < 0 ) ? 5 : 1;
    uint64_t       nPixelKey = StratifiedPixelKey( params.nSeedKey, nX, nY );
    C3             oSum = Color<float>( 0.0f, 0.0f, 0.0f );
    SAdaptiveState oState;
    double         dShiftU = 0.0;
    double         dShiftV = 0.0;

    int            nFirstRay = 0;
    int            nLastRay = 0x7fffffff;
    bool           bSettled = false;

    if ( params.bAdaptive )
    {
        nRays = 1;
        AdaptiveStart( oState );
        AdaptiveShift( params.nSeedKey, nX, nY, dShiftU, dShiftV );
        if ( params.nRoundRays > 0 )
        {
                // Through a lens, a round's rays, which the host made (eight
                // numbers each, nRoundRays a pixel), on from the pixel's sums.
            nRays = params.nRoundRays;
            nFirstRay = params.nRoundFirst;
            nLastRay = nFirstRay + params.nRoundRays;
            if ( nFirstRay > 0 )
                oState = params.pAdaptiveStates[ nPixel ];
        }
    }
    for ( int nRay = nFirstRay; nRay < nLastRay; nRay++ )
    {
            // Where the ray falls in its pixel (the sampler's point).
        double dU;
        double dV;

        if ( params.bAdaptive )
            AdaptivePoint( dShiftU, dShiftV, nRay, dU, dV );
        else if ( nRay >= nRays )
            break;
        else if ( params.nGrid > 0 )
            StratifiedPoint( nPixelKey, nRay, params.nGrid, dU, dV );
        else if ( params.nGrid < 0 && nRay < 4 )
        {
                // The "corners" sampler: each corner (its rays traced again
                // by each pixel sharing it, as they come out the same).
            dU = (double)( nRay & 1 );
            dV = (double)( nRay >> 1 );
        }
        else
            dU = dV = 0.5;      // the pixel's middle

        SPassSample oPass;

        oPass.bHit = false;

            // Which of the pixel's samples it is, of how many, as the
            // sampler tells the ray (CRay::SetSampleIndex): the stratified
            // sampler's cell, the adaptive sampler's ray of its most.
        int nSampleIndex = nRay;
        int nSampleCount = params.bAdaptive ? params.nAdaptiveMaximum : ( params.nGrid > 0 ) ? params.nGrid * params.nGrid : 0;
        C3  oColor = CameraRay( nSlot, nRays, nRay - nFirstRay, nX + dU, nY + dV, nSampleIndex, nSampleCount, oStack, anCounts,
                                params.pPasses ? &oPass : NULL );

        if ( params.pPasses )
        {
            double *pnPass = params.pPasses + (size_t)nPixel * 9;

            pnPass[ 7 ] += 1.0;
            if ( oPass.bHit )
            {
                pnPass[ 0 ] += oPass.oAlbedo.r;
                pnPass[ 1 ] += oPass.oAlbedo.g;
                pnPass[ 2 ] += oPass.oAlbedo.b;
                pnPass[ 3 ] += oPass.oNormal.x;
                pnPass[ 4 ] += oPass.oNormal.y;
                pnPass[ 5 ] += oPass.oNormal.z;
                pnPass[ 6 ] += oPass.nDepth;
                pnPass[ 8 ] += 1.0;
            }
        }

        if ( ! params.bAdaptive )
        {
                // Each sample's channels kept to 0 up to 65536, as the CPU's
                // pixel sums keep them (CPixelAccumulator::Add): a spectral
                // sample can come out below zero.
            oColor.r = ( oColor.r > 0.0f ) ? fminf( oColor.r, 65536.0f ) : 0.0f;
            oColor.g = ( oColor.g > 0.0f ) ? fminf( oColor.g, 65536.0f ) : 0.0f;
            oColor.b = ( oColor.b > 0.0f ) ? fminf( oColor.b, 65536.0f ) : 0.0f;
            oSum = Add( oSum, oColor );
        }
        else if ( AdaptiveAdd( oState, (double)oColor.r, (double)oColor.g, (double)oColor.b, params.nAdaptiveMinimum, params.nAdaptiveMaximum,
                               params.dAdaptiveThreshold, params.bAdaptiveChannels != 0, params.pAdaptiveFactor ) )
        {
            bSettled = true;
            break;
        }
    }
    if ( params.bAdaptive && params.nRoundRays > 0 )
    {
        params.pSettled[ nPixel ] = bSettled ? 1 : 0;
        if ( ! bSettled )
            params.pAdaptiveStates[ nPixel ] = oState;
    }
    if ( params.bAdaptive && ( bSettled || params.nRoundRays == 0 ) )
    {
        pnOut[ 0 ] = (float)( oState.adSum[ 0 ] / oState.nRays );
        pnOut[ 1 ] = (float)( oState.adSum[ 1 ] / oState.nRays );
        pnOut[ 2 ] = (float)( oState.adSum[ 2 ] / oState.nRays );
    }
    else if ( ! params.bAdaptive )
    {
        float nShare = 1.0f / (float)nRays;

        pnOut[ 0 ] = oSum.r * nShare;
        pnOut[ 1 ] = oSum.g * nShare;
        pnOut[ 2 ] = oSum.b * nShare;
    }
    if ( oStack.nBlock >= 0 )
        atomicExch( &params.pStackTaken[ oStack.nBlock ], 0u );
    for ( int nKind = 0; nKind < COUNT_KINDS; nKind++ )
    {
        if ( anCounts[ nKind ] )
            atomicAdd( &params.pCounts[ nKind ], anCounts[ nKind ] );
    }
}

extern "C" __global__ void __raygen__pixel( void )
{
    unsigned int nThreads = optixGetLaunchDimensions().x;
    unsigned int nOwn = optixGetLaunchIndex().x;
    unsigned int nMost = ( params.nPull > 0 ) ? (unsigned int)params.nPull : 0u;
    bool         bOwn = true;

        // A thread a pixel; or, where pixels are slow, fewer threads than
        // pixels (1.3.0). A thread then takes its own, every nThreads-th
        // from its index, so the 32 the GPU runs in step keep to one block
        // of pixels after another; and then any still waiting, from the end,
        // where the slowest threads' last are. (One call of TraceSlot: each
        // would be compiled into the program whole.)
    for ( ;; )
    {
        unsigned int nSlot = nOwn;

        if ( nMost > 0u )
        {
            if ( bOwn )
            {
                if ( nOwn >= nMost )
                {
                    bOwn = false;
                    continue;
                }
                nOwn += nThreads;
            }
            else
            {
                unsigned int nTaken = atomicAdd( params.pNext, 1u );

                if ( nTaken >= nMost )
                    break;
                nSlot = nMost - 1u - nTaken;
            }
            if ( atomicExch( &params.pNext[ 1 + nSlot ], 1u ) != 0u )
                continue;
        }
        TraceSlot( (int)nSlot + params.nFirst );
        if ( nMost == 0u )
            break;
    }
}

    // A shape's nearest hit in (nMinimum, nLimit) along a ray (its own hit
    // test, one of the shared code's).
__device__ bool AnalyticHit( const GShape &oShape, const V3 &oFrom, const V3 &oDirection, float nMinimum, float nLimit, float &nT )
{
    bool bHit = false;

    if ( IsShape( oShape.nKind, SHAPE_SPHERE ) )
    {
        int nInside;

        bHit = SphereHit<float>( oFrom, oDirection, Load3( oShape.anCenter ), oShape.nRadius, nLimit, nT, nInside );
    }
    else if ( IsShape( oShape.nKind, SHAPE_PLANE ) )
        bHit = PlaneHit<float>( oFrom, oDirection, Load3( oShape.anCenter ), Load3( oShape.anNormal ), nLimit, nT );
    else if ( IsShape( oShape.nKind, SHAPE_BOX ) )
    {
        V3 aoAxes[ 3 ] = { Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ), Load3( oShape.anAxes + 6 ) };

        bHit = BoxHit<float>( oFrom, oDirection, Load3( oShape.anCenter ), aoAxes, oShape.anHalf, nLimit, nT );
    }
    else if ( IsShape( oShape.nKind, SHAPE_CONE ) )
        bHit = ConeHit<float>( oFrom, oDirection, Load3( oShape.anCenter ), Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ),
                               Load3( oShape.anAxes + 6 ), oShape.nHeight, oShape.nRadius, oShape.nTopRadius, oShape.nSlope, oShape.bCapped != 0,
                               nMinimum, nLimit, nT );
    else if ( IsShape( oShape.nKind, SHAPE_LOCAL ) )
    {
            // In its frame, with a unit direction (CLocalShape::Hit).
        float nLength = Magnitude( oDirection );
        float anOrigin[ 3 ];
        float anWay[ 3 ];
        float nUnitT;

        ToLocal<float>( oFrom, Load3( oShape.anCenter ), oShape.anAxes, anOrigin );
        DirectionToLocal<float>( oDirection, oShape.anAxes, anWay );
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anWay[ nAxis ] /= nLength;
        if ( nLength > 0.0f && IsLocal( oShape.nLocalKind, LOCAL_BEZIER ) )
        {
            double anFrom[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };
            double anGo[ 3 ] = { anWay[ 0 ], anWay[ 1 ], anWay[ 2 ] };
            double nAt, u, v;
            int    nPatch;

            if ( BezierHitFast( BezierView( oShape ), anFrom, anGo, (double)( nMinimum * nLength ), (double)( nLimit * nLength ), nAt, nPatch, u, v, false ) )
            {
                nT = (float)nAt / nLength;
                bHit = ( nT > nMinimum && nT < nLimit );
            }
        }
        else if ( nLength > 0.0f && IsLocal( oShape.nLocalKind, LOCAL_IMPLICIT ) )
        {
                // At size 1, as CFieldShape::LocalHit works it.
            float            nScale;
            TImplicit<float> oImplicit = ImplicitView( oShape, nScale );
            float            anFrom[ 3 ] = { anOrigin[ 0 ] / nScale, anOrigin[ 1 ] / nScale, anOrigin[ 2 ] / nScale };
            float            nLow = nMinimum * nLength, nHigh = nLimit * nLength;
            float            nAt;

            if ( ImplicitHit( oImplicit, anFrom, anWay, nLow / nScale, nHigh / nScale, nAt ) )
            {
                nAt *= nScale;
                if ( nAt > nLow && nAt < nHigh )
                {
                    nT = nAt / nLength;
                    bHit = ( nT > nMinimum && nT < nLimit );
                }
            }
        }
        else if ( nLength > 0.0f && IsLocal( oShape.nLocalKind, LOCAL_BLOB ) )
        {
                // At size 1, as CFieldShape::LocalHit works it.
            double       nScale;
            SBlob        oBlob = BlobView( oShape, nScale );
            SBlobEvent   aoEvents[ 2 * BLOB_GPU_BALLS ];
            double       anB[ BLOB_GPU_BALLS ], anC[ BLOB_GPU_BALLS ];
            int          anActive[ BLOB_GPU_BALLS + 1 ];
            SBlobScratch oScratch = { aoEvents, anB, anC, anActive };
            SBlobGpu     oBackend;
            double       anFrom[ 3 ] = { anOrigin[ 0 ] / nScale, anOrigin[ 1 ] / nScale, anOrigin[ 2 ] / nScale };
            double       anGo[ 3 ] = { anWay[ 0 ], anWay[ 1 ], anWay[ 2 ] };
            double       nLow = (double)( nMinimum * nLength ), nHigh = (double)( nLimit * nLength );
            double       nAt;

            if ( BlobHit( oBackend, oBlob, oScratch, anFrom, anGo, nLow / nScale, nHigh / nScale, nAt ) )
            {
                nAt *= nScale;
                if ( nAt > nLow && nAt < nHigh )
                {
                    nT = (float)nAt / nLength;
                    bHit = ( nT > nMinimum && nT < nLimit );
                }
            }
        }
        else if ( nLength > 0.0f && IsLocal( oShape.nLocalKind, LOCAL_LATHE ) )
        {
            SLatheRoots oRoots;
            double      anFrom[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };
            double      anGo[ 3 ] = { anWay[ 0 ], anWay[ 1 ], anWay[ 2 ] };
            double      nAt;

            if ( LatheHit( oRoots, LatheView( oShape ), anFrom, anGo, (double)( nMinimum * nLength ), (double)( nLimit * nLength ), nAt, false ) )
            {
                nT = (float)nAt / nLength;
                bHit = ( nT > nMinimum && nT < nLimit );
            }
        }
        else if ( nLength > 0.0f && LocalHitOf( oShape.nLocalKind, oShape.anLocal, anOrigin, anWay, nMinimum * nLength, nLimit * nLength, nUnitT ) )
        {
            nT = nUnitT / nLength;
            bHit = ( nT > nMinimum && nT < nLimit );
        }
    }
    return bHit;
}

    // A csg's first surface in (nMinimum, nLimit) along a ray (CCsg::Find):
    // every crossing of each part, found by asking the part again from just
    // past the one before, then walked in order until the solid's inside
    // changes. nLeaf is the part crossed there (the innermost, through
    // nested csgs) and bFlip whether its normal is turned inside out. Each
    // depth of nesting is its own function (no recursion).
enum { CSG_DEPTH = 3, CSG_CROSSINGS = 48, CSG_PART_CROSSINGS = 16 };

__device__ bool CsgInside( int nOperation, const unsigned char *abInside, int nParts )
{
    if ( nOperation == 0 )
    {
        for ( int n = 0; n < nParts; n++ )
            if ( abInside[ n ] )
                return true;
        return false;
    }
    if ( nOperation == 1 )
    {
        for ( int n = 0; n < nParts; n++ )
            if ( ! abInside[ n ] )
                return false;
        return true;
    }
    if ( ! abInside[ 0 ] )
        return false;
    for ( int n = 1; n < nParts; n++ )
        if ( abInside[ n ] )
            return false;
    return true;
}

template <int DEPTH>
__device__ bool CsgFind( const GShape &oCsg, const V3 &oOrigin, const V3 &oDirection, float nMinimum, float nLimit, float &nHitT, int &nHitLeaf,
                         bool &bHitFlip );

    // Where a ray enters a shape's box (0 if it starts in it), or -1 if it
    // misses it.
__device__ float CsgBoxEntry( const GShape &oShape, const V3 &oOrigin, const V3 &oDirection )
{
    float anOrigin[ 3 ] = { oOrigin.x, oOrigin.y, oOrigin.z };
    float anWay[ 3 ] = { oDirection.x, oDirection.y, oDirection.z };
    float nNear = 0.0f;
    float nFar = 1e30f;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        if ( anWay[ nAxis ] == 0.0f )
        {
            if ( anOrigin[ nAxis ] < oShape.anMinimum[ nAxis ] || anOrigin[ nAxis ] > oShape.anMaximum[ nAxis ] )
                return -1.0f;
            continue;
        }

        float nInverse = 1.0f / anWay[ nAxis ];
        float nT0 = ( oShape.anMinimum[ nAxis ] - anOrigin[ nAxis ] ) * nInverse;
        float nT1 = ( oShape.anMaximum[ nAxis ] - anOrigin[ nAxis ] ) * nInverse;

        nNear = fmaxf( nNear, fminf( nT0, nT1 ) );
        nFar = fminf( nFar, fmaxf( nT0, nT1 ) );
    }
    return ( nNear <= nFar ) ? nNear : -1.0f;
}

    // A csg's part's first crossing ahead. A sphere is tested about its
    // center, which float keeps steadier for a ray from far off than the
    // shared test's form (a crossing found from far off that the next probe,
    // from near, wouldn't find would leave the ray inside it).
template <int DEPTH>
__device__ bool CsgPartHit( int nPart, const V3 &oFrom, const V3 &oDirection, float &nT, int &nLeaf, bool &bFlip )
{
    const GShape &oPart = params.pShapes[ nPart ];

    if ( IsShape( oPart.nKind, SHAPE_CSG ) )
        return CsgFind<DEPTH - 1>( oPart, oFrom, oDirection, 0.0f, 1e30f, nT, nLeaf, bFlip );
    nLeaf = nPart;
    bFlip = false;
    if ( IsShape( oPart.nKind, SHAPE_SPHERE ) )
    {
        V3    oOff = Sub( oFrom, Load3( oPart.anCenter ) );
        float nA = Dot( oDirection, oDirection );
        float nB = Dot( oDirection, oOff );
        float nC = Dot( oOff, oOff ) - ( oPart.nRadius * oPart.nRadius );
        float nDet = ( nB * nB ) - ( nA * nC );

        if ( nDet < 0.0f || nA <= 0.0f )
            return false;

        float nRoot = sqrtf( nDet );
        float nQ = ( nB > 0.0f ) ? -( nB + nRoot ) : ( nRoot - nB );
        float nT1 = nC / nQ;
        float nT2 = nQ / nA;

        if ( nQ == 0.0f )
            nT1 = nT2 = 0.0f;
        if ( nT1 > nT2 )
        {
            float nSwap = nT1;

            nT1 = nT2;
            nT2 = nSwap;
        }
        nT = ( nT1 > 0.0f ) ? nT1 : nT2;
        return nT > 0.0f;
    }
    return AnalyticHit( oPart, oFrom, oDirection, 0.0f, 1e30f, nT );
}

template <int DEPTH>
__device__ bool CsgFind( const GShape &oCsg, const V3 &oOrigin, const V3 &oDirection, float nMinimum, float nLimit, float &nHitT, int &nHitLeaf,
                         bool &bHitFlip )
{
    float nLength = Magnitude( oDirection );

    if ( ! ( nLength > 0.0f ) || oCsg.nParts <= 0 || oCsg.nParts > CSG_CROSSINGS )
        return false;

    float         nFrom = nMinimum / nLength;
    float         nStep = oCsg.nCsgStep / nLength;
    float         anT[ CSG_CROSSINGS ];
    unsigned char anPart[ CSG_CROSSINGS ];
    int           anLeaf[ CSG_CROSSINGS ];
    unsigned char abFlip[ CSG_CROSSINGS ];
    unsigned char abInside[ CSG_CROSSINGS ];
    int           nCrossings = 0;

        // Every crossing of every part ahead of the ray's start.
    for ( int nPart = 0; nPart < oCsg.nParts; nPart++ )
    {
        int           nShape = params.pCsgParts[ oCsg.nFirstPart + nPart ];
        float         nAt = 0.0f;
        int           nCount = 0;
        float         nEntry = CsgBoxEntry( params.pShapes[ nShape ], oOrigin, oDirection );
        bool          bOutside = ( nEntry != 0.0f );

            // A ray that starts outside the part's box is outside the part,
            // and is asked first from just before the box (nearer the part,
            // where float is steadier).
        if ( nEntry < 0.0f )
        {
            abInside[ nPart ] = 0;
            if ( oCsg.nCsgOperation == 1 || ( oCsg.nCsgOperation == 2 && nPart == 0 ) )
                return false;
            continue;
        }
        if ( bOutside )
            nAt = fmaxf( 0.0f, nEntry - nStep );

        while ( nCount < CSG_PART_CROSSINGS )
        {
            float nT;
            int   nLeaf;
            bool  bFlip;

            if ( ! CsgPartHit<DEPTH>( nShape, Add( oOrigin, Scale( oDirection, nAt ) ), oDirection, nT, nLeaf, bFlip ) )
                break;

            float nCross = nAt + nT;

                // In order of where (then of which part), as they come: an
                // insertion, kept stable.
            if ( nCrossings < CSG_CROSSINGS )
            {
                int nPlace = nCrossings;

                while ( nPlace > 0 && anT[ nPlace - 1 ] > nCross )
                {
                    anT[ nPlace ] = anT[ nPlace - 1 ];
                    anPart[ nPlace ] = anPart[ nPlace - 1 ];
                    anLeaf[ nPlace ] = anLeaf[ nPlace - 1 ];
                    abFlip[ nPlace ] = abFlip[ nPlace - 1 ];
                    nPlace--;
                }
                anT[ nPlace ] = nCross;
                anPart[ nPlace ] = (unsigned char)nPart;
                anLeaf[ nPlace ] = nLeaf;
                abFlip[ nPlace ] = bFlip ? 1 : 0;
                nCrossings++;
            }
            nCount++;
            nAt = nCross + nStep;
        }
            // A ray from outside crosses in and out: an odd count lost a
            // grazing crossing's other half, so the last goes too. Not an
            // implicit surface's: its box cuts it open, so a ray may enter it
            // through the box's side with no crossing, as the CPU counts it.
        bool bCutOpen = ( IsShape( params.pShapes[ nShape ].nKind, SHAPE_LOCAL ) && IsLocal( params.pShapes[ nShape ].nLocalKind, LOCAL_IMPLICIT ) );

        if ( bOutside && ! bCutOpen && ( nCount & 1 ) )
        {
            for ( int nIndex = nCrossings - 1; nIndex >= 0; nIndex-- )
            {
                if ( anPart[ nIndex ] != (unsigned char)nPart )
                    continue;
                for ( int nMove = nIndex; nMove + 1 < nCrossings; nMove++ )
                {
                    anT[ nMove ] = anT[ nMove + 1 ];
                    anPart[ nMove ] = anPart[ nMove + 1 ];
                    anLeaf[ nMove ] = anLeaf[ nMove + 1 ];
                    abFlip[ nMove ] = abFlip[ nMove + 1 ];
                }
                nCrossings--;
                break;
            }
            nCount--;
        }
            // An odd number of crossings ahead: the ray starts inside.
        abInside[ nPart ] = (unsigned char)( nCount & 1 );
        if ( nCount == 0 && ( oCsg.nCsgOperation == 1 || ( oCsg.nCsgOperation == 2 && nPart == 0 ) ) )
            return false;
    }

    bool bInside = CsgInside( oCsg.nCsgOperation, abInside, oCsg.nParts );

    for ( int nIndex = 0; nIndex < nCrossings; nIndex++ )
    {
        if ( anT[ nIndex ] >= nLimit )
            break;
        abInside[ anPart[ nIndex ] ] ^= 1;

        bool bNow = CsgInside( oCsg.nCsgOperation, abInside, oCsg.nParts );

        if ( bNow == bInside )
            continue;
        bInside = bNow;
        if ( anT[ nIndex ] < nFrom )
            continue;

        bool bSubtracted = ( oCsg.nCsgOperation == 2 && anPart[ nIndex ] > 0 );

        nHitT = anT[ nIndex ];
        nHitLeaf = anLeaf[ nIndex ];
        bHitFlip = ( abFlip[ nIndex ] != 0 ) != bSubtracted;
        return true;
    }
    return false;
}

    // Deeper than the snapshot lets csgs nest: never asked.
template <>
__device__ bool CsgFind<0>( const GShape &oCsg, const V3 &oOrigin, const V3 &oDirection, float nMinimum, float nLimit, float &nHitT, int &nHitLeaf,
                            bool &bHitFlip )
{
    return false;
}

    // The analytic shapes, through the shared hit tests.
extern "C" __global__ void __intersection__analytic( void )
{
    int    nShape = params.pAnalytic[ optixGetPrimitiveIndex() ];
    SHit  *pHit = HitOf();

    const GShape &oShape = params.pShapes[ nShape ];
    float         nMinimum = 0.0f;

    if ( ! ThereAt( oShape, pHit->dTime ) || ( pHit->nOnlyShape >= 0 && nShape != pHit->nOnlyShape ) )
        return;

        // The shape a ray leaves is left out, unless (an open cone) the ray
        // can meet it again past a little way off.
    if ( nShape == pHit->nDenyShape )
    {
        if ( oShape.nMinimumT < 0.0f )
            return;

            // The CPU's minimum is below float's resolution: at least a few
            // of float's steps at the ray's start, as a path's nudge is.
        float3 oStart = optixGetWorldRayOrigin();
        float  nFloat = NUDGE * ( 1.0f + fabsf( oStart.x ) + fabsf( oStart.y ) + fabsf( oStart.z ) );

        nMinimum = fmaxf( oShape.nMinimumT, nFloat );
    }
    float3        oOrigin = optixGetWorldRayOrigin();
    float3        oWay = optixGetWorldRayDirection();
    V3            oFrom = Vec3<float>( oOrigin.x, oOrigin.y, oOrigin.z );
    V3            oDirection = Vec3<float>( oWay.x, oWay.y, oWay.z );
    float         nLimit = optixGetRayTmax();
    float         nT;

    if ( IsShape( oShape.nKind, SHAPE_CSG ) )
    {
        int  nLeaf;
        bool bFlip;

            // Leaving it: only the surface left is passed over
            // (CCsg::Intersect, ignoring itself).
        float nFrom = ( nShape == pHit->nDenyShape || ( pHit->nDenyShape >= 0 && params.pShapes[ pHit->nDenyShape ].nCsgRoot == nShape ) ) ?
                      oShape.nCsgStep * 10.0f : 0.0f;

        if ( CsgFind<CSG_DEPTH>( oShape, oFrom, oDirection, nFrom, nLimit, nT, nLeaf, bFlip ) )
            optixReportIntersection( nT, 0, (unsigned int)nLeaf, bFlip ? 1u : 0u );
        return;
    }
        // One piece of a patch surface (its own box in the tree): only its
        // own test, in float.
    int nPiece = params.pAnalyticPiece[ optixGetPrimitiveIndex() ];

    if ( nPiece >= 0 )
    {
        float nLength = Magnitude( oDirection );
        float anOrigin[ 3 ];
        float anWay[ 3 ];

        if ( ! ( nLength > 0.0f ) )
            return;
        ToLocal<float>( oFrom, Load3( oShape.anCenter ), oShape.anAxes, anOrigin );
        DirectionToLocal<float>( oDirection, oShape.anAxes, anWay );
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anWay[ nAxis ] /= nLength;

        SBezierFast oBezier = BezierView( oShape );
        double      anFrom[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };
        double      anGo[ 3 ] = { anWay[ 0 ], anWay[ 1 ], anWay[ 2 ] };
        double      nAt, u, v;

        const SBezierPieceF &oPiece = oBezier.pPieces[ nPiece ];
        float                anInverse[ 3 ] = { 1.0f / anWay[ 0 ], 1.0f / anWay[ 1 ], 1.0f / anWay[ 2 ] };
        float                nIn = nMinimum * nLength, nOut = nLimit * nLength * 1.0001f + 1e-6f;

            // Its own box, in its frame: tighter than the turned one the tree
            // holds.
        if ( ! BezierBoxStretchF( oPiece.anLow, oPiece.anHigh, anOrigin, anInverse, nIn, nOut ) )
            return;
        if ( BezierPieceHitFast( oBezier, oPiece, anFrom, anGo, anOrigin, anWay, (double)( nMinimum * nLength ),
                                 (double)( nLimit * nLength ), nAt, u, v, false ) )
        {
            nT = (float)nAt / nLength;
            if ( nT > nMinimum && nT < nLimit )
                optixReportIntersection( nT, 0, (unsigned int)nShape, 0u, (unsigned int)oPiece.nPatch, __float_as_uint( (float)u ),
                                         __float_as_uint( (float)v ) );
        }
        return;
    }
    if ( AnalyticHit( oShape, oFrom, oDirection, nMinimum, nLimit, nT ) )
        optixReportIntersection( nT, 0, (unsigned int)nShape, 0u );
}

extern "C" __global__ void __closesthit__analytic( void )
{
    SHit *pHit = HitOf();

    pHit->nT = optixGetRayTmax();
    pHit->nShape = (int)optixGetAttribute_0();
    pHit->nTriangle = optixGetAttribute_1() ? CSG_FLIPPED : -1;
    if ( params.pAnalyticPiece[ optixGetPrimitiveIndex() ] >= 0 )
    {
        pHit->nPatch = (int)optixGetAttribute_2();
        pHit->nU = __uint_as_float( optixGetAttribute_3() );
        pHit->nV = __uint_as_float( optixGetAttribute_4() );
    }
}

extern "C" __global__ void __anyhit__analytic( void )
{
    SHit *pHit = HitOf();

    if ( pHit->bAny )
    {
        pHit->nT = optixGetRayTmax();
        pHit->nShape = (int)optixGetAttribute_0();
        pHit->nTriangle = optixGetAttribute_1() ? CSG_FLIPPED : -1;
        optixTerminateRay();
    }
}

    // Curves (1.8.1), met by OptiX's own curve test: the piece and where
    // along it are kept for shading. A ray leaving a strand passes over
    // what it meets within a twentieth of the strand's radius there, as
    // the CPU's does (Curves.cpp), or a few of float's steps.
extern "C" __global__ void __closesthit__curve( void )
{
    SHit *pHit = HitOf();
    int   nSegment = (int)optixGetPrimitiveIndex();

    pHit->nT = optixGetRayTmax();
    pHit->nShape = params.pCurves[ CurveOfSegment( params.pCurves, params.nCurves, nSegment ) ].nShape;
    pHit->nTriangle = -1;
    pHit->nPatch = nSegment;
    pHit->nU = optixGetCurveParameter();
    pHit->nV = 0.0f;
}

extern "C" __global__ void __anyhit__curve( void )
{
    SHit               *pHit = HitOf();
    int                 nSegment = (int)optixGetPrimitiveIndex();
    const SCurveRecord &oCurve = params.pCurves[ CurveOfSegment( params.pCurves, params.nCurves, nSegment ) ];
    int                 nShape = oCurve.nShape;
    const GShape       &oShape = params.pShapes[ nShape ];
    float               anPiece[ 16 ];

    if ( ! ThereAt( oShape, pHit->dTime ) || ( pHit->nOnlyShape >= 0 && nShape != pHit->nOnlyShape ) )
    {
        optixIgnoreIntersection();
        return;
    }
    if ( oShape.anLocal[ 1 ] != 0.0f || nShape == pHit->nDenyShape )
        CurvePiece( oCurve, nSegment, anPiece );

        // Light goes through a strand of hair (1.8; anLocal[ 1 ], CCurves'
        // m_bThrough): a ray meets it only on its way in, so one starting on
        // a strand leaves by its far side without meeting it.
    if ( oShape.anLocal[ 1 ] != 0.0f )
    {
        float3 oStart = optixGetWorldRayOrigin();
        float3 oWay = optixGetWorldRayDirection();
        float  nT = optixGetRayTmax();
        V3     oAt = Vec3<float>( oStart.x + ( oWay.x * nT ), oStart.y + ( oWay.y * nT ), oStart.z + ( oWay.z * nT ) );
        float  anAt[ 3 ];
        float  anTangent[ 3 ];
        float  anOutward[ 3 ];

        ToLocal<float>( oAt, Load3( oShape.anCenter ), oShape.anAxes, anAt );
        CurveFrame<float>( anPiece, optixGetCurveParameter(), anAt, (const float *)NULL, false, anTangent, anOutward );

        V3 oOutward = FromLocalDirection<float>( oShape.anAxes, anOutward );

        if ( ( oOutward.x * oWay.x ) + ( oOutward.y * oWay.y ) + ( oOutward.z * oWay.z ) > 0.0f )
        {
            optixIgnoreIntersection();
            return;
        }
    }
    if ( nShape == pHit->nDenyShape )
    {
        float  anOn[ 4 ];
        float  anSlope[ 4 ];
        float3 oStart = optixGetWorldRayOrigin();
        float3 oWay = optixGetWorldRayDirection();
        float  nLength = sqrtf( ( oWay.x * oWay.x ) + ( oWay.y * oWay.y ) + ( oWay.z * oWay.z ) );
        float  nFloat = NUDGE * ( 1.0f + fabsf( oStart.x ) + fabsf( oStart.y ) + fabsf( oStart.z ) );

        CurvePoint<float>( anPiece, optixGetCurveParameter(), anOn, anSlope );
        if ( optixGetRayTmax() * nLength < fmaxf( 0.05f * anOn[ 3 ], nFloat ) )
        {
            optixIgnoreIntersection();
            return;
        }
            // A ray from a strand that light goes through crosses its own
            // strand first (the CPU's meets only what it enters). OptiX's
            // curve test is for rays that start outside a strand and finds
            // false hits for one within, so the ray meets nothing of its own
            // strand (nDenyTriangle is the piece it started on) until it is
            // out of it: as far as the longest way across a straight tube of
            // the strand's width in the ray's direction, 16 radii at most.
        int nFrom = pHit->nDenyTriangle;
        int nOfStrand;

        if ( oShape.anLocal[ 1 ] != 0.0f && nFrom >= 0 &&
             nFrom - CurveInStrand( oCurve, nFrom, nOfStrand ) == nSegment - CurveInStrand( oCurve, nSegment, nOfStrand ) )
        {
            float anTangent[ 3 ] = { anSlope[ 0 ], anSlope[ 1 ], anSlope[ 2 ] };

            CurveUnit( anTangent );

            V3    oAlong = FromLocalDirection<float>( oShape.anAxes, anTangent );
            float nDown = ( ( oAlong.x * oWay.x ) + ( oAlong.y * oWay.y ) + ( oAlong.z * oWay.z ) ) / nLength;
            float nSquare = 1.0f - ( nDown * nDown );
            float nAcross = ( nSquare > 1.0f / 64.0f ) ? ( 2.0f * anOn[ 3 ] ) / sqrtf( nSquare ) : 16.0f * anOn[ 3 ];

            if ( optixGetRayTmax() * nLength < nAcross + ( 0.05f * anOn[ 3 ] ) )
            {
                optixIgnoreIntersection();
                return;
            }
        }
    }
    if ( pHit->bAny )
    {
        pHit->nT = optixGetRayTmax();
        pHit->nShape = nShape;
        pHit->nTriangle = -1;
        optixTerminateRay();
    }
}

    // Mesh triangles, on the hardware: the denied face, and a one-sided
    // face seen from behind, are passed over (CTriangle::HitFace).
extern "C" __global__ void __anyhit__triangle( void )
{
    SHit *pHit = HitOf();
    int   nTriangle = (int)optixGetPrimitiveIndex();
    int   nShape = params.pTriangleShape[ nTriangle ];

    if ( nShape == pHit->nDenyShape && nTriangle == pHit->nDenyTriangle )
    {
        optixIgnoreIntersection();
        return;
    }
    const GShape &oShape = params.pShapes[ nShape ];

    if ( ! ThereAt( oShape, pHit->dTime ) || ( pHit->nOnlyShape >= 0 && nShape != pHit->nOnlyShape ) )
    {
        optixIgnoreIntersection();
        return;
    }
        // A cut-out's face is passed over where its picture's channel is
        // below the cutoff (CMesh::CutAway), at the hit's surface
        // coordinates.
    if ( oShape.nCutout >= 0 )
    {
        const GCutout &oCut = params.pCutouts[ oShape.nCutout ];
        float2         oWeights = optixGetTriangleBarycentrics();
        const int     *pnCorners = params.pTriangles + (size_t)nTriangle * 3;
        const float   *pnUVA = params.pPointUVs + (size_t)pnCorners[ 0 ] * 2;
        const float   *pnUVB = params.pPointUVs + (size_t)pnCorners[ 1 ] * 2;
        const float   *pnUVC = params.pPointUVs + (size_t)pnCorners[ 2 ] * 2;
        float          nWA = 1.0f - oWeights.x - oWeights.y;
        float          nU = ( nWA * pnUVA[ 0 ] ) + ( oWeights.x * pnUVB[ 0 ] ) + ( oWeights.y * pnUVC[ 0 ] );
        float          nV = ( nWA * pnUVA[ 1 ] ) + ( oWeights.x * pnUVB[ 1 ] ) + ( oWeights.y * pnUVC[ 1 ] );
        float          nValue = ImageChannel<float>( params.pImages + oCut.nImage, ( oCut.nAlpha >= 0 ) ? params.pImages + oCut.nAlpha : NULL,
                                                     oCut.nWidth, oCut.nHeight, nU * oCut.anUVScale[ 0 ] + oCut.anUVOffset[ 0 ],
                                                     nV * oCut.anUVScale[ 1 ] + oCut.anUVOffset[ 1 ], oCut.nChannel, oCut.bRepeat != 0 );

        if ( nValue < oCut.nCutoff )
        {
            optixIgnoreIntersection();
            return;
        }
    }
        // A glTF part's cut-out: its base color's alpha (its image's alpha,
        // v down the image, times its factor's) below its cutoff.
    if ( oShape.nFirstFace >= 0 )
    {
        size_t       nFace = (size_t)( oShape.nFirstFace + ( nTriangle - oShape.nFirstTriangle ) );
        const float *pnAlpha = params.pFaceAlpha + nFace * 2;

        if ( pnAlpha[ 1 ] >= 0.0f )
        {
            float nAlpha = pnAlpha[ 0 ];
            int   nImage = params.pFaceImages[ nFace * 4 ];

            if ( nImage >= 0 )
            {
                const GModelImage &oImage = params.pModelImages[ nImage ];
                float2             oWeights = optixGetTriangleBarycentrics();
                const float       *pnUV = params.pFaceImageUVs + nFace * 6;
                float              nWA = 1.0f - oWeights.x - oWeights.y;
                float              nU = ( nWA * pnUV[ 0 ] ) + ( oWeights.x * pnUV[ 2 ] ) + ( oWeights.y * pnUV[ 4 ] );
                float              nV = ( nWA * pnUV[ 1 ] ) + ( oWeights.x * pnUV[ 3 ] ) + ( oWeights.y * pnUV[ 5 ] );

                nAlpha *= ImageChannel<float>( params.pImages + oImage.nImage, ( oImage.nAlpha >= 0 ) ? params.pImages + oImage.nAlpha : NULL,
                                               oImage.nWidth, oImage.nHeight, nU, 1.0f - nV, IMAGE_ALPHA, true );
            }
            if ( nAlpha < pnAlpha[ 1 ] )
            {
                optixIgnoreIntersection();
                return;
            }
        }
    }
    if ( ! oShape.bDoubleSided )
    {
        float3 oWay = optixGetWorldRayDirection();
        V3     oNormal = Load3( params.pFaceNormals + (size_t)nTriangle * 3 );

        if ( ( oNormal.x * oWay.x ) + ( oNormal.y * oWay.y ) + ( oNormal.z * oWay.z ) > 0.0f )
        {
            optixIgnoreIntersection();
            return;
        }
    }
    if ( pHit->bAny )
    {
        pHit->nT = optixGetRayTmax();
        pHit->nShape = nShape;
        pHit->nTriangle = nTriangle;
        optixTerminateRay();
    }
}

extern "C" __global__ void __closesthit__triangle( void )
{
    SHit *pHit = HitOf();
    int   nTriangle = (int)optixGetPrimitiveIndex();

    pHit->nT = optixGetRayTmax();
    pHit->nShape = params.pTriangleShape[ nTriangle ];
    pHit->nTriangle = nTriangle;
}

extern "C" __global__ void __miss__nothing( void )
{
}
