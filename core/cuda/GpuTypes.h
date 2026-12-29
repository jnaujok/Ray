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

#include "SharedAdaptive.h"
#include "SharedHaze.h"
#include "SharedLathe.h"
#include "SharedFields.h"
#include "SharedBezier.h"
#include "SharedCurves.h"
#include "SharedLens.h"

namespace RayGpu
{
        // The rays a pixel has still to trace: this many of these fit a block
        // of the launch's shared ones, past its thread's own few
        // (PathTracer.cu's SStack, SPending).
    const int STACK_FAR = 24;
    const int STACK_RAY_BYTES = 128;
        // What a ray looks for: everything but the curves, or only them.
    const int MASK_SOLID = 1;
    const int MASK_CURVES = 2;

        // A shape (RaySnapshot::SShape).
        // A caustics photon and a cell of the photon map's table
        // (RaySnapshot::SPhoton, SPhotonCell; 2026-alpha-0.39.3).
        // (Each part four floats on a 16-byte line, so the GPU reads each
        // with one load, and the way and power only of photons near enough;
        // where they are is apart, packed together, since most are read only
        // for that: 1.1.3.)
    struct alignas( 16 ) GPhotonAt
    {
        float       anAt[ 4 ];
    };

    struct alignas( 16 ) GPhoton
    {
        float       anWay[ 4 ];
        float       anPower[ 4 ];
    };

    struct GPhotonCell
    {
        unsigned long long nKey;
        unsigned int       nFirst;
        unsigned int       nCount;
    };

        // A scene object gathered bounce light aims at (RaySnapshot::SObject).
    struct GObject
    {
        int         bBounded;
        int         bPlane;
        int         bClosed;
        int         nPad;
        float       anMinimum[ 3 ];
        float       anMaximum[ 3 ];
        float       anPoint[ 3 ];
        float       anNormal[ 3 ];
    };

    struct GShape
    {
        int         nKind;
        int         nObject;                // its index among the scene's objects
        int         nFirstMaterial;
        int         nMaterials;
        int         bClosed;
        int         nMotionStep;            // a moving object's copy: there only at this step of the shutter,
        int         nMotionSteps;           // of these (1: always there)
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
        int         bTextureFrame;
        float       anTextureFrame[ 12 ];
        int         bHasUV;
        float       nHeight;
        float       nTopRadius;
        float       nSlope;
        int         bCapped;
        float       nMinimumT;
        int         nLocalKind;
        float       anLocal[ 8 ];
        int         nBump;              // its bump map, or -1
        int         nTriangleSets;      // mesh: its faces' material sets from here in pTriangleSets, or -1
        int         nFirstCavity;       // mesh: its cavity values' (key, start) pairs from here in pCavityPairs
        int         nCavities;
        int         nFirstColor;        // mesh: its faces' colors from here in pFaceColors (four floats a face), or -1
        int         nCutout;            // mesh: its cut-out, or -1
        int         nFirstFace;         // mesh: its faces' model images, coordinates, factors and alpha, or -1
        int         nFirstRest;         // a posed or pushed mesh: one more than where its points begin in pRestPoints; 0: none
        int         nFirstPoint;        // mesh: where its points begin in pPoints
        int         nFirstSpine;        // a round tube: its middle line's points from here in pSpines, or -1
        int         nSpinePoints;
        float       nSweepRadius;
        int         nSweepSegments;
        int         nCsgRoot;           // a csg's part: the outermost csg it is in, or -1
        int         nCsgOperation;      // a csg: CCsg::EOperation
        int         nFirstPart;         // a csg: its parts from here in pCsgParts
        int         nParts;
        float       nCsgStep;           // a csg: how far past a crossing the next is looked for
        int         nCurveSegment;      // curves (1.8.1): set only on the copy of the hit shape a ray is shaded with, the piece
        float       nCurveAt;           // it met (in pCurvePoints) and where along it, 0 to 1; -1 on the scene's own
        int         nCurveRoot;         // and (fur with "coords": "skin", 1.8) one more than where its hair grows, in pCurveRoots; 0: nowhere
        float       nHairAcross;        // a hair material on a shape that is no strand (1.8): where across a hair the ray fell,
                                        // -1 to 1, set on the copy it is shaded with

            // Texture filtering (2026-alpha-0.38.4.22): set only on the copy
            // of the hit shape a ray is shaded with, the footprint's widths
            // there (CObjects::FootprintAt): in texture space, and in surface
            // coordinates (0 where the shape has none).
            // Its widths in surface coordinates are worked out only when a
            // texture asks for them (FootprintWidths), from the point and
            // the footprint's two half steps kept here: finding a patch
            // surface's coordinates is a search (2026-alpha-0.38.4.25).
        int         bFootprint;
        float       nFootWidth;
        float       anFootPoint[ 3 ];
        float       anFootStep[ 6 ];
    };

        // A mesh's alpha cut-out (RaySnapshot::SCutout).
    struct GCutout
    {
        long long   nImage;
        long long   nAlpha;
        int         nWidth;
        int         nHeight;
        int         nChannel;
        float       nCutoff;
        float       anUVScale[ 2 ];
        float       anUVOffset[ 2 ];
        int         bRepeat;
    };

        // Materials a mesh's faces wear instead of its own (RaySnapshot::
        // SMaterialSet).
    struct GMaterialSet
    {
        int         nFirst;
        int         nCount;
        int         nBump;
    };

        // A number a texture may drive (RaySnapshot::SScalar).
    struct GScalar
    {
        float       nValue;
        int         nTexture;
        int         nChannel;
        float       nScale;
        float       nOffset;
        float       nMin;
        float       nMax;
    };

        // The most hazes it traces through (RaySnapshot::HAZES).
    enum { HAZES = 8 };

        // A haze or a volume (RaySnapshot::SHaze).
    struct GHaze
    {
        RayShared::THaze<float> oHaze;
        GScalar     oDensity;
    };

        // A color a texture may drive (RaySnapshot::SColorSetting).
    struct GColorSetting
    {
        float       anColor[ 3 ];
        int         nTexture;
        float       nScale;
        float       nOffset;
    };

        // A bump map (RaySnapshot::SBump).
    struct GBump
    {
        int         nTexture;
        int         nMode;
        GScalar     oDepth;
        GScalar     oStrength;
        float       nStep;
    };

        // A model's picture (RaySnapshot::SModelImage).
    struct GModelImage
    {
        long long   nImage;
        long long   nAlpha;
        int         nWidth;
        int         nHeight;
    };

        // A material (RaySnapshot::SMaterial).
    struct GMaterial
    {
        int         nKind;
        float       nInfluence;
        int         nInfluenceScalar;   // the texture driving it, in pScalars, or -1: nInfluence
        float       anColor[ 3 ];
        float       nRoughness;
        float       nIndex;
        float       nAbbe;              // glass's Abbe number (0: it doesn't disperse)
        int         bFilter;
        float       anAttenuation[ 3 ];
        float       nAttenuationDistance;
        float       nIntensity;
        float       nEdge;
        int         nSamples;
        float       nPower;
        float       anN[ 3 ];
        float       anK[ 3 ];
        int         nTexture;
        float       nTextureScale;
        float       nTextureOffset;
        int         nFirstScalar;       // its number settings in pScalars (pbr: metallic, roughness, ior; layered:
                                        // RaySnapshot::SCALAR_COAT_WEIGHT on), kept apart so the record stays small
        int         nFirstColorSetting; // layered: the coat's tint and the sheen's color, in pColorSettings
        int         nFirstBase;         // layered: its base materials
        int         nBases;
        int         nLayers;            // layered: RaySnapshot::LAYER_ flags
        int         nIndexScalar;       // glass's index texture, in pScalars, or -1 (2026-alpha-0.38.4.21)
        int         nRoughnessScalar;   // a mirror's or glass's roughness texture, in pScalars, or -1 (2026-alpha-0.38.4.21)
        int         bVolume;            // glass whose absorption a texture drives:
        int         nVolumeColor;       // its attenuationColor, in pColorSettings
        int         nVolumeDistanceScalar;  // its attenuationDistance, in pScalars
        float       nVolumeStep;        // the step it is added up in
        float       anSettings[ 8 ];    // regolith's, printed's and hair's own (RaySnapshot::EMaterial) (2026-alpha-0.38.4.24)
    };

        // A solid texture (RaySnapshot::STexture).
    struct GTexture
    {
        int         nKind;
        float       nScale;
        float       anOrigin[ 3 ];
        float       anStretch[ 3 ];
        float       nTurbulence;
        int         nOctaves;
        int         nPermute;
        int         nFirstColor;
        int         nColors;
        float       anAxis[ 3 ];
        int         nMode;
        long long   nImage;
        int         nWidth;
        int         nHeight;
        int         bRepeat;
        int         bSrgb;
        float       anUVScale[ 2 ];
        float       anUVOffset[ 2 ];
        int         nMap;
        int         bUV;
        int         nFirstChild;
        int         nChildren;
        int         bAdd;
        float       nLineWidth;
        int         nCavityKey;
        float       anCavity[ 6 ];
        long long   nFirstMip;          // image, filtered: its mipmap levels in pMipPixels, or -1
        int         nMipLevels;
    };

        // A ray's footprint where it met a shape (SFootprint), for the
        // textures shading it read.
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
        float       anDirection[ 3 ];
        float       nAngle;
        float       nFalloff;
        int         nProfile;
        float       nExponent;
        float       nSpread;
        float       nHotspot;
        float       nRim;
        int         nFirstTable;
        int         nTable;
        int         nFilter;                    // its filter's texture, or -1 (2026-alpha-0.38.4.21)
        int         nFilterKind;                // RayShared::ELightFilter
        float       nFilterSize;
        int         nIntensityScalar;           // a mapped strength, in pScalars, or -1
        int         nTintSetting;               // a mapped tint, in pColorSettings, or -1
    };

        // The counts of rays by kind (CRayCounts::EKind).
    enum { COUNT_KINDS = 14 };

        // One launch: a tile of the image, every pixel's samples.
    struct GLaunch
    {
        unsigned long long  nTraversable;           // OptixTraversableHandle
        const GShape       *pShapes;
        const GMaterial    *pMaterials;
        const int          *pTriangles;             // three a triangle: its corners, in pPoints
        const float        *pPoints;                // three a point
        const float        *pFaceNormals;           // three a triangle
        const float        *pPointNormals;          // three a point
        const float        *pAreaSums;              // one a triangle, running within its mesh
        const int          *pCsgParts;              // csgs' parts' shapes
        const RayShared::SLatheRecord *pLathes;     // lathes, and their pieces and regions
        const RayShared::SLathePiece  *pLathePieces;
        const double       *pLatheRegion;
        const RayShared::SBlobRecord *pBlobs;       // blobs, and their balls
        const RayShared::SBlobBall   *pBlobBalls;
        const RayShared::SImplicitRecord *pImplicits;   // implicit surfaces, and their programs
        const RayShared::SExprOp     *pImplicitOps;
        const RayShared::SBezierRecord *pBeziers;   // patch surfaces, and their lists
        const RayShared::SBezierPatch *pBezierPatches;
        const double                 *pBezierPoints;
        const float                  *pBezierPointsF;     // the points, pieces and trees in float
        const RayShared::SBezierPieceF *pBezierPieces;
        const RayShared::SBezierNodeF *pBezierNodes;
        const int                    *pBezierOrder;
        const RayShared::SCurveRecord *pCurves;     // curves (1.8.1): their pieces' points in float, sixteen a piece, in
        const float        *pCurvePoints;           // the shape's frame, and each piece's place in its strand and the
        const int          *pCurveStrand;           // strand's pieces, two a piece; or (2.3.1) grown hairs' points, three
        const float        *pCurveHairs;            // floats each, which their pieces are worked out from (CurvePiece)
        const float        *pCurveRoots;            // fur with "coords": "skin" (1.8): six floats a hair (its root's place in
        int                 nCurves;                // texture space, u, v, whether it has them)
        int                 nCurveRoots;
        RayShared::TVec3<float> oCurveCenter;       // a ball about all the curves, and how far it reaches; 0: there are none
        float               nCurveReach;
        const float        *pSpines;                // round tubes' middle lines, three floats a point
        const int          *pTriangleShape;
        const float        *pPointUVs;              // two a point
        const int          *pAnalytic;              // custom primitive -> shape
        const int          *pAnalyticPiece;         // custom primitive -> a patch surface's piece, or -1: the whole shape
        const GLight       *pLights;
        const int          *pGlowing;               // glowing shapes, by their place among the glowing
        const GObject      *pObjects;               // the scene's objects, for gathered bounce light
        const GPhotonAt    *pPhotonsAt;             // where each photon is
        void               *pStackBlocks;           // shared blocks of rays still to trace, STACK_FAR each (1.1.14)
        unsigned int       *pStackTaken;            // whether each is taken
        int                 nStackBlocks;
        const GPhoton      *pPhotons;               // the caustics photon map (2026-alpha-0.39.3), by cell
        const GPhotonCell  *pPhotonCells;
        const GTexture     *pTextures;
        const GBump        *pBumps;
        const GScalar      *pScalars;
        const GColorSetting *pColorSettings;
        const GMaterialSet *pMaterialSets;
        const int          *pTriangleSets;
        const int          *pCavityPairs;
        const float        *pCavityValues;
        const float        *pMipPixels;
        int                 bTextureFiltering;      // texture filtering: the scene filters its textures
        float               nConeSpread;            // texture filtering: a camera ray's footprint's spread (0: no filtering)
        int                 bSpectral;              // traced spectrally: splits make four wavelengths, not red, green and blue
        float               anSpectrumAverage[ 3 ]; // the color matching fit's averages (RaySpectrum::Weights)
        int                 bMotion;                // motion blur: each camera sample traced at its time in the shutter
        float               anMove[ 3 ];            // and the camera's move over the shutter
        const float        *pFaceColors;
        const GCutout      *pCutouts;
        const GModelImage  *pModelImages;
        const int          *pFaceImages;            // four a face
        const float        *pFaceImageUVs;          // six a face
        const float        *pFaceFactors;           // three a face
        const float        *pFaceAlpha;             // two a face
        const float        *pRestPoints;            // three a posed or pushed mesh's point
        const float        *pFilmWavelengths;
        const float        *pFilmWeights;
        const float        *pSheenTable;
        const int          *pTextureChildren;
        const float        *pTextureWeights;
        const unsigned char *pPermute;
        const float        *pRampColors;
        const unsigned char *pImages;
        const float        *pProfileTables;
        int                 nShapes;
        int                 nLights;
        int                 nGlowing;
        int                 nObjects;
        int                 nLightPicks;            // weighted light sampling's picks (0: every light)
        int                 nTriangles;
            // The kinds of shapes, local shapes, materials, lights and
            // textures the scene has any of, a bit each (1.1.1).
        int                 nShapeKinds;
        int                 nLocalKinds;
        int                 nMaterialKinds;
        int                 nLightKinds;
        int                 nTextureKinds;

            // The camera: an exact pinhole (CCamera::RayDirection).
        float               anPosition[ 3 ];
        float               anForward[ 3 ];
        float               anRight[ 3 ];
        float               anTop[ 3 ];
        float               nHalfWidth;
        float               nHalfHeight;
        int                 nWidth;
        int                 nHeight;
        int                 nGrid;                  // the stratified sampler's (0: one ray at each pixel's middle, -1: corners too)
        int                 bAdaptive;              // the adaptive sampler instead (SharedAdaptive.h)
        int                 nAdaptiveMinimum;
        int                 nAdaptiveMaximum;
        double              dAdaptiveThreshold;
        int                 bAdaptiveChannels;
        const double       *pAdaptiveFactor;        // Student's t by ray count, or NULL
        int                 bLens;                  // a real lens traced on the GPU (pLens)
        const RayShared::TLensRecord<float>  *pLens;     // a real lens traced on the GPU in float (SharedLens.h), or NULL
        const RayShared::TLensSurface<float> *pLensSurfaces;
        const RayShared::TLensPupil<float>   *pLensPupils;
        const float                          *apLensPass[ 4 ];
        const float        *pPrimary;               // a real lens's camera rays, made on the host: eight numbers a ray
                                                    // (origin, direction, weight, channel), the tile's pixels' samples' channels
        int                 nChannels;              // 1, or a chromatic lens's 3
        uint64_t            nSeedKey;
        uint64_t            nNoiseSeed;
        float               nClamp;

            // Haze (RaySnapshot::SSceneSnapshot::aoHazes): the scene's, then
            // its volumes.
        const GHaze        *pHazes;
        int                 nHazes;
        int                 bHaze;

            // The environment (RaySnapshot::SEnvironment).
        int                 bEnvironment;
        int                 bEnvironmentImage;
        float               anZenith[ 3 ];
        float               anHorizon[ 3 ];
        float               anGround[ 3 ];
        float               nSkyExponent;
        float               nSkyIntensity;
        float               nSkyRotation;
        int                 nSkySamples;
        int                 nSkyWidth;
        int                 nSkyHeight;
        const float        *pSkyPixels;
        int                 nMapWidth;
        int                 nMapHeight;
        const float        *pSkyMap;
        int                 nAimWidth;              // where a picture's light is, for hair to aim at (1.8; 0: nowhere)
        int                 nAimHeight;
        const float        *pAimRows;
        const float        *pAimCells;

            // The settings.
        float               anBackground[ 3 ];
        int                 bPath;              // the path integrator, else Ray's own (2026-alpha-0.39.1)
        int                 nIndirectBounces;   // gathered bounce light (2026-alpha-0.39.2; 0: none)
        int                 nIndirectSamples;
        int                 nIndirectMethod;    // 0: aimed at the objects nearby, 1: over the half above
        int                 nIndirectObjects;
        float               nIndirectDistance;
        float               nIndirectStrength;
        int                 nPhotons;           // photon mapped caustics (2026-alpha-0.39.3; 0: none)
        int                 nPhotonSlots;       // the cells' table, a power of two
        double              nCausticRadius;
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
        int                 nPull;                  // > 0: its threads each take the next of this many pixels until none is left
        unsigned int       *pNext;                  // how many have been taken from the end, then whether each pixel is taken
        float              *pColors;                // three a pixel, in the tile's order
            // The passes (Passes.h), when the scene asks for them: nine a
            // tile pixel, the sums of albedo, normal and depth, the samples
            // and the samples that met a surface; NULL without.
        double             *pPasses;
        unsigned long long *pCounts;                // COUNT_KINDS

            // The adaptive sampler through a lens, in rounds: the host makes
            // rays nRoundFirst on (nRoundRays of them) for the pixels still
            // settling, listed in pActive (nActive, the tile's pixel numbers);
            // their sums carry over in pAdaptiveStates, and pSettled says
            // which have enough. nRoundRays 0: one launch, every ray.
        int                 nRoundFirst;
        int                 nRoundRays;
        const int          *pActive;
        int                 nActive;
        RayShared::SAdaptiveState *pAdaptiveStates; // one a tile pixel
        unsigned char      *pSettled;               // one a tile pixel
    };
}

#endif // RAY_GPU_TYPES_H
