    #include "Globals.h"

#include "Haze.h"
#include "SceneJson.h"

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
    m_bEveryLight = FALSE;
}

FLT CHaze::DensityAt( const CVector &oPoint ) const
{
    if ( m_nDensity <= 0.0 )
        return 0.0;
    if ( m_nHeightFalloff <= 0.0 )
        return m_nDensity;

    CVector oAt( oPoint );
    double  dLift = - (double)m_nHeightFalloff * ( (double)oAt.GetY() - (double)m_nBaseHeight );

    if ( dLift > 700.0 )
        dLift = 700.0;
    return (FLT)( (double)m_nDensity * exp( dLift ) );
}

FLT CHaze::DistanceForDepth( const CVector &oOrigin, const CVector &oDirection, FLT nDepth ) const
{
    if ( ! ( nDepth > 0.0 ) )
        return 0.0;
    if ( m_nDensity <= 0.0 )
        return (FLT)1e300;
    if ( m_nHeightFalloff <= 0.0 )
        return nDepth / m_nDensity;

        // The inverse of OpticalDepth's closed form: depth( t ) =
        // s ( 1 - exp( -r t ) ) / r, with s the density at the origin and r
        // the falloff times the climb, so t = -log( 1 - depth r / s ) / r.
    CVector oAlong( oDirection );
    double  dStart = (double)DensityAt( oOrigin );
    double  dRate = (double)m_nHeightFalloff * (double)oAlong.GetY();

    if ( ! ( dStart > 0.0 ) )
        return (FLT)1e300;
    if ( ABS( dRate ) < 1e-12 )
        return (FLT)( (double)nDepth / dStart );

    double  dPart = (double)nDepth * dRate / dStart;

    if ( dPart >= 1.0 )
        return (FLT)1e300;              // climbing out of the haze before it gets that deep
    return (FLT)( - log1p( - dPart ) / dRate );
}

FLT CHaze::Phase( FLT nCos ) const
{
    double dG = (double)m_nAnisotropy;
    double dDenominator = 1.0 + ( dG * dG ) - ( 2.0 * dG * (double)nCos );

    if ( dG == 0.0 )
        return (FLT)( 1.0 / ( 4.0 * PI ) );
    return (FLT)( ( 1.0 - ( dG * dG ) ) / ( 4.0 * PI * dDenominator * sqrt( dDenominator ) ) );
}

FLT CHaze::OpticalDepth( const CVector &oOrigin, const CVector &oDirection, FLT nLength ) const
{
    if ( m_nDensity <= 0.0 || ! ( nLength > 0.0 ) )
        return 0.0;
    if ( m_nHeightFalloff <= 0.0 )
        return m_nDensity * nLength;

        // density( t ) = d exp( -k ( y0 + t dy - base ) ), so its integral
        // from 0 to L is d exp( -k ( y0 - base ) ) ( 1 - exp( -k dy L ) ) / ( k dy ).
    CVector oFrom( oOrigin );
    CVector oAlong( oDirection );
    double  dHeight = (double)oFrom.GetY() - (double)m_nBaseHeight;
    double  dLift = - (double)m_nHeightFalloff * dHeight;
    double  dRate = (double)m_nHeightFalloff * (double)oAlong.GetY();
    double  dExponent = dRate * (double)nLength;

    if ( dLift > 700.0 )
        return (FLT)1e300;              // far down in ever thicker haze: nothing gets through
    double  dStart = (double)m_nDensity * exp( dLift );

    if ( ABS( dExponent ) < 1e-12 )
        return (FLT)( dStart * (double)nLength );
    if ( dExponent < -700.0 )
        return (FLT)1e300;
    return (FLT)( dStart * ( -expm1( -dExponent ) ) / dRate );
}

FLT CHaze::Transmittance( const CVector &oOrigin, const CVector &oDirection, FLT nLength ) const
{
    FLT nDepth = OpticalDepth( oOrigin, oDirection, nLength );

    if ( nDepth <= 0.0 )
        return 1.0;
    if ( nDepth > 700.0 )
        return 0.0;
    return (FLT)exp( - (double)nDepth );
}

CColor CHaze::Through( const CColor &oColor, FLT nTransmittance ) const
{
    CColor  oSeen( oColor );
    CColor  oHaze( m_oColor );
    CColor  oNear( oSeen * nTransmittance );
    CColor  oFar( oHaze * ( 1.0 - nTransmittance ) );

    return oNear + oFar;
}

void CHaze::ToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutColor( oNode, "color", m_oColor );
    RayJson::PutNumber( oNode, "density", m_nDensity );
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
        if ( m_bEveryLight )
            oNode.put( "lights", "all" );
    }
}

BOOL CHaze::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "color", "density", "heightFalloff", "baseHeight", "scatter", "anisotropy", "steps",
                                              "depth", "lights", NULL };
    std::string strLights( m_bEveryLight ? "all" : "one" );

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object" );
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetColor( oNode, "color", m_oColor, FALSE ) ||
         ! RayJson::GetNumber( oNode, "density", m_nDensity, TRUE ) ||
         ! RayJson::GetNumber( oNode, "heightFalloff", m_nHeightFalloff, FALSE ) ||
         ! RayJson::GetNumber( oNode, "baseHeight", m_nBaseHeight, FALSE ) ||
         ! RayJson::GetNumber( oNode, "scatter", m_nScatter, FALSE ) ||
         ! RayJson::GetNumber( oNode, "anisotropy", m_nAnisotropy, FALSE ) ||
         ! RayJson::GetInt( oNode, "steps", m_nSteps, 1, 256, FALSE ) ||
         ! RayJson::GetInt( oNode, "depth", m_nScatterDepth, 0, 1000, FALSE ) ||
         ! RayJson::GetString( oNode, "lights", strLights, FALSE ) )
        return FALSE;
    if ( strLights == "all" )
        m_bEveryLight = TRUE;
    else if ( strLights == "one" )
        m_bEveryLight = FALSE;
    else
        return RayJson::Fail( "lights must be \"one\" or \"all\"" );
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
    return TRUE;
}
