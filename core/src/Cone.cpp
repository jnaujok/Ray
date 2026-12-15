/*************************************************************************
*   CCone                                                                *
*                                                                        *
*   A cone, or a truncated one, with or without flat caps. See Cone.h.   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"
#include "SharedBridge.h"
#include "SharedShapes.h"

#include "Cone.h"
#include "SceneJson.h"
#include "Motion.h"

#include <math.h>


CCone::CCone( void ) :
    m_oBase( 0.0, 0.0, 0.0 ),
    m_oTop( 0.0, 1.0, 0.0 ),
    m_nBaseRadius( 1.0 ),
    m_nTopRadius( 0.0 ),
    m_bCapped( TRUE )
{
    m_oMaterials.Add( new CDiffuseMaterial, 1.0 );
    m_oColor.Set( 0.5, 0.5, 0.5 );
    Prepare();
}

CCone::~CCone( void )
{
}


DYNAMIC_IMPLEMENTS( CCone, "cone" );

BOOL CCone::Set( const CVector &oBase, const CVector &oTop, FLT nBaseRadius, FLT nTopRadius, BOOL bCapped )
{
    m_oBase = oBase;
    m_oTop = oTop;
    m_nBaseRadius = nBaseRadius;
    m_nTopRadius = nTopRadius;
    m_bCapped = bCapped;
    return Prepare();
}

BOOL CCone::Prepare( void )
{
    if ( m_nBaseRadius < 0.0 || m_nTopRadius < 0.0 )
        return RayJson::Fail( "a radius can't be negative" );
    if ( m_nBaseRadius == 0.0 && m_nTopRadius == 0.0 )
        return RayJson::Fail( "the radii can't both be 0" );

    m_oAxis = m_oTop - m_oBase;
    m_nHeight = m_oAxis.Magnitude();
    if ( ! ( m_nHeight > 1e-12 ) )
        return RayJson::Fail( "the base and top can't be the same point" );
    m_oAxis = m_oAxis * ( 1.0 / m_nHeight );

    m_nSlope = ( m_nBaseRadius - m_nTopRadius ) / m_nHeight;

        // Across the axis: +x made square to it (or +z, for an axis near x),
        // then the axis's cross product with that. Standing on +y, these are
        // +x and +z, so u runs as it does on a sphere.
    CVector oReference( 1.0, 0.0, 0.0 );

    if ( ABS( m_oAxis.GetX() ) > 0.9 )
        oReference.Set( 0.0, 0.0, 1.0 );

    CVector oAlong = m_oAxis * oReference.Dot( m_oAxis );

    m_oAcross1 = oReference - oAlong;
    m_oAcross1.Normalize();
    m_oAcross2 = m_oAcross1.Cross( m_oAxis );

        // Hits closer than this to where a ray starts are the surface it
        // leaves from, found again through rounding.
    m_nMinimumT = 1e-6 * ( m_nHeight + m_nBaseRadius + m_nTopRadius );
    return TRUE;
}

void CCone::Local( CVector &oPoint, FLT &nAlong, FLT &nAcross1, FLT &nAcross2 )
{
    CVector oOffset = oPoint - m_oBase;

    nAlong = oOffset.Dot( m_oAxis );
    nAcross1 = oOffset.Dot( m_oAcross1 );
    nAcross2 = oOffset.Dot( m_oAcross2 );
}

BOOL CCone::Hit( CRay &oRay, FLT nMinimumT, FLT &nT )
{
        // The side, where the distance from the axis equals the radius
        // there, and the caps: the shared code's (SharedShapes.h), as the GPU
        // finds them.
    return RayShared::ConeHit<FLT>( RayBridge::Vec( oRay.GetX(), oRay.GetY(), oRay.GetZ() ), RayBridge::Vec( oRay.GetI(), oRay.GetJ(), oRay.GetK() ),
                                    RayBridge::Vec( m_oBase ), RayBridge::Vec( m_oAxis ), RayBridge::Vec( m_oAcross1 ), RayBridge::Vec( m_oAcross2 ), m_nHeight, m_nBaseRadius, m_nTopRadius, m_nSlope, m_bCapped ? true : false, nMinimumT, oRay.GetT(), nT ) ? TRUE : FALSE;
}

BOOL CCone::Intersect( CRay &oRay, CVector &oIntersect )
{
    FLT nT;

    if ( ! Hit( oRay, 0.0, nT ) )
        return FALSE;

    oRay.SetT( nT );
    oIntersect.Set( ( oRay.GetI() * nT ) + oRay.GetX(),
                    ( oRay.GetJ() * nT ) + oRay.GetY(),
                    ( oRay.GetK() * nT ) + oRay.GetZ() );
    return TRUE;
}

BOOL CCone::Intersect( CRay &oRay, CVector &oIntersect, CObjects *pIgnore )
{
    if ( pIgnore != this )
        return Intersect( oRay, oIntersect );
    if ( m_bCapped )
        return FALSE;

    FLT nT;

    if ( ! Hit( oRay, m_nMinimumT, nT ) )
        return FALSE;

    oRay.SetT( nT );
    oIntersect.Set( ( oRay.GetI() * nT ) + oRay.GetX(),
                    ( oRay.GetJ() * nT ) + oRay.GetY(),
                    ( oRay.GetK() * nT ) + oRay.GetZ() );
    return TRUE;
}

int CCone::PartAt( CVector &oPoint )
{
    FLT nY, nX, nZ;

    return RayShared::ConePart<FLT>( RayBridge::Vec( oPoint ), RayBridge::Vec( m_oBase ), RayBridge::Vec( m_oAxis ), RayBridge::Vec( m_oAcross1 ), RayBridge::Vec( m_oAcross2 ), m_nHeight, m_nBaseRadius, m_nTopRadius, m_nSlope, m_bCapped ? true : false, nY, nX, nZ );
}

CVector CCone::NormalAt( CVector &oPoint )
{
        // A cap's, or straight out from the axis tipped toward the top by
        // the slope (the shared code's, SharedShapes.h).
    return RayBridge::Vector( RayShared::ConeNormal<FLT>( RayBridge::Vec( oPoint ), RayBridge::Vec( m_oBase ), RayBridge::Vec( m_oAxis ), RayBridge::Vec( m_oAcross1 ), RayBridge::Vec( m_oAcross2 ), m_nHeight, m_nBaseRadius, m_nTopRadius, m_nSlope, m_bCapped ? true : false ) );
}

CColor CCone::Shade( CScene &oScene, CRay &oRay, CVector &oIntersect )
{
    CVector oNormal = NormalAt( oIntersect );

    return BaseShade( oScene, oRay, oIntersect, oNormal );
}

BOOL CCone::SurfaceCoords( CVector &oPoint, FLT &nU, FLT &nV )
{
        // Around and up the side, or across a cap as seen from outside (the
        // shared code's, SharedShapes.h).
    RayShared::ConeCoords<FLT>( RayBridge::Vec( oPoint ), RayBridge::Vec( m_oBase ), RayBridge::Vec( m_oAxis ), RayBridge::Vec( m_oAcross1 ), RayBridge::Vec( m_oAcross2 ), m_nHeight, m_nBaseRadius, m_nTopRadius, m_nSlope, m_bCapped ? true : false, nU, nV );
    return TRUE;
}

BOOL CCone::ReadEnds( const IASLib::CJsonNode &oNode )
{
    return RayJson::GetVector( oNode, "base", m_oBase, TRUE ) &&
           RayJson::GetVector( oNode, "top", m_oTop, TRUE ) &&
           RayJson::GetBool( oNode, "capped", m_bCapped, FALSE ) &&
           RayJson::GetColor( oNode, "color", m_oColor, FALSE ) &&
           m_oMaterials.FromJson( oNode, "materials" ) &&
           BumpFromJson( oNode );
}

void CCone::ToJson( IASLib::CObjectNode &oNode )
{
    RayJson::PutVector( oNode, "base", m_oBase );
    RayJson::PutVector( oNode, "top", m_oTop );
    RayJson::PutNumber( oNode, "baseRadius", m_nBaseRadius );
    RayJson::PutNumber( oNode, "topRadius", m_nTopRadius );
    RayJson::PutBool( oNode, "capped", m_bCapped );
    RayJson::PutColor( oNode, "color", m_oColor );
    m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
    BumpToJson( oNode );
}

BOOL CCone::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "base", "top", "baseRadius", "topRadius", "capped", "color", "materials", "bump", NULL };

    m_nTopRadius = 0.0;
    return RayJson::OnlyFields( oNode, astrFields ) &&
           RayJson::GetNumber( oNode, "baseRadius", m_nBaseRadius, TRUE ) &&
           RayJson::GetNumber( oNode, "topRadius", m_nTopRadius, FALSE ) &&
           ReadEnds( oNode ) &&
           Prepare();
}

    // A box a little larger than [anLow, anHigh], so hits a hair outside the
    // exact shape (as some tests allow) are inside it.
static void PadBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ], CVector &oMinimum, CVector &oMaximum )
{
    FLT nMargin = 1e-6 * ( 1.0 + ( anHigh[ 0 ] - anLow[ 0 ] ) + ( anHigh[ 1 ] - anLow[ 1 ] ) + ( anHigh[ 2 ] - anLow[ 2 ] ) );

    oMinimum.Set( anLow[ 0 ] - nMargin, anLow[ 1 ] - nMargin, anLow[ 2 ] - nMargin );
    oMaximum.Set( anHigh[ 0 ] + nMargin, anHigh[ 1 ] + nMargin, anHigh[ 2 ] + nMargin );
}

BOOL CCone::GetBounds( CVector &oMinimum, CVector &oMaximum )
{
    FLT anAxis[ 3 ] = { m_oAxis.GetX(), m_oAxis.GetY(), m_oAxis.GetZ() };
    FLT anBase[ 3 ] = { m_oBase.GetX(), m_oBase.GetY(), m_oBase.GetZ() };
    FLT anTop[ 3 ] = { m_oTop.GetX(), m_oTop.GetY(), m_oTop.GetZ() };
    FLT anLow[ 3 ], anHigh[ 3 ];

        // The box around the two end circles: a circle of radius r square to
        // the axis reaches r * sqrt( 1 - axis^2 ) along each scene axis.
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        FLT nSpread = 1.0 - ( anAxis[ nAxis ] * anAxis[ nAxis ] );
        FLT nAcross = SQRT( ( nSpread > 0.0 ) ? nSpread : 0.0 );
        FLT nBaseLow = anBase[ nAxis ] - ( m_nBaseRadius * nAcross );
        FLT nBaseHigh = anBase[ nAxis ] + ( m_nBaseRadius * nAcross );
        FLT nTopLow = anTop[ nAxis ] - ( m_nTopRadius * nAcross );
        FLT nTopHigh = anTop[ nAxis ] + ( m_nTopRadius * nAcross );

        anLow[ nAxis ] = ( nBaseLow < nTopLow ) ? nBaseLow : nTopLow;
        anHigh[ nAxis ] = ( nBaseHigh > nTopHigh ) ? nBaseHigh : nTopHigh;
    }
    PadBounds( anLow, anHigh, oMinimum, oMaximum );
    return TRUE;
}

BOOL CCone::Place( const SPlacement &oPlace )
{
        // The axes across turn with it, so its surface coordinates do too.
    CVector oAcross1( oPlace.Direction( m_oAcross1 ) );
    CVector oAcross2( oPlace.Direction( m_oAcross2 ) );

    m_oBase = oPlace.Point( m_oBase );
    m_oTop = oPlace.Point( m_oTop );
    if ( ! Prepare() )
        return FALSE;
    m_oAcross1 = oAcross1;
    m_oAcross2 = oAcross2;
    PlaceTextureFrame( oPlace );
    return TRUE;
}
