/*************************************************************************
*   CTriangle                                                              *
*                                                                        *
*       This class defines the behavior of the basic sphere. It handles  *
* all of the sphere intersection and shading information.                *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Triangle.h"
#include "Light.h"
#include "SceneJson.h"
#include "Motion.h"
#include <algorithm>


CTriangle::CTriangle( void )
{
    CMaterial   *pMaterial;

    pMaterial = new CDiffuseMaterial;
    m_oMaterials.Add( pMaterial, 1.0 );
    m_oColor.Set( 0.5, 0.5, 0.5 );
    m_oCorner1.Set( 0.0, 1.0, 0.0 );
    m_oCorner2.Set( 1.0, 0.0, 0.0 );
    m_oCorner3.Set( -1.0, 0.0, 0.0 );
    m_bDoubleSided = FALSE;
    m_bSmooth = FALSE;
    m_bGivenNormals = FALSE;
    m_bHasUVs = FALSE;
    m_bHasFaceColor = FALSE;
    CalcNormal();
}

CTriangle::CTriangle( const CVector &oCorner1, const CVector &oCorner2, const CVector &oCorner3,
                      BOOL bDoubleSided, BOOL bSmooth, CMaterialList *pMaterials ) :
    m_oCorner1( oCorner1 ),
    m_oCorner2( oCorner2 ),
    m_oCorner3( oCorner3 ),
    m_bDoubleSided( bDoubleSided ),
    m_bSmooth( bSmooth ),
    m_bGivenNormals( FALSE ),
    m_bHasUVs( FALSE ),
    m_bHasFaceColor( FALSE )
{
    m_oColor.Set( 0.5, 0.5, 0.5 );
    if ( pMaterials )
    {
        m_bOwnsMaterials = FALSE;
        for ( int nIndex = 0; nIndex < pMaterials->GetSize(); nIndex++ )
            m_oMaterials.Add( pMaterials->GetAt( nIndex ), pMaterials->GetInfluence( nIndex ) );
    }
    CalcNormal();
}

CVector CTriangle::FaceNormal( CVector oCorner1, CVector oCorner2, CVector oCorner3 )
{
    CVector     oTemp1;
    CVector     oTemp2;
    CVector     oNormal;

    oTemp1 = oCorner2 - oCorner1;
    oTemp2 = oCorner3 - oCorner2;

        // The same rule OBJ and most other model formats are made for, so
        // their faces come out facing outward.
    oNormal = oTemp1.Cross( oTemp2 );
    oNormal.Normalize();
    return oNormal;
}

void CTriangle::CalcNormal( void )
{
    m_oSurfaceNormal = FaceNormal( m_oCorner1, m_oCorner2, m_oCorner3 );

    m_oNormal1 = m_oSurfaceNormal;
    m_oNormal2 = m_oSurfaceNormal;
    m_oNormal3 = m_oSurfaceNormal;
}

void CTriangle::SetCornerNormals( const CVector &oNormal1, const CVector &oNormal2, const CVector &oNormal3 )
{
    m_oNormal1 = oNormal1;
    m_oNormal2 = oNormal2;
    m_oNormal3 = oNormal3;
}

CTriangle::~CTriangle( void )
{
}



DYNAMIC_IMPLEMENTS( CTriangle, "triangle" );


BOOL CTriangle::Intersect( CRay &oRay, CVector &oIntersect )
{
    FLT     anOrigin[ 3 ] = { oRay.GetX(), oRay.GetY(), oRay.GetZ() };
    FLT     anDirection[ 3 ] = { oRay.GetI(), oRay.GetJ(), oRay.GetK() };
    FLT     nT;
    CVector oPoint;

    if ( ! HitFace( m_oCorner1, m_oCorner2, m_oCorner3, m_oSurfaceNormal, m_bDoubleSided, anOrigin, anDirection, oRay.GetT(),
                    nT, oPoint ) )
        return FALSE;
    oRay.SetT( nT );
    oIntersect = oPoint;
    return TRUE;
}

    // Where a point of the triangle's plane plainly lies: beyond one of the
    // triangle's edges by more than 1% of its longest edge (-1), or inside all
    // three by as much (1); 0 if neither.
static inline int SideOfEdges( CVector &oCorner1, CVector &oCorner2, CVector &oCorner3, CVector &oPoint )
{
    const FLT anA[ 3 ] = { oCorner1.GetX(), oCorner1.GetY(), oCorner1.GetZ() };
    const FLT anB[ 3 ] = { oCorner2.GetX(), oCorner2.GetY(), oCorner2.GetZ() };
    const FLT anC[ 3 ] = { oCorner3.GetX(), oCorner3.GetY(), oCorner3.GetZ() };
    const FLT anP[ 3 ] = { oPoint.GetX(), oPoint.GetY(), oPoint.GetZ() };
    const FLT *apCorner[ 3 ] = { anA, anB, anC };
    FLT       anEdge[ 3 ][ 3 ];
    FLT       anLength2[ 3 ];

    for ( int nEdge = 0; nEdge < 3; nEdge++ )
    {
        const FLT *pFrom = apCorner[ nEdge ];
        const FLT *pTo = apCorner[ ( nEdge + 1 ) % 3 ];

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anEdge[ nEdge ][ nAxis ] = pTo[ nAxis ] - pFrom[ nAxis ];
        anLength2[ nEdge ] = ( anEdge[ nEdge ][ 0 ] * anEdge[ nEdge ][ 0 ] ) + ( anEdge[ nEdge ][ 1 ] * anEdge[ nEdge ][ 1 ] ) +
                             ( anEdge[ nEdge ][ 2 ] * anEdge[ nEdge ][ 2 ] );
    }

        // c = e1 x (C - A) = -( e1 x e3 ).
    FLT anCross[ 3 ] = { -( ( anEdge[ 0 ][ 1 ] * anEdge[ 2 ][ 2 ] ) - ( anEdge[ 0 ][ 2 ] * anEdge[ 2 ][ 1 ] ) ),
                         -( ( anEdge[ 0 ][ 2 ] * anEdge[ 2 ][ 0 ] ) - ( anEdge[ 0 ][ 0 ] * anEdge[ 2 ][ 2 ] ) ),
                         -( ( anEdge[ 0 ][ 0 ] * anEdge[ 2 ][ 1 ] ) - ( anEdge[ 0 ][ 1 ] * anEdge[ 2 ][ 0 ] ) ) };
    FLT nCross2 = ( anCross[ 0 ] * anCross[ 0 ] ) + ( anCross[ 1 ] * anCross[ 1 ] ) + ( anCross[ 2 ] * anCross[ 2 ] );
    FLT nLongest2 = (std::max)( anLength2[ 0 ], (std::max)( anLength2[ 1 ], anLength2[ 2 ] ) );

    if ( ! ( nCross2 > 0.0 ) || ! ( nLongest2 > 0.0 ) )
        return 0;

    int nInside = 0;

    for ( int nEdge = 0; nEdge < 3; nEdge++ )
    {
        const FLT *pFrom = apCorner[ nEdge ];
        const FLT *e = anEdge[ nEdge ];
            // The edge's outward normal, e x c.
        FLT anOut[ 3 ] = { ( e[ 1 ] * anCross[ 2 ] ) - ( e[ 2 ] * anCross[ 1 ] ),
                           ( e[ 2 ] * anCross[ 0 ] ) - ( e[ 0 ] * anCross[ 2 ] ),
                           ( e[ 0 ] * anCross[ 1 ] ) - ( e[ 1 ] * anCross[ 0 ] ) };
        FLT nBeyond = ( ( anP[ 0 ] - pFrom[ 0 ] ) * anOut[ 0 ] ) + ( ( anP[ 1 ] - pFrom[ 1 ] ) * anOut[ 1 ] ) +
                      ( ( anP[ 2 ] - pFrom[ 2 ] ) * anOut[ 2 ] );

            // beyond / ( |e| |c| ) > 0.01 |longest|, squared.
        if ( ( nBeyond * nBeyond ) > 1e-4 * nLongest2 * anLength2[ nEdge ] * nCross2 )
        {
            if ( nBeyond > 0.0 )
                return -1;
            nInside++;
        }
    }
    if ( nInside < 3 )
        return 0;

        // In the plane, to 1e-7 of the longest edge.
    FLT nOff = ( ( anP[ 0 ] - anA[ 0 ] ) * anCross[ 0 ] ) + ( ( anP[ 1 ] - anA[ 1 ] ) * anCross[ 1 ] ) + ( ( anP[ 2 ] - anA[ 2 ] ) * anCross[ 2 ] );

    return ( ( nOff * nOff ) <= 1e-14 * nLongest2 * nCross2 ) ? 1 : 0;
}

BOOL CTriangle::HitFace( const CVector &oCorner1In, const CVector &oCorner2In, const CVector &oCorner3In, const CVector &oNormalIn,
                         BOOL bDoubleSided, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit,
                         FLT &nT, CVector &oPoint )
{
        // Copies the compiler can keep in registers (2026-alpha-0.37.3: taken
        // by value, every call copied the four through memory).
    CVector oCorner1( oCorner1In );
    CVector oCorner2( oCorner2In );
    CVector oCorner3( oCorner3In );
    CVector oNormal( oNormalIn );

    FLT     nA;
    FLT     nB;
    FLT     nC;
    FLT     nD;
    FLT     nDenom;
    FLT     nNumer;
    CVector oLine1, oLine2, oLine3;
    FLT     nAngle;

        // Here we develop the parametric equation for a plane
    nA = oNormal.GetX();
    nB = oNormal.GetY();
    nC = oNormal.GetZ();
    nD = -( (oNormal.GetX() * oCorner1.GetX() ) +
            (oCorner1.GetY() * oNormal.GetY() ) +
            (oCorner1.GetZ() * oNormal.GetZ() ) );

        // The solution is given by t= -(ax+by+cz+d)/(ai+bj+ck)

    nNumer = - ( (nA * anOrigin[ 0 ]) + ( nB * anOrigin[ 1 ] ) + ( nC * anOrigin[ 2 ] ) + nD );
    nDenom = ( nA * anDirection[ 0 ]) + ( nB * anDirection[ 1 ] ) + ( nC * anDirection[ 2 ] );

    if ( nDenom == 0.0 )
        return FALSE;

        // A single-sided triangle can't be hit from behind (a ray that
        // travels the way its normal points).
    if ( ! bDoubleSided && ( nDenom > 0.0 ) )
        return FALSE;

    nT = nNumer / nDenom;

    if ( ( nT > 0.0 ) && ( nT < nLimit ) )
    {
            // We know that we intersect the plane of the triangle, now we limit it to within
            // the boundaries of the triangle.
        oPoint.Set( (anDirection[ 0 ] * nT) + anOrigin[ 0 ],
                    (anDirection[ 1 ] * nT) + anOrigin[ 1 ],
                    (anDirection[ 2 ] * nT) + anOrigin[ 2 ] );
            // A point plainly outside the triangle is turned away before the
            // angles are summed: one more than 1% of the longest edge beyond
            // an edge's line. From such a point the corners all lie within
            // a cone at most 2 atan( 100 ) wide, so the angles' sum falls
            // short of 2 pi by more than 3e-4, far past the 1e-6 the sum is
            // judged by and its rounding: the answer is the one the angles
            // give, without the three square roots and arc cosines.
            // (2026-alpha-0.34. Edge i's outward normal is the edge crossed
            // with the face's normal c = e1 x e2, |e||c| long; a triangle
            // with no area has c = 0 and is never turned away here.)
            // A point as plainly inside is kept without them too (1.1.7): it
            // sees each edge under an angle from about 1e-4 to 0.02 short of a
            // half turn, where the arc cosine is good to about 1e-12, and lies
            // in the plane, so the sum is 2 pi to far within the 1e-6.
        int nSide = SideOfEdges( oCorner1, oCorner2, oCorner3, oPoint );

        if ( nSide != 0 )
            return ( nSide > 0 ) ? TRUE : FALSE;
        nAngle = 0.0;
        oLine1 = oCorner1 - oPoint;
        oLine2 = oCorner2 - oPoint;
        oLine3 = oCorner3 - oPoint;
        oLine1.Normalize();
        oLine2.Normalize();
        oLine3.Normalize();

        nAngle = ACOS( oLine1.Dot( oLine2 ) );
        nAngle += ACOS( oLine2.Dot( oLine3 ) );
        nAngle += ACOS( oLine3.Dot( oLine1 ) );

        nAngle = ABS( nAngle - ( 2 * PI ) );

        if ( nAngle < 1e-6 )
            return TRUE;
    }

        // No intersection
    return FALSE;
}

CColor CTriangle::Shade( CLight *pLight, CVector &oIntersect ) // CArray <CLight *, CLight *> *pLight, CVector &oIntersect )
{
    CColor  oColor;
    return oColor;
}

    // Barycentric weights of a point: the share of the triangle facing each
    // corner. On an edge the far corner's weight is 0, so faces that share the
    // edge agree along it.
BOOL CTriangle::Weights( CVector &oPoint, FLT &nWeight1, FLT &nWeight2, FLT &nWeight3 )
{
    CVector oEdge1 = m_oCorner2 - m_oCorner1;
    CVector oEdge2 = m_oCorner3 - m_oCorner1;
    CVector oToHit = oPoint - m_oCorner1;
    FLT     n11 = oEdge1.Dot( oEdge1 );
    FLT     n12 = oEdge1.Dot( oEdge2 );
    FLT     n22 = oEdge2.Dot( oEdge2 );
    FLT     nH1 = oToHit.Dot( oEdge1 );
    FLT     nH2 = oToHit.Dot( oEdge2 );
    FLT     nDenom = ( n11 * n22 ) - ( n12 * n12 );

    if ( nDenom == 0.0 )
        return FALSE;
    nWeight2 = ( ( n22 * nH1 ) - ( n12 * nH2 ) ) / nDenom;
    nWeight3 = ( ( n11 * nH2 ) - ( n12 * nH1 ) ) / nDenom;
    nWeight1 = 1.0 - nWeight2 - nWeight3;
    return TRUE;
}

BOOL CTriangle::SurfaceCoords( CVector &oPoint, FLT &nU, FLT &nV )
{
    FLT nWeight1, nWeight2, nWeight3;

    nU = nV = 0.0;
    if ( ! m_bHasUVs || ! Weights( oPoint, nWeight1, nWeight2, nWeight3 ) )
        return FALSE;
    nU = ( nWeight1 * m_anUVs[ 0 ] ) + ( nWeight2 * m_anUVs[ 2 ] ) + ( nWeight3 * m_anUVs[ 4 ] );
    nV = ( nWeight1 * m_anUVs[ 1 ] ) + ( nWeight2 * m_anUVs[ 3 ] ) + ( nWeight3 * m_anUVs[ 5 ] );
    return TRUE;
}

void CTriangle::SetCornerUVs( const FLT anUVs[ 6 ] )
{
    for ( int nIndex = 0; nIndex < 6; nIndex++ )
        m_anUVs[ nIndex ] = anUVs[ nIndex ];
    m_bHasUVs = TRUE;
}

CVector CTriangle::NormalAt( CVector &oPoint )
{
    CVector oNormal( m_oSurfaceNormal );
    FLT     nWeight1, nWeight2, nWeight3;

    if ( m_bSmooth )
    {
        if ( Weights( oPoint, nWeight1, nWeight2, nWeight3 ) )
        {
            CVector oPart1 = m_oNormal1 * nWeight1;
            CVector oPart2 = m_oNormal2 * nWeight2;
            CVector oPart3 = m_oNormal3 * nWeight3;

            oNormal = oPart1 + oPart2;
            oNormal = oNormal + oPart3;
            oNormal.Normalize();
        }
    }
    return oNormal;
}

CColor CTriangle::Shade( CScene &oScene, CRay &oRay, CVector &oIntersect )
{
    CVector     oNormal = NormalAt( oIntersect );
    CVector     oDirection( oRay.GetI(), oRay.GetJ(), oRay.GetK() );

        // Seen from behind, a double-sided triangle shows its back face.
    if ( m_bDoubleSided && ( m_oSurfaceNormal.Dot( oDirection ) > 0.0 ) )
        oNormal = oNormal * -1.0;

    return BaseShade( oScene, oRay, oIntersect, oNormal );
}

    // Reads an array of three [x, y, z] vectors (with bNormals, each made a
    // unit vector, and none may be zero).
static BOOL ReadThree( const IASLib::CJsonNode &oNode, const char *strKey, CVector &oFirst, CVector &oSecond, CVector &oThird,
                       BOOL bNormals = FALSE )
{
    const IASLib::CJsonNode *pArray = RayJson::Field( oNode, strKey, TRUE );
    RayJson::CWhere          oWhere( strKey );

    if ( pArray == NULL )
        return FALSE;
    if ( ! pArray->isArray() || pArray->size() != 3 )
        return RayJson::Fail( "must be an array of three [x, y, z] arrays" );

    CVector *apoVectors[ 3 ] = { &oFirst, &oSecond, &oThird };

    for ( int nIndex = 0; nIndex < 3; nIndex++ )
    {
        RayJson::CWhere oElement( "", nIndex );

        if ( ! RayJson::ToVector( *pArray->get( nIndex ), *apoVectors[ nIndex ] ) )
            return FALSE;
        if ( bNormals )
        {
            if ( apoVectors[ nIndex ]->Magnitude() == 0.0 )
                return RayJson::Fail( "a normal can't be [0, 0, 0]" );
            apoVectors[ nIndex ]->Normalize();
        }
    }
    return TRUE;
}

void CTriangle::ToJson( IASLib::CObjectNode &oNode )
{
    IASLib::CArrayNode *pCorners = oNode.putArray( "corners" );
    RayJson::AddVector( *pCorners, m_oCorner1 );
    RayJson::AddVector( *pCorners, m_oCorner2 );
    RayJson::AddVector( *pCorners, m_oCorner3 );
    RayJson::PutBool( oNode, "doubleSided", m_bDoubleSided );
    RayJson::PutBool( oNode, "smooth", m_bSmooth );
    if ( m_bGivenNormals )
    {
        IASLib::CArrayNode *pNormals = oNode.putArray( "normals" );
        RayJson::AddVector( *pNormals, m_oNormal1 );
        RayJson::AddVector( *pNormals, m_oNormal2 );
        RayJson::AddVector( *pNormals, m_oNormal3 );
    }
    if ( m_bHasUVs )
    {
        IASLib::CArrayNode *pUVs = oNode.putArray( "uvs" );

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
            pUVs->addArray()->add( (double)m_anUVs[ nCorner * 2 ] )->add( (double)m_anUVs[ ( nCorner * 2 ) + 1 ] );
    }
    RayJson::PutColor( oNode, "color", m_oColor );
    m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
    BumpToJson( oNode );
}

BOOL CTriangle::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "corners", "doubleSided", "smooth", "normals", "uvs", "color", "materials", "bump", NULL };
    BOOL    bNormals = oNode.isObject() && ( oNode.get( "normals" ) != NULL );

        // Given corner normals are what smooth shading blends, so they make
        // the triangle smooth; saying "smooth": false with them is an error.
    m_bSmooth = bNormals;
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! ReadThree( oNode, "corners", m_oCorner1, m_oCorner2, m_oCorner3 ) ||
         ! RayJson::GetBool( oNode, "doubleSided", m_bDoubleSided, FALSE ) ||
         ! RayJson::GetBool( oNode, "smooth", m_bSmooth, FALSE ) )
        return FALSE;
    if ( bNormals && ! m_bSmooth )
        return RayJson::Fail( "normals are only used by smooth shading, so \"smooth\" can't be false with them" );

    CalcNormal();
    if ( m_oSurfaceNormal.Magnitude() == 0.0 )
        return RayJson::Fail( "the corners are in a line, so the triangle has no surface" );

    m_bGivenNormals = bNormals;
    if ( bNormals && ! ReadThree( oNode, "normals", m_oNormal1, m_oNormal2, m_oNormal3, TRUE ) )
        return FALSE;

    const IASLib::CJsonNode *pUVs = oNode.get( "uvs" );

    m_bHasUVs = FALSE;
    if ( pUVs )
    {
        RayJson::CWhere oWhere( "uvs" );

        if ( ! pUVs->isArray() || pUVs->size() != 3 )
            return RayJson::Fail( "must be an array of three [u, v] pairs, one for each corner" );
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            const IASLib::CJsonNode *pPair = pUVs->get( nCorner );

            if ( ! pPair->isArray() || pPair->size() != 2 || ! pPair->get( 0 )->isNumber() || ! pPair->get( 1 )->isNumber() )
            {
                RayJson::CWhere oElement( "", nCorner );
                return RayJson::Fail( "must be a [u, v] pair" );
            }
            m_anUVs[ nCorner * 2 ] = (FLT)pPair->get( 0 )->doubleValue();
            m_anUVs[ ( nCorner * 2 ) + 1 ] = (FLT)pPair->get( 1 )->doubleValue();
        }
        m_bHasUVs = TRUE;
    }

    return RayJson::GetColor( oNode, "color", m_oColor, FALSE ) &&
           m_oMaterials.FromJson( oNode, "materials" ) &&
           BumpFromJson( oNode );
}

    // A box a little larger than [anLow, anHigh], so hits a hair outside the
    // exact shape (as some tests allow) are inside it.
static void PadBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ], CVector &oMinimum, CVector &oMaximum )
{
    FLT nMargin = 1e-6 * ( 1.0 + ( anHigh[ 0 ] - anLow[ 0 ] ) + ( anHigh[ 1 ] - anLow[ 1 ] ) + ( anHigh[ 2 ] - anLow[ 2 ] ) );

    oMinimum.Set( anLow[ 0 ] - nMargin, anLow[ 1 ] - nMargin, anLow[ 2 ] - nMargin );
    oMaximum.Set( anHigh[ 0 ] + nMargin, anHigh[ 1 ] + nMargin, anHigh[ 2 ] + nMargin );
}

BOOL CTriangle::GetBounds( CVector &oMinimum, CVector &oMaximum )
{
    FLT anLow[ 3 ] = { 1e300, 1e300, 1e300 };
    FLT anHigh[ 3 ] = { -1e300, -1e300, -1e300 };

    for ( int nCorner = 0; nCorner < 3; nCorner++ )
    {
        CVector &oCorner = GetCorner( nCorner );
        FLT      anValue[ 3 ] = { oCorner.GetX(), oCorner.GetY(), oCorner.GetZ() };

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anLow[ nAxis ] = ( anValue[ nAxis ] < anLow[ nAxis ] ) ? anValue[ nAxis ] : anLow[ nAxis ];
            anHigh[ nAxis ] = ( anValue[ nAxis ] > anHigh[ nAxis ] ) ? anValue[ nAxis ] : anHigh[ nAxis ];
        }
    }
        // A triangle's hit test allows a point slightly outside its edges.
    FLT nSlack = 1e-3 * ( ( anHigh[ 0 ] - anLow[ 0 ] ) + ( anHigh[ 1 ] - anLow[ 1 ] ) + ( anHigh[ 2 ] - anLow[ 2 ] ) );

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        anLow[ nAxis ] -= nSlack;
        anHigh[ nAxis ] += nSlack;
    }
    PadBounds( anLow, anHigh, oMinimum, oMaximum );
    return TRUE;
}

BOOL CTriangle::Place( const SPlacement &oPlace )
{
    m_oCorner1 = oPlace.Point( m_oCorner1 );
    m_oCorner2 = oPlace.Point( m_oCorner2 );
    m_oCorner3 = oPlace.Point( m_oCorner3 );
    m_oSurfaceNormal = oPlace.Direction( m_oSurfaceNormal );
    m_oNormal1 = oPlace.Direction( m_oNormal1 );
    m_oNormal2 = oPlace.Direction( m_oNormal2 );
    m_oNormal3 = oPlace.Direction( m_oNormal3 );
    PlaceTextureFrame( oPlace );
    return TRUE;
}
