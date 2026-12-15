    #include "Globals.h"

#include "RaySettings.h"
#include "RenderBackend.h"
#include "SceneJson.h"
#include "Sampling.h"


#define SETTINGS_VERSION    ((DWORD)1)
CSettings::CSettings( int nWidth, int nHeight, int nColorDepth, LPCSTR strOutputFile )
{
    m_nImageWidth = nWidth;
    m_nImageHeight = nHeight;
    m_nColorDepth = nColorDepth;
    m_strImageFile = strOutputFile;
    m_bGammaCorrect = TRUE;
    m_nGammaCorrection = 1.0;
    m_bAdaptiveDepth = FALSE;
    m_nAdaptiveDepthThreshold = 0.01;
    m_nMaximumTraceDepth = 16;
    m_bAntialias = FALSE;
    m_bAdaptiveAntialiasing = FALSE;
    m_nAntialiasThreshold = 0.03;
    m_nMaximumAntialiasDepth = 4;
    m_bAtmosphericEffects = FALSE;
    m_bDistanceAttenuation = FALSE;
    m_nDistanceHazeHemidepth = 10.0;
    m_bCaustics = FALSE;
    m_bAdaptiveCaustics = FALSE;
    m_nMaximumCausticDepth = 15;
    m_nCausticThreshold = 0.01;
    m_bSimpleRadiosity = FALSE;
    m_bTraceByColor = FALSE;
    m_bFocalBlur = FALSE;
    m_nDepthOfField = 10.0;
    m_nFocalDisplacement = 2.63;
    m_bAdaptiveFocalBlur = FALSE;
    m_nAdaptiveFocalThreshold = 0.01;
    m_bFractalTurbulence = FALSE;
    m_nFractalSeed = 0.04;
    m_nIndirectBounces = 0;
    m_nIndirectSamples = 4;
    m_nIndirectDistance = 10.0;
    m_nIndirectStrength = 1.0;
    m_nIndirectMethod = INDIRECT_OBJECTS;
    m_nIndirectObjects = 8;
    m_nCausticPhotons = 0;
    m_nCausticBounces = 8;
    m_nCausticRadius = 0.05;
    m_nCausticStrength = 1.0;
    m_nLightPicks = 0;
    m_nDevice = RayDevice::DEVICE_CPU;
    m_bTextureFiltering = FALSE;
    m_bPasses = FALSE;
    m_nNoiseFrame = 0;
    m_nNoiseSample = 0;
    m_nIntegrator = INTEGRATOR_WHITTED;
    m_nPathBounces = 8;
    m_nPathRoulette = 3;
}


    // A WORD setting from minimum through 65535.
static BOOL GetWord( const IASLib::CJsonNode &oNode, const char *strKey, WORD &nValue, int nMinimum )
{
    int nRead = nValue;

    if ( ! RayJson::GetInt( oNode, strKey, nRead, nMinimum, 65535, FALSE ) )
        return FALSE;
    nValue = (WORD)nRead;
    return TRUE;
}

void CSettings::ToJson( IASLib::CObjectNode &oNode )
{
    CSettings oDefault;

    oNode.put( "imageWidth", (int)m_nImageWidth );
    oNode.put( "imageHeight", (int)m_nImageHeight );
    oNode.put( "imageFile", (const char *)m_strImageFile );
    oNode.put( "colorDepth", (int)m_nColorDepth );
    oNode.put( "maximumDepth", (int)m_nMaximumTraceDepth );
    RayJson::PutNumber( oNode, "depthThreshold", m_nAdaptiveDepthThreshold );
    if ( m_nIndirectBounces > 0 )
    {
        IASLib::CObjectNode *pIndirect = oNode.putObject( "indirect" );

        pIndirect->put( "method", ( m_nIndirectMethod == INDIRECT_HEMISPHERE ) ? "hemisphere" : "objects" );
        pIndirect->put( "bounces", m_nIndirectBounces );
        pIndirect->put( "samples", m_nIndirectSamples );
        if ( m_nIndirectMethod == INDIRECT_OBJECTS )
            pIndirect->put( "objects", m_nIndirectObjects );
        RayJson::PutNumber( *pIndirect, "distance", m_nIndirectDistance );
        RayJson::PutNumber( *pIndirect, "strength", m_nIndirectStrength );
    }
    if ( m_nCausticPhotons > 0 )
    {
        IASLib::CObjectNode *pCaustics = oNode.putObject( "caustics" );

        pCaustics->put( "photons", m_nCausticPhotons );
        pCaustics->put( "bounces", m_nCausticBounces );
        RayJson::PutNumber( *pCaustics, "radius", m_nCausticRadius );
        RayJson::PutNumber( *pCaustics, "strength", m_nCausticStrength );
    }
    if ( m_nLightPicks > 0 )
    {
        IASLib::CObjectNode *pLights = oNode.putObject( "lightSampling" );

        pLights->put( "method", "weighted" );
        pLights->put( "picks", m_nLightPicks );
    }
    if ( m_nDevice != RayDevice::DEVICE_CPU )
        oNode.put( "device", RayDevice::Name( m_nDevice ) );
    if ( m_bTextureFiltering )
        RayJson::PutBool( oNode, "textureFiltering", m_bTextureFiltering );
    if ( m_bPasses )
        RayJson::PutBool( oNode, "passes", m_bPasses );
    if ( m_nNoiseFrame != 0 )
        oNode.put( "noiseFrame", m_nNoiseFrame );
    if ( m_nNoiseSample != 0 )
        oNode.put( "noiseSample", m_nNoiseSample );
    if ( m_oAnimation.bOn )
        m_oAnimation.ToJson( *oNode.putObject( "animation" ) );
    if ( m_nIntegrator == INTEGRATOR_PATH )
    {
        IASLib::CObjectNode *pIntegrator = oNode.putObject( "integrator" );

        pIntegrator->put( "method", "path" );
        pIntegrator->put( "bounces", m_nPathBounces );
        pIntegrator->put( "roulette", m_nPathRoulette );
    }

    IASLib::CObjectNode *pReserved = new IASLib::CObjectNode;
    if ( m_bGammaCorrect != oDefault.m_bGammaCorrect ) RayJson::PutBool( *pReserved, "gammaCorrect", m_bGammaCorrect );
    if ( RayJson::Rounded( m_nGammaCorrection ) != RayJson::Rounded( oDefault.m_nGammaCorrection ) ) RayJson::PutNumber( *pReserved, "gammaCorrection", m_nGammaCorrection );
    if ( m_bAdaptiveDepth != oDefault.m_bAdaptiveDepth ) RayJson::PutBool( *pReserved, "adaptiveDepth", m_bAdaptiveDepth );
    if ( m_bAntialias != oDefault.m_bAntialias ) RayJson::PutBool( *pReserved, "antialias", m_bAntialias );
    if ( m_bAdaptiveAntialiasing != oDefault.m_bAdaptiveAntialiasing ) RayJson::PutBool( *pReserved, "adaptiveAntialiasing", m_bAdaptiveAntialiasing );
    if ( RayJson::Rounded( m_nAntialiasThreshold ) != RayJson::Rounded( oDefault.m_nAntialiasThreshold ) ) RayJson::PutNumber( *pReserved, "antialiasThreshold", m_nAntialiasThreshold );
    if ( m_nMaximumAntialiasDepth != oDefault.m_nMaximumAntialiasDepth ) pReserved->put( "maximumAntialiasDepth", (int)m_nMaximumAntialiasDepth );
    if ( m_bAtmosphericEffects != oDefault.m_bAtmosphericEffects ) RayJson::PutBool( *pReserved, "atmosphericEffects", m_bAtmosphericEffects );
    if ( m_bDistanceAttenuation != oDefault.m_bDistanceAttenuation ) RayJson::PutBool( *pReserved, "distanceAttenuation", m_bDistanceAttenuation );
    if ( RayJson::Rounded( m_nDistanceHazeHemidepth ) != RayJson::Rounded( oDefault.m_nDistanceHazeHemidepth ) ) RayJson::PutNumber( *pReserved, "distanceHazeHemidepth", m_nDistanceHazeHemidepth );
    if ( m_bCaustics != oDefault.m_bCaustics ) RayJson::PutBool( *pReserved, "caustics", m_bCaustics );
    if ( m_bAdaptiveCaustics != oDefault.m_bAdaptiveCaustics ) RayJson::PutBool( *pReserved, "adaptiveCaustics", m_bAdaptiveCaustics );
    if ( m_nMaximumCausticDepth != oDefault.m_nMaximumCausticDepth ) pReserved->put( "maximumCausticDepth", (int)m_nMaximumCausticDepth );
    if ( RayJson::Rounded( m_nCausticThreshold ) != RayJson::Rounded( oDefault.m_nCausticThreshold ) ) RayJson::PutNumber( *pReserved, "causticThreshold", m_nCausticThreshold );
    if ( m_bSimpleRadiosity != oDefault.m_bSimpleRadiosity ) RayJson::PutBool( *pReserved, "simpleRadiosity", m_bSimpleRadiosity );
    if ( m_bTraceByColor != oDefault.m_bTraceByColor ) RayJson::PutBool( *pReserved, "traceByColor", m_bTraceByColor );
    if ( m_bFocalBlur != oDefault.m_bFocalBlur ) RayJson::PutBool( *pReserved, "focalBlur", m_bFocalBlur );
    if ( RayJson::Rounded( m_nDepthOfField ) != RayJson::Rounded( oDefault.m_nDepthOfField ) ) RayJson::PutNumber( *pReserved, "depthOfField", m_nDepthOfField );
    if ( RayJson::Rounded( m_nFocalDisplacement ) != RayJson::Rounded( oDefault.m_nFocalDisplacement ) ) RayJson::PutNumber( *pReserved, "focalDisplacement", m_nFocalDisplacement );
    if ( m_bAdaptiveFocalBlur != oDefault.m_bAdaptiveFocalBlur ) RayJson::PutBool( *pReserved, "adaptiveFocalBlur", m_bAdaptiveFocalBlur );
    if ( RayJson::Rounded( m_nAdaptiveFocalThreshold ) != RayJson::Rounded( oDefault.m_nAdaptiveFocalThreshold ) ) RayJson::PutNumber( *pReserved, "adaptiveFocalThreshold", m_nAdaptiveFocalThreshold );
    if ( m_bFractalTurbulence != oDefault.m_bFractalTurbulence ) RayJson::PutBool( *pReserved, "fractalTurbulence", m_bFractalTurbulence );
    if ( RayJson::Rounded( m_nFractalSeed ) != RayJson::Rounded( oDefault.m_nFractalSeed ) ) RayJson::PutNumber( *pReserved, "fractalSeed", m_nFractalSeed );
    if ( pReserved->size() )
        oNode.set( "reserved1997", pReserved );
    else
        delete pReserved;
}

BOOL CSettings::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "imageWidth", "imageHeight", "imageFile", "colorDepth", "maximumDepth",
                                              "depthThreshold", "indirect", "caustics", "lightSampling", "device", "textureFiltering", "passes", "noiseFrame", "noiseSample", "animation", "integrator", "reserved1997", NULL };
    static const char *const astrLightSampling[] = { "method", "picks", NULL };
    static const char *const astrIndirect[] = { "method", "bounces", "samples", "objects", "distance", "strength", NULL };
    static const char *const astrReserved[] = { "gammaCorrect", "gammaCorrection", "adaptiveDepth", "antialias", "adaptiveAntialiasing", "antialiasThreshold", "maximumAntialiasDepth", "atmosphericEffects", "distanceAttenuation", "distanceHazeHemidepth", "caustics", "adaptiveCaustics", "maximumCausticDepth", "causticThreshold", "simpleRadiosity", "traceByColor", "focalBlur", "depthOfField", "focalDisplacement", "adaptiveFocalBlur", "adaptiveFocalThreshold", "fractalTurbulence", "fractalSeed", NULL };
    std::string strImageFile = (const char *)m_strImageFile;

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! GetWord( oNode, "imageWidth", m_nImageWidth, 1 ) ||
         ! GetWord( oNode, "imageHeight", m_nImageHeight, 1 ) ||
         ! RayJson::GetString( oNode, "imageFile", strImageFile, FALSE ) ||
         ! GetWord( oNode, "colorDepth", m_nColorDepth, 1 ) ||
         ! GetWord( oNode, "maximumDepth", m_nMaximumTraceDepth, 0 ) ||
         ! RayJson::GetNumber( oNode, "depthThreshold", m_nAdaptiveDepthThreshold, FALSE ) )
        return FALSE;
    m_strImageFile = strImageFile.c_str();

    const IASLib::CJsonNode *pIndirect = oNode.get( "indirect" );

    if ( pIndirect )
    {
        RayJson::CWhere oWhere( "indirect" );

        std::string strMethod = "objects";

        if ( ! pIndirect->isObject() )
            return RayJson::Fail( "must be an object" );
        m_nIndirectObjects = 8;
        if ( ! RayJson::OnlyFields( *pIndirect, astrIndirect ) ||
             ! RayJson::GetString( *pIndirect, "method", strMethod, FALSE ) ||
             ! RayJson::GetInt( *pIndirect, "objects", m_nIndirectObjects, 1, MAXIMUM_INDIRECT_OBJECTS, FALSE ) ||
             ! RayJson::GetInt( *pIndirect, "bounces", m_nIndirectBounces, 0, MAXIMUM_INDIRECT_BOUNCES, TRUE ) ||
             ! RayJson::GetInt( *pIndirect, "samples", m_nIndirectSamples, 1, MAXIMUM_INDIRECT_SAMPLES, FALSE ) ||
             ! RayJson::GetNumber( *pIndirect, "distance", m_nIndirectDistance, FALSE ) ||
             ! RayJson::GetNumber( *pIndirect, "strength", m_nIndirectStrength, FALSE ) )
            return FALSE;
        if ( strMethod == "objects" )
            m_nIndirectMethod = INDIRECT_OBJECTS;
        else if ( strMethod == "hemisphere" )
            m_nIndirectMethod = INDIRECT_HEMISPHERE;
        else
            return RayJson::Fail( "unknown method \"" + strMethod + "\" (objects or hemisphere)" );
        if ( m_nIndirectMethod == INDIRECT_HEMISPHERE && pIndirect->get( "objects" ) )
            return RayJson::Fail( "objects is only for the objects method" );
        if ( ! ( m_nIndirectDistance > 0.0 ) || m_nIndirectDistance > RAY_FAR_AWAY )
            return RayJson::Fail( "distance must be more than 0 and at most 1000000" );
        if ( ! ( m_nIndirectStrength >= 0.0 ) || m_nIndirectStrength > 100.0 )
            return RayJson::Fail( "strength must be from 0 to 100" );
    }
    else
    {
        CSettings oDefault;

        SetIndirect( oDefault.m_nIndirectBounces, oDefault.m_nIndirectSamples, oDefault.m_nIndirectDistance,
                     oDefault.m_nIndirectStrength );
        SetIndirectMethod( oDefault.m_nIndirectMethod, oDefault.m_nIndirectObjects );
    }

    const IASLib::CJsonNode *pCaustics = oNode.get( "caustics" );
    CSettings                oPlain;

    SetCaustics( oPlain.m_nCausticPhotons, oPlain.m_nCausticBounces, oPlain.m_nCausticRadius, oPlain.m_nCausticStrength );
    if ( pCaustics )
    {
        static const char *const astrCaustics[] = { "photons", "bounces", "radius", "strength", NULL };
        RayJson::CWhere          oWhere( "caustics" );

        if ( ! pCaustics->isObject() )
            return RayJson::Fail( "must be an object" );
        if ( ! RayJson::OnlyFields( *pCaustics, astrCaustics ) ||
             ! RayJson::GetInt( *pCaustics, "photons", m_nCausticPhotons, 0, 100000000, TRUE ) ||
             ! RayJson::GetInt( *pCaustics, "bounces", m_nCausticBounces, 1, 64, FALSE ) ||
             ! RayJson::GetNumber( *pCaustics, "radius", m_nCausticRadius, FALSE ) ||
             ! RayJson::GetNumber( *pCaustics, "strength", m_nCausticStrength, FALSE ) )
            return FALSE;
        if ( ! ( m_nCausticRadius > 0.0 ) || m_nCausticRadius > 1e6 )
            return RayJson::Fail( "radius must be more than 0 and at most 1000000" );
        if ( ! ( m_nCausticStrength >= 0.0 ) || m_nCausticStrength > 100.0 )
            return RayJson::Fail( "strength must be from 0 to 100" );
    }

    m_bTextureFiltering = FALSE;
    if ( ! RayJson::GetBool( oNode, "textureFiltering", m_bTextureFiltering, FALSE ) )
        return FALSE;
    m_bPasses = FALSE;
    if ( ! RayJson::GetBool( oNode, "passes", m_bPasses, FALSE ) )
        return FALSE;
    m_nNoiseFrame = 0;
    m_nNoiseSample = 0;
    if ( ! RayJson::GetInt( oNode, "noiseFrame", m_nNoiseFrame, 0, 2147483647, FALSE ) ||
         ! RayJson::GetInt( oNode, "noiseSample", m_nNoiseSample, 0, 2147483647, FALSE ) )
        return FALSE;

    const IASLib::CJsonNode *pAnimation = oNode.get( "animation" );

    m_oAnimation = RayKeys::SAnimation();
    if ( pAnimation )
    {
        RayJson::CWhere oWhere( "animation" );

        if ( ! m_oAnimation.FromJson( *pAnimation ) )
            return FALSE;
    }

    const IASLib::CJsonNode *pIntegrator = oNode.get( "integrator" );

    SetIntegrator( INTEGRATOR_WHITTED, 8, 3 );
    if ( pIntegrator && ! IntegratorFromJson( *pIntegrator ) )
        return FALSE;

    const IASLib::CJsonNode *pLights = oNode.get( "lightSampling" );

    m_nLightPicks = 0;
    if ( pLights )
    {
        RayJson::CWhere oWhere( "lightSampling" );
        std::string     strMethod = "all";
        int             nPicks = 2;

        if ( ! pLights->isObject() )
            return RayJson::Fail( "must be an object" );
        if ( ! RayJson::OnlyFields( *pLights, astrLightSampling ) ||
             ! RayJson::GetString( *pLights, "method", strMethod, TRUE ) ||
             ! RayJson::GetInt( *pLights, "picks", nPicks, 1, MAXIMUM_LIGHT_PICKS, FALSE ) )
            return FALSE;
        if ( strMethod == "weighted" )
            m_nLightPicks = nPicks;
        else if ( strMethod == "all" )
        {
            if ( pLights->get( "picks" ) )
                return RayJson::Fail( "picks is only for the weighted method" );
        }
        else
            return RayJson::Fail( "unknown method \"" + strMethod + "\" (all or weighted)" );
    }

    std::string strDevice = "cpu";

    m_nDevice = RayDevice::DEVICE_CPU;
    if ( ! RayJson::GetString( oNode, "device", strDevice, FALSE ) )
        return FALSE;
    if ( ! RayDevice::Parse( strDevice.c_str(), m_nDevice ) )
    {
        RayJson::CWhere oWhere( "device" );

        return RayJson::Fail( "unknown device \"" + strDevice + "\" (cpu, cuda or auto)" );
    }

    const IASLib::CJsonNode *pReserved = oNode.get( "reserved1997" );

    if ( pReserved == NULL )
        return TRUE;

    RayJson::CWhere oWhere( "reserved1997" );

    return RayJson::OnlyFields( *pReserved, astrReserved ) &&
         RayJson::GetBool( *pReserved, "gammaCorrect", m_bGammaCorrect, FALSE ) &&
         RayJson::GetNumber( *pReserved, "gammaCorrection", m_nGammaCorrection, FALSE ) &&
         RayJson::GetBool( *pReserved, "adaptiveDepth", m_bAdaptiveDepth, FALSE ) &&
         RayJson::GetBool( *pReserved, "antialias", m_bAntialias, FALSE ) &&
         RayJson::GetBool( *pReserved, "adaptiveAntialiasing", m_bAdaptiveAntialiasing, FALSE ) &&
         RayJson::GetNumber( *pReserved, "antialiasThreshold", m_nAntialiasThreshold, FALSE ) &&
         GetWord( *pReserved, "maximumAntialiasDepth", m_nMaximumAntialiasDepth, 0 ) &&
         RayJson::GetBool( *pReserved, "atmosphericEffects", m_bAtmosphericEffects, FALSE ) &&
         RayJson::GetBool( *pReserved, "distanceAttenuation", m_bDistanceAttenuation, FALSE ) &&
         RayJson::GetNumber( *pReserved, "distanceHazeHemidepth", m_nDistanceHazeHemidepth, FALSE ) &&
         RayJson::GetBool( *pReserved, "caustics", m_bCaustics, FALSE ) &&
         RayJson::GetBool( *pReserved, "adaptiveCaustics", m_bAdaptiveCaustics, FALSE ) &&
         GetWord( *pReserved, "maximumCausticDepth", m_nMaximumCausticDepth, 0 ) &&
         RayJson::GetNumber( *pReserved, "causticThreshold", m_nCausticThreshold, FALSE ) &&
         RayJson::GetBool( *pReserved, "simpleRadiosity", m_bSimpleRadiosity, FALSE ) &&
         RayJson::GetBool( *pReserved, "traceByColor", m_bTraceByColor, FALSE ) &&
         RayJson::GetBool( *pReserved, "focalBlur", m_bFocalBlur, FALSE ) &&
         RayJson::GetNumber( *pReserved, "depthOfField", m_nDepthOfField, FALSE ) &&
         RayJson::GetNumber( *pReserved, "focalDisplacement", m_nFocalDisplacement, FALSE ) &&
         RayJson::GetBool( *pReserved, "adaptiveFocalBlur", m_bAdaptiveFocalBlur, FALSE ) &&
         RayJson::GetNumber( *pReserved, "adaptiveFocalThreshold", m_nAdaptiveFocalThreshold, FALSE ) &&
         RayJson::GetBool( *pReserved, "fractalTurbulence", m_bFractalTurbulence, FALSE ) &&
         RayJson::GetNumber( *pReserved, "fractalSeed", m_nFractalSeed, FALSE );
}

BOOL CSettings::IntegratorFromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrIntegrator[] = { "method", "bounces", "roulette", NULL };
    RayJson::CWhere          oWhere( "integrator" );
    std::string              strMethod = "whitted";
    int                      nBounces = 8;
    int                      nRoulette = 3;

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object" );
    if ( ! RayJson::OnlyFields( oNode, astrIntegrator ) ||
         ! RayJson::GetString( oNode, "method", strMethod, TRUE ) ||
         ! RayJson::GetInt( oNode, "bounces", nBounces, 0, MAXIMUM_PATH_BOUNCES, FALSE ) ||
         ! RayJson::GetInt( oNode, "roulette", nRoulette, 0, MAXIMUM_PATH_BOUNCES, FALSE ) )
        return FALSE;
    if ( strMethod == "path" )
        SetIntegrator( INTEGRATOR_PATH, nBounces, nRoulette );
    else if ( strMethod == "whitted" )
    {
        if ( oNode.get( "bounces" ) || oNode.get( "roulette" ) )
            return RayJson::Fail( "bounces and roulette are only for the path method" );
        SetIntegrator( INTEGRATOR_WHITTED, 8, 3 );
    }
    else
        return RayJson::Fail( "unknown method \"" + strMethod + "\" (whitted or path)" );
    return TRUE;
}

uint64_t CSettings::NoiseKey( void ) const
{
    if ( m_nNoiseFrame == 0 && m_nNoiseSample == 0 )
        return 0;

    uint64_t nKey = RaySampling::Mix( RaySampling::Mix( 0x4E4F495345ULL ^ ( (uint64_t)(uint32_t)m_nNoiseFrame << 20 ) ) ^
                                      (uint64_t)(uint32_t)m_nNoiseSample );

    return ( nKey == 0 ) ? 1 : nKey;
}
