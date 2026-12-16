    #include "Globals.h"

#include "Haze.h"
#include "RaySettings.h"
#include "SceneJson.h"
#include "SharedHaze.h"

#include <math.h>
#include <string>

CHaze::CHaze( void ) :
m_oColor( 0.7, 0.75, 0.8 )
{
    m_nDensity = 0.0;
    m_nHeightFalloff = 0.0;
    m_nBaseHeight = 0.0;
    m_nScatter = 0.0;
    m_nAnisotropy = 0.0;
    m_nSteps = 8;
    m_nScatterDepth = 0;
    m_nStep = 0.1;
    m_bBounded = FALSE;
    m_bEllipsoid = FALSE;
    m_nFade = 0.0;
    m_oDensity.SetRange( 0.0, 1e6 );
    Share();
}

void CHaze::Share( void )
{
    RayShared::THaze<double> &oHaze = m_oShared;
    CColor                   oColor( m_oColor );
    CVector                  oMin( m_oMin );
    CVector                  oMax( m_oMax );

    oHaze.oColor = RayShared::Color<double>( (double)oColor.GetR(), (double)oColor.GetG(), (double)oColor.GetB() );
    oHaze.nDensity = (double)m_nDensity;
    oHaze.nHeightFalloff = (double)m_nHeightFalloff;
    oHaze.nBaseHeight = (double)m_nBaseHeight;
    oHaze.bMapped = m_oDensity.IsMapped() ? 1 : 0;
    oHaze.nStep = (double)m_nStep;
    oHaze.bBounded = m_bBounded ? 1 : 0;
    oHaze.oMin = RayShared::Vec3<double>( (double)oMin.GetX(), (double)oMin.GetY(), (double)oMin.GetZ() );
    oHaze.oMax = RayShared::Vec3<double>( (double)oMax.GetX(), (double)oMax.GetY(), (double)oMax.GetZ() );
    oHaze.bEllipsoid = m_bEllipsoid ? 1 : 0;
    oHaze.nFade = (double)m_nFade;
    oHaze.nAnisotropy = (double)m_nAnisotropy;
    oHaze.nScatter = (double)m_nScatter;
    oHaze.nSteps = m_nSteps;
    oHaze.nScatterDepth = m_nScatterDepth;
}

namespace
{
        // A textured density at a point in scene space, for the shared code.
    struct SDensityMap
    {
        const CScalarMap   &oMap;

        double operator()( const RayShared::TVec3<double> &oAt ) const
        {
            CMapPoint oPoint( CVector( oAt.x, oAt.y, oAt.z ), NULL );

            return (double)oMap.At( oPoint );
        }
    };

    RayShared::TVec3<double> Vec( const CVector &oVector )
    {
        CVector oCopy( oVector );

        return RayShared::Vec3<double>( (double)oCopy.GetX(), (double)oCopy.GetY(), (double)oCopy.GetZ() );
    }
}

FLT CHaze::ShapeAt( const CVector &oPoint ) const
{
    return (FLT)RayShared::HazeShapeAt( m_oShared, Vec( oPoint ) );
}

BOOL CHaze::Clip( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT &nStart, FLT &nEnd ) const
{
    double nFirst;
    double nLast;
    bool   bIn = RayShared::HazeClip( m_oShared, Vec( oOrigin ), Vec( oDirection ), (double)nLength, nFirst, nLast );

    nStart = (FLT)nFirst;
    nEnd = (FLT)nLast;
    return bIn ? TRUE : FALSE;
}

FLT CHaze::DensityAt( const CVector &oPoint ) const
{
    SDensityMap oMap = { m_oDensity };

    return (FLT)RayShared::HazeDensityAt( m_oShared, Vec( oPoint ), oMap );
}

FLT CHaze::DistanceForDepth( const CVector &oOrigin, const CVector &oDirection, FLT nDepth ) const
{
    SDensityMap oMap = { m_oDensity };

    return (FLT)RayShared::HazeDistanceForDepth( m_oShared, Vec( oOrigin ), Vec( oDirection ), (double)nDepth, (double)RAY_FAR_AWAY, oMap );
}

FLT CHaze::Phase( FLT nCos ) const
{
    return (FLT)RayShared::HazePhase( m_oShared, (double)nCos );
}

FLT CHaze::OpticalDepth( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const
{
    SDensityMap oMap = { m_oDensity };

    return (FLT)RayShared::HazeOpticalDepth( m_oShared, Vec( oOrigin ), Vec( oDirection ), (double)nLength, (double)nJitter, oMap );
}

FLT CHaze::DepthAlong( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const
{
    SDensityMap oMap = { m_oDensity };

    return (FLT)RayShared::HazeDepthAlong( m_oShared, Vec( oOrigin ), Vec( oDirection ), (double)nLength, (double)nJitter, oMap );
}

FLT CHaze::Transmittance( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const
{
    SDensityMap oMap = { m_oDensity };

    return (FLT)RayShared::HazeTransmittance( m_oShared, Vec( oOrigin ), Vec( oDirection ), (double)nLength, (double)nJitter, oMap );
}

CColor CHaze::Through( const CColor &oColor, FLT nTransmittance ) const
{
    CColor                      oSeen( oColor );
    RayShared::TColor<double>   oResult = RayShared::HazeThrough( m_oShared,
                                              RayShared::Color<double>( (double)oSeen.GetR(), (double)oSeen.GetG(), (double)oSeen.GetB() ),
                                              (double)nTransmittance );

    return CColor( oResult.r, oResult.g, oResult.b );
}

void CHaze::ToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutColor( oNode, "color", m_oColor );
    if ( IsMarched() )
    {
        m_oDensity.Write( oNode, "density" );
        if ( m_nStep != 0.1 )
            RayJson::PutNumber( oNode, "step", m_nStep );
    }
    else
        RayJson::PutNumber( oNode, "density", m_nDensity );
    if ( m_bBounded )
    {
        RayJson::PutVector( oNode, "boundsMin", m_oMin );
        RayJson::PutVector( oNode, "boundsMax", m_oMax );
        if ( m_bEllipsoid )
            oNode.put( "shape", "ellipsoid" );
        if ( m_nFade > 0.0 )
            RayJson::PutNumber( oNode, "fade", m_nFade );
    }
    if ( IsMarched() && ! m_oDensity.IsMapped() && m_nStep != 0.1 )
        RayJson::PutNumber( oNode, "step", m_nStep );
    if ( m_nHeightFalloff != 0.0 )
    {
        RayJson::PutNumber( oNode, "heightFalloff", m_nHeightFalloff );
        RayJson::PutNumber( oNode, "baseHeight", m_nBaseHeight );
    }
    if ( m_nScatter > 0.0 )
    {
        RayJson::PutNumber( oNode, "scatter", m_nScatter );
        if ( m_nAnisotropy != 0.0 )
            RayJson::PutNumber( oNode, "anisotropy", m_nAnisotropy );
        if ( m_nSteps != 8 )
            oNode.put( "steps", m_nSteps );
        if ( m_nScatterDepth > 0 )
            oNode.put( "depth", m_nScatterDepth );
    }
}

BOOL CHaze::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "color", "density", "heightFalloff", "baseHeight", "scatter", "anisotropy", "steps",
                                              "depth", "step", "boundsMin", "boundsMax", "shape", "fade", NULL };
    std::string              strShape( "box" );

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object" );
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetColor( oNode, "color", m_oColor, FALSE ) ||
         ! m_oDensity.Read( oNode, "density", TRUE ) ||
         ! RayJson::GetNumber( oNode, "step", m_nStep, FALSE ) ||
         ! RayJson::GetString( oNode, "shape", strShape, FALSE ) ||
         ! RayJson::GetNumber( oNode, "fade", m_nFade, FALSE ) ||
         ! RayJson::GetNumber( oNode, "heightFalloff", m_nHeightFalloff, FALSE ) ||
         ! RayJson::GetNumber( oNode, "baseHeight", m_nBaseHeight, FALSE ) ||
         ! RayJson::GetNumber( oNode, "scatter", m_nScatter, FALSE ) ||
         ! RayJson::GetNumber( oNode, "anisotropy", m_nAnisotropy, FALSE ) ||
         ! RayJson::GetInt( oNode, "steps", m_nSteps, 1, 256, FALSE ) ||
         ! RayJson::GetInt( oNode, "depth", m_nScatterDepth, 0, 1000, FALSE ) )
        return FALSE;
    m_nDensity = IsMarched() ? 0.0 : m_oDensity.Get();
    if ( RayJson::Field( oNode, "boundsMin", FALSE ) || RayJson::Field( oNode, "boundsMax", FALSE ) )
    {
        if ( ! RayJson::GetVector( oNode, "boundsMin", m_oMin, TRUE ) || ! RayJson::GetVector( oNode, "boundsMax", m_oMax, TRUE ) )
            return FALSE;

        CVector oMin( m_oMin );
        CVector oMax( m_oMax );

        if ( ! ( oMax.GetX() > oMin.GetX() && oMax.GetY() > oMin.GetY() && oMax.GetZ() > oMin.GetZ() ) )
            return RayJson::Fail( "boundsMax must be above boundsMin on every axis" );
        if ( ! ( ABS( oMin.GetX() ) < 1e12 && ABS( oMin.GetY() ) < 1e12 && ABS( oMin.GetZ() ) < 1e12 &&
                 ABS( oMax.GetX() ) < 1e12 && ABS( oMax.GetY() ) < 1e12 && ABS( oMax.GetZ() ) < 1e12 ) )
            return RayJson::Fail( "the bounds are out of range" );
        m_bBounded = TRUE;
    }
    else
        m_bBounded = FALSE;
    if ( strShape != "box" && strShape != "ellipsoid" )
        return RayJson::Fail( "shape must be \"box\" or \"ellipsoid\"" );
    m_bEllipsoid = ( strShape == "ellipsoid" ) ? TRUE : FALSE;
    if ( ! ( m_nFade >= 0.0 && m_nFade < 1e12 ) )
        return RayJson::Fail( "fade must be 0 or more" );
    if ( m_oDensity.IsMapped() && ! m_bBounded )
        return RayJson::Fail( "a textured density needs boundsMin and boundsMax, so the haze has an end" );
    if ( ( m_bEllipsoid || m_nFade > 0.0 ) && ! m_bBounded )
        return RayJson::Fail( "shape and fade need boundsMin and boundsMax" );
    if ( ! ( m_nStep >= 1e-4 && m_nStep <= 1e6 ) )
        return RayJson::Fail( "step must be from 0.0001 to 1000000" );
    if ( ! ( m_nScatter >= 0.0 && m_nScatter <= 1.0 ) )
        return RayJson::Fail( "scatter must be from 0 to 1" );
    if ( ! ( m_nAnisotropy >= -0.95 && m_nAnisotropy <= 0.95 ) )
        return RayJson::Fail( "anisotropy must be from -0.95 to 0.95" );
    if ( ! ( m_nDensity >= 0.0 ) || m_nDensity > 1e6 )
        return RayJson::Fail( "density must be from 0 to 1000000" );
    if ( ! ( m_nHeightFalloff >= 0.0 ) || m_nHeightFalloff > 1e6 )
        return RayJson::Fail( "heightFalloff must be from 0 to 1000000" );
    if ( ! ( ABS( m_nBaseHeight ) < 1e12 ) )
        return RayJson::Fail( "baseHeight is out of range" );
    Share();
    return TRUE;
}
