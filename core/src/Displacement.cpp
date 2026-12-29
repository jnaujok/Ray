/*************************************************************************
*   CDisplacement: a mesh's points pushed along their normals by a       *
*   texture. See Displacement.h.                                         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "Displacement.h"

#include "Parallel.h"
#include "Presets.h"
#include "SceneJson.h"
#include "Texture.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "JSON/JsonParser.h"

const FLT CDisplacement::DEFAULT_DEPTH = 0.05;
const FLT CDisplacement::DEFAULT_CREASE = 30.0;

namespace
{
        // Normals nearer than this (a cosine, one degree) are the same one.
    const double SAME_NORMAL = 0.99984769515639127;
        // How many vertices, or points, a job takes.
    const int    JOB = 16384;

    struct D3
    {
        double x, y, z;

        D3( void ) : x( 0.0 ), y( 0.0 ), z( 0.0 ) {}
        D3( double dX, double dY, double dZ ) : x( dX ), y( dY ), z( dZ ) {}
        explicit D3( const CVector &oFrom )
        {
            CVector &oAt = const_cast<CVector &>( oFrom );

            x = oAt.GetX();
            y = oAt.GetY();
            z = oAt.GetZ();
        }
        D3 operator +( const D3 &o ) const { return D3( x + o.x, y + o.y, z + o.z ); }
        D3 operator -( const D3 &o ) const { return D3( x - o.x, y - o.y, z - o.z ); }
        D3 operator *( double d ) const { return D3( x * d, y * d, z * d ); }
    };

    double Dot( const D3 &a, const D3 &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    D3     Cross( const D3 &a, const D3 &b ) { return D3( a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x ); }
    double Long( const D3 &a ) { return sqrt( Dot( a, a ) ); }

        // Whether a texture in oNode reads more of the surface than where it is.
    BOOL NeedsSurface( const IASLib::CJsonNode &oNode )
    {
        if ( oNode.isArray() )
        {
            for ( int nIndex = 0; nIndex < (int)oNode.size(); nIndex++ )
            {
                if ( oNode.get( nIndex ) && NeedsSurface( *oNode.get( nIndex ) ) )
                    return TRUE;
            }
            return FALSE;
        }

        const IASLib::CObjectNode *pObject = dynamic_cast<const IASLib::CObjectNode *>( &oNode );
        const IASLib::CJsonNode   *pType = pObject ? oNode.get( "type" ) : NULL;

        if ( ! pObject )
            return FALSE;
        if ( pType && pType->isTextual() && ( pType->textString() == "cavity" || pType->textString() == "faceColors" ) )
            return TRUE;
        for ( int nField = 0; nField < pObject->size(); nField++ )
        {
            if ( pObject->fieldValue( nField ) && NeedsSurface( *pObject->fieldValue( nField ) ) )
                return TRUE;
        }
        return FALSE;
    }

    void Each( size_t nAll, const std::function<void( size_t, size_t )> &fnRun )
    {
        const int nJobs = (int)( ( nAll + (size_t)JOB - 1 ) / (size_t)JOB );

        RayParallel::For( nJobs, [ & ]( int nJob )
        {
            fnRun( (size_t)nJob * (size_t)JOB, (std::min)( nAll, ( (size_t)nJob + 1 ) * (size_t)JOB ) );
        } );
    }
}

CDisplacement::CDisplacement( void ) :
    m_nDepth( DEFAULT_DEPTH ),
    m_nMiddle( 0.0 ),
    m_nPlaced( 1.0 )
{
    m_anKey[ 0 ] = m_anKey[ 1 ] = 0;
}

CDisplacement::~CDisplacement( void )
{
}

BOOL CDisplacement::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "texture", "depth", "middle", "placed", NULL };

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object with a \"texture\"" );
    if ( oNode.get( "preset" ) )
    {
        std::unique_ptr<IASLib::CObjectNode> pExpanded( RayPresets::ExpandDisplacement( oNode ) );

        if ( ! pExpanded || ! FromJson( *pExpanded ) )
            return FALSE;
            // Written by its name again; in full if part of it was replaced.
        if ( ! oNode.get( "texture" ) && ! oNode.get( "placed" ) )
            m_pPreset.reset( oNode.clone() );
        return TRUE;
    }
    if ( ! RayJson::OnlyFields( oNode, astrFields ) || ! m_nDepth.Read( oNode, "depth", FALSE ) ||
         ! RayJson::GetNumber( oNode, "middle", m_nMiddle, FALSE ) ||
         ! RayJson::GetNumber( oNode, "placed", m_nPlaced, FALSE ) )
        return FALSE;
    if ( ! m_nDepth.IsMapped() && ( ! std::isfinite( (double)m_nDepth.Get() ) || ABS( m_nDepth.Get() ) > 1e6 ) )
    {
        RayJson::CWhere oWhere( "depth" );

        return RayJson::Fail( "must be a number of scene units (negative to push in)" );
    }
    if ( ! std::isfinite( (double)m_nMiddle ) || ABS( m_nMiddle ) > 1e6 )
    {
        RayJson::CWhere oWhere( "middle" );

        return RayJson::Fail( "must be a texture value, the one that leaves the surface where it is" );
    }

    const IASLib::CJsonNode *pTexture = oNode.get( "texture" );

    if ( pTexture == NULL )
        return RayJson::Fail( "needs a \"texture\"" );
    {
        RayJson::CWhere oWhere( "texture" );
        CTexture       *pNew = CTexture::Read( *pTexture );

        if ( pNew == NULL )
            return FALSE;
        m_pTexture.reset( pNew );
    }

        // Two are alike if they would be written alike, images and all.
    IASLib::CObjectNode     oAll;
    RayJson::CEmbedData     oEmbed;

    ToJson( oAll );

    if ( NeedsSurface( oAll ) )
        return RayJson::Fail( "a cavity or faceColors texture is read from the finished surface, so it can't shape it" );

    const std::string strAll = oAll.toJson( -1 );

    RayJson::HashBytes( strAll.data(), strAll.size(), m_anKey );
    return TRUE;
}

void CDisplacement::ToJson( IASLib::CObjectNode &oNode, FLT nPlaced ) const
{
    if ( m_pPreset && m_nPlaced * nPlaced == 1.0 )
    {
        const IASLib::CObjectNode *pGiven = dynamic_cast<const IASLib::CObjectNode *>( m_pPreset.get() );

        for ( int nIndex = 0; pGiven && nIndex < pGiven->size(); nIndex++ )
            oNode.set( pGiven->fieldNameString( nIndex ), pGiven->fieldValue( nIndex )->clone() );
        return;
    }
    if ( m_pTexture )
        m_pTexture->Write( oNode, "texture" );
    m_nDepth.Write( oNode, "depth" );
    RayJson::PutNumber( oNode, "middle", m_nMiddle );
    if ( m_nPlaced * nPlaced != 1.0 )
        RayJson::PutNumber( oNode, "placed", m_nPlaced * nPlaced );
}

void CDisplacement::Push( const SSurface &oSurface ) const
{
    if ( ! m_pTexture )
        return;

    std::vector<CVector>       &aoVertices = *oSurface.paoVertices;
    std::vector<CVector>       &aoNormals = *oSurface.paoNormals;
    const std::vector<CVector> &aoTexture = *oSurface.paoTexture;
    const std::vector<int>     &anFaces = *oSurface.panFaces;
    const std::vector<int>     &anPoint = *oSurface.panPoint;
    const size_t                nVertices = aoVertices.size();
    const size_t                nCorners = anFaces.size() / 3 * 3;
    const size_t                nPoints = (size_t)oSurface.nPoints;

        // How far apart the points are about each vertex, to a texture: the
        // widest step in u and in v, and the average in space.
    struct SAbout { float nDU = 0.0f, nDV = 0.0f, nSum = 0.0f; int nCount = 0; };

    std::vector<SAbout> aoAbout( nVertices );

    for ( size_t nCorner = 0; nCorner < nCorners; nCorner++ )
    {
        size_t  nNext = ( nCorner % 3 == 2 ) ? nCorner - 2 : nCorner + 1;
        size_t  nA = (size_t)anFaces[ nCorner ], nB = (size_t)anFaces[ nNext ];
        float   nLong = (float)Long( D3( aoTexture[ nB ] ) - D3( aoTexture[ nA ] ) );
        float   nDU = 0.0f, nDV = 0.0f;

        if ( oSurface.panUVs )
        {
            nDU = (float)ABS( ( *oSurface.panUVs )[ nB * 2 ] - ( *oSurface.panUVs )[ nA * 2 ] );
            nDV = (float)ABS( ( *oSurface.panUVs )[ nB * 2 + 1 ] - ( *oSurface.panUVs )[ nA * 2 + 1 ] );
        }
        else if ( oSurface.panCornerUVs )
        {
            nDU = (float)ABS( ( *oSurface.panCornerUVs )[ nNext * 2 ] - ( *oSurface.panCornerUVs )[ nCorner * 2 ] );
            nDV = (float)ABS( ( *oSurface.panCornerUVs )[ nNext * 2 + 1 ] - ( *oSurface.panCornerUVs )[ nCorner * 2 + 1 ] );
        }
        for ( size_t nEnd : { nA, nB } )
        {
            SAbout &oAbout = aoAbout[ nEnd ];

            oAbout.nDU = (std::max)( oAbout.nDU, nDU );
            oAbout.nDV = (std::max)( oAbout.nDV, nDV );
            oAbout.nSum += nLong;
            oAbout.nCount++;
        }
    }

    auto Height = [ & ]( size_t nVertex, const FLT *pnUV ) -> double
    {
        STexturePoint oAt;
        const SAbout &oAbout = aoAbout[ nVertex ];

        oAt.oPoint = oAt.oHit = aoTexture[ nVertex ];
        oAt.nU = pnUV ? pnUV[ 0 ] : 0.0;
        oAt.nV = pnUV ? pnUV[ 1 ] : 0.0;
        oAt.bHasUV = pnUV ? TRUE : FALSE;
        oAt.bHasColor = FALSE;
        oAt.bHeight = TRUE;
        oAt.nDU = oAbout.nDU;
        oAt.nDV = oAbout.nDV;
        oAt.nWidth = oAbout.nCount ? oAbout.nSum / (float)oAbout.nCount : 0.0;

        CColor oColor = m_pTexture->ColorAt( oAt );
        double dValue = ( (double)oColor.GetR() + (double)oColor.GetG() + (double)oColor.GetB() ) / 3.0;

        return ( dValue - (double)m_nMiddle ) * (double)m_nDepth.At( oAt ) * (double)( oSurface.nScale * m_nPlaced );
    };

        // Each vertex's height. With coordinates by the corner, a vertex on
        // a seam has more than one place on the texture: its first corner's
        // here, and any others after.
    std::vector<int>    anFirst;                // each vertex's first corner
    std::vector<double> adHeight( nVertices, 0.0 );

    if ( oSurface.panCornerUVs )
    {
        anFirst.assign( nVertices, -1 );
        for ( size_t nCorner = nCorners; nCorner-- > 0; )
            anFirst[ (size_t)anFaces[ nCorner ] ] = (int)nCorner;
    }
    Each( nVertices, [ & ]( size_t nFrom, size_t nTo )
    {
        for ( size_t nVertex = nFrom; nVertex < nTo; nVertex++ )
        {
            const FLT *pnUV = oSurface.panUVs ? &( *oSurface.panUVs )[ nVertex * 2 ] :
                              ( oSurface.panCornerUVs && anFirst[ nVertex ] >= 0 ) ? &( *oSurface.panCornerUVs )[ (size_t)anFirst[ nVertex ] * 2 ] : NULL;

            adHeight[ nVertex ] = Height( nVertex, pnUV );
        }
    } );

        // Each point's: the average of its vertices'.
    std::vector<double> adSum( nPoints, 0.0 );
    std::vector<int>    anCount( nPoints, 0 );

    for ( size_t nVertex = 0; nVertex < nVertices; nVertex++ )
    {
        adSum[ (size_t)anPoint[ nVertex ] ] += adHeight[ nVertex ];
        anCount[ (size_t)anPoint[ nVertex ] ]++;
    }
    if ( oSurface.panCornerUVs )
    {
        const std::vector<FLT> &anUVs = *oSurface.panCornerUVs;

        for ( size_t nCorner = 0; nCorner < nCorners; nCorner++ )
        {
            size_t nVertex = (size_t)anFaces[ nCorner ];
            size_t nFirst = (size_t)anFirst[ nVertex ];

            if ( ABS( anUVs[ nCorner * 2 ] - anUVs[ nFirst * 2 ] ) + ABS( anUVs[ nCorner * 2 + 1 ] - anUVs[ nFirst * 2 + 1 ] ) < 1e-9 )
                continue;
            adSum[ (size_t)anPoint[ nVertex ] ] += Height( nVertex, &anUVs[ nCorner * 2 ] );
            anCount[ (size_t)anPoint[ nVertex ] ]++;
        }
    }

        // The vertices of each point.
    std::vector<int> anStart( nPoints + 1, 0 ), anOf( nVertices );

    for ( size_t nVertex = 0; nVertex < nVertices; nVertex++ )
        anStart[ (size_t)anPoint[ nVertex ] + 1 ]++;
    for ( size_t nPoint = 0; nPoint < nPoints; nPoint++ )
        anStart[ nPoint + 1 ] += anStart[ nPoint ];
    {
        std::vector<int> anAt( anStart.begin(), anStart.end() - 1 );

        for ( size_t nVertex = 0; nVertex < nVertices; nVertex++ )
            anOf[ (size_t)anAt[ (size_t)anPoint[ nVertex ] ]++ ] = (int)nVertex;
    }

        // Which side of its faces each vertex's normal is on, for a model
        // whose normals and faces don't agree.
    std::vector<D3>     aoWas( nVertices ), aoNew( nVertices );

    for ( size_t nCorner = 0; nCorner + 2 < nCorners; nCorner += 3 )
    {
        D3 oA( aoVertices[ (size_t)anFaces[ nCorner ] ] );
        D3 oFace = Cross( D3( aoVertices[ (size_t)anFaces[ nCorner + 1 ] ] ) - oA, D3( aoVertices[ (size_t)anFaces[ nCorner + 2 ] ] ) - oA );

        for ( size_t n = 0; n < 3; n++ )
            aoWas[ (size_t)anFaces[ nCorner + n ] ] = aoWas[ (size_t)anFaces[ nCorner + n ] ] + oFace;
    }

        // Where each point goes. Where sharp edges meet, along the middle of
        // the normals, and as much further as takes each of the sides out by
        // the height (twice it at the most).
    Each( nPoints, [ & ]( size_t nFrom, size_t nTo )
    {
        for ( size_t nPoint = nFrom; nPoint < nTo; nPoint++ )
        {
            const int *pnBegin = anOf.data() + anStart[ nPoint ], *pnEnd = anOf.data() + anStart[ nPoint + 1 ];
            D3         oSum;
            double     dAlong = 0.0;
            int        nKinds = 0;

            auto IsNew = [ & ]( const int *pn )
            {
                for ( const int *pnBefore = pnBegin; pnBefore < pn; pnBefore++ )
                {
                    if ( Dot( D3( aoNormals[ (size_t)*pnBefore ] ), D3( aoNormals[ (size_t)*pn ] ) ) > SAME_NORMAL )
                        return false;
                }
                return true;
            };

            if ( pnBegin == pnEnd || anCount[ nPoint ] == 0 )
                continue;
            for ( const int *pn = pnBegin; pn < pnEnd; pn++ )
            {
                if ( IsNew( pn ) )
                {
                    oSum = oSum + D3( aoNormals[ (size_t)*pn ] );
                    nKinds++;
                }
            }

            double dLong = Long( oSum );

            if ( dLong < 1e-9 )
                continue;       // the edge of a sheet with two sides: neither way is out
            oSum = oSum * ( 1.0 / dLong );
            for ( const int *pn = pnBegin; pn < pnEnd; pn++ )
            {
                if ( IsNew( pn ) )
                    dAlong += 1.0 / (std::max)( 0.5, Dot( oSum, D3( aoNormals[ (size_t)*pn ] ) ) );
            }

            D3 oStep = oSum * ( adSum[ nPoint ] / anCount[ nPoint ] * ( dAlong / nKinds ) );

            for ( const int *pn = pnBegin; pn < pnEnd; pn++ )
            {
                D3 oTo = D3( aoVertices[ (size_t)*pn ] ) + oStep;

                aoVertices[ (size_t)*pn ].Set( oTo.x, oTo.y, oTo.z );
            }
        }
    } );

        // The new surface's normals: the faces' about each vertex, by their
        // areas, and those of the vertices beside it that weren't across a
        // sharp edge.
    for ( size_t nCorner = 0; nCorner + 2 < nCorners; nCorner += 3 )
    {
        D3 oA( aoVertices[ (size_t)anFaces[ nCorner ] ] );
        D3 oFace = Cross( D3( aoVertices[ (size_t)anFaces[ nCorner + 1 ] ] ) - oA, D3( aoVertices[ (size_t)anFaces[ nCorner + 2 ] ] ) - oA );

        for ( size_t n = 0; n < 3; n++ )
            aoNew[ (size_t)anFaces[ nCorner + n ] ] = aoNew[ (size_t)anFaces[ nCorner + n ] ] + oFace;
    }

    std::vector<D3> aoTurned( nVertices );

    Each( nPoints, [ & ]( size_t nFrom, size_t nTo )
    {
        for ( size_t nPoint = nFrom; nPoint < nTo; nPoint++ )
        {
            for ( int n = anStart[ nPoint ]; n < anStart[ nPoint + 1 ]; n++ )
            {
                size_t nVertex = (size_t)anOf[ (size_t)n ];
                D3     oWas( aoNormals[ nVertex ] ), oOld, oSum;

                for ( int nBeside = anStart[ nPoint ]; nBeside < anStart[ nPoint + 1 ]; nBeside++ )
                {
                    size_t nOther = (size_t)anOf[ (size_t)nBeside ];

                    if ( nOther != nVertex && Dot( oWas, D3( aoNormals[ nOther ] ) ) <= SAME_NORMAL )
                        continue;
                    oOld = oOld + aoWas[ nOther ];
                    oSum = oSum + aoNew[ nOther ];
                }

                double dLong = Long( oSum );

                aoTurned[ nVertex ] = ( dLong > 0.0 ) ? oSum * ( ( ( Dot( oOld, oWas ) < 0.0 ) ? -1.0 : 1.0 ) / dLong ) : oWas;
            }
        }
    } );
    for ( size_t nVertex = 0; nVertex < nVertices; nVertex++ )
        aoNormals[ nVertex ].Set( aoTurned[ nVertex ].x, aoTurned[ nVertex ].y, aoTurned[ nVertex ].z );
}

void CDisplacement::SplitCreases( const std::vector<CVector> &aoVertices, const std::vector<CVector> &aoRest, FLT nAngle,
                                  std::vector<int> &anFaces, std::vector<int> &anPoint, int nPoints,
                                  std::vector<CVector> &aoNormals, std::vector<int> &anFrom )
{
    const size_t        nFaces = anFaces.size() / 3;
    const double        dMost = ( nAngle >= 180.0 ) ? -2.0 : cos( (double)nAngle * PI / 180.0 );
    std::vector<D3>     aoSum( nFaces ), aoWay( nFaces );       // each face's normal: by its area, and at rest
    std::vector<int>    anStart( (size_t)nPoints + 1, 0 ), anOf( nFaces * 3 );

    Each( nFaces, [ & ]( size_t nBegin, size_t nEnd )
    {
        for ( size_t nFace = nBegin; nFace < nEnd; nFace++ )
        {
            auto Way = [ & ]( const std::vector<CVector> &aoAt )
            {
                D3 oA( aoAt[ (size_t)anFaces[ nFace * 3 ] ] );

                return Cross( D3( aoAt[ (size_t)anFaces[ nFace * 3 + 1 ] ] ) - oA, D3( aoAt[ (size_t)anFaces[ nFace * 3 + 2 ] ] ) - oA );
            };
            D3     oWay = Way( aoRest );
            double dLong = Long( oWay );

            aoSum[ nFace ] = Way( aoVertices );
            aoWay[ nFace ] = ( dLong > 0.0 ) ? oWay * ( 1.0 / dLong ) : D3();
        }
    } );

        // The corners at each point.
    for ( size_t nCorner = 0; nCorner < anOf.size(); nCorner++ )
        anStart[ (size_t)anPoint[ (size_t)anFaces[ nCorner ] ] + 1 ]++;
    for ( size_t nPoint = 0; nPoint < (size_t)nPoints; nPoint++ )
        anStart[ nPoint + 1 ] += anStart[ nPoint ];
    {
        std::vector<int> anAt( anStart.begin(), anStart.end() - 1 );

        for ( size_t nCorner = 0; nCorner < anOf.size(); nCorner++ )
            anOf[ (size_t)anAt[ (size_t)anPoint[ (size_t)anFaces[ nCorner ] ] ]++ ] = (int)nCorner;
    }

        // Each corner's vertex: the first corner of its point that was the
        // same vertex and takes in the same faces.
    std::vector<int> anLike( anOf.size() );
    std::vector<D3>  aoCorner( anOf.size() );

    Each( (size_t)nPoints, [ & ]( size_t nBegin, size_t nEnd )
    {
        std::vector<unsigned char> abTakes;

        for ( size_t nPoint = nBegin; nPoint < nEnd; nPoint++ )
        {
            const int    *pnCorners = anOf.data() + anStart[ nPoint ];
            const size_t  nCorners = (size_t)( anStart[ nPoint + 1 ] - anStart[ nPoint ] );

            abTakes.assign( nCorners * nCorners, 0 );
            for ( size_t nI = 0; nI < nCorners; nI++ )
            {
                const D3 &oOwn = aoWay[ (size_t)pnCorners[ nI ] / 3 ];
                BOOL      bNone = ( Dot( oOwn, oOwn ) == 0.0 ) ? TRUE : FALSE;
                D3        oSum;

                for ( size_t nJ = 0; nJ < nCorners; nJ++ )
                {
                    size_t nFace = (size_t)pnCorners[ nJ ] / 3;

                    if ( nI != nJ && ! bNone && Dot( oOwn, aoWay[ nFace ] ) < dMost )
                        continue;
                    abTakes[ nI * nCorners + nJ ] = 1;
                    oSum = oSum + aoSum[ nFace ];
                }

                double dLong = Long( oSum );
                size_t nLike = 0;

                if ( dLong > 0.0 )
                    oSum = oSum * ( 1.0 / dLong );
                else
                    oSum = D3( 0.0, 1.0, 0.0 );
                while ( nLike < nI && ( anFaces[ (size_t)pnCorners[ nLike ] ] != anFaces[ (size_t)pnCorners[ nI ] ] ||
                                        ! std::equal( &abTakes[ nLike * nCorners ], &abTakes[ nLike * nCorners ] + nCorners, &abTakes[ nI * nCorners ] ) ) )
                    nLike++;
                anLike[ (size_t)pnCorners[ nI ] ] = pnCorners[ nLike ];
                aoCorner[ (size_t)pnCorners[ nI ] ] = oSum;
            }
        }
    } );

        // Numbered as the faces come to them.
    std::vector<int> anNumber( anOf.size(), -1 ), anNew( anOf.size() ), anNewPoint;

    aoNormals.clear();
    anFrom.clear();
    for ( size_t nCorner = 0; nCorner < anOf.size(); nCorner++ )
    {
        int &nNumber = anNumber[ (size_t)anLike[ nCorner ] ];

        if ( nNumber < 0 )
        {
            const D3 &oNormal = aoCorner[ nCorner ];

            nNumber = (int)anFrom.size();
            anFrom.push_back( anFaces[ nCorner ] );
            anNewPoint.push_back( anPoint[ (size_t)anFaces[ nCorner ] ] );
            aoNormals.push_back( CVector( oNormal.x, oNormal.y, oNormal.z ) );
        }
        anNew[ nCorner ] = nNumber;
    }
    anFaces.swap( anNew );
    anPoint.swap( anNewPoint );
}
