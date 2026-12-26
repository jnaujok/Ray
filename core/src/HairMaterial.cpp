#include "Globals.h"

#include "Vector.h"
#include "HairMaterial.h"
#include "SharedHair.h"
#include "SharedMaterials.h"
#include "Curves.h"
#include "Scene.h"
#include "Sampling.h"
#include "SceneJson.h"
#include "SceneSnapshot.h"

#include <string>

IMPLEMENT_MATERIAL( CHairMaterial, Hair Material, "hair" );

CHairMaterial::CHairMaterial( void ) :
m_oColor( 0.35, 0.2, 0.1 ),
m_oHighlight( 0.3, 0.3, 0.3 )
{
    m_nModel = MODEL_CHIANG;
    m_bColor = FALSE;
    m_nMelanin.SetRange( 0.0, 100.0 );
    m_nPheomelanin.SetRange( 0.0, 100.0 );
    m_nRoughness.SetRange( 0.01, 1.0 );
    m_nRoughnessAround.SetRange( 0.01, 1.0 );
    m_nMelanin = 1.3;
    m_nPheomelanin = 0.0;
    m_nRoughness = 0.3;
    m_nRoughnessAround = 0.3;
    m_nTilt = 2.0;
    m_nIOR = 1.55;
    m_nShininess = 40.0;
}

void CHairMaterial::Frame( CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect, SFrame &oFrame )
{
    CVector     oOut( oViewIncident.GetX() - oIntersect.GetX(), oViewIncident.GetY() - oIntersect.GetY(),
                      oViewIncident.GetZ() - oIntersect.GetZ() );
    CVector     oAlong;
    CVector     oCenter;
    FLT         nRadius = 0.0;
    CCurves    *pCurves = dynamic_cast<CCurves *>( pIntersect );
    BOOL        bStrand = ( pCurves && pCurves->AxisAt( oIntersect, oAlong, oCenter, nRadius ) ) ? TRUE : FALSE;

    oOut.Normalize();
    if ( ! bStrand )
    {
            // Not a strand: the surface is taken to be combed hair lying
            // along it, turned toward the scene's up where it can be.
        CVector oUp( oNormal );
        CVector oAxis( 0.0, 1.0, 0.0 );

        oUp.Normalize();
        if ( ABS( oUp.GetY() ) > 0.9 )
            oAxis = CVector( 1.0, 0.0, 0.0 );

        CVector oOff( oUp * oAxis.Dot( oUp ) );

        oAlong = oAxis - oOff;
    }
    oAlong.Normalize();

        // Toward the viewer, square to the hair.
    CVector oLean( oAlong * oOut.Dot( oAlong ) );
    CVector oToward( oOut - oLean );

    if ( ! ( oToward.Magnitude() > 1e-9 ) )
    {
            // Seen end on: any direction square to the hair.
        CVector oAny( ( ABS( oAlong.GetX() ) < 0.9 ) ? 1.0 : 0.0, ( ABS( oAlong.GetX() ) < 0.9 ) ? 0.0 : 1.0, 0.0 );
        CVector oAnyLean( oAlong * oAny.Dot( oAlong ) );

        oToward = oAny - oAnyLean;
    }
    oToward.Normalize();

    CVector oAcross( oToward.Cross( oAlong ) );

    oAcross.Normalize();
    oFrame.nH = 0.0;
    if ( bStrand && nRadius > 0.0 )
    {
        CVector oFromAxis( oIntersect - oCenter );

        oFrame.nH = oFromAxis.Dot( oAcross ) / nRadius;
    }
    else
    {
            // Where across a hair of the combed surface the ray fell: any
            // place, the same one for both of a shading's questions.
        FLT nU;
        FLT nV;

        oViewIncident.SamplePoint( (uint64_t)RaySampling::PURPOSE_HAIR + 2, nU, nV );
        (void)nV;
        oFrame.nH = ( 2.0 * nU ) - 1.0;
    }
    oFrame.nH = ( oFrame.nH < -1.0 ) ? -1.0 : ( oFrame.nH > 1.0 ) ? 1.0 : oFrame.nH;
    oFrame.anAlong[ 0 ] = oAlong.GetX();
    oFrame.anAlong[ 1 ] = oAlong.GetY();
    oFrame.anAlong[ 2 ] = oAlong.GetZ();
    oFrame.anAcross[ 0 ] = oAcross.GetX();
    oFrame.anAcross[ 1 ] = oAcross.GetY();
    oFrame.anAcross[ 2 ] = oAcross.GetZ();
    oFrame.anToward[ 0 ] = oToward.GetX();
    oFrame.anToward[ 1 ] = oToward.GetY();
    oFrame.anToward[ 2 ] = oToward.GetZ();
    oFrame.anOut[ 0 ] = oOut.Dot( oAlong );
    oFrame.anOut[ 1 ] = oOut.Dot( oAcross );
    oFrame.anOut[ 2 ] = oOut.Dot( oToward );
}

void CHairMaterial::Absorption( CMapPoint &oAt, CVector &oIntersect, CObjects *pIntersect, FLT nBetaN, FLT anSigmaA[ 3 ] )
{
    if ( m_bColor || m_pTexture )
    {
        CColor  oColor( ColorAt( m_oColor, oIntersect, pIntersect ) );
        FLT     anColor[ 3 ] = { oColor.GetR(), oColor.GetG(), oColor.GetB() };

        RayShared::HairAbsorptionForColor<FLT>( anColor, nBetaN, anSigmaA );
        return;
    }
    RayShared::HairAbsorptionForMelanin<FLT>( m_nMelanin.At( oAt ), m_nPheomelanin.At( oAt ), anSigmaA );
}

CColor CHairMaterial::AlbedoAt( CVector &oPoint, CObjects *pObject )
{
    if ( m_bColor || m_pTexture )
        return ColorAt( m_oColor, oPoint, pObject );

        // The color a thick head of hair with this pigment has.
    CMapPoint   oAt( oPoint, pObject );
    FLT         anSigmaA[ 3 ];
    FLT         anColor[ 3 ];

    RayShared::HairAbsorptionForMelanin<FLT>( m_nMelanin.At( oAt ), m_nPheomelanin.At( oAt ), anSigmaA );
    RayShared::HairColorForAbsorption<FLT>( anSigmaA, m_nRoughnessAround.At( oAt ), anColor );
    return CColor( anColor[ 0 ], anColor[ 1 ], anColor[ 2 ] );
}

void CHairMaterial::Lit( const SFrame &oFrame, const FLT anIn[ 3 ], CVector &oIntersect, CObjects *pIntersect, FLT anLit[ 3 ] )
{
    CMapPoint   oAt( oIntersect, pIntersect );

    if ( m_nModel == MODEL_KAJIYA_KAY )
    {
            // A matte strand: as bright as the sine of the light's angle
            // to the hair, the same all round it, and the highlight where
            // the light and the viewer mirror each other along it. The
            // matte part sends out, in all, its color's share of the light.
        CColor  oColor( AlbedoAt( oIntersect, pIntersect ) );
        CColor  oHighlight( m_oHighlight.At( oAt ) );
        FLT     nSinIn = SQRT( (std::max)( (FLT)0.0, (FLT)( 1.0 - ( anIn[ 0 ] * anIn[ 0 ] ) ) ) );
        FLT     nSinOut = SQRT( (std::max)( (FLT)0.0, (FLT)( 1.0 - ( oFrame.anOut[ 0 ] * oFrame.anOut[ 0 ] ) ) ) );
        FLT     nMirror = ( nSinIn * nSinOut ) - ( anIn[ 0 ] * oFrame.anOut[ 0 ] );
        FLT     nGlint = ( nMirror > 0.0 ) ? pow( nMirror, m_nShininess ) * nSinIn : 0.0;

        anLit[ 0 ] = ( oColor.GetR() * nSinIn / PI ) + ( oHighlight.GetR() * nGlint );
        anLit[ 1 ] = ( oColor.GetG() * nSinIn / PI ) + ( oHighlight.GetG() * nGlint );
        anLit[ 2 ] = ( oColor.GetB() * nSinIn / PI ) + ( oHighlight.GetB() * nGlint );
        return;
    }

    FLT                     nBetaN = m_nRoughnessAround.At( oAt );
    FLT                     anSigmaA[ 3 ];
    RayShared::THair<FLT>   oHair;

    Absorption( oAt, oIntersect, pIntersect, nBetaN, anSigmaA );
    RayShared::HairSetup<FLT>( oHair, oFrame.nH, m_nIOR, anSigmaA, m_nRoughness.At( oAt ), nBetaN, m_nTilt );
    RayShared::HairScatter<FLT>( oHair, oFrame.anOut, anIn, anLit );
        // A light's color is what it adds to a matte white surface facing
        // it: pi times the scattering function and the cosine.
    for ( int c = 0; c < 3; c++ )
        anLit[ c ] *= PI;
}

CColor CHairMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor  oBlack( 0, 0, 0 );

    (void)oScene;
    if ( oLight == oBlack )
        return oBlack;

    SFrame  oFrame;
    CVector oIn( oToLight );
    FLT     anLit[ 3 ];

    Frame( oViewIncident, oIntersect, oNormal, pIntersect, oFrame );
    oIn.Normalize();

    CVector oAlong( oFrame.anAlong[ 0 ], oFrame.anAlong[ 1 ], oFrame.anAlong[ 2 ] );
    CVector oAcross( oFrame.anAcross[ 0 ], oFrame.anAcross[ 1 ], oFrame.anAcross[ 2 ] );
    CVector oToward( oFrame.anToward[ 0 ], oFrame.anToward[ 1 ], oFrame.anToward[ 2 ] );
    FLT     anIn[ 3 ] = { oIn.Dot( oAlong ), oIn.Dot( oAcross ), oIn.Dot( oToward ) };

    Lit( oFrame, anIn, oIntersect, pIntersect, anLit );
    return CColor( oLight.GetR() * anLit[ 0 ], oLight.GetG() * anLit[ 1 ], oLight.GetB() * anLit[ 2 ] );
}

CColor CHairMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
        // Everything but the lights: one ray, sent where this hair would
        // scatter light from, brings back what is there (the sky, a
        // glowing thing, another hair's light), weighed by how much of it
        // the hair sends on to the viewer over the chance of the direction.
    CColor      oBlack( 0, 0, 0 );
    CSettings  &oSettings = oScene.GetSettings();
    int         nBounce = oViewIncident.GetBounce();
    BOOL        bPath = oSettings.IsPathTracing();

    if ( bPath && nBounce >= oSettings.GetPathBounces() )
        return oBlack;

    SFrame      oFrame;
    FLT         anU[ 4 ];
    FLT         anIn[ 3 ];
    FLT         anWeight[ 3 ];
    FLT         nChance;
    CColor      oLit( 0, 0, 0 );

    Frame( oViewIncident, oIntersect, oNormal, pIntersect, oFrame );

    CVector     oAlong( oFrame.anAlong[ 0 ], oFrame.anAlong[ 1 ], oFrame.anAlong[ 2 ] );
    CVector     oAcross( oFrame.anAcross[ 0 ], oFrame.anAcross[ 1 ], oFrame.anAcross[ 2 ] );
    CVector     oToward( oFrame.anToward[ 0 ], oFrame.anToward[ 1 ], oFrame.anToward[ 2 ] );

    RayShared::THair<FLT>   oHair;

    if ( m_nModel == MODEL_CHIANG )
    {
        CMapPoint   oAt( oIntersect, pIntersect );
        FLT         nBetaN = m_nRoughnessAround.At( oAt );
        FLT         anSigmaA[ 3 ];

        Absorption( oAt, oIntersect, pIntersect, nBetaN, anSigmaA );
        RayShared::HairSetup<FLT>( oHair, oFrame.nH, m_nIOR, anSigmaA, m_nRoughness.At( oAt ), nBetaN, m_nTilt );
    }

        // An image of the surroundings is often lit by a small, very bright
        // sun, which the hair's own ray hardly ever finds. So a second ray
        // is aimed at the image's light, the brighter the likelier. Where
        // both could find the same light each counts for its share (the
        // power heuristic, Veach 1995), so none is counted twice. In haze
        // or smoke only the hair's own ray looks.
    const CEnvironment *pSky = oScene.HasAtmosphere() ? NULL : oScene.GetEnvironment();
    CVector             oToSky;
    FLT                 nAimed = 0.0;
    FLT                 nSkyU;
    FLT                 nSkyV;

    if ( pSky )
    {
        oViewIncident.SamplePoint( (uint64_t)RaySampling::PURPOSE_HAIR + 3, nSkyU, nSkyV );
        if ( pSky->AimLight( nSkyU, nSkyV, oToSky, nAimed ) )
        {
            FLT anToSky[ 3 ] = { oToSky.Dot( oAlong ), oToSky.Dot( oAcross ), oToSky.Dot( oToward ) };
            FLT anLit[ 3 ];
            FLT nOwn = 1.0 / ( 4.0 * PI );

            if ( m_nModel == MODEL_CHIANG )
            {
                RayShared::HairScatter<FLT>( oHair, oFrame.anOut, anToSky, anLit );
                nOwn = RayShared::HairChance<FLT>( oHair, oFrame.anOut, anToSky );
            }
            else
            {
                Lit( oFrame, anToSky, oIntersect, pIntersect, anLit );
                for ( int c = 0; c < 3; c++ )
                    anLit[ c ] /= PI;
            }
            if ( anLit[ 0 ] > 0.0 || anLit[ 1 ] > 0.0 || anLit[ 2 ] > 0.0 )
            {
                CVector oFar( oToSky * RAY_FAR_AWAY );
                CRay    oSkyRay;

                oSkyRay.CreateRay( oFar, oIntersect, 1.0, -1, -1 );
                oScene.CountRay( CRayCounts::SHADOW_SKY );
                if ( ! oScene.Intersect( oSkyRay, pIntersect ) )
                {
                    CColor  oSky( pSky->ColorIn( oToSky ) );
                    FLT     nShare = nAimed / ( ( nAimed * nAimed ) + ( nOwn * nOwn ) );    // the heuristic over nAimed

                    oLit = CColor( oSky.GetR() * anLit[ 0 ] * nShare, oSky.GetG() * anLit[ 1 ] * nShare, oSky.GetB() * anLit[ 2 ] * nShare );
                }
            }
        }
    }

    oViewIncident.SamplePoint( (uint64_t)RaySampling::PURPOSE_HAIR, anU[ 0 ], anU[ 1 ] );
    oViewIncident.SamplePoint( (uint64_t)RaySampling::PURPOSE_HAIR + 1, anU[ 2 ], anU[ 3 ] );

    if ( m_nModel == MODEL_KAJIYA_KAY )
    {
            // Any direction, each as likely as the next.
        FLT nZ = 1.0 - ( 2.0 * anU[ 0 ] );
        FLT nR = SQRT( (std::max)( (FLT)0.0, (FLT)( 1.0 - ( nZ * nZ ) ) ) );

        anIn[ 0 ] = nZ;
        anIn[ 1 ] = nR * cos( 2.0 * PI * anU[ 1 ] );
        anIn[ 2 ] = nR * sin( 2.0 * PI * anU[ 1 ] );
        Lit( oFrame, anIn, oIntersect, pIntersect, anWeight );
        for ( int c = 0; c < 3; c++ )
            anWeight[ c ] *= 4.0;
        nChance = 1.0 / ( 4.0 * PI );
    }
    else
    {
        RayShared::HairSample<FLT>( oHair, oFrame.anOut, anU, anIn );
        nChance = RayShared::HairChance<FLT>( oHair, oFrame.anOut, anIn );
        if ( ! ( nChance > 0.0 ) )
            return oLit;
        RayShared::HairScatter<FLT>( oHair, oFrame.anOut, anIn, anWeight );
        for ( int c = 0; c < 3; c++ )
            anWeight[ c ] /= nChance;
    }

    FLT nMost = (std::max)( anWeight[ 0 ], (std::max)( anWeight[ 1 ], anWeight[ 2 ] ) );

    if ( ! ( nMost > 0.0 ) )
        return oLit;

        // Russian roulette, as the path integrator plays it at a matte
        // surface: past its first bounces a path goes on with the chance
        // of its brightest share, and counts for more when it does.
    if ( bPath && nBounce >= oSettings.GetPathRoulette() )
    {
        FLT nGoOn = RayShared::RouletteChance<FLT>( nMost );
        FLT nU;
        FLT nV;

        oViewIncident.SamplePoint( (uint64_t)RaySampling::PURPOSE_ROULETTE, nU, nV );
        (void)nV;
        if ( nU >= nGoOn )
            return oLit;
        for ( int c = 0; c < 3; c++ )
            anWeight[ c ] /= nGoOn;
    }

    CVector oPartAlong( oAlong * anIn[ 0 ] );
    CVector oPartAcross( oAcross * anIn[ 1 ] );
    CVector oPartToward( oToward * anIn[ 2 ] );
    CVector oSquare( oPartAcross + oPartToward );
    CVector oDirection( oPartAlong + oSquare );
    CRay    oOn;
    CColor  oIncoming( 0, 0, 0 );

    oOn.CreateRay( oDirection, oIntersect, oViewIncident.GetInfluence() * ( ( nMost < 1.0 ) ? nMost : 1.0 ), oViewIncident.GetPixelX(),
                   oViewIncident.GetPixelY() );
    oOn.InheritSample( oViewIncident, (uint64_t)RaySampling::PURPOSE_HAIR );
    oOn.SetT( 1e100 );
    oOn.SetDepth( oViewIncident.GetDepth() );
        // It counts as a bounce of its path, but what it meets is new to
        // it: no light or glow has lit this hair from there.
    oOn.SetPathDiffuse( nBounce + 1 );
    oOn.EndPathDiffuse();
    if ( ! oScene.TraceRay( oOn, oIncoming, pIntersect, CRayCounts::INDIRECT ) && nAimed > 0.0 )
    {
            // It got out to the sky, which the aimed ray looks at too: its share.
        FLT nAlso = pSky->AimChance( oDirection );
        FLT nShare = ( nChance * nChance ) / ( ( nChance * nChance ) + ( nAlso * nAlso ) );

        for ( int c = 0; c < 3; c++ )
            anWeight[ c ] *= nShare;
    }
    return CColor( oLit.GetR() + ( oIncoming.GetR() * anWeight[ 0 ] ), oLit.GetG() + ( oIncoming.GetG() * anWeight[ 1 ] ),
                   oLit.GetB() + ( oIncoming.GetB() * anWeight[ 2 ] ) );
}

    // Hair for a backend (1.8): its model, its pigment (a color or its
    // melanin), its roughness, the scales' tilt and the highlight.
BOOL CHairMaterial::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
{
    if ( ! SnapshotColor( oSnapshot, m_oColor, oMaterial ) ||
         ! m_nMelanin.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_HAIR_MELANIN ] ) ||
         ! m_nPheomelanin.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_HAIR_PHEOMELANIN ] ) ||
         ! m_nRoughness.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_HAIR_ROUGHNESS ] ) ||
         ! m_nRoughnessAround.Snapshot( oSnapshot, oMaterial.aoScalars[ RaySnapshot::SCALAR_HAIR_AROUND ] ) )
        return FALSE;

        // The highlight's color is its own map's (the material's texture
        // stands in for the hair's color only).
    RaySnapshot::SColorSetting &oHighlight = oMaterial.aoColors[ 0 ];
    CColor                      oShine( m_oHighlight.Get() );

    oHighlight.anColor[ 0 ] = (double)oShine.GetR();
    oHighlight.anColor[ 1 ] = (double)oShine.GetG();
    oHighlight.anColor[ 2 ] = (double)oShine.GetB();
    oHighlight.nTexture = -1;
    if ( m_oHighlight.GetTexture() )
    {
        oHighlight.nTexture = oSnapshot.AddTexture( m_oHighlight.GetTexture() );
        oHighlight.nScale = (double)m_oHighlight.GetScale();
        oHighlight.nOffset = (double)m_oHighlight.GetOffset();
        if ( oHighlight.nTexture < 0 )
            return FALSE;
    }

    CColor oColor( m_oColor.Get() );

    oMaterial.nKind = RaySnapshot::MATERIAL_HAIR;
    oMaterial.anColor[ 0 ] = (double)oColor.GetR();
    oMaterial.anColor[ 1 ] = (double)oColor.GetG();
    oMaterial.anColor[ 2 ] = (double)oColor.GetB();
    oMaterial.anSettings[ RaySnapshot::HAIR_MODEL ] = ( m_nModel == MODEL_KAJIYA_KAY ) ? 1.0 : 0.0;
    oMaterial.anSettings[ RaySnapshot::HAIR_COLORED ] = ( m_bColor || m_pTexture ) ? 1.0 : 0.0;
    oMaterial.anSettings[ RaySnapshot::HAIR_TILT ] = (double)m_nTilt;
    oMaterial.anSettings[ RaySnapshot::HAIR_INDEX ] = (double)m_nIOR;
    oMaterial.anSettings[ RaySnapshot::HAIR_SHININESS ] = (double)m_nShininess;
    return TRUE;
}

void CHairMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    if ( m_nModel == MODEL_KAJIYA_KAY )
        oNode.put( "model", "kajiya-kay" );
    if ( m_bColor )
        m_oColor.Write( oNode, "color" );
    else
    {
        m_nMelanin.Write( oNode, "melanin" );
        m_nPheomelanin.Write( oNode, "pheomelanin" );
    }
    m_nRoughness.Write( oNode, "roughness" );
    m_nRoughnessAround.Write( oNode, "roughnessAround" );
    RayJson::PutNumber( oNode, "tilt", m_nTilt );
    RayJson::PutNumber( oNode, "indexOfRefraction", m_nIOR );
    if ( m_nModel == MODEL_KAJIYA_KAY )
    {
        m_oHighlight.Write( oNode, "highlight" );
        RayJson::PutNumber( oNode, "shininess", m_nShininess );
    }
}

BOOL CHairMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "texture", "model", "color", "melanin", "pheomelanin", "roughness",
                                              "roughnessAround", "tilt", "indexOfRefraction", "highlight", "shininess", NULL };
    std::string strModel( "chiang" );

    if ( ! RayJson::OnlyFields( oNode, astrFields ) || ! RayJson::GetString( oNode, "model", strModel, FALSE ) )
        return FALSE;
    if ( strModel == "chiang" )
        m_nModel = MODEL_CHIANG;
    else if ( strModel == "kajiya-kay" )
        m_nModel = MODEL_KAJIYA_KAY;
    else
        return RayJson::Fail( "a hair material's \"model\" must be \"chiang\" or \"kajiya-kay\"" );
    m_bColor = ( RayJson::Field( oNode, "color", FALSE ) != NULL ) ? TRUE : FALSE;
    if ( ! m_oColor.Read( oNode, "color", FALSE ) ||
         ! m_nMelanin.Read( oNode, "melanin", FALSE ) ||
         ! m_nPheomelanin.Read( oNode, "pheomelanin", FALSE ) ||
         ! m_nRoughness.Read( oNode, "roughness", FALSE ) ||
         ! m_nRoughnessAround.Read( oNode, "roughnessAround", FALSE ) ||
         ! RayJson::GetNumber( oNode, "tilt", m_nTilt, FALSE ) ||
         ! RayJson::GetNumber( oNode, "indexOfRefraction", m_nIOR, FALSE ) ||
         ! m_oHighlight.Read( oNode, "highlight", FALSE ) ||
         ! RayJson::GetNumber( oNode, "shininess", m_nShininess, FALSE ) )
        return FALSE;
    if ( m_bColor && ( RayJson::Field( oNode, "melanin", FALSE ) || RayJson::Field( oNode, "pheomelanin", FALSE ) ) )
        return RayJson::Fail( "a hair material takes a \"color\" or its melanin, not both" );
    if ( m_nTilt < -30.0 || m_nTilt > 30.0 )
        return RayJson::Fail( "a hair material's \"tilt\" must be from -30 to 30 degrees" );
    if ( m_nIOR < 1.01 || m_nIOR > 3.0 )
        return RayJson::Fail( "a hair material's \"indexOfRefraction\" must be from 1.01 to 3" );
    if ( m_nShininess < 1.0 || m_nShininess > 10000.0 )
        return RayJson::Fail( "a hair material's \"shininess\" must be from 1 to 10000" );
    return TRUE;
}
