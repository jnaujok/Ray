/*************************************************************************
*   CFractal                                                             *
*                                                                        *
*   A fractal, by sphere tracing a distance estimate. See Fractal.h.     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Fractal.h"
#include "SceneJson.h"

#include <math.h>
#include "SharedFields.h"
#include "SharedLocalShapes.h"


DYNAMIC_IMPLEMENTS( CFractal, "fractal" );

namespace
{
    const char *const s_astrKinds[] = { "mandelbulb", "menger", "sierpinski" };

}

CFractal::CFractal( void ) :
    m_nKind( KIND_MENGER ),
    m_nIterations( 3 ),
    m_nPower( 8.0 ),
    m_nBailout( 2.0 ),
    m_nEpsilon( 1e-4 ),
    m_nMaxSteps( 256 ),
    m_nStepFactor( 1.0 )
{
    Prepare();
}

CFractal::~CFractal( void )
{
}

int CFractal::DefaultIterations( int nKind )
{
    return ( nKind == KIND_MANDELBULB ) ? 10 : ( nKind == KIND_MENGER ) ? 3 : 6;
}

BOOL CFractal::Set( const CVector &oCenter, int nKind, int nIterations, FLT nScale )
{
    m_oCenter = oCenter;
    m_nKind = nKind;
    m_nIterations = nIterations;
    m_nScale = nScale;
    return Prepare();
}

BOOL CFractal::PrepareField( void )
{
    if ( m_nKind < KIND_MANDELBULB || m_nKind > KIND_SIERPINSKI )
        return RayJson::Fail( "kind must be mandelbulb, menger or sierpinski" );
    if ( m_nIterations < 0 || m_nIterations > 64 )
        return RayJson::Fail( "iterations must be from 0 to 64" );
    if ( ! ( m_nPower >= 2.0 && m_nPower <= 32.0 ) )
        return RayJson::Fail( "power must be from 2 to 32" );
    if ( ! ( m_nBailout > 1.0 ) )
        return RayJson::Fail( "bailout must be more than 1" );
    if ( ! ( m_nEpsilon > 0.0 && m_nEpsilon < 0.1 ) )
        return RayJson::Fail( "epsilon must be more than 0 and less than 0.1" );
    if ( m_nMaxSteps < 1 || m_nMaxSteps > 100000 )
        return RayJson::Fail( "maxSteps must be from 1 to 100000" );
    if ( ! ( m_nStepFactor > 0.0 && m_nStepFactor <= 1.0 ) )
        return RayJson::Fail( "stepFactor must be more than 0 and at most 1" );
    return TRUE;
}

    // The fractal's numbers as the shared code reads them.
RayShared::TFractal<double> CFractal::View( void ) const
{
    RayShared::TFractal<double> oFractal;

    oFractal.nKind = m_nKind;
    oFractal.nIterations = m_nIterations;
    oFractal.nPower = m_nPower;
    oFractal.nBailout = m_nBailout;
    oFractal.nEpsilon = m_nEpsilon;
    oFractal.nMaxSteps = m_nMaxSteps;
    oFractal.nStepFactor = m_nStepFactor;
    return oFractal;
}

    // The estimates, the sphere tracing and the normal are the shared
    // code's, which the GPU runs too (2026-alpha-0.38.4.16).
int CFractal::SnapshotLocal( double anShape[ 8 ] )
{
    anShape[ 0 ] = m_nScale;
    anShape[ 1 ] = m_nKind;
    anShape[ 2 ] = m_nIterations;
    anShape[ 3 ] = m_nPower;
    anShape[ 4 ] = m_nBailout;
    anShape[ 5 ] = m_nEpsilon;
    anShape[ 6 ] = m_nMaxSteps;
    anShape[ 7 ] = m_nStepFactor;
    return RayShared::LOCAL_FRACTAL;
}

double CFractal::Estimate( const double anPoint[ 3 ] ) const
{
    return RayShared::FractalEstimate( View(), anPoint );
}

double CFractal::Field( const double anPoint[ 3 ] ) const
{
        // The surface the tracer stops at is where the estimate is epsilon.
    return Estimate( anPoint ) - m_nEpsilon;
}

void CFractal::FieldBounds( double anLow[ 3 ], double anHigh[ 3 ] ) const
{
    RayShared::FractalBounds( View(), anLow, anHigh );
}

BOOL CFractal::FieldHit( const double anOrigin[ 3 ], const double anDirection[ 3 ], double nLow, double nHigh, double &nT ) const
{
    return RayShared::FractalHit( View(), anOrigin, anDirection, nLow, nHigh, nT ) ? TRUE : FALSE;
}

void CFractal::FieldNormal( const double anPoint[ 3 ], double anNormal[ 3 ] ) const
{
    RayShared::FractalNormal( View(), anPoint, anNormal );
}

const char *const *CFractal::ShapeFields( void )
{
    static const char *const astrFields[] = { "kind", "iterations", "power", "bailout", "epsilon", "maxSteps", "stepFactor", "scale",
                                              NULL };

    return astrFields;
}

void CFractal::FieldToJson( IASLib::CObjectNode &oNode )
{
    oNode.put( "kind", s_astrKinds[ m_nKind ] );
    if ( m_nIterations != DefaultIterations( m_nKind ) )
        RayJson::PutNumber( oNode, "iterations", m_nIterations );
    if ( m_nKind == KIND_MANDELBULB )
    {
        if ( m_nPower != 8.0 )
            RayJson::PutNumber( oNode, "power", m_nPower );
        if ( m_nBailout != 2.0 )
            RayJson::PutNumber( oNode, "bailout", m_nBailout );
    }
    if ( m_nEpsilon != 1e-4 )
        RayJson::PutNumber( oNode, "epsilon", m_nEpsilon );
    if ( m_nMaxSteps != 256 )
        RayJson::PutNumber( oNode, "maxSteps", m_nMaxSteps );
    if ( m_nStepFactor != 1.0 )
        RayJson::PutNumber( oNode, "stepFactor", m_nStepFactor );
}

BOOL CFractal::FieldFromJson( const IASLib::CJsonNode &oNode )
{
    std::string strKind;

    if ( ! RayJson::GetString( oNode, "kind", strKind, TRUE ) )
        return FALSE;
    m_nKind = -1;
    for ( int n = 0; n < 3; n++ )
    {
        if ( strKind == s_astrKinds[ n ] )
            m_nKind = n;
    }
    if ( m_nKind < 0 )
    {
        RayJson::CWhere oWhere( "kind" );

        return RayJson::Fail( "kind must be mandelbulb, menger or sierpinski, not \"" + strKind + "\"" );
    }
    m_nIterations = DefaultIterations( m_nKind );
    m_nPower = 8.0;
    m_nBailout = 2.0;
    m_nEpsilon = 1e-4;
    m_nMaxSteps = 256;
    m_nStepFactor = 1.0;
    if ( m_nKind != KIND_MANDELBULB && ( oNode.get( "power" ) || oNode.get( "bailout" ) ) )
    {
        RayJson::CWhere oWhere( oNode.get( "power" ) ? "power" : "bailout" );

        return RayJson::Fail( "only a mandelbulb has a power and a bailout" );
    }
    return RayJson::GetInt( oNode, "iterations", m_nIterations, 0, 64, FALSE ) &&
           RayJson::GetNumber( oNode, "power", m_nPower, FALSE ) &&
           RayJson::GetNumber( oNode, "bailout", m_nBailout, FALSE ) &&
           RayJson::GetNumber( oNode, "epsilon", m_nEpsilon, FALSE ) &&
           RayJson::GetInt( oNode, "maxSteps", m_nMaxSteps, 1, 100000, FALSE ) &&
           RayJson::GetNumber( oNode, "stepFactor", m_nStepFactor, FALSE );
}

void CFractal::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CFractal::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
