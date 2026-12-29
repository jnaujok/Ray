/*************************************************************************
*   SSceneSnapshot                                                       *
*                                                                        *
*   A scene flattened into plain arrays for a render backend that can't  *
*   walk Ray's classes (2026-alpha-0.38.1): analytic shapes as tagged    *
*   records, meshes as triangles, materials as tagged parameter records, *
*   lights, the camera and the settings the path integrator reads. It is *
*   built once from a prepared CScene (Build) and is what the GPU        *
*   backend uploads.                                                     *
*                                                                        *
*   Numbers are the scene's own doubles; a backend converts them to      *
*   what it computes in. Anything a snapshot can't carry yet (a texture, *
*   a lens, an object or light of a kind it doesn't know, haze, ...) is  *
*   named in astrUnsupported, so `--device auto` renders that scene on   *
*   the CPU and `--device cuda` says why it won't.                       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SCENESNAPSHOT_H__
#define __SCENESNAPSHOT_H__

#include "SharedHaze.h"
#include "SharedLathe.h"
#include "SharedFields.h"
#include "SharedBezier.h"
#include "SharedCurves.h"
#include <memory>
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

class CScene;

namespace RaySnapshot
{
        // The most hazes a GPU traces through: the scene's own and its volumes.
    enum { HAZES = 8 };
        // The deepest csgs nest (a csg in a csg in a csg).
    enum { CSG_DEPTH = 3 };

    enum EShape
    {
        SHAPE_SPHERE = 0,
        SHAPE_PLANE = 1,
        SHAPE_BOX = 2,
        SHAPE_MESH = 3,
        SHAPE_CONE = 4,             // and cylinders: anCenter its base, anAxes its axis then the two across it
        SHAPE_LOCAL = 5,            // a shape in a frame of its own: anCenter, anAxes its frame's rows, nLocalKind, anLocal
        SHAPE_CSG = 6               // constructive solid geometry: its parts in anCsgParts (2026-alpha-0.38.4.13)
    };

    enum EMaterial
    {
        MATERIAL_DIFFUSE = 0,
        MATERIAL_REFLECTIVE = 1,
        MATERIAL_TRANSPARENT = 2,
        MATERIAL_GLOW = 3,
        MATERIAL_AMBIENT = 4,       // the path tracer leaves it out (it stands in for bounced light)
        MATERIAL_SPECULAR = 5,
        MATERIAL_METAL = 6,
        MATERIAL_PBR = 7,           // metallic-roughness: aoScalars metallic, roughness, ior
        MATERIAL_LAYERED = 8,       // a coat, film and sheen over nBases base materials from nFirstBase
        MATERIAL_REGOLITH = 9,      // anSettings: surge, width, orenNayar, orenNayarWeight (2026-alpha-0.38.4.24)
        MATERIAL_PRINTED = 10,      // its ambient, diffuse and specular parts from nFirstBase, under a tilted normal:
                                    // anSettings layerHeight, bead, axis x, y, z, model space (2026-alpha-0.38.4.24)
        MATERIAL_SUBSURFACE = 11,   // aoColors[ 0 ] its radius, nSamples its probes (2026-alpha-0.38.4.24)
        MATERIAL_HAIR = 12          // hair (1.8): anSettings the HAIR_ numbers, aoScalars the SCALAR_HAIR_ ones, aoColors[ 0 ] its highlight
    };

    enum ETexture
    {
        TEXTURE_NOISE = 0,
        TEXTURE_MARBLE = 1,
        TEXTURE_WOOD = 2,
        TEXTURE_CELLS = 3,
        TEXTURE_CHECKER = 4,        // two colors in the ramp, nScale the square's size, nMode 1 for solid
        TEXTURE_IMAGE = 5,          // abImages from nImage, nWidth by nHeight
        TEXTURE_FACE_COLORS = 6,    // a model's face colors (anFaceColors) or images (nMap, bUV), else the ramp's one color
        TEXTURE_COMBINE = 7,        // anTextureChildren from nFirstChild, multiplied (or added with anTextureWeights), times the ramp's color
        TEXTURE_CAUSTICS = 8,       // the web of lines (2026-alpha-0.38.4.21): nMode its layers, nLineWidth its lines' width
        TEXTURE_CAVITY = 9,         // a mesh's hollows (2026-alpha-0.38.4.22): nCavityKey, anCavity; the ramp's surface, color and worn
                                    // colors; its children the surface's texture (bAdd & 1) and the noise (bAdd & 2)
        TEXTURE_LAYERS = 10,         // printed layers (2026-alpha-0.38.4.24): anAxis, nMode 1 in texture space (else the hit point's)
        TEXTURE_BRICKS = 11,        // anCavity its numbers (CBricksTexture), nMode its axis twice and mode, bUV 1 on the surface
        TEXTURE_STRATA = 12,        // anCavity[ 0 ] its edge, nMode its mode
        TEXTURE_BARK = 13           // anCavity its length and furrow
    };

    enum ELight
    {
        LIGHT_POINT = 0,
        LIGHT_SPHERE = 1,
        LIGHT_RECTANGLE = 2,
        LIGHT_SUN = 3,
        LIGHT_SPOT = 4
    };

        // A texture (2026-alpha-0.38.3): the solid ones, a ramp of colors
        // over a pattern of the point in the texture's own space.
    struct STexture
    {
        int         nKind = TEXTURE_NOISE;
        double      nScale = 1.0;
        double      anOrigin[ 3 ] = { 0, 0, 0 };
        double      anStretch[ 3 ] = { 1, 1, 1 };
        double      nTurbulence = 0.0;
        int         nOctaves = 6;
        int         nPermute = 0;               // its shuffle, 512 bytes from here in abPermute
        int         nFirstColor = 0;            // its ramp, in anRampColors (three numbers a color)
        int         nColors = 0;
        double      anAxis[ 3 ] = { 0, 1, 0 };  // marble's and wood's
        int         nMode = 0;                  // cells': CCellsTexture::EMode
        long long   nImage = 0;                 // an image's pixels, in abImages (three bytes a pixel, top row first)
        int         nWidth = 0;
        int         nHeight = 0;
        int         bRepeat = 1;
        int         bSrgb = 0;
        double      anUVScale[ 2 ] = { 1, 1 };
        double      anUVOffset[ 2 ] = { 0, 0 };
        int         nMap = 0;                   // face colors: which of a model's images (ModelFile::EMap)
        int         bUV = 0;                    // face colors: the base color image through the face's coordinates
        int         nFirstChild = 0;            // combine: its textures, in anTextureChildren (and weights)
        int         nChildren = 0;
        int         bAdd = 0;
        double      nLineWidth = 0.12;          // caustics'
        long long   nFirstMip = -1;             // image, filtered: its mipmap levels in anMipPixels (three floats a pixel), or -1
        int         nMipLevels = 0;
        int         nCavityKey = -1;            // cavity: its values' key in aoCavityKeys
        double      anCavity[ 6 ] = { 0, 0, 0, 0, 0, 0 };   // cavity: low, high, amount, jitter, worn to, worn (1) or not (0)
    };

        // A kind of mesh cavity values (CMesh::SurfaceCavity): kind 0 its
        // cavity, 1 its bend and 2 its depth over a distance and corner.
    struct SCavityKey
    {
        int         nKind = 0;
        double      nDistance = 0.0;
        double      nCorner = 0.0;
    };

        // A number setting a texture may drive (CScalarMap): its constant,
        // or its texture's channel scaled, moved and kept within a range.
    struct SScalar
    {
        double      nValue = 0.0;
        int         nTexture = -1;              // in aoTextures, or -1: the constant
        int         nChannel = 0;               // CMapBase::EChannel
        double      nScale = 1.0;
        double      nOffset = 0.0;
        double      nMin = -1e300;
        double      nMax = 1e300;
    };

    enum { SCALAR_METALLIC = 0, SCALAR_ROUGHNESS = 1, SCALAR_IOR = 2,
           SCALAR_COAT_WEIGHT = 0, SCALAR_COAT_IOR = 1, SCALAR_COAT_ROUGHNESS = 2, SCALAR_FILM_WEIGHT = 3, SCALAR_FILM_THICKNESS = 4,
           SCALAR_FILM_IOR = 5, SCALAR_FILM_OVER = 6, SCALAR_SHEEN_ROUGHNESS = 7, SCALARS = 8 };

        // A color setting a texture may drive (a CColorMap read through
        // CMaterial::ColorAt: the material's own texture first).
    struct SColorSetting
    {
        double      anColor[ 3 ] = { 1, 1, 1 };
        int         nTexture = -1;
        double      nScale = 1.0;
        double      nOffset = 0.0;
    };

    enum { COLOR_COAT_TINT = 0, COLOR_SHEEN = 1, COLORS = 2 };

        // A hair material's numbers (1.8): in aoScalars, and in anSettings
        // (HAIR_MODEL: 0 Chiang's, 1 Kajiya and Kay's; HAIR_COLORED: its
        // pigment comes from its color, not its melanin).
    enum { SCALAR_HAIR_MELANIN = 0, SCALAR_HAIR_PHEOMELANIN = 1, SCALAR_HAIR_ROUGHNESS = 2, SCALAR_HAIR_AROUND = 3, HAIR_SCALARS = 4 };
    enum { HAIR_MODEL = 0, HAIR_COLORED = 1, HAIR_TILT = 2, HAIR_INDEX = 3, HAIR_SHININESS = 4 };

        // A layered material's parts (nLayers).
    enum { LAYER_COAT = 1, LAYER_FILM = 2, LAYER_SHEEN = 4, LAYER_HIGHLIGHT = 8, LAYER_TINTED = 16, LAYER_LIT_BY_SKY = 32 };

        // One material of a shape, with its share (influence).
    struct SMaterial
    {
        int         nKind = MATERIAL_DIFFUSE;
        double      nInfluence = 1.0;
        SScalar     oInfluence;                         // and the texture driving it (nTexture -1: the constant)
        double      anColor[ 3 ] = { 0.5, 0.5, 0.5 };  // diffuse's, a mirror's filter, glass's tint, the glow's (times its spectrum)
        double      nRoughness = 0.0;                   // a mirror's or glass's GGX roughness
        double      nIndex = 1.0;                       // glass's index of refraction
        double      nAbbe = 0.0;                        // and its Abbe number (0: it doesn't disperse) (2026-alpha-0.38.4.23)
        int         bFilter = 0;                        // a mirror filters its reflection by its color
        double      anAttenuation[ 3 ] = { 1.0, 1.0, 1.0 };   // glass's attenuationColor
        double      nAttenuationDistance = 0.0;         // and attenuationDistance (0: none)
        double      nIntensity = 1.0;                   // a glow's intensity
        double      nEdge = 0.0;                        // a glow's dimming toward its outline
        int         nSamples = 0;                       // a glow's light samples (0: it doesn't light the scene)
        double      nPower = 0.1;                       // specular: Beckmann's m
        double      anN[ 3 ] = { 1, 1, 1 };             // metal: n and k, red, green and blue
        double      anK[ 3 ] = { 0, 0, 0 };
        int         nTexture = -1;                      // its color's texture, in aoTextures, or -1
        double      nTextureScale = 1.0;                // and what the texture's color is scaled by
        double      nTextureOffset = 0.0;               // and moved by (a color map's)
        SScalar     aoScalars[ SCALARS ];               // pbr: metallic, roughness, ior; layered: SCALAR_COAT_WEIGHT on
        SColorSetting aoColors[ COLORS ];               // layered: the coat's tint, the sheen's color
        int         nFirstBase = 0;                     // layered: its base materials, in aoMaterials
        int         nBases = 0;
        int         nLayers = 0;                        // layered: LAYER_ flags
        SScalar     oIndex;                             // glass's index texture (nTexture -1: nIndex) (2026-alpha-0.38.4.21)
        SScalar     oRoughness;                         // a mirror's or glass's roughness texture (nTexture -1: nRoughness) (2026-alpha-0.38.4.21)
        int         bVolume = 0;                        // glass whose absorption a texture drives: its
        SColorSetting oVolumeColor;                     // attenuationColor,
        SScalar     oVolumeDistance;                    // attenuationDistance
        double      nVolumeStep = 0.05;                 // and the step it is added up in
        double      anSettings[ 8 ] = { 0, 0, 0, 0, 0, 0, 0, 0 };  // regolith's and printed's own (EMaterial) (2026-alpha-0.38.4.24)
    };

        // An object, flattened.
        // A scene object as gathered bounce light aims at it (CObjects::
        // IndirectShade, 2026-alpha-0.39.2): its bounds, or the plane it
        // lies in, and whether it is closed.
    struct SObject
    {
        int         bBounded = 0;               // CObjects::GetBounds
        double      anMinimum[ 3 ] = { 0, 0, 0 };
        double      anMaximum[ 3 ] = { 0, 0, 0 };
        int         bPlane = 0;                 // CObjects::PlaneOf
        double      anPoint[ 3 ] = { 0, 0, 0 };
        double      anNormal[ 3 ] = { 0, 0, 0 };
        int         bClosed = 0;
    };

        // A caustics photon (2026-alpha-0.39.3; CPhotonMap's SPhoton).
    struct SPhoton
    {
        float       anAt[ 3 ];
        float       anPower[ 3 ];
        float       anWay[ 3 ];
    };

        // A cell of the photon map's grid, in an open-addressed table the
        // GPU looks a cell's key up in (nKey all ones: an empty slot).
    struct SPhotonCell
    {
        unsigned long long nKey;
        unsigned int       nFirst;
        unsigned int       nCount;
    };

        // The slot a cell's key starts looking in, of nSlots (a power of
        // two): the key's bits well mixed (splitmix64's finish), since a
        // cell's neighbours differ in only a few of them. The GPU's
        // PhotonCellFind (PathTracer.cu) starts in the same slot.
    inline unsigned long long PhotonSlot( unsigned long long nKey, unsigned long long nSlots )
    {
        nKey = ( nKey ^ ( nKey >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
        nKey = ( nKey ^ ( nKey >> 27 ) ) * 0x94D049BB133111EBULL;
        nKey = nKey ^ ( nKey >> 31 );
        return nKey & ( nSlots - 1 );
    }

    struct SShape
    {
        int         nKind = SHAPE_SPHERE;
        int         nObject = -1;               // its index among the scene's objects
        int         nFirstMaterial = 0;         // its materials, in aoMaterials
        int         nMaterials = 0;
        int         bClosed = 0;                // CObjects::IsClosed: a path off it may meet it again
        int         nMotionStep = 0;            // a moving or animated object's copy: the step of the shutter it is in,
        int         nMotionSteps = 1;           // of its object's steps (CMoving::Now); 1: there at every time
        double      anCenter[ 3 ] = { 0, 0, 0 };    // sphere, box; a plane's point
        double      nRadius = 0.0;              // sphere
        double      anNormal[ 3 ] = { 0, 1, 0 };    // plane
        double      anAxes[ 9 ] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };    // box: its unit axes
        double      anHalf[ 3 ] = { 0.5, 0.5, 0.5 };  // box: half its size along each
        int         nFirstTriangle = 0;         // mesh: its triangles, in anTriangles
        int         nTriangles = 0;
        int         bDoubleSided = 0;           // mesh: hit from behind too
        int         bSmooth = 0;                // mesh: shaded by its corners' normals (anPointNormals)
        double      nHeight = 0.0;              // cone: from base to top
        double      nTopRadius = 0.0;           // cone: nRadius is its base's
        double      nSlope = 0.0;
        int         bCapped = 0;
        double      nMinimumT = -1.0;           // a ray leaving it may meet it again past this (an open cone); -1: never
        int         nBump = -1;                 // its bump map, in aoBumps, or -1
        int         nTriangleSets = -1;         // mesh: its faces' material sets begin here in anTriangleSets (-1: all its own)
        int         nFirstCavity = -1;          // mesh: its cavity values' (key, start) pairs in anCavityPairs
        int         nCavities = 0;
        int         nFirstColor = -1;           // mesh: its faces' colors begin here in anFaceColors (four numbers a face), or -1
        int         nCutout = -1;               // mesh: its cut-out, in aoCutouts, or -1
        int         nFirstFace = -1;            // mesh: its faces' model images, image coordinates, factors and alpha begin here
                                                // (anFaceImages, anFaceImageUVs, anFaceFactors, anFaceAlpha), or -1
        int         nLocalKind = 0;             // a local shape's RayShared::ELocalShape
        double      anLocal[ 8 ] = { 0, 0, 0, 0, 0, 0, 0, 0 };
        int         nGlowing = -1;              // its place among the glowing objects that light the scene, or -1
        int         nGlowSamples = 0;
        double      anMinimum[ 3 ] = { 0, 0, 0 };   // its bounds (CObjects::GetBounds), for aiming at it
        double      anMaximum[ 3 ] = { 0, 0, 0 };
        int         bHasUV = 1;                 // CObjects::SurfaceCoords answers (a mesh: with its corners' coordinates)
        int         bTextureFrame = 0;          // textures read the point through anTextureFrame (CObjects::TextureSpace)
        double      anTextureFrame[ 12 ] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
        int         nFirstRest = 0;             // a posed or pushed mesh: one more than where its points begin in anRestPoints; 0: none
        int         nFirstPoint = 0;            // mesh: where its points begin in anPoints
        int         nFirstSpine = -1;           // a round tube (CSweep): its middle line's points begin here in anSpines, or -1
        int         nSpinePoints = 0;
        double      nSweepRadius = 0.0;
        int         nSweepSegments = 0;
        int         nCsgRoot = -1;              // a csg's part: the outermost csg it is in (its shape); not traced on its own
        int         nCsgOperation = 0;          // a csg: CCsg::EOperation
        int         nFirstPart = 0;             // a csg: its parts' shapes from here in anCsgParts
        int         nParts = 0;
        double      nCsgEpsilon = 0.0;          // a csg: a hair, for its size (CCsg's)
    };

        // A light.
    struct SLight
    {
        int         nKind = LIGHT_POINT;
        int         nLight = -1;                // its index among the scene's lights (its sample purpose)
        double      anPosition[ 3 ] = { 0, 0, 0 };
        double      anColor[ 3 ] = { 1, 1, 1 };     // times its spectrum
        double      nRadius = 0.0;              // sphere light
        double      anEdge1[ 3 ] = { 1, 0, 0 };     // rectangle light
        double      anEdge2[ 3 ] = { 0, 0, 1 };
        int         nSamples = 0;               // area lights: shadow rays (0: a point)
        int         nAttenuation = 0;           // RayShared::EAttenuation
        double      nDistance = 1.0;            // where an attenuated light is full
        double      anDirection[ 3 ] = { 0, -1, 0 };    // the sun's and a spot's
        double      nAngle = 0.0;               // the sun's disc, a spot's cone (degrees)
        double      nFalloff = 0.0;             // a spot's edge
        int         nProfile = 0;               // a spot's beam (RayShared::EProfile)
        double      nExponent = 1.0;
        double      nSpread = 0.0;
        double      nHotspot = 0.0;
        double      nRim = 0.35;
        int         nFirstTable = 0;            // a table profile's, in anProfileTables
        int         nTable = 0;
        int         nFilter = -1;               // its filter's texture, in aoTextures (2026-alpha-0.38.4.21)
        int         nFilterKind = 0;            // RayShared::ELightFilter
        double      nFilterSize = 1.0;
        SScalar     oIntensity;                 // a mapped strength (nTexture -1: in anColor)
        SColorSetting oTint;                    // a mapped tint (nTexture -1: in anColor)
    };

        // The camera: an exact pinhole (CCamera::RayDirection), sampled by
        // the stratified sampler, or one ray at each pixel's middle (the
        // "none" sampler, nGrid 0), or its middle and four corners (the
        // "corners" sampler, nGrid -1).
    struct SCamera
    {
        double      anPosition[ 3 ] = { 0, 0, 0 };
        double      anForward[ 3 ] = { 0, 0, 1 };
        double      anRight[ 3 ] = { 1, 0, 0 };
        double      anTop[ 3 ] = { 0, 1, 0 };
        double      nVerticalAngle = 0.0;       // radians
        int         nWidth = 0;
        int         nHeight = 0;
        int         nGrid = 1;                  // stratified: rays a pixel, nGrid by nGrid
        uint64_t    nSeedKey = 0;               // stratified: its seed's key, with the noise seed in
        uint64_t    nNoiseSeed = 0;             // the scene's noise seed (0: none)
        double      nClamp = 0.0;               // CCamera::ClampSample's limit (0: none)
        double      nConeSpread = 0.0;          // texture filtering: a camera ray's footprint's growth with distance (CRay::CreateRay)
        int         bSpectral = 0;              // traced spectrally: splits make wavelengths (RaySpectrum), not red, green and blue
        double      anSpectrumAverage[ 3 ] = { 1, 1, 1 };  // and the color matching fit's averages (RaySpectrum::Weights)
        int         bMotion = 0;                // motion blur: each sample is traced at its time in the shutter (CRay::ShutterTime)
        double      anMove[ 3 ] = { 0, 0, 0 };  // and the camera moves by this over the shutter (CCamera::GetMove)
        int         bLens = 0;                  // a real lens: the camera's rays come from CCamera::PrimaryRay on the host
        int         nChannels = 1;              // a chromatic lens's three
        int         bAdaptive = 0;              // the adaptive sampler (nSeedKey its seeded key): rays until the pixel settles
        int         nAdaptiveMinimum = 9;
        int         nAdaptiveMaximum = 64;
        double      nAdaptiveThreshold = 0.01;
        int         bAdaptiveChannels = 0;
        std::vector<double> adAdaptiveFactor;   // Student's t by ray count, or empty
    };
}

namespace RaySnapshot
{
        // A bump map (CBumpMap): its texture, heights (mode 0) or a normal
        // map (1), and its numbers.
    struct SBump
    {
        int         nTexture = -1;
        int         nMode = 0;
        SScalar     oDepth;
        SScalar     oStrength;
        double      nStep = 0.001;
    };

        // A picture of a model's (a glTF file's images): its pixels and
        // alpha in abImages.
    struct SModelImage
    {
        long long   nImage = 0;
        long long   nAlpha = -1;
        int         nWidth = 0;
        int         nHeight = 0;
    };

        // A set of materials a mesh's faces wear instead of the mesh's own
        // (a part's, CMesh::FaceMaterials): in aoMaterials, with its bump.
    struct SMaterialSet
    {
        int         nFirst = 0;
        int         nCount = 0;
        int         nBump = -1;
    };

        // A mesh's alpha cut-out (CMesh::SCutout): one channel of a picture
        // through the faces' surface coordinates, cut away below nCutoff.
    struct SCutout
    {
        long long   nImage = 0;                 // its pixels, in abImages (three bytes a pixel, top row first)
        long long   nAlpha = -1;                // its alpha, in abImages (a byte a pixel), or -1: opaque
        int         nWidth = 0;
        int         nHeight = 0;
        int         nChannel = 0;               // RayShared::EImageChannel
        double      nCutoff = 0.5;
        double      anUVScale[ 2 ] = { 1, 1 };
        double      anUVOffset[ 2 ] = { 0, 0 };
        int         bRepeat = 1;
    };

        // A haze or a volume (CHaze): its settings as the shared code's,
        // and its density's texture when it has one.
    struct SHaze
    {
        RayShared::THaze<double> oHaze;
        SScalar     oDensity;
    };

        // The environment: a gradient sky or an equirectangular picture,
        // and the light the whole sky sends each way a surface can face.
    struct SEnvironment
    {
        int         bOn = 0;
        int         bImage = 0;
        double      anZenith[ 3 ] = { 0, 0, 0 };
        double      anHorizon[ 3 ] = { 0, 0, 0 };
        double      anGround[ 3 ] = { 0, 0, 0 };
        double      nExponent = 1.0;
        double      nIntensity = 1.0;
        double      nRotation = 0.0;            // degrees about +y
        int         nSamples = 0;               // shadow rays toward the sky (0: it only is seen)
        int         nWidth = 0;                 // the picture
        int         nHeight = 0;
        std::vector<float> anPixels;
        int         nMapWidth = 0;              // the irradiance map (CEnvironment::IrradianceIn)
        int         nMapHeight = 0;
        std::vector<float> anMap;
        int         nAimWidth = 0;              // where a picture's light is, for hair to aim at (CEnvironment::AimLight):
        int         nAimHeight = 0;             // its rows' shares added up (nAimHeight + 1), and each row's cells'
        std::vector<double> anAimRows;          // (nAimWidth + 1 a row)
        std::vector<double> anAimCells;
    };
}

struct SSceneSnapshot
{
    RaySnapshot::SCamera                    oCamera;
    double                                  anBackground[ 3 ] = { 0, 0, 0 };
    int                                     bPath = 0;              // the path integrator (else Whitted)
    int                                     nPathBounces = 8;
    int                                     nPathRoulette = 3;
    int                                     nMaximumDepth = 16;
    double                                  nDepthThreshold = 0.0;
    int                                     nLightPicks = 0;        // weighted light sampling (0: every light)
        // Gathered bounce light (Ray's own integrator, 2026-alpha-0.39.2):
        // CSettings' indirect settings, and the scene's objects it aims at.
    int                                     nIndirectBounces = 0;
    int                                     nIndirectSamples = 1;
    int                                     nIndirectMethod = 0;    // CSettings::INDIRECT_OBJECTS or INDIRECT_HEMISPHERE
    int                                     nIndirectObjects = 4;
    double                                  nIndirectDistance = 1.0;
    double                                  nIndirectStrength = 1.0;
    std::vector<RaySnapshot::SObject>       aoObjects;
        // The caustics photon map (2026-alpha-0.39.3), as CPhotonMap keeps it:
        // the photons by cell, and the cells (a power of two of slots).
    double                                  nCausticRadius = 1.0;
    std::vector<RaySnapshot::SPhoton>       aoPhotons;
    std::vector<RaySnapshot::SPhotonCell>   aoPhotonCells;
    int                                     bTextureFiltering = 0;  // checker and image textures average over each ray's footprint
    std::vector<RaySnapshot::SShape>        aoShapes;
    std::vector<RaySnapshot::SMaterial>     aoMaterials;
        // Mesh triangles: nine numbers each (three corners), placed in the
        // scene, in each mesh's face order; with each face's unit normal
        // (three numbers), corner normals for smooth meshes (nine, else
        // the face's three times), and the running sum of each mesh's
        // face areas (one, from the mesh's first face), as CMesh::AimAt
        // picks a face by.
        // Meshes' points, each kept once for all the faces about it that
        // agree on it: a face is three of them.
    std::vector<int>                        anTriangles;            // three a triangle: its corners, in anPoints
    std::vector<float>                      anPoints;               // three a point: where it is
    std::vector<float>                      anPointNormals;         // three a point, for a smooth mesh (else 0)
    std::vector<float>                      anPointUVs;             // two a point (0 without)
    std::vector<float>                      anFaceNormals;
    std::vector<double>                     anAreaSums;
    std::vector<double>                     anSpines;               // round tubes' middle lines, three numbers a point
    std::vector<int>                        anCsgParts;             // csgs' parts' shapes, each csg's in order
    int                                     nCsgDepth = 0;          // while a csg's parts are taken: how deep
    std::vector<int>                        anTriangleShape;        // each triangle's shape
    std::vector<RaySnapshot::SLight>        aoLights;
    RaySnapshot::SEnvironment               oEnvironment;
    int                                     bHaze = 0;              // aoHazes starts with the scene's haze
    std::vector<RaySnapshot::SHaze>         aoHazes;                // the scene's haze, then its volumes
    std::vector<RaySnapshot::SBump>         aoBumps;
    std::vector<RaySnapshot::SMaterialSet>  aoMaterialSets;
    std::vector<RaySnapshot::SCutout>       aoCutouts;
    std::vector<RayShared::SLatheRecord>    aoLathes;               // lathes (SHAPE_LOCAL, LOCAL_LATHE)
    std::vector<RayShared::SLathePiece>     aoLathePieces;
    std::vector<double>                     anLatheRegion;          // x, y a point
    std::vector<RayShared::SBlobRecord>     aoBlobs;                // blobs (SHAPE_LOCAL, LOCAL_BLOB)
    std::vector<RayShared::SBlobBall>       aoBlobBalls;
    std::vector<RayShared::SImplicitRecord> aoImplicits;            // implicit surfaces (SHAPE_LOCAL, LOCAL_IMPLICIT)
    std::vector<RayShared::SExprOp>         aoImplicitOps;          // and their formulas' programs
    std::vector<RayShared::SBezierRecord>   aoBeziers;              // patch surfaces (SHAPE_LOCAL, LOCAL_BEZIER)
    std::vector<RayShared::SBezierPatch>    aoBezierPatches;        // their patches,
    std::vector<double>                     anBezierPoints;         // the patches' points (four numbers each),
    std::vector<RayShared::SBezierPiece>    aoBezierPieces;         // the flat pieces,
    std::vector<RayShared::SBezierNode>     aoBezierNodes;          // the pieces' trees
    std::vector<int>                        anBezierOrder;          // and the trees' leaves' pieces
    std::vector<RayShared::SCurveRecord>    aoCurves;               // strands (SHAPE_LOCAL, LOCAL_CURVES; 1.8.1)
        // One a curves object: grown hairs' points (three numbers each, in
        // the shape's frame), shared with the object rather than copied, as
        // there can be millions; NULL for strands the scene gives, whose
        // pieces are the two after it.
    std::vector<std::shared_ptr<const std::vector<double>>> apCurveHairs;
    std::vector<double>                     anCurvePoints;          // pieces' points, sixteen numbers a piece, in the shape's frame,
    std::vector<int>                        anCurveStrand;          // and two a piece: its place in its strand, and the strand's pieces
    std::vector<float>                      anCurveRoots;           // where hairs grow from (fur with "coords": "skin"), six a hair: the
                                                                    // place in the scene, the skin's coordinates there, and whether it has any
    std::vector<RaySnapshot::SModelImage>   aoModelImages;
    std::vector<const void *>               apModelImageKeys;       // the decoded image each came from, so each goes once
    std::vector<int>                        anFaceImages;           // four a face (ModelFile::EMap): in aoModelImages, or -1
    std::vector<double>                     anFaceImageUVs;         // six a face
    std::vector<double>                     anFaceFactors;          // three a face: the base color image's factor
    std::vector<double>                     anFaceAlpha;            // two a face: its part's base alpha, and its cutoff (-1: not cut)
    std::vector<float>                      anRestPoints;           // three a posed or pushed mesh's point: where it was, for its textures
    std::vector<double>                     anFilmWavelengths;      // layered materials: the film's wavelengths, their weights
    std::vector<double>                     anFilmWeights;          // (three a wavelength) and the sheen's albedo table (SharedLayers.h)
    std::vector<double>                     anSheenTable;
    std::vector<int>                        anTextureChildren;      // combine textures' parts, in aoTextures
    std::vector<double>                     anTextureWeights;
    std::vector<int>                        anTriangleSets;         // a face's material set, or -1 for its mesh's own
    std::vector<RaySnapshot::SCavityKey>    aoCavityKeys;           // the kinds of cavity values textures read
    std::vector<float>                      anMipPixels;            // filtered images' mipmap levels (CImageTexture::Mips)
    std::vector<int>                        anCavityPairs;          // a mesh's (key, start in anCavityValues) pairs
    std::vector<double>                     anCavityValues;         // three a face: its corners' values
    std::vector<double>                     anFaceColors;           // red, green, blue, and 1 if the face has a color
    std::vector<double>                     anProfileTables;
    std::vector<RaySnapshot::STexture>      aoTextures;
    std::vector<unsigned char>              abPermute;              // the solid textures' shuffles, 512 bytes each
    std::vector<double>                     anRampColors;
    std::vector<unsigned char>              abImages;               // the image textures' pixels
    std::vector<int>                        anGlowing;              // the glowing shapes that light the scene, in CScene::GetGlowing's order
    std::vector<std::string>                astrUnsupported;
    int                                     nNotes = 0;             // Unsupported calls, repeats too

        /// Flattens oScene (prepared to trace). Returns FALSE if some of
        /// it can't be carried (astrUnsupported says what); the rest is
        /// filled in all the same.
    bool                Build( CScene &oScene );
        /// Whether every part of the scene was carried.
    bool                IsComplete( void ) const { return astrUnsupported.empty(); }
        /// What's unsupported, as one line ("" if nothing).
    std::string         Unsupported( void ) const;
        /// About how many bytes it takes, for checking against a device.
    size_t              Bytes( void ) const;
        /// Notes a part it can't carry, once.
    void                Unsupported( const std::string &strWhat );
        /// Adds a list of materials to aoMaterials, nCount of them from
        /// nFirst. FALSE (noted) if one can't be carried.
    bool                AddMaterials( class CMaterialList &oMaterials, int &nFirst, int &nCount );
        /// Adds a list of materials (and a bump, or NULL) as a material
        /// set, returning its index, or -1 (noted) if it can't be carried.
    int                 AddMaterialSet( class CMaterialList &oMaterials, const class CBumpMap *pBump );
        /// Adds a texture (scaled and moved as a color map is), returning
        /// its index, or -1 (noted) if it can't be carried.
    int                 AddTexture( const class CTexture *pTexture );
        /// The index of a kind of cavity values in aoCavityKeys, added if new.
    int                 CavityKey( int nKind, double nDistance, double nCorner );
};

#endif // __SCENESNAPSHOT_H__
