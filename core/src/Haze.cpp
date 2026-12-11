    #include "Globals.h"

#include "Haze.h"
#include "RaySettings.h"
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
    m_nStep = 0.1;
    m_bBounded = FALSE;
    m_bEllipsoid = FALSE;
    m_nFade = 0.0;
    m_oDensity.SetRange( 0.0, 1e6 );
}

FLT CHaze::ShapeAt( const CVector &oPoint ) const
{
    CVector oAt( oPoint );
    CVector oMin( m_oMin );
    CVector oMax( m_oMax );
    double  adAt[ 3 ] = { (double)oAt.GetX(), (double)oAt.GetY(), (double)oAt.GetZ() };
    double  adMin[ 3 ] = { (double)oMin.GetX(), (double)oMin.GetY(), (double)oMin.GetZ() };
    double  adMax[ 3 ] = { (double)oMax.GetX(), (double)oMax.GetY(), (double)oMax.GetZ() };
    double  dInside = 1e300;            // how far in from the edge, in scene units

    if ( m_bEllipsoid )
    {
            // The distance in, roughly: how far inside the unit sphere the
            // point is once the box is squashed to a cube, times the
            // shortest half-width.
        double dSum = 0.0;
        double dHalf = 1e300;

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            double dSize = 0.5 * ( adMax[ nAxis ] - adMin[ nAxis ] );
            double dOff = ( adAt[ nAxis ] - ( 0.5 * ( adMin[ nAxis ] + adMax[ nAxis ] ) ) ) / dSize;

            dSum += dOff * dOff;
            if ( dSize < dHalf )
                dHalf = dSize;
        }
        if ( dSum >= 1.0 )
            return 0.0;
        dInside = ( 1.0 - sqrt( dSum ) ) * dHalf;
    }
    else
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            double dNear = adAt[ nAxis ] - adMin[ nAxis ];
            double dFar = adMax[ nAxis ] - adAt[ nAxis ];

            if ( dNear < 0.0 || dFar < 0.0 )
                return 0.0;
            if ( dNear < dInside )
                dInside = dNear;
            if ( dFar < dInside )
                dInside = dFar;
        }
    }
    if ( ! ( m_nFade > 0.0 ) || dInside >= (double)m_nFade )
        return 1.0;

        // Smoothly from 0 at the edge to 1 at the fade's depth.
    double dShare = dInside / (double)m_nFade;

    return (FLT)( dShare * dShare * ( 3.0 - ( 2.0 * dShare ) ) );
}

    // The most steps one march takes: a longer stretch takes longer steps.
static const int MAXIMUM_STEPS = 4096;

BOOL CHaze::Clip( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT &nStart, FLT &nEnd ) const
{
    nStart = 0.0;
    nEnd = nLength;
    if ( ! m_bBounded )
        return ( nLength > 0.0 ) ? TRUE : FALSE;

    CVector oFrom( oOrigin );
    CVector oAlong( oDirection );
    CVector oMin( m_oMin );
    CVector oMax( m_oMax );
    double  adFrom[ 3 ] = { (double)oFrom.GetX(), (double)oFrom.GetY(), (double)oFrom.GetZ() };
    double  adAlong[ 3 ] = { (double)oAlong.GetX(), (double)oAlong.GetY(), (double)oAlong.GetZ() };
    double  adMin[ 3 ] = { (double)oMin.GetX(), (double)oMin.GetY(), (double)oMin.GetZ() };
    double  adMax[ 3 ] = { (double)oMax.GetX(), (double)oMax.GetY(), (double)oMax.GetZ() };
    double  dStart = 0.0;
    double  dEnd = (double)nLength;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        if ( ABS( adAlong[ nAxis ] ) < 1e-300 )
        {
            if ( adFrom[ nAxis ] < adMin[ nAxis ] || adFrom[ nAxis ] > adMax[ nAxis ] )
                return FALSE;
            continue;
        }

        double dNear = ( adMin[ nAxis ] - adFrom[ nAxis ] ) / adAlong[ nAxis ];
        double dFar = ( adMax[ nAxis ] - adFrom[ nAxis ] ) / adAlong[ nAxis ];

        if ( dNear > dFar )
        {
            double dSwap = dNear;

            dNear = dFar;
            dFar = dSwap;
        }
        if ( dNear > dStart )
            dStart = dNear;
        if ( dFar < dEnd )
            dEnd = dFar;
        if ( ! ( dEnd > dStart ) )
            return FALSE;
    }
    nStart = (FLT)dStart;
    nEnd = (FLT)dEnd;
    return TRUE;
}

FLT CHaze::DensityAt( const CVector &oPoint ) const
{
    if ( ! HasDensity() )
        return 0.0;

    CVector oAt( oPoint );

    FLT     nShape = 1.0;

    if ( m_bBounded )
    {
        nShape = ShapeAt( oPoint );
        if ( ! ( nShape > 0.0 ) )
            return 0.0;
    }

    FLT nDensity = m_nDensity;

    if ( m_oDensity.IsMapped() )
    {
        CMapPoint oMap( oPoint, NULL );

        nDensity = m_oDensity.At( oMap );
        if ( ! ( nDensity > 0.0 ) )
            return 0.0;
    }
    nDensity *= nShape;
    if ( m_nHeightFalloff <= 0.0 )
        return nDensity;

    double  dLift = - (double)m_nHeightFalloff * ( (double)oAt.GetY() - (double)m_nBaseHeight );

    if ( dLift > 700.0 )
        dLift = 700.0;
    return (FLT)( (double)nDensity * exp( dLift ) );
}

FLT CHaze::DistanceForDepth( const CVector &oOrigin, const CVector &oDirection, FLT nDepth ) const
{
    if ( ! ( nDepth > 0.0 ) )
        return 0.0;
    if ( ! HasDensity() )
        return (FLT)1e300;

    FLT nStart;
    FLT nEnd;

    if ( ! Clip( oOrigin, oDirection, (FLT)RAY_FAR_AWAY, nStart, nEnd ) )
        return (FLT)1e300;

    CVector oWay( oDirection );
    CVector oFrom( oOrigin );
    CVector oStep( oWay * nStart );

    oFrom = oFrom + oStep;
    if ( IsMarched() )
    {
            // Step through it until the depth is reached, then back into
            // the last step by the share of it the depth still needed.
        FLT nSpan = nEnd - nStart;
        int nSteps = (int)ceil( (double)( nSpan / m_nStep ) );

        if ( nSteps < 1 )
            nSteps = 1;
        if ( nSteps > MAXIMUM_STEPS )
            nSteps = MAXIMUM_STEPS;

        FLT nWidth = nSpan / (FLT)nSteps;
        FLT nSum = 0.0;

        for ( int nIndex = 0; nIndex < nSteps; nIndex++ )
        {
            CVector oAlong( oWay * ( ( (FLT)nIndex + 0.5 ) * nWidth ) );
            FLT     nAdd = DensityAt( oFrom + oAlong ) * nWidth;

            if ( nSum + nAdd >= nDepth && nAdd > 0.0 )
                return nStart + ( ( (FLT)nIndex + ( ( nDepth - nSum ) / nAdd ) ) * nWidth );
            nSum += nAdd;
        }
        return (FLT)1e300;
    }

    FLT nDistance;

    if ( m_nHeightFalloff <= 0.0 )
        nDistance = nDepth / m_nDensity;
    else
    {
            // The inverse of OpticalDepth's closed form: depth( t ) =
            // s ( 1 - exp( -r t ) ) / r, with s the density at the origin and r
            // the falloff times the climb, so t = -log( 1 - depth r / s ) / r.
        CVector oAlong( oDirection );
        double  dStart = (double)DensityAt( oFrom );
        double  dRate = (double)m_nHeightFalloff * (double)oAlong.GetY();

        if ( ! ( dStart > 0.0 ) )
            return (FLT)1e300;
        if ( ABS( dRate ) < 1e-12 )
            nDistance = (FLT)( (double)nDepth / dStart );
        else
        {
            double  dPart = (double)nDepth * dRate / dStart;

            if ( dPart >= 1.0 )
                return (FLT)1e300;      // climbing out of the haze before it gets that deep
            nDistance = (FLT)( - log1p( - dPart ) / dRate );
        }
    }
    if ( m_bBounded && nDistance > nEnd - nStart )
        return (FLT)1e300;              // out of the box before it gets that deep
    return nStart + nDistance;
}

FLT CHaze::Phase( FLT nCos ) const
{
    double dG = (double)m_nAnisotropy;
    double dDenominator = 1.0 + ( dG * dG ) - ( 2.0 * dG * (double)nCos );

    if ( dG == 0.0 )
        return (FLT)( 1.0 / ( 4.0 * PI ) );
    return (FLT)( ( 1.0 - ( dG * dG ) ) / ( 4.0 * PI * dDenominator * sqrt( dDenominator ) ) );
}

FLT CHaze::OpticalDepth( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const
{
    FLT nStart;
    FLT nEnd;

    if ( ! HasDensity() || ! ( nLength > 0.0 ) || ! Clip( oOrigin, oDirection, nLength, nStart, nEnd ) )
        return 0.0;
    if ( nStart <= 0.0 )
        return DepthAlong( oOrigin, oDirection, nEnd, nJitter );

    CVector oWay( oDirection );
    CVector oFrom( oOrigin );
    CVector oStep( oWay * nStart );

    return DepthAlong( oFrom + oStep, oDirection, nEnd - nStart, nJitter );
}

FLT CHaze::DepthAlong( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const
{
    if ( ! ( nLength > 0.0 ) )
        return 0.0;
    if ( IsMarched() )
    {
        int nSteps = (int)ceil( (double)( nLength / m_nStep ) );

        if ( nSteps < 1 )
            nSteps = 1;
        if ( nSteps > MAXIMUM_STEPS )
            nSteps = MAXIMUM_STEPS;

        FLT nWidth = nLength / (FLT)nSteps;
        FLT nSum = 0.0;

        CVector oWay( oDirection );
        CVector oFrom( oOrigin );

        if ( ! ( nJitter >= 0.0 && nJitter < 1.0 ) )
            nJitter = 0.5;
        for ( int nIndex = 0; nIndex < nSteps; nIndex++ )
        {
            CVector oAlong( oWay * ( ( (FLT)nIndex + nJitter ) * nWidth ) );

            nSum += DensityAt( oFrom + oAlong ) * nWidth;
            if ( nSum > 700.0 )
                break;                  // nothing gets through already
        }
        return nSum;
    }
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

FLT CHaze::Transmittance( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const
{
    FLT nDepth = OpticalDepth( oOrigin, oDirection, nLength, nJitter );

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
    return TRUE;
}
