#ifndef __RAYSETTINGS_H__
#define __RAYSETTINGS_H__

/*************************************************************************
*   CSettings                                                            *
*                                                                        *
*       To-Be-Completed, this class will store all of the persistantly   *
* held settings of the ray-tracer. Right now, it is mostly a place-      *
* holder for use in the CScene class.                                    *
*                                                                        *
* Copyright (c) 1997, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"
#include "Keyframes.h"

#define MAXIMUM_INDIRECT_BOUNCES    8
#define MAXIMUM_INDIRECT_SAMPLES    256
#define MAXIMUM_INDIRECT_OBJECTS    64
#define MAXIMUM_LIGHT_PICKS         64
#define MAXIMUM_PATH_BOUNCES        64
#ifndef RAY_FAR_AWAY
#define RAY_FAR_AWAY    1.0e6
#endif

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CSettings
{
    public:
                        CSettings( int nWidth = 640, int nHeight = 480, int nColorDepth = 8, LPCSTR strOutputFile = "ray.out" );
        virtual        ~CSettings( void ) {}

            // The settings as JSON for a scene file. The ones the tracer uses
            // are fields of oNode; the 1997 placeholders it never implemented
            // go in "reserved1997", and only where they differ from their
            // defaults. Every field is optional when reading.
        void            ToJson( IASLib::CObjectNode &oNode );
        BOOL            FromJson( const IASLib::CJsonNode &oNode );

    protected:
            // Image information
        WORD            m_nImageWidth;
        WORD            m_nImageHeight;
        WORD            m_nColorDepth;
        IASLib::CString         m_strImageFile;

            // Use of Gamma correction
        BOOL            m_bGammaCorrect;
        FLT             m_nGammaCorrection;

            // Depth (re-casts of rays) allowed
        BOOL            m_bAdaptiveDepth;
        FLT             m_nAdaptiveDepthThreshold;
        WORD            m_nMaximumTraceDepth;

            // Antialiasing
        BOOL            m_bAntialias;
        BOOL            m_bAdaptiveAntialiasing;
        FLT             m_nAntialiasThreshold;
        WORD            m_nMaximumAntialiasDepth;

            // Atmospheric effects turned on.
        BOOL            m_bAtmosphericEffects;

            // Distance attenuation (i.e. Distance haze )
        BOOL            m_bDistanceAttenuation;
        FLT             m_nDistanceHazeHemidepth;

            // Simple Caustics turned on.
        BOOL            m_bCaustics;

            // Adaptive Caustics turned on. Based on Photon mapping the scene.
        BOOL            m_bAdaptiveCaustics;
        WORD            m_nMaximumCausticDepth;
        FLT             m_nCausticThreshold;

            // Simple Radiosity method active.
        BOOL            m_bSimpleRadiosity;

            // Trace each color (Red, Blue and Green) with it's own ray. This
            // is only effective for refractive items with a different IOR for
            // each color.
        BOOL            m_bTraceByColor;

            // Use focal blurring. Need to specify the depth of field where
            // focus is perfect. Automatically shuts off anti-aliasing. This
            // default level casts five rays per pixel, each offset by the
            // focal displacement number of pixels. If the focal displacement
            // is less than 0.50, then this method simply becomes a form of
            // simple anti-aliasing.
        BOOL            m_bFocalBlur;
        FLT             m_nDepthOfField;
        FLT             m_nFocalDisplacement;

            // Adaptive focal blur, similar to adaptive antialiasing, casts
            // multiple rays per pixel to reach a happy average, but these rays
            // are all cast starting much wider then the given pixel, and then
            // they all are pointing at a single point at the focal "depth of field"
            // distance. From that point, they diverge again. The average of all
            // those rays forms the basis for the color. If any pixel differs
            // signifigantly from it's neighbors (by more than the adaptive focal
            // blur threshold, then the square formed by this item and it's neighbors
            // is subdivided until the difference becomes less than the threshold.
        BOOL            m_bAdaptiveFocalBlur;
        FLT             m_nAdaptiveFocalThreshold;

            // Use fractal turbulence uses a fractal noise generator rather than
            // a 3-d static noise function.
        BOOL            m_bFractalTurbulence;
        FLT             m_nFractalSeed;

            // Light bounced between surfaces ("indirect" in JSON; see
            // CObjects::IndirectShade): how many bounces (0, the default, for
            // none), how many rays a matte point gathers with, how far they
            // look, and a scale on what they bring back.
        int             m_nIndirectBounces;
        int             m_nIndirectSamples;
        FLT             m_nIndirectDistance;
        FLT             m_nIndirectStrength;
        int             m_nIndirectMethod;      // INDIRECT_OBJECTS or INDIRECT_HEMISPHERE
        int             m_nIndirectObjects;     // the most nearby objects one point gathers from
            // Caustics by photon mapping ("caustics" in JSON; see Photons.h):
            // photons a light sends toward the scene's mirrors, metals and
            // glass (0, the default, for none), how many mirror or glass
            // surfaces one may pass, the radius a shaded point gathers
            // them from, and a scale on what they bring.
        int             m_nCausticPhotons;
        int             m_nCausticBounces;
        FLT             m_nCausticRadius;
        FLT             m_nCausticStrength;
            // How a shaded point is lit by the scene's lights and glowing
            // objects ("lightSampling"): 0 (method "all", the default) traces
            // every one; more is how many it picks (method "weighted"), each
            // by how much it is likely to add, its light divided by the chance
            // of picking it, so the light is the same on average.
        int             m_nLightPicks;
        int             m_nDevice;          // RayDevice::EDevice ("device")
            // Whether checker and image textures average over the patch of
            // surface a ray's footprint covers ("textureFiltering"; off by
            // default), so fine patterns don't alias in the distance.
        BOOL            m_bTextureFiltering;
            // Whether each tile also gathers, for every pixel, the albedo,
            // normal and depth of what its camera rays first meet ("passes";
            // off by default; raythrower --exr turns it on), averaged over
            // the pixel's samples: the layers an OpenEXR file carries.
        BOOL            m_bPasses;
            // The noise seed ("noiseFrame" and "noiseSample", 0 to
            // 2147483647, both 0 by default: no seed): which frame and which
            // sample of a sequence this render is, so each has noise of its
            // own (where samplers, lenses, area lights and gathered light
            // fall) and the same frame and sample always renders the same.
        int             m_nNoiseFrame;
        int             m_nNoiseSample;
            // The animation ("animation"; see Keyframes.h): off unless given.
        RayKeys::SAnimation m_oAnimation;
            // How light is gathered ("integrator"; see CObjects::PathBounce):
            // INTEGRATOR_WHITTED, the default, is Ray's own (reflections and
            // refraction followed, matte surfaces lit by the lights and by
            // "indirect" gathering); INTEGRATOR_PATH follows one random path
            // a sample through every kind of surface, for reference renders.
            // A path ends after nPathBounces bounces off matte surfaces, and
            // from nPathRoulette on each may end at random (Russian roulette).
        int             m_nIntegrator;
        int             m_nPathBounces;
        int             m_nPathRoulette;

    public:
        enum { INDIRECT_OBJECTS = 0, INDIRECT_HEMISPHERE = 1 };
        enum { INTEGRATOR_WHITTED = 0, INTEGRATOR_PATH = 1 };

        int             GetIntegrator( void ) const { return m_nIntegrator; }
        BOOL            IsPathTracing( void ) const { return ( m_nIntegrator == INTEGRATOR_PATH ) ? TRUE : FALSE; }
        int             GetPathBounces( void ) const { return m_nPathBounces; }
        int             GetPathRoulette( void ) const { return m_nPathRoulette; }
        void            SetIntegrator( int nIntegrator, int nBounces, int nRoulette )
                        {
                            m_nIntegrator = nIntegrator;
                            m_nPathBounces = nBounces;
                            m_nPathRoulette = nRoulette;
                        }
            // Reads an "integrator" object (as in a scene's settings) into
            // this; FALSE, with RayJson::Fail, if it is bad.
        BOOL            IntegratorFromJson( const IASLib::CJsonNode &oNode );

        int             GetLightPicks( void ) const { return m_nLightPicks; }
            // Where the scene is traced ("device": RayDevice::EDevice, cpu by
            // default; raythrower's --device overrides it).
        int             GetDevice( void ) const { return m_nDevice; }
        void            SetDevice( int nDevice ) { m_nDevice = nDevice; }
        void            SetLightPicks( int nPicks ) { m_nLightPicks = nPicks; }
        BOOL            GetTextureFiltering( void ) const { return m_bTextureFiltering; }
        void            SetTextureFiltering( BOOL bFilter ) { m_bTextureFiltering = bFilter; }
        BOOL            GetPasses( void ) const { return m_bPasses; }
        void            SetPasses( BOOL bPasses ) { m_bPasses = bPasses; }
        int             GetNoiseFrame( void ) const { return m_nNoiseFrame; }
        int             GetNoiseSample( void ) const { return m_nNoiseSample; }
            /// Sets the noise seed (see m_nNoiseFrame); negative numbers are
            /// taken as 0.
        void            SetNoiseSeed( int nFrame, int nSample )
                        { m_nNoiseFrame = ( nFrame > 0 ) ? nFrame : 0; m_nNoiseSample = ( nSample > 0 ) ? nSample : 0; }
            /// The key RaySampling::ArmNoiseSeed takes for the noise seed: 0
            /// when both are 0, never 0 otherwise.
        uint64_t        NoiseKey( void ) const;
        const RayKeys::SAnimation &GetAnimation( void ) const { return m_oAnimation; }
        RayKeys::SAnimation &GetAnimation( void ) { return m_oAnimation; }
        int             GetIndirectMethod( void ) const { return m_nIndirectMethod; }
        int             GetIndirectObjects( void ) const { return m_nIndirectObjects; }
        void            SetIndirectMethod( int nMethod, int nObjects ) { m_nIndirectMethod = nMethod; m_nIndirectObjects = nObjects; }
        int             GetCausticPhotons( void ) const { return m_nCausticPhotons; }
        int             GetCausticBounces( void ) const { return m_nCausticBounces; }
        FLT             GetCausticRadius( void ) const { return m_nCausticRadius; }
        FLT             GetCausticStrength( void ) const { return m_nCausticStrength; }
        void            SetCaustics( int nPhotons, int nBounces, FLT nRadius, FLT nStrength )
                        {
                            m_nCausticPhotons = nPhotons;
                            m_nCausticBounces = nBounces;
                            m_nCausticRadius = nRadius;
                            m_nCausticStrength = nStrength;
                        }
        int             GetIndirectBounces( void ) const { return m_nIndirectBounces; }
        int             GetIndirectSamples( void ) const { return m_nIndirectSamples; }
        FLT             GetIndirectDistance( void ) const { return m_nIndirectDistance; }
        FLT             GetIndirectStrength( void ) const { return m_nIndirectStrength; }
        void            SetIndirect( int nBounces, int nSamples, FLT nDistance, FLT nStrength )
                        {
                            m_nIndirectBounces = nBounces;
                            m_nIndirectSamples = nSamples;
                            m_nIndirectDistance = nDistance;
                            m_nIndirectStrength = nStrength;
                        }

        void            SetImageWidth( int nWidth ) 
                        { 
                            m_nImageWidth = nWidth; 
                        }

        void            SetImageHeight( int nHeight ) 
                        { 
                            m_nImageHeight = nHeight; 
                        }

        int             GetImageWidth( void ) 
                        { 
                            return m_nImageWidth; 
                        }

        int             GetImageHeight( void ) 
                        { 
                            return m_nImageHeight; 
                        }

        void            SetColorDepth( int nDepth ) 
                        { 
                            m_nColorDepth = nDepth; 
                        }
        int             GetColorDepth( void ) 
                        { 
                            return m_nColorDepth; 
                        }

        void            SetImageFileName( LPCSTR strImageFile )
                        {
                            m_strImageFile = strImageFile;
                        }
        LPCSTR          GetImageFileName( void )
                        { 
                            return m_strImageFile; 
                        }

        void            SetGammaCorrect( FLT nGammaLevel )
                        {
                            m_bGammaCorrect = (nGammaLevel == 1.0);
                            m_nGammaCorrection = nGammaLevel;
                        }

        BOOL            IsGammaCorrect( void ) 
                        { 
                            return m_bGammaCorrect; 
                        }

        FLT             GetGammaCorrection( void ) 
                        {
                            return m_nGammaCorrection; 
                        }

        void            SetAdaptiveDepth( BOOL bOn ) 
                        { 
                            m_bAdaptiveDepth = bOn; 
                        }

        BOOL            IsAdaptiveDepth( void ) 
                        { 
                            return m_bAdaptiveDepth; 
                        }

        void            SetDepthThreshold( FLT nThreshold ) 
                        { 
                            m_nAdaptiveDepthThreshold = nThreshold; 
                        }

        FLT             GetDepthThreshold( void ) 
                        { 
                            return m_nAdaptiveDepthThreshold; 
                        }
        void            SetMaximumDepth( int nDepth ) 
                        { 
                            m_nMaximumTraceDepth = nDepth; 
                        }
        int             GetMaximumDepth( void ) 
                        { 
                            return m_nMaximumTraceDepth; 
                        }

        void            SetAntialiasing( BOOL bOn ) 
                        { 
                            m_bAntialias = bOn; 
                        }
        BOOL            IsAntialising( void ) 
                        { 
                            return m_bAntialias; 
                        }
        void            SetAdaptiveAntialiasing( BOOL bOn ) 
                        { 
                            m_bAdaptiveAntialiasing = bOn; 
                        }
        BOOL            IsAdaptiveAntialiasing( void ) 
                        { 
                            return m_bAdaptiveAntialiasing; 
                        }
        void            SetAntialiasThreshold( FLT nThreshold ) 
                        { 
                            m_nAntialiasThreshold = nThreshold; 
                        }
        FLT             GetAntialiasThreshold( void ) 
                        { 
                            return m_nAntialiasThreshold; 
                        }
        void            SetMaximumAntialiasDepth( int nDepth ) 
                        { 
                            m_nMaximumAntialiasDepth = nDepth; 
                        }
        int             GetMaximumAntialiasDepth( void ) 
                        { 
                            return m_nMaximumAntialiasDepth; 
                        }

        void            SetAtmosphericEffects( BOOL bOn ) 
                        { 
                            m_bAtmosphericEffects = bOn; 
                        }
        BOOL            IsAtmposphericEffects( void ) 
                        { 
                            return m_bAtmosphericEffects; 
                        }

        void            SetDistanceAttenuation( BOOL bOn ) { m_bDistanceAttenuation = bOn; }
        BOOL            IsDistanceAttenuation( void ) { return m_bDistanceAttenuation; }
        void            SetDistanceHazeDepth( FLT nDepth )
                        {
                            m_nDistanceHazeHemidepth = ABS(nDepth);
                            if ( m_nDistanceHazeHemidepth > 0.0 )
                                m_bDistanceAttenuation = TRUE;
                        }
        FLT             GetDistanceHazeDepth( void ) { return m_nDistanceHazeHemidepth; }

        void            SetCaustics( BOOL bOn ) { m_bCaustics = bOn; }
        BOOL            IsCaustics( void ) { return m_bCaustics; }

        void            SetAdaptiveCaustics( BOOL bOn ) 
                        { 
                            if ( bOn ) 
                                m_bCaustics = bOn; 
                            m_bAdaptiveCaustics = bOn; 
                        }
        BOOL            IsAdaptiveCaustics( void ) { return m_bAdaptiveCaustics; }
        void            SetCausticDepth( int nDepth ) { m_nMaximumCausticDepth = nDepth; }
        int             GetCausticDepth( void ) { return m_nMaximumCausticDepth; }
        void            SetCausticThreshold( FLT nThresh ) { m_nCausticThreshold = nThresh; }
        FLT             GetCausticThreshold( void ) { return m_nCausticThreshold; }

        void            SetRadiosity( BOOL bOn ) { m_bSimpleRadiosity = bOn; }
        BOOL            IsRadiosity( void ) { return m_bSimpleRadiosity; }

        void            SetTraceByColor( BOOL bOn ) { m_bTraceByColor = bOn; }
        BOOL            IsTraceByColor( void ) { return m_bTraceByColor; }

        void            SetFocalBlur( BOOL bOn ) { m_bFocalBlur = bOn; }
        BOOL            IsFocalBlur( void ) { return m_bFocalBlur; }
        void            SetFocalDepthOfField( FLT nDepth ) { m_nDepthOfField = nDepth; }
        FLT             GetFocalDepthOfField( void ) { return m_nDepthOfField; }
        void            SetFocalDisplacement( FLT nDisplace ) { m_nFocalDisplacement = nDisplace; }
        FLT             GetFocalDisplacement( void ) { return m_nFocalDisplacement; }

        void            SetAdaptiveFocalBlur( BOOL bOn )
                        {
                            if ( bOn )
                                m_bFocalBlur = bOn;
                            m_bAdaptiveFocalBlur = bOn;
                        }
        BOOL            IsAdaptiveFocalBlur( void ) { return m_bAdaptiveFocalBlur; }
        void            SetFocalThreshold( FLT nDepth ) { m_nAdaptiveFocalThreshold = nDepth; }
        FLT             GetFocalThreshold( void ) { return m_nAdaptiveFocalThreshold; }

        void            SetFractalTurbulence( BOOL bOn ) { m_bFractalTurbulence = bOn; }
        BOOL            IsFractalTurbulence( void ) { return m_bFractalTurbulence; }
        void            SetFractalSeed( FLT nSeed ) { m_nFractalSeed = nSeed; }
        FLT             GetFractalSeed( void ) { return m_nFractalSeed; }


};

#endif

