/*************************************************************************
*   CCloth                                                               *
*                                                                        *
*   A sheet of cloth worked out before it is drawn. See Cloth.h.         *
*                                                                        *
*   The masses move by Verlet steps; the springs are kept as distances   *
*   between them, each pulled toward its rest length by its stiffness    *
*   (as position-based dynamics does), so a stiff cloth stays stable at  *
*   any step. Everything runs in a fixed order with no randomness, so    *
*   the same scene bakes the same cloth on every machine.                *
*                                                                        *
*   The "xpbd" solver (extended position-based dynamics, Macklin, Müller *
*   and Chentanez 2016) cuts each step into substeps of one Gauss-Seidel *
*   pass each ("small steps", Macklin et al. 2019): every constraint C   *
*   with compliance a moves its masses by dl = (-C - a~l) / (sum of      *
*   w|grad C|^2 + a~), a~ = a/h^2, so its stiffness is in physical units *
*   whatever the substep. Bending is the signed angle across each edge   *
*   of the mesh (Bridson, Marino and Fedkiw 2003), as atan2, so a flat   *
*   sheet has no 0/0 at rest, or Bergou et al.'s (2006) isometric        *
*   bending, a linear constraint per edge from cotangent weights.        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Cloth.h"
#include "LocalShape.h"
#include "Rays.h"
#include "Scene.h"
#include "SceneJson.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>


DYNAMIC_IMPLEMENTS( CCloth, "cloth" );

namespace
{
    thread_local std::vector<CCloth *>  t_apUnbaked;
    BOOL                                g_bSaveBaked = FALSE;

    struct SV3
    {
        double x, y, z;

        SV3( void ) : x( 0.0 ), y( 0.0 ), z( 0.0 ) {}
        SV3( double nX, double nY, double nZ ) : x( nX ), y( nY ), z( nZ ) {}
        SV3 operator +( const SV3 &o ) const { return SV3( x + o.x, y + o.y, z + o.z ); }
        SV3 operator -( const SV3 &o ) const { return SV3( x - o.x, y - o.y, z - o.z ); }
        SV3 operator *( double n ) const { return SV3( x * n, y * n, z * n ); }
        SV3 &operator +=( const SV3 &o ) { x += o.x; y += o.y; z += o.z; return *this; }
        SV3 &operator -=( const SV3 &o ) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    };

    double Dot( const SV3 &a, const SV3 &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    SV3 Cross( const SV3 &a, const SV3 &b ) { return SV3( a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x ); }
    double Length( const SV3 &a ) { return std::sqrt( Dot( a, a ) ); }
    SV3 FromVector( const CVector &o ) { CVector c( o ); return SV3( (double)c.GetX(), (double)c.GetY(), (double)c.GetZ() ); }
    CVector ToVector( const SV3 &a ) { return CVector( (FLT)a.x, (FLT)a.y, (FLT)a.z ); }

        // Smooth noise from -1 to 1 (gradient noise on a lattice of hashed
        // directions), the same on every machine.
    uint32_t Hash( int32_t nX, int32_t nY, int32_t nZ, uint32_t nSeed )
    {
        uint32_t n = (uint32_t)nX * 0x8da6b343u ^ (uint32_t)nY * 0xd8163841u ^ (uint32_t)nZ * 0xcb1ab31fu ^ nSeed * 0x9e3779b9u;

        n ^= n >> 15;
        n *= 0x2c1b3c6du;
        n ^= n >> 12;
        n *= 0x297a2d39u;
        n ^= n >> 15;
        return n;
    }

    double Gradient( uint32_t nHash, double nX, double nY, double nZ )
    {
            // One of the twelve edge directions of a cube.
        switch ( nHash % 12u )
        {
            case 0:  return  nX + nY;
            case 1:  return -nX + nY;
            case 2:  return  nX - nY;
            case 3:  return -nX - nY;
            case 4:  return  nX + nZ;
            case 5:  return -nX + nZ;
            case 6:  return  nX - nZ;
            case 7:  return -nX - nZ;
            case 8:  return  nY + nZ;
            case 9:  return -nY + nZ;
            case 10: return  nY - nZ;
            default: return -nY - nZ;
        }
    }

    double Fade( double t ) { return t * t * t * ( t * ( t * 6.0 - 15.0 ) + 10.0 ); }

    double Noise( double nX, double nY, double nZ, uint32_t nSeed )
    {
        double  nFloorX = std::floor( nX ), nFloorY = std::floor( nY ), nFloorZ = std::floor( nZ );
        int32_t nCellX = (int32_t)nFloorX, nCellY = (int32_t)nFloorY, nCellZ = (int32_t)nFloorZ;
        double  fx = nX - nFloorX, fy = nY - nFloorY, fz = nZ - nFloorZ;
        double  u = Fade( fx ), v = Fade( fy ), w = Fade( fz );
        double  anCorner[ 8 ];

        for ( int n = 0; n < 8; n++ )
        {
            int dx = n & 1, dy = ( n >> 1 ) & 1, dz = ( n >> 2 ) & 1;

            anCorner[ n ] = Gradient( Hash( nCellX + dx, nCellY + dy, nCellZ + dz, nSeed ), fx - dx, fy - dy, fz - dz );
        }

        double x00 = anCorner[ 0 ] + u * ( anCorner[ 1 ] - anCorner[ 0 ] );
        double x10 = anCorner[ 2 ] + u * ( anCorner[ 3 ] - anCorner[ 2 ] );
        double x01 = anCorner[ 4 ] + u * ( anCorner[ 5 ] - anCorner[ 4 ] );
        double x11 = anCorner[ 6 ] + u * ( anCorner[ 7 ] - anCorner[ 6 ] );
        double y0 = x00 + v * ( x10 - x00 );
        double y1 = x01 + v * ( x11 - x01 );

        return y0 + w * ( y1 - y0 );
    }

    struct SLink
    {
        int     nA;
        int     nB;
        double  nRest;
        int     nKind;          // 0 structural, 1 shear, 2 bend
    };

    const double AIR_DENSITY = 1.2;     // kg/m^3

    BOOL ReadPair( const IASLib::CJsonNode &oNode, const char *strKey, double anValue[ 2 ], BOOL bInteger, BOOL bRequired )
    {
        const IASLib::CJsonNode *pField = RayJson::Field( oNode, strKey, bRequired );

        if ( pField == NULL )
            return RayJson::GetError().empty() ? TRUE : FALSE;

        RayJson::CWhere oWhere( strKey );

        if ( ! pField->isArray() || pField->size() != 2 )
            return RayJson::Fail( "must be an array of two numbers" );
        for ( int n = 0; n < 2; n++ )
        {
            const IASLib::CJsonNode *pValue = pField->get( n );

            if ( pValue == NULL || ! pValue->isNumber() || ! std::isfinite( pValue->doubleValue() ) )
                return RayJson::Fail( "must be an array of two numbers" );
            anValue[ n ] = pValue->doubleValue();
            if ( bInteger && anValue[ n ] != std::floor( anValue[ n ] ) )
                return RayJson::Fail( "must be whole numbers" );
        }
        return TRUE;
    }
}


CCloth::CCloth( void ) :
    m_oPosition( 0.0, 0.0, 0.0 ),
    m_oShapeRotation( 0.0, 0.0, 0.0 ),
    m_nDensity( 0.15 ),
    m_nStretch( 1.0 ),
    m_nShear( 0.01 ),
    m_nBend( 0.001 ),
    m_nStrainLimit( 0.1 ),
    m_nCompress( 0.1 ),
    m_oGravity( 0.0, -9.81, 0.0 ),
    m_oWind( 0.0, 0.0, 0.0 ),
    m_nGust( 0.0 ),
    m_nGustScale( 1.0 ),
    m_nDrag( 1.0 ),
    m_nDamping( 0.1 ),
    m_nTime( 2.0 ),
    m_nStep( 1.0 / 300.0 ),
    m_nIterations( 8 ),
    m_nThickness( 0.005 ),
    m_nFriction( 0.5 ),
    m_bSelfCollision( TRUE ),
    m_bSmooth( TRUE ),
    m_strSolver( "pbd" ),
    m_strBending( "dihedral" ),
    m_nStretchCompliance( 1.0e-3 ),
    m_nShearCompliance( 1.0e3 ),
    m_nBendCompliance( 1.0e4 ),
    m_nRumple( 0.001 ),
    m_bEdgeContacts( TRUE ),
    m_bBakedGiven( FALSE )
{
    m_anSize[ 0 ] = m_anSize[ 1 ] = 1.0;
    m_anGrid[ 0 ] = m_anGrid[ 1 ] = 32;
}

CCloth::~CCloth( void )
{
}


std::vector<CCloth *> CCloth::TakeUnbaked( void )
{
    std::vector<CCloth *> apCloths;

    apCloths.swap( t_apUnbaked );
    return apCloths;
}

void CCloth::RestoreUnbaked( const std::vector<CCloth *> &apCloths )
{
    t_apUnbaked = apCloths;
}

void CCloth::SetSaveBaked( BOOL bSave )
{
    g_bSaveBaked = bSave;
}


void CCloth::Triangles( std::vector<int> &anFaces ) const
{
    int nX = m_anGrid[ 0 ];
    int nZ = m_anGrid[ 1 ];

    anFaces.clear();
    anFaces.reserve( (size_t)( nX - 1 ) * ( nZ - 1 ) * 6 );
    for ( int j = 0; j + 1 < nZ; j++ )
    {
        for ( int i = 0; i + 1 < nX; i++ )
        {
            int a = j * nX + i, b = a + 1, c = a + nX, d = c + 1;

                // Each square split along alternate diagonals, so the
                // folds don't all lean one way.
            if ( ( i + j ) & 1 )
            {
                anFaces.push_back( a ); anFaces.push_back( c ); anFaces.push_back( b );
                anFaces.push_back( b ); anFaces.push_back( c ); anFaces.push_back( d );
            }
            else
            {
                anFaces.push_back( a ); anFaces.push_back( c ); anFaces.push_back( d );
                anFaces.push_back( a ); anFaces.push_back( d ); anFaces.push_back( b );
            }
        }
    }
}

BOOL CCloth::BuildMesh( void )
{
    int                  nX = m_anGrid[ 0 ];
    int                  nZ = m_anGrid[ 1 ];
    std::vector<int>     anFaces;
    std::vector<FLT>     anUVs;

    Triangles( anFaces );
    anUVs.reserve( (size_t)nX * nZ * 2 );
    for ( int j = 0; j < nZ; j++ )
    {
        for ( int i = 0; i < nX; i++ )
        {
            anUVs.push_back( (FLT)i / (FLT)( nX - 1 ) );
            anUVs.push_back( (FLT)j / (FLT)( nZ - 1 ) );
        }
    }
    return SetGeometry( m_aoBaked, anFaces, m_bSmooth, TRUE, std::vector<CVector>(), anUVs );
}


BOOL CCloth::Bake( CScene *pScene, std::string &strError )
{
    const int    nX = m_anGrid[ 0 ];
    const int    nZ = m_anGrid[ 1 ];
    const int    nCount = nX * nZ;
    const double nDX = m_anSize[ 0 ] / ( nX - 1 );
    const double nDZ = m_anSize[ 1 ] / ( nZ - 1 );
    const double nToRadians = PI / 180.0;
    const SV3    oMove = FromVector( m_oPosition );
    CVector      oTurn( m_oShapeRotation );

        // The masses, flat, turned and placed.
    std::vector<SV3>  aoAt( (size_t)nCount );
    std::vector<char> abPinned( (size_t)nCount, 0 );

    for ( int j = 0; j < nZ; j++ )
    {
        for ( int i = 0; i < nX; i++ )
        {
            FLT anPoint[ 3 ] = { (FLT)( -0.5 * m_anSize[ 0 ] + i * nDX ), 0.0, (FLT)( -0.5 * m_anSize[ 1 ] + j * nDZ ) };

            CLocalShape::RotateXYZ( anPoint, oTurn.GetX() * nToRadians, oTurn.GetY() * nToRadians, oTurn.GetZ() * nToRadians );
            aoAt[ (size_t)( j * nX + i ) ] = SV3( (double)anPoint[ 0 ], (double)anPoint[ 1 ], (double)anPoint[ 2 ] ) + oMove;
        }
    }
    for ( const SPin &oPin : m_aoPins )
        abPinned[ (size_t)( oPin.nJ * nX + oPin.nI ) ] = 1;
    for ( int n = 0; n < ( m_strPinEdge.empty() ? 0 : ( m_strPinEdge == "back" || m_strPinEdge == "front" ? nX : nZ ) ); n++ )
    {
        int i = ( m_strPinEdge == "left" ) ? 0 : ( m_strPinEdge == "right" ) ? nX - 1 : n;
        int j = ( m_strPinEdge == "back" ) ? 0 : ( m_strPinEdge == "front" ) ? nZ - 1 : n;

        abPinned[ (size_t)( j * nX + i ) ] = 1;
    }

        // The springs, in a fixed order.
    std::vector<SLink> aoLinks;
    auto Link = [ & ]( int i0, int j0, int i1, int j1, int nKind )
    {
        if ( i1 < 0 || i1 >= nX || j1 < 0 || j1 >= nZ )
            return;

        SLink oLink;

        oLink.nA = j0 * nX + i0;
        oLink.nB = j1 * nX + i1;
        oLink.nRest = Length( aoAt[ (size_t)oLink.nB ] - aoAt[ (size_t)oLink.nA ] );
        oLink.nKind = nKind;
        aoLinks.push_back( oLink );
    };

    for ( int j = 0; j < nZ; j++ )
        for ( int i = 0; i < nX; i++ )
        {
            Link( i, j, i + 1, j, 0 );
            Link( i, j, i, j + 1, 0 );
        }
    for ( int j = 0; j < nZ; j++ )
        for ( int i = 0; i < nX; i++ )
        {
            Link( i, j, i + 1, j + 1, 1 );
            Link( i + 1, j, i, j + 1, 1 );
        }
    for ( int j = 0; j < nZ; j++ )
        for ( int i = 0; i < nX; i++ )
        {
            Link( i, j, i + 2, j, 2 );
            Link( i, j, i, j + 2, 2 );
        }

    const double nMass = m_nDensity * m_anSize[ 0 ] * m_anSize[ 1 ] / nCount;
    const double nStep = m_nStep;
    const BOOL   bXpbd = ( m_strSolver == "xpbd" );
    const int    nSubsteps = bXpbd ? m_nIterations : 1;
        // The time a velocity is measured over: a substep for xpbd.
    const double nDt = nStep / nSubsteps;

        // xpbd: the hinges, each edge two triangles share (its ends, then
        // the triangles' third corners), in a fixed order, with their
        // compliance and, for isometric bending, cotangent weights.
    struct SHinge
    {
        int     anAt[ 4 ];
        double  nCompliance;
        double  anK[ 4 ];
    };
    std::vector<SHinge>  aoHinges;
    std::vector<double>  anLinkCompliance;

    if ( bXpbd )
    {
        std::vector<int>                     anFaces;
        std::unordered_map< uint64_t, int >  oEdges;

        Triangles( anFaces );
        for ( size_t f = 0; f < anFaces.size() / 3; f++ )
        {
            for ( int e = 0; e < 3; e++ )
            {
                int      a = anFaces[ f * 3 + e ], b = anFaces[ f * 3 + ( e + 1 ) % 3 ], c = anFaces[ f * 3 + ( e + 2 ) % 3 ];
                uint64_t nKey = ( (uint64_t)(std::min)( a, b ) << 32 ) | (uint64_t)(std::max)( a, b );
                auto     itEdge = oEdges.find( nKey );

                if ( itEdge == oEdges.end() )
                {
                    oEdges[ nKey ] = (int)( f * 3 + e );
                    continue;
                }

                    // The first triangle's edge runs a to b; its third corner
                    // is c, and the second's is d.
                int     nFirst = itEdge->second;
                SHinge  oHinge;

                oHinge.anAt[ 0 ] = anFaces[ (size_t)nFirst ];
                oHinge.anAt[ 1 ] = anFaces[ (size_t)( nFirst - nFirst % 3 + ( nFirst % 3 + 1 ) % 3 ) ];
                oHinge.anAt[ 2 ] = anFaces[ (size_t)( nFirst - nFirst % 3 + ( nFirst % 3 + 2 ) % 3 ) ];
                oHinge.anAt[ 3 ] = c;

                const SV3 &x0 = aoAt[ (size_t)oHinge.anAt[ 0 ] ];
                const SV3 &x1 = aoAt[ (size_t)oHinge.anAt[ 1 ] ];
                const SV3 &x2 = aoAt[ (size_t)oHinge.anAt[ 2 ] ];
                const SV3 &x3 = aoAt[ (size_t)oHinge.anAt[ 3 ] ];
                double     nAreas = 0.5 * ( Length( Cross( x1 - x0, x2 - x0 ) ) + Length( Cross( x1 - x0, x3 - x0 ) ) );
                double     nEdge = Length( x1 - x0 );

                if ( ! ( nAreas > 0.0 ) || ! ( nEdge > 0.0 ) )
                    continue;
                    // A hinge's energy is (3 B |e|^2 / (A1 + A2)) theta^2 / 2
                    // (Grinspun et al. 2003), B the bending rigidity;
                    // isometric bending's is (3 B / (A1 + A2)) |K x|^2 / 2.
                if ( m_strBending == "isometric" )
                {
                    auto Cot = []( const SV3 &u, const SV3 &v ) -> double
                    {
                        double nCross = Length( Cross( u, v ) );

                        return ( nCross > 0.0 ) ? Dot( u, v ) / nCross : 0.0;
                    };
                    SV3    e0 = x1 - x0, e1 = x2 - x0, e2 = x3 - x0, e3 = x2 - x1, e4 = x3 - x1;
                    double c01 = Cot( e0, e1 ), c02 = Cot( e0, e2 ), c03 = Cot( e0 * -1.0, e3 ), c04 = Cot( e0 * -1.0, e4 );

                    oHinge.anK[ 0 ] = c03 + c04;
                    oHinge.anK[ 1 ] = c01 + c02;
                    oHinge.anK[ 2 ] = -c01 - c03;
                    oHinge.anK[ 3 ] = -c02 - c04;
                    oHinge.nCompliance = m_nBendCompliance * nAreas / 3.0;
                }
                else
                {
                    for ( int k = 0; k < 4; k++ )
                        oHinge.anK[ k ] = 0.0;
                    oHinge.nCompliance = m_nBendCompliance * nAreas / ( 3.0 * nEdge * nEdge );
                }
                aoHinges.push_back( oHinge );
            }
        }
        anLinkCompliance.resize( aoLinks.size() );
        for ( size_t n = 0; n < aoLinks.size(); n++ )
            anLinkCompliance[ n ] = ( aoLinks[ n ].nKind == 0 ) ? m_nStretchCompliance : m_nShearCompliance;

            // A real sheet is never quite flat, and a perfectly flat one
            // squeezed at its edge stays unbuckled, so each mass starts a
            // little off the plane (by up to rumple, the same on every
            // machine), the rest lengths and angles staying flat.
        if ( m_nRumple > 0.0 )
        {
            FLT anUp[ 3 ] = { 0.0, 1.0, 0.0 };

            CLocalShape::RotateXYZ( anUp, oTurn.GetX() * nToRadians, oTurn.GetY() * nToRadians, oTurn.GetZ() * nToRadians );

            SV3 oUp( (double)anUp[ 0 ], (double)anUp[ 1 ], (double)anUp[ 2 ] );

            for ( int j = 0; j < nZ; j++ )
                for ( int i = 0; i < nX; i++ )
                {
                    double nOff = (double)( Hash( i, j, 0, 7u ) & 0xffffu ) / 32767.5 - 1.0;

                    if ( ! abPinned[ (size_t)( j * nX + i ) ] )
                        aoAt[ (size_t)( j * nX + i ) ] += oUp * ( m_nRumple * nOff );
                }
        }
    }
    const int    nSteps = (int)std::ceil( m_nTime / nStep - 1e-9 );
        // A stiffness is the share of its stretch a spring takes back in
        // each 1/300 s; each pass of a step pulls it part of the way, so
        // the passes together do that whatever their number or the step.
    double anPull[ 3 ];
    double anStiffness[ 3 ] = { m_nStretch, m_nShear, m_nBend };

    for ( int k = 0; k < 3; k++ )
        anPull[ k ] = ( anStiffness[ k ] >= 1.0 ) ? 1.0 : 1.0 - std::pow( 1.0 - anStiffness[ k ], nStep * 300.0 / m_nIterations );

    const SV3    oGravity = FromVector( m_oGravity );
    const SV3    oWind = FromVector( m_oWind );
    const double nWindSpeed = Length( oWind );
    const double nKeep = ( m_nDamping * nDt < 1.0 ) ? 1.0 - m_nDamping * nDt : 0.0;
    const double nSelf = 0.6 * ( ( nDX < nDZ ) ? nDX : nDZ );
    const double nSelfDistance = ( nSelf > 2.0 * m_nThickness ) ? nSelf : 2.0 * m_nThickness;

    std::vector<SV3>  aoLast( aoAt );
    std::vector<SV3>  aoForce( (size_t)nCount );
    std::vector<SV3>  aoStart( (size_t)nCount );
    std::vector<SV3>  aoSolved( bXpbd ? (size_t)nCount : 0 );
    std::unordered_map< uint64_t, std::vector<int> > oCells;

    auto CellKey = [ & ]( int64_t nCX, int64_t nCY, int64_t nCZ ) -> uint64_t
    {
        return ( (uint64_t)( nCX & 0x1fffff ) << 42 ) | ( (uint64_t)( nCY & 0x1fffff ) << 21 ) | (uint64_t)( nCZ & 0x1fffff );
    };

        // xpbd: one substep, a prediction from the masses' speeds and the
        // forces on them, then every constraint once in a fixed order,
        // forward and backward on alternate substeps (symmetric
        // Gauss-Seidel), so the solve doesn't drift the cloth one way.
    std::vector<double> anLambda( aoLinks.size() + aoHinges.size() * 3 );
    const double        nTilde = 1.0 / ( nDt * nDt );
    const double        nInverse = 1.0 / nMass;
        // xpbd: the surface each mass last came to rest on (a point on it
        // and its normal), held as a constraint in every substep until the
        // mass leaves it, so the solve and the scene's objects don't fight.
    std::vector<SV3>    aoTouch( bXpbd ? (size_t)nCount : 0 );
    std::vector<SV3>    aoTouchNormal( bXpbd ? (size_t)nCount : 0 );
    std::vector<char>   abTouch( bXpbd ? (size_t)nCount : 0, 0 );
    auto XpbdSubstep = [ & ]( BOOL bBackward )
    {
        for ( int n = 0; n < nCount; n++ )
        {
            if ( abPinned[ (size_t)n ] )
                continue;

            SV3 oAccel = oGravity + aoForce[ (size_t)n ] * nInverse;
            SV3 oNext = aoAt[ (size_t)n ] + ( aoAt[ (size_t)n ] - aoLast[ (size_t)n ] ) * nKeep + oAccel * ( nDt * nDt );

            aoLast[ (size_t)n ] = aoAt[ (size_t)n ];
            aoAt[ (size_t)n ] = oNext;
        }
        for ( double &nLambda : anLambda )
            nLambda = 0.0;

            // The threads: C = |b - a| - rest.
        for ( size_t nOrder = 0; nOrder < aoLinks.size(); nOrder++ )
        {
            size_t       nLink = bBackward ? aoLinks.size() - 1 - nOrder : nOrder;
            const SLink &oLink = aoLinks[ nLink ];
            double       nWA = abPinned[ (size_t)oLink.nA ] ? 0.0 : nInverse;
            double       nWB = abPinned[ (size_t)oLink.nB ] ? 0.0 : nInverse;

            if ( nWA + nWB == 0.0 )
                continue;

            SV3    oSpan = aoAt[ (size_t)oLink.nB ] - aoAt[ (size_t)oLink.nA ];
            double nLength = Length( oSpan );

            if ( ! ( nLength > 0.0 ) )
                continue;

            double nC = nLength - oLink.nRest;
            double nAlpha = anLinkCompliance[ nLink ];

                // A squeezed thread gives way by compress.
            if ( nC < 0.0 )
            {
                if ( ! ( m_nCompress > 0.0 ) )
                    continue;
                nAlpha /= m_nCompress;
            }
            nAlpha *= nTilde;

            double nDelta = ( -nC - nAlpha * anLambda[ nLink ] ) / ( nWA + nWB + nAlpha );
            SV3    oFix = oSpan * ( nDelta / nLength );

            anLambda[ nLink ] += nDelta;
            aoAt[ (size_t)oLink.nA ] -= oFix * nWA;
            aoAt[ (size_t)oLink.nB ] += oFix * nWB;
        }

            // The bends.
        for ( size_t nOrder = 0; nOrder < aoHinges.size(); nOrder++ )
        {
            size_t        nHinge = bBackward ? aoHinges.size() - 1 - nOrder : nOrder;
            const SHinge &oHinge = aoHinges[ nHinge ];
            double        anW[ 4 ];
            double        nAlpha = oHinge.nCompliance * nTilde;
            double       *pLambda = &anLambda[ aoLinks.size() + nHinge * 3 ];

            for ( int k = 0; k < 4; k++ )
                anW[ k ] = abPinned[ (size_t)oHinge.anAt[ k ] ] ? 0.0 : nInverse;
            if ( anW[ 0 ] + anW[ 1 ] + anW[ 2 ] + anW[ 3 ] == 0.0 )
                continue;
            if ( m_strBending == "isometric" )
            {
                    // C = sum of K x, a vector, whose gradient for each
                    // mass is K times the identity.
                SV3    oC;
                double nSum = nAlpha;

                for ( int k = 0; k < 4; k++ )
                {
                    oC += aoAt[ (size_t)oHinge.anAt[ k ] ] * oHinge.anK[ k ];
                    nSum += anW[ k ] * oHinge.anK[ k ] * oHinge.anK[ k ];
                }
                if ( ! ( nSum > 0.0 ) )
                    continue;

                SV3 oDelta = ( oC * -1.0 - SV3( pLambda[ 0 ], pLambda[ 1 ], pLambda[ 2 ] ) * nAlpha ) * ( 1.0 / nSum );

                pLambda[ 0 ] += oDelta.x;
                pLambda[ 1 ] += oDelta.y;
                pLambda[ 2 ] += oDelta.z;
                for ( int k = 0; k < 4; k++ )
                    aoAt[ (size_t)oHinge.anAt[ k ] ] += oDelta * ( anW[ k ] * oHinge.anK[ k ] );
                continue;
            }

                // C = the signed angle between the triangles (flat at
                // rest), with Bridson et al.'s gradients.
            const SV3 &xa = aoAt[ (size_t)oHinge.anAt[ 0 ] ];
            const SV3 &xb = aoAt[ (size_t)oHinge.anAt[ 1 ] ];
            const SV3 &xc = aoAt[ (size_t)oHinge.anAt[ 2 ] ];
            const SV3 &xd = aoAt[ (size_t)oHinge.anAt[ 3 ] ];
            SV3        oEdge = xb - xa;
            SV3        oN1 = Cross( xa - xc, xb - xc );
            SV3        oN2 = Cross( xb - xd, xa - xd );
            double     nEdge = Length( oEdge );
            double     nN1 = Dot( oN1, oN1 );
            double     nN2 = Dot( oN2, oN2 );

            if ( ! ( nEdge > 0.0 ) || ! ( nN1 > 1e-30 ) || ! ( nN2 > 1e-30 ) )
                continue;

            double nAngle = std::atan2( Dot( Cross( oN1, oN2 ), oEdge ) / nEdge, Dot( oN1, oN2 ) );
            SV3    oS1 = oN1 * ( 1.0 / nN1 );
            SV3    oS2 = oN2 * ( 1.0 / nN2 );
            SV3    aoGrad[ 4 ];

                // The angle's gradient (the negative of Bridson's u).
            aoGrad[ 0 ] = ( oS1 * ( Dot( xc - xb, oEdge ) / nEdge ) + oS2 * ( Dot( xd - xb, oEdge ) / nEdge ) ) * -1.0;
            aoGrad[ 1 ] = oS1 * ( Dot( xc - xa, oEdge ) / nEdge ) + oS2 * ( Dot( xd - xa, oEdge ) / nEdge );
            aoGrad[ 2 ] = oS1 * -nEdge;
            aoGrad[ 3 ] = oS2 * -nEdge;

            double nSum = nAlpha;

            for ( int k = 0; k < 4; k++ )
                nSum += anW[ k ] * Dot( aoGrad[ k ], aoGrad[ k ] );
            if ( ! ( nSum > 0.0 ) )
                continue;

            double nDelta = ( -nAngle - nAlpha * pLambda[ 0 ] ) / nSum;

            pLambda[ 0 ] += nDelta;
            for ( int k = 0; k < 4; k++ )
                aoAt[ (size_t)oHinge.anAt[ k ] ] += aoGrad[ k ] * ( anW[ k ] * nDelta );
        }

            // The surfaces the masses rest on: a mass that went in is put
            // back out along the normal by as far as it went, d, and its
            // slide along the surface this substep is held when shorter
            // than friction times d and cut by that much when not (Coulomb
            // friction, as Macklin et al. 2014), so a weight pulling cloth
            // over an edge holds it there.
        for ( int n = 0; n < nCount; n++ )
        {
            if ( ! abTouch[ (size_t)n ] )
                continue;

            const SV3 &oNormal = aoTouchNormal[ (size_t)n ];
            double     nIn = m_nThickness - Dot( aoAt[ (size_t)n ] - aoTouch[ (size_t)n ], oNormal );

            if ( ! ( nIn > 0.0 ) )
                continue;

            SV3    oAt = aoAt[ (size_t)n ] + oNormal * nIn;
            SV3    oMoved = oAt - aoLast[ (size_t)n ];
            SV3    oSlide = oMoved - oNormal * Dot( oMoved, oNormal );
            double nSlide = Length( oSlide );
            double nHold = m_nFriction * nIn;

            oAt -= ( nSlide > nHold ) ? oSlide * ( nHold / nSlide ) : oSlide;
            aoAt[ (size_t)n ] = oAt;
        }
    };

        // xpbd: a span of cloth between two masses (a thread, or the
        // diagonal a square's triangles share) that cuts through one of the
        // scene's objects, as one whose ends rest on either side of a sharp
        // edge does. Where it goes in and comes out, the object's faces are
        // taken as flat; the span is lifted along the line halfway between
        // their normals until no point of it is nearer either face than
        // thickness, and its masses' last places move with it, so the lift
        // adds no speed.
    auto SceneNormal = [ & ]( CRay &oRay, const CVector &oHit, CObjects *pHit, const SV3 &oDirection ) -> SV3
    {
        SV3                         oNormal = oDirection * -1.0;
        BOOL                        bFlip = FALSE;
        CVector                     oSurface;
        CVector                     oPoint( oHit );
        CShadingRay                 oShading( oRay );
        int                         nFace = -1;
        CObjects                   *pPart = pHit->HitPart( oRay, bFlip, nFace );
        std::unique_ptr<CObjects>   pFace( ( nFace >= 0 ) ? pPart->MakePart( nFace ) : std::unique_ptr<CObjects>() );

        if ( pFace )
            pPart = pFace.get();
        if ( pPart->SurfaceNormal( oPoint, oSurface ) )
        {
            SV3    oGiven = FromVector( oSurface );
            double nGiven = Length( oGiven );

            if ( nGiven > 0.0 )
                oNormal = oGiven * ( ( Dot( oGiven, oDirection ) > 0.0 ) ? -1.0 / nGiven : 1.0 / nGiven );
        }
        return oNormal;
    };
        // The first surface from a toward b, nearer than b: its point and
        // its normal facing a.
    auto CrossesAt = [ & ]( const SV3 &a, const SV3 &b, SV3 &oAt, SV3 &oNormal ) -> BOOL
    {
        SV3    oSpan = b - a;
        double nSpan = Length( oSpan );

        if ( ! ( nSpan > 0.0 ) )
            return FALSE;

        CRay    oRay;
        CVector oHit;
        CVector oAlong = ToVector( oSpan );
        CVector oFrom = ToVector( a );

        oRay.CreateRay( oAlong, oFrom, 1.0, 0, 0 );

        CObjects *pHit = pScene->ClosestHit( oRay, oHit, this );

        if ( pHit == NULL )
            return FALSE;
        oAt = FromVector( oHit );
        if ( ! ( Length( oAt - a ) < nSpan ) )
            return FALSE;
        oNormal = SceneNormal( oRay, oHit, pHit, oSpan * ( 1.0 / nSpan ) );
        return TRUE;
    };
    auto LiftSpan = [ & ]( int nA, int nB )
    {
        if ( abPinned[ (size_t)nA ] && abPinned[ (size_t)nB ] )
            return;

        const SV3 a = aoAt[ (size_t)nA ];
        const SV3 b = aoAt[ (size_t)nB ];
        SV3       oIn, oInNormal, oOut, oOutNormal;

        if ( ! CrossesAt( a, b, oIn, oInNormal ) || ! CrossesAt( b, a, oOut, oOutNormal ) )
            return;

        SV3    oUp = oInNormal + oOutNormal;
        double nUp = Length( oUp );

        if ( ! ( nUp > 1e-6 ) )
            return;
        oUp = oUp * ( 1.0 / nUp );

        double nRise = (std::min)( Dot( oUp, oInNormal ), Dot( oUp, oOutNormal ) );

        if ( ! ( nRise > 0.1 ) )
            return;

            // How far the span's points are off each face: d1 and d2, each
            // a straight line along the span; its point nearest the edge is
            // where the larger of the two is least.
        double nIn0 = Dot( a - oIn, oInNormal ), nIn1 = Dot( b - oIn, oInNormal );
        double nOut0 = Dot( a - oOut, oOutNormal ), nOut1 = Dot( b - oOut, oOutNormal );
        double nLeast = (std::min)( (std::max)( nIn0, nOut0 ), (std::max)( nIn1, nOut1 ) );
        double nSlope = ( nIn1 - nIn0 ) - ( nOut1 - nOut0 );

        if ( nSlope != 0.0 )
        {
            double u = ( nOut0 - nIn0 ) / nSlope;

            if ( u > 0.0 && u < 1.0 )
                nLeast = (std::min)( nLeast, nIn0 + u * ( nIn1 - nIn0 ) );
        }
        if ( ! ( nLeast < m_nThickness ) )
            return;

        double nLift = (std::min)( ( m_nThickness - nLeast ) / nRise, Length( b - a ) );
        SV3    oLift = oUp * nLift;

        for ( int n : { nA, nB } )
        {
            if ( abPinned[ (size_t)n ] )
                continue;
            aoAt[ (size_t)n ] += oLift;
            aoLast[ (size_t)n ] += oLift;
        }
    };
    auto LiftSpans = [ & ]( void )
    {
        for ( int j = 0; j < nZ; j++ )
        {
            for ( int i = 0; i < nX; i++ )
            {
                int a = j * nX + i;

                if ( i + 1 < nX )
                    LiftSpan( a, a + 1 );
                if ( j + 1 < nZ )
                    LiftSpan( a, a + nX );
                if ( i + 1 < nX && j + 1 < nZ )
                {
                    if ( ( i + j ) & 1 )
                        LiftSpan( a + 1, a + nX );
                    else
                        LiftSpan( a, a + nX + 1 );
                }
            }
        }
    };

    for ( int nTick = 0; nTick < nSteps; nTick++ )
    {
        const double nNow = nTick * nStep;

            // The air on each triangle: drag against the wind there.
        for ( SV3 &oForce : aoForce )
            oForce = SV3();
        for ( int j = 0; j + 1 < nZ; j++ )
        {
            for ( int i = 0; i + 1 < nX; i++ )
            {
                int anTri[ 2 ][ 3 ] = { { j * nX + i, ( j + 1 ) * nX + i, ( j + 1 ) * nX + i + 1 },
                                        { j * nX + i, ( j + 1 ) * nX + i + 1, j * nX + i + 1 } };

                for ( int t = 0; t < 2; t++ )
                {
                    const SV3 &p0 = aoAt[ (size_t)anTri[ t ][ 0 ] ];
                    const SV3 &p1 = aoAt[ (size_t)anTri[ t ][ 1 ] ];
                    const SV3 &p2 = aoAt[ (size_t)anTri[ t ][ 2 ] ];
                    SV3        oArea = Cross( p1 - p0, p2 - p0 ) * 0.5;
                    double     nArea = Length( oArea );

                    if ( ! ( nArea > 0.0 ) )
                        continue;

                    SV3 oNormal = oArea * ( 1.0 / nArea );
                    SV3 oVelocity = ( ( p0 - aoLast[ (size_t)anTri[ t ][ 0 ] ] ) + ( p1 - aoLast[ (size_t)anTri[ t ][ 1 ] ] ) +
                                      ( p2 - aoLast[ (size_t)anTri[ t ][ 2 ] ] ) ) * ( 1.0 / ( 3.0 * nDt ) );
                    SV3 oAir = oWind;

                    if ( m_nGust > 0.0 && nWindSpeed > 0.0 )
                    {
                            // Eddies carried along by the wind.
                        SV3 oQ = ( ( p0 + p1 + p2 ) * ( 1.0 / 3.0 ) - oWind * nNow ) * ( 1.0 / m_nGustScale );
                        SV3 oEddy( Noise( oQ.x, oQ.y, oQ.z, 1u ), Noise( oQ.x, oQ.y, oQ.z, 2u ), Noise( oQ.x, oQ.y, oQ.z, 3u ) );

                        oAir += oEddy * ( m_nGust * nWindSpeed );
                    }

                    SV3    oRelative = oVelocity - oAir;
                    double nSpeed = Length( oRelative );
                    double nAcross = Dot( oRelative, oNormal );
                    SV3    oPush = oNormal * ( -0.5 * AIR_DENSITY * m_nDrag * nArea * nAcross * nSpeed / 3.0 );

                    for ( int c = 0; c < 3; c++ )
                        aoForce[ (size_t)anTri[ t ][ c ] ] += oPush;
                }
            }
        }

        if ( ! bXpbd )
        {
                // Verlet steps.
            for ( int n = 0; n < nCount; n++ )
            {
                aoStart[ (size_t)n ] = aoAt[ (size_t)n ];
                if ( abPinned[ (size_t)n ] )
                    continue;

                SV3 oAccel = oGravity + aoForce[ (size_t)n ] * ( 1.0 / nMass );
                SV3 oNext = aoAt[ (size_t)n ] + ( aoAt[ (size_t)n ] - aoLast[ (size_t)n ] ) * nKeep + oAccel * ( nStep * nStep );

                aoLast[ (size_t)n ] = aoAt[ (size_t)n ];
                aoAt[ (size_t)n ] = oNext;
            }

                // The springs.
            for ( int nPass = 0; nPass < m_nIterations; nPass++ )
            {
                for ( const SLink &oLink : aoLinks )
                {
                    double nWA = abPinned[ (size_t)oLink.nA ] ? 0.0 : 1.0;
                    double nWB = abPinned[ (size_t)oLink.nB ] ? 0.0 : 1.0;

                    if ( nWA + nWB == 0.0 )
                        continue;

                    SV3    oSpan = aoAt[ (size_t)oLink.nB ] - aoAt[ (size_t)oLink.nA ];
                    double nLength = Length( oSpan );

                    if ( ! ( nLength > 0.0 ) )
                        continue;

                        // Cloth gives way to a squeeze, buckling into folds rather than pushing back.
                    double nPullNow = anPull[ oLink.nKind ] * ( ( nLength < oLink.nRest && oLink.nKind != 2 ) ? m_nCompress : 1.0 );
                    SV3 oFix = oSpan * ( nPullNow * ( nLength - oLink.nRest ) / ( nLength * ( nWA + nWB ) ) );

                    aoAt[ (size_t)oLink.nA ] += oFix * nWA;
                    aoAt[ (size_t)oLink.nB ] -= oFix * nWB;
                }
            }

        }
        else
        {
            for ( int n = 0; n < nCount; n++ )
                aoStart[ (size_t)n ] = aoAt[ (size_t)n ];
            for ( int nSub = 0; nSub < nSubsteps; nSub++ )
                XpbdSubstep( ( ( nTick * nSubsteps + nSub ) & 1 ) ? TRUE : FALSE );
        }

            // xpbd measures speeds over a substep, so what the passes below
            // move a mass is added to its speed as over a whole step (as
            // pbd does), not eight times that.
        if ( bXpbd )
            aoSolved = aoAt;

            // Masses closer than they may come, pushed apart.
        if ( m_bSelfCollision )
        {
            oCells.clear();

            std::vector<int64_t> anCell( (size_t)nCount * 3 );

            for ( int n = 0; n < nCount; n++ )
            {
                anCell[ (size_t)n * 3 ] = (int64_t)std::floor( aoAt[ (size_t)n ].x / nSelfDistance );
                anCell[ (size_t)n * 3 + 1 ] = (int64_t)std::floor( aoAt[ (size_t)n ].y / nSelfDistance );
                anCell[ (size_t)n * 3 + 2 ] = (int64_t)std::floor( aoAt[ (size_t)n ].z / nSelfDistance );
                oCells[ CellKey( anCell[ (size_t)n * 3 ], anCell[ (size_t)n * 3 + 1 ], anCell[ (size_t)n * 3 + 2 ] ) ].push_back( n );
            }
            for ( int n = 0; n < nCount; n++ )
            {
                for ( int nNear = 0; nNear < 27; nNear++ )
                {
                    auto itCell = oCells.find( CellKey( anCell[ (size_t)n * 3 ] + nNear % 3 - 1, anCell[ (size_t)n * 3 + 1 ] + ( nNear / 3 ) % 3 - 1,
                                                        anCell[ (size_t)n * 3 + 2 ] + nNear / 9 - 1 ) );

                    if ( itCell == oCells.end() )
                        continue;
                    for ( int m : itCell->second )
                    {
                        if ( m <= n )
                            continue;

                        double nWA = abPinned[ (size_t)n ] ? 0.0 : 1.0;
                        double nWB = abPinned[ (size_t)m ] ? 0.0 : 1.0;
                        SV3    oSpan = aoAt[ (size_t)m ] - aoAt[ (size_t)n ];
                        double nLength = Length( oSpan );

                        if ( nWA + nWB == 0.0 || ! ( nLength < nSelfDistance ) || ! ( nLength > 0.0 ) )
                            continue;

                        SV3 oFix = oSpan * ( ( nLength - nSelfDistance ) / ( nLength * ( nWA + nWB ) ) );

                        aoAt[ (size_t)n ] += oFix * nWA;
                        aoAt[ (size_t)m ] -= oFix * nWB;
                    }
                }
            }
        }

            // No spring stretched past the limit.
        for ( const SLink &oLink : aoLinks )
        {
            if ( oLink.nKind != 0 )
                continue;

            double nWA = abPinned[ (size_t)oLink.nA ] ? 0.0 : 1.0;
            double nWB = abPinned[ (size_t)oLink.nB ] ? 0.0 : 1.0;
            SV3    oSpan = aoAt[ (size_t)oLink.nB ] - aoAt[ (size_t)oLink.nA ];
            double nLength = Length( oSpan );
            double nMost = oLink.nRest * ( 1.0 + m_nStrainLimit );

            if ( nWA + nWB == 0.0 || ! ( nLength > nMost ) )
                continue;

            SV3 oFix = oSpan * ( ( nLength - nMost ) / ( nLength * ( nWA + nWB ) ) );

            aoAt[ (size_t)oLink.nA ] += oFix * nWA;
            aoAt[ (size_t)oLink.nB ] -= oFix * nWB;
        }

        if ( bXpbd )
        {
            const double nShare = 1.0 - nDt / nStep;

                // A mass that has left its surface lets go of it.
            for ( int n = 0; n < nCount; n++ )
                if ( abTouch[ (size_t)n ] && Dot( aoAt[ (size_t)n ] - aoTouch[ (size_t)n ], aoTouchNormal[ (size_t)n ] ) > 2.0 * m_nThickness )
                    abTouch[ (size_t)n ] = 0;

            for ( int n = 0; n < nCount; n++ )
                aoLast[ (size_t)n ] += ( aoAt[ (size_t)n ] - aoSolved[ (size_t)n ] ) * nShare;
        }

            // The scene's objects: a mass whose move this step crosses a
            // surface stops thickness short of it, and keeps only what is
            // left of its speed along it after friction. (These rays bake
            // the scene, so they aren't counted with a render's.)
        if ( pScene != NULL )
        {
            for ( int n = 0; n < nCount; n++ )
            {
                if ( abPinned[ (size_t)n ] )
                    continue;

                SV3    oMove = aoAt[ (size_t)n ] - aoStart[ (size_t)n ];
                double nMove = Length( oMove );

                if ( ! ( nMove > 0.0 ) )
                    continue;

                CVector oFrom = ToVector( aoStart[ (size_t)n ] );
                CVector oAlong = ToVector( oMove * ( ( nMove + m_nThickness ) / nMove ) );
                CRay    oRay;
                CVector oHit;

                oRay.CreateRay( oAlong, oFrom, 1.0, 0, 0 );

                CObjects *pHit = pScene->ClosestHit( oRay, oHit, this );

                if ( pHit == NULL )
                    continue;

                SV3     oDirection = oMove * ( 1.0 / nMove );
                SV3     oNormal = oDirection * -1.0;
                BOOL    bFlip = FALSE;
                CVector oSurface;
                CVector oPoint( oHit );

                    // The part hit (a mesh's face is made for it), asked
                    // with this ray as the one being shaded, where the hit
                    // is recorded.
                CShadingRay                 oShading( oRay );
                int                         nFace = -1;
                CObjects                   *pPart = pHit->HitPart( oRay, bFlip, nFace );
                std::unique_ptr<CObjects>   pFace( ( nFace >= 0 ) ? pPart->MakePart( nFace ) : std::unique_ptr<CObjects>() );

                if ( pFace )
                    pPart = pFace.get();
                if ( pPart->SurfaceNormal( oPoint, oSurface ) )
                {
                    SV3    oGiven = FromVector( oSurface );
                    double nGiven = Length( oGiven );

                    if ( nGiven > 0.0 )
                        oNormal = oGiven * ( ( Dot( oGiven, oDirection ) > 0.0 ) ? -1.0 / nGiven : 1.0 / nGiven );
                }

                SV3 oVelocity = ( aoAt[ (size_t)n ] - aoLast[ (size_t)n ] ) * ( 1.0 / nDt );
                SV3 oAcross = oNormal * Dot( oVelocity, oNormal );

                if ( bXpbd )
                {
                        // Pushed out along the normal as far as it went in, with
                        // no speed into the surface, and held there (with
                        // friction) from the next substep on. (Put back where
                        // its path crossed, as pbd does, the whole substep's
                        // solve would be undone, and its stiff threads would
                        // shake.)
                    SV3    oSurface = FromVector( oHit );
                    double nIn = m_nThickness - Dot( aoAt[ (size_t)n ] - oSurface, oNormal );

                    if ( nIn > 0.0 )
                        aoAt[ (size_t)n ] += oNormal * nIn;
                    if ( Dot( oVelocity, oNormal ) < 0.0 )
                        aoLast[ (size_t)n ] = aoAt[ (size_t)n ] - ( oVelocity - oAcross ) * nDt;
                    aoTouch[ (size_t)n ] = oSurface;
                    aoTouchNormal[ (size_t)n ] = oNormal;
                    abTouch[ (size_t)n ] = 1;
                    continue;
                }

                SV3 oAlongSurface = ( oVelocity - oAcross ) * ( 1.0 - m_nFriction );

                aoAt[ (size_t)n ] = FromVector( oHit ) + oNormal * m_nThickness;
                aoLast[ (size_t)n ] = aoAt[ (size_t)n ] - oAlongSurface * nDt;
            }

                // xpbd: the cloth between the masses. Only the masses are
                // kept off the scene's objects, so a thread or a triangle's
                // diagonal whose ends rest on either side of a sharp edge
                // (a table's rim) cuts across it, and the edge shows through
                // the cloth. Each such span is lifted clear, thickness off
                // both faces it crosses, without speeding it up.
            if ( bXpbd && m_bEdgeContacts )
                LiftSpans();
        }
    }

    for ( const SV3 &oAt : aoAt )
    {
        if ( ! std::isfinite( oAt.x ) || ! std::isfinite( oAt.y ) || ! std::isfinite( oAt.z ) )
        {
            strError = "blew up: give it a shorter step";
            return FALSE;
        }
    }
    m_aoBaked.resize( (size_t)nCount );
    for ( int n = 0; n < nCount; n++ )
        m_aoBaked[ (size_t)n ] = ToVector( aoAt[ (size_t)n ] );
    if ( ! BuildMesh() )
    {
        m_aoBaked.clear();
        strError = "made a bad mesh";
        return FALSE;
    }
    return TRUE;
}


void CCloth::ToJson( IASLib::CObjectNode &oNode )
{
    oNode.putArray( "size" )->add( (double)m_anSize[ 0 ] )->add( (double)m_anSize[ 1 ] );
    oNode.putArray( "grid" )->add( m_anGrid[ 0 ] )->add( m_anGrid[ 1 ] );
    RayJson::PutVector( oNode, "position", m_oPosition );
    if ( m_oShapeRotation.GetX() != 0.0 || m_oShapeRotation.GetY() != 0.0 || m_oShapeRotation.GetZ() != 0.0 )
        RayJson::PutVector( oNode, "rotation", m_oShapeRotation );
    if ( ! m_aoPins.empty() )
    {
        IASLib::CArrayNode *pPins = oNode.putArray( "pins" );

        for ( const SPin &oPin : m_aoPins )
            pPins->addArray()->add( oPin.nI )->add( oPin.nJ );
    }
    if ( ! m_strPinEdge.empty() )
        oNode.put( "pinEdge", m_strPinEdge.c_str() );
    if ( m_nDensity != 0.15 )
        RayJson::PutNumber( oNode, "density", m_nDensity );
    if ( m_nStretch != 1.0 )
        RayJson::PutNumber( oNode, "stretch", m_nStretch );
    if ( m_nShear != 0.01 )
        RayJson::PutNumber( oNode, "shear", m_nShear );
    if ( m_nBend != 0.001 )
        RayJson::PutNumber( oNode, "bend", m_nBend );
    if ( m_nStrainLimit != 0.1 )
        RayJson::PutNumber( oNode, "strainLimit", m_nStrainLimit );
    if ( m_nCompress != 0.1 )
        RayJson::PutNumber( oNode, "compress", m_nCompress );
    if ( m_oGravity.GetX() != 0.0 || m_oGravity.GetY() != -9.81 || m_oGravity.GetZ() != 0.0 )
        RayJson::PutVector( oNode, "gravity", m_oGravity );
    if ( m_oWind.GetX() != 0.0 || m_oWind.GetY() != 0.0 || m_oWind.GetZ() != 0.0 )
        RayJson::PutVector( oNode, "wind", m_oWind );
    if ( m_nGust != 0.0 )
        RayJson::PutNumber( oNode, "gust", m_nGust );
    if ( m_nGustScale != 1.0 )
        RayJson::PutNumber( oNode, "gustScale", m_nGustScale );
    if ( m_nDrag != 1.0 )
        RayJson::PutNumber( oNode, "drag", m_nDrag );
    if ( m_nDamping != 0.1 )
        RayJson::PutNumber( oNode, "damping", m_nDamping );
    if ( m_nTime != 2.0 )
        RayJson::PutNumber( oNode, "time", m_nTime );
    if ( m_nStep != 1.0 / 300.0 )
        RayJson::PutNumber( oNode, "step", m_nStep );
    if ( m_nIterations != 8 )
        oNode.put( "iterations", m_nIterations );
    if ( m_nThickness != 0.005 )
        RayJson::PutNumber( oNode, "thickness", m_nThickness );
    if ( m_nFriction != 0.5 )
        RayJson::PutNumber( oNode, "friction", m_nFriction );
    if ( ! m_bSelfCollision )
        RayJson::PutBool( oNode, "selfCollision", m_bSelfCollision );
    if ( ! m_bSmooth )
        RayJson::PutBool( oNode, "smooth", m_bSmooth );
    if ( ! m_bEdgeContacts )
        RayJson::PutBool( oNode, "edgeContacts", m_bEdgeContacts );
    if ( m_strSolver != "pbd" )
        oNode.put( "solver", m_strSolver.c_str() );
    if ( m_strBending != "dihedral" )
        oNode.put( "bending", m_strBending.c_str() );
    if ( m_nStretchCompliance != 1.0e-3 )
        RayJson::PutNumber( oNode, "stretchCompliance", m_nStretchCompliance );
    if ( m_nShearCompliance != 1.0e3 )
        RayJson::PutNumber( oNode, "shearCompliance", m_nShearCompliance );
    if ( m_nBendCompliance != 1.0e4 )
        RayJson::PutNumber( oNode, "bendCompliance", m_nBendCompliance );
    if ( m_nRumple != 0.001 )
        RayJson::PutNumber( oNode, "rumple", m_nRumple );
    RayJson::PutColor( oNode, "color", m_oColor );
    m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
    BumpToJson( oNode );
    if ( ! m_aoBaked.empty() && ( RayJson::EmbeddingData() || g_bSaveBaked || m_bBakedGiven ) )
    {
        IASLib::CArrayNode *pBaked = oNode.putArray( "baked" );

        for ( const CVector &oAt : m_aoBaked )
            RayJson::AddVector( *pBaked, oAt );
    }
}

BOOL CCloth::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "size", "grid", "position", "rotation", "pins", "pinEdge", "density", "stretch", "shear", "bend",
                                              "strainLimit", "compress", "gravity", "wind", "gust", "gustScale", "drag", "damping", "time", "step",
                                              "iterations", "thickness", "friction", "selfCollision", "smooth", "edgeContacts", "solver", "bending",
                                              "stretchCompliance", "shearCompliance", "bendCompliance", "rumple", "color", "materials", "bump",
                                              "baked", NULL };
    double anSize[ 2 ] = { m_anSize[ 0 ], m_anSize[ 1 ] };
    double anGrid[ 2 ] = { (double)m_anGrid[ 0 ], (double)m_anGrid[ 1 ] };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! ReadPair( oNode, "size", anSize, FALSE, TRUE ) ||
         ! ReadPair( oNode, "grid", anGrid, TRUE, FALSE ) ||
         ! RayJson::GetVector( oNode, "position", m_oPosition, FALSE ) ||
         ! RayJson::GetVector( oNode, "rotation", m_oShapeRotation, FALSE ) ||
         ! RayJson::GetString( oNode, "pinEdge", m_strPinEdge, FALSE ) ||
         ! RayJson::GetNumber( oNode, "density", m_nDensity, FALSE ) ||
         ! RayJson::GetNumber( oNode, "stretch", m_nStretch, FALSE ) ||
         ! RayJson::GetNumber( oNode, "shear", m_nShear, FALSE ) ||
         ! RayJson::GetNumber( oNode, "bend", m_nBend, FALSE ) ||
         ! RayJson::GetNumber( oNode, "strainLimit", m_nStrainLimit, FALSE ) ||
         ! RayJson::GetNumber( oNode, "compress", m_nCompress, FALSE ) ||
         ! RayJson::GetVector( oNode, "gravity", m_oGravity, FALSE ) ||
         ! RayJson::GetVector( oNode, "wind", m_oWind, FALSE ) ||
         ! RayJson::GetNumber( oNode, "gust", m_nGust, FALSE ) ||
         ! RayJson::GetNumber( oNode, "gustScale", m_nGustScale, FALSE ) ||
         ! RayJson::GetNumber( oNode, "drag", m_nDrag, FALSE ) ||
         ! RayJson::GetNumber( oNode, "damping", m_nDamping, FALSE ) ||
         ! RayJson::GetNumber( oNode, "time", m_nTime, FALSE ) ||
         ! RayJson::GetNumber( oNode, "step", m_nStep, FALSE ) ||
         ! RayJson::GetInt( oNode, "iterations", m_nIterations, 1, 200, FALSE ) ||
         ! RayJson::GetNumber( oNode, "thickness", m_nThickness, FALSE ) ||
         ! RayJson::GetNumber( oNode, "friction", m_nFriction, FALSE ) ||
         ! RayJson::GetBool( oNode, "selfCollision", m_bSelfCollision, FALSE ) ||
         ! RayJson::GetBool( oNode, "smooth", m_bSmooth, FALSE ) ||
         ! RayJson::GetBool( oNode, "edgeContacts", m_bEdgeContacts, FALSE ) ||
         ! RayJson::GetString( oNode, "solver", m_strSolver, FALSE ) ||
         ! RayJson::GetString( oNode, "bending", m_strBending, FALSE ) ||
         ! RayJson::GetNumber( oNode, "stretchCompliance", m_nStretchCompliance, FALSE ) ||
         ! RayJson::GetNumber( oNode, "shearCompliance", m_nShearCompliance, FALSE ) ||
         ! RayJson::GetNumber( oNode, "bendCompliance", m_nBendCompliance, FALSE ) ||
         ! RayJson::GetNumber( oNode, "rumple", m_nRumple, FALSE ) ||
         ! RayJson::GetColor( oNode, "color", m_oColor, FALSE ) ||
         ! m_oMaterials.FromJson( oNode, "materials" ) ||
         ! BumpFromJson( oNode ) )
        return FALSE;
    if ( ! ( anSize[ 0 ] > 0.0 ) || ! ( anSize[ 1 ] > 0.0 ) )
        return RayJson::Fail( "size must be more than 0 both ways" );
    if ( anGrid[ 0 ] < 2 || anGrid[ 1 ] < 2 || anGrid[ 0 ] > 1000 || anGrid[ 1 ] > 1000 || anGrid[ 0 ] * anGrid[ 1 ] > 250000 )
        return RayJson::Fail( "grid must be from 2 to 1000 masses each way, and 250000 in all" );
    m_anSize[ 0 ] = anSize[ 0 ];
    m_anSize[ 1 ] = anSize[ 1 ];
    m_anGrid[ 0 ] = (int)anGrid[ 0 ];
    m_anGrid[ 1 ] = (int)anGrid[ 1 ];
    if ( ! m_strPinEdge.empty() && m_strPinEdge != "back" && m_strPinEdge != "front" && m_strPinEdge != "left" && m_strPinEdge != "right" )
        return RayJson::Fail( "pinEdge must be \"back\", \"front\", \"left\" or \"right\"" );
    if ( m_nDensity <= 0.0 )
        return RayJson::Fail( "density must be more than 0" );
    if ( m_nStretch < 0.0 || m_nStretch > 1.0 || m_nShear < 0.0 || m_nShear > 1.0 || m_nBend < 0.0 || m_nBend > 1.0 )
        return RayJson::Fail( "stretch, shear and bend must be from 0 to 1" );
    if ( m_nCompress < 0.0 || m_nCompress > 1.0 )
        return RayJson::Fail( "compress must be from 0 to 1" );
    if ( m_nStrainLimit < 0.0 )
        return RayJson::Fail( "strainLimit must be at least 0" );
    if ( m_nGust < 0.0 || m_nDrag < 0.0 || m_nDamping < 0.0 )
        return RayJson::Fail( "gust, drag and damping must be at least 0" );
    if ( ! ( m_nGustScale > 0.0 ) )
        return RayJson::Fail( "gustScale must be more than 0" );
    if ( m_nTime < 0.0 || ! ( m_nStep > 0.0 ) || m_nTime / m_nStep > 1.0e6 )
        return RayJson::Fail( "time must be at least 0 and step more than 0, with no more than a million steps" );
    if ( m_nThickness < 0.0 )
        return RayJson::Fail( "thickness must be at least 0" );
    if ( m_nFriction < 0.0 || m_nFriction > 1.0 )
        return RayJson::Fail( "friction must be from 0 to 1" );
    if ( m_strSolver != "pbd" && m_strSolver != "xpbd" )
        return RayJson::Fail( "solver must be \"pbd\" or \"xpbd\"" );
    if ( m_strBending != "dihedral" && m_strBending != "isometric" )
        return RayJson::Fail( "bending must be \"dihedral\" or \"isometric\"" );
    if ( m_nStretchCompliance < 0.0 || m_nShearCompliance < 0.0 || m_nBendCompliance < 0.0 || m_nRumple < 0.0 )
        return RayJson::Fail( "stretchCompliance, shearCompliance, bendCompliance and rumple must be at least 0" );

    m_aoPins.clear();

    const IASLib::CJsonNode *pPins = oNode.get( "pins" );

    if ( pPins )
    {
        RayJson::CWhere oWhere( "pins" );

        if ( ! pPins->isArray() )
            return RayJson::Fail( "must be a list of [i, j] places on the grid" );
        for ( int n = 0; n < pPins->size(); n++ )
        {
            RayJson::CWhere          oElement( "", n );
            const IASLib::CJsonNode *pPin = pPins->get( n );
            int                      anAt[ 2 ];

            if ( ! pPin->isArray() || pPin->size() != 2 )
                return RayJson::Fail( "must be [i, j], a place on the grid" );
            for ( int k = 0; k < 2; k++ )
            {
                const IASLib::CJsonNode *pValue = pPin->get( k );
                double                   nValue = ( pValue && pValue->isNumber() ) ? pValue->doubleValue() : -1.0;

                if ( ! ( nValue >= 0.0 && nValue < m_anGrid[ k ] && nValue == std::floor( nValue ) ) )
                    return RayJson::Fail( "must be [i, j], whole numbers on the grid (from 0 to one less than its masses each way)" );
                anAt[ k ] = (int)nValue;
            }

            SPin oPin;

            oPin.nI = anAt[ 0 ];
            oPin.nJ = anAt[ 1 ];
            m_aoPins.push_back( oPin );
        }
    }

    m_aoBaked.clear();
    m_bBakedGiven = FALSE;

    const IASLib::CJsonNode *pBaked = oNode.get( "baked" );

    if ( pBaked )
    {
        RayJson::CWhere oWhere( "baked" );

        if ( ! pBaked->isArray() || pBaked->size() != m_anGrid[ 0 ] * m_anGrid[ 1 ] )
            return RayJson::Fail( "must be a list of " + std::to_string( m_anGrid[ 0 ] * m_anGrid[ 1 ] ) + " points, one for each mass" );

        std::vector<CVector> aoBaked( (size_t)pBaked->size() );

        for ( int n = 0; n < pBaked->size(); n++ )
        {
            RayJson::CWhere oElement( "", n );

            if ( ! RayJson::ToVector( *pBaked->get( n ), aoBaked[ (size_t)n ] ) )
                return FALSE;
        }
        m_aoBaked.swap( aoBaked );
        m_bBakedGiven = TRUE;
        if ( ! BuildMesh() )
            return RayJson::Fail( "makes a bad mesh" );
    }
    else
        t_apUnbaked.push_back( this );
    return TRUE;
}
