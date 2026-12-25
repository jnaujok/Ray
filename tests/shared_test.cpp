/*************************************************************************
*   shared_test                                                          *
*                                                                        *
*   The shared host/device code (core/shared/, 2026-alpha-0.38.1), the   *
*   scene snapshot and the device choice, without a GPU: the float       *
*   instances the GPU will use agree closely with the double ones the    *
*   CPU uses, a scene the path tracer can carry flattens completely, one *
*   it can't names what it can't, and asking for a GPU a build doesn't   *
*   have fails cleanly.                                                  *
*                                                                        *
*   shared_test <scenes directory>                                       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "RayShared.h"
#include "SharedSampling.h"
#include "SharedShapes.h"
#include "SharedMaterials.h"
#include "SharedLights.h"
#include "SceneSnapshot.h"
#include "RenderBackend.h"
#include "Scene.h"

#include <math.h>
#include <stdio.h>
#include <string>

namespace
{
    int s_nFailures = 0;
    int s_nChecks = 0;

    void Check( bool bOk, const char *strWhat )
    {
        s_nChecks++;
        if ( ! bOk )
        {
            s_nFailures++;
            printf( "FAILED: %s\n", strWhat );
        }
    }

    bool Near( double nA, double nB, double nTolerance )
    {
        return fabs( nA - nB ) <= nTolerance * ( 1.0 + fabs( nA ) + fabs( nB ) );
    }

    template <class T> RayShared::TVec3<T> V( double nX, double nY, double nZ ) { return RayShared::Vec3<T>( (T)nX, (T)nY, (T)nZ ); }

    bool NearVec( const RayShared::TVec3<double> &oA, const RayShared::TVec3<float> &oB, double nTolerance )
    {
        return Near( oA.x, oB.x, nTolerance ) && Near( oA.y, oB.y, nTolerance ) && Near( oA.z, oB.z, nTolerance );
    }

        // The float instances (the GPU's) against the double ones (the
        // CPU's), over a spread of inputs.
    void FloatAgrees( void )
    {
        int nBad = 0;

        for ( int nTry = 0; nTry < 2000; nTry++ )
        {
            uint64_t nHash = RayShared::Mix( (uint64_t)nTry + 17 );
            double   nU = RayShared::Unit( nHash );
            double   nV = RayShared::Unit( RayShared::Mix( nHash ) );
            double   nX;
            double   nY;
            float    fX;
            float    fY;

            RayShared::ConcentricDisc<double>( nU, nV, nX, nY );
            RayShared::ConcentricDisc<float>( (float)nU, (float)nV, fX, fY );
            if ( ! Near( nX, fX, 1e-5 ) || ! Near( nY, fY, 1e-5 ) )
                nBad++;

            RayShared::TVec3<double> oAxis = RayShared::Normalized( V<double>( nU - 0.5, 0.3, nV - 0.2 ) );
            RayShared::TVec3<float>  oAxisF = RayShared::Normalized( V<float>( nU - 0.5, 0.3, nV - 0.2 ) );

            if ( ! NearVec( RayShared::Cone<double>( oAxis, 0.3, nU, nV ), RayShared::Cone<float>( oAxisF, 0.3f, (float)nU, (float)nV ), 1e-5 ) )
                nBad++;
            if ( ! NearVec( RayShared::Microfacet<double>( oAxis, 0.2, nU, nV ),
                            RayShared::Microfacet<float>( oAxisF, 0.2f, (float)nU, (float)nV ), 1e-4 ) )
                nBad++;

                // A ray from around the scene at a sphere of radius 1.
            RayShared::TVec3<double> oOrigin = V<double>( 5.0 * ( nU - 0.5 ), 3.0 * nV, -6.0 );
            RayShared::TVec3<float>  oOriginF = V<float>( 5.0 * ( nU - 0.5 ), 3.0 * nV, -6.0 );
            RayShared::TVec3<double> oTo = RayShared::Normalized( RayShared::Sub( V<double>( 0.2, 1.1, 0.4 ), oOrigin ) );
            RayShared::TVec3<float>  oToF = RayShared::Normalized( RayShared::Sub( V<float>( 0.2, 1.1, 0.4 ), oOriginF ) );
            double   nT = 0.0;
            float    fT = 0.0f;
            int      nInside = 0;
            int      nInsideF = 0;
            bool     bHit = RayShared::SphereHit<double>( oOrigin, oTo, V<double>( 0.0, 1.0, 0.0 ), 1.0, 1e100, nT, nInside );
            bool     bHitF = RayShared::SphereHit<float>( oOriginF, oToF, V<float>( 0.0, 1.0, 0.0 ), 1.0f, 1e30f, fT, nInsideF );

            if ( bHit != bHitF || ( bHit && ( ! Near( nT, fT, 1e-4 ) || nInside != nInsideF ) ) )
                nBad++;

            RayShared::TVec3<double> aoAxes[ 3 ] = { V<double>( 1, 0, 0 ), V<double>( 0, 1, 0 ), V<double>( 0, 0, 1 ) };
            RayShared::TVec3<float>  aoAxesF[ 3 ] = { V<float>( 1, 0, 0 ), V<float>( 0, 1, 0 ), V<float>( 0, 0, 1 ) };
            double   anHalf[ 3 ] = { 0.5, 1.5, 0.7 };
            float    afHalf[ 3 ] = { 0.5f, 1.5f, 0.7f };

            bHit = RayShared::BoxHit<double>( oOrigin, oTo, V<double>( 0.1, 1.0, 0.3 ), aoAxes, anHalf, 1e100, nT );
            bHitF = RayShared::BoxHit<float>( oOriginF, oToF, V<float>( 0.1, 1.0, 0.3 ), aoAxesF, afHalf, 1e30f, fT );
            if ( bHit != bHitF || ( bHit && ! Near( nT, fT, 1e-4 ) ) )
                nBad++;

            RayShared::TVec3<double> oOut;
            RayShared::TVec3<float>  oOutF;
            bool     bPasses = RayShared::Refract<double>( oTo, V<double>( 0, 0, -1 ), 1.5, oOut );
            bool     bPassesF = RayShared::Refract<float>( oToF, V<float>( 0, 0, -1 ), 1.5f, oOutF );

            if ( bPasses != bPassesF || ! NearVec( oOut, oOutF, 1e-5 ) )
                nBad++;
        }
        Check( nBad == 0, "the shared code's float instances agree with its double ones" );

            // The sample hashes are integer and double only: one answer.
        RayShared::SSampleState oState = { RayShared::PixelKey( 3, 7 ), 0.25, 0.75 };
        RayShared::SSampleState oChild = RayShared::Inherit( oState, 2, RayShared::Mix( 99 ) );
        double                  nU;
        double                  nV;

        RayShared::SamplePoint( oChild, 3, 0x50415448ULL, nU, nV );
        Check( nU >= 0.0 && nU < 1.0 && nV >= 0.0 && nV < 1.0, "a sample point is in the unit square" );
        Check( RayShared::Permute( 3, 16, 12345 ) < 16, "a permutation stays in range" );
    }

    void SnapshotChecks( const std::string &strScenes )
    {
        CScene          oScene;
        SSceneSnapshot  oSnapshot;

        Check( oScene.Load( ( strScenes + "/cornell_path.ray" ).c_str() ) == 0, "cornell_path loads" );
        oScene.PrepareToTrace();
        Check( oSnapshot.Build( oScene ), "cornell_path's snapshot carries everything" );
        Check( oSnapshot.aoShapes.size() == 8, "cornell_path has five boxes, two spheres and a mesh" );
        Check( oSnapshot.anTriangles.size() == 2 * 9 && oSnapshot.anTriangleShape.size() == 2, "its light is two triangles" );
        Check( oSnapshot.anGlowing.size() == 1 && oSnapshot.anGlowing[ 0 ] == 7, "its light glows and lights the scene" );
        Check( oSnapshot.bPath && oSnapshot.nPathBounces == 8 && oSnapshot.nPathRoulette == 3, "the path integrator's settings" );
        Check( oSnapshot.oCamera.nGrid == 2 && oSnapshot.oCamera.nWidth == 128, "the camera's sampler and size" );
        Check( oSnapshot.anAreaSums.size() == 2 && Near( oSnapshot.anAreaSums[ 1 ], 1.3 * 1.05, 1e-9 ), "the light's area" );
        Check( oSnapshot.Bytes() > 0, "a snapshot has a size" );

        CScene          oTorture;
        SSceneSnapshot  oTortured;

        Check( oTorture.Load( ( strScenes + "/torture_test.ray" ).c_str() ) == 0, "the torture test loads" );
        oTorture.PrepareToTrace();
            // Everything in the torture test goes to the GPU since
            // 2026-alpha-0.39.4 (Ray's own integrator with a clamp on its
            // bounce light) but the fur of 1.8.6's monster, which renders on
            // the CPU for now; a panorama camera still doesn't.
        Check( ! oTortured.Build( oTorture ), "the torture test's hair waits for the GPU" );
        for ( const std::string &strWhat : oTortured.astrUnsupported )
            Check( strWhat == "HairMaterial materials" || strWhat == "fur with \"coords\": \"skin\"",
                   ( "the torture test's snapshot carries " + strWhat ).c_str() );

        CScene          oPanorama;
        SSceneSnapshot  oPanoramic;

        Check( oPanorama.Load( ( strScenes + "/panorama_test.ray" ).c_str() ) == 0, "the panorama test loads" );
        oPanorama.PrepareToTrace();
        Check( ! oPanoramic.Build( oPanorama ) && ! oPanoramic.Unsupported().empty(), "a panorama's snapshot names what it can't carry" );
    }

    void DeviceChecks( const std::string &strScenes )
    {
        int nDevice = -1;

        Check( RayDevice::Parse( "cuda", nDevice ) && nDevice == RayDevice::DEVICE_CUDA, "\"cuda\" is a device" );
        Check( ! RayDevice::Parse( "metal", nDevice ), "\"metal\" isn't" );

        CScene      oScene;
        std::string strWhy;

        Check( oScene.Load( ( strScenes + "/cornell_path.ray" ).c_str() ) == 0, "cornell_path loads again" );
        Check( RayDevice::Choose( RayDevice::DEVICE_CPU, oScene, strWhy ) == RayDevice::DEVICE_CPU, "cpu is the CPU" );
        if ( ! RayDevice::HasCuda() )
        {
            Check( RayDevice::Choose( RayDevice::DEVICE_CUDA, oScene, strWhy ) == -1 && ! strWhy.empty(),
                   "cuda without the backend fails, saying why" );
            Check( RayDevice::Choose( RayDevice::DEVICE_AUTO, oScene, strWhy ) == RayDevice::DEVICE_CPU, "auto without it is the CPU" );
        }
    }
}

int main( int argc, char **argv )
{
    if ( argc < 2 )
    {
        printf( "shared_test <scenes directory>\n" );
        return 2;
    }
    FloatAgrees();
    SnapshotChecks( argv[ 1 ] );
    DeviceChecks( argv[ 1 ] );
    printf( "%d checks, %d failed\n", s_nChecks, s_nFailures );
    return ( s_nFailures == 0 ) ? 0 : 1;
}
