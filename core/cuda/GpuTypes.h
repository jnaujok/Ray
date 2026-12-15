/*************************************************************************
*   GpuTypes                                                             *
*                                                                        *
*   What the GPU backend (2026-alpha-0.38.2) uploads and launches with:  *
*   the scene snapshot's records (SceneSnapshot.h) in float, and the     *
*   launch's parameters. Plain structs only, shared by the host code     *
*   (CudaBackend.cpp) and the OptiX programs (PathTracer.cu).            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_GPU_TYPES_H
#define RAY_GPU_TYPES_H

#include <stdint.h>

namespace RayGpu
{
        // A shape (RaySnapshot::SShape).
    struct GShape
    {
        int         nKind;
        int         nFirstMaterial;
        int         nMaterials;
        int         bClosed;
        float       anCenter[ 3 ];
        float       nRadius;
        float       anNormal[ 3 ];
        float       anAxes[ 9 ];
        float       anHalf[ 3 ];
        int         nFirstTriangle;
        int         nTriangles;
        int         bDoubleSided;
        int         bSmooth;
        int         nGlowing;
        int         nGlowSamples;
        float       anMinimum[ 3 ];
        float       anMaximum[ 3 ];
    };

        // A material (RaySnapshot::SMaterial).
    struct GMaterial
    {
        int         nKind;
        float       nInfluence;
        float       anColor[ 3 ];
        float       nRoughness;
        float       nIndex;
        int         bFilter;
        float       anAttenuation[ 3 ];
        float       nAttenuationDistance;
        float       nIntensity;
        float       nEdge;
        int         nSamples;
    };

        // A light (RaySnapshot::SLight).
    struct GLight
    {
        int         nKind;
        int         nLight;
        float       anPosition[ 3 ];
        float       anColor[ 3 ];
        float       nRadius;
        float       anEdge1[ 3 ];
        float       anEdge2[ 3 ];
        int         nSamples;
        int         nAttenuation;
        float       nDistance;
    };

        // The counts of rays by kind (CRayCounts::EKind).
    enum { COUNT_KINDS = 14 };

        // One launch: a tile of the image, every pixel's samples.
    struct GLaunch
    {
        unsigned long long  nTraversable;           // OptixTraversableHandle
        const GShape       *pShapes;
        const GMaterial    *pMaterials;
        const float        *pTriangles;             // nine a triangle
        const float        *pFaceNormals;           // three a triangle
        const float        *pCornerNormals;         // nine a triangle
        const float        *pAreaSums;              // one a triangle, running within its mesh
        const int          *pTriangleShape;
        const int          *pAnalytic;              // custom primitive -> shape
        const GLight       *pLights;
        const int          *pGlowing;               // glowing shapes, by their place among the glowing
        int                 nShapes;
        int                 nLights;
        int                 nGlowing;
        int                 nTriangles;

            // The camera: an exact pinhole (CCamera::RayDirection).
        float               anPosition[ 3 ];
        float               anForward[ 3 ];
        float               anRight[ 3 ];
        float               anTop[ 3 ];
        float               nHalfWidth;
        float               nHalfHeight;
        int                 nWidth;
        int                 nHeight;
        int                 nGrid;                  // the stratified sampler's
        uint64_t            nSeedKey;
        uint64_t            nNoiseSeed;
        float               nClamp;

            // The settings.
        float               anBackground[ 3 ];
        int                 nPathBounces;
        int                 nPathRoulette;
        int                 nMaximumDepth;
        float               nDepthThreshold;

            // The pixels: a rectangle, or a list of pixels (x, y pairs).
        int                 nLeft;
        int                 nTop;
        int                 nTileWidth;
        int                 nTileHeight;
        const int          *pPixels;                // NULL: the rectangle
        int                 nPixels;
        int                 nFirst;                 // this launch's first pixel (launches go a share of a tile at a time)
        float              *pColors;                // three a pixel, in the tile's order
        unsigned long long *pCounts;                // COUNT_KINDS
    };
}

#endif // RAY_GPU_TYPES_H
