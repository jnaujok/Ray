/*************************************************************************
*   CLathe                                                               *
*                                                                        *
*   A solid of revolution. See Lathe.h.                                  *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Lathe.h"
#include "SceneJson.h"
#include "SharedLathe.h"

#include <cmath>


DYNAMIC_IMPLEMENTS( CLathe, "lathe" );

namespace
{
    const double s_nTwoPi = 2.0 * PI;

    double Poly( const double *anC, int nDegree, double s ) { return RayShared::LathePoly( anC, nDegree, s ); }
    double Slope( const double *anC, int nDegree, double s ) { return RayShared::LatheSlope( anC, nDegree, s ); }

        // The CPU's root search: CLocalShape's, which stops once a root is
        // known to the tolerance the hit's Newton steps polish from.
    struct SRoots
    {
            // How small a Newton step ends the polish of a hit: to rounding.
        double Close( void ) const { return 1e-15; }

        int operator()( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots, double nTolerance ) const
        {
            return CLocalShape::PolynomialRoots( anCoeffs, nDegree, nLow, nHigh, anRoots, nTolerance );
        }
    };
}

CLathe::CLathe( void ) :
    m_bSmooth( FALSE ),
    m_bCapped( FALSE ),
    m_nSweep( 2.0 * PI ),
    m_bClosed( FALSE ),
    m_bPartial( FALSE ),
    m_nOrient( 1.0 ),
    m_nRMax( 1.0 ),
    m_nYMin( 0.0 ),
    m_nYMax( 1.0 )
{
        // A plain cylinder until a scene says otherwise.
    Profile::SEntry aoEntries[ 4 ] = { { 1, { { 0.0, 0.0 } } }, { 1, { { 1.0, 0.0 } } }, { 1, { { 1.0, 1.0 } } }, { 1, { { 0.0, 1.0 } } } };

    m_oProfile.aoEntries.assign( aoEntries, aoEntries + 4 );
    Profile::MakePieces( m_oProfile );
    Prepare();
}

CLathe::~CLathe( void )
{
}

BOOL CLathe::PrepareShape( void )
{
    if ( m_oProfile.aoPieces.empty() )
        return RayJson::Fail( "profile needs at least two points" );
    if ( ! ( m_nSweep > 0.0 ) || m_nSweep > s_nTwoPi + 1e-12 )
        return RayJson::Fail( "sweep must be more than 0 and at most 360 degrees" );

    double nRMax = 0.0;

    for ( const Profile::SPiece &oPiece : m_oProfile.aoPieces )
    {
        for ( int k = 0; k < 4; k++ )
        {
            if ( oPiece.p[ k ][ 0 ] < 0.0 )
                return RayJson::Fail( "profile's r (the first number of each point) can't be below 0" );
            nRMax = ( oPiece.p[ k ][ 0 ] > nRMax ) ? oPiece.p[ k ][ 0 ] : nRMax;
        }
    }
    if ( ! ( nRMax > 0.0 ) )
        return RayJson::Fail( "profile lies on the axis, so it has no surface" );

    const Profile::SPiece &oFirst = m_oProfile.aoPieces.front(), &oLast = m_oProfile.aoPieces.back();
    double                 anStart[ 2 ] = { oFirst.p[ 0 ][ 0 ], oFirst.p[ 0 ][ 1 ] };
    double                 anEnd[ 2 ] = { oLast.p[ 3 ][ 0 ], oLast.p[ 3 ][ 1 ] };
    double                 nOnAxis = 1e-12 * nRMax;
    BOOL                   bStartOnAxis = anStart[ 0 ] <= nOnAxis, bEndOnAxis = anEnd[ 0 ] <= nOnAxis;
    std::vector<Profile::SPiece> aoLoop = m_oProfile.aoPieces;

        // Flat discs closing the open ends, in to the axis: running from
        // the end to the axis, and from the axis out to the start, so the
        // loop goes the same way round.
    auto AddLine = [&]( double r0, double y0, double r1, double y1 )
    {
        Profile::SPiece oPiece;

        oPiece.nDegree = 1;
        for ( int k = 0; k < 4; k++ )
        {
            oPiece.p[ k ][ 0 ] = r0 + ( ( r1 - r0 ) * k / 3.0 );
            oPiece.p[ k ][ 1 ] = y0 + ( ( y1 - y0 ) * k / 3.0 );
        }
        oPiece.p[ 3 ][ 0 ] = r1;
        oPiece.p[ 3 ][ 1 ] = y1;
        aoLoop.push_back( oPiece );
    };

    if ( m_bCapped && ! bEndOnAxis )
        AddLine( anEnd[ 0 ], anEnd[ 1 ], 0.0, anEnd[ 1 ] );
    if ( m_bCapped && ! bStartOnAxis )
        AddLine( 0.0, anStart[ 1 ], anStart[ 0 ], anStart[ 1 ] );
    m_bClosed = ( bStartOnAxis || m_bCapped ) && ( bEndOnAxis || m_bCapped );
    m_bPartial = m_nSweep < s_nTwoPi - 1e-12;

        // The area the profile closes against the axis, for the end faces
        // and for which way the loop runs.
    m_oRegion = Profile::Flatten( m_oProfile, 1e-5 * Profile::Extent( m_oProfile ) );
    if ( ! bEndOnAxis )
    {
        Outline::SPoint p = { 0.0, anEnd[ 1 ] };

        m_oRegion.push_back( p );
    }
    if ( ! bStartOnAxis )
    {
        Outline::SPoint p = { 0.0, anStart[ 1 ] };

        m_oRegion.push_back( p );
    }
    m_nOrient = ( m_bClosed && Outline::SignedArea2( m_oRegion ) < 0.0 ) ? -1.0 : 1.0;
    m_anRegion.clear();
    for ( const Outline::SPoint &oPoint : m_oRegion )
    {
        m_anRegion.push_back( oPoint.x );
        m_anRegion.push_back( oPoint.y );
    }

        // Each piece as polynomials, its bounds, and v by length along.
    std::vector<double> anLength;
    double              nTotal = 0.0;

    m_aoPieces.clear();
    m_nYMin = 1e300;
    m_nYMax = -1e300;
    for ( const Profile::SPiece &oIn : aoLoop )
    {
        SPiece oPiece;
        double anPrevious[ 2 ], nLength = 0.0;

        oPiece.nDegree = oIn.nDegree;
        Profile::PowerBasis( oIn, oPiece.anR, oPiece.anY );
        oPiece.nRMin = 1e300;
        oPiece.nRMax = 0.0;
        oPiece.nYMin = 1e300;
        oPiece.nYMax = -1e300;
        for ( int k = 0; k < 4; k++ )
        {
            oPiece.nRMin = ( oIn.p[ k ][ 0 ] < oPiece.nRMin ) ? oIn.p[ k ][ 0 ] : oPiece.nRMin;
            oPiece.nRMax = ( oIn.p[ k ][ 0 ] > oPiece.nRMax ) ? oIn.p[ k ][ 0 ] : oPiece.nRMax;
            oPiece.nYMin = ( oIn.p[ k ][ 1 ] < oPiece.nYMin ) ? oIn.p[ k ][ 1 ] : oPiece.nYMin;
            oPiece.nYMax = ( oIn.p[ k ][ 1 ] > oPiece.nYMax ) ? oIn.p[ k ][ 1 ] : oPiece.nYMax;
        }
        m_nYMin = ( oPiece.nYMin < m_nYMin ) ? oPiece.nYMin : m_nYMin;
        m_nYMax = ( oPiece.nYMax > m_nYMax ) ? oPiece.nYMax : m_nYMax;
        Profile::Evaluate( oIn, 0.0, anPrevious );
        for ( int k = 1; k <= 16; k++ )
        {
            double p[ 2 ];

            Profile::Evaluate( oIn, k / 16.0, p );
            nLength += std::hypot( p[ 0 ] - anPrevious[ 0 ], p[ 1 ] - anPrevious[ 1 ] );
            anPrevious[ 0 ] = p[ 0 ];
            anPrevious[ 1 ] = p[ 1 ];
        }
        oPiece.nV0 = nTotal;
        nTotal += nLength;
        oPiece.nV1 = nTotal;
        m_aoPieces.push_back( oPiece );
    }
    for ( SPiece &oPiece : m_aoPieces )
    {
        oPiece.nV0 = ( nTotal > 0.0 ) ? oPiece.nV0 / nTotal : 0.0;
        oPiece.nV1 = ( nTotal > 0.0 ) ? oPiece.nV1 / nTotal : 1.0;
    }
    m_nRMax = nRMax;

        // The end faces of a partial sweep: at angle 0 (the half plane
        // z = 0, x > 0) facing -z, and at the sweep facing on round.
    m_anEndAlong[ 0 ][ 0 ] = 1.0;
    m_anEndAlong[ 0 ][ 1 ] = 0.0;
    m_anEndAlong[ 0 ][ 2 ] = 0.0;
    m_anEndNormal[ 0 ][ 0 ] = 0.0;
    m_anEndNormal[ 0 ][ 1 ] = 0.0;
    m_anEndNormal[ 0 ][ 2 ] = -1.0;
    m_anEndAlong[ 1 ][ 0 ] = std::cos( m_nSweep );
    m_anEndAlong[ 1 ][ 1 ] = 0.0;
    m_anEndAlong[ 1 ][ 2 ] = std::sin( m_nSweep );
    m_anEndNormal[ 1 ][ 0 ] = -std::sin( m_nSweep );
    m_anEndNormal[ 1 ][ 1 ] = 0.0;
    m_anEndNormal[ 1 ][ 2 ] = std::cos( m_nSweep );
    return TRUE;
}

    // The lathe as the shared code reads it.
RayShared::SLathe CLathe::View( void ) const
{
    RayShared::SLathe oLathe;

    oLathe.pPieces = m_aoPieces.empty() ? NULL : &m_aoPieces[ 0 ];
    oLathe.nPieces = (int)m_aoPieces.size();
    oLathe.pRegion = m_anRegion.empty() ? NULL : &m_anRegion[ 0 ];
    oLathe.nRegion = (int)( m_anRegion.size() / 2 );
    oLathe.bClosed = m_bClosed ? 1 : 0;
    oLathe.bPartial = m_bPartial ? 1 : 0;
    oLathe.nOrient = m_nOrient;
    oLathe.nRMax = m_nRMax;
    oLathe.nYMin = m_nYMin;
    oLathe.nYMax = m_nYMax;
    oLathe.nSweep = (double)m_nSweep;
    for ( int k = 0; k < 2; k++ )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            oLathe.anEndNormal[ k ][ nAxis ] = m_anEndNormal[ k ][ nAxis ];
            oLathe.anEndAlong[ k ][ nAxis ] = m_anEndAlong[ k ][ nAxis ];
        }
    }
    return oLathe;
}

    // Its hit, normal and coordinates are the shared code's, which the GPU
    // runs too (2026-alpha-0.38.4.15).
BOOL CLathe::LocalHit( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT, BOOL bAnyHit )
{
    SRoots oRoots;
    double nAt;

    if ( ! RayShared::LatheHit( oRoots, View(), anOrigin, anDirection, nLow, nHigh, nAt, bAnyHit ? true : false ) )
        return FALSE;
    nT = nAt;
    return TRUE;
}

BOOL CLathe::Occludes( CRay &oRay, CObjects *pIgnore )
{
        // A shadow ray needs a hit, not the nearest. Not when the ray leaves
        // this lathe: then the nearest hit decides whether it's far enough
        // past the surface it left.
    if ( pIgnore == this )
        return CLocalShape::Occludes( oRay, pIgnore );

    CVector oHit;
    BOOL    bHit;

    BOOL bWas = oRay.IsAnyHit();

    oRay.SetAnyHit( TRUE );
    bHit = Intersect( oRay, oHit, pIgnore );
    oRay.SetAnyHit( bWas );
    return bHit;
}

void CLathe::LocalNormal( const FLT anPoint[ 3 ], FLT anNormal[ 3 ] )
{
    SRoots oRoots;

    RayShared::LatheNormal( oRoots, View(), anPoint, anNormal );
}

void CLathe::LocalCoords( const FLT anPoint[ 3 ], FLT &nU, FLT &nV )
{
    SRoots oRoots;

    RayShared::LatheCoords( oRoots, View(), anPoint, nU, nV );
}

void CLathe::LocalBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ] )
{
    anLow[ 0 ] = -m_nRMax;
    anLow[ 1 ] = m_nYMin;
    anLow[ 2 ] = -m_nRMax;
    anHigh[ 0 ] = m_nRMax;
    anHigh[ 1 ] = m_nYMax;
    anHigh[ 2 ] = m_nRMax;
}

void CLathe::LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals )
{
    int nAround = (int)std::ceil( nSegments * m_nSweep / s_nTwoPi );

    if ( nAround < 4 )
        nAround = 4;
    for ( const SPiece &oPiece : m_aoPieces )
    {
        int                 nSteps = ( oPiece.nDegree == 1 ) ? 1 : 8;
        std::vector<double> anProfile;      // r, y, nr, ny at each step

        for ( int j = 0; j <= nSteps; j++ )
        {
            double s = (double)j / nSteps;
            double r1 = Slope( oPiece.anR, oPiece.nDegree, s ), y1 = Slope( oPiece.anY, oPiece.nDegree, s );
            double l = std::hypot( r1, y1 );

            if ( l < 1e-12 )
            {
                double si = ( s < 0.5 ) ? s + 1e-4 : s - 1e-4;

                r1 = Slope( oPiece.anR, oPiece.nDegree, si );
                y1 = Slope( oPiece.anY, oPiece.nDegree, si );
                l = std::hypot( r1, y1 );
            }
            anProfile.push_back( Poly( oPiece.anR, oPiece.nDegree, s ) );
            anProfile.push_back( Poly( oPiece.anY, oPiece.nDegree, s ) );
            anProfile.push_back( ( l > 0.0 ) ? y1 * m_nOrient / l : 0.0 );
            anProfile.push_back( ( l > 0.0 ) ? -r1 * m_nOrient / l : 1.0 );
        }
        for ( int i = 0; i < nAround; i++ )
        {
            double a0 = m_nSweep * i / nAround, a1 = m_nSweep * ( i + 1 ) / nAround;
            double c0 = std::cos( a0 ), s0 = std::sin( a0 ), c1 = std::cos( a1 ), s1 = std::sin( a1 );

            for ( int j = 0; j < nSteps; j++ )
            {
                const double *p = &anProfile[ (size_t)j * 4 ], *q = &anProfile[ (size_t)( j + 1 ) * 4 ];
                FLT A[ 3 ] = { p[ 0 ] * c0, p[ 1 ], p[ 0 ] * s0 }, nA[ 3 ] = { p[ 2 ] * c0, p[ 3 ], p[ 2 ] * s0 };
                FLT B[ 3 ] = { p[ 0 ] * c1, p[ 1 ], p[ 0 ] * s1 }, nB[ 3 ] = { p[ 2 ] * c1, p[ 3 ], p[ 2 ] * s1 };
                FLT C[ 3 ] = { q[ 0 ] * c1, q[ 1 ], q[ 0 ] * s1 }, nC[ 3 ] = { q[ 2 ] * c1, q[ 3 ], q[ 2 ] * s1 };
                FLT D[ 3 ] = { q[ 0 ] * c0, q[ 1 ], q[ 0 ] * s0 }, nD[ 3 ] = { q[ 2 ] * c0, q[ 3 ], q[ 2 ] * s0 };

                LocalMesh::Add( anPositions, anNormals, A, B, C, nA, nB, nC );
                LocalMesh::Add( anPositions, anNormals, A, C, D, nA, nC, nD );
            }
        }
    }
    if ( m_bClosed && m_bPartial )
    {
        std::vector<Outline::Polygon> aoOutlines( 1, m_oRegion );
        Outline::SShape               oShape;
        std::string                   strError;

        if ( Outline::Fill( aoOutlines, oShape, strError ) )
        {
            for ( int k = 0; k < 2; k++ )
            {
                const double *u = m_anEndAlong[ k ], *n = m_anEndNormal[ k ];
                FLT           nN[ 3 ] = { n[ 0 ], n[ 1 ], n[ 2 ] };

                for ( size_t t = 0; t + 2 < oShape.anTriangles.size(); t += 3 )
                {
                    FLT P[ 3 ][ 3 ];

                    for ( int c = 0; c < 3; c++ )
                    {
                        const Outline::SPoint &p = oShape.aoPoints[ (size_t)oShape.anTriangles[ t + (size_t)c ] ];

                        P[ c ][ 0 ] = p.x * u[ 0 ];
                        P[ c ][ 1 ] = p.y;
                        P[ c ][ 2 ] = p.x * u[ 2 ];
                    }
                    LocalMesh::Add( anPositions, anNormals, P[ 0 ], P[ 1 ], P[ 2 ], nN, nN, nN );
                }
            }
        }
    }
}

const char *const *CLathe::ShapeFields( void )
{
    static const char *const astrFields[] = { "profile", "smooth", "capped", "sweep", NULL };

    return astrFields;
}

void CLathe::ShapeToJson( IASLib::CObjectNode &oNode )
{
    Profile::Write( *oNode.putArray( "profile" ), m_oProfile );
    if ( m_bSmooth )
        RayJson::PutBool( oNode, "smooth", m_bSmooth );
    if ( m_bCapped )
        RayJson::PutBool( oNode, "capped", m_bCapped );
    if ( m_bPartial )
        RayJson::PutNumber( oNode, "sweep", m_nSweep * 180.0 / PI );
}

BOOL CLathe::ShapeFromJson( const IASLib::CJsonNode &oNode )
{
    FLT nSweep = m_nSweep * 180.0 / PI;

    if ( ! RayJson::GetBool( oNode, "smooth", m_bSmooth, FALSE ) ||
         ! RayJson::GetBool( oNode, "capped", m_bCapped, FALSE ) ||
         ! RayJson::GetNumber( oNode, "sweep", nSweep, FALSE ) )
        return FALSE;
    if ( ! ( nSweep > 0.0 ) || nSweep > 360.0 + 1e-9 )
        return RayJson::Fail( "sweep must be more than 0 and at most 360 degrees" );
    m_nSweep = ( nSweep >= 360.0 ) ? 2.0 * PI : nSweep * PI / 180.0;

    const IASLib::CJsonNode *pProfile = RayJson::Field( oNode, "profile", TRUE );

    if ( ! pProfile )
        return FALSE;

    RayJson::CWhere oWhere( "profile" );

    return Profile::Read( *pProfile, false, m_bSmooth ? true : false, 1, m_oProfile );
}

void CLathe::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CLathe::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
