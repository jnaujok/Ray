/*************************************************************************
*   CFur's motion (1.8.4): fur that hangs, blows and swings. See Fur.h.  *
*                                                                        *
*   A few hundred plain hairs of the groom, the movers, are worked out   *
*   step by step as thin rods held upright in the skin, and every other  *
*   hair bends as the movers round it do.                                *
*                                                                        *
*   A rod's bending is solved exactly for each step (the implicit Euler  *
*   method; three narrow linear systems, one for each axis), so stiff    *
*   hair needs no tiny steps. Its length is then put right by moving its *
*   points along it, as in position based dynamics.                      *
*                                                                        *
*   Each step ends by keeping the points off the skin and the scene's    *
*   objects, seen from each one that moves, so it is still. With "push"  *
*   (2.3.1) the movers take the step together and push each other apart  *
*   first; without, each goes its own way.                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "Animated.h"
#include "Fur.h"
#include "Instance.h"
#include "Mesh.h"
#include "Parallel.h"
#include "SceneJson.h"
#include "WindNoise.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <string>

namespace
{
    const int   MOST_MOVERS = 100000;
    const FLT   LONGEST = 3600.0;       // seconds of motion

        // Furs with a motion read while a scene loads, which the scene then
        // settles; NULL when none is loading.
    thread_local std::vector<CFur *>   *t_papLoading = NULL;
    thread_local int                    t_nKeeping = 0;
    thread_local const CFur            *t_pSharing = NULL;
    BOOL                                g_bSaveSettled = FALSE;

    struct S3
    {
        double x, y, z;

        S3( void ) : x( 0.0 ), y( 0.0 ), z( 0.0 ) {}
        S3( double nX, double nY, double nZ ) : x( nX ), y( nY ), z( nZ ) {}
        explicit S3( const double *an ) : x( an[ 0 ] ), y( an[ 1 ] ), z( an[ 2 ] ) {}
        explicit S3( const CVector &o ) { CVector c( o ); x = c.GetX(); y = c.GetY(); z = c.GetZ(); }
        S3 operator+( const S3 &o ) const { return S3( x + o.x, y + o.y, z + o.z ); }
        S3 operator-( const S3 &o ) const { return S3( x - o.x, y - o.y, z - o.z ); }
        S3 operator*( double n ) const { return S3( x * n, y * n, z * n ); }
        CVector Vector( void ) const { return CVector( (FLT)x, (FLT)y, (FLT)z ); }
    };

    double Dot( const S3 &a, const S3 &b ) { return ( a.x * b.x ) + ( a.y * b.y ) + ( a.z * b.z ); }
    double Long( const S3 &a ) { return sqrt( Dot( a, a ) ); }

        // Turns v the shortest way that takes the direction a onto b (left
        // alone where there is no telling which way that is).
    S3 Turned( S3 a, S3 b, const S3 &v )
    {
        double nA = Long( a ), nB = Long( b );

        if ( ! ( nA > 0.0 ) || ! ( nB > 0.0 ) )
            return v;
        a = a * ( 1.0 / nA );
        b = b * ( 1.0 / nB );

        double nCos = Dot( a, b );

        if ( nCos < -0.999 )
            return v;
        return v - ( ( a + b ) * ( ( Dot( a, v ) + Dot( b, v ) ) / ( 1.0 + nCos ) ) ) + ( b * ( 2.0 * Dot( a, v ) ) );
    }

        // Where the fur's own frame is in the scene at one step.
    struct SBody
    {
        S3  aoAxes[ 3 ];
        S3  oAt;

        S3  Direction( const S3 &o ) const { return ( aoAxes[ 0 ] * o.x ) + ( aoAxes[ 1 ] * o.y ) + ( aoAxes[ 2 ] * o.z ); }
        S3  Point( const S3 &o ) const { return oAt + Direction( o ); }
        S3  Undirection( const S3 &o ) const { return S3( Dot( aoAxes[ 0 ], o ), Dot( aoAxes[ 1 ], o ), Dot( aoAxes[ 2 ], o ) ); }
        S3  Unpoint( const S3 &o ) const { return Undirection( o - oAt ); }
    };

        // Keeps a point that went from oFrom to oTo at least nThick off
        // pObject, dragging along its surface.
    void KeepOff( CObjects *pObject, const S3 &oFrom, S3 &oTo, double nThick, double nFriction )
    {
        S3      oMove = oTo - oFrom;
        double  nMove = Long( oMove );

        if ( ! ( nMove > 0.0 ) )
            return;

        CRay    oRay;
        CVector oWay = oMove.Vector();
        CVector oStart = oFrom.Vector();
        CVector oHit;

        oRay.CreateRay( oWay, oStart, 1.0, 0, 0 );
        oRay.SetT( (FLT)( nMove + ( 4.0 * nThick ) ) );
        if ( ! pObject->Intersect( oRay, oHit ) )
            return;

        CVector                     oGiven;
        BOOL                        bFlip = FALSE;
        int                         nFace = -1;
        CShadingRay                 oShading( oRay );
        CObjects                   *pPart = pObject->HitPart( oRay, bFlip, nFace );
        std::unique_ptr<CObjects>   pFace( ( nFace >= 0 ) ? pPart->MakePart( nFace ) : std::unique_ptr<CObjects>() );

        if ( pFace )
            pPart = pFace.get();
        if ( ! pPart->SurfaceNormal( oHit, oGiven ) )
            return;

        S3      oNormal( oGiven );
        double  nNormal = Long( oNormal );

            // A point already inside is let out, not kept in.
        if ( ! ( nNormal > 0.0 ) || Dot( oNormal, oMove ) >= 0.0 )
            return;
        oNormal = oNormal * ( 1.0 / nNormal );

        double nPush = nThick - Dot( oTo - S3( oHit ), oNormal );

        if ( ! ( nPush > 0.0 ) )
            return;
        oTo = oTo + ( oNormal * nPush );

        S3      oSlide = oTo - oFrom;
        double  nSlide;

        oSlide = oSlide - ( oNormal * Dot( oSlide, oNormal ) );
        nSlide = Long( oSlide );
        if ( nSlide > 0.0 )
            oTo = oTo - ( oSlide * (std::min)( 1.0, nFriction * nPush / nSlide ) );
    }

        // An object that moves while the fur does (2.3.1): where it is after
        // each step, and, if it is a mesh whose pose plays, how it is bent.
        // Its mesh has only the faces near the fur, as building one of them
        // all for each step would take longer than the fur's own way.
    struct SShape
    {
        std::vector<ModelFile::SRig::SMix>  aoMix;          // how it is bent
        S3                                  oFur;           // where the fur is, as it sees it
        double                              nFar;
        CMesh                               oMesh;
        std::vector<CVector>                aoVertices;     // all of them
        S3                                  oLow, oHigh;    // of the faces near
        BOOL                                bNear = FALSE;
        std::string                         strError;
    };
    struct SMeets
    {
        CObjects                               *pObject = NULL;
        CMesh                                  *pBends = NULL;  // the object, if its pose plays
        std::vector<SBody>                      aoPlaces;       // by step, from the first of these steps
        S3                                      oMiddle;        // of its box, unless it bends
        double                                  nAcross = 1e300;    // from there to its corners
        std::vector<int>                        anCorners;      // a mesh that bends: its faces
        std::vector< std::shared_ptr<SShape> >  apShapes;       // by step, from the first of this stretch; none: it isn't near
    };

    SBody BodyAt( const SPlacement &oPlace )
    {
        SBody oBody;

        oBody.aoAxes[ 0 ] = S3( oPlace.Direction( CVector( 1.0, 0.0, 0.0 ) ) );
        oBody.aoAxes[ 1 ] = S3( oPlace.Direction( CVector( 0.0, 1.0, 0.0 ) ) );
        oBody.aoAxes[ 2 ] = S3( oPlace.Direction( CVector( 0.0, 0.0, 1.0 ) ) );
        oBody.oAt = S3( oPlace.Point( CVector( 0.0, 0.0, 0.0 ) ) );
        return oBody;
    }

        // The nearest point of a triangle to oAt, as its corners' shares.
    void NearestShares( const S3 &oAt, const S3 &oA, const S3 &oB, const S3 &oC, double anShare[ 3 ] )
    {
        auto    Set = [ & ]( double nA, double nB, double nC ) { anShare[ 0 ] = nA; anShare[ 1 ] = nB; anShare[ 2 ] = nC; };
        S3      oAB = oB - oA, oAC = oC - oA, oAP = oAt - oA, oBP = oAt - oB, oCP = oAt - oC;
        double  n1 = Dot( oAB, oAP ), n2 = Dot( oAC, oAP ), n3 = Dot( oAB, oBP ), n4 = Dot( oAC, oBP ), n5 = Dot( oAB, oCP ), n6 = Dot( oAC, oCP );
        double  nA = ( n3 * n6 ) - ( n5 * n4 ), nB = ( n5 * n2 ) - ( n1 * n6 ), nC = ( n1 * n4 ) - ( n3 * n2 );

        if ( n1 <= 0.0 && n2 <= 0.0 )
            Set( 1.0, 0.0, 0.0 );
        else if ( n3 >= 0.0 && n4 <= n3 )
            Set( 0.0, 1.0, 0.0 );
        else if ( nC <= 0.0 && n1 >= 0.0 && n3 <= 0.0 )
            Set( 1.0 - ( n1 / ( n1 - n3 ) ), n1 / ( n1 - n3 ), 0.0 );
        else if ( n6 >= 0.0 && n5 <= n6 )
            Set( 0.0, 0.0, 1.0 );
        else if ( nB <= 0.0 && n2 >= 0.0 && n6 <= 0.0 )
            Set( 1.0 - ( n2 / ( n2 - n6 ) ), 0.0, n2 / ( n2 - n6 ) );
        else if ( nA <= 0.0 && n4 >= n3 && n5 >= n6 )
        {
            double nShare = ( n4 - n3 ) / ( ( n4 - n3 ) + ( n5 - n6 ) );

            Set( 0.0, 1.0 - nShare, nShare );
        }
        else
            Set( nA / ( nA + nB + nC ), nB / ( nA + nB + nC ), nC / ( nA + nB + nC ) );
    }

        // Finds the spot of a mesh that is bending nearest a point close to
        // it, to know which way the skin there is going: the faces near a
        // box, in a grid of cells.
    class CNearFaces
    {
            const SShape           *m_pFrom;
            const SShape           *m_pTo;
            const std::vector<int> &m_anCorners;
            double                  m_nCell;
            double                  m_nWithin;      // how far off to look
            std::vector<int>        m_anFirst;      // each cell's first in m_anFaces, by the cell's hash
            std::vector<int>        m_anFaces;

            static const size_t     CELLS = 4096;

            static size_t Hash( long nX, long nY, long nZ )
            {
                return (size_t)( ( (unsigned long)nX * 73856093UL ) ^ ( (unsigned long)nY * 19349663UL ) ^ ( (unsigned long)nZ * 83492791UL ) ) % CELLS;
            }
            long Cell( double n ) const { return (long)floor( n / m_nCell ); }

            template <class F> void Over( const S3 &oLow, const S3 &oHigh, F fnDo ) const
            {
                for ( long nX = Cell( oLow.x ); nX <= Cell( oHigh.x ); nX++ )
                    for ( long nY = Cell( oLow.y ); nY <= Cell( oHigh.y ); nY++ )
                        for ( long nZ = Cell( oLow.z ); nZ <= Cell( oHigh.z ); nZ++ )
                            fnDo( Hash( nX, nY, nZ ) );
            }

        public:
            CNearFaces( const SShape *pFrom, const SShape *pTo, const std::vector<int> &anCorners, double nThick, const S3 &oLow, const S3 &oHigh ) :
                m_pFrom( pFrom ), m_pTo( pTo ), m_anCorners( anCorners ), m_nCell( 0.0 ), m_nWithin( 0.0 )
            {
                std::vector<int>    anNear;
                double              nGone = 0.0, nWide = 0.0;

                    // Nothing the skin doesn't reach in this step matters.
                for ( size_t n = 0; n < pFrom->aoVertices.size(); n++ )
                    nGone = (std::max)( nGone, Long( S3( pTo->aoVertices[ n ] ) - S3( pFrom->aoVertices[ n ] ) ) );
                m_nWithin = nGone + ( 2.0 * nThick );
                for ( size_t nFace = 0; ( nFace * 3 ) + 2 < anCorners.size(); nFace++ )
                {
                    S3 oFaceLow, oFaceHigh;

                    Box( (int)nFace, oFaceLow, oFaceHigh );
                    if ( oFaceLow.x > oHigh.x + m_nWithin || oFaceLow.y > oHigh.y + m_nWithin || oFaceLow.z > oHigh.z + m_nWithin ||
                         oFaceHigh.x < oLow.x - m_nWithin || oFaceHigh.y < oLow.y - m_nWithin || oFaceHigh.z < oLow.z - m_nWithin )
                        continue;
                    anNear.push_back( (int)nFace );
                    nWide += (std::max)( (std::max)( oFaceHigh.x - oFaceLow.x, oFaceHigh.y - oFaceLow.y ), oFaceHigh.z - oFaceLow.z );
                }
                if ( anNear.empty() )
                    return;
                m_nCell = (std::max)( m_nWithin, 2.0 * nWide / (double)anNear.size() );
                m_anFirst.assign( CELLS + 1, 0 );
                for ( int nPass = 0; nPass < 2; nPass++ )
                {
                    std::vector<int> anNext( m_anFirst );

                    for ( int nFace : anNear )
                    {
                        S3 oFaceLow, oFaceHigh;

                        Box( nFace, oFaceLow, oFaceHigh );
                        Over( oFaceLow, oFaceHigh, [ & ]( size_t nCell )
                        {
                            if ( nPass == 0 )
                                m_anFirst[ nCell + 1 ]++;
                            else
                                m_anFaces[ (size_t)anNext[ nCell ]++ ] = nFace;
                        } );
                    }
                    if ( nPass == 0 )
                    {
                        for ( size_t nCell = 0; nCell < CELLS; nCell++ )
                            m_anFirst[ nCell + 1 ] += m_anFirst[ nCell ];
                        m_anFaces.resize( (size_t)m_anFirst[ CELLS ] );
                    }
                }
            }

            void Box( int nFace, S3 &oLow, S3 &oHigh ) const
            {
                for ( int nCorner = 0; nCorner < 3; nCorner++ )
                {
                    S3 oAt( m_pFrom->aoVertices[ (size_t)m_anCorners[ ( (size_t)nFace * 3 ) + (size_t)nCorner ] ] );

                    if ( nCorner == 0 )
                        oLow = oHigh = oAt;
                    oLow = S3( (std::min)( oLow.x, oAt.x ), (std::min)( oLow.y, oAt.y ), (std::min)( oLow.z, oAt.z ) );
                    oHigh = S3( (std::max)( oHigh.x, oAt.x ), (std::max)( oHigh.y, oAt.y ), (std::max)( oHigh.z, oAt.z ) );
                }
            }

                // Where oAt is after the step if it goes with the skin near it.
            S3 Carried( const S3 &oAt ) const
            {
                double  nBest = m_nWithin * m_nWithin;
                int     nNearest = -1;
                S3      oBy;
                S3      oOff( m_nWithin, m_nWithin, m_nWithin );

                if ( m_anFaces.empty() )
                    return oAt;
                Over( oAt - oOff, oAt + oOff, [ & ]( size_t nCell )
                {
                    for ( int n = m_anFirst[ nCell ]; n < m_anFirst[ nCell + 1 ]; n++ )
                    {
                        int     nFace = m_anFaces[ (size_t)n ];
                        S3      aoWas[ 3 ];
                        double  anShare[ 3 ];

                        for ( size_t c = 0; c < 3; c++ )
                            aoWas[ c ] = S3( m_pFrom->aoVertices[ (size_t)m_anCorners[ ( (size_t)nFace * 3 ) + c ] ] );
                        NearestShares( oAt, aoWas[ 0 ], aoWas[ 1 ], aoWas[ 2 ], anShare );

                        S3      oSpot = ( aoWas[ 0 ] * anShare[ 0 ] ) + ( aoWas[ 1 ] * anShare[ 1 ] ) + ( aoWas[ 2 ] * anShare[ 2 ] );
                        double  nOff = Dot( oAt - oSpot, oAt - oSpot );

                        if ( nOff > nBest || ( nOff == nBest && nNearest >= 0 && nFace >= nNearest ) )
                            continue;
                        nBest = nOff;
                        nNearest = nFace;
                        oBy = S3() - oSpot;
                        for ( size_t c = 0; c < 3; c++ )
                            oBy = oBy + ( S3( m_pTo->aoVertices[ (size_t)m_anCorners[ ( (size_t)nFace * 3 ) + c ] ] ) * anShare[ c ] );
                    }
                } );
                return oAt + oBy;
            }
    };

        // One mover: its shape at rest, its springs, and the factors of its
        // bending system, which stay the same from step to step.
    struct SRod
    {
        int                 nPoints;
        double              nBend;      // a joint's stiffness, by a point's mass
        std::vector<S3>     aoRest;     // steps from the root
        std::vector<double> anLong;     // the piece ending at each point
        std::vector<double> anMass;
        std::vector<double> anD, anL1, anL2;    // L D L' of (mass + h^2 bending), for points 1 up

        BOOL Set( const double *anRest, int nCount, double nStiffness, double nStep )
        {
            double nAll = 0.0;

            nPoints = nCount;
            aoRest.resize( (size_t)nCount );
            anLong.assign( (size_t)nCount, 0.0 );
            anMass.assign( (size_t)nCount, 1.0 );
            anMass.back() = 0.5;
            for ( int n = 0; n < nCount; n++ )
            {
                aoRest[ (size_t)n ] = S3( &anRest[ n * 3 ] );
                if ( n > 0 )
                    nAll += anLong[ (size_t)n ] = Long( aoRest[ (size_t)n ] - aoRest[ (size_t)n - 1 ] );
            }
            if ( ! ( nAll > 0.0 ) )
                return FALSE;
                // Stiffness is in the units of gravity: a level hair sags by
                // gravity / (8 stiffness) of its length.
            nBend = nStiffness * pow( nCount - 1.0, 4.0 ) / nAll;

            size_t              nSize = (size_t)nCount - 1;
            std::vector<double> anA( nSize ), anB( nSize, 0.0 ), anC( nSize, 0.0 );
            double              nBy = nStep * nStep * nBend;

                // The joint at the root holds the first piece in its place;
                // each other joins three points in a row by 1, -2, 1.
            for ( size_t n = 0; n < nSize; n++ )
                anA[ n ] = anMass[ n + 1 ];
            anA[ 0 ] += 2.0 * nBy;
            for ( size_t n = 0; n + 1 < nSize; n++ )
            {
                anA[ n ] += 4.0 * nBy;
                anA[ n + 1 ] += nBy;
                anB[ n + 1 ] -= 2.0 * nBy;
                if ( n > 0 )
                {
                    anA[ n - 1 ] += nBy;
                    anB[ n ] -= 2.0 * nBy;
                    anC[ n + 1 ] += nBy;
                }
            }
            anD.resize( nSize );
            anL1.assign( nSize, 0.0 );
            anL2.assign( nSize, 0.0 );
            for ( size_t n = 0; n < nSize; n++ )
            {
                if ( n > 1 )
                    anL2[ n ] = anC[ n ] / anD[ n - 2 ];
                if ( n > 0 )
                    anL1[ n ] = ( anB[ n ] - ( ( n > 1 ) ? anL2[ n ] * anL1[ n - 1 ] * anD[ n - 2 ] : 0.0 ) ) / anD[ n - 1 ];
                anD[ n ] = anA[ n ] - ( ( n > 0 ) ? anL1[ n ] * anL1[ n ] * anD[ n - 1 ] : 0.0 ) -
                           ( ( n > 1 ) ? anL2[ n ] * anL2[ n ] * anD[ n - 2 ] : 0.0 );
            }
            return TRUE;
        }

            // Solves for points 1 up, in place.
        void Solve( std::vector<S3> &aoAt ) const
        {
            size_t nSize = anD.size();

            for ( size_t n = 1; n < nSize; n++ )
                aoAt[ n + 1 ] = aoAt[ n + 1 ] - ( aoAt[ n ] * anL1[ n ] ) - ( ( n > 1 ) ? aoAt[ n - 1 ] * anL2[ n ] : S3() );
            for ( size_t n = nSize; n-- > 0; )
            {
                aoAt[ n + 1 ] = aoAt[ n + 1 ] * ( 1.0 / anD[ n ] );
                if ( n + 1 < nSize )
                    aoAt[ n + 1 ] = aoAt[ n + 1 ] - ( aoAt[ n + 2 ] * anL1[ n + 1 ] );
                if ( n + 2 < nSize )
                    aoAt[ n + 1 ] = aoAt[ n + 1 ] - ( aoAt[ n + 3 ] * anL2[ n + 2 ] );
            }
        }

            // Bends aoAt (where the points would go freely) back toward the
            // shape at rest, in a body at oBody.
        void Bend( std::vector<S3> &aoAt, const SBody &oBody, double nStep ) const
        {
            double          nBy = nStep * nStep * nBend;
            std::vector<S3> aoWant( aoAt.size() );

            for ( size_t n = 1; n < aoAt.size(); n++ )
                aoWant[ n ] = aoAt[ n ] * anMass[ n ];
            aoWant[ 1 ] = aoWant[ 1 ] + ( ( aoAt[ 0 ] + oBody.Direction( aoRest[ 1 ] ) ) * ( 2.0 * nBy ) );
            for ( size_t n = 1; n + 1 < aoAt.size(); n++ )
            {
                    // The joint's bend at rest, turned as the piece before it is.
                S3 oBent = oBody.Direction( aoRest[ n + 1 ] - ( aoRest[ n ] * 2.0 ) + aoRest[ n - 1 ] );

                oBent = Turned( oBody.Direction( aoRest[ n ] - aoRest[ n - 1 ] ), aoAt[ n ] - aoAt[ n - 1 ], oBent );
                if ( n == 1 )
                    oBent = oBent - aoAt[ 0 ];          // which doesn't move
                else
                    aoWant[ n - 1 ] = aoWant[ n - 1 ] + ( oBent * nBy );
                aoWant[ n ] = aoWant[ n ] - ( oBent * ( 2.0 * nBy ) );
                aoWant[ n + 1 ] = aoWant[ n + 1 ] + ( oBent * nBy );
            }
            Solve( aoWant );
            for ( size_t n = 1; n < aoAt.size(); n++ )
                aoAt[ n ] = aoWant[ n ];
        }

            // Puts each piece back to its length.
        void Straighten( std::vector<S3> &aoAt, int nTimes ) const
        {
            auto Pull = [ & ]( size_t n, BOOL bRooted )
            {
                S3      oPiece = aoAt[ n ] - aoAt[ n - 1 ];
                double  nIs = Long( oPiece );
                double  nA = bRooted ? 0.0 : 1.0 / anMass[ n - 1 ];
                double  nB = 1.0 / anMass[ n ];

                if ( ! ( nIs > 0.0 ) )
                    return;
                oPiece = oPiece * ( ( nIs - anLong[ n ] ) / ( nIs * ( nA + nB ) ) );
                aoAt[ n - 1 ] = aoAt[ n - 1 ] + ( oPiece * nA );
                aoAt[ n ] = aoAt[ n ] - ( oPiece * nB );
            };

            for ( int nTime = 0; nTime < nTimes; nTime++ )
            {
                for ( size_t n = aoAt.size() - 1; n > 0; n-- )
                    Pull( n, ( n == 1 ) ? TRUE : FALSE );
                for ( size_t n = 1; n < aoAt.size(); n++ )
                    Pull( n, ( n == 1 ) ? TRUE : FALSE );
            }
                // What is left, from the root out.
            for ( size_t n = 1; n < aoAt.size(); n++ )
                Pull( n, TRUE );
        }
    };

        // A mover on its way.
    struct SGoing
    {
        SRod            oRod;
        BOOL            bHair = FALSE;
        double          nLong = 0.0;
        double          nThick = 0.0;
        SBody           oWas, oIs;          // its frame before and after the step
        std::vector<S3> aoAt, aoSpeed, aoNext;
    };

        // Threads that go through the same steps together: starting new ones
        // for each part of each step takes longer than the step.
    class CTeam
    {
            const int               m_nTeam;
            std::mutex              m_oMutex;
            std::condition_variable m_oAll;
            int                     m_nHere = 0;
            unsigned                m_nTurn = 0;
            std::atomic<size_t>     m_nNext;

        public:
            CTeam( int nTeam ) : m_nTeam( nTeam ), m_nNext( 0 ) {}

                // Each of the team calls this: together they do nJobs jobs,
                // and when all are done, the last does fnThen on its own.
            template <class F, class G> void Do( size_t nJobs, F fnDo, G fnThen )
            {
                const size_t nEach = (std::max)( (size_t)1, nJobs / ( 8 * (size_t)m_nTeam ) );

                for ( size_t nFrom = m_nNext.fetch_add( nEach ); nFrom < nJobs; nFrom = m_nNext.fetch_add( nEach ) )
                    for ( size_t n = nFrom; n < (std::min)( nJobs, nFrom + nEach ); n++ )
                        fnDo( n );

                std::unique_lock<std::mutex>    oLock( m_oMutex );
                const unsigned                  nTurn = m_nTurn;

                if ( ++m_nHere < m_nTeam )
                {
                    m_oAll.wait( oLock, [ & ]() { return m_nTurn != nTurn; } );
                    return;
                }
                fnThen();
                m_nHere = 0;
                m_nNext = 0;
                m_nTurn++;
                m_oAll.notify_all();
            }
    };

        // Hairs that push each other apart (2.3.1). The movers stand for all
        // the hairs round them, so each takes up room: two pieces of
        // different movers keep nRoom apart, or as far as they were groomed
        // if that is closer. Each hair's push is worked out from where all
        // are, so it doesn't matter which is first.
    class CPush
    {
            const double                    m_nRoom;
            const double                    m_nFriction;
            const std::vector<S3>          &m_aoGroomed;    // every mover's points at rest
            const size_t                    m_nPoints;
            const size_t                    m_nPieces;      // a mover's
            double                          m_nCell;
            size_t                          m_nHashes;
            std::vector<long>               m_anCells;      // three a piece
            std::vector<int>                m_anFirst;
            struct SPiece
            {
                S3  oMiddle;
                int nPiece;
            };
            std::vector<SPiece>             m_aoIn;         // cell by cell
            std::vector<S3>                 m_aoMiddles;

            size_t Hash( long nX, long nY, long nZ ) const
            {
                return (size_t)( ( (unsigned long)nX * 73856093UL ) ^ ( (unsigned long)nY * 19349663UL ) ^ ( (unsigned long)nZ * 83492791UL ) ) & ( m_nHashes - 1 );
            }

                // The nearest points of two pieces, as shares of the way along each.
            static void Nearest( const S3 &oA, const S3 &oAlong, const S3 &oB, const S3 &oBlong, double &nS, double &nT )
            {
                auto    Within = []( double n ) { return ( n < 0.0 ) ? 0.0 : ( n > 1.0 ) ? 1.0 : n; };
                S3      oOff = oA - oB;
                double  nA = Dot( oAlong, oAlong ), nE = Dot( oBlong, oBlong ), nF = Dot( oBlong, oOff ), nC = Dot( oAlong, oOff ), nB = Dot( oAlong, oBlong );
                double  nSquare = ( nA * nE ) - ( nB * nB );

                if ( ! ( nA > 0.0 ) || ! ( nE > 0.0 ) )
                {
                    nS = nT = 0.0;
                    return;
                }
                    // Side by side, anywhere will do: the middles.
                nS = ( nSquare > 1e-9 * nA * nE ) ? Within( ( ( nB * nF ) - ( nC * nE ) ) / nSquare ) : 0.5;
                nT = ( ( nB * nS ) + nF ) / nE;
                if ( nT < 0.0 || nT > 1.0 )
                {
                    nT = Within( nT );
                    nS = Within( ( ( nB * nT ) - nC ) / nA );
                }
            }

        public:
            CPush( double nRoom, double nFriction, const std::vector<S3> &aoGroomed, size_t nPoints, const std::vector<SGoing> &aoGoing ) :
                m_nRoom( nRoom ), m_nFriction( nFriction ), m_aoGroomed( aoGroomed ), m_nPoints( nPoints ), m_nPieces( nPoints - 1 ), m_nCell( nRoom ),
                m_nHashes( 1 )
            {
                double nPiece = 0.0;

                for ( const SGoing &oGoing : aoGoing )
                    for ( double nLong : oGoing.oRod.anLong )
                        nPiece = (std::max)( nPiece, nLong );
                    // Two pieces whose middles are further apart than this
                    // are not in each other's room.
                m_nCell = nRoom + ( 1.1 * nPiece );
                while ( m_nHashes < aoGoing.size() * m_nPieces )
                    m_nHashes *= 2;
                m_anCells.resize( aoGoing.size() * m_nPieces * 3 );
                m_aoMiddles.resize( aoGoing.size() * m_nPieces );
            }

                // Finds which pieces are near which.
            void Sort( const std::vector<SGoing> &aoGoing )
            {
                std::vector<int> anNext;

                m_anFirst.assign( m_nHashes + 1, 0 );
                for ( size_t nMover = 0; nMover < aoGoing.size(); nMover++ )
                    for ( size_t n = 0; aoGoing[ nMover ].bHair && n < m_nPieces; n++ )
                    {
                        S3      oMiddle = ( aoGoing[ nMover ].aoNext[ n ] + aoGoing[ nMover ].aoNext[ n + 1 ] ) * 0.5;
                        long   *pnCell = &m_anCells[ ( ( nMover * m_nPieces ) + n ) * 3 ];

                        m_aoMiddles[ ( nMover * m_nPieces ) + n ] = oMiddle;
                        pnCell[ 0 ] = (long)floor( oMiddle.x / m_nCell );
                        pnCell[ 1 ] = (long)floor( oMiddle.y / m_nCell );
                        pnCell[ 2 ] = (long)floor( oMiddle.z / m_nCell );
                        m_anFirst[ Hash( pnCell[ 0 ], pnCell[ 1 ], pnCell[ 2 ] ) + 1 ]++;
                    }
                for ( size_t n = 0; n < m_nHashes; n++ )
                    m_anFirst[ n + 1 ] += m_anFirst[ n ];
                anNext = m_anFirst;
                m_aoIn.resize( (size_t)m_anFirst[ m_nHashes ] );
                for ( size_t nMover = 0; nMover < aoGoing.size(); nMover++ )
                    for ( size_t n = 0; aoGoing[ nMover ].bHair && n < m_nPieces; n++ )
                    {
                        size_t      nPiece = ( nMover * m_nPieces ) + n;
                        const long *pnCell = &m_anCells[ nPiece * 3 ];

                        SPiece     &oIn = m_aoIn[ (size_t)anNext[ Hash( pnCell[ 0 ], pnCell[ 1 ], pnCell[ 2 ] ) ]++ ];

                        oIn.oMiddle = m_aoMiddles[ nPiece ];
                        oIn.nPiece = (int)nPiece;
                    }
            }

                // How far the others push mover nMover's points (added up in
                // aoPush, by how many in anBy).
            void Push( const std::vector<SGoing> &aoGoing, size_t nMover, std::vector<S3> &aoPush, std::vector<double> &anBy ) const
            {
                const SGoing &oOne = aoGoing[ nMover ];

                aoPush.assign( m_nPoints, S3() );
                anBy.assign( m_nPoints, 0.0 );
                for ( size_t n = 0; n < m_nPieces; n++ )
                {
                    const long *pnCell = &m_anCells[ ( ( nMover * m_nPieces ) + n ) * 3 ];
                    const S3    oA = oOne.aoNext[ n ];
                    const S3    oAlong = oOne.aoNext[ n + 1 ] - oA;
                    const S3    oMiddle = m_aoMiddles[ ( nMover * m_nPieces ) + n ];

                    for ( int nCell = 0; nCell < 27; nCell++ )
                    {
                        const long   nX = pnCell[ 0 ] + ( nCell % 3 ) - 1, nY = pnCell[ 1 ] + ( ( nCell / 3 ) % 3 ) - 1, nZ = pnCell[ 2 ] + ( nCell / 9 ) - 1;
                        const size_t nHash = Hash( nX, nY, nZ );

                        for ( int nAt = m_anFirst[ nHash ]; nAt < m_anFirst[ nHash + 1 ]; nAt++ )
                        {
                            const SPiece   &oIn = m_aoIn[ (size_t)nAt ];
                            const S3        oOff = oIn.oMiddle - oMiddle;

                            if ( Dot( oOff, oOff ) >= m_nCell * m_nCell )
                                continue;

                            const size_t    nPiece = (size_t)oIn.nPiece;
                            const size_t    nOther = nPiece / m_nPieces;
                            const size_t    m = nPiece % m_nPieces;
                            const long     *pnThere = &m_anCells[ nPiece * 3 ];

                            if ( nOther == nMover || pnThere[ 0 ] != nX || pnThere[ 1 ] != nY || pnThere[ 2 ] != nZ )
                                continue;

                            const SGoing   &oTwo = aoGoing[ nOther ];
                            const S3        oB = oTwo.aoNext[ m ];
                            const S3        oBlong = oTwo.aoNext[ m + 1 ] - oB;
                            double          nS, nT;

                            Nearest( oA, oAlong, oB, oBlong, nS, nT );

                            S3              oApart = ( oA + ( oAlong * nS ) ) - ( oB + ( oBlong * nT ) );
                            double          nApart = Long( oApart );

                            if ( nApart >= m_nRoom )
                                continue;

                                // As they were groomed.
                            const S3       *poOne = &m_aoGroomed[ ( nMover * m_nPoints ) + n ];
                            const S3       *poTwo = &m_aoGroomed[ ( nOther * m_nPoints ) + m ];
                            const S3        oGroomed = ( poOne[ 0 ] + ( ( poOne[ 1 ] - poOne[ 0 ] ) * nS ) ) - ( poTwo[ 0 ] + ( ( poTwo[ 1 ] - poTwo[ 0 ] ) * nT ) );
                            const double    nWant = (std::min)( m_nRoom, Long( oGroomed ) );

                            if ( nApart >= nWant )
                                continue;
                            if ( nApart > 1e-9 * m_nRoom )
                                oApart = oApart * ( 1.0 / nApart );
                            else
                            {
                                    // Crossing: back to the side it came from.
                                S3 oSide = ( oOne.aoAt[ n ] + ( ( oOne.aoAt[ n + 1 ] - oOne.aoAt[ n ] ) * nS ) ) -
                                           ( oTwo.aoAt[ m ] + ( ( oTwo.aoAt[ m + 1 ] - oTwo.aoAt[ m ] ) * nT ) );

                                if ( ! ( Long( oSide ) > 0.0 ) )
                                    continue;
                                oApart = oSide * ( 1.0 / Long( oSide ) );
                            }

                                // Half each; and they rub, so one drags the other along.
                            S3  oMoveOne = ( oA + ( oAlong * nS ) ) - ( oOne.aoAt[ n ] + ( ( oOne.aoAt[ n + 1 ] - oOne.aoAt[ n ] ) * nS ) );
                            S3  oMoveTwo = ( oB + ( oBlong * nT ) ) - ( oTwo.aoAt[ m ] + ( ( oTwo.aoAt[ m + 1 ] - oTwo.aoAt[ m ] ) * nT ) );
                            S3  oSlide = oMoveOne - oMoveTwo;

                            oSlide = oSlide - ( oApart * Dot( oSlide, oApart ) );

                            S3      oBy = ( oApart * ( 0.5 * ( nWant - nApart ) ) ) - ( oSlide * ( 0.5 * (std::min)( 1.0, m_nFriction ) * ( 1.0 - ( nApart / nWant ) ) ) );
                            double  nNear = ( n == 0 ) ? 0.0 : 1.0 - nS;            // the root stays
                            double  nFar = nS;
                            double  nShares = ( nNear * nNear ) + ( nFar * nFar );

                            if ( nShares < 0.05 )
                                continue;
                            aoPush[ n ] = aoPush[ n ] + ( oBy * ( nNear / nShares ) );
                            anBy[ n ] += nNear;
                            aoPush[ n + 1 ] = aoPush[ n + 1 ] + ( oBy * ( nFar / nShares ) );
                            anBy[ n + 1 ] += nFar;
                        }
                    }
                }
                    // Many pushes at once are shared, or they would add up to
                    // more than any asks for.
                for ( size_t n = 0; n < m_nPoints; n++ )
                {
                    if ( anBy[ n ] > 1.0 )
                        aoPush[ n ] = aoPush[ n ] * ( 1.0 / anBy[ n ] );
                    if ( Long( aoPush[ n ] ) > 0.5 * m_nRoom )
                        aoPush[ n ] = aoPush[ n ] * ( 0.5 * m_nRoom / Long( aoPush[ n ] ) );
                }
            }
    };
}

namespace
{
        // Whether two meshes are the same one, in the same place: a fur's
        // skin and the body it grows on.
    BOOL SameMesh( CMesh *pOne, CMesh *pTwo )
    {
        if ( pOne && pTwo && pOne->PosePlays() && pTwo->PosePlays() )
        {
                // One is bent, the other at rest: as both are at one time.
            std::vector<ModelFile::SRig::SMix>                  aoOne, aoTwo;
            std::vector< std::vector<ModelFile::SRig::SMix> >   aaoNone;
            std::vector<CVector>                                aoAtOne, aoAtTwo;
            std::string                                         strError;

            pOne->PoseSteps( 0.0, 24.0, 0.0, aoOne, aaoNone );
            pTwo->PoseSteps( 0.0, 24.0, 0.0, aoTwo, aaoNone );
            if ( ! ( aoOne == aoTwo ) || pOne->BentFaces() != pTwo->BentFaces() || ! pOne->BentAt( aoOne, aoAtOne, strError ) ||
                 ! pTwo->BentAt( aoTwo, aoAtTwo, strError ) || aoAtOne.size() != aoAtTwo.size() )
                return FALSE;
            for ( size_t n = 0; n < aoAtOne.size(); n++ )
            {
                S3 oOff = S3( aoAtOne[ n ] ) - S3( aoAtTwo[ n ] );

                if ( Dot( oOff, oOff ) != 0.0 )
                    return FALSE;
            }
            return TRUE;
        }

        const CMesh::SGeometry *poOne = pOne ? pOne->GetGeometry() : NULL;
        const CMesh::SGeometry *poTwo = pTwo ? pTwo->GetGeometry() : NULL;

        if ( poOne == poTwo || poOne == NULL || poTwo == NULL )
            return ( poOne && poOne == poTwo ) ? TRUE : FALSE;
        if ( poOne->aoVertices.size() != poTwo->aoVertices.size() || poOne->anKept != poTwo->anKept )
            return FALSE;
        for ( size_t n = 0; n < poOne->aoVertices.size(); n++ )
        {
            S3 oOff = S3( poOne->aoVertices[ n ] ) - S3( poTwo->aoVertices[ n ] );

            if ( Dot( oOff, oOff ) != 0.0 )
                return FALSE;
        }
        return TRUE;
    }

        // The scene's objects that move, and where they are after each of
        // nSteps steps from step nFirst of the animation (before 0, it hangs
        // where the animation starts). pSkin's own body is left out.
    void FindMoving( const RayKeys::SAnimation &oAnimation, double nStep, const std::vector<CObjects *> &apScene, CMesh *pSkin, int nFirst, size_t nSteps,
                     std::vector<SMeets> &aoMeets )
    {
        for ( CObjects *pObject : apScene )
        {
            CMoving    *pMoving = dynamic_cast<CMoving *>( pObject );
            CAnimated  *pAnimated = dynamic_cast<CAnimated *>( pObject );

            for ( int n = 0; n < ( pMoving ? pMoving->GetObjectCount() : 1 ); n++ )
            {
                CObjects   *pPart = pMoving ? pMoving->GetObject( n ) : pObject;
                CInstance  *pInstance = dynamic_cast<CInstance *>( pPart );
                CMesh      *pMesh = dynamic_cast<CMesh *>( pPart );
                SMeets      oMeets;

                    // A still one is met as it is; hairs are met by none.
                if ( dynamic_cast<CCurves *>( pPart ) || ( pMoving == NULL && ! ( pMesh && ! pInstance && pMesh->PosePlays() ) ) )
                    continue;
                if ( pInstance && ( pInstance->GetSource() == NULL || pInstance->GetSource()->PosePlays() ) )
                    continue;
                if ( pMesh && ( pMesh->GetGeometry() == NULL || pMesh->GetGeometry()->FaceCount() == 0 || ( ! pInstance && SameMesh( pMesh, pSkin ) ) ) )
                    continue;
                oMeets.pObject = pPart;
                if ( pMesh && ! pInstance && pMesh->PosePlays() )
                {
                    oMeets.pBends = pMesh;
                    oMeets.anCorners = pMesh->BentFaces();
                }
                else
                {
                    CVector oLow, oHigh;

                    if ( pPart->GetBounds( oLow, oHigh ) )
                    {
                        oMeets.oMiddle = ( S3( oLow ) + S3( oHigh ) ) * 0.5;
                        oMeets.nAcross = Long( S3( oHigh ) - oMeets.oMiddle );
                    }
                    pPart->PrepareToTrace();
                }
                oMeets.aoPlaces.reserve( nSteps );
                for ( size_t nAt = 0; nAt < nSteps; nAt++ )
                {
                    double nSince = (std::max)( 0, nFirst + (int)nAt ) * nStep;

                    if ( pAnimated )
                        oMeets.aoPlaces.push_back( BodyAt( pAnimated->PlacementAtFrame( oAnimation.nStart + (FLT)( nSince * oAnimation.nFps ) ) ) );
                    else
                        oMeets.aoPlaces.push_back( ( nAt == 0 ) ? BodyAt( pMoving ? pMoving->PlacementNow( 0.0 ) : SPlacement() ) : oMeets.aoPlaces[ 0 ] );
                }
                aoMeets.push_back( oMeets );
            }
        }
    }
}

CFur::CLoading::CLoading( void ) : m_papOuter( t_papLoading )
{
    t_papLoading = &m_apFurs;
}

CFur::CLoading::~CLoading( void )
{
    t_papLoading = m_papOuter;
}

CFur::CSharing::CSharing( const CFur *pFrom ) : m_pOuter( t_pSharing )
{
    t_pSharing = pFrom;
}

CFur::CSharing::~CSharing( void )
{
    t_pSharing = m_pOuter;
}

const CFur *CFur::CSharing::From( void )
{
    return t_pSharing;
}

CFur::CKeep::CKeep( void )
{
    t_nKeeping++;
}

CFur::CKeep::~CKeep( void )
{
    t_nKeeping--;
}

void CFur::SetSaveSettled( BOOL bSave )
{
    g_bSaveSettled = bSave;
}

BOOL CFur::Waits( void ) const
{
    return ( t_papLoading && ( ( m_bMotion && m_anMoved.empty() ) || ( PosePlays() && m_aoPosedAt.empty() ) ||
                                ( m_bAutoDetail && ! m_bFitted ) ) ) ? TRUE : FALSE;
}

void CFur::Register( void )
{
    if ( ( m_bMotion || PosePlays() || m_bAutoDetail ) && t_papLoading && t_nKeeping == 0 )
        t_papLoading->push_back( this );
}

void CFur::Unregister( void )
{
    if ( t_papLoading )
        t_papLoading->erase( std::remove( t_papLoading->begin(), t_papLoading->end(), this ), t_papLoading->end() );
}

void CFur::MotionToJson( IASLib::CObjectNode &oNode ) const
{
    if ( ! m_bMotion )
        return;

    IASLib::CObjectNode *pMotion = oNode.putObject( "motion" );

    RayJson::PutVector( *pMotion, "gravity", m_oMotion.oGravity );
    RayJson::PutVector( *pMotion, "wind", m_oMotion.oWind );
    RayJson::PutNumber( *pMotion, "gust", m_oMotion.nGust );
    RayJson::PutNumber( *pMotion, "gustScale", m_oMotion.nGustScale );
    RayJson::PutNumber( *pMotion, "stiffness", m_oMotion.nStiffness );
    RayJson::PutNumber( *pMotion, "drag", m_oMotion.nDrag );
    RayJson::PutNumber( *pMotion, "damping", m_oMotion.nDamping );
    RayJson::PutNumber( *pMotion, "friction", m_oMotion.nFriction );
    RayJson::PutNumber( *pMotion, "thickness", m_oMotion.nThickness );
    if ( m_oMotion.nPush != 0.0 )
        RayJson::PutNumber( *pMotion, "push", m_oMotion.nPush );
    pMotion->put( "movers", m_oMotion.nMovers );
    RayJson::PutNumber( *pMotion, "settle", m_oMotion.nSettle );
    RayJson::PutNumber( *pMotion, "step", m_oMotion.nStep );
    if ( ! m_anMoved.empty() && ( RayJson::EmbeddingData() || g_bSaveSettled || m_bMovedGiven || t_nKeeping > 0 ) )
    {
        IASLib::CObjectNode *pBaked = pMotion->putObject( "baked" );
        IASLib::CArrayNode  *pPoints;

        RayJson::PutNumber( *pBaked, "frame", m_nMovedFrame );
        pPoints = pBaked->putArray( "points" );
        for ( size_t n = 0; n + 2 < m_anMoved.size(); n += 3 )
            RayJson::AddVector( *pPoints, CVector( m_anMoved[ n ], m_anMoved[ n + 1 ], m_anMoved[ n + 2 ] ) );
    }
}

BOOL CFur::MotionFromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "gravity", "wind", "gust", "gustScale", "stiffness", "drag", "damping", "friction",
                                              "thickness", "push", "movers", "settle", "step", "baked", NULL };
    static const char *const astrBaked[] = { "frame", "points", NULL };
    const IASLib::CJsonNode *pMotion = oNode.get( "motion" );

    m_bMotion = FALSE;
    m_bMovedGiven = FALSE;
    m_anMoved.clear();
    if ( pMotion == NULL )
        return TRUE;

    RayJson::CWhere oWhere( "motion" );
    SMotion        &oMotion = m_oMotion;

    oMotion = SMotion();
    if ( ! RayJson::OnlyFields( *pMotion, astrFields ) || ! RayJson::GetVector( *pMotion, "gravity", oMotion.oGravity, FALSE ) ||
         ! RayJson::GetVector( *pMotion, "wind", oMotion.oWind, FALSE ) || ! RayJson::GetNumber( *pMotion, "gust", oMotion.nGust, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "gustScale", oMotion.nGustScale, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "stiffness", oMotion.nStiffness, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "drag", oMotion.nDrag, FALSE ) || ! RayJson::GetNumber( *pMotion, "damping", oMotion.nDamping, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "friction", oMotion.nFriction, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "thickness", oMotion.nThickness, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "push", oMotion.nPush, FALSE ) ||
         ! RayJson::GetInt( *pMotion, "movers", oMotion.nMovers, 1, MOST_MOVERS, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "settle", oMotion.nSettle, FALSE ) || ! RayJson::GetNumber( *pMotion, "step", oMotion.nStep, FALSE ) )
        return FALSE;
    if ( ! ( oMotion.nGust >= 0.0 ) || ! ( oMotion.nStiffness >= 0.0 ) || ! ( oMotion.nDrag >= 0.0 ) || ! ( oMotion.nDamping >= 0.0 ) ||
         ! ( oMotion.nFriction >= 0.0 ) || ! ( oMotion.nThickness >= 0.0 ) )
        return RayJson::Fail( "gust, stiffness, drag, damping, friction and thickness must be 0 or more" );
    if ( ! ( oMotion.nPush >= 0.0 && oMotion.nPush <= 4.0 ) )
        return RayJson::Fail( "push must be from 0 to 4" );
    if ( ! ( oMotion.nGustScale > 0.0 ) )
        return RayJson::Fail( "gustScale must be more than 0" );
    if ( ! ( oMotion.nStep >= 0.0001 && oMotion.nStep <= 0.1 ) )
        return RayJson::Fail( "step must be from 0.0001 to 0.1 seconds" );
    if ( ! ( oMotion.nSettle >= 0.0 && oMotion.nSettle <= LONGEST ) )
        return RayJson::Fail( "settle must be from 0 to 3600 seconds" );
    m_bMotion = TRUE;

    if ( const IASLib::CJsonNode *pBaked = pMotion->get( "baked" ) )
    {
        RayJson::CWhere          oBaked( "baked" );
        const IASLib::CJsonNode *pPoints;

        if ( ! RayJson::OnlyFields( *pBaked, astrBaked ) || ! RayJson::GetNumber( *pBaked, "frame", m_nMovedFrame, TRUE ) ||
             ( pPoints = RayJson::Field( *pBaked, "points", TRUE ) ) == NULL )
            return FALSE;

        RayJson::CWhere oPoints( "points" );

        if ( ! pPoints->isArray() || pPoints->size() != oMotion.nMovers * m_nPoints )
            return RayJson::Fail( "must be a list of movers times points places" );
        m_anMoved.reserve( (size_t)pPoints->size() * 3 );
        for ( int n = 0; n < pPoints->size(); n++ )
        {
            RayJson::CWhere oPoint( "", n );
            CVector         oAt;

            if ( ! RayJson::ToVector( *pPoints->get( n ), oAt ) )
                return FALSE;
            m_anMoved.push_back( oAt.GetX() );
            m_anMoved.push_back( oAt.GetY() );
            m_anMoved.push_back( oAt.GetZ() );
        }
        m_bMovedGiven = ( t_nKeeping == 0 && ! RayJson::EmbeddingData() ) ? TRUE : FALSE;
    }
    return TRUE;
}

BOOL CFur::Settle( const RayKeys::SAnimation &oAnimation, const std::vector<CObjects *> &apScene, const CAnimated *pCarrier )
{
    const FLT                   nFrame = oAnimation.nFrame;

    if ( ! m_bMotion )
        return TRUE;
    if ( ! m_anMoved.empty() && m_nMovedFrame == nFrame )
        return m_bPosedAnew ? Prepare() : TRUE;
    if ( ! m_pSkin || ! m_pSkin->GetGeometry() || m_pSkin->GetGeometry()->FaceCount() == 0 )
        return TRUE;

    const double    nStep = m_oMotion.nStep;
    const double    nSeconds = ( oAnimation.nFps > 0.0 ) ? ( nFrame - oAnimation.nStart ) / oAnimation.nFps : 0.0;
    const int       nSettle = (int)ceil( ( m_oMotion.nSettle / nStep ) - 1e-6 );
    const size_t    nPoints = (size_t)m_nPoints;
    const size_t    nMovers = (size_t)m_oMotion.nMovers;
    const BOOL      bPlays = PosePlays();

    if ( nSeconds > LONGEST )
        return RayJson::Fail( "fur can move for an hour of the animation at most" );

        // The steps are always the same ones, counted from the animation's
        // start, so a frame comes out alike whichever were made before it.
    const int       nWanted = nSettle + (int)( (std::max)( 0.0, floor( ( nSeconds / nStep ) + 0.5 ) ) );
    const BOOL      bAfresh = ( m_anAt.size() != nMovers * nPoints * 3 || m_nStepsMade > nWanted ) ? TRUE : FALSE;
    const int       nFrom = bAfresh ? 0 : m_nStepsMade;
    std::vector<SBody> aoBodies( (size_t)( nWanted - nFrom ) + 1 );

    for ( size_t n = 0; n < aoBodies.size(); n++ )
    {
        SBody      &oBody = aoBodies[ n ];
        FLT         anZero[ 3 ] = { 0.0, 0.0, 0.0 };
        CVector     oAt = FromLocalPoint( anZero );
        SPlacement  oPlace;
        int         nSince = (std::max)( 0, nFrom + (int)n - nSettle );

        if ( pCarrier )
            oPlace = pCarrier->PlacementAtFrame( oAnimation.nStart + (FLT)( nSince * nStep * oAnimation.nFps ) );
        oBody.oAt = S3( pCarrier ? oPlace.Point( oAt ) : oAt );
        for ( int c = 0; c < 3; c++ )
        {
            FLT     anAxis[ 3 ] = { ( c == 0 ) ? 1.0 : 0.0, ( c == 1 ) ? 1.0 : 0.0, ( c == 2 ) ? 1.0 : 0.0 };
            CVector oAxis = FromLocalDirection( anAxis );

            oBody.aoAxes[ c ] = S3( pCarrier ? oPlace.Direction( oAxis ) : oAxis );
        }
    }

    std::vector<double> anAreas;
    std::vector<SRoot>  aoRoots;
    std::vector<double> anRest;

    if ( ! SkinAreas( anAreas ) )
        return FALSE;
    PrepareGuides();
    RestMovers( anAreas, aoRoots, anRest );

        // The scene's objects that stand still and that a hair could reach.
        // (On a skin that bends, for each stretch of steps.)
    double                  nReach = 0.0;
    double                  nLongest = 0.0;
    S3                      oLow( 1e300, 1e300, 1e300 ), oHigh( -1e300, -1e300, -1e300 );
    std::vector<CObjects *> apNear;

    for ( size_t n = 0; n < nMovers; n++ )
    {
        double nLong = 0.0;

        for ( size_t p = 1; p < nPoints; p++ )
            nLong += Long( S3( &anRest[ ( ( n * nPoints ) + p ) * 3 ] ) - S3( &anRest[ ( ( n * nPoints ) + p - 1 ) * 3 ] ) );
        nReach = (std::max)( nReach, Long( S3( aoRoots[ n ].anAt ) ) + nLong + m_oMotion.nThickness );
        nLongest = (std::max)( nLongest, nLong + m_oMotion.nThickness );
    }
    for ( const SBody &oBody : aoBodies )
    {
        oLow = S3( (std::min)( oLow.x, oBody.oAt.x - nReach ), (std::min)( oLow.y, oBody.oAt.y - nReach ), (std::min)( oLow.z, oBody.oAt.z - nReach ) );
        oHigh = S3( (std::max)( oHigh.x, oBody.oAt.x + nReach ), (std::max)( oHigh.y, oBody.oAt.y + nReach ), (std::max)( oHigh.z, oBody.oAt.z + nReach ) );
    }
    for ( CObjects *pObject : apScene )
    {
        CVector     oMinimum, oMaximum;

        if ( dynamic_cast<CMoving *>( pObject ) || dynamic_cast<CCurves *>( pObject ) )
            continue;

            // A mesh that bends is only where it is at this frame; those
            // that move are found below.
        CInstance  *pInstance = dynamic_cast<CInstance *>( pObject );
        CMesh      *pMesh = pInstance ? pInstance->GetSource() : dynamic_cast<CMesh *>( pObject );

        if ( pMesh && pMesh->PosePlays() )
            continue;
        if ( ! bPlays && pObject->GetBounds( oMinimum, oMaximum ) &&
             ( oMinimum.GetX() > oHigh.x || oMinimum.GetY() > oHigh.y || oMinimum.GetZ() > oHigh.z ||
               oMaximum.GetX() < oLow.x || oMaximum.GetY() < oLow.y || oMaximum.GetZ() < oLow.z ) )
            continue;
        pObject->PrepareToTrace();
        apNear.push_back( pObject );
    }
    m_pSkin->PrepareToTrace();

    std::vector<SMeets> aoMeets;
    std::vector<double> anFar( aoBodies.size(), nReach );       // how far from its middle the fur gets, by step
    BOOL                bBends = FALSE;

    FindMoving( oAnimation, nStep, apScene, m_pSkin.get(), nFrom - nSettle, aoBodies.size(), aoMeets );
    for ( SMeets &oMeets : aoMeets )
        bBends = ( bBends || oMeets.pBends ) ? TRUE : FALSE;

    if ( bAfresh )
    {
        m_anAt.assign( nMovers * nPoints * 3, 0.0 );
        m_anSpeed.assign( nMovers * nPoints * 3, 0.0 );
    }
    m_anMoved.assign( nMovers * nPoints * 3, 0.0 );

    const S3        oGravity( m_oMotion.oGravity );
    const S3        oWind( m_oMotion.oWind );
    const double    nWind = Long( oWind );
    const double    nDrag = m_oMotion.nDrag;
    const double    nDamping = m_oMotion.nDamping;
    const int       BLOCK = 8;

        // On a skin that bends: a stretch of steps at a time, with the skin
        // as it is after each.
    struct SSkinStep
    {
        CFurSkin::SBent     oBent;
        CMesh               oMesh;
        S3                  oLow, oHigh;
    };
    const size_t                                STRETCH = 32;
    const size_t                                nSteps = aoBodies.size() - 1;
    std::vector< std::shared_ptr<SSkinStep> >   apSkins;
    CMix                                        aoSkinAt;
    size_t                                      nStretch = 0;
    const std::vector<CObjects *>               apStill( apNear );
    auto                                        BendTo = [ & ]( size_t nBody ) -> BOOL
    {
        CMix                aoMix;
        std::vector<CMix>   aaoNone;
        int                 nSince = (std::max)( 0, nFrom + (int)nBody - nSettle );

        m_pSkin->PoseSteps( oAnimation.nStart + (FLT)( nSince * nStep * oAnimation.nFps ), oAnimation.nFps, 0.0, aoMix, aaoNone );
        if ( ! apSkins.empty() && aoMix == aoSkinAt )
        {
            apSkins.push_back( apSkins.back() );
            return TRUE;
        }

        std::shared_ptr<SSkinStep>  pSkin = std::make_shared<SSkinStep>();
        std::vector<CVector>        aoVertices;

        if ( ! BendSkin( aoMix, pSkin->oBent, &aoVertices ) )
            return FALSE;
        if ( ! pSkin->oMesh.SetGeometry( aoVertices, m_pCarry->GetCorners(), FALSE, FALSE ) )
            return RayJson::Fail( "the mesh fur grows on can't be bent" );
        pSkin->oMesh.PrepareToTrace();

        CVector oMinimum, oMaximum;

        pSkin->oMesh.GetBounds( oMinimum, oMaximum );
        pSkin->oLow = S3( oMinimum );
        pSkin->oHigh = S3( oMaximum );
        aoSkinAt = aoMix;
        apSkins.push_back( pSkin );
        return TRUE;
    };

        // The same for one of the scene's meshes that bend, all these steps
        // at once.
    auto MeetSteps = [ & ]( SMeets &oMeets, size_t nFirst, size_t nLast ) -> BOOL
    {
        std::vector< std::shared_ptr<SShape> >  apShapes, apNew;

        for ( size_t n = nFirst; n <= nLast; n++ )
        {
            std::shared_ptr<SShape> pShape = std::make_shared<SShape>();
            std::vector<CMix>       aaoNone;
            int                     nSince = (std::max)( 0, nFrom + (int)n - nSettle );

            oMeets.pBends->PoseSteps( oAnimation.nStart + (FLT)( nSince * nStep * oAnimation.nFps ), oAnimation.nFps, 0.0, pShape->aoMix, aaoNone );
            pShape->oFur = oMeets.aoPlaces[ n ].Unpoint( aoBodies[ n ].oAt );
            pShape->nFar = anFar[ n ];
            if ( ! apShapes.empty() && apShapes.back()->aoMix == pShape->aoMix && apShapes.back()->nFar == pShape->nFar &&
                 ! ( Long( apShapes.back()->oFur - pShape->oFur ) > 0.0 ) )
                pShape = apShapes.back();
            else
                apNew.push_back( pShape );
            apShapes.push_back( pShape );
        }
        RayParallel::For( (int)apNew.size(), [ & ]( int nNew )
        {
            SShape             &oShape = *apNew[ (size_t)nNew ];
            std::vector<int>    anFaces;
            CVector             oMinimum, oMaximum;

            if ( ! oMeets.pBends->BentAt( oShape.aoMix, oShape.aoVertices, oShape.strError ) )
                return;
            for ( size_t n = 0; n + 2 < oMeets.anCorners.size(); n += 3 )
            {
                double anLow[ 3 ] = { 1e300, 1e300, 1e300 }, anHigh[ 3 ] = { -1e300, -1e300, -1e300 };
                double anFur[ 3 ] = { oShape.oFur.x, oShape.oFur.y, oShape.oFur.z };
                double nOff = 0.0;

                for ( size_t c = 0; c < 3; c++ )
                {
                    S3      oAt( oShape.aoVertices[ (size_t)oMeets.anCorners[ n + c ] ] );
                    double  anAt[ 3 ] = { oAt.x, oAt.y, oAt.z };

                    for ( size_t nAxis = 0; nAxis < 3; nAxis++ )
                    {
                        anLow[ nAxis ] = (std::min)( anLow[ nAxis ], anAt[ nAxis ] );
                        anHigh[ nAxis ] = (std::max)( anHigh[ nAxis ], anAt[ nAxis ] );
                    }
                }
                for ( size_t nAxis = 0; nAxis < 3; nAxis++ )
                {
                    double nBy = (std::max)( (std::max)( anLow[ nAxis ] - anFur[ nAxis ], anFur[ nAxis ] - anHigh[ nAxis ] ), 0.0 );

                    nOff += nBy * nBy;
                }
                if ( nOff <= oShape.nFar * oShape.nFar )
                    anFaces.insert( anFaces.end(), oMeets.anCorners.begin() + (std::ptrdiff_t)n, oMeets.anCorners.begin() + (std::ptrdiff_t)( n + 3 ) );
            }
            if ( anFaces.empty() )
                return;
            if ( ! oShape.oMesh.SetGeometry( oShape.aoVertices, anFaces, FALSE, FALSE ) )
            {
                oShape.strError = "can't be bent";
                return;
            }
            oShape.oMesh.PrepareToTrace();
            oShape.oMesh.GetBounds( oMinimum, oMaximum );
            oShape.oLow = S3( oMinimum );
            oShape.oHigh = S3( oMaximum );
            oShape.bNear = TRUE;
        } );
        for ( const std::shared_ptr<SShape> &pShape : apNew )
        {
            if ( ! pShape->strError.empty() )
                return RayJson::Fail( "a model fur meets " + pShape->strError );
        }
        oMeets.apShapes.swap( apShapes );
        return TRUE;
    };
        // Whether a thing's ball reaches the fur's.
    auto IsNear = [ & ]( const SMeets &oMeets, size_t nBody ) -> BOOL
    {
        return ( Long( oMeets.aoPlaces[ nBody ].Point( oMeets.oMiddle ) - aoBodies[ nBody ].oAt ) <= oMeets.nAcross + anFar[ nBody ] ) ? TRUE : FALSE;
    };

    std::vector<S3> aoGroomed;
    const double    nRoom = ( nMovers > 1 ) ? m_oMotion.nPush * sqrt( anAreas.back() / (double)nMovers ) : 0.0;

    if ( nRoom > 0.0 )
    {
        aoGroomed.resize( nMovers * nPoints );
        for ( size_t n = 0; n < nMovers; n++ )
            for ( size_t p = 0; p < nPoints; p++ )
                aoGroomed[ ( n * nPoints ) + p ] = S3( aoRoots[ n ].anAt ) + S3( &anRest[ ( ( n * nPoints ) + p ) * 3 ] );
    }

    do
    {
    const size_t    nFirst = nStretch;
    const size_t    nLast = ( bPlays || bBends ) ? (std::min)( nSteps, nFirst + STRETCH ) : nSteps;

    if ( bPlays )
    {
            // The last of the stretch before is the first of this.
        if ( ! apSkins.empty() )
            apSkins.erase( apSkins.begin(), apSkins.end() - 1 );
        for ( size_t n = nFirst + apSkins.size(); n <= nLast; n++ )
        {
            if ( ! BendTo( n ) )
                return FALSE;
        }
        oLow = S3( 1e300, 1e300, 1e300 );
        oHigh = S3( -1e300, -1e300, -1e300 );
        for ( size_t n = nFirst; n <= nLast; n++ )
        {
            const SSkinStep &oSkin = *apSkins[ n - nFirst ];

            for ( int nCorner = 0; nCorner < 8; nCorner++ )
            {
                S3 oAt = aoBodies[ n ].Point( S3( ( nCorner & 1 ) ? oSkin.oHigh.x : oSkin.oLow.x, ( nCorner & 2 ) ? oSkin.oHigh.y : oSkin.oLow.y,
                                                  ( nCorner & 4 ) ? oSkin.oHigh.z : oSkin.oLow.z ) );

                oLow = S3( (std::min)( oLow.x, oAt.x - nLongest ), (std::min)( oLow.y, oAt.y - nLongest ), (std::min)( oLow.z, oAt.z - nLongest ) );
                oHigh = S3( (std::max)( oHigh.x, oAt.x + nLongest ), (std::max)( oHigh.y, oAt.y + nLongest ), (std::max)( oHigh.z, oAt.z + nLongest ) );
                anFar[ n ] = ( nCorner == 0 ) ? 0.0 : anFar[ n ];
                anFar[ n ] = (std::max)( anFar[ n ], Long( oAt - aoBodies[ n ].oAt ) + ( 1.5 * nLongest ) );
            }
        }
        apNear.clear();
        for ( CObjects *pObject : apStill )
        {
            CVector     oMinimum, oMaximum;

            if ( ! pObject->GetBounds( oMinimum, oMaximum ) ||
                 ! ( oMinimum.GetX() > oHigh.x || oMinimum.GetY() > oHigh.y || oMinimum.GetZ() > oHigh.z ||
                     oMaximum.GetX() < oLow.x || oMaximum.GetY() < oLow.y || oMaximum.GetZ() < oLow.z ) )
                apNear.push_back( pObject );
        }
    }

        // What moves near it in each step.
    struct SStepMeets
    {
        const SMeets               *pMeets;
        const SShape               *pShape;         // a mesh that bends, after the step
        std::unique_ptr<CNearFaces> pFaces;         // and where its skin goes in it
    };
    std::vector< std::vector<SStepMeets> > aaoSteps( nLast - nFirst );

    for ( SMeets &oMeets : aoMeets )
    {
        if ( oMeets.pBends && ! MeetSteps( oMeets, nFirst, nLast ) )
            return FALSE;
        for ( size_t n = nFirst; n < nLast; n++ )
        {
            SStepMeets oStep;

            oStep.pMeets = &oMeets;
            oStep.pShape = oMeets.pBends ? oMeets.apShapes[ n + 1 - nFirst ].get() : NULL;
            if ( oStep.pShape ? oStep.pShape->bNear : ( IsNear( oMeets, n + 1 ) || IsNear( oMeets, n ) ) )
                aaoSteps[ n - nFirst ].push_back( std::move( oStep ) );
        }
    }
    if ( bBends )
        RayParallel::For( (int)aaoSteps.size(), [ & ]( int nIn )
        {
            const size_t n = nFirst + (size_t)nIn;

            for ( SStepMeets &oStep : aaoSteps[ (size_t)nIn ] )
            {
                if ( oStep.pShape == NULL )
                    continue;

                const S3 oAt = oStep.pMeets->aoPlaces[ n ].Unpoint( aoBodies[ n ].oAt );
                const S3 oFar( anFar[ n ], anFar[ n ], anFar[ n ] );

                oStep.pFaces.reset( new CNearFaces( oStep.pMeets->apShapes[ (size_t)nIn ].get(), oStep.pShape, oStep.pMeets->anCorners,
                                                    (std::max)( (double)m_oMotion.nThickness, 0.01 * nLongest ), oAt - oFar, oAt + oFar ) );
            }
        } );

        // Where a hair's own frame is after step n: its spot of a skin that
        // bends goes its own way.
    auto BodyOf = [ & ]( size_t nMover, size_t n ) -> SBody
    {
        const SBody        &oBody = aoBodies[ n ];
        CFurSkin::SFrame    oFrame;
        SBody               oOwn;

        if ( ! bPlays )
            return oBody;
        m_pCarry->Carry( apSkins[ n - nFirst ]->oBent, aoRoots[ nMover ].nFace, aoRoots[ nMover ].anShare, oFrame );
        for ( int c = 0; c < 3; c++ )
            oOwn.aoAxes[ c ] = oBody.Direction( S3( oFrame.aanTurn[ 0 ][ c ], oFrame.aanTurn[ 1 ][ c ], oFrame.aanTurn[ 2 ][ c ] ) );
        oOwn.oAt = oBody.Point( S3( oFrame.anAt ) ) - oOwn.Direction( S3( aoRoots[ nMover ].anAt ) );
        return oOwn;
    };

        // A mover as the steps before left it.
    auto Begin = [ & ]( size_t nMover, SGoing &oGoing )
    {
        const double   *anAt = &m_anAt[ nMover * nPoints * 3 ];
        const double   *anSpeed = &m_anSpeed[ nMover * nPoints * 3 ];
        const S3        oRoot( aoRoots[ nMover ].anAt );

        oGoing.aoAt.resize( nPoints );
        oGoing.aoSpeed.resize( nPoints );
        oGoing.aoNext.resize( nPoints );
        oGoing.nLong = 0.0;
        oGoing.bHair = oGoing.oRod.Set( &anRest[ nMover * nPoints * 3 ], m_nPoints, m_oMotion.nStiffness, nStep );
        if ( ! oGoing.bHair )
            return;
        for ( size_t p = 0; p < nPoints; p++ )
        {
            oGoing.nLong += oGoing.oRod.anLong[ p ];
            oGoing.aoAt[ p ] = ( bAfresh && nFirst == 0 ) ? BodyOf( nMover, 0 ).Point( oRoot + oGoing.oRod.aoRest[ p ] ) : S3( &anAt[ p * 3 ] );
            oGoing.aoSpeed[ p ] = S3( &anSpeed[ p * 3 ] );
        }

            // Hairs as thick as a hundredth of their length at least, or
            // they would be found inside the skin through rounding.
        oGoing.nThick = (std::max)( (double)m_oMotion.nThickness, 0.01 * oGoing.nLong );
        oGoing.oIs = BodyOf( nMover, nFirst );
    };

        // Step n: where it goes if nothing is in its way.
    auto Go = [ & ]( size_t nMover, SGoing &oGoing, size_t n )
    {
        const SRod         &oRod = oGoing.oRod;
        std::vector<S3>    &aoAt = oGoing.aoAt;
        std::vector<S3>    &aoNext = oGoing.aoNext;
        const S3            oRoot( aoRoots[ nMover ].anAt );
        const double        nNow = ( nFrom + (double)n - nSettle ) * nStep;

        oGoing.oWas = oGoing.oIs;
        oGoing.oIs = BodyOf( nMover, n + 1 );
        aoNext[ 0 ] = oGoing.oIs.Point( oRoot );
        for ( size_t p = 1; p < nPoints; p++ )
        {
            S3  oAir = oWind;
            S3  oSkinSpeed = ( oGoing.oIs.Point( oRoot + oRod.aoRest[ p ] ) - oGoing.oWas.Point( oRoot + oRod.aoRest[ p ] ) ) * ( 1.0 / nStep );

            if ( m_oMotion.nGust > 0.0 && nWind > 0.0 )
            {
                S3 oQ = ( aoAt[ p ] - ( oWind * nNow ) ) * ( 1.0 / m_oMotion.nGustScale );

                oAir = oAir + ( S3( RayWind::Noise( oQ.x, oQ.y, oQ.z, 1u ), RayWind::Noise( oQ.x, oQ.y, oQ.z, 2u ),
                                    RayWind::Noise( oQ.x, oQ.y, oQ.z, 3u ) ) * ( m_oMotion.nGust * nWind ) );
            }
            aoNext[ p ] = ( oGoing.aoSpeed[ p ] + ( ( oGravity + ( oAir * nDrag ) + ( oSkinSpeed * nDamping ) ) * nStep ) ) *
                          ( 1.0 / ( 1.0 + ( nStep * ( nDrag + nDamping ) ) ) );
            aoNext[ p ] = aoAt[ p ] + ( aoNext[ p ] * nStep );
        }
        oRod.Bend( aoNext, oGoing.oIs, nStep );
        oRod.Straighten( aoNext, 6 );
    };

        // And where it ends up, with all that is.
    auto Meet = [ & ]( size_t nMover, SGoing &oGoing, size_t n )
    {
        std::vector<S3>    &aoAt = oGoing.aoAt;
        std::vector<S3>    &aoNext = oGoing.aoNext;
        const SBody        &oIs = oGoing.oIs;
        const SBody        &oWas = oGoing.oWas;
        const double        nThick = oGoing.nThick;

        for ( size_t p = 1; p < nPoints; p++ )
        {
                // The skin, in its own frame, then the scene.
            const SBody    &oBody = bPlays ? aoBodies[ n + 1 ] : oIs;
            S3              oIn = oBody.Unpoint( aoNext[ p ] );
            S3              oBefore = oIn;

            if ( bPlays )
            {
                    // From where it would be if it had only gone with its
                    // root; and a piece doesn't go into the skin that has
                    // come to meet it.
                CMesh  *pBent = &apSkins[ n + 1 - nFirst ]->oMesh;
                S3      oLast = oBody.Unpoint( ( p > 1 ) ? aoNext[ p - 1 ] : aoNext[ 0 ] + ( oIs.Direction( S3( aoRoots[ nMover ].anNormal ) ) * nThick ) );

                KeepOff( pBent, oBody.Unpoint( oIs.Point( oWas.Unpoint( aoAt[ p ] ) ) ), oIn, nThick, m_oMotion.nFriction );
                KeepOff( pBent, oLast, oIn, nThick, 0.0 );
            }
            else
                KeepOff( m_pSkin.get(), oWas.Unpoint( aoAt[ p ] ), oIn, nThick, m_oMotion.nFriction );
            if ( Dot( oIn - oBefore, oIn - oBefore ) > 0.0 )
                aoNext[ p ] = oBody.Point( oIn );
            for ( CObjects *pObject : apNear )
                KeepOff( pObject, aoAt[ p ], aoNext[ p ], nThick, m_oMotion.nFriction );

                // What moves: how the point goes as that sees it.
            for ( const SStepMeets &oStep : aaoSteps[ n - nFirst ] )
            {
                const SMeets   &oMeets = *oStep.pMeets;
                S3              oFrom = oMeets.aoPlaces[ n ].Unpoint( aoAt[ p ] );
                S3              oTo = oMeets.aoPlaces[ n + 1 ].Unpoint( aoNext[ p ] );
                const S3        oWent = oTo;

                if ( oStep.pShape )
                {
                    const S3 &oFloor = oStep.pShape->oLow, &oTop = oStep.pShape->oHigh;
                    double    nNear = Long( oTo - oFrom ) + ( 4.0 * nThick );

                    oFrom = oStep.pFaces->Carried( oFrom );
                    nNear = (std::max)( nNear, Long( oTo - oFrom ) + ( 4.0 * nThick ) );
                    if ( oTo.x < oFloor.x - nNear || oTo.y < oFloor.y - nNear || oTo.z < oFloor.z - nNear || oTo.x > oTop.x + nNear ||
                         oTo.y > oTop.y + nNear || oTo.z > oTop.z + nNear )
                        continue;
                    KeepOff( const_cast<CMesh *>( &oStep.pShape->oMesh ), oFrom, oTo, nThick, m_oMotion.nFriction );
                }
                else
                {
                    if ( Long( oTo - oMeets.oMiddle ) > oMeets.nAcross + Long( oTo - oFrom ) + ( 4.0 * nThick ) )
                        continue;
                    KeepOff( oMeets.pObject, oFrom, oTo, nThick, m_oMotion.nFriction );
                }
                if ( Dot( oTo - oWent, oTo - oWent ) > 0.0 )
                    aoNext[ p ] = oMeets.aoPlaces[ n + 1 ].Point( oTo );
            }
        }
        for ( size_t p = 0; p < nPoints; p++ )
        {
            oGoing.aoSpeed[ p ] = ( aoNext[ p ] - aoAt[ p ] ) * ( 1.0 / nStep );
            aoAt[ p ] = aoNext[ p ];
        }
    };

        // Where that leaves it, from its root in the skin's frame, for a
        // hair of length 1 and rounded as a saved scene is.
    auto End = [ & ]( size_t nMover, const SGoing &oGoing )
    {
        double     *anAt = &m_anAt[ nMover * nPoints * 3 ];
        double     *anSpeed = &m_anSpeed[ nMover * nPoints * 3 ];
        const S3    oRoot( aoRoots[ nMover ].anAt );

        if ( ! oGoing.bHair )
            return;
        for ( size_t p = 0; p < nPoints; p++ )
        {
            S3 oShape = ( oGoing.oIs.Unpoint( oGoing.aoAt[ p ] ) - oRoot ) * ( 1.0 / oGoing.nLong );

            m_anMoved[ ( ( ( nMover * nPoints ) + p ) * 3 ) ] = RayJson::Rounded( oShape.x );
            m_anMoved[ ( ( ( nMover * nPoints ) + p ) * 3 ) + 1 ] = RayJson::Rounded( oShape.y );
            m_anMoved[ ( ( ( nMover * nPoints ) + p ) * 3 ) + 2 ] = RayJson::Rounded( oShape.z );
            anAt[ ( p * 3 ) ] = oGoing.aoAt[ p ].x;
            anAt[ ( p * 3 ) + 1 ] = oGoing.aoAt[ p ].y;
            anAt[ ( p * 3 ) + 2 ] = oGoing.aoAt[ p ].z;
            anSpeed[ ( p * 3 ) ] = oGoing.aoSpeed[ p ].x;
            anSpeed[ ( p * 3 ) + 1 ] = oGoing.aoSpeed[ p ].y;
            anSpeed[ ( p * 3 ) + 2 ] = oGoing.aoSpeed[ p ].z;
        }
    };

    if ( ! ( nRoom > 0.0 ) )
    {
            // Each mover goes its own way, so they can be shared out.
        RayParallel::For( (int)( ( nMovers + BLOCK - 1 ) / BLOCK ), [ & ]( int nBlock )
        {
            for ( size_t nMover = (size_t)nBlock * BLOCK; nMover < (std::min)( nMovers, (size_t)( nBlock + 1 ) * BLOCK ); nMover++ )
            {
                SGoing oGoing;

                Begin( nMover, oGoing );
                for ( size_t n = nFirst; oGoing.bHair && n < nLast; n++ )
                {
                    Go( nMover, oGoing, n );
                    Meet( nMover, oGoing, n );
                }
                End( nMover, oGoing );
            }
        } );
    }
    else
    {
            // They all take each step together.
        const int           PUSHES = 3;
        std::vector<SGoing> aoGoing( nMovers );
        std::vector<S3>     aoPushed( nMovers * nPoints );
        const int           nTeam = (int)(std::min)( nMovers, (size_t)RayParallel::Cores() );
        CTeam               oTeam( nTeam );
        auto                Nothing = []() {};

        for ( size_t nMover = 0; nMover < nMovers; nMover++ )
            Begin( nMover, aoGoing[ nMover ] );

        CPush               oPush( nRoom, m_oMotion.nFriction, aoGroomed, nPoints, aoGoing );
        auto                Sort = [ & ]() { oPush.Sort( aoGoing ); };

            // One job each, that ends when all the steps are done.
        RayParallel::For( nTeam, [ & ]( int )
        {
            std::vector<S3>     aoPush;
            std::vector<double> anBy;

            for ( size_t n = nFirst; n < nLast; n++ )
            {
                oTeam.Do( nMovers, [ & ]( size_t nMover )
                {
                    if ( aoGoing[ nMover ].bHair )
                        Go( nMover, aoGoing[ nMover ], n );
                }, Sort );
                for ( int nTime = 0; nTime < PUSHES; nTime++ )
                {
                    const BOOL  bLast = ( nTime + 1 == PUSHES ) ? TRUE : FALSE;
                    auto        Move = [ & ]( size_t nMover )
                    {
                        SGoing &oGoing = aoGoing[ nMover ];

                        if ( ! oGoing.bHair )
                            return;
                        for ( size_t p = 1; p < nPoints; p++ )
                            oGoing.aoNext[ p ] = oGoing.aoNext[ p ] + aoPushed[ ( nMover * nPoints ) + p ];
                        oGoing.oRod.Straighten( oGoing.aoNext, 2 );
                        if ( bLast )
                            Meet( nMover, oGoing, n );
                    };

                    oTeam.Do( nMovers, [ & ]( size_t nMover )
                    {
                        if ( ! aoGoing[ nMover ].bHair )
                            return;
                        oPush.Push( aoGoing, nMover, aoPush, anBy );
                        std::copy( aoPush.begin(), aoPush.end(), aoPushed.begin() + (std::ptrdiff_t)( nMover * nPoints ) );
                    }, Nothing );
                    if ( bLast )
                        oTeam.Do( nMovers, Move, Nothing );
                    else
                        oTeam.Do( nMovers, Move, Sort );
                }
            }
        }, nTeam );
        for ( size_t nMover = 0; nMover < nMovers; nMover++ )
            End( nMover, aoGoing[ nMover ] );
    }
    nStretch = nLast;
    }
    while ( nStretch < nSteps );
    m_nStepsMade = nWanted;
    m_nMovedFrame = nFrame;
    m_bMovedGiven = FALSE;
    return Prepare();
}
