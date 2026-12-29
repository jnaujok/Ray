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
#include <cmath>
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
                                              "thickness", "movers", "settle", "step", "baked", NULL };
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
         ! RayJson::GetInt( *pMotion, "movers", oMotion.nMovers, 1, MOST_MOVERS, FALSE ) ||
         ! RayJson::GetNumber( *pMotion, "settle", oMotion.nSettle, FALSE ) || ! RayJson::GetNumber( *pMotion, "step", oMotion.nStep, FALSE ) )
        return FALSE;
    if ( ! ( oMotion.nGust >= 0.0 ) || ! ( oMotion.nStiffness >= 0.0 ) || ! ( oMotion.nDrag >= 0.0 ) || ! ( oMotion.nDamping >= 0.0 ) ||
         ! ( oMotion.nFriction >= 0.0 ) || ! ( oMotion.nThickness >= 0.0 ) )
        return RayJson::Fail( "gust, stiffness, drag, damping, friction and thickness must be 0 or more" );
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

            // A mesh that bends is only where it is at this frame.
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

    do
    {
    const size_t    nFirst = nStretch;
    const size_t    nLast = bPlays ? (std::min)( nSteps, nFirst + STRETCH ) : nSteps;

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

        // Each mover goes its own way, so they can be shared out.
    RayParallel::For( (int)( ( nMovers + BLOCK - 1 ) / BLOCK ), [ & ]( int nBlock )
    {
        for ( size_t nMover = (size_t)nBlock * BLOCK; nMover < (std::min)( nMovers, (size_t)( nBlock + 1 ) * BLOCK ); nMover++ )
        {
            const S3        oRoot( aoRoots[ nMover ].anAt );
                // Where this hair's own frame is after step n: its spot of a
                // skin that bends goes its own way.
            auto            BodyOf = [ & ]( size_t n ) -> SBody
            {
                const SBody        &oBody = aoBodies[ n ];
                CFurSkin::SFrame    oFrame;
                SBody               oOwn;

                if ( ! bPlays )
                    return oBody;
                m_pCarry->Carry( apSkins[ n - nFirst ]->oBent, aoRoots[ nMover ].nFace, aoRoots[ nMover ].anShare, oFrame );
                for ( int c = 0; c < 3; c++ )
                    oOwn.aoAxes[ c ] = oBody.Direction( S3( oFrame.aanTurn[ 0 ][ c ], oFrame.aanTurn[ 1 ][ c ], oFrame.aanTurn[ 2 ][ c ] ) );
                oOwn.oAt = oBody.Point( S3( oFrame.anAt ) ) - oOwn.Direction( oRoot );
                return oOwn;
            };
            double         *anAt = &m_anAt[ nMover * nPoints * 3 ];
            double         *anSpeed = &m_anSpeed[ nMover * nPoints * 3 ];
            SRod            oRod;
            std::vector<S3> aoAt( nPoints ), aoSpeed( nPoints ), aoNext( nPoints );
            double          nLong = 0.0;

            if ( ! oRod.Set( &anRest[ nMover * nPoints * 3 ], m_nPoints, m_oMotion.nStiffness, nStep ) )
                continue;
            for ( size_t p = 0; p < nPoints; p++ )
            {
                nLong += oRod.anLong[ p ];
                aoAt[ p ] = ( bAfresh && nFirst == 0 ) ? BodyOf( 0 ).Point( oRoot + oRod.aoRest[ p ] ) : S3( &anAt[ p * 3 ] );
                aoSpeed[ p ] = S3( &anSpeed[ p * 3 ] );
            }

                // Hairs as thick as a hundredth of their length at least,
                // or they would be found inside the skin through rounding.
            const double nThick = (std::max)( (double)m_oMotion.nThickness, 0.01 * nLong );

            SBody        oIs = BodyOf( nFirst );

            for ( size_t n = nFirst; n < nLast; n++ )
            {
                const SBody     oWas = oIs;

                oIs = BodyOf( n + 1 );

                double          nNow = ( nFrom + (double)n - nSettle ) * nStep;

                aoNext[ 0 ] = oIs.Point( oRoot );
                for ( size_t p = 1; p < nPoints; p++ )
                {
                    S3  oAir = oWind;
                    S3  oSkinSpeed = ( oIs.Point( oRoot + oRod.aoRest[ p ] ) - oWas.Point( oRoot + oRod.aoRest[ p ] ) ) * ( 1.0 / nStep );

                    if ( m_oMotion.nGust > 0.0 && nWind > 0.0 )
                    {
                        S3 oQ = ( aoAt[ p ] - ( oWind * nNow ) ) * ( 1.0 / m_oMotion.nGustScale );

                        oAir = oAir + ( S3( RayWind::Noise( oQ.x, oQ.y, oQ.z, 1u ), RayWind::Noise( oQ.x, oQ.y, oQ.z, 2u ),
                                            RayWind::Noise( oQ.x, oQ.y, oQ.z, 3u ) ) * ( m_oMotion.nGust * nWind ) );
                    }
                    aoNext[ p ] = ( aoSpeed[ p ] + ( ( oGravity + ( oAir * nDrag ) + ( oSkinSpeed * nDamping ) ) * nStep ) ) *
                                  ( 1.0 / ( 1.0 + ( nStep * ( nDrag + nDamping ) ) ) );
                    aoNext[ p ] = aoAt[ p ] + ( aoNext[ p ] * nStep );
                }
                oRod.Bend( aoNext, oIs, nStep );
                oRod.Straighten( aoNext, 6 );
                for ( size_t p = 1; p < nPoints; p++ )
                {
                        // The skin, in its own frame, then the scene.
                    const SBody    &oBody = bPlays ? aoBodies[ n + 1 ] : oIs;
                    S3              oIn = oBody.Unpoint( aoNext[ p ] );
                    S3              oBefore = oIn;

                    if ( bPlays )
                    {
                            // From where it would be if it had only gone with
                            // its root; and a piece doesn't go into the skin
                            // that has come to meet it.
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
                }
                for ( size_t p = 0; p < nPoints; p++ )
                {
                    aoSpeed[ p ] = ( aoNext[ p ] - aoAt[ p ] ) * ( 1.0 / nStep );
                    aoAt[ p ] = aoNext[ p ];
                }
            }

                // Where that leaves it, from its root in the skin's frame,
                // for a hair of length 1 and rounded as a saved scene is.
            for ( size_t p = 0; p < nPoints; p++ )
            {
                S3 oShape = ( oIs.Unpoint( aoAt[ p ] ) - oRoot ) * ( 1.0 / nLong );

                m_anMoved[ ( ( ( nMover * nPoints ) + p ) * 3 ) ] = RayJson::Rounded( oShape.x );
                m_anMoved[ ( ( ( nMover * nPoints ) + p ) * 3 ) + 1 ] = RayJson::Rounded( oShape.y );
                m_anMoved[ ( ( ( nMover * nPoints ) + p ) * 3 ) + 2 ] = RayJson::Rounded( oShape.z );
                anAt[ ( p * 3 ) ] = aoAt[ p ].x;
                anAt[ ( p * 3 ) + 1 ] = aoAt[ p ].y;
                anAt[ ( p * 3 ) + 2 ] = aoAt[ p ].z;
                anSpeed[ ( p * 3 ) ] = aoSpeed[ p ].x;
                anSpeed[ ( p * 3 ) + 1 ] = aoSpeed[ p ].y;
                anSpeed[ ( p * 3 ) + 2 ] = aoSpeed[ p ].z;
            }
        }
    } );
    nStretch = nLast;
    }
    while ( nStretch < nSteps );
    m_nStepsMade = nWanted;
    m_nMovedFrame = nFrame;
    m_bMovedGiven = FALSE;
    return Prepare();
}
