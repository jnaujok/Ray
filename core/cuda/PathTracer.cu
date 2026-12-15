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
    enum { SHAPE_SPHERE = 0, SHAPE_PLANE = 1, SHAPE_BOX = 2, SHAPE_MESH = 3 };
    enum { MATERIAL_DIFFUSE = 0, MATERIAL_REFLECTIVE = 1, MATERIAL_TRANSPARENT = 2, MATERIAL_GLOW = 3 };
    enum { LIGHT_POINT = 0, LIGHT_SPHERE = 1, LIGHT_RECTANGLE = 2 };
        // CRayCounts::EKind.
    enum { KIND_CAMERA = 0, KIND_SHADOW_POINT = 1, KIND_SHADOW_AREA = 3, KIND_SHADOW_GLOW = 6, KIND_INDIRECT = 8,
           KIND_REFLECTION = 9, KIND_REFRACTION = 10 };
        // RaySampling::EPurpose.
    const uint64_t PURPOSE_REFLECT = 0x5245464CULL;
    const uint64_t PURPOSE_REFRACT = 0x52465241ULL;
    const uint64_t PURPOSE_LIGHT = 0x4C494748ULL;
    const uint64_t PURPOSE_GLOW = 0x474C4F57ULL;
    const uint64_t PURPOSE_PATH = 0x50415448ULL;
    const uint64_t PURPOSE_ROULETTE = 0x524F554CULL;
        // CTransparentMaterial's step past the surface.
    const float TRANSMIT_STEP = 0.01f;
        // How far a path leaving a closed object starts off it, in its
        // coordinates' size: the CPU's 1e-7 is below float's resolution.
    const float NUDGE = 2e-5f;
    const float FAR = 1e30f;
        // Rays waiting to be traced, at most.
    const int STACK = 32;

    __device__ __forceinline__ V3 Load3( const float *pn ) { return Vec3<float>( pn[ 0 ], pn[ 1 ], pn[ 2 ] ); }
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
    };

    __device__ __forceinline__ SHit *HitOf( void )
    {
        unsigned int        nLow = optixGetPayload_0();
        unsigned int        nHigh = optixGetPayload_1();

        return reinterpret_cast<SHit *>( ( (unsigned long long)nHigh << 32 ) | nLow );
    }

        // Traces one ray: the nearest hit (or any, for a shadow ray) closer
        // than nLimit, leaving out the denied shape or triangle.
    __device__ void Trace( const V3 &oOrigin, const V3 &oDirection, float nLimit, int nDenyShape, int nDenyTriangle, bool bAny, SHit &oHit )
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
        optixTrace( (OptixTraversableHandle)params.nTraversable, F3( oOrigin ), F3( oDirection ), 0.0f, nLimit, 0.0f,
                    OptixVisibilityMask( 255 ), bAny ? OPTIX_RAY_FLAG_TERMINATE_ON_FIRST_HIT : OPTIX_RAY_FLAG_NONE, 0, 1, 0, nLow, nHigh );
    }

    __device__ __forceinline__ void Count( unsigned long long *pnCounts, int nKind ) { pnCounts[ nKind ]++; }

        // A ray still to trace (CScene::TraceRay's arguments and the CRay's
        // state), with the weight its color takes to the pixel.
    struct SPending
    {
        V3              oOrigin;
        V3              oDirection;
        C3              oWeight;
        float           nInfluence;
        SSampleState    oSample;
        int             nDepth;             // before TraceRay counts it
        int             nBounce;            // matte surfaces left so far
        int             bPathDiffuse;       // left a matte surface (the path integrator)
        int             nDenyShape;
        int             nDenyTriangle;
        int             nInsideShape;       // the shape (and triangle) it is inside, or -1
        int             nInsideTriangle;
        int             nKind;              // what it counts as
    };

        // A shape's normal at a point on it (each shape's Shade), and for a
        // mesh the side seen.
    __device__ V3 NormalAt( const GShape &oShape, int nTriangle, const V3 &oPoint, const V3 &oDirection )
    {
        if ( oShape.nKind == SHAPE_SPHERE )
            return Normalized( Sub( oPoint, Load3( oShape.anCenter ) ) );
        if ( oShape.nKind == SHAPE_PLANE )
            return Load3( oShape.anNormal );
        if ( oShape.nKind == SHAPE_BOX )
        {
            V3 aoAxes[ 3 ] = { Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ), Load3( oShape.anAxes + 6 ) };

            return BoxNormal<float>( oPoint, Load3( oShape.anCenter ), aoAxes, oShape.anHalf );
        }

            // A mesh face (CTriangle::NormalAt): its own, or its corners'
            // blended by the point's barycentric weights.
        const float *pnCorners = params.pTriangles + (size_t)nTriangle * 9;
        V3           oSurface = Load3( params.pFaceNormals + (size_t)nTriangle * 3 );
        V3           oNormal = oSurface;

        if ( oShape.bSmooth )
        {
            V3    oA = Load3( pnCorners );
            V3    oEdge1 = Sub( Load3( pnCorners + 3 ), oA );
            V3    oEdge2 = Sub( Load3( pnCorners + 6 ), oA );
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
                const float *pnNormals = params.pCornerNormals + (size_t)nTriangle * 9;

                oNormal = Add( Add( Scale( Load3( pnNormals ), nW1 ), Scale( Load3( pnNormals + 3 ), nW2 ) ),
                               Scale( Load3( pnNormals + 6 ), nW3 ) );
                Normalize( oNormal );
            }
        }
        if ( oShape.bDoubleSided && Dot( oSurface, oDirection ) > 0.0f )
            oNormal = Scale( oNormal, -1.0f );
        return oNormal;
    }

        // What a glowing shape's glow materials give at a point, seen from
        // oEye (CScene::GlowAt).
    __device__ C3 GlowOf( const GShape &oShape, int nTriangle, const V3 &oEye, const V3 &oPoint, const V3 &oDirection )
    {
        C3 oGlow = Color<float>( 0.0f, 0.0f, 0.0f );
        V3 oNormal = NormalAt( oShape, nTriangle, oPoint, oDirection );

        for ( int nMaterial = 0; nMaterial < oShape.nMaterials; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oShape.nFirstMaterial + nMaterial ];

            if ( oMaterial.nInfluence == 0.0f || oMaterial.nKind != MATERIAL_GLOW )
                continue;

            float nIntensity = GlowEdge<float>( oMaterial.nIntensity, oMaterial.nEdge, Sub( oPoint, oEye ), oNormal );

            oGlow = Add( oGlow, Scale( Scale( LoadC( oMaterial.anColor ), nIntensity ), oMaterial.nInfluence ) );
        }
        return oGlow;
    }

        // What the shape's matte materials send back of a light along
        // oToLight at oPoint, seen from oEye (each material's GetColor with
        // a light; only the matte ones answer it).
    __device__ C3 Lit( const GShape &oShape, const V3 &oEye, const C3 &oLight, const V3 &oToLight, const V3 &oPoint, const V3 &oNormal )
    {
        C3 oSum = Color<float>( 0.0f, 0.0f, 0.0f );

        for ( int nMaterial = 0; nMaterial < oShape.nMaterials; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oShape.nFirstMaterial + nMaterial ];

            if ( oMaterial.nInfluence == 0.0f || oMaterial.nKind != MATERIAL_DIFFUSE )
                continue;

            V3 oMaterialNormal = oNormal;

            oSum = Add( oSum, Scale( DiffuseLit<float>( oEye, oLight, oToLight, oPoint, oMaterialNormal, LoadC( oMaterial.anColor ) ),
                                     oMaterial.nInfluence ) );
        }
        return oSum;
    }

    __device__ bool HasMatte( const GShape &oShape )
    {
        for ( int nMaterial = 0; nMaterial < oShape.nMaterials; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oShape.nFirstMaterial + nMaterial ];

            if ( oMaterial.nInfluence != 0.0f && oMaterial.nKind == MATERIAL_DIFFUSE )
                return true;
        }
        return false;
    }

        // A direction toward a glowing shape (CObjects::AimAt, CMesh::AimAt).
    __device__ bool AimAt( const GShape &oShape, const V3 &oFrom, float nU, float nV, V3 &oDirection, float &nWeight, float &nReach )
    {
        V3 oMinimum = Load3( oShape.anMinimum );
        V3 oMaximum = Load3( oShape.anMaximum );
        V3 oCenter = Scale( Add( oMinimum, oMaximum ), 0.5f );
        float nRadius = Magnitude( Sub( oMaximum, oMinimum ) ) * 0.5f;

        if ( oShape.nKind != SHAPE_MESH )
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
        const float *pnCorners = params.pTriangles + (size_t)( oShape.nFirstTriangle + nFace ) * 9;
        V3           oPoint = Add( Add( Scale( Load3( pnCorners ), 1.0f - nRoot ), Scale( Load3( pnCorners + 3 ), nRoot * ( 1.0f - nV ) ) ),
                                   Scale( Load3( pnCorners + 6 ), nRoot * nV ) );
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
        if ( oShape.nKind != SHAPE_MESH )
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

        // Light from the scene's lights at a point (CObjects::PointLightShade
        // and AreaLightShade), and from its glowing objects (GlowShade).
    __device__ C3 DirectLight( const SPending &oRay, int nDepth, int nShape, int nTriangle, const V3 &oPoint, const V3 &oNormal,
                               unsigned long long *pnCounts )
    {
        const GShape &oShape = params.pShapes[ nShape ];
        C3            oSum = Color<float>( 0.0f, 0.0f, 0.0f );
        SHit          oHit;

        if ( ! HasMatte( oShape ) )
            return oSum;
        for ( int nLight = 0; nLight < params.nLights; nLight++ )
        {
            const GLight &oLight = params.pLights[ nLight ];

            if ( oLight.nSamples == 0 )
            {
                V3 oToLight = Sub( Load3( oLight.anPosition ), oPoint );
                C3 oShade = Scale( LoadC( oLight.anColor ), Fade<float>( oLight.nAttenuation, oLight.nDistance, Magnitude( oToLight ) ) );
                V3 oSide = oNormal;

                if ( IsBlack( oShade ) || IncidentCos<float>( oRay.oOrigin, oToLight, oPoint, oSide ) < 0.0f )
                    continue;

                float nLength = Magnitude( oToLight );

                Count( pnCounts, KIND_SHADOW_POINT );
                Trace( oPoint, Scale( oToLight, 1.0f / nLength ), nLength, nShape, nTriangle, true, oHit );
                if ( oHit.nShape >= 0 )
                    continue;
                oSum = Add( oSum, Lit( oShape, oRay.oOrigin, oShade, oToLight, oPoint, oNormal ) );
                continue;
            }

                // An area light, from several of its points, spread from the
                // one the ray's sample picks; one along a path past its first
                // bounce.
            int   nSamples = ( oRay.bPathDiffuse && oLight.nSamples > 1 ) ? 1 : oLight.nSamples;
            float nShare = 1.0f / (float)nSamples;
            float nFirstU;
            float nFirstV;

            SamplePointF( oRay.oSample, nDepth, PURPOSE_LIGHT + (uint64_t)oLight.nLight, nFirstU, nFirstV );
            for ( int nSample = 0; nSample < nSamples; nSample++ )
            {
                float nU;
                float nV;
                V3    oOn;

                Spread<float>( nFirstU, nFirstV, nSample, nU, nV );
                if ( oLight.nKind == LIGHT_SPHERE )
                    oOn = SphereLightPoint<float>( oPoint, Load3( oLight.anPosition ), oLight.nRadius, nU, nV );
                else if ( ! RectangleLightPoint<float>( oPoint, Load3( oLight.anPosition ), Load3( oLight.anEdge1 ), Load3( oLight.anEdge2 ), nU,
                                                        nV, oOn ) )
                    continue;

                V3 oToLight = Sub( oOn, oPoint );
                V3 oSide = oNormal;

                if ( IncidentCos<float>( oRay.oOrigin, oToLight, oPoint, oSide ) < 0.0f )
                    continue;

                C3 oShade = Scale( LoadC( oLight.anColor ), Fade<float>( oLight.nAttenuation, oLight.nDistance, Magnitude( oToLight ) ) );

                if ( IsBlack( oShade ) )
                    continue;

                float nLength = Magnitude( oToLight );

                Count( pnCounts, KIND_SHADOW_AREA );
                Trace( oPoint, Scale( oToLight, 1.0f / nLength ), nLength, nShape, nTriangle, true, oHit );
                if ( oHit.nShape >= 0 )
                    continue;
                oSum = Add( oSum, Lit( oShape, oRay.oOrigin, Scale( oShade, nShare ), oToLight, oPoint, oNormal ) );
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
                Trace( oPoint, oDirection, nReach, nShape, nTriangle, false, oHit );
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

                oSum = Add( oSum, Lit( oShape, oRay.oOrigin, Scale( oGlow, nWeight / ( Pi<float>() * (float)nSamples ) ), oToLight, oPoint,
                                       oNormal ) );
            }
        }
        return oSum;
    }

        // Pushes a ray to trace, if there is room.
    __device__ __forceinline__ void Push( SPending *aoStack, int &nTop, const SPending &oRay )
    {
        if ( nTop < STACK )
            aoStack[ nTop++ ] = oRay;
    }

        // The path integrator's next bounce off a matte surface
        // (CObjects::PathBounce).
    __device__ void PathBounce( const SPending &oRay, int nDepth, int nShape, int nTriangle, const V3 &oPoint, const V3 &oNormal,
                                SPending *aoStack, int &nTop )
    {
        const GShape &oShape = params.pShapes[ nShape ];
        float         anAlbedo[ 3 ] = { 0.0f, 0.0f, 0.0f };
        bool          bDiffuse = false;

        if ( oRay.nBounce >= params.nPathBounces )
            return;
        for ( int nMaterial = 0; nMaterial < oShape.nMaterials; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oShape.nFirstMaterial + nMaterial ];

            if ( oMaterial.nInfluence == 0.0f || oMaterial.nKind != MATERIAL_DIFFUSE )
                continue;
            bDiffuse = true;
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                anAlbedo[ nChannel ] += fabsf( oMaterial.anColor[ nChannel ] * oMaterial.nInfluence );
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

        for ( int nMaterial = 0; nMaterial < oShape.nMaterials; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oShape.nFirstMaterial + nMaterial ];

            if ( oMaterial.nInfluence == 0.0f || oMaterial.nKind != MATERIAL_DIFFUSE )
                continue;

            V3 oMaterialNormal = oNormal;

            oFactor = Add( oFactor, Scale( DiffuseLit<float>( oRay.oOrigin, oLight, oDirection, oPoint, oMaterialNormal,
                                                              LoadC( oMaterial.anColor ) ), oMaterial.nInfluence ) );
        }
        if ( IsBlack( oFactor ) )
            return;

        SPending oPath;

        oPath.oOrigin = oPoint;
        oPath.nDenyShape = nShape;
        oPath.nDenyTriangle = nTriangle;
        if ( oShape.bClosed && oShape.nKind != SHAPE_MESH )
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
        Push( aoStack, nTop, oPath );
    }

        // Traces one ray (CScene::TraceRay) and shades what it meets
        // (CObjects::Shade): its light comes back as color added to oPixel;
        // the rays it makes go on the stack.
    __device__ void TraceOne( const SPending &oRay, C3 &oPixel, SPending *aoStack, int &nTop, unsigned long long *pnCounts )
    {
        int nDepth = oRay.nDepth + 1;

        if ( oRay.nInfluence < params.nDepthThreshold || nDepth > params.nMaximumDepth )
            return;
        Count( pnCounts, oRay.nKind );

        SHit oHit;

        Trace( oRay.oOrigin, oRay.oDirection, FAR, oRay.nDenyShape, oRay.nDenyTriangle, false, oHit );
        if ( oHit.nShape < 0 )
        {
            oPixel = Add( oPixel, Mul( oRay.oWeight, LoadC( params.anBackground ) ) );
            return;
        }

        int           nShape = oHit.nShape;
        int           nTriangle = oHit.nTriangle;
        const GShape &oShape = params.pShapes[ nShape ];
        V3            oPoint = Add( Scale( oRay.oDirection, oHit.nT ), oRay.oOrigin );
        V3            oNormal = NormalAt( oShape, nTriangle, oPoint, oRay.oDirection );

            // Lit by the lights and glowing objects, then the path's next
            // bounce.
        C3 oDirect = DirectLight( oRay, nDepth, nShape, nTriangle, oPoint, oNormal, pnCounts );

        oPixel = Add( oPixel, Mul( oRay.oWeight, oDirect ) );
        PathBounce( oRay, nDepth, nShape, nTriangle, oPoint, oNormal, aoStack, nTop );

            // The materials that need no light: mirrors, glass, glow (a
            // glow that lights the scene is left out of a path off a matte
            // surface, which had it already).
        bool bGlowSkipped = oRay.bPathDiffuse && oShape.nGlowSamples > 0;

        for ( int nMaterial = 0; nMaterial < oShape.nMaterials; nMaterial++ )
        {
            const GMaterial &oMaterial = params.pMaterials[ oShape.nFirstMaterial + nMaterial ];

            if ( oMaterial.nInfluence == 0.0f )
                continue;

            float nInfluence = oRay.nInfluence * fabsf( oMaterial.nInfluence );

            if ( oMaterial.nKind == MATERIAL_GLOW )
            {
                if ( bGlowSkipped )
                    continue;

                float nIntensity = GlowEdge<float>( oMaterial.nIntensity, oMaterial.nEdge, Sub( oPoint, oRay.oOrigin ), oNormal );

                oPixel = Add( oPixel, Mul( oRay.oWeight, Scale( Scale( LoadC( oMaterial.anColor ), nIntensity ), oMaterial.nInfluence ) ) );
            }
            else if ( oMaterial.nKind == MATERIAL_REFLECTIVE )
            {
                V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
                V3       oUnit = Normalized( oNormal );
                V3       oReflection = MirrorDirection<float>( oView, oUnit );
                SPending oReflect;

                if ( oMaterial.nRoughness > 0.0f )
                {
                    float nU;
                    float nV;

                    SamplePointF( oRay.oSample, nDepth, PURPOSE_REFLECT, nU, nV );
                    oReflection = RoughMirror<float>( oView, oUnit, oReflection, oMaterial.nRoughness, nU, nV );
                }

                C3 oWeight = Scale( oRay.oWeight, oMaterial.nInfluence );

                if ( oMaterial.bFilter )
                    oWeight = Mul( oWeight, LoadC( oMaterial.anColor ) );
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
                Push( aoStack, nTop, oReflect );
            }
            else if ( oMaterial.nKind == MATERIAL_TRANSPARENT )
            {
                V3       oView = Normalized( Sub( oPoint, oRay.oOrigin ) );
                V3       oUnit = Normalized( oNormal );
                bool     bLeaving = ( oRay.nInsideShape == nShape && oRay.nInsideTriangle == nTriangle );
                V3       oTransmit;
                bool     bPasses = Refract<float>( oView, oUnit, oMaterial.nIndex, oTransmit );
                SPending oThrough;

                if ( oMaterial.nRoughness > 0.0f )
                {
                    float nU;
                    float nV;
                    V3    oRough;

                    SamplePointF( oRay.oSample, nDepth, PURPOSE_REFRACT, nU, nV );

                    V3    oMicro = Microfacet<float>( oUnit, oMaterial.nRoughness, nU, nV );
                    float nSide = Dot( oUnit, oView );

                    if ( ( Dot( oMicro, oView ) > 0.0f ) == ( nSide > 0.0f ) )
                    {
                        bool  bRoughPasses = Refract<float>( oView, oMicro, oMaterial.nIndex, oRough );
                        float nOut = Dot( oUnit, oRough );

                        if ( bRoughPasses ? ( ( nOut > 0.0f ) == ( nSide > 0.0f ) ) : ( ( nOut > 0.0f ) != ( nSide > 0.0f ) ) )
                        {
                            oTransmit = oRough;
                            bPasses = bRoughPasses;
                        }
                    }
                }

                C3 oWeight = Mul( Scale( oRay.oWeight, oMaterial.nInfluence ), LoadC( oMaterial.anColor ) );

                if ( bLeaving && oMaterial.nAttenuationDistance > 0.0f )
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
                Push( aoStack, nTop, oThrough );
            }
        }
    }
}

    // One thread a pixel: every ray of its stratified sampler, averaged.
extern "C" __global__ void __raygen__pixel( void )
{
    uint3 oIndex = optixGetLaunchIndex();
    int   nPixel = (int)oIndex.x + params.nFirst;
    int   nX;
    int   nY;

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
    SPending           aoStack[ STACK ];
    int                nRays = params.nGrid * params.nGrid;
    uint64_t           nPixelKey = StratifiedPixelKey( params.nSeedKey, nX, nY );
    C3                 oSum = Color<float>( 0.0f, 0.0f, 0.0f );
    double             nWidth = (double)params.nWidth;
    double             nHeight = (double)params.nHeight;

    for ( int nKind = 0; nKind < COUNT_KINDS; nKind++ )
        anCounts[ nKind ] = 0;
    for ( int nRay = 0; nRay < nRays; nRay++ )
    {
            // Where the ray falls in its pixel (the sampler's point), and
            // the pinhole's ray through it (CRay::CreateRayAt).
        double dU;
        double dV;

        StratifiedPoint( nPixelKey, nRay, params.nGrid, dU, dV );

        double nImageX = nX + dU;
        double nImageY = nY + dV;
        float  nScreenX = (float)( ( ( nImageX * 2.0 ) / nWidth ) - 1.0 );
        float  nScreenY = (float)( 1.0 - ( ( nImageY * 2.0 ) / nHeight ) );
        V3     oDirection = Add( Add( Load3( params.anForward ), Scale( Load3( params.anRight ), nScreenX * params.nHalfWidth ) ),
                                 Scale( Load3( params.anTop ), nScreenY * params.nHalfHeight ) );
        SPending oCamera;
        int      nTop = 0;
        C3       oColor = Color<float>( 0.0f, 0.0f, 0.0f );
        double   nPixelX = floor( nImageX );
        double   nPixelY = floor( nImageY );
        uint64_t nKey = PixelKey( (int)nPixelX, (int)nPixelY );

        Normalize( oDirection );
        oCamera.oOrigin = Load3( params.anPosition );
        oCamera.oDirection = oDirection;
        oCamera.oWeight = Color<float>( 1.0f, 1.0f, 1.0f );
        oCamera.nInfluence = 1.0f;
        oCamera.oSample.nKey = ( params.nNoiseSeed == 0 ) ? nKey : Mix( nKey ^ params.nNoiseSeed );
        oCamera.oSample.nU = nImageX - nPixelX;
        oCamera.oSample.nV = nImageY - nPixelY;
        oCamera.nDepth = 0;
        oCamera.nBounce = 0;
        oCamera.bPathDiffuse = 0;
        oCamera.nDenyShape = -1;
        oCamera.nDenyTriangle = -1;
        oCamera.nInsideShape = -1;
        oCamera.nInsideTriangle = -1;
        oCamera.nKind = KIND_CAMERA;
        aoStack[ nTop++ ] = oCamera;
        while ( nTop > 0 )
        {
            SPending oNext = aoStack[ --nTop ];

            TraceOne( oNext, oColor, aoStack, nTop, anCounts );
        }
        if ( params.nClamp > 0.0f )
        {
            oColor.r = fminf( oColor.r, params.nClamp );
            oColor.g = fminf( oColor.g, params.nClamp );
            oColor.b = fminf( oColor.b, params.nClamp );
        }
        oSum = Add( oSum, oColor );
    }

    float *pnOut = params.pColors + (size_t)nPixel * 3;
    float  nShare = 1.0f / (float)nRays;

    pnOut[ 0 ] = oSum.r * nShare;
    pnOut[ 1 ] = oSum.g * nShare;
    pnOut[ 2 ] = oSum.b * nShare;
    for ( int nKind = 0; nKind < COUNT_KINDS; nKind++ )
    {
        if ( anCounts[ nKind ] )
            atomicAdd( &params.pCounts[ nKind ], anCounts[ nKind ] );
    }
}

    // The analytic shapes, through the shared hit tests.
extern "C" __global__ void __intersection__analytic( void )
{
    int    nShape = params.pAnalytic[ optixGetPrimitiveIndex() ];
    SHit  *pHit = HitOf();

    if ( nShape == pHit->nDenyShape )
        return;

    const GShape &oShape = params.pShapes[ nShape ];
    float3        oOrigin = optixGetWorldRayOrigin();
    float3        oWay = optixGetWorldRayDirection();
    V3            oFrom = Vec3<float>( oOrigin.x, oOrigin.y, oOrigin.z );
    V3            oDirection = Vec3<float>( oWay.x, oWay.y, oWay.z );
    float         nLimit = optixGetRayTmax();
    float         nT;
    bool          bHit = false;

    if ( oShape.nKind == SHAPE_SPHERE )
    {
        int nInside;

        bHit = SphereHit<float>( oFrom, oDirection, Load3( oShape.anCenter ), oShape.nRadius, nLimit, nT, nInside );
    }
    else if ( oShape.nKind == SHAPE_PLANE )
        bHit = PlaneHit<float>( oFrom, oDirection, Load3( oShape.anCenter ), Load3( oShape.anNormal ), nLimit, nT );
    else if ( oShape.nKind == SHAPE_BOX )
    {
        V3 aoAxes[ 3 ] = { Load3( oShape.anAxes ), Load3( oShape.anAxes + 3 ), Load3( oShape.anAxes + 6 ) };

        bHit = BoxHit<float>( oFrom, oDirection, Load3( oShape.anCenter ), aoAxes, oShape.anHalf, nLimit, nT );
    }
    if ( bHit )
        optixReportIntersection( nT, 0 );
}

extern "C" __global__ void __closesthit__analytic( void )
{
    SHit *pHit = HitOf();

    pHit->nT = optixGetRayTmax();
    pHit->nShape = params.pAnalytic[ optixGetPrimitiveIndex() ];
    pHit->nTriangle = -1;
}

extern "C" __global__ void __anyhit__analytic( void )
{
    SHit *pHit = HitOf();

    if ( pHit->bAny )
    {
        pHit->nT = optixGetRayTmax();
        pHit->nShape = params.pAnalytic[ optixGetPrimitiveIndex() ];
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
    if ( ! params.pShapes[ nShape ].bDoubleSided )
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
