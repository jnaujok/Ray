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

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

class CScene;

namespace RaySnapshot
{
    enum EShape
    {
        SHAPE_SPHERE = 0,
        SHAPE_PLANE = 1,
        SHAPE_BOX = 2,
        SHAPE_MESH = 3
    };

    enum EMaterial
    {
        MATERIAL_DIFFUSE = 0,
        MATERIAL_REFLECTIVE = 1,
        MATERIAL_TRANSPARENT = 2,
        MATERIAL_GLOW = 3
    };

    enum ELight
    {
        LIGHT_POINT = 0,
        LIGHT_SPHERE = 1,
        LIGHT_RECTANGLE = 2
    };

        // One material of a shape, with its share (influence).
    struct SMaterial
    {
        int         nKind = MATERIAL_DIFFUSE;
        double      nInfluence = 1.0;
        double      anColor[ 3 ] = { 0.5, 0.5, 0.5 };  // diffuse's, a mirror's filter, glass's tint, the glow's (times its spectrum)
        double      nRoughness = 0.0;                   // a mirror's or glass's GGX roughness
        double      nIndex = 1.0;                       // glass's index of refraction
        int         bFilter = 0;                        // a mirror filters its reflection by its color
        double      anAttenuation[ 3 ] = { 1.0, 1.0, 1.0 };   // glass's attenuationColor
        double      nAttenuationDistance = 0.0;         // and attenuationDistance (0: none)
        double      nIntensity = 1.0;                   // a glow's intensity
        double      nEdge = 0.0;                        // a glow's dimming toward its outline
        int         nSamples = 0;                       // a glow's light samples (0: it doesn't light the scene)
    };

        // An object, flattened.
    struct SShape
    {
        int         nKind = SHAPE_SPHERE;
        int         nObject = -1;               // its index among the scene's objects
        int         nFirstMaterial = 0;         // its materials, in aoMaterials
        int         nMaterials = 0;
        int         bClosed = 0;                // CObjects::IsClosed: a path off it may meet it again
        double      anCenter[ 3 ] = { 0, 0, 0 };    // sphere, box; a plane's point
        double      nRadius = 0.0;              // sphere
        double      anNormal[ 3 ] = { 0, 1, 0 };    // plane
        double      anAxes[ 9 ] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };    // box: its unit axes
        double      anHalf[ 3 ] = { 0.5, 0.5, 0.5 };  // box: half its size along each
        int         nFirstTriangle = 0;         // mesh: its triangles, in anTriangles
        int         nTriangles = 0;
        int         bDoubleSided = 0;           // mesh: hit from behind too
        int         bSmooth = 0;                // mesh: shaded by its corners' normals (anCornerNormals)
        int         nGlowing = -1;              // its place among the glowing objects that light the scene, or -1
        int         nGlowSamples = 0;
        double      anMinimum[ 3 ] = { 0, 0, 0 };   // its bounds (CObjects::GetBounds), for aiming at it
        double      anMaximum[ 3 ] = { 0, 0, 0 };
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
    };

        // The camera: an exact pinhole (CCamera::RayDirection), sampled by
        // the stratified sampler.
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
    std::vector<RaySnapshot::SShape>        aoShapes;
    std::vector<RaySnapshot::SMaterial>     aoMaterials;
        // Mesh triangles: nine numbers each (three corners), placed in the
        // scene, in each mesh's face order; with each face's unit normal
        // (three numbers), corner normals for smooth meshes (nine, else
        // the face's three times), and the running sum of each mesh's
        // face areas (one, from the mesh's first face), as CMesh::AimAt
        // picks a face by.
    std::vector<double>                     anTriangles;
    std::vector<double>                     anFaceNormals;
    std::vector<double>                     anCornerNormals;
    std::vector<double>                     anAreaSums;
    std::vector<int>                        anTriangleShape;        // each triangle's shape
    std::vector<RaySnapshot::SLight>        aoLights;
    std::vector<int>                        anGlowing;              // the glowing shapes that light the scene, in CScene::GetGlowing's order
    std::vector<std::string>                astrUnsupported;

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
};

#endif // __SCENESNAPSHOT_H__
