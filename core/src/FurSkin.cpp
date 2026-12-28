/*************************************************************************
*   CFurSkin: how a skin that bends carries its fur. See FurSkin.h.      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "FurSkin.h"

#include <cmath>
#include <map>
#include <tuple>

namespace
{
        // Two unit directions along a face and its normal; how long the
        // cross of its edges is (0: it has no surface).
    double AxesOf( const double anA[ 3 ], const double anB[ 3 ], const double anC[ 3 ], double aanAxes[ 3 ][ 3 ], double aanEdges[ 2 ][ 3 ] )
    {
        double *u = aanAxes[ 0 ], *v = aanAxes[ 1 ], *n = aanAxes[ 2 ];

        for ( int c = 0; c < 3; c++ )
        {
            aanEdges[ 0 ][ c ] = anB[ c ] - anA[ c ];
            aanEdges[ 1 ][ c ] = anC[ c ] - anA[ c ];
        }

        const double *a = aanEdges[ 0 ], *b = aanEdges[ 1 ];
        double        nAcross, nLong;

        n[ 0 ] = ( a[ 1 ] * b[ 2 ] ) - ( a[ 2 ] * b[ 1 ] );
        n[ 1 ] = ( a[ 2 ] * b[ 0 ] ) - ( a[ 0 ] * b[ 2 ] );
        n[ 2 ] = ( a[ 0 ] * b[ 1 ] ) - ( a[ 1 ] * b[ 0 ] );
        nAcross = sqrt( ( n[ 0 ] * n[ 0 ] ) + ( n[ 1 ] * n[ 1 ] ) + ( n[ 2 ] * n[ 2 ] ) );
        nLong = sqrt( ( a[ 0 ] * a[ 0 ] ) + ( a[ 1 ] * a[ 1 ] ) + ( a[ 2 ] * a[ 2 ] ) );
        if ( ! ( nAcross > 0.0 ) || ! ( nLong > 0.0 ) )
            return 0.0;
        for ( int c = 0; c < 3; c++ )
        {
            n[ c ] /= nAcross;
            u[ c ] = a[ c ] / nLong;
        }
        v[ 0 ] = ( n[ 1 ] * u[ 2 ] ) - ( n[ 2 ] * u[ 1 ] );
        v[ 1 ] = ( n[ 2 ] * u[ 0 ] ) - ( n[ 0 ] * u[ 2 ] );
        v[ 2 ] = ( n[ 0 ] * u[ 1 ] ) - ( n[ 1 ] * u[ 0 ] );
        return nAcross;
    }

    double Dot( const double a[ 3 ], const double b[ 3 ] ) { return ( a[ 0 ] * b[ 0 ] ) + ( a[ 1 ] * b[ 1 ] ) + ( a[ 2 ] * b[ 2 ] ); }

        // A rotation matrix as a quaternion (w, x, y, z).
    void QuaternionOf( const double m[ 3 ][ 3 ], double q[ 4 ] )
    {
        double nTrace = m[ 0 ][ 0 ] + m[ 1 ][ 1 ] + m[ 2 ][ 2 ];

        if ( nTrace > 0.0 )
        {
            double s = 2.0 * sqrt( 1.0 + nTrace );

            q[ 0 ] = 0.25 * s;
            q[ 1 ] = ( m[ 2 ][ 1 ] - m[ 1 ][ 2 ] ) / s;
            q[ 2 ] = ( m[ 0 ][ 2 ] - m[ 2 ][ 0 ] ) / s;
            q[ 3 ] = ( m[ 1 ][ 0 ] - m[ 0 ][ 1 ] ) / s;
            return;
        }

        int    i = ( m[ 1 ][ 1 ] > m[ 0 ][ 0 ] ) ? 1 : 0;

        i = ( m[ 2 ][ 2 ] > m[ i ][ i ] ) ? 2 : i;

        int    j = ( i + 1 ) % 3, k = ( i + 2 ) % 3;
        double s = 2.0 * sqrt( (std::max)( 1e-300, 1.0 + m[ i ][ i ] - m[ j ][ j ] - m[ k ][ k ] ) );

        q[ 0 ] = ( m[ k ][ j ] - m[ j ][ k ] ) / s;
        q[ 1 + i ] = 0.25 * s;
        q[ 1 + j ] = ( m[ j ][ i ] + m[ i ][ j ] ) / s;
        q[ 1 + k ] = ( m[ k ][ i ] + m[ i ][ k ] ) / s;
    }

        // Adds nShare of a turn to a sum of them; q and -q are the same turn.
    void AddTurn( double anSum[ 4 ], const double q[ 4 ], double nShare )
    {
        double nSame = ( anSum[ 0 ] * q[ 0 ] ) + ( anSum[ 1 ] * q[ 1 ] ) + ( anSum[ 2 ] * q[ 2 ] ) + ( anSum[ 3 ] * q[ 3 ] );

        if ( nSame < 0.0 )
            nShare = -nShare;
        for ( int c = 0; c < 4; c++ )
            anSum[ c ] += q[ c ] * nShare;
    }

    void Unit( double q[ 4 ] )
    {
        double nLong = sqrt( ( q[ 0 ] * q[ 0 ] ) + ( q[ 1 ] * q[ 1 ] ) + ( q[ 2 ] * q[ 2 ] ) + ( q[ 3 ] * q[ 3 ] ) );

        if ( nLong > 0.0 )
        {
            for ( int c = 0; c < 4; c++ )
                q[ c ] /= nLong;
            return;
        }
        q[ 0 ] = 1.0;
        q[ 1 ] = q[ 2 ] = q[ 3 ] = 0.0;
    }
}

CFurSkin::CFurSkin( const CMesh::SGeometry &oRest ) : m_anCorners( oRest.anKept ), m_anSame( oRest.aoVertices.size() ), m_aoFaces( oRest.anKept.size() / 3 )
{
    std::map<std::tuple<FLT, FLT, FLT>, int> oPlaces;

    for ( size_t n = 0; n < m_anSame.size(); n++ )
    {
        CVector oAt( oRest.aoVertices[ n ] );

        m_anSame[ n ] = oPlaces.insert( std::make_pair( std::make_tuple( oAt.GetX(), oAt.GetY(), oAt.GetZ() ), (int)n ) ).first->second;
    }
    for ( size_t nFace = 0; nFace < m_aoFaces.size(); nFace++ )
    {
        SFace  &oFace = m_aoFaces[ nFace ];
        double  aanAt[ 3 ][ 3 ], aanEdges[ 2 ][ 3 ];

        for ( int k = 0; k < 3; k++ )
        {
            CVector oAt( oRest.aoVertices[ (size_t)m_anCorners[ ( nFace * 3 ) + k ] ] );

            aanAt[ k ][ 0 ] = oAt.GetX();
            aanAt[ k ][ 1 ] = oAt.GetY();
            aanAt[ k ][ 2 ] = oAt.GetZ();
        }
        for ( int c = 0; c < 4; c++ )
            oFace.anInverse[ c ] = 0.0;
        if ( ! ( AxesOf( aanAt[ 0 ], aanAt[ 1 ], aanAt[ 2 ], oFace.aanAxes, aanEdges ) > 0.0 ) )
            continue;

            // Its edges are (a, 0) and (b, d) along the axes.
        double a = Dot( aanEdges[ 0 ], oFace.aanAxes[ 0 ] );
        double b = Dot( aanEdges[ 1 ], oFace.aanAxes[ 0 ] );
        double d = Dot( aanEdges[ 1 ], oFace.aanAxes[ 1 ] );

        oFace.anInverse[ 0 ] = 1.0 / a;
        oFace.anInverse[ 1 ] = -b / ( a * d );
        oFace.anInverse[ 3 ] = 1.0 / d;
    }
}

void CFurSkin::Bend( const std::vector<CVector> &aoVertices, SBent &oBent ) const
{
    oBent.anAt.resize( aoVertices.size() * 3 );
    oBent.anTurn.assign( aoVertices.size() * 4, 0.0 );
    for ( size_t n = 0; n < aoVertices.size(); n++ )
    {
        CVector oAt( aoVertices[ n ] );

        oBent.anAt[ ( n * 3 ) ] = oAt.GetX();
        oBent.anAt[ ( n * 3 ) + 1 ] = oAt.GetY();
        oBent.anAt[ ( n * 3 ) + 2 ] = oAt.GetZ();
    }
    for ( size_t nFace = 0; nFace < m_aoFaces.size(); nFace++ )
    {
        const SFace    &oFace = m_aoFaces[ nFace ];
        const int      *pnCorner = &m_anCorners[ nFace * 3 ];
        double          aanAxes[ 3 ][ 3 ], aanEdges[ 2 ][ 3 ], aanTurn[ 3 ][ 3 ], q[ 4 ];
        double          nAcross = AxesOf( &oBent.anAt[ (size_t)pnCorner[ 0 ] * 3 ], &oBent.anAt[ (size_t)pnCorner[ 1 ] * 3 ],
                                          &oBent.anAt[ (size_t)pnCorner[ 2 ] * 3 ], aanAxes, aanEdges );

        if ( ! ( nAcross > 0.0 ) )
            continue;

            // How it is stretched within its plane, and the turn in that:
            // the one its nearest rotation makes.
        double a = Dot( aanEdges[ 0 ], aanAxes[ 0 ] );
        double b = Dot( aanEdges[ 1 ], aanAxes[ 0 ] );
        double d = Dot( aanEdges[ 1 ], aanAxes[ 1 ] );
        double n00 = a * oFace.anInverse[ 0 ];
        double n01 = ( a * oFace.anInverse[ 1 ] ) + ( b * oFace.anInverse[ 3 ] );
        double n11 = d * oFace.anInverse[ 3 ];
        double nCos = n00 + n11, nSin = -n01;
        double nLong = sqrt( ( nCos * nCos ) + ( nSin * nSin ) );

        nCos = ( nLong > 0.0 ) ? nCos / nLong : 1.0;
        nSin = ( nLong > 0.0 ) ? nSin / nLong : 0.0;
        for ( int nRow = 0; nRow < 3; nRow++ )
        {
            double nU = ( aanAxes[ 0 ][ nRow ] * nCos ) + ( aanAxes[ 1 ][ nRow ] * nSin );
            double nV = ( aanAxes[ 1 ][ nRow ] * nCos ) - ( aanAxes[ 0 ][ nRow ] * nSin );

            for ( int c = 0; c < 3; c++ )
                aanTurn[ nRow ][ c ] = ( nU * oFace.aanAxes[ 0 ][ c ] ) + ( nV * oFace.aanAxes[ 1 ][ c ] ) + ( aanAxes[ 2 ][ nRow ] * oFace.aanAxes[ 2 ][ c ] );
        }
        QuaternionOf( aanTurn, q );
        for ( int k = 0; k < 3; k++ )
            AddTurn( &oBent.anTurn[ (size_t)m_anSame[ (size_t)pnCorner[ k ] ] * 4 ], q, nAcross );
    }
    for ( size_t n = 0; n < aoVertices.size(); n++ )
        Unit( &oBent.anTurn[ n * 4 ] );
}

void CFurSkin::Carry( const SBent &oBent, int nFace, const double anShare[ 3 ], SFrame &oFrame ) const
{
    const int  *pnCorner = &m_anCorners[ (size_t)nFace * 3 ];
    double      q[ 4 ] = { 0.0, 0.0, 0.0, 0.0 };

    for ( int c = 0; c < 3; c++ )
        oFrame.anAt[ c ] = 0.0;
    for ( int k = 0; k < 3; k++ )
    {
        const double *anAt = &oBent.anAt[ (size_t)pnCorner[ k ] * 3 ];

        for ( int c = 0; c < 3; c++ )
            oFrame.anAt[ c ] += anAt[ c ] * anShare[ k ];
        AddTurn( q, &oBent.anTurn[ (size_t)m_anSame[ (size_t)pnCorner[ k ] ] * 4 ], anShare[ k ] );
    }
    Unit( q );

    double w = q[ 0 ], x = q[ 1 ], y = q[ 2 ], z = q[ 3 ];

    oFrame.aanTurn[ 0 ][ 0 ] = 1.0 - ( 2.0 * ( ( y * y ) + ( z * z ) ) );
    oFrame.aanTurn[ 0 ][ 1 ] = 2.0 * ( ( x * y ) - ( w * z ) );
    oFrame.aanTurn[ 0 ][ 2 ] = 2.0 * ( ( x * z ) + ( w * y ) );
    oFrame.aanTurn[ 1 ][ 0 ] = 2.0 * ( ( x * y ) + ( w * z ) );
    oFrame.aanTurn[ 1 ][ 1 ] = 1.0 - ( 2.0 * ( ( x * x ) + ( z * z ) ) );
    oFrame.aanTurn[ 1 ][ 2 ] = 2.0 * ( ( y * z ) - ( w * x ) );
    oFrame.aanTurn[ 2 ][ 0 ] = 2.0 * ( ( x * z ) - ( w * y ) );
    oFrame.aanTurn[ 2 ][ 1 ] = 2.0 * ( ( y * z ) + ( w * x ) );
    oFrame.aanTurn[ 2 ][ 2 ] = 1.0 - ( 2.0 * ( ( x * x ) + ( y * y ) ) );
}
