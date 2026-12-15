/*************************************************************************
*   SSceneSnapshot                                                       *
*                                                                        *
*   The scene flattened for a render backend (see SceneSnapshot.h).      *
*   Each class that a snapshot can carry fills its own record here       *
*   (its Snapshot), so the records read the classes' own members.        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "SceneSnapshot.h"
#include "Scene.h"
#include "Camera.h"
#include "Light.h"
#include "PtLight.h"
#include "SphereLight.h"
#include "RectangleLight.h"
#include "Sphere.h"
#include "Plane.h"
#include "Box.h"
#include "Mesh.h"
#include "DiffuseMaterial.h"
#include "ReflectiveMaterial.h"
#include "TransparentMaterial.h"
#include "GlowMaterial.h"
#include "StratifiedSampler.h"
#include "Sampling.h"

#include <string.h>

namespace
{
    void Put( double anTo[ 3 ], const CVector &oFrom )
    {
        CVector oCopy( oFrom );

        anTo[ 0 ] = (double)oCopy.GetX();
        anTo[ 1 ] = (double)oCopy.GetY();
        anTo[ 2 ] = (double)oCopy.GetZ();
    }

    void Put( double anTo[ 3 ], const CColor &oFrom )
    {
        CColor oCopy( oFrom );

        anTo[ 0 ] = (double)oCopy.GetR();
        anTo[ 1 ] = (double)oCopy.GetG();
        anTo[ 2 ] = (double)oCopy.GetB();
    }

    std::string TypeOf( LPCSTR strClass )
    {
        std::string strName( strClass ? strClass : "?" );

        return ( strName.size() > 1 && strName[ 0 ] == 'C' ) ? strName.substr( 1 ) : strName;
    }
}

void SSceneSnapshot::Unsupported( const std::string &strWhat )
{
    for ( size_t nAt = 0; nAt < astrUnsupported.size(); nAt++ )
    {
        if ( astrUnsupported[ nAt ] == strWhat )
            return;
    }
    astrUnsupported.push_back( strWhat );
}

std::string SSceneSnapshot::Unsupported( void ) const
{
    std::string strAll;

    for ( size_t nAt = 0; nAt < astrUnsupported.size(); nAt++ )
    {
        if ( nAt > 0 )
            strAll += ", ";
        strAll += astrUnsupported[ nAt ];
    }
    return strAll;
}

size_t SSceneSnapshot::Bytes( void ) const
{
    return sizeof( *this ) + aoShapes.size() * sizeof( RaySnapshot::SShape ) + aoMaterials.size() * sizeof( RaySnapshot::SMaterial ) +
           ( anTriangles.size() + anFaceNormals.size() + anCornerNormals.size() + anAreaSums.size() ) * sizeof( double ) +
           anTriangleShape.size() * sizeof( int ) + aoLights.size() * sizeof( RaySnapshot::SLight ) + anGlowing.size() * sizeof( int );
}

bool SSceneSnapshot::Build( CScene &oScene )
{
    CSettings  &oSettings = oScene.GetSettings();
    CCamera    &oSceneCamera = oScene.GetCamera();

    *this = SSceneSnapshot();

        // The settings the path integrator reads.
    bPath = oSettings.IsPathTracing() ? 1 : 0;
    nPathBounces = oSettings.GetPathBounces();
    nPathRoulette = oSettings.GetPathRoulette();
    nMaximumDepth = oSettings.GetMaximumDepth();
    nDepthThreshold = (double)oSettings.GetDepthThreshold();
    nLightPicks = oSettings.GetLightPicks();
    Put( anBackground, oScene.GetBackground() );
    if ( ! bPath )
        Unsupported( "the Whitted integrator" );
    if ( nLightPicks > 0 )
        Unsupported( "weighted light sampling" );
    if ( oScene.GetEnvironment() )
        Unsupported( "an environment" );
    if ( oScene.HasAtmosphere() )
        Unsupported( "haze" );
    if ( oScene.GetCaustics().Size() > 0 )
        Unsupported( "photon-mapped caustics" );
    if ( oScene.HasMotion() )
        Unsupported( "motion" );
    if ( oSettings.GetPasses() )
        Unsupported( "passes" );

        // The camera: an exact pinhole, the stratified sampler.
    RaySnapshot::SCamera &oShot = this->oCamera;

    Put( oShot.anPosition, oSceneCamera.GetPosition() );
    Put( oShot.anForward, oSceneCamera.GetForward() );
    Put( oShot.anRight, oSceneCamera.GetRight() );
    Put( oShot.anTop, oSceneCamera.GetTop() );
    oShot.nVerticalAngle = (double)oSceneCamera.GetVerticalAngle();
    oShot.nWidth = oSettings.GetImageWidth();
    oShot.nHeight = oSettings.GetImageHeight();
    oShot.nNoiseSeed = oSettings.NoiseKey();
    oShot.nClamp = (double)oSceneCamera.GetClamp();
    if ( oSceneCamera.GetLens() )
        Unsupported( "a lens" );
    if ( oSceneCamera.IsPanorama() )
        Unsupported( "a panorama camera" );
    if ( oSceneCamera.IsMirrored() )
        Unsupported( "a mirrored camera" );
    if ( oSceneCamera.IsSpectral() )
        Unsupported( "spectral tracing" );
    if ( oSceneCamera.GetFilters().IsOn() )
        Unsupported( "camera filters" );
    if ( oSceneCamera.Moves() )
        Unsupported( "a moving camera" );

    RayPolarizer::SState oPolarizer;

    if ( oSceneCamera.GetPolarizer( oPolarizer ) )
        Unsupported( "a polarizer" );

    CStratifiedSampler *pStratified = dynamic_cast<CStratifiedSampler *>( &oSceneCamera.GetSampler() );

    if ( pStratified )
    {
            // Its seed's key as the sampler makes it, with the noise seed
            // mixed in as the tile tracer arms it.
        uint64_t nKey = RayShared::Mix( (uint64_t)(uint32_t)pStratified->GetSeed() );

        oShot.nGrid = pStratified->GetGrid();
        oShot.nSeedKey = ( oShot.nNoiseSeed == 0 ) ? nKey : RayShared::Mix( nKey ^ oShot.nNoiseSeed );
    }
    else
        Unsupported( std::string( "the " ) + oSceneCamera.GetSampler().GetName() + " sampler" );

        // The objects, and which of them glow to light the scene.
    const std::vector<int> &anGlowingObjects = oScene.GetGlowing();

    for ( int nObject = 0; nObject < oScene.GetObjectCount(); nObject++ )
    {
        CObjects           *pObject = oScene.GetObjectAt( nObject );
        RaySnapshot::SShape oShape;

        if ( pObject == NULL )
            continue;
        oShape.nObject = nObject;
        oShape.nFirstMaterial = (int)aoMaterials.size();
        oShape.bClosed = pObject->IsClosed() ? 1 : 0;
        if ( pObject->GetBump() )
        {
            Unsupported( "bump maps" );
            continue;
        }
        if ( ! pObject->Snapshot( *this, oShape ) )
        {
            Unsupported( TypeOf( pObject->ClassType() ) + " objects" );
            continue;
        }

        CVector oMinimum;
        CVector oMaximum;

        if ( pObject->GetBounds( oMinimum, oMaximum ) )
        {
            Put( oShape.anMinimum, oMinimum );
            Put( oShape.anMaximum, oMaximum );
        }
        oShape.nGlowSamples = pObject->GlowSamples();
        aoShapes.push_back( oShape );
    }
    for ( size_t nGlowing = 0; nGlowing < anGlowingObjects.size(); nGlowing++ )
    {
        int nShape = -1;

        for ( size_t nAt = 0; nAt < aoShapes.size(); nAt++ )
        {
            if ( aoShapes[ nAt ].nObject == anGlowingObjects[ nGlowing ] )
                nShape = (int)nAt;
        }
        anGlowing.push_back( nShape );
        if ( nShape >= 0 )
            aoShapes[ (size_t)nShape ].nGlowing = (int)nGlowing;
    }

        // The lights.
    for ( int nLight = 0; nLight < oScene.GetLightCount(); nLight++ )
    {
        CLight             *pLight = oScene.GetLight( nLight );
        RaySnapshot::SLight oLight;

        if ( pLight == NULL )
            continue;
        oLight.nLight = nLight;
        if ( ! pLight->SnapshotLight( oLight ) )
        {
            Unsupported( TypeOf( pLight->ClassType() ) + " lights" );
            continue;
        }
        aoLights.push_back( oLight );
    }
    return IsComplete();
}

BOOL CObjects::SnapshotMaterials( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    oShape.nFirstMaterial = (int)oSnapshot.aoMaterials.size();
    oShape.nMaterials = 0;
    for ( int nMaterial = 0; nMaterial < m_oMaterials.GetSize(); nMaterial++ )
    {
        RaySnapshot::SMaterial  oMaterial;
        CMaterial              *pMaterial = m_oMaterials[ nMaterial ];

        if ( m_oMaterials.IsInfluenceMapped( nMaterial ) )
        {
            oSnapshot.Unsupported( "textured material influences" );
            return FALSE;
        }
        if ( pMaterial == NULL || ! pMaterial->Snapshot( oMaterial ) )
        {
            oSnapshot.Unsupported( TypeOf( pMaterial ? pMaterial->ClassType() : "?" ) + " (or textured) materials" );
            return FALSE;
        }
        oMaterial.nInfluence = (double)m_oMaterials.GetInfluence( nMaterial );
        oSnapshot.aoMaterials.push_back( oMaterial );
        oShape.nMaterials++;
    }
    return TRUE;
}

    // The analytic shapes.
BOOL CSphere::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    oShape.nKind = RaySnapshot::SHAPE_SPHERE;
    Put( oShape.anCenter, m_oCenter );
    oShape.nRadius = (double)m_nRadius;
    return SnapshotMaterials( oSnapshot, oShape );
}

BOOL CPlane::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    oShape.nKind = RaySnapshot::SHAPE_PLANE;
    Put( oShape.anCenter, m_oPosition );
    Put( oShape.anNormal, m_oNormal );
    return SnapshotMaterials( oSnapshot, oShape );
}

BOOL CBox::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    oShape.nKind = RaySnapshot::SHAPE_BOX;
    Put( oShape.anCenter, m_oCenter );
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        Put( &oShape.anAxes[ nAxis * 3 ], m_aoAxes[ nAxis ] );
        oShape.anHalf[ nAxis ] = (double)m_anHalf[ nAxis ];
    }
    return SnapshotMaterials( oSnapshot, oShape );
}

    // A mesh: its faces placed in the scene, plain ones only for now (no
    // parts, face colors, images, cut-outs or curvature).
BOOL CMesh::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    if ( ! m_pGeometry )
        return FALSE;

    const SGeometry &oGeometry = *m_pGeometry;

    if ( ! oGeometry.aoFaceColors.empty() || ! oGeometry.anFacePart.empty() || ! oGeometry.anFaceImage.empty() ||
         ! oGeometry.anFaceCut.empty() || m_pCutout || m_bCavityTexture || ! m_apParts.empty() || ( m_pFaceSource && ! m_bOwnMaterials ) )
    {
        oSnapshot.Unsupported( "meshes with parts, face colors, images or cut-outs" );
        return FALSE;
    }
    oShape.nKind = RaySnapshot::SHAPE_MESH;
    oShape.bDoubleSided = oGeometry.bDoubleSided ? 1 : 0;
    oShape.bSmooth = ( oGeometry.bSmooth && ! oGeometry.aoVertexNormals.empty() ) ? 1 : 0;
    oShape.nFirstTriangle = (int)( oSnapshot.anTriangles.size() / 9 );
    oShape.nTriangles = oGeometry.FaceCount();
    SumAreas();

    FLT nScale = m_pPlace ? m_pPlace->AreaScale() : 1.0;

    for ( int nFace = 0; nFace < oGeometry.FaceCount(); nFace++ )
    {
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            int     nVertex = oGeometry.anKept[ (size_t)nFace * 3 + (size_t)nCorner ];
            double  anCorner[ 3 ];

            Put( anCorner, PlacePoint( oGeometry.aoVertices[ (size_t)nVertex ] ) );
            oSnapshot.anTriangles.insert( oSnapshot.anTriangles.end(), anCorner, anCorner + 3 );
            if ( oShape.bSmooth )
                Put( anCorner, PlaceDirection( oGeometry.aoVertexNormals[ (size_t)nVertex ] ) );
            else
                Put( anCorner, PlaceDirection( oGeometry.aoFaceNormals[ (size_t)nFace ] ) );
            oSnapshot.anCornerNormals.insert( oSnapshot.anCornerNormals.end(), anCorner, anCorner + 3 );
        }

        double anNormal[ 3 ];

        Put( anNormal, PlaceDirection( oGeometry.aoFaceNormals[ (size_t)nFace ] ) );
        oSnapshot.anFaceNormals.insert( oSnapshot.anFaceNormals.end(), anNormal, anNormal + 3 );
        oSnapshot.anAreaSums.push_back( (double)( m_anAreaSum[ (size_t)nFace ] * nScale ) );
        oSnapshot.anTriangleShape.push_back( (int)oSnapshot.aoShapes.size() );
    }
    return SnapshotMaterials( oSnapshot, oShape );
}

    // The materials: plain colors and numbers only (no texture, no map).
BOOL CDiffuseMaterial::Snapshot( RaySnapshot::SMaterial &oMaterial )
{
    if ( m_pTexture || m_oColor.IsMapped() || m_bDiffuseCast )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_DIFFUSE;
    Put( oMaterial.anColor, m_oColor.Get() );
    return TRUE;
}

BOOL CReflectiveMaterial::Snapshot( RaySnapshot::SMaterial &oMaterial )
{
    if ( m_pTexture || m_oColor.IsMapped() || m_nRoughness.IsMapped() )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_REFLECTIVE;
    Put( oMaterial.anColor, m_oColor.Get() );
    oMaterial.bFilter = m_bFilterReflection ? 1 : 0;
    oMaterial.nRoughness = (double)m_nRoughness.Get();
    return TRUE;
}

BOOL CTransparentMaterial::Snapshot( RaySnapshot::SMaterial &oMaterial )
{
    if ( m_pTexture || m_oColor.IsMapped() || m_nIndexOfRefraction.IsMapped() || m_nRoughness.IsMapped() || IsVolume() ||
         m_nAbbe > 0.0 )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_TRANSPARENT;
    Put( oMaterial.anColor, m_oColor.Get() );
    oMaterial.nIndex = (double)m_nIndexOfRefraction.Get();
    oMaterial.nRoughness = (double)m_nRoughness.Get();
    Put( oMaterial.anAttenuation, m_oAttenuationColor.Get() );
    oMaterial.nAttenuationDistance = (double)m_nAttenuationDistance.Get();
    return TRUE;
}

BOOL CGlowMaterial::Snapshot( RaySnapshot::SMaterial &oMaterial )
{
    if ( m_pTexture || m_oColor.IsMapped() || m_nIntensity.IsMapped() )
        return FALSE;

    CColor oColor( m_oColor.Get() );

    if ( m_nSpectrum >= 0 )
        oColor = CColor( oColor.GetR() * m_oSpectrum.GetR(), oColor.GetG() * m_oSpectrum.GetG(), oColor.GetB() * m_oSpectrum.GetB() );
    oMaterial.nKind = RaySnapshot::MATERIAL_GLOW;
    Put( oMaterial.anColor, oColor );
    oMaterial.nIntensity = (double)m_nIntensity.Get();
    oMaterial.nEdge = (double)m_nEdge;
    oMaterial.nSamples = m_nSamples;
    return TRUE;
}

    // The lights: their options, then their own fields.
BOOL CLight::SnapshotOptions( RaySnapshot::SLight &oLight ) const
{
    if ( m_pFilter || m_oTint.IsMapped() || m_nIntensity.IsMapped() || HasTint() )
        return FALSE;

    CColor oColor( m_oColor );
    CColor oSpectrum( m_oSpectrum );

    if ( m_nSpectrum >= 0 )
        oColor = CColor( oColor.GetR() * oSpectrum.GetR(), oColor.GetG() * oSpectrum.GetG(), oColor.GetB() * oSpectrum.GetB() );
    oColor = oColor * m_nIntensity.Get();
    Put( oLight.anPosition, m_oPosition );
    Put( oLight.anColor, oColor );
    oLight.nAttenuation = m_nAttenuation;
    oLight.nDistance = (double)m_nDistance;
    return TRUE;
}

BOOL CPointLight::SnapshotLight( RaySnapshot::SLight &oLight )
{
    oLight.nKind = RaySnapshot::LIGHT_POINT;
    return SnapshotOptions( oLight );
}

BOOL CSphereLight::SnapshotLight( RaySnapshot::SLight &oLight )
{
    oLight.nKind = RaySnapshot::LIGHT_SPHERE;
    oLight.nRadius = (double)m_nRadius;
    oLight.nSamples = m_nSamples;
    return SnapshotOptions( oLight );
}

BOOL CRectangleLight::SnapshotLight( RaySnapshot::SLight &oLight )
{
    if ( m_nAngle > 0.0 )
        return FALSE;
    oLight.nKind = RaySnapshot::LIGHT_RECTANGLE;
    Put( oLight.anEdge1, m_oEdge1 );
    Put( oLight.anEdge2, m_oEdge2 );
    oLight.nSamples = m_nSamples;
    return SnapshotOptions( oLight );
}
