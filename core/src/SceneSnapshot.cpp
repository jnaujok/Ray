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
#include "Environment.h"
#include "Haze.h"
#include "BumpMap.h"
#include "Camera.h"
#include "Light.h"
#include "PtLight.h"
#include "SphereLight.h"
#include "RectangleLight.h"
#include "Sphere.h"
#include "Plane.h"
#include "Box.h"
#include "Cone.h"
#include "LocalShape.h"
#include "Mesh.h"
#include "DiffuseMaterial.h"
#include "ReflectiveMaterial.h"
#include "TransparentMaterial.h"
#include "GlowMaterial.h"
#include "StratifiedSampler.h"
#include "CenterSampler.h"
#include "CornerSampler.h"
#include "AdaptiveSampler.h"
#include "AmbientMaterial.h"
#include "RegolithMaterial.h"
#include "PrintedMaterial.h"
#include "SpecularMaterial.h"
#include "MetalMaterial.h"
#include "DirectionalLight.h"
#include "SpotLight.h"
#include "SolidTexture.h"
#include "MarbleTexture.h"
#include "WoodTexture.h"
#include "CausticsTexture.h"
#include "CavityTexture.h"
#include "CellsTexture.h"
#include "CheckerTexture.h"
#include "ImageTexture.h"
#include "FaceColorTexture.h"
#include "CombineTexture.h"
#include "PbrMaterial.h"
#include "LayeredMaterial.h"
#include "ModelFile.h"
#include "Sampling.h"
#include "Sweep.h"
#include "Csg.h"
#include "Triangle.h"
#include "Lathe.h"
#include "Blob.h"
#include "Bezier.h"
#include "Curves.h"
#include "Implicit.h"
#include "Moving.h"
#include "Spectrum.h"

#include <string.h>
#include <map>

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

    void Add( std::vector<float> &anTo, const double anFrom[ 3 ] )
    {
        for ( int nAt = 0; nAt < 3; nAt++ )
            anTo.push_back( (float)anFrom[ nAt ] );
    }

    std::string TypeOf( LPCSTR strClass )
    {
        std::string strName( strClass ? strClass : "?" );

        return ( strName.size() > 1 && strName[ 0 ] == 'C' ) ? strName.substr( 1 ) : strName;
    }
}

void SSceneSnapshot::Unsupported( const std::string &strWhat )
{
    nNotes++;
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
           ( anAreaSums.size() + anSpines.size() ) * sizeof( double ) +
           ( anPoints.size() + anPointNormals.size() + anPointUVs.size() + anFaceNormals.size() + anRestPoints.size() ) * sizeof( float ) +
           ( anTriangles.size() + anTriangleShape.size() ) * sizeof( int ) + aoLights.size() * sizeof( RaySnapshot::SLight ) + anGlowing.size() * sizeof( int ) +
           ( oEnvironment.anPixels.size() + oEnvironment.anMap.size() ) * sizeof( float ) + abImages.size() +
           anCurvePoints.size() * sizeof( double ) + anCurveStrand.size() * sizeof( int ) + anCurveRoots.size() * sizeof( float ) +
           ( oEnvironment.anAimRows.size() + oEnvironment.anAimCells.size() ) * sizeof( double );
}

namespace
{
        // How many shapes a mesh, or fur, has while the shutter is open.
    int BlurSteps( CObjects *pObject )
    {
        CMesh   *pMesh = dynamic_cast<CMesh *>( pObject );
        CCurves *pCurves = dynamic_cast<CCurves *>( pObject );

        return pMesh ? pMesh->GetBlurSteps() : pCurves ? pCurves->GetBlurSteps() : 1;
    }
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
    bTextureFiltering = oSettings.GetTextureFiltering() ? 1 : 0;
    Put( anBackground, oScene.GetBackground() );
        // Ray's own integrator traces on the GPU (2026-alpha-0.39.1): its
        // direct light and mirrors and glass, and (0.39.2) its gathered
        // bounce light, and (0.39.3) its photon mapped caustics.
    nIndirectBounces = bPath ? 0 : oSettings.GetIndirectBounces();
    nIndirectSamples = oSettings.GetIndirectSamples();
    nIndirectMethod = oSettings.GetIndirectMethod();
    nIndirectObjects = oSettings.GetIndirectObjects();
    nIndirectDistance = (double)oSettings.GetIndirectDistance();
    nIndirectStrength = (double)oSettings.GetIndirectStrength();
    if ( nIndirectBounces > 0 )
    {
            // (The camera's sample clamp on each gathering ray's light, since
            // 2026-alpha-0.39.4.)
            // The GPU keeps each bounce's targets for it: as many as it has
            // room for.
        if ( nIndirectBounces > 4 )
            Unsupported( "more than 4 bounces of gathered light" );
        if ( nIndirectMethod == CSettings::INDIRECT_OBJECTS && nIndirectObjects > 16 )
            Unsupported( "gathering from more than 16 objects" );
        for ( int nObject = 0; nObject < oScene.GetObjectCount(); nObject++ )
        {
            CObjects            *pObject = oScene.GetObjectAt( nObject );
            RaySnapshot::SObject oObject;
            CVector              oMinimum;
            CVector              oMaximum;
            CVector              oPoint;
            CVector              oNormal;

            if ( pObject && pObject->GetBounds( oMinimum, oMaximum ) )
            {
                oObject.bBounded = 1;
                Put( oObject.anMinimum, oMinimum );
                Put( oObject.anMaximum, oMaximum );
            }
            else if ( pObject && pObject->PlaneOf( oPoint, oNormal ) )
            {
                oObject.bPlane = 1;
                oNormal.Normalize();
                Put( oObject.anPoint, oPoint );
                Put( oObject.anNormal, oNormal );
            }
            oObject.bClosed = ( pObject && pObject->IsClosed() ) ? 1 : 0;
            aoObjects.push_back( oObject );
        }
    }
        // Its photon mapped caustics (2026-alpha-0.39.3): the map the scene
        // built as it was prepared, photons and cells, which the GPU reads
        // as CPhotonMap::Irradiance does. (A scene not yet prepared has no
        // map; the one a backend is handed has.)
    if ( ! bPath && oScene.GetCaustics().Size() > 0 )
    {
        const CPhotonMap &oMap = oScene.GetCaustics();
        size_t            nSlots = 2;

        nCausticRadius = (double)oMap.GetRadius();
        aoPhotons.reserve( oMap.Size() );
        for ( const SPhoton &oFrom : oMap.Photons() )
        {
            RaySnapshot::SPhoton oPhoton;

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                oPhoton.anAt[ nAxis ] = (float)oFrom.anAt[ nAxis ];
                oPhoton.anPower[ nAxis ] = (float)oFrom.anPower[ nAxis ];
                oPhoton.anWay[ nAxis ] = (float)oFrom.anWay[ nAxis ];
            }
            aoPhotons.push_back( oPhoton );
        }
        while ( nSlots < oMap.Cells().size() * 2 )
            nSlots *= 2;

        RaySnapshot::SPhotonCell oEmpty;

        oEmpty.nKey = ~0ULL;
        oEmpty.nFirst = 0;
        oEmpty.nCount = 0;
        aoPhotonCells.assign( nSlots, oEmpty );
        for ( const auto &oCell : oMap.Cells() )
        {
            size_t nSlot = (size_t)RaySnapshot::PhotonSlot( oCell.first, (unsigned long long)nSlots );

            while ( aoPhotonCells[ nSlot ].nKey != ~0ULL )
                nSlot = ( nSlot + 1 ) & ( nSlots - 1 );
            aoPhotonCells[ nSlot ].nKey = oCell.first;
            aoPhotonCells[ nSlot ].nFirst = oCell.second.first;
            aoPhotonCells[ nSlot ].nCount = oCell.second.second;
        }
    }
    if ( oScene.GetEnvironment() )
        oScene.GetEnvironment()->Snapshot( *this );
    if ( oScene.HasAtmosphere() )
    {
            // The scene's haze, then its volumes: how each dims and tints a
            // ray, and the lamp light it scatters toward the eye.
        const std::vector<std::shared_ptr<const CHaze>> &apVolumes = oScene.GetVolumes();

        for ( size_t nVolume = 0; nVolume <= apVolumes.size(); nVolume++ )
        {
            const CHaze        *pHaze = ( nVolume == 0 ) ? oScene.GetHaze() : apVolumes[ nVolume - 1 ].get();
            RaySnapshot::SHaze  oHaze;

            if ( pHaze == NULL )
                continue;
            oHaze.oHaze = pHaze->Shared();
            if ( pHaze->GetDensityMap().IsMapped() && ! pHaze->GetDensityMap().Snapshot( *this, oHaze.oDensity ) )
                continue;
            if ( nVolume == 0 )
                bHaze = 1;
            aoHazes.push_back( oHaze );
        }
        if ( aoHazes.size() > (size_t)RaySnapshot::HAZES )
            Unsupported( "more than " + std::to_string( RaySnapshot::HAZES - 1 ) + " volumes" );
    }
        // (A path finds caustics along itself: the photon map, if the
        // scene asks for one, isn't read by the path integrator.)
        // Motion blur (2026-alpha-0.38.4.23): each sample's time in the
        // shutter picks the step of the moving objects' copies it meets.
    this->oCamera.bMotion = oScene.HasMotion() ? 1 : 0;
        // (Passes, the denoiser's guides, the GPU fills in too: 2026-alpha-0.38.4.22.)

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
    if ( bTextureFiltering && oShot.nWidth > 0 && oShot.nHeight > 0 )
    {
            // The footprint's spread: the angle one pixel takes up at the
            // middle of the image (CRay::CreateRay).
        FLT     nAspect = (FLT)oShot.nWidth / (FLT)oShot.nHeight;
        CVector oMiddle( oSceneCamera.RayDirection( 0.0, 0.0, nAspect ) );
        CVector oNext( oSceneCamera.RayDirection( 2.0 / (FLT)oShot.nWidth, 0.0, nAspect ) );
        CVector oApart( oNext - oMiddle );

        oShot.nConeSpread = (double)oApart.Magnitude();
    }
        // A real lens or a mirrored (direct positive) camera: the camera's
        // rays are made on the host, by CCamera::PrimaryRay.
    oShot.bLens = ( oSceneCamera.GetLens() || oSceneCamera.IsMirrored() ) ? 1 : 0;
    oShot.nChannels = oSceneCamera.GetChannels();
    if ( oSceneCamera.IsPanorama() )
        Unsupported( "a panorama camera" );
        // Traced spectrally (2026-alpha-0.38.4.23): a chromatic lens's rays,
        // and dispersive glass's, split into wavelengths.
    if ( oSceneCamera.IsSpectral() )
    {
        oShot.bSpectral = 1;
        RaySpectrum::Averages( oShot.anSpectrumAverage );
    }
    if ( oSceneCamera.GetFilters().IsOn() )
        Unsupported( "camera filters" );
    if ( oSceneCamera.Moves() )
        Put( oShot.anMove, oSceneCamera.GetMove() );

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
    else if ( CAdaptiveSampler *pAdaptive = dynamic_cast<CAdaptiveSampler *>( &oSceneCamera.GetSampler() ) )
    {
            // Its seed's key, seeded as the tile tracer arms it; through a
            // lens, the host makes each pixel's rays for its most.
        uint64_t nKey = RayShared::Mix( (uint64_t)(uint32_t)pAdaptive->GetSeed() );

        oShot.bAdaptive = 1;
        oShot.nGrid = 1;
        oShot.nSeedKey = ( oShot.nNoiseSeed == 0 ) ? nKey : RayShared::Mix( nKey ^ oShot.nNoiseSeed );
        oShot.nAdaptiveMinimum = pAdaptive->GetMinimum();
        oShot.nAdaptiveMaximum = pAdaptive->GetMaximum();
        oShot.nAdaptiveThreshold = (double)pAdaptive->GetThreshold();
        oShot.bAdaptiveChannels = pAdaptive->GetChannels() ? 1 : 0;
        oShot.adAdaptiveFactor = pAdaptive->GetFactors();
    }
    else if ( dynamic_cast<CCenterSampler *>( &oSceneCamera.GetSampler() ) )
        oShot.nGrid = 0;
    else if ( dynamic_cast<CCornerSampler *>( &oSceneCamera.GetSampler() ) )
        oShot.nGrid = -1;
    else
        Unsupported( std::string( "the " ) + oSceneCamera.GetSampler().GetName() + " sampler" );

        // The objects, and which of them glow to light the scene.
    const std::vector<int> &anGlowingObjects = oScene.GetGlowing();

        // The fewest steps that two counts of them both divide.
    auto Together = []( int nA, int nB ) {
        int nOne = nA, nTwo = nB;

        while ( nTwo != 0 )
        {
            int nRest = nOne % nTwo;

            nOne = nTwo;
            nTwo = nRest;
        }
        return ( nA / nOne ) * nB;
    };

        // One shape an object (or a moving object's copy, at its step of
        // the shutter).
    auto AddShape = [ & ]( CObjects *pObject, int nObject, int nStep, int nSteps ) {
        RaySnapshot::SShape oShape;

        oShape.nObject = nObject;
        oShape.nMotionStep = nStep;
        oShape.nMotionSteps = nSteps;
        oShape.nFirstMaterial = (int)aoMaterials.size();
        oShape.bClosed = pObject->IsClosed() ? 1 : 0;
        if ( pObject->GetBump() )
        {
            oShape.nBump = pObject->GetBump()->Snapshot( *this );
            if ( oShape.nBump < 0 )
                return;
        }
        int    nNoted = nNotes;

        if ( ! pObject->Snapshot( *this, oShape ) )
        {
                // Named for what failed in it (a material), or else its kind.
            if ( nNotes == nNoted )
                Unsupported( TypeOf( pObject->ClassType() ) + " objects" );
            return;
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
    };

    for ( int nObject = 0; nObject < oScene.GetObjectCount(); nObject++ )
    {
        CObjects *pObject = oScene.GetObjectAt( nObject );

        if ( pObject == NULL )
            continue;

            // A moving or animated object: its copies, each a shape there
            // only at its own step of the shutter (2026-alpha-0.38.4.23).
        if ( CMoving *pMoving = dynamic_cast<CMoving *>( pObject ) )
        {
            int nSteps = pMoving->GetBuiltSteps();

                // (Its copies lighting the scene as they move: not yet.)
            if ( nSteps > 1 && pMoving->GlowSamples() > 0 )
            {
                Unsupported( "glowing moving objects" );
                continue;
            }

                // A copy that changes shape as well (an instance of a mesh
                // whose pose plays) is one of each step of the two together.
            std::vector<int> anBlur( pMoving->GetStep( 0 ).size(), 1 );
            BOOL             bCarried = TRUE;

            for ( size_t nCopy = 0; nCopy < anBlur.size(); nCopy++ )
            {
                anBlur[ nCopy ] = Together( nSteps, BlurSteps( pMoving->GetStep( 0 )[ nCopy ] ) );
                bCarried = ( bCarried && anBlur[ nCopy ] <= 1024 ) ? TRUE : FALSE;
            }
            if ( ! bCarried )
            {
                Unsupported( "a moving object and a pose in it with such different steps" );
                continue;
            }
            for ( int nStep = 0; nStep < nSteps; nStep++ )
            {
                const std::vector<CObjects *> &apCopies = pMoving->GetStep( nStep );

                for ( size_t nCopy = 0; nCopy < apCopies.size(); nCopy++ )
                {
                    int nWithin = anBlur[ nCopy ] / nSteps;

                    for ( int nPart = 0; nPart < nWithin; nPart++ )
                    {
                        int             nAt = ( nStep * nWithin ) + nPart;
                        RayMotion::CAt  oAt( ( (FLT)nAt + 0.5 ) / (FLT)anBlur[ nCopy ] );

                        AddShape( apCopies[ nCopy ], nObject, nAt, anBlur[ nCopy ] );
                    }
                }
            }
            continue;
        }

            // A mesh whose pose plays while the shutter is open: likewise,
            // as it is in each step.
            // Fur on one goes with it.
        int     nBlur = BlurSteps( pObject );

        if ( nBlur > 1 && pObject->GlowSamples() > 0 )
        {
            Unsupported( "glowing moving objects" );
            continue;
        }
        for ( int nStep = 0; nStep < nBlur; nStep++ )
        {
            RayMotion::CAt oAt( ( (FLT)nStep + 0.5 ) / (FLT)nBlur );

            AddShape( pObject, nObject, nStep, nBlur );
        }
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
        oLight.nFirstTable = (int)anProfileTables.size();
        int    nNoted = nNotes;

        if ( ! pLight->SnapshotLight( oLight ) || ! pLight->SnapshotMaps( *this, oLight ) )
        {
            if ( nNotes == nNoted )
                Unsupported( TypeOf( pLight->ClassType() ) + " lights" );
            continue;
        }
        for ( size_t nAt = 0; nAt < pLight->GetProfileTable().size(); nAt++ )
            anProfileTables.push_back( (double)pLight->GetProfileTable()[ nAt ] );
        aoLights.push_back( oLight );
    }
    return IsComplete();
}

void CEnvironment::Snapshot( SSceneSnapshot &oSnapshot ) const
{
    RaySnapshot::SEnvironment &oTo = oSnapshot.oEnvironment;

    oTo.bOn = 1;
    oTo.bImage = ( m_eType == TYPE_IMAGE && m_pImage ) ? 1 : 0;
    Put( oTo.anZenith, m_oZenith );
    Put( oTo.anHorizon, m_oHorizon );
    Put( oTo.anGround, m_oGround );
    oTo.nExponent = (double)m_nExponent;
    oTo.nIntensity = (double)m_nIntensity;
    oTo.nRotation = (double)m_nRotation;
    oTo.nSamples = m_nSamples;
    if ( oTo.bImage )
    {
        oTo.nWidth = m_pImage->nWidth;
        oTo.nHeight = m_pImage->nHeight;
        oTo.anPixels = m_pImage->anPixels;
    }
    if ( m_pIrradiance )
    {
        oTo.nMapWidth = IRRADIANCE_WIDTH;
        oTo.nMapHeight = IRRADIANCE_HEIGHT;
        oTo.anMap = *m_pIrradiance;
    }
    else
        oTo.nSamples = 0;
    if ( m_pAim )
    {
        oTo.nAimWidth = m_pAim->nWidth;
        oTo.nAimHeight = m_pAim->nHeight;
        oTo.anAimRows = m_pAim->anRows;
        oTo.anAimCells = m_pAim->anCells;
    }
}

BOOL CScalarMap::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SScalar &oScalar ) const
{
    oScalar.nValue = (double)m_nValue;
    oScalar.nTexture = -1;
    if ( ! m_pTexture )
        return TRUE;
    oScalar.nChannel = m_nChannel;
    oScalar.nScale = (double)m_nScale;
    oScalar.nOffset = (double)m_nOffset;
    oScalar.nMin = (double)m_nMin;
    oScalar.nMax = (double)m_nMax;
    oScalar.nTexture = oSnapshot.AddTexture( m_pTexture.get() );
    return ( oScalar.nTexture >= 0 ) ? TRUE : FALSE;
}

int CBumpMap::Snapshot( SSceneSnapshot &oSnapshot ) const
{
    RaySnapshot::SBump oBump;

    if ( ! m_pTexture )
        return -1;
    oBump.nTexture = oSnapshot.AddTexture( m_pTexture.get() );
    if ( oBump.nTexture < 0 )
        return -1;
    oBump.nMode = ( m_eMode == MODE_NORMAL ) ? 1 : 0;
        // Only the one its mode reads (Perturb reads the other as 0).
    if ( m_eMode == MODE_HEIGHT ? ! m_nDepth.Snapshot( oSnapshot, oBump.oDepth ) : ! m_nStrength.Snapshot( oSnapshot, oBump.oStrength ) )
        return -1;
    oBump.nStep = (double)m_nStep;
    oSnapshot.aoBumps.push_back( oBump );
    return (int)oSnapshot.aoBumps.size() - 1;
}

namespace
{
        // A list of materials onto the snapshot's: FALSE (noted) for one it
        // can't carry.
    BOOL SnapshotList( SSceneSnapshot &oSnapshot, CMaterialList &oMaterials, int &nCount )
    {
            // The list's records go in together, after any a material adds
            // for itself (a layered material's base).
        std::vector<RaySnapshot::SMaterial> aoList;

        nCount = 0;
        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
        {
            RaySnapshot::SMaterial  oMaterial;
            CMaterial              *pMaterial = oMaterials[ nMaterial ];

            int    nNoted = oSnapshot.nNotes;

            if ( pMaterial == NULL || ! pMaterial->Snapshot( oSnapshot, oMaterial ) )
            {
                if ( oSnapshot.nNotes == nNoted )
                    oSnapshot.Unsupported( TypeOf( pMaterial ? pMaterial->ClassType() : "?" ) + " materials" );
                return FALSE;
            }
            oMaterial.nInfluence = (double)oMaterials.GetInfluence( nMaterial );
            oMaterial.oInfluence.nValue = oMaterial.nInfluence;
            if ( oMaterials.IsInfluenceMapped( nMaterial ) &&
                 ! oMaterials.InfluenceMap( nMaterial )->Snapshot( oSnapshot, oMaterial.oInfluence ) )
                return FALSE;
            aoList.push_back( oMaterial );
            nCount++;
        }
        oSnapshot.aoMaterials.insert( oSnapshot.aoMaterials.end(), aoList.begin(), aoList.end() );
        return TRUE;
    }
}

bool SSceneSnapshot::AddMaterials( CMaterialList &oMaterials, int &nFirst, int &nCount )
{
    if ( ! SnapshotList( *this, oMaterials, nCount ) )
        return false;
    nFirst = (int)aoMaterials.size() - nCount;
    return true;
}

int SSceneSnapshot::AddMaterialSet( CMaterialList &oMaterials, const CBumpMap *pBump )
{
    RaySnapshot::SMaterialSet oSet;

    if ( ! AddMaterials( oMaterials, oSet.nFirst, oSet.nCount ) )
        return -1;
    if ( pBump )
    {
        oSet.nBump = pBump->Snapshot( *this );
        if ( oSet.nBump < 0 )
            return -1;
    }
    aoMaterialSets.push_back( oSet );
    return (int)aoMaterialSets.size() - 1;
}

BOOL CObjects::SnapshotMaterials( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    oShape.nFirstMaterial = (int)oSnapshot.aoMaterials.size();
    oShape.nMaterials = 0;
    if ( m_pTextureFrame )
    {
        oShape.bTextureFrame = 1;
        for ( int nIndex = 0; nIndex < 12; nIndex++ )
            oShape.anTextureFrame[ nIndex ] = (double)m_pTextureFrame->anMatrix[ nIndex ];
    }
    return oSnapshot.AddMaterials( m_oMaterials, oShape.nFirstMaterial, oShape.nMaterials ) ? TRUE : FALSE;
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

    // Strands (1.8.1): their pieces as they stand, for the backend's own
    // curves, or (2.3.1) grown hairs' points, which it works them out from.
    // A ribbon faces each ray, which no backend's curve does yet.
BOOL CCurves::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    if ( m_bFlat )
    {
        oSnapshot.Unsupported( "flat curves (ribbons)" );
        return FALSE;
    }
    if ( oSnapshot.nCsgDepth > 0 )
    {
        oSnapshot.Unsupported( "curves in a csg" );
        return FALSE;
    }
    if ( GlowSamples() > 0 )
    {
        oSnapshot.Unsupported( "glowing curves" );
        return FALSE;
    }
    if ( ! CLocalShape::Snapshot( oSnapshot, oShape ) )
        return FALSE;

    RayShared::SCurveRecord oRecord;

    const std::shared_ptr<const STree> pTree = m_apBlur.empty() ? m_pTree : m_apBlur[ (size_t)BlurStep() ];
    const size_t                       nBefore = oSnapshot.aoCurves.empty() ? 0 : (size_t)oSnapshot.aoCurves.back().nFirstSegment +
                                                                                  (size_t)oSnapshot.aoCurves.back().nSegments;

        // OptiX numbers a scene's curves with 29 bits.
    if ( nBefore + SegmentCount() > ( (size_t)1 << 29 ) )
    {
        oSnapshot.Unsupported( "more than 536 million pieces of curves" );
        return FALSE;
    }
    memset( &oRecord, 0, sizeof( oRecord ) );
    oRecord.nFirstSegment = (int)nBefore;
    oRecord.nSegments = (int)SegmentCount();
    oRecord.nFirstRoot = -1;
    oRecord.nPoints = pTree->oStore.nPoints;
    oRecord.nRootRadius = 0.5 * pTree->nRootWidth;
    oRecord.nTipRadius = 0.5 * pTree->nTipWidth;
    oRecord.nFirst = (unsigned long long)( oSnapshot.anCurvePoints.size() / 16 );
    if ( oRecord.nPoints )
        oSnapshot.apCurveHairs.push_back( std::shared_ptr<const std::vector<double> >( pTree, &pTree->oStore.anGrown ) );
    else
        oSnapshot.apCurveHairs.push_back( NULL );
    for ( size_t n = 0; oRecord.nPoints == 0 && n < SegmentCount(); n++ )
    {
        const SSegment oSegment = GetSegment( n );

        for ( int nPoint = 0; nPoint < 4; nPoint++ )
        {
            for ( int c = 0; c < 4; c++ )
                oSnapshot.anCurvePoints.push_back( oSegment.anPoints[ nPoint ][ c ] );
        }
        oSnapshot.anCurveStrand.push_back( oSegment.nInStrand );
        oSnapshot.anCurveStrand.push_back( oSegment.nOfStrand );
    }
    oShape.anLocal[ 0 ] = (double)oSnapshot.aoCurves.size();
        // Light goes through a strand of hair (PrepareToTrace): a ray meets
        // such a strand only on its way in.
    oShape.anLocal[ 1 ] = m_bThrough ? 1.0 : 0.0;
    oSnapshot.aoCurves.push_back( oRecord );
    return TRUE;
}

BOOL CCone::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    oShape.nKind = RaySnapshot::SHAPE_CONE;
    Put( oShape.anCenter, m_oBase );
    Put( &oShape.anAxes[ 0 ], m_oAxis );
    Put( &oShape.anAxes[ 3 ], m_oAcross1 );
    Put( &oShape.anAxes[ 6 ], m_oAcross2 );
    oShape.nRadius = (double)m_nBaseRadius;
    oShape.nTopRadius = (double)m_nTopRadius;
    oShape.nHeight = (double)m_nHeight;
    oShape.nSlope = (double)m_nSlope;
    oShape.bCapped = m_bCapped ? 1 : 0;
    oShape.nMinimumT = m_bCapped ? -1.0 : (double)m_nMinimumT;
    return SnapshotMaterials( oSnapshot, oShape );
}

BOOL CLocalShape::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    int nKind = SnapshotLocal( oShape.anLocal );

    if ( nKind < 0 )
        return FALSE;
    oShape.nKind = RaySnapshot::SHAPE_LOCAL;
    oShape.nLocalKind = nKind;
    Put( oShape.anCenter, m_oCenter );
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        for ( int i = 0; i < 3; i++ )
            oShape.anAxes[ nAxis * 3 + i ] = (double)m_anAxes[ nAxis ][ i ];
    }
        // A ray leaving it is tested again past its minimum (CLocalShape::
        // Intersect), unless it is closed and convex.
    oShape.nMinimumT = ( IsClosed() && IsConvex() ) ? -1.0 : (double)m_nMinimumT;
    return SnapshotMaterials( oSnapshot, oShape );
}

    // A mesh: its faces placed in the scene, plain ones only for now (no
    // parts, face colors, images, cut-outs or curvature).
namespace
{
        // A model's picture, once, with its alpha.
    int ModelImage( SSceneSnapshot &oSnapshot, const CImageTexture::SImage &oImage )
    {
        for ( size_t nAt = 0; nAt < oSnapshot.apModelImageKeys.size(); nAt++ )
        {
            if ( oSnapshot.apModelImageKeys[ nAt ] == &oImage )
                return (int)nAt;
        }

        RaySnapshot::SModelImage oModel;

        oModel.nWidth = oImage.nWidth;
        oModel.nHeight = oImage.nHeight;
        oModel.nImage = (long long)oSnapshot.abImages.size();
        oSnapshot.abImages.insert( oSnapshot.abImages.end(), oImage.anPixels.begin(), oImage.anPixels.end() );
        if ( ! oImage.anAlpha.empty() )
        {
            oModel.nAlpha = (long long)oSnapshot.abImages.size();
            oSnapshot.abImages.insert( oSnapshot.abImages.end(), oImage.anAlpha.begin(), oImage.anAlpha.end() );
        }
        oSnapshot.aoModelImages.push_back( oModel );
        oSnapshot.apModelImageKeys.push_back( &oImage );
        return (int)oSnapshot.aoModelImages.size() - 1;
    }
}

BOOL CMesh::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    if ( ! m_pGeometry )
        return FALSE;

    const SGeometry &oGeometry = *Now();

    BOOL bCarried = TRUE;

        // Its corners' cavity values, each kind its textures read, three a
        // face (CMeshFace::SurfaceCavity) (2026-alpha-0.38.4.22).
    if ( m_bCavityTexture )
    {
        std::vector<int> anPairs;
        int              nFaces = oGeometry.FaceCount();

        for ( int nKind = 0; nKind < 3; nKind++ )
        {
            size_t nKeys = ( nKind == 0 ) ? 1 : m_aoBroadKeys.size();

            for ( size_t nKey = 0; nKey < nKeys; nKey++ )
            {
                double                    nDistance = ( nKind == 0 ) ? 0.0 : (double)m_aoBroadKeys[ nKey ].first;
                double                    nCorner = ( nKind == 0 ) ? 0.0 : (double)m_aoBroadKeys[ nKey ].second;
                const CMesh::SBroad      *pBroad = ( nKind == 0 ) ? NULL : oGeometry.FindBroad( (FLT)nDistance, (FLT)nCorner );
                const std::vector<float> *pValues = ( nKind == 0 ) ? &oGeometry.anVertexCavity : ! pBroad ? NULL :
                                                    ( nKind == 1 ) ? &pBroad->anBend : &pBroad->anDepth;

                if ( pValues == NULL || pValues->empty() )
                    continue;
                anPairs.push_back( oSnapshot.CavityKey( nKind, nDistance, nCorner ) );
                anPairs.push_back( (int)oSnapshot.anCavityValues.size() );
                for ( int nFace = 0; nFace < nFaces; nFace++ )
                    for ( int nCorner3 = 0; nCorner3 < 3; nCorner3++ )
                        oSnapshot.anCavityValues.push_back( (double)( *pValues )[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 + (size_t)nCorner3 ] ] );
            }
        }
        if ( ! anPairs.empty() )
        {
            oShape.nFirstCavity = (int)oSnapshot.anCavityPairs.size();
            oShape.nCavities = (int)( anPairs.size() / 2 );
            oSnapshot.anCavityPairs.insert( oSnapshot.anCavityPairs.end(), anPairs.begin(), anPairs.end() );
        }
    }
    if ( ! bCarried )
        return FALSE;

        // Faces that wear other materials than the mesh's (a part's, or an
        // instance's source's), each list once as a set of its own.
    std::map<std::pair<const CMaterialList *, const CBumpMap *>, int> oSets;
    std::vector<int>                                                  anSets( (size_t)oGeometry.FaceCount(), -1 );
    BOOL                                                              bSets = FALSE;

    for ( int nFace = 0; nFace < oGeometry.FaceCount(); nFace++ )
    {
        std::shared_ptr<const CBumpMap> pBump;
        CMaterialList                  *pList = FaceMaterials( nFace, pBump );

        if ( pList == &m_oMaterials && pBump.get() == GetBump().get() )
            continue;

        std::pair<const CMaterialList *, const CBumpMap *> oKey( pList, pBump.get() );
        auto                                               oFound = oSets.find( oKey );

        if ( oFound == oSets.end() )
        {
            int nSet = oSnapshot.AddMaterialSet( *pList, pBump.get() );

            if ( nSet < 0 )
                return FALSE;
            oFound = oSets.insert( std::make_pair( oKey, nSet ) ).first;
        }
        anSets[ (size_t)nFace ] = oFound->second;
        bSets = TRUE;
    }
    if ( bSets )
    {
        oShape.nTriangleSets = (int)oSnapshot.anTriangleSets.size();
        oSnapshot.anTriangleSets.insert( oSnapshot.anTriangleSets.end(), anSets.begin(), anSets.end() );
    }

        // Its cut-out, by the faces' surface coordinates (CMesh::CutAway).
    if ( ! oGeometry.anFaceCut.empty() && oGeometry.pCutout && oGeometry.pCutout->pImage && oGeometry.pCutout->pImage->GetImage() )
    {
        const CImageTexture         &oTexture = *oGeometry.pCutout->pImage;
        const CImageTexture::SImage &oImage = *oTexture.GetImage();
        RaySnapshot::SCutout         oCut;

        oCut.nWidth = oImage.nWidth;
        oCut.nHeight = oImage.nHeight;
        oCut.nChannel = oGeometry.pCutout->nChannel;
        oCut.nCutoff = (double)oGeometry.pCutout->nCutoff;
        oCut.bRepeat = oTexture.GetRepeat() ? 1 : 0;
        for ( int nAxis = 0; nAxis < 2; nAxis++ )
        {
            oCut.anUVScale[ nAxis ] = (double)oTexture.GetScale( nAxis );
            oCut.anUVOffset[ nAxis ] = (double)oTexture.GetOffset( nAxis );
        }
        oCut.nImage = (long long)oSnapshot.abImages.size();
        oSnapshot.abImages.insert( oSnapshot.abImages.end(), oImage.anPixels.begin(), oImage.anPixels.end() );
        if ( ! oImage.anAlpha.empty() )
        {
            oCut.nAlpha = (long long)oSnapshot.abImages.size();
            oSnapshot.abImages.insert( oSnapshot.abImages.end(), oImage.anAlpha.begin(), oImage.anAlpha.end() );
        }
        oShape.nCutout = (int)oSnapshot.aoCutouts.size();
        oSnapshot.aoCutouts.push_back( oCut );
    }

        // A model's images on its faces (a "faceColors" texture reads them
        // through the faces' image coordinates, CMeshFace::SurfaceImage),
        // and its parts' alpha (CMesh::CutAway).
    BOOL bModelCut = FALSE;

    for ( size_t nFace = 0; nFace < oGeometry.anFaceCut.size(); nFace++ )
        bModelCut = bModelCut || ( oGeometry.anFaceCut[ nFace ] == CUT_MODEL );
    if ( ! oGeometry.anFaceImage.empty() || bModelCut )
    {
        size_t nFaces = (size_t)oGeometry.FaceCount();
        BOOL   bImages = ( oGeometry.anFaceImage.size() == nFaces && oGeometry.anFaceImageUVs.size() >= nFaces * 6 ) ? TRUE : FALSE;

        oShape.nFirstFace = (int)( oSnapshot.anFaceAlpha.size() / 2 );
        for ( size_t nFace = 0; nFace < nFaces; nFace++ )
        {
            int nPart = oGeometry.anFacePart.empty() ? -1 : oGeometry.anFacePart[ nFace ];
            const ModelFile::SMaterial *pPart = ( nPart >= 0 && (size_t)nPart < oGeometry.aoPartMaterials.size() ) ?
                                                &oGeometry.aoPartMaterials[ (size_t)nPart ] : NULL;

            for ( int nMap = 0; nMap < ModelFile::MAP_COUNT; nMap++ )
            {
                int nImage = -1;

                if ( bImages && nMap == ModelFile::MAP_BASE_COLOR )
                    nImage = oGeometry.anFaceImage[ nFace ];
                else if ( bImages && pPart )
                    nImage = pPart->anImage[ nMap ];
                if ( nImage < 0 || (size_t)nImage >= oGeometry.apImages.size() || ! oGeometry.apImages[ (size_t)nImage ] ||
                     oGeometry.apImages[ (size_t)nImage ]->nWidth <= 0 || oGeometry.apImages[ (size_t)nImage ]->nHeight <= 0 )
                    nImage = -1;
                else
                    nImage = ModelImage( oSnapshot, *oGeometry.apImages[ (size_t)nImage ] );
                oSnapshot.anFaceImages.push_back( nImage );
            }
            for ( int nAt = 0; nAt < 6; nAt++ )
                oSnapshot.anFaceImageUVs.push_back( bImages ? (double)oGeometry.anFaceImageUVs[ nFace * 6 + (size_t)nAt ] : 0.0 );

            double anFactor[ 3 ] = { 1.0, 1.0, 1.0 };

            if ( nFace < oGeometry.aoFaceFactor.size() )
                Put( anFactor, oGeometry.aoFaceFactor[ nFace ] );
            oSnapshot.anFaceFactors.insert( oSnapshot.anFaceFactors.end(), anFactor, anFactor + 3 );

                // A glTF part's cut-out: its base color's alpha against its
                // cutoff (CMesh::CutAway).
            BOOL bCut = ( nFace < oGeometry.anFaceCut.size() && oGeometry.anFaceCut[ nFace ] == CUT_MODEL && pPart ) ? TRUE : FALSE;

            oSnapshot.anFaceAlpha.push_back( pPart ? (double)pPart->nBaseAlpha : 1.0 );
            oSnapshot.anFaceAlpha.push_back( bCut ? (double)( ( pPart->nAlphaMode == 1 ) ? pPart->nAlphaCutoff : 0.5 ) : -1.0 );
        }
    }

        // A colored model's faces' colors (a "faceColors" texture reads them).
    if ( ! oGeometry.aoFaceColors.empty() )
    {
        oShape.nFirstColor = (int)( oSnapshot.anFaceColors.size() / 4 );
        for ( int nFace = 0; nFace < oGeometry.FaceCount(); nFace++ )
        {
            double anColor[ 3 ];

            Put( anColor, oGeometry.aoFaceColors[ (size_t)nFace ] );
            oSnapshot.anFaceColors.insert( oSnapshot.anFaceColors.end(), anColor, anColor + 3 );
            oSnapshot.anFaceColors.push_back( oGeometry.abFaceHasColor[ (size_t)nFace ] ? 1.0 : 0.0 );
        }
    }
    oShape.nKind = RaySnapshot::SHAPE_MESH;
    oShape.bHasUV = oGeometry.anCornerUVs.empty() ? 0 : 1;
    oShape.bDoubleSided = oGeometry.bDoubleSided ? 1 : 0;
    oShape.bSmooth = ( oGeometry.bSmooth && ! oGeometry.aoVertexNormals.empty() ) ? 1 : 0;
    oShape.nFirstTriangle = (int)( oSnapshot.anTriangles.size() / 3 );
    oShape.nTriangles = oGeometry.FaceCount();
    SumAreas();

    FLT nScale = m_pPlace ? m_pPlace->AreaScale() : 1.0;

        // Each vertex goes once, as its first face has it; and again for faces
        // that have other surface coordinates there (a seam's).
    const size_t        nFaces = (size_t)oGeometry.FaceCount();
    const size_t        nFirstPoint = oSnapshot.anPoints.size() / 3;
    const BOOL          bRest = oGeometry.aoRest.empty() ? FALSE : TRUE;
    std::vector<int>    anFirst( oGeometry.aoVertices.size(), -1 );
    std::vector<int>    anNext;
    auto                Room = []( auto &aFrom, size_t nMore )
    {
        if ( aFrom.capacity() < aFrom.size() + nMore )
            aFrom.reserve( (std::max)( aFrom.size() + nMore, aFrom.size() + aFrom.size() / 2 ) );
    };

    anNext.reserve( oGeometry.aoVertices.size() );
    Room( oSnapshot.anTriangles, nFaces * 3 );
    Room( oSnapshot.anFaceNormals, nFaces * 3 );
    Room( oSnapshot.anAreaSums, nFaces );
    Room( oSnapshot.anTriangleShape, nFaces );
    Room( oSnapshot.anPoints, oGeometry.aoVertices.size() * 3 );
    Room( oSnapshot.anPointNormals, oGeometry.aoVertices.size() * 3 );
    Room( oSnapshot.anPointUVs, oGeometry.aoVertices.size() * 2 );
    if ( bRest )
        Room( oSnapshot.anRestPoints, oGeometry.aoVertices.size() * 3 );
    oShape.nFirstPoint = (int)nFirstPoint;
    if ( bRest )
        oShape.nFirstRest = (int)( oSnapshot.anRestPoints.size() / 3 ) + 1;
    for ( size_t nFace = 0; nFace < nFaces; nFace++ )
    {
        double anAt[ 3 ];

        for ( size_t nCorner = 0; nCorner < 3; nCorner++ )
        {
            size_t  nVertex = (size_t)oGeometry.anKept[ nFace * 3 + nCorner ];
            float   nU = oGeometry.anCornerUVs.empty() ? 0.0f : (float)oGeometry.anCornerUVs[ nFace * 6 + nCorner * 2 ];
            float   nV = oGeometry.anCornerUVs.empty() ? 0.0f : (float)oGeometry.anCornerUVs[ nFace * 6 + nCorner * 2 + 1 ];
            int     nPoint = anFirst[ nVertex ];

            while ( nPoint >= 0 && ( oSnapshot.anPointUVs[ ( nFirstPoint + (size_t)nPoint ) * 2 ] != nU ||
                                     oSnapshot.anPointUVs[ ( nFirstPoint + (size_t)nPoint ) * 2 + 1 ] != nV ) )
                nPoint = anNext[ (size_t)nPoint ];
            if ( nPoint < 0 )
            {
                nPoint = (int)anNext.size();
                anNext.push_back( anFirst[ nVertex ] );
                anFirst[ nVertex ] = nPoint;
                Put( anAt, PlacePoint( oGeometry.aoVertices[ nVertex ] ) );
                Add( oSnapshot.anPoints, anAt );
                if ( oShape.bSmooth )
                    Put( anAt, PlaceDirection( oGeometry.aoVertexNormals[ nVertex ] ) );
                else
                    anAt[ 0 ] = anAt[ 1 ] = anAt[ 2 ] = 0.0;
                Add( oSnapshot.anPointNormals, anAt );
                oSnapshot.anPointUVs.push_back( nU );
                oSnapshot.anPointUVs.push_back( nV );
                if ( bRest )
                {
                        // Where its textures are read (CMeshFace::TextureSpace).
                    Put( anAt, oGeometry.aoRest[ nVertex ] );
                    Add( oSnapshot.anRestPoints, anAt );
                }
            }
            oSnapshot.anTriangles.push_back( (int)nFirstPoint + nPoint );
        }
        Put( anAt, PlaceDirection( oGeometry.aoFaceNormals[ nFace ] ) );
        Add( oSnapshot.anFaceNormals, anAt );
        oSnapshot.anAreaSums.push_back( (double)( m_anAreaSum[ nFace ] * nScale ) );
        oSnapshot.anTriangleShape.push_back( (int)oSnapshot.aoShapes.size() );
    }
    return SnapshotMaterials( oSnapshot, oShape );
}

    // A sweep is a mesh; a round tube's glow is also aimed at along its
    // middle line (CSweep::AimAt), which goes with it.
BOOL CSweep::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    if ( ! CMesh::Snapshot( oSnapshot, oShape ) )
        return FALSE;
    if ( m_bOutline || m_aoSpine.size() < 2 )
        return TRUE;
    oShape.nFirstSpine = (int)( oSnapshot.anSpines.size() / 3 );
    oShape.nSpinePoints = (int)m_aoSpine.size();
    oShape.nSweepRadius = (double)m_nRadius;
    oShape.nSweepSegments = m_nSegments;
    for ( size_t nPoint = 0; nPoint < m_aoSpine.size(); nPoint++ )
    {
        CVector oPoint( m_aoSpine[ nPoint ] );

        oSnapshot.anSpines.push_back( (double)oPoint.GetX() );
        oSnapshot.anSpines.push_back( (double)oPoint.GetY() );
        oSnapshot.anSpines.push_back( (double)oPoint.GetZ() );
    }
    return TRUE;
}

    // The materials: plain colors and numbers only (no texture, no map).
BOOL CDiffuseMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( m_bDiffuseCast )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_DIFFUSE;
    Put( oMaterial.anColor, m_oColor.Get() );
    return SnapshotColor( oSnapshot, m_oColor, oMaterial );
}

BOOL CMaterial::SnapshotColorSetting( SSceneSnapshot &oSnapshot, const CColorMap &oColor, RaySnapshot::SColorSetting &oSetting )
{
    RaySnapshot::SMaterial oRecord;

    Put( oSetting.anColor, oColor.Get() );
    if ( ! SnapshotColor( oSnapshot, oColor, oRecord ) )
        return FALSE;
    oSetting.nTexture = oRecord.nTexture;
    oSetting.nScale = oRecord.nTextureScale;
    oSetting.nOffset = oRecord.nTextureOffset;
    return TRUE;
}

    // A coat, film and sheen over its base materials (CLayeredMaterial),
    // which go in ahead of it.
BOOL CLayeredMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    for ( int nMaterial = 0; nMaterial < m_oBase.GetSize(); nMaterial++ )
    {
        CMaterial *pBase = m_oBase[ nMaterial ];

        if ( pBase && pBase->ClassType() == ClassType() )
        {
            oSnapshot.Unsupported( "layered materials within layered materials" );
            return FALSE;
        }
            // A glow under the layers that lights the scene isn't carried
            // yet; ambient, or a glow that only shows, is (2026-alpha-0.38.4.22).
        if ( pBase && pBase->Glows() && pBase->LightSamples() > 0 )
        {
            oSnapshot.Unsupported( "layered materials over a glow" );
            return FALSE;
        }
    }
    if ( ! oSnapshot.AddMaterials( m_oBase, oMaterial.nFirstBase, oMaterial.nBases ) )
        return FALSE;
    if ( oSnapshot.anSheenTable.empty() )
    {
        oSnapshot.anFilmWavelengths.assign( FilmWavelengths(), FilmWavelengths() + RayShared::FILM_WAVELENGTHS );
        oSnapshot.anFilmWeights.assign( FilmWeights(), FilmWeights() + RayShared::FILM_WAVELENGTHS * 3 );
        oSnapshot.anSheenTable.assign( SheenTable(), SheenTable() + RayShared::SHEEN_COSINES * RayShared::SHEEN_ROUGHNESSES );
    }
    oMaterial.nKind = RaySnapshot::MATERIAL_LAYERED;
    oMaterial.nLayers = ( m_bCoat ? RaySnapshot::LAYER_COAT : 0 ) | ( m_bFilm ? RaySnapshot::LAYER_FILM : 0 ) |
                        ( m_bSheen ? RaySnapshot::LAYER_SHEEN : 0 ) | ( m_bHighlight ? RaySnapshot::LAYER_HIGHLIGHT : 0 ) |
                        ( m_bCoatTinted ? RaySnapshot::LAYER_TINTED : 0 ) | ( LitBySky() ? RaySnapshot::LAYER_LIT_BY_SKY : 0 );
    return ( m_nCoatWeight.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_COAT_WEIGHT ] ) &&
             m_nCoatIOR.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_COAT_IOR ] ) &&
             m_nCoatRoughness.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_COAT_ROUGHNESS ] ) &&
             m_nFilmWeight.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_FILM_WEIGHT ] ) &&
             m_nFilmThickness.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_FILM_THICKNESS ] ) &&
             m_nFilmIOR.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_FILM_IOR ] ) &&
             m_nFilmOver.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_FILM_OVER ] ) &&
             m_nSheenRoughness.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_SHEEN_ROUGHNESS ] ) &&
             SnapshotColorSetting( oSnapshot, m_oCoatTint, oMaterial.aoColors[ RaySnapshot::COLOR_COAT_TINT ] ) &&
             SnapshotColorSetting( oSnapshot, m_oSheenColor, oMaterial.aoColors[ RaySnapshot::COLOR_SHEEN ] ) ) ? TRUE : FALSE;
}

BOOL CPbrMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( ! SnapshotColor( oSnapshot, m_oColor, oMaterial ) || ! m_nMetallic.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_METALLIC ] ) ||
         ! m_nRoughness.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_ROUGHNESS ] ) ||
         ! m_nIOR.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_IOR ] ) )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_PBR;
    Put( oMaterial.anColor, m_oColor.Get() );
    return TRUE;
}

BOOL CReflectiveMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( ! SnapshotColor( oSnapshot, m_oColor, oMaterial ) || ! m_nRoughness.Snapshot( oSnapshot, oMaterial.oRoughness ) )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_REFLECTIVE;
    Put( oMaterial.anColor, m_oColor.Get() );
    oMaterial.bFilter = m_bFilterReflection ? 1 : 0;
    oMaterial.nRoughness = (double)m_nRoughness.Get();
    return TRUE;
}

BOOL CTransparentMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( ! SnapshotColor( oSnapshot, m_oColor, oMaterial ) ||
         ! m_nIndexOfRefraction.Snapshot( oSnapshot, oMaterial.oIndex ) || ! m_nRoughness.Snapshot( oSnapshot, oMaterial.oRoughness ) )
        return FALSE;
    if ( IsVolume() )
    {
            // Absorption a texture drives (2026-alpha-0.38.4.21): its color
            // map read as it is, not through the material's own texture.
        const CTexture *pTexture = m_oAttenuationColor.GetTexture();

        Put( oMaterial.oVolumeColor.anColor, m_oAttenuationColor.Get() );
        if ( pTexture )
        {
            oMaterial.oVolumeColor.nTexture = oSnapshot.AddTexture( pTexture );
            oMaterial.oVolumeColor.nScale = (double)m_oAttenuationColor.GetScale();
            oMaterial.oVolumeColor.nOffset = (double)m_oAttenuationColor.GetOffset();
            if ( oMaterial.oVolumeColor.nTexture < 0 )
                return FALSE;
        }
        if ( ! m_nAttenuationDistance.Snapshot( oSnapshot, oMaterial.oVolumeDistance ) )
            return FALSE;
        oMaterial.bVolume = 1;
        oMaterial.nVolumeStep = (double)m_nAttenuationStep;
    }
    oMaterial.nKind = RaySnapshot::MATERIAL_TRANSPARENT;
    Put( oMaterial.anColor, m_oColor.Get() );
    oMaterial.nIndex = (double)m_nIndexOfRefraction.Get();
    oMaterial.nAbbe = (double)m_nAbbe;
    oMaterial.nRoughness = (double)m_nRoughness.Get();
    Put( oMaterial.anAttenuation, m_oAttenuationColor.Get() );
    oMaterial.nAttenuationDistance = (double)m_nAttenuationDistance.Get();
    return TRUE;
}

BOOL CGlowMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( m_nIntensity.IsMapped() || ! SnapshotColor( oSnapshot, m_oColor, oMaterial ) )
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

BOOL CMaterial::SnapshotColor( SSceneSnapshot &oSnapshot, const CColorMap &oColor, RaySnapshot::SMaterial &oMaterial )
{
        // A material's "texture" stands in for its color; else its color
        // may be a map, scaled and moved (ColorAt).
    const CTexture *pTexture = m_pTexture ? m_pTexture.get() : oColor.GetTexture();

    oMaterial.nTexture = -1;
    oMaterial.nTextureScale = ( ! m_pTexture && pTexture ) ? (double)oColor.GetScale() : 1.0;
    oMaterial.nTextureOffset = ( ! m_pTexture && pTexture ) ? (double)oColor.GetOffset() : 0.0;
    if ( pTexture == NULL )
        return TRUE;
    oMaterial.nTexture = oSnapshot.AddTexture( pTexture );
    return ( oMaterial.nTexture >= 0 ) ? TRUE : FALSE;
}

    // A model's face colors and images: the face's image (bUV, or a map
    // other than the base color), else its color, else the default.
BOOL CFaceColorTexture::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const
{
    double anColor[ 3 ];

    oTexture.nKind = RaySnapshot::TEXTURE_FACE_COLORS;
    oTexture.nMap = m_nMap;
    oTexture.bUV = m_bUV ? 1 : 0;
    oTexture.nFirstColor = (int)( oSnapshot.anRampColors.size() / 3 );
    oTexture.nColors = 1;
    Put( anColor, m_oDefault );
    oSnapshot.anRampColors.insert( oSnapshot.anRampColors.end(), anColor, anColor + 3 );
    return TRUE;
}

    // Its textures multiplied (or weighed and added), tinted: each one plain,
    // as the GPU reads a combine's parts directly.
BOOL CCombineTexture::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const
{
    std::vector<int> anChildren;

    for ( size_t nIndex = 0; nIndex < m_apTextures.size(); nIndex++ )
    {
        int nChild = oSnapshot.AddTexture( m_apTextures[ nIndex ].get() );

        if ( nChild < 0 )
            return FALSE;
        if ( oSnapshot.aoTextures[ (size_t)nChild ].nKind == RaySnapshot::TEXTURE_COMBINE ||
             oSnapshot.aoTextures[ (size_t)nChild ].nKind == RaySnapshot::TEXTURE_CAVITY )
        {
            oSnapshot.Unsupported( "combine or cavity textures within combine textures" );
            return FALSE;
        }
        anChildren.push_back( nChild );
    }

    double anColor[ 3 ];

    oTexture.nKind = RaySnapshot::TEXTURE_COMBINE;
    oTexture.bAdd = m_bAdd ? 1 : 0;
    oTexture.nFirstChild = (int)oSnapshot.anTextureChildren.size();
    oTexture.nChildren = (int)anChildren.size();
    for ( size_t nIndex = 0; nIndex < anChildren.size(); nIndex++ )
    {
        oSnapshot.anTextureChildren.push_back( anChildren[ nIndex ] );
        oSnapshot.anTextureWeights.push_back( ( nIndex < m_anWeights.size() ) ? (double)m_anWeights[ nIndex ] : 1.0 );
    }
    oTexture.nFirstColor = (int)( oSnapshot.anRampColors.size() / 3 );
    oTexture.nColors = 1;
    Put( anColor, m_oColor );
    oSnapshot.anRampColors.insert( oSnapshot.anRampColors.end(), anColor, anColor + 3 );
    return TRUE;
}

int SSceneSnapshot::CavityKey( int nKind, double nDistance, double nCorner )
{
    for ( size_t nKey = 0; nKey < aoCavityKeys.size(); nKey++ )
    {
        const RaySnapshot::SCavityKey &oKey = aoCavityKeys[ nKey ];

        if ( oKey.nKind == nKind && oKey.nDistance == nDistance && oKey.nCorner == nCorner )
            return (int)nKey;
    }

    RaySnapshot::SCavityKey oKey;

    oKey.nKind = nKind;
    oKey.nDistance = nDistance;
    oKey.nCorner = nCorner;
    aoCavityKeys.push_back( oKey );
    return (int)aoCavityKeys.size() - 1;
}

    // A mesh's hollows (CCavityTexture::ColorAt): its settings, the colors
    // in the ramp, the surface's texture and the noise as its children; the
    // mesh carries the values (CMesh::Snapshot).
BOOL CCavityTexture::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const
{
    int    nBase = -1;
    int    nNoise = -1;
    double anColor[ 3 ];

    if ( m_pTexture )
    {
        nBase = oSnapshot.AddTexture( m_pTexture.get() );
        if ( nBase < 0 )
            return FALSE;
    }
    if ( m_pNoise && m_nJitter != 0.0 )
    {
        nNoise = oSnapshot.AddTexture( m_pNoise.get() );
        if ( nNoise < 0 )
            return FALSE;
    }
    for ( int nChild : { nBase, nNoise } )
    {
        if ( nChild >= 0 && ( oSnapshot.aoTextures[ (size_t)nChild ].nKind == RaySnapshot::TEXTURE_COMBINE ||
                              oSnapshot.aoTextures[ (size_t)nChild ].nKind == RaySnapshot::TEXTURE_CAVITY ) )
        {
            oSnapshot.Unsupported( "combine or cavity textures within cavity textures" );
            return FALSE;
        }
    }
    oTexture.nKind = RaySnapshot::TEXTURE_CAVITY;
    oTexture.nMode = m_nMode;
    oTexture.nCavityKey = oSnapshot.CavityKey( m_nMode, ( m_nMode == MODE_CAVITY ) ? 0.0 : (double)m_nDistance,
                                               ( m_nMode == MODE_CAVITY ) ? 0.0 : (double)m_nCorner );
    oTexture.anCavity[ 0 ] = (double)( ( m_nMode == MODE_FACING ) ? m_nAngle - 0.5 * m_nSoftness : m_nLow );
    oTexture.anCavity[ 1 ] = (double)( ( m_nMode == MODE_FACING ) ? m_nAngle + 0.5 * m_nSoftness : m_nHigh );
    oTexture.anCavity[ 2 ] = (double)m_nAmount;
    oTexture.anCavity[ 3 ] = ( nNoise >= 0 ) ? (double)m_nJitter : 0.0;
    oTexture.anCavity[ 4 ] = (double)m_nWornTo;
    oTexture.anCavity[ 5 ] = m_bWorn ? 1.0 : 0.0;
    oTexture.bAdd = ( nBase >= 0 ? 1 : 0 ) | ( nNoise >= 0 ? 2 : 0 );
    oTexture.nFirstChild = (int)oSnapshot.anTextureChildren.size();
    oTexture.nChildren = 0;
    for ( int nChild : { nBase, nNoise } )
    {
        if ( nChild < 0 )
            continue;
        oSnapshot.anTextureChildren.push_back( nChild );
        oSnapshot.anTextureWeights.push_back( 1.0 );
        oTexture.nChildren++;
    }
    oTexture.nFirstColor = (int)( oSnapshot.anRampColors.size() / 3 );
    oTexture.nColors = 3;
    for ( const CColor &oColor : { CColor( m_oSurface ), CColor( m_oColor ), CColor( m_oWorn ) } )
    {
        Put( anColor, oColor );
        oSnapshot.anRampColors.insert( oSnapshot.anRampColors.end(), anColor, anColor + 3 );
    }
    return TRUE;
}

int SSceneSnapshot::AddTexture( const CTexture *pTexture )
{
    RaySnapshot::STexture oTexture;

    if ( pTexture == NULL || ! pTexture->Snapshot( *this, oTexture ) )
    {
        Unsupported( std::string( pTexture ? pTexture->GetName() : "?" ) + " textures" );
        return -1;
    }
    aoTextures.push_back( oTexture );
    return (int)aoTextures.size() - 1;
}

    // The solid textures: their shuffle, ramp and pattern's settings.
BOOL CSolidTexture::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const
{
    int nKind = SnapshotKind();

    if ( nKind < 0 || m_aoColors.empty() )
        return FALSE;
    oTexture.nKind = nKind;
    oTexture.nScale = (double)m_nScale;
    Put( oTexture.anOrigin, m_oOrigin );
    Put( oTexture.anStretch, m_oStretch );
    oTexture.nTurbulence = (double)m_nTurbulence;
    oTexture.nOctaves = m_nOctaves;
    oTexture.nPermute = (int)oSnapshot.abPermute.size();
    oSnapshot.abPermute.insert( oSnapshot.abPermute.end(), m_anPermute, m_anPermute + 512 );
    oTexture.nFirstColor = (int)( oSnapshot.anRampColors.size() / 3 );
    oTexture.nColors = (int)m_aoColors.size();
    for ( size_t nColor = 0; nColor < m_aoColors.size(); nColor++ )
    {
        double anColor[ 3 ];

        Put( anColor, m_aoColors[ nColor ] );
        oSnapshot.anRampColors.insert( oSnapshot.anRampColors.end(), anColor, anColor + 3 );
    }
    SnapshotExtra( oTexture );
    return TRUE;
}

void CMarbleTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    Put( oTexture.anAxis, m_oAxis );
}

void CWoodTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    Put( oTexture.anAxis, m_oAxis );
}

BOOL CCheckerTexture::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const
{
        // Filtered over each ray's footprint on the GPU too (2026-alpha-0.38.4.22).
    oTexture.nKind = RaySnapshot::TEXTURE_CHECKER;
    oTexture.nScale = (double)m_nSize;
    oTexture.nMode = m_bSolid ? 1 : 0;
    oTexture.nFirstColor = (int)( oSnapshot.anRampColors.size() / 3 );
    oTexture.nColors = 2;
    for ( int nColor = 0; nColor < 2; nColor++ )
    {
        double anColor[ 3 ];

        Put( anColor, m_aoColors[ nColor ] );
        oSnapshot.anRampColors.insert( oSnapshot.anRampColors.end(), anColor, anColor + 3 );
    }
    return TRUE;
}

BOOL CImageTexture::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const
{
    if ( ! m_pImage || m_pImage->nWidth <= 0 || m_pImage->nHeight <= 0 )
        return FALSE;
        // Filtered over each ray's footprint, its mipmap levels go too
        // (2026-alpha-0.38.4.22).
    if ( oSnapshot.bTextureFiltering )
    {
        std::shared_ptr<const SMips> pMips = Mips();

        oTexture.nFirstMip = (long long)oSnapshot.anMipPixels.size();
        oTexture.nMipLevels = (int)pMips->aoLevels.size();
        for ( size_t nLevel = 0; nLevel < pMips->aoLevels.size(); nLevel++ )
            oSnapshot.anMipPixels.insert( oSnapshot.anMipPixels.end(), pMips->aoLevels[ nLevel ].anPixels.begin(),
                                          pMips->aoLevels[ nLevel ].anPixels.end() );
    }
    oTexture.nKind = RaySnapshot::TEXTURE_IMAGE;
    oTexture.nWidth = m_pImage->nWidth;
    oTexture.nHeight = m_pImage->nHeight;
    oTexture.bRepeat = m_bRepeat ? 1 : 0;
    oTexture.bSrgb = m_bSrgb ? 1 : 0;
    oTexture.anUVScale[ 0 ] = (double)m_anScale[ 0 ];
    oTexture.anUVScale[ 1 ] = (double)m_anScale[ 1 ];
    oTexture.anUVOffset[ 0 ] = (double)m_anOffset[ 0 ];
    oTexture.anUVOffset[ 1 ] = (double)m_anOffset[ 1 ];

        // One copy of a picture several textures share.
    for ( size_t nOther = 0; nOther < oSnapshot.aoTextures.size(); nOther++ )
    {
        const RaySnapshot::STexture &oOther = oSnapshot.aoTextures[ nOther ];

        if ( oOther.nKind == RaySnapshot::TEXTURE_IMAGE && oOther.nWidth == oTexture.nWidth && oOther.nHeight == oTexture.nHeight &&
             memcmp( &oSnapshot.abImages[ (size_t)oOther.nImage ], &m_pImage->anPixels[ 0 ], m_pImage->anPixels.size() ) == 0 )
        {
            oTexture.nImage = oOther.nImage;
            return TRUE;
        }
    }
    oTexture.nImage = (long long)oSnapshot.abImages.size();
    oSnapshot.abImages.insert( oSnapshot.abImages.end(), m_pImage->anPixels.begin(), m_pImage->anPixels.end() );
    return TRUE;
}

void CCausticsTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    oTexture.nMode = m_nLayers;
    oTexture.nLineWidth = (double)m_nWidth;
}

void CCellsTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    oTexture.nMode = m_nMode;
}

BOOL CAmbientMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
        // Left out of a path, but under a layered material's layers it
        // shows (CLayeredMaterial::GetColor): its color (2026-alpha-0.38.4.22).
    if ( ! SnapshotColor( oSnapshot, m_oColor, oMaterial ) )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_AMBIENT;
    Put( oMaterial.anColor, m_oColor.Get() );
    return TRUE;
}

    // Lunar soil (2026-alpha-0.38.4.24): its color, the opposition surge and
    // the Oren-Nayar blend.
BOOL CRegolithMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( ! SnapshotColor( oSnapshot, m_oColor, oMaterial ) )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_REGOLITH;
    Put( oMaterial.anColor, m_oColor.Get() );
    oMaterial.anSettings[ 0 ] = (double)m_nSurge;
    oMaterial.anSettings[ 1 ] = (double)m_nWidth;
    oMaterial.anSettings[ 2 ] = (double)m_nOrenNayar;
    oMaterial.anSettings[ 3 ] = (double)m_nOrenNayarWeight;
    return TRUE;
}

    // A 3D print (2026-alpha-0.38.4.24): its ambient, layered diffuse and
    // specular parts, which go in ahead of it, and its bead's settings.
BOOL CPrintedMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    CVector oAxis( m_oAxis );

    if ( ! oSnapshot.AddMaterials( m_oParts, oMaterial.nFirstBase, oMaterial.nBases ) )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_PRINTED;
    Put( oMaterial.anColor, m_oColor );
    oMaterial.anSettings[ 0 ] = (double)m_nLayerHeight;
    oMaterial.anSettings[ 1 ] = (double)m_nBead;
    oMaterial.anSettings[ 2 ] = (double)oAxis.GetX();
    oMaterial.anSettings[ 3 ] = (double)oAxis.GetY();
    oMaterial.anSettings[ 4 ] = (double)oAxis.GetZ();
    oMaterial.anSettings[ 5 ] = m_bModelSpace ? 1.0 : 0.0;
    return TRUE;
}

BOOL CSpecularMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( m_nPower.IsMapped() || m_nIOR.IsMapped() )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_SPECULAR;
    Put( oMaterial.anColor, m_oColor.Get() );
    oMaterial.nPower = (double)m_nPower.Get();
    oMaterial.nIndex = (double)m_nIOR.Get();
    return SnapshotColor( oSnapshot, m_oColor, oMaterial );
}

BOOL CMetalMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( m_nRoughness.IsMapped() )
        return FALSE;
    oMaterial.nKind = RaySnapshot::MATERIAL_METAL;
    Put( oMaterial.anColor, m_oTint.Get() );
    oMaterial.nRoughness = (double)m_nRoughness.Get();
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
    {
        oMaterial.anN[ nChannel ] = (double)m_anN[ nChannel ];
        oMaterial.anK[ nChannel ] = (double)m_anK[ nChannel ];
    }
    return SnapshotColor( oSnapshot, m_oTint, oMaterial );
}

    // The lights: their options, then their own fields.
BOOL CLight::SnapshotOptions( RaySnapshot::SLight &oLight ) const
{
        // A filter, a tint and a strength (2026-alpha-0.38.4.21: mapped
        // ones in SnapshotMaps; a rectangle's filter isn't carried yet).
    if ( m_pFilter && FilterKind() < 0 )
        return FALSE;

    CColor oColor( m_oColor );
    CColor oSpectrum( m_oSpectrum );

    if ( m_nSpectrum >= 0 )
        oColor = CColor( oColor.GetR() * oSpectrum.GetR(), oColor.GetG() * oSpectrum.GetG(), oColor.GetB() * oSpectrum.GetB() );
    if ( HasTint() && ! m_oTint.IsMapped() )
    {
        CColor oTint( m_oTint.Get() );

        oColor = CColor( oColor.GetR() * oTint.GetR(), oColor.GetG() * oTint.GetG(), oColor.GetB() * oTint.GetB() );
    }
    if ( ! m_nIntensity.IsMapped() )
        oColor = oColor * m_nIntensity.Get();
    Put( oLight.anPosition, m_oPosition );
    Put( oLight.anColor, oColor );
    oLight.nAttenuation = m_nAttenuation;
    oLight.nDistance = (double)m_nDistance;
    oLight.nProfile = m_nProfile;
    oLight.nExponent = (double)m_nExponent;
    oLight.nSpread = (double)m_nSpread;
    oLight.nHotspot = (double)m_nHotspot;
    oLight.nRim = (double)m_nRim;
    oLight.nTable = (int)m_anTable.size();
    return TRUE;
}

BOOL CLight::SnapshotMaps( SSceneSnapshot &oSnapshot, RaySnapshot::SLight &oLight ) const
{
    if ( m_pFilter )
    {
        oLight.nFilter = oSnapshot.AddTexture( m_pFilter.get() );
        if ( oLight.nFilter < 0 )
            return FALSE;
        oLight.nFilterKind = FilterKind();
        oLight.nFilterSize = (double)m_nFilterSize;
    }
    if ( m_nIntensity.IsMapped() && ! m_nIntensity.Snapshot( oSnapshot, oLight.oIntensity ) )
        return FALSE;
    if ( m_oTint.IsMapped() )
    {
        Put( oLight.oTint.anColor, m_oTint.Get() );
        oLight.oTint.nTexture = oSnapshot.AddTexture( m_oTint.GetTexture() );
        oLight.oTint.nScale = (double)m_oTint.GetScale();
        oLight.oTint.nOffset = (double)m_oTint.GetOffset();
        if ( oLight.oTint.nTexture < 0 )
            return FALSE;
    }
    return TRUE;
}

BOOL CDirectionalLight::SnapshotLight( RaySnapshot::SLight &oLight )
{
    oLight.nKind = RaySnapshot::LIGHT_SUN;
    Put( oLight.anDirection, m_oDirection );
    oLight.nAngle = (double)m_nAngle;
    oLight.nSamples = GetSampleCount();
    return SnapshotOptions( oLight );
}

BOOL CSpotLight::SnapshotLight( RaySnapshot::SLight &oLight )
{
    oLight.nKind = RaySnapshot::LIGHT_SPOT;
    Put( oLight.anDirection, m_oDirection );
    oLight.nAngle = (double)m_nAngle;
    oLight.nFalloff = (double)m_nFalloff;
    oLight.nRadius = (double)m_nRadius;
    oLight.nSamples = GetSampleCount();
    return SnapshotOptions( oLight );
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

    // A csg: its parts follow as shapes of their own, before it, which only
    // it traces. The outermost csg hands its leaves (the parts that are not
    // csgs) what CCsg::Shade gives them: its bump map and, unless each part
    // keeps its own (childMaterials), its materials and texture frame.
namespace
{
    void CsgLeaves( SSceneSnapshot &oSnapshot, int nCsg, std::vector<int> &anLeaves )
    {
        const RaySnapshot::SShape &oCsg = oSnapshot.aoShapes[ (size_t)nCsg ];

        for ( int nPart = 0; nPart < oCsg.nParts; nPart++ )
        {
            int nShape = oSnapshot.anCsgParts[ (size_t)( oCsg.nFirstPart + nPart ) ];

            if ( oSnapshot.aoShapes[ (size_t)nShape ].nKind == RaySnapshot::SHAPE_CSG )
                CsgLeaves( oSnapshot, nShape, anLeaves );
            anLeaves.push_back( nShape );
        }
    }
}

BOOL CCsg::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    if ( ! m_bPrepared )
        Prepare();
    if ( m_apParts.empty() || ! m_bHasBounds )
    {
        oSnapshot.Unsupported( "unbounded csgs" );
        return FALSE;
    }
    if ( GlowSamples() > 0 )
    {
        oSnapshot.Unsupported( "glowing csgs" );
        return FALSE;
    }
    if ( oSnapshot.nCsgDepth >= RaySnapshot::CSG_DEPTH )
    {
        oSnapshot.Unsupported( "csgs nested more than " + std::to_string( RaySnapshot::CSG_DEPTH ) + " deep" );
        return FALSE;
    }

    std::vector<int> anParts;
    BOOL             bTaken = TRUE;
    size_t           nShapesBefore = oSnapshot.aoShapes.size();
    size_t           nPartsBefore = oSnapshot.anCsgParts.size();

    oSnapshot.nCsgDepth++;
    for ( size_t nPart = 0; nPart < m_apParts.size() && bTaken; nPart++ )
    {
        CObjects           *pPart = m_apParts[ nPart ];
        RaySnapshot::SShape oPart;
        int                 nNoted = oSnapshot.nNotes;
        CVector             oMinimum;
        CVector             oMaximum;

        oPart.bClosed = pPart->IsClosed() ? 1 : 0;
        if ( ! pPart->Snapshot( oSnapshot, oPart ) )
        {
            if ( oSnapshot.nNotes == nNoted )
                oSnapshot.Unsupported( TypeOf( pPart->ClassType() ) + " objects in a csg" );
            bTaken = FALSE;
            break;
        }
        if ( oPart.nKind == RaySnapshot::SHAPE_MESH || oPart.nKind == RaySnapshot::SHAPE_PLANE || ! pPart->GetBounds( oMinimum, oMaximum ) )
        {
            oSnapshot.Unsupported( TypeOf( pPart->ClassType() ) + " objects in a csg" );
            bTaken = FALSE;
            break;
        }
        Put( oPart.anMinimum, oMinimum );
        Put( oPart.anMaximum, oMaximum );
        anParts.push_back( (int)oSnapshot.aoShapes.size() );
        oSnapshot.aoShapes.push_back( oPart );
    }
    oSnapshot.nCsgDepth--;
        // Not carried: none of its parts are left behind as shapes.
    if ( ! bTaken )
    {
        oSnapshot.aoShapes.resize( nShapesBefore );
        oSnapshot.anCsgParts.resize( nPartsBefore );
        return FALSE;
    }

    oShape.nKind = RaySnapshot::SHAPE_CSG;
    oShape.bClosed = 1;
    oShape.nCsgOperation = m_nOperation;
    oShape.nFirstPart = (int)oSnapshot.anCsgParts.size();
    oShape.nParts = (int)anParts.size();
    oShape.nCsgEpsilon = (double)m_nEpsilon;
    oSnapshot.anCsgParts.insert( oSnapshot.anCsgParts.end(), anParts.begin(), anParts.end() );
    if ( ! SnapshotMaterials( oSnapshot, oShape ) )
    {
        oSnapshot.aoShapes.resize( nShapesBefore );
        oSnapshot.anCsgParts.resize( nPartsBefore );
        return FALSE;
    }
    if ( oSnapshot.nCsgDepth > 0 )
        return TRUE;

        // The outermost: it goes in next.
    int              nRoot = (int)oSnapshot.aoShapes.size();
    std::vector<int> anLeaves;

    oSnapshot.aoShapes.push_back( oShape );
    CsgLeaves( oSnapshot, nRoot, anLeaves );
    oSnapshot.aoShapes.pop_back();
    for ( size_t nAt = 0; nAt < anLeaves.size(); nAt++ )
    {
        RaySnapshot::SShape &oLeaf = oSnapshot.aoShapes[ (size_t)anLeaves[ nAt ] ];

        oLeaf.nCsgRoot = nRoot;
        if ( oLeaf.nKind == RaySnapshot::SHAPE_CSG )
            continue;
        oLeaf.nBump = oShape.nBump;
        if ( ! m_bChildMaterials )
        {
            oLeaf.nFirstMaterial = oShape.nFirstMaterial;
            oLeaf.nMaterials = oShape.nMaterials;
        }
        if ( oShape.bTextureFrame )
        {
            oLeaf.bTextureFrame = 1;
            oLeaf.nFirstRest = 0;
            for ( int nIndex = 0; nIndex < 12; nIndex++ )
                oLeaf.anTextureFrame[ nIndex ] = oShape.anTextureFrame[ nIndex ];
        }
    }
    return TRUE;
}

    // A triangle on its own is a mesh of one face, which the GPU traces on
    // its hardware as a mesh's (CTriangle::HitFace, NormalAt).
BOOL CTriangle::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    const CVector *apCorners[ 3 ] = { &m_oCorner1, &m_oCorner2, &m_oCorner3 };
    const CVector *apNormals[ 3 ] = { &m_oNormal1, &m_oNormal2, &m_oNormal3 };

    oShape.nKind = RaySnapshot::SHAPE_MESH;
    oShape.bHasUV = m_bHasUVs ? 1 : 0;
    oShape.bDoubleSided = m_bDoubleSided ? 1 : 0;
    oShape.bSmooth = m_bSmooth ? 1 : 0;
    oShape.nFirstTriangle = (int)( oSnapshot.anTriangles.size() / 3 );
    oShape.nTriangles = 1;
    for ( int nCorner = 0; nCorner < 3; nCorner++ )
    {
        double anAt[ 3 ];

        oSnapshot.anTriangles.push_back( (int)( oSnapshot.anPoints.size() / 3 ) );
        Put( anAt, *apCorners[ nCorner ] );
        Add( oSnapshot.anPoints, anAt );
        Put( anAt, m_bSmooth ? *apNormals[ nCorner ] : m_oSurfaceNormal );
        Add( oSnapshot.anPointNormals, anAt );
        oSnapshot.anPointUVs.push_back( m_bHasUVs ? (float)m_anUVs[ nCorner * 2 ] : 0.0f );
        oSnapshot.anPointUVs.push_back( m_bHasUVs ? (float)m_anUVs[ nCorner * 2 + 1 ] : 0.0f );
    }

    double  anNormal[ 3 ];
    CVector oSide1 = m_oCorner2 - m_oCorner1;
    CVector oSide2 = m_oCorner3 - m_oCorner1;
    CVector oCross = oSide1.Cross( oSide2 );

    Put( anNormal, m_oSurfaceNormal );
    Add( oSnapshot.anFaceNormals, anNormal );
    oSnapshot.anAreaSums.push_back( (double)( oCross.Magnitude() * 0.5 ) );
    oSnapshot.anTriangleShape.push_back( (int)oSnapshot.aoShapes.size() );
    if ( m_bHasFaceColor )
    {
        double anColor[ 3 ];

        oShape.nFirstColor = (int)( oSnapshot.anFaceColors.size() / 4 );
        Put( anColor, m_oFaceColor );
        oSnapshot.anFaceColors.insert( oSnapshot.anFaceColors.end(), anColor, anColor + 3 );
        oSnapshot.anFaceColors.push_back( 1.0 );
    }
    return SnapshotMaterials( oSnapshot, oShape );
}

BOOL CLathe::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    RayShared::SLatheRecord oRecord;
    RayShared::SLathe       oLathe = View();

    if ( ! CLocalShape::Snapshot( oSnapshot, oShape ) )
        return FALSE;
    oRecord.nOrient = oLathe.nOrient;
    oRecord.nRMax = oLathe.nRMax;
    oRecord.nYMin = oLathe.nYMin;
    oRecord.nYMax = oLathe.nYMax;
    oRecord.nSweep = oLathe.nSweep;
    for ( int k = 0; k < 2; k++ )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            oRecord.anEndNormal[ k ][ nAxis ] = oLathe.anEndNormal[ k ][ nAxis ];
            oRecord.anEndAlong[ k ][ nAxis ] = oLathe.anEndAlong[ k ][ nAxis ];
        }
    }
    oRecord.bClosed = oLathe.bClosed;
    oRecord.bPartial = oLathe.bPartial;
    oRecord.nFirstPiece = (int)oSnapshot.aoLathePieces.size();
    oRecord.nPieces = oLathe.nPieces;
    oRecord.nFirstRegion = (int)( oSnapshot.anLatheRegion.size() / 2 );
    oRecord.nRegion = oLathe.nRegion;
    oSnapshot.aoLathePieces.insert( oSnapshot.aoLathePieces.end(), m_aoPieces.begin(), m_aoPieces.end() );
    oSnapshot.anLatheRegion.insert( oSnapshot.anLatheRegion.end(), m_anRegion.begin(), m_anRegion.end() );
    oShape.anLocal[ 0 ] = (double)oSnapshot.aoLathes.size();
    oSnapshot.aoLathes.push_back( oRecord );
    return TRUE;
}

BOOL CBlob::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
        // The GPU's hit test works in room for so many balls a ray.
    if ( m_aoBalls.size() > RayShared::BLOB_GPU_BALLS )
    {
        oSnapshot.Unsupported( "a blob of more than " + std::to_string( (int)RayShared::BLOB_GPU_BALLS ) + " balls" );
        return FALSE;
    }
    if ( ! CLocalShape::Snapshot( oSnapshot, oShape ) )
        return FALSE;

    RayShared::SBlobRecord oRecord;

    oRecord.nScale = m_nScale;
    oRecord.nThreshold = m_nThreshold;
    for ( int i = 0; i < 3; i++ )
    {
        oRecord.anLow[ i ] = m_anLow[ i ];
        oRecord.anHigh[ i ] = m_anHigh[ i ];
    }
    oRecord.nFirstBall = (int)oSnapshot.aoBlobBalls.size();
    oRecord.nBalls = (int)m_aoBalls.size();
    oSnapshot.aoBlobBalls.insert( oSnapshot.aoBlobBalls.end(), m_aoBalls.begin(), m_aoBalls.end() );
    oShape.anLocal[ 0 ] = (double)oSnapshot.aoBlobs.size();
    oSnapshot.aoBlobs.push_back( oRecord );
    return TRUE;
}

BOOL CImplicit::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    if ( ! CLocalShape::Snapshot( oSnapshot, oShape ) )
        return FALSE;

    const std::vector<CExpression::SOp> &aoProgram = m_oExpression.Program();
    RayShared::SImplicitRecord           oRecord;

    oRecord.nScale = m_nScale;
    for ( int i = 0; i < 3; i++ )
        oRecord.anHalf[ i ] = m_anHalf[ i ];
    oRecord.nSteps = m_nSteps;
    oRecord.nLipschitz = m_nLipschitz;
    oRecord.nFirstOp = (int)oSnapshot.aoImplicitOps.size();
    oRecord.nOps = (int)aoProgram.size();
    oSnapshot.aoImplicitOps.insert( oSnapshot.aoImplicitOps.end(), aoProgram.begin(), aoProgram.end() );
    oShape.anLocal[ 0 ] = (double)oSnapshot.aoImplicits.size();
    oSnapshot.aoImplicits.push_back( oRecord );
    return TRUE;
}

BOOL CBezier::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    for ( size_t n = 0; n < m_aoScaled.size(); n++ )
    {
        if ( m_aoScaled[ n ].nDegreeU > RayShared::BEZIER_MAX_DEGREE || m_aoScaled[ n ].nDegreeV > RayShared::BEZIER_MAX_DEGREE )
        {
            oSnapshot.Unsupported( "a Bezier patch of degree over " + std::to_string( (int)RayShared::BEZIER_MAX_DEGREE ) );
            return FALSE;
        }
    }
    if ( ! CLocalShape::Snapshot( oSnapshot, oShape ) )
        return FALSE;

    RayShared::SBezierRecord oRecord;

    oRecord.nFirstPatch = (int)oSnapshot.aoBezierPatches.size();
    oRecord.nPatches = (int)m_aoScaled.size();
    oRecord.nFirstPiece = (int)oSnapshot.aoBezierPieces.size();
    oRecord.nFirstNode = (int)oSnapshot.aoBezierNodes.size();
    oRecord.nNodes = (int)m_aoNodes.size();
    oRecord.nFirstOrder = (int)oSnapshot.anBezierOrder.size();
    oRecord.nSize = m_nSize;
    for ( size_t n = 0; n < m_aoScaled.size(); n++ )
    {
        const SPatch           &oPatch = m_aoScaled[ n ];
        RayShared::SBezierPatch oOut;

        oOut.nDegreeU = oPatch.nDegreeU;
        oOut.nDegreeV = oPatch.nDegreeV;
        oOut.nFirstPoint = (int)( oSnapshot.anBezierPoints.size() / 4 );
        for ( int i = 0; i < 4; i++ )
            oOut.anUV[ i ] = oPatch.anUV[ i ];
        oSnapshot.anBezierPoints.insert( oSnapshot.anBezierPoints.end(), oPatch.anPoints.begin(), oPatch.anPoints.end() );
        oSnapshot.aoBezierPatches.push_back( oOut );
    }
    oSnapshot.aoBezierPieces.insert( oSnapshot.aoBezierPieces.end(), m_aoPieces.begin(), m_aoPieces.end() );
    oSnapshot.aoBezierNodes.insert( oSnapshot.aoBezierNodes.end(), m_aoNodes.begin(), m_aoNodes.end() );
    oSnapshot.anBezierOrder.insert( oSnapshot.anBezierOrder.end(), m_anOrder.begin(), m_anOrder.end() );
    oShape.anLocal[ 0 ] = (double)oSnapshot.aoBeziers.size();
    oSnapshot.aoBeziers.push_back( oRecord );
    return TRUE;
}
