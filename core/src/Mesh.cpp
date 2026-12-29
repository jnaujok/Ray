    #include "Globals.h"
#include "SharedBridge.h"
#include "SharedShapes.h"
#include "SharedTextures.h"

#include "Mesh.h"
#include "Motion.h"
#include "PlaceIndex.h"
#include "CavityTexture.h"
#include "Simd.h"
#include "Parallel.h"
#include "ModelFile.h"
#include "Rig.h"
#include "SceneJson.h"

#include <math.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <tuple>
#include <cmath>
#include "BumpMap.h"
#include <mutex>
#include <condition_variable>

// Exact pi for the cavity texture's angles (M_PI isn't standard; MSVC lacks it by default).
static const double s_dPi = 3.14159265358979323846;


DYNAMIC_IMPLEMENTS( CMesh, "mesh" );

namespace
{
        // Turns anVector about x, then y, then z, by the angles (radians), as
        // a box's rotation does.
    void RotateXYZ( FLT anVector[ 3 ], FLT nX, FLT nY, FLT nZ )
    {
        FLT nA, nB;

        nA = ( anVector[ 1 ] * COS( nX ) ) - ( anVector[ 2 ] * SIN( nX ) );
        nB = ( anVector[ 1 ] * SIN( nX ) ) + ( anVector[ 2 ] * COS( nX ) );
        anVector[ 1 ] = nA;
        anVector[ 2 ] = nB;

        nA = ( anVector[ 0 ] * COS( nY ) ) + ( anVector[ 2 ] * SIN( nY ) );
        nB = ( anVector[ 2 ] * COS( nY ) ) - ( anVector[ 0 ] * SIN( nY ) );
        anVector[ 0 ] = nA;
        anVector[ 2 ] = nB;

        nA = ( anVector[ 0 ] * COS( nZ ) ) - ( anVector[ 1 ] * SIN( nZ ) );
        nB = ( anVector[ 0 ] * SIN( nZ ) ) + ( anVector[ 1 ] * COS( nZ ) );
        anVector[ 0 ] = nA;
        anVector[ 1 ] = nB;
    }

        // Models already read, by their contents, so the copies of a scene
        // each task reads share one reading of a large file.
    struct SModelKey
    {
        size_t      nSize;
        uint64_t    nHash;

        bool operator <( const SModelKey &oOther ) const
        {
            return ( nSize != oOther.nSize ) ? ( nSize < oOther.nSize ) : ( nHash < oOther.nHash );
        }
    };

    std::mutex                                                          s_oModelLock;
    std::map< SModelKey, std::weak_ptr<const ModelFile::SModel> >       s_oModels;

    std::shared_ptr<const ModelFile::SModel> ReadModelOnce( const std::string &strData, const std::string &strName,
                                                            const ModelFile::SGltfFiles &oFiles, const std::string &strNode,
                                                            const std::string &strMaterial, std::string &strError, BOOL bWorld = FALSE,
                                                            BOOL bMaterialImages = FALSE, BOOL bRig = FALSE, BOOL bCage = FALSE,
                                                            BOOL bJoinTriangles = TRUE )
    {
        SModelKey oKey;
        uint64_t  nHash = 1469598103934665603ULL;

        uint64_t  anData[ 2 ];

        RayJson::HashBytes( strData.data(), strData.size(), anData );
        nHash = ( nHash ^ anData[ 0 ] ) * 1099511628211ULL;
        nHash = ( nHash ^ anData[ 1 ] ) * 1099511628211ULL;
            // The name picks the format, so it is part of the key, as are a
            // glTF model's node and other files.
        for ( size_t nIndex = 0; nIndex < strName.size(); nIndex++ )
            nHash = ( nHash ^ (unsigned char)strName[ nIndex ] ) * 1099511628211ULL;
        nHash = ( nHash ^ 0x23 ) * 1099511628211ULL;
        for ( size_t nIndex = 0; nIndex < strNode.size(); nIndex++ )
            nHash = ( nHash ^ (unsigned char)strNode[ nIndex ] ) * 1099511628211ULL;
        nHash = ( nHash ^ 0x24 ) * 1099511628211ULL;
        for ( size_t nIndex = 0; nIndex < strMaterial.size(); nIndex++ )
            nHash = ( nHash ^ (unsigned char)strMaterial[ nIndex ] ) * 1099511628211ULL;
        nHash = ( nHash ^ ( bWorld ? 0x57 : 0x4C ) ) * 1099511628211ULL;
        nHash = ( nHash ^ ( bMaterialImages ? 0x4D : 0x6D ) ) * 1099511628211ULL;
        nHash = ( nHash ^ ( bRig ? 0x52 : 0x72 ) ) * 1099511628211ULL;
        if ( bCage )
            nHash = ( nHash ^ ( bJoinTriangles ? 0x43 : 0x63 ) ) * 1099511628211ULL;
        for ( const auto &oFile : oFiles.aoFiles )
        {
            for ( char chNext : oFile.first )
                nHash = ( nHash ^ (unsigned char)chNext ) * 1099511628211ULL;
            if ( oFile.second )
            {
                uint64_t anFile[ 2 ];

                RayJson::HashBytes( oFile.second->data(), oFile.second->size(), anFile );
                nHash = ( nHash ^ anFile[ 0 ] ) * 1099511628211ULL;
                nHash = ( nHash ^ anFile[ 1 ] ) * 1099511628211ULL;
            }
        }
        oKey.nSize = strData.size();
        oKey.nHash = nHash;

        {
            std::lock_guard<std::mutex>                 oLock( s_oModelLock );
            std::shared_ptr<const ModelFile::SModel>    pFound = s_oModels[ oKey ].lock();

            if ( pFound )
                return pFound;
        }

        std::shared_ptr<ModelFile::SModel> pModel( new ModelFile::SModel );

        BOOL bRead;

        if ( ModelFile::IsGltf( strData, strName ) )
            bRead = ModelFile::ReadGltf( strData, &oFiles, strNode, strMaterial, *pModel, strError, bWorld, bMaterialImages, bRig );
        else if ( ModelFile::IsBlend( strData, strName ) )
            bRead = ModelFile::ReadBlend( strData, strNode, *pModel, strError, bCage );
        else
            bRead = ModelFile::Read( strData, strName, *pModel, strError, bCage );

        if ( ! bRead )
            return std::shared_ptr<const ModelFile::SModel>();
        if ( bCage )
            ModelFile::MakeCage( *pModel, bJoinTriangles );

        std::lock_guard<std::mutex> oLock( s_oModelLock );

        s_oModels[ oKey ] = pModel;
        return pModel;
    }

        // Model files' bytes, by their contents, so every copy of a scene
        // holds one copy of a large file between them.
    std::mutex                                                          s_oDataLock;
    std::map< SModelKey, std::weak_ptr<const std::string> >             s_oData;

    std::shared_ptr<const std::string> ShareFileData( std::string &strData )
    {
        SModelKey oKey;
        uint64_t  nHash = 1469598103934665603ULL;

        uint64_t  anData[ 2 ];

        RayJson::HashBytes( strData.data(), strData.size(), anData );
        nHash = ( nHash ^ anData[ 0 ] ) * 1099511628211ULL;
        nHash = ( nHash ^ anData[ 1 ] ) * 1099511628211ULL;
        oKey.nSize = strData.size();
        oKey.nHash = nHash;

        std::lock_guard<std::mutex>         oLock( s_oDataLock );
        std::shared_ptr<const std::string>  pFound = s_oData[ oKey ].lock();

        if ( pFound && *pFound == strData )
            return pFound;

        std::shared_ptr<const std::string>  pData( new std::string( std::move( strData ) ) );

        s_oData[ oKey ] = pData;
        return pData;
    }
}

namespace
{
        // The corners of paoRest, when there is one, say which corners are at
        // the same place and which faces blend: a posed model's as it was
        // before it was bent, so a crease doesn't come and go as it moves.
        //
        // Smooth normals worked out from the faces, not a file's: corners at
        // the same place share a normal summed (weighted by area) from the
        // faces there whose normals are within nAngle degrees of this face's,
        // either way round (double-sided models often flip faces). Every face
        // gets its own three corners, so a crease splits them.
    void CreaseNormals( std::vector<CVector> &aoVertices, std::vector<int> &anFaces, std::vector<FLT> &anUVs,
                        std::vector<CVector> &aoNormals, FLT nAngle, std::vector<CVector> *paoRest = NULL )
    {
        FLT     nMinCos = cos( nAngle * PI / 180.0 );
        FLT     anMin[ 3 ] = { 1e300, 1e300, 1e300 };
        FLT     anMax[ 3 ] = { -1e300, -1e300, -1e300 };

        std::vector<CVector> &aoPlaces = paoRest ? *paoRest : aoVertices;

        for ( size_t nIndex = 0; nIndex < aoPlaces.size(); nIndex++ )
        {
            CVector &oV = aoPlaces[ nIndex ];
            FLT      anValue[ 3 ] = { oV.GetX(), oV.GetY(), oV.GetZ() };

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                anMin[ nAxis ] = (std::min)( anMin[ nAxis ], anValue[ nAxis ] );
                anMax[ nAxis ] = (std::max)( anMax[ nAxis ], anValue[ nAxis ] );
            }
        }

        FLT     nSpan = (std::max)( anMax[ 0 ] - anMin[ 0 ], (std::max)( anMax[ 1 ] - anMin[ 1 ], anMax[ 2 ] - anMin[ 2 ] ) );
        FLT     nCell = ( nSpan > 0.0 ) ? nSpan * 1e-6 : 1e-9;
        size_t  nFaces = anFaces.size() / 3;
        std::vector<CVector> aoFaceNormals( nFaces, CVector( 0.0, 0.0, 0.0 ) );
        std::vector<FLT>     anAreas( nFaces, 0.0 );
        std::vector<CVector> aoRestNormals( paoRest ? nFaces : 0 );
            // The corners at each place, in the order of the faces: which
            // place each corner is at, then the corners sorted by it.
        CPlaceIndex          oPlaces;
        std::vector<size_t>  anPlaceOf( anFaces.size() );

        for ( size_t nFace = 0; nFace < nFaces; nFace++ )
        {
            CVector oA = aoVertices[ (size_t)anFaces[ nFace * 3 ] ];
            CVector oB = aoVertices[ (size_t)anFaces[ nFace * 3 + 1 ] ];
            CVector oC = aoVertices[ (size_t)anFaces[ nFace * 3 + 2 ] ];
            FLT anE1[ 3 ] = { oB.GetX() - oA.GetX(), oB.GetY() - oA.GetY(), oB.GetZ() - oA.GetZ() };
            FLT anE2[ 3 ] = { oC.GetX() - oA.GetX(), oC.GetY() - oA.GetY(), oC.GetZ() - oA.GetZ() };
            FLT anN[ 3 ] = { anE1[ 1 ] * anE2[ 2 ] - anE1[ 2 ] * anE2[ 1 ], anE1[ 2 ] * anE2[ 0 ] - anE1[ 0 ] * anE2[ 2 ],
                             anE1[ 0 ] * anE2[ 1 ] - anE1[ 1 ] * anE2[ 0 ] };
            FLT nLength = sqrt( anN[ 0 ] * anN[ 0 ] + anN[ 1 ] * anN[ 1 ] + anN[ 2 ] * anN[ 2 ] );

            anAreas[ nFace ] = nLength;
            if ( nLength > 0.0 )
                aoFaceNormals[ nFace ].Set( anN[ 0 ] / nLength, anN[ 1 ] / nLength, anN[ 2 ] / nLength );
            if ( paoRest )
                aoRestNormals[ nFace ] = CTriangle::FaceNormal( aoPlaces[ (size_t)anFaces[ nFace * 3 ] ], aoPlaces[ (size_t)anFaces[ nFace * 3 + 1 ] ],
                                                                aoPlaces[ (size_t)anFaces[ nFace * 3 + 2 ] ] );
            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                CVector oV = aoPlaces[ (size_t)anFaces[ nFace * 3 + (size_t)nCorner ] ];

                bool    bNew;

                anPlaceOf[ nFace * 3 + (size_t)nCorner ] = oPlaces.Find( (long long)llround( oV.GetX() / nCell ),
                                                                         (long long)llround( oV.GetY() / nCell ),
                                                                         (long long)llround( oV.GetZ() / nCell ), bNew );
            }
        }

        std::vector<CVector> aoCornerVertices( anFaces.size() );
        std::vector<CVector> aoCornerNormals( anFaces.size() );
        std::vector<int>     anCornerFaces( anFaces.size() );
        std::vector<FLT>     anCornerUVs;

        std::vector<size_t>  anStart( oPlaces.Count() + 1, 0 );
        std::vector<size_t>  anSorted( anFaces.size() );

        for ( size_t nCorner = 0; nCorner < nFaces * 3; nCorner++ )
            anStart[ anPlaceOf[ nCorner ] + 1 ]++;
        for ( size_t nPlace = 0; nPlace < oPlaces.Count(); nPlace++ )
            anStart[ nPlace + 1 ] += anStart[ nPlace ];

        std::vector<size_t>  anNext( anStart );

        for ( size_t nCorner = 0; nCorner < nFaces * 3; nCorner++ )
            anSorted[ anNext[ anPlaceOf[ nCorner ] ]++ ] = nCorner;

            // Each place's corners on their own, so the places are shared out
            // among the cores.
        const size_t nRun = 4096;
        size_t       nPlaces = oPlaces.Count();

        RayParallel::For( (int)( ( nPlaces + nRun - 1 ) / nRun ), [ & ]( int nJob )
        {
            for ( size_t nPlace = (size_t)nJob * nRun; nPlace < (std::min)( nPlaces, ( (size_t)nJob + 1 ) * nRun ); nPlace++ )
            {
                const size_t *anCorners = &anSorted[ anStart[ nPlace ] ];
                size_t        nCorners = anStart[ nPlace + 1 ] - anStart[ nPlace ];

                for ( size_t nI = 0; nI < nCorners; nI++ )
                {
                    CVector oN = aoFaceNormals[ anCorners[ nI ] / 3 ];
                    CVector oJoin = paoRest ? aoRestNormals[ anCorners[ nI ] / 3 ] : oN;
                    FLT     anSum[ 3 ] = { 0.0, 0.0, 0.0 };

                    for ( size_t nJ = 0; nJ < nCorners; nJ++ )
                    {
                        size_t  nOther = anCorners[ nJ ] / 3;
                        CVector oM = aoFaceNormals[ nOther ];
                        CVector oTo = paoRest ? aoRestNormals[ nOther ] : oM;
                        FLT     nDot = oJoin.GetX() * oTo.GetX() + oJoin.GetY() * oTo.GetY() + oJoin.GetZ() * oTo.GetZ();

                        if ( fabs( nDot ) >= nMinCos )
                        {
                            FLT nSign = ( nDot < 0.0 ) ? -1.0 : 1.0;

                            anSum[ 0 ] += nSign * oM.GetX() * anAreas[ nOther ];
                            anSum[ 1 ] += nSign * oM.GetY() * anAreas[ nOther ];
                            anSum[ 2 ] += nSign * oM.GetZ() * anAreas[ nOther ];
                        }
                    }

                    FLT nLength = sqrt( anSum[ 0 ] * anSum[ 0 ] + anSum[ 1 ] * anSum[ 1 ] + anSum[ 2 ] * anSum[ 2 ] );

                    if ( nLength > 0.0 )
                        aoCornerNormals[ anCorners[ nI ] ].Set( anSum[ 0 ] / nLength, anSum[ 1 ] / nLength, anSum[ 2 ] / nLength );
                    else if ( oN.Magnitude() > 0.0 )
                        aoCornerNormals[ anCorners[ nI ] ] = oN;
                    else
                        aoCornerNormals[ anCorners[ nI ] ].Set( 0.0, 1.0, 0.0 );
                }
            }
        } );
        if ( ! anUVs.empty() )
            anCornerUVs.resize( anFaces.size() * 2 );
        for ( size_t nCorner = 0; nCorner < anFaces.size(); nCorner++ )
        {
            size_t nVertex = (size_t)anFaces[ nCorner ];

            aoCornerVertices[ nCorner ] = aoVertices[ nVertex ];
            anCornerFaces[ nCorner ] = (int)nCorner;
            if ( ! anUVs.empty() )
            {
                anCornerUVs[ nCorner * 2 ] = anUVs[ nVertex * 2 ];
                anCornerUVs[ nCorner * 2 + 1 ] = anUVs[ nVertex * 2 + 1 ];
            }
        }
        if ( paoRest )
        {
            std::vector<CVector> aoCornerRest( anFaces.size() );

            for ( size_t nCorner = 0; nCorner < anFaces.size(); nCorner++ )
                aoCornerRest[ nCorner ] = ( *paoRest )[ (size_t)anFaces[ nCorner ] ];
            paoRest->swap( aoCornerRest );
        }
        aoVertices.swap( aoCornerVertices );
        anFaces.swap( anCornerFaces );
        aoNormals.swap( aoCornerNormals );
        anUVs.swap( anCornerUVs );
    }
}

namespace
{
        // The box around a box whose corners have been moved.
    template <class MOVE> void BoxOf( CVector &oMinimum, CVector &oMaximum, const MOVE &Move )
    {
        CVector oLow( oMinimum ), oHigh( oMaximum );
        FLT     anMin[ 3 ] = { 1e300, 1e300, 1e300 };
        FLT     anMax[ 3 ] = { -1e300, -1e300, -1e300 };

        for ( int nCorner = 0; nCorner < 8; nCorner++ )
        {
            CVector oAt( Move( CVector( ( nCorner & 1 ) ? oHigh.GetX() : oLow.GetX(), ( nCorner & 2 ) ? oHigh.GetY() : oLow.GetY(),
                                        ( nCorner & 4 ) ? oHigh.GetZ() : oLow.GetZ() ) ) );
            FLT     anAt[ 3 ] = { oAt.GetX(), oAt.GetY(), oAt.GetZ() };

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                anMin[ nAxis ] = (std::min)( anMin[ nAxis ], anAt[ nAxis ] );
                anMax[ nAxis ] = (std::max)( anMax[ nAxis ], anAt[ nAxis ] );
            }
        }
        oMinimum.Set( anMin[ 0 ], anMin[ 1 ], anMin[ 2 ] );
        oMaximum.Set( anMax[ 0 ], anMax[ 1 ], anMax[ 2 ] );
    }
}

BOOL CMesh::LoadModel( const std::string &strData, const std::string &strName, std::string &strError )
{
    std::shared_ptr<const ModelFile::SModel> pModel = ReadModelOnce( strData, strName, m_oGltfFiles, m_strNode, m_strGltfMaterial, strError, m_bNodeWorld,
                                                                        m_bModelMaterials, m_oPose.bGiven, m_bSubdivided, m_bJoinTriangles );

    if ( ! pModel || ( m_bSubdivided && ! CanCut( *pModel->pCage, strError ) ) )
        return FALSE;
    m_pModel = pModel;
    m_aoPosedAt.clear();
    m_aaoBlurAt.clear();
    m_apBlur.clear();
    if ( pModel->pRig )
    {
        const ModelFile::SRig  &oRig = *pModel->pRig;
        auto                    Find = [ & ]( const std::string &strClip, int nClip, int &nFound )
        {
            nFound = strClip.empty() ? nClip : oRig.FindClip( strClip );
            if ( nFound < (int)oRig.aoClips.size() && ( nFound >= 0 || ( strClip.empty() && nClip < 0 ) ) )
                return TRUE;

            std::string strNames = oRig.ClipNames();

            strError = "has no animation " + ( strClip.empty() ? std::to_string( nClip ) : "\"" + strClip + "\"" ) +
                       ( strNames.empty() ? "; it has none" : "; it has " + strNames );
            return FALSE;
        };
        int nFound = -1;

        m_aoPosedAt.resize( 1 );
        if ( ! Find( m_oPose.strClip, m_oPose.nClip, nFound ) )
            return FALSE;
        m_aoPosedAt[ 0 ].nClip = nFound;
        m_aoPosedAt[ 0 ].dTime = (double)m_oPose.nTime;
        for ( SPose::SNext &oNext : m_oPose.aoNext )
        {
            if ( ! Find( oNext.strClip, oNext.nClip, nFound ) )
                return FALSE;
        }
    }
    return PlaceModel( strError );
}

BOOL CMesh::PlaceModel( std::string &strError, BOOL bParts )
{
    return PlaceModel( strError, bParts, m_aoPosedAt, NULL );
}

BOOL CMesh::PlaceVertices( const std::vector<ModelFile::SRig::SMix> &aoMix, std::vector<CVector> &aoVertices, std::string &strError,
                            std::vector<CVector> *paoNormals )
{
    return PlaceModel( strError, FALSE, aoMix, &aoVertices, paoNormals );
}

std::vector<int> CMesh::BentFaces( void ) const
{
    if ( IsShaped() && m_pGeometry )
        return m_pGeometry->anFaces.empty() ? m_pGeometry->anKept : m_pGeometry->anFaces;
    return ModelFaces();
}

std::vector<int> CMesh::ModelFaces( void ) const
{
    std::vector<int>    anFaces;
    CVector             oScale( m_oScale );

    if ( m_pModel )
        anFaces = m_pModel->anFaces;
    if ( m_nFitSize <= 0.0 && oScale.GetX() * oScale.GetY() * oScale.GetZ() < 0.0 )
    {
        for ( size_t nFace = 0; nFace + 2 < anFaces.size(); nFace += 3 )
            std::swap( anFaces[ nFace + 1 ], anFaces[ nFace + 2 ] );
    }
    return anFaces;
}

BOOL CMesh::KeepAtRest( std::string &strError )
{
    m_bAtRest = TRUE;
    m_apBlur.clear();
    if ( ! PlaceModel( strError ) )
        return FALSE;

        // A surface cut from a cage, or pushed out, is made again wherever
        // its cage is.
    m_anRestFrom.clear();
    if ( ! IsShaped() )
        m_anRestFrom = GivenFrom();
    return TRUE;
}

std::vector<int> CMesh::GivenFrom( void ) const
{
        // Creasing splits vertices, but leaves the faces in their order; a
        // scale that mirrors turned their corners round first.
    const SGeometry        &oGiven = m_pGeometry->Given();
    const std::vector<int> &anPlaced = oGiven.anFaces;
    std::vector<int>        anFaces( ModelFaces() ), anFrom( oGiven.aoVertices.size(), 0 );

    for ( size_t n = 0; n < anFrom.size() && n < m_pModel->aoVertices.size(); n++ )
        anFrom[ n ] = (int)n;
    for ( size_t n = 0; n < anFaces.size() && n < anPlaced.size(); n++ )
        anFrom[ (size_t)anPlaced[ n ] ] = anFaces[ n ];
    return anFrom;
}

BOOL CMesh::SkinAt( const std::vector<ModelFile::SRig::SMix> &aoMix, std::vector<CVector> &aoVertices, std::string &strError )
{
    std::vector<CVector> aoPlaced;

    if ( IsShaped() )
        return BentAt( aoMix, aoVertices, strError );
    if ( ! PlaceVertices( aoMix, aoPlaced, strError ) )
        return FALSE;
    aoVertices.resize( m_anRestFrom.size() );
    for ( size_t n = 0; n < m_anRestFrom.size(); n++ )
        aoVertices[ n ] = aoPlaced[ (size_t)m_anRestFrom[ n ] ];
    return TRUE;
}

BOOL CMesh::ShapeVertices( std::vector<CVector> &aoVertices, const std::vector<CVector> &aoNormals ) const
{
    if ( ! IsShaped() || ! m_pGeometry )
        return TRUE;
    if ( ! m_pDisplacement )
    {
        RaySubdivision::SRefined oRefined;

        Cut( m_pGeometry->Given(), aoVertices, oRefined );
        aoVertices.swap( oRefined.aoVertices );
        return TRUE;
    }

    SGeometry           oShape( m_pGeometry->Given() );
    std::vector<int>    anFrom( GivenFrom() );
    std::vector<FLT>    anMapped;

        // Its normals are the model's own, bent; or, where they were worked
        // out for it (a creaseAngle), worked out again.
    for ( size_t n = 0; n < anFrom.size(); n++ )
        oShape.aoVertices[ n ] = aoVertices[ (size_t)anFrom[ n ] ];
    if ( aoNormals.empty() )
        oShape.aoGivenNormals.clear();
    for ( size_t n = 0; n < oShape.aoGivenNormals.size(); n++ )
        oShape.aoGivenNormals[ n ] = aoNormals[ (size_t)anFrom[ n ] ];
    oShape.pGiven = std::make_shared<const SGeometry>( oShape );
    Shape( oShape, anMapped );
    aoVertices.swap( oShape.aoVertices );
    return TRUE;
}

BOOL CMesh::CanCut( const RaySubdivision::SCage &oCage, std::string &strError ) const
{
    double dTriangles = RaySubdivision::CountTriangles( oCage, m_oSubdivision.nLevels );

    if ( HasSize() )
        return TRUE;        // FitDetail says
    if ( dTriangles <= RaySubdivision::MOST_TRIANGLES )
        return TRUE;
    strError = "would be cut into " + std::to_string( (long long)( dTriangles / 1e6 ) ) + " million triangles (the most is " +
               std::to_string( (long long)( RaySubdivision::MOST_TRIANGLES / 1e6 ) ) + " million): give the subdivision fewer levels";
    return FALSE;
}

BOOL CMesh::PlaceModel( std::string &strError, BOOL bParts, const std::vector<ModelFile::SRig::SMix> &aoMix, std::vector<CVector> *paoPlaced,
                         std::vector<CVector> *paoNormals )
{
    const BOOL               bBent = ( paoPlaced || ! m_bAtRest ) ? TRUE : FALSE;
    const ModelFile::SModel &oModel = *m_pModel;
    std::vector<CVector>    aoPosed, aoPosedNormals;

    if ( oModel.pRig && bBent )
    {
        std::vector<ModelFile::SRig::SWeight> aoWeights( m_oPose.aoMorphs.size() );

        for ( size_t nWeight = 0; nWeight < aoWeights.size(); nWeight++ )
        {
            aoWeights[ nWeight ].strName = m_oPose.aoMorphs[ nWeight ].first;
            aoWeights[ nWeight ].nTarget = m_oPose.bMorphsInOrder ? (int)nWeight : -1;
            aoWeights[ nWeight ].dWeight = (double)m_oPose.aoMorphs[ nWeight ].second;
        }
        if ( ! oModel.pRig->CheckWeights( aoWeights, strError ) ||
             ! oModel.pRig->Bend( aoMix, aoPosed, aoPosedNormals, strError, &aoWeights ) )
            return FALSE;
    }

    const std::vector<CVector> &aoGivenNormals = oModel.pRig && bBent && ! oModel.aoNormals.empty() ? aoPosedNormals : oModel.aoNormals;
    const FLT               nToRadians = PI / 180.0;
    FLT                     nRX = m_oRotation.GetX() * nToRadians;
    FLT                     nRY = m_oRotation.GetY() * nToRadians;
    FLT                     nRZ = m_oRotation.GetZ() * nToRadians;
    FLT                     anScale[ 3 ] = { m_oScale.GetX(), m_oScale.GetY(), m_oScale.GetZ() };
    FLT                     anMin[ 3 ] = { 1e300, 1e300, 1e300 };
    FLT                     anMax[ 3 ] = { -1e300, -1e300, -1e300 };
    std::vector<CVector>    aoVertices( oModel.aoVertices.size() );

    if ( m_nFitSize > 0.0 )
    {
            // Uniformly, so the turned model's box is m_nFitSize across at
            // its widest.
        for ( size_t nIndex = 0; nIndex < oModel.aoVertices.size(); nIndex++ )
        {
            CVector oVertex( oModel.aoVertices[ nIndex ] );
            FLT     anValue[ 3 ] = { oVertex.GetX(), oVertex.GetY(), oVertex.GetZ() };

            RotateXYZ( anValue, nRX, nRY, nRZ );
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                anMin[ nAxis ] = (std::min)( anMin[ nAxis ], anValue[ nAxis ] );
                anMax[ nAxis ] = (std::max)( anMax[ nAxis ], anValue[ nAxis ] );
            }
        }

        FLT nWidest = (std::max)( anMax[ 0 ] - anMin[ 0 ], (std::max)( anMax[ 1 ] - anMin[ 1 ], anMax[ 2 ] - anMin[ 2 ] ) );

        if ( ! ( nWidest > 0.0 ) )
        {
            strError = "has no size to fit";
            return FALSE;
        }
        anScale[ 0 ] = anScale[ 1 ] = anScale[ 2 ] = m_nFitSize / nWidest;
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anMin[ nAxis ] = 1e300;
            anMax[ nAxis ] = -1e300;
        }
    }

    for ( size_t nIndex = 0; nIndex < oModel.aoVertices.size(); nIndex++ )
    {
        CVector oVertex( oModel.aoVertices[ nIndex ] );
        FLT     anValue[ 3 ] = { oVertex.GetX() * anScale[ 0 ], oVertex.GetY() * anScale[ 1 ], oVertex.GetZ() * anScale[ 2 ] };

        RotateXYZ( anValue, nRX, nRY, nRZ );
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anMin[ nAxis ] = (std::min)( anMin[ nAxis ], anValue[ nAxis ] );
            anMax[ nAxis ] = (std::max)( anMax[ nAxis ], anValue[ nAxis ] );
        }
        aoVertices[ nIndex ].Set( anValue[ 0 ], anValue[ 1 ], anValue[ 2 ] );
    }

        // Its size and place come from the model at rest, so a character
        // isn't resized, or lifted off the ground, by what it does.
    for ( size_t nIndex = 0; nIndex < aoPosed.size(); nIndex++ )
    {
        CVector oVertex( aoPosed[ nIndex ] );
        FLT     anValue[ 3 ] = { oVertex.GetX() * anScale[ 0 ], oVertex.GetY() * anScale[ 1 ], oVertex.GetZ() * anScale[ 2 ] };

        RotateXYZ( anValue, nRX, nRY, nRZ );
        aoVertices[ nIndex ].Set( anValue[ 0 ], anValue[ 1 ], anValue[ 2 ] );
    }

    FLT anShift[ 3 ] = { m_oTranslation.GetX(), m_oTranslation.GetY(), m_oTranslation.GetZ() };

    if ( m_nAlign == ALIGN_CENTER || m_nAlign == ALIGN_BOTTOM )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anShift[ nAxis ] -= ( anMin[ nAxis ] + anMax[ nAxis ] ) / 2.0;
        if ( m_nAlign == ALIGN_BOTTOM )
            anShift[ 1 ] += ( ( anMin[ 1 ] + anMax[ 1 ] ) / 2.0 ) - anMin[ 1 ];
    }
    for ( size_t nIndex = 0; nIndex < aoVertices.size(); nIndex++ )
    {
        CVector &oVertex = aoVertices[ nIndex ];

        oVertex.Set( oVertex.GetX() + anShift[ 0 ], oVertex.GetY() + anShift[ 1 ], oVertex.GetZ() + anShift[ 2 ] );
    }

    if ( ! paoPlaced )
    {
        m_oRestMinimum.Set( anMin[ 0 ] + anShift[ 0 ], anMin[ 1 ] + anShift[ 1 ], anMin[ 2 ] + anShift[ 2 ] );
        m_oRestMaximum.Set( anMax[ 0 ] + anShift[ 0 ], anMax[ 1 ] + anShift[ 1 ], anMax[ 2 ] + anShift[ 2 ] );
    }

        // An include's placement, on top of the mesh's own.
    FLT nORX = m_oOuterRotation.GetX() * nToRadians;
    FLT nORY = m_oOuterRotation.GetY() * nToRadians;
    FLT nORZ = m_oOuterRotation.GetZ() * nToRadians;

    if ( m_bOuter )
    {
        for ( size_t nIndex = 0; nIndex < aoVertices.size(); nIndex++ )
        {
            CVector &oVertex = aoVertices[ nIndex ];
            FLT      anValue[ 3 ] = { oVertex.GetX() * m_nOuterScale, oVertex.GetY() * m_nOuterScale, oVertex.GetZ() * m_nOuterScale };

            RotateXYZ( anValue, nORX, nORY, nORZ );
            oVertex.Set( anValue[ 0 ] + m_oOuterTranslation.GetX(), anValue[ 1 ] + m_oOuterTranslation.GetY(),
                         anValue[ 2 ] + m_oOuterTranslation.GetZ() );
        }
    }

    if ( paoPlaced )
    {
        paoPlaced->swap( aoVertices );
        if ( ! paoNormals )
            return TRUE;
    }
    else if ( m_bOuter )
        BoxOf( m_oRestMinimum, m_oRestMaximum, [ & ]( const CVector &oPoint )
        {
            CVector oVertex( oPoint );
            FLT     anValue[ 3 ] = { oVertex.GetX() * m_nOuterScale, oVertex.GetY() * m_nOuterScale, oVertex.GetZ() * m_nOuterScale };

            RotateXYZ( anValue, nORX, nORY, nORZ );
            return CVector( anValue[ 0 ] + m_oOuterTranslation.GetX(), anValue[ 1 ] + m_oOuterTranslation.GetY(),
                            anValue[ 2 ] + m_oOuterTranslation.GetZ() );
        } );

        // Normals turn with the model and scale by the inverse of its scale.
    std::vector<CVector> aoNormals( ( m_nCreaseAngle > 0.0 ) ? 0 : aoGivenNormals.size() );

    for ( size_t nIndex = 0; nIndex < aoNormals.size(); nIndex++ )
    {
        CVector oNormal( aoGivenNormals[ nIndex ] );
        FLT     anValue[ 3 ] = { oNormal.GetX() / anScale[ 0 ], oNormal.GetY() / anScale[ 1 ], oNormal.GetZ() / anScale[ 2 ] };

        RotateXYZ( anValue, nRX, nRY, nRZ );
        if ( m_bOuter )
            RotateXYZ( anValue, nORX, nORY, nORZ );
        aoNormals[ nIndex ].Set( anValue[ 0 ], anValue[ 1 ], anValue[ 2 ] );
        aoNormals[ nIndex ].Normalize();
    }

    if ( m_bSubdivided && ! m_oSubdivision.bLinear )
        aoNormals.clear();      // the surface has its own
    if ( paoPlaced )
    {
        paoNormals->swap( aoNormals );
        return TRUE;
    }

        // A mirroring scale turns the faces inside out; put their corners
        // back the other way round.
    std::vector<int> anFaces( oModel.anFaces );

    if ( anScale[ 0 ] * anScale[ 1 ] * anScale[ 2 ] < 0.0 )
    {
        for ( size_t nFace = 0; nFace + 2 < anFaces.size(); nFace += 3 )
            std::swap( anFaces[ nFace + 1 ], anFaces[ nFace + 2 ] );
    }

        // Textures are looked up back in the file's coordinates: undo the
        // shift, the turn (its transpose) and the scale.
    std::shared_ptr<STextureFrame> pFrame( new STextureFrame );
    FLT                            anColumns[ 3 ][ 3 ];

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        FLT anBasis[ 3 ] = { 0.0, 0.0, 0.0 };

        anBasis[ nAxis ] = 1.0;
        RotateXYZ( anBasis, nRX, nRY, nRZ );
        for ( int nRow = 0; nRow < 3; nRow++ )
            anColumns[ nAxis ][ nRow ] = anBasis[ nRow ];
    }
    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        FLT nOffset = 0.0;

        for ( int nColumn = 0; nColumn < 3; nColumn++ )
        {
                // Row nRow of the inverse turn is the turn's column nRow.
            FLT nValue = anColumns[ nRow ][ nColumn ] / anScale[ nRow ];

            pFrame->anMatrix[ ( nRow * 4 ) + nColumn ] = nValue;
            nOffset -= nValue * anShift[ nColumn ];
        }
        pFrame->anMatrix[ ( nRow * 4 ) + 3 ] = nOffset;
    }
    if ( m_bOuter )
    {
            // Undo the include's placement first: F'(p) = F( R^T ( p - t ) / s ).
        FLT anTurn[ 3 ][ 3 ];       // anTurn[ column ][ row ]: the outer turn's columns

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            FLT anBasis[ 3 ] = { 0.0, 0.0, 0.0 };

            anBasis[ nAxis ] = 1.0;
            RotateXYZ( anBasis, nORX, nORY, nORZ );
            for ( int nRow = 0; nRow < 3; nRow++ )
                anTurn[ nAxis ][ nRow ] = anBasis[ nRow ];
        }

        FLT anNew[ 12 ];
        FLT anT[ 3 ] = { m_oOuterTranslation.GetX(), m_oOuterTranslation.GetY(), m_oOuterTranslation.GetZ() };

        for ( int nRow = 0; nRow < 3; nRow++ )
        {
            FLT nOffset = pFrame->anMatrix[ ( nRow * 4 ) + 3 ];

            for ( int nColumn = 0; nColumn < 3; nColumn++ )
            {
                    // (A R^T / s)[ row ][ column ] = sum_k A[ row ][ k ] R[ column ][ k ] / s
                FLT nValue = 0.0;

                for ( int nK = 0; nK < 3; nK++ )
                    nValue += pFrame->anMatrix[ ( nRow * 4 ) + nK ] * anTurn[ nK ][ nColumn ];
                nValue /= m_nOuterScale;
                anNew[ ( nRow * 4 ) + nColumn ] = nValue;
                nOffset -= nValue * anT[ nColumn ];
            }
            anNew[ ( nRow * 4 ) + 3 ] = nOffset;
        }
        for ( int nIndex = 0; nIndex < 12; nIndex++ )
            pFrame->anMatrix[ nIndex ] = anNew[ nIndex ];
    }
    SetTextureFrame( pFrame );

        // The parts and images, with their corners turned round as the
        // faces' were, for a mirroring scale.
    ModelFile::SModel oExtras;

    oExtras.astrParts = oModel.astrParts;
    oExtras.anFacePart = oModel.anFacePart;
    oExtras.aoPartMaterials = oModel.aoPartMaterials;
    oExtras.apImages = oModel.apImages;
    oExtras.anFaceImage = oModel.anFaceImage;
    oExtras.aoFaceFactor = oModel.aoFaceFactor;
    oExtras.anFaceImageUVs = oModel.anFaceImageUVs;
    if ( anScale[ 0 ] * anScale[ 1 ] * anScale[ 2 ] < 0.0 )
    {
        for ( size_t nAt = 0; nAt + 5 < oExtras.anFaceImageUVs.size(); nAt += 6 )
        {
            std::swap( oExtras.anFaceImageUVs[ nAt + 2 ], oExtras.anFaceImageUVs[ nAt + 4 ] );
            std::swap( oExtras.anFaceImageUVs[ nAt + 3 ], oExtras.anFaceImageUVs[ nAt + 5 ] );
        }
    }

    std::vector<FLT>     anUVs( oModel.anUVs );
    std::vector<CVector> aoRest;

    if ( oModel.pRig )
        aoRest = oModel.aoVertices;
        // (One that is pushed out has its edges looked at after it is cut.)
    if ( m_nCreaseAngle > 0.0 && ! m_pDisplacement )
        CreaseNormals( aoVertices, anFaces, anUVs, aoNormals, m_nCreaseAngle, aoRest.empty() ? NULL : &aoRest );

    if ( ! SetGeometry( aoVertices, anFaces, m_bSmooth || ( ! aoNormals.empty() && ! ( m_pDisplacement && m_bSmoothGiven ) ), m_bDoubleSided, aoNormals, anUVs,
                        oModel.aoFaceColors, oModel.abHasColor, &oExtras, aoRest, oModel.pCage,
                        ( anScale[ 0 ] * anScale[ 1 ] * anScale[ 2 ] < 0.0 ) ? TRUE : FALSE ) )
    {
        strError = "has a face with a corner out of range";
        return FALSE;
    }
    return bParts ? ResolveParts( strError ) : TRUE;
}

namespace
{
        // A face of a mesh, made when it is shaded (or a csg asks for it):
        // an ordinary triangle that knows which face of which mesh it is, so
        // rays leaving it skip that face, and glass knows a ray came back
        // out through the same surface.
    class CMeshFace : public CTriangle
    {
        protected:
            const CObjects *m_pMesh;
            int             m_nFace;
            const CMesh::SGeometry *m_pGeometry;
            CMaterialList  *m_pWorn;            // the mesh's own list, or NULL: a copy in m_oMaterials
            FLT             m_anRest[ 12 ];     // SGeometry::RestFrame, on a posed mesh

                // Corner nCorner of face nFace, where it is in the scene.
            static CVector  Corner( const CMesh::SGeometry &oGeometry, int nFace, int nCorner, const CMesh::SPlace *pPlace )
                            {
                                const CVector &oCorner = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ ( (size_t)nFace * 3 ) + (size_t)nCorner ] ];

                                return pPlace ? pPlace->Point( oCorner ) : oCorner;
                            }

        public:
                            CMeshFace( const CObjects *pMesh, int nFace, const CMesh::SGeometry &oGeometry, CMaterialList *pMaterials,
                                       const CMesh::SPlace *pPlace = NULL, BOOL bWear = FALSE ) :
                                CTriangle( Corner( oGeometry, nFace, 0, pPlace ), Corner( oGeometry, nFace, 1, pPlace ),
                                           Corner( oGeometry, nFace, 2, pPlace ), oGeometry.bDoubleSided, oGeometry.bSmooth, bWear ? NULL : pMaterials ),
                                m_pMesh( pMesh ),
                                m_nFace( nFace ),
                                m_pGeometry( &oGeometry ),
                                m_pWorn( bWear ? pMaterials : NULL )
                            {
                                size_t nAt = (size_t)nFace * 3;

                                if ( ! oGeometry.aoRest.empty() )
                                {
                                    CVector aoCorners[ 3 ] = { m_oCorner1, m_oCorner2, m_oCorner3 };

                                    oGeometry.RestFrame( nFace, aoCorners, m_anRest );
                                }
                                if ( ! oGeometry.aoFaceColors.empty() && oGeometry.abFaceHasColor[ (size_t)nFace ] )
                                    SetFaceColor( oGeometry.aoFaceColors[ (size_t)nFace ] );
                                if ( ! oGeometry.anCornerUVs.empty() )
                                    SetCornerUVs( &oGeometry.anCornerUVs[ (size_t)nFace * 6 ] );
                                if ( oGeometry.bSmooth && pPlace )
                                    SetCornerNormals( pPlace->Direction( oGeometry.aoVertexNormals[ (size_t)oGeometry.anKept[ nAt ] ] ),
                                                      pPlace->Direction( oGeometry.aoVertexNormals[ (size_t)oGeometry.anKept[ nAt + 1 ] ] ),
                                                      pPlace->Direction( oGeometry.aoVertexNormals[ (size_t)oGeometry.anKept[ nAt + 2 ] ] ) );
                                else if ( oGeometry.bSmooth )
                                    SetCornerNormals( oGeometry.aoVertexNormals[ (size_t)oGeometry.anKept[ nAt ] ],
                                                      oGeometry.aoVertexNormals[ (size_t)oGeometry.anKept[ nAt + 1 ] ],
                                                      oGeometry.aoVertexNormals[ (size_t)oGeometry.anKept[ nAt + 2 ] ] );
                            }

                // On a posed mesh, where the spot was before it was bent.
            virtual CVector TextureSpace( const CVector &oPoint ) const
                            {
                                if ( m_pGeometry->aoRest.empty() )
                                    return CTriangle::TextureSpace( oPoint );

                                CVector oFrom( m_oCorner1 );
                                CVector oAt( oPoint );
                                FLT     nX = oAt.GetX() - oFrom.GetX();
                                FLT     nY = oAt.GetY() - oFrom.GetY();
                                FLT     nZ = oAt.GetZ() - oFrom.GetZ();

                                return CVector( ( m_anRest[ 0 ] * nX ) + ( m_anRest[ 1 ] * nY ) + ( m_anRest[ 2 ] * nZ ) + m_anRest[ 3 ],
                                                ( m_anRest[ 4 ] * nX ) + ( m_anRest[ 5 ] * nY ) + ( m_anRest[ 6 ] * nZ ) + m_anRest[ 7 ],
                                                ( m_anRest[ 8 ] * nX ) + ( m_anRest[ 9 ] * nY ) + ( m_anRest[ 10 ] * nZ ) + m_anRest[ 11 ] );
                            }

            virtual CMaterialList &ShadeMaterials( void ) { return m_pWorn ? *m_pWorn : m_oMaterials; }
            virtual int     GlowSamples( void ) { return GlowSamplesOf( ShadeMaterials() ); }
            virtual int     MeshFaceOf( const CObjects *pMesh ) const { return ( pMesh == m_pMesh ) ? m_nFace : -1; }
            virtual CObjects *ShadedWhole( void ) { return const_cast<CObjects *>( m_pMesh ); }
                // How hollow the mesh is at a point on the face: its
                // corners' cavities, blended by where the point is.
            virtual BOOL    SurfaceCavity( CVector &oPoint, int nKind, FLT nDistance, FLT nCorner, FLT &nCavity )
                            {
                                const CMesh::SGeometry   &oGeometry = *m_pGeometry;
                                const CMesh::SBroad      *pBroad = ( nKind == 0 ) ? NULL : oGeometry.FindBroad( nDistance, nCorner );
                                const std::vector<float> &anValues = ( nKind == 0 ) ? oGeometry.anVertexCavity :
                                                                     ! pBroad ? oGeometry.anVertexCavity :
                                                                     ( nKind == 1 ) ? pBroad->anBend : pBroad->anDepth;

                                if ( ( nKind != 0 && ! pBroad ) || anValues.empty() )
                                    return FALSE;

                                FLT anWeights[ 3 ];

                                if ( ! Weights( oPoint, anWeights ) )
                                    return FALSE;

                                const int *pCorners = &oGeometry.anKept[ (size_t)m_nFace * 3 ];

                                nCavity = 0.0;
                                for ( int nCorner = 0; nCorner < 3; nCorner++ )
                                    nCavity += anWeights[ nCorner ] * (FLT)anValues[ (size_t)pCorners[ nCorner ] ];
                                return TRUE;
                            }

                // Where a point on the face is, as weights of its corners.
            BOOL            Weights( CVector &oPoint, FLT anWeights[ 3 ] )
                            {
                                CVector oA = GetCorner( 0 ), oB = GetCorner( 1 ), oC = GetCorner( 2 );
                                FLT     anAB[ 3 ] = { oB.GetX() - oA.GetX(), oB.GetY() - oA.GetY(), oB.GetZ() - oA.GetZ() };
                                FLT     anAC[ 3 ] = { oC.GetX() - oA.GetX(), oC.GetY() - oA.GetY(), oC.GetZ() - oA.GetZ() };
                                FLT     anAP[ 3 ] = { oPoint.GetX() - oA.GetX(), oPoint.GetY() - oA.GetY(), oPoint.GetZ() - oA.GetZ() };
                                FLT     d00 = anAB[ 0 ] * anAB[ 0 ] + anAB[ 1 ] * anAB[ 1 ] + anAB[ 2 ] * anAB[ 2 ];
                                FLT     d01 = anAB[ 0 ] * anAC[ 0 ] + anAB[ 1 ] * anAC[ 1 ] + anAB[ 2 ] * anAC[ 2 ];
                                FLT     d11 = anAC[ 0 ] * anAC[ 0 ] + anAC[ 1 ] * anAC[ 1 ] + anAC[ 2 ] * anAC[ 2 ];
                                FLT     d20 = anAP[ 0 ] * anAB[ 0 ] + anAP[ 1 ] * anAB[ 1 ] + anAP[ 2 ] * anAB[ 2 ];
                                FLT     d21 = anAP[ 0 ] * anAC[ 0 ] + anAP[ 1 ] * anAC[ 1 ] + anAP[ 2 ] * anAC[ 2 ];
                                FLT     nDenominator = d00 * d11 - d01 * d01;

                                if ( nDenominator == 0.0 )
                                    return FALSE;
                                anWeights[ 1 ] = ( d11 * d20 - d01 * d21 ) / nDenominator;
                                anWeights[ 2 ] = ( d00 * d21 - d01 * d20 ) / nDenominator;
                                anWeights[ 0 ] = 1.0 - anWeights[ 1 ] - anWeights[ 2 ];
                                return TRUE;
                            }

                // One of the face's images at a point on it, sampled
                // (bilinear, wrapping) through its corners' image coordinates:
                // its base color image (sRGB, times its color factor), or its
                // part's metallicRoughness, normal (plain values) or emissive
                // (sRGB) image.
            virtual BOOL    SurfaceImage( CVector &oPoint, int nMap, CColor &oColor )
                            {
                                const CMesh::SGeometry &oGeometry = *m_pGeometry;

                                if ( oGeometry.anFaceImage.empty() || oGeometry.anFaceImageUVs.size() < ( (size_t)m_nFace + 1 ) * 6 )
                                    return FALSE;

                                int nImage = -1;

                                if ( nMap == ModelFile::MAP_BASE_COLOR )
                                    nImage = oGeometry.anFaceImage[ (size_t)m_nFace ];
                                else if ( nMap > 0 && nMap < ModelFile::MAP_COUNT && ! oGeometry.anFacePart.empty() )
                                {
                                    int nPart = oGeometry.anFacePart[ (size_t)m_nFace ];

                                    if ( nPart >= 0 && (size_t)nPart < oGeometry.aoPartMaterials.size() )
                                        nImage = oGeometry.aoPartMaterials[ (size_t)nPart ].anImage[ nMap ];
                                }
                                if ( nImage < 0 || (size_t)nImage >= oGeometry.apImages.size() || ! oGeometry.apImages[ (size_t)nImage ] )
                                    return FALSE;

                                    // The shared code's (SharedTextures.h), as the GPU reads it.
                                FLT nA, nB, nC;

                                if ( ! RayShared::FaceWeights<FLT>( RayBridge::Vec( GetCorner( 0 ) ), RayBridge::Vec( GetCorner( 1 ) ),
                                                                    RayBridge::Vec( GetCorner( 2 ) ), RayBridge::Vec( oPoint ), nA, nB, nC ) )
                                    return FALSE;

                                const FLT *pUV = &oGeometry.anFaceImageUVs[ (size_t)m_nFace * 6 ];
                                FLT        nU = nA * pUV[ 0 ] + nB * pUV[ 2 ] + nC * pUV[ 4 ];
                                FLT        nV = nA * pUV[ 1 ] + nB * pUV[ 3 ] + nC * pUV[ 5 ];
                                const CImageTexture::SImage &oImage = *oGeometry.apImages[ (size_t)nImage ];
                                BOOL       bSrgb = ( nMap == ModelFile::MAP_BASE_COLOR || nMap == ModelFile::MAP_EMISSIVE ) ? TRUE : FALSE;

                                if ( oImage.nWidth <= 0 || oImage.nHeight <= 0 )
                                    return FALSE;

                                RayBridge::SColor oSum = RayShared::ModelImageColor<FLT>( &oImage.anPixels[ 0 ], oImage.nWidth, oImage.nHeight, nU, nV,
                                                                                         bSrgb ? true : false );

                                if ( nMap != ModelFile::MAP_BASE_COLOR )
                                {
                                    oColor = CColor( oSum.r, oSum.g, oSum.b );
                                    return TRUE;
                                }

                                CColor oFactor = oGeometry.aoFaceFactor[ (size_t)m_nFace ];

                                oColor = CColor( oFactor.GetR() * oSum.r, oFactor.GetG() * oSum.g, oFactor.GetB() * oSum.b );
                                return TRUE;
                            }
            virtual BOOL    SameSurface( const CObjects *pOther ) const
                            { return ( pOther == this || ( pOther && pOther->MeshFaceOf( m_pMesh ) == m_nFace ) ) ? TRUE : FALSE; }
    };

        // Hashing and comparing a geometry's inputs bit for bit, so meshes
        // given the same shape share one.
    inline uint64_t Bits( FLT nValue )
    {
        double      dValue = (double)nValue;
        uint64_t    nBits;

        memcpy( &nBits, &dValue, sizeof( nBits ) );
        return nBits;
    }

    inline void Mix( uint64_t &nHash, uint64_t nValue )
    {
        nHash ^= nValue + 0x9E3779B97F4A7C15ULL + ( nHash << 6 ) + ( nHash >> 2 );
        nHash *= 0x100000001B3ULL;
    }

    inline void MixVector( uint64_t &nHash, const CVector &oVector )
    {
        CVector &oValue = const_cast<CVector &>( oVector );

        Mix( nHash, Bits( oValue.GetX() ) );
        Mix( nHash, Bits( oValue.GetY() ) );
        Mix( nHash, Bits( oValue.GetZ() ) );
    }

    inline void MixColor( uint64_t &nHash, const CColor &oColor )
    {
        CColor &oValue = const_cast<CColor &>( oColor );

        Mix( nHash, Bits( oValue.GetR() ) );
        Mix( nHash, Bits( oValue.GetG() ) );
        Mix( nHash, Bits( oValue.GetB() ) );
    }

    uint64_t HashInputs( const CMesh::SGeometry &oGeometry )
    {
        uint64_t nHash = 0xCBF29CE484222325ULL;

        if ( oGeometry.pGiven )
        {
                // Cut from a cage, or pushed out: by what was given, and how.
            nHash = HashInputs( *oGeometry.pGiven );
            if ( oGeometry.pPush )
            {
                Mix( nHash, oGeometry.pPush->pBy->Key() );
                Mix( nHash, Bits( oGeometry.pPush->nScale ) );
                Mix( nHash, Bits( oGeometry.pPush->nCrease ) );
                for ( int nAt = 0; oGeometry.pPush->pFrame && nAt < 12; nAt++ )
                    Mix( nHash, Bits( oGeometry.pPush->pFrame->anMatrix[ nAt ] ) );
            }
            if ( ! oGeometry.pCage )
                return nHash;
            Mix( nHash, oGeometry.pCage->anCounts.size() );
            Mix( nHash, oGeometry.pCage->aoCreases.size() );
            Mix( nHash, (uint64_t)oGeometry.oSubdivision.nLevels );
            Mix( nHash, (uint64_t)( oGeometry.oSubdivision.bLinear ? 1 : 0 ) );
            Mix( nHash, Bits( oGeometry.oSubdivision.nCreaseAngle ) );
            if ( oGeometry.pPlan )
                Mix( nHash, oGeometry.pPlan->Key() );
            return nHash;
        }
        Mix( nHash, oGeometry.aoVertices.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.aoVertices.size(); nIndex++ )
            MixVector( nHash, oGeometry.aoVertices[ nIndex ] );
        Mix( nHash, oGeometry.anFaces.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.anFaces.size(); nIndex++ )
            Mix( nHash, (uint64_t)(int64_t)oGeometry.anFaces[ nIndex ] );
        Mix( nHash, oGeometry.aoGivenNormals.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.aoGivenNormals.size(); nIndex++ )
            MixVector( nHash, oGeometry.aoGivenNormals[ nIndex ] );
        Mix( nHash, oGeometry.anUVs.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.anUVs.size(); nIndex++ )
            Mix( nHash, Bits( oGeometry.anUVs[ nIndex ] ) );
        Mix( nHash, oGeometry.aoGivenColors.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.aoGivenColors.size(); nIndex++ )
        {
            MixColor( nHash, oGeometry.aoGivenColors[ nIndex ] );
            Mix( nHash, oGeometry.abGivenHasColor[ nIndex ] );
        }
        Mix( nHash, (uint64_t)( oGeometry.bSmooth ? 1 : 0 ) );
        Mix( nHash, (uint64_t)( oGeometry.bDoubleSided ? 1 : 0 ) );
        Mix( nHash, (uint64_t)(int64_t)oGeometry.oUVMap.nType );
        Mix( nHash, (uint64_t)(int64_t)oGeometry.oUVMap.nAxis );
        Mix( nHash, (uint64_t)( oGeometry.oUVMap.bCenterGiven ? 1 : 0 ) );
        MixVector( nHash, oGeometry.oUVMap.oCenter );
        Mix( nHash, Bits( oGeometry.oUVMap.anScale[ 0 ] ) );
        Mix( nHash, Bits( oGeometry.oUVMap.anScale[ 1 ] ) );
        Mix( nHash, oGeometry.anGivenParts.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.anGivenParts.size(); nIndex++ )
            Mix( nHash, (uint64_t)(int64_t)oGeometry.anGivenParts[ nIndex ] );
        Mix( nHash, oGeometry.astrParts.size() );
        Mix( nHash, oGeometry.aoPartMaterials.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.aoPartMaterials.size(); nIndex++ )
        {
            for ( int nMap = 0; nMap < ModelFile::MAP_COUNT; nMap++ )
                Mix( nHash, (uint64_t)(int64_t)oGeometry.aoPartMaterials[ nIndex ].anImage[ nMap ] );
        }
        Mix( nHash, oGeometry.apImages.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.apImages.size(); nIndex++ )
            Mix( nHash, (uint64_t)(uintptr_t)oGeometry.apImages[ nIndex ].get() );
        Mix( nHash, oGeometry.anGivenFaceImage.size() );
        for ( size_t nIndex = 0; nIndex < oGeometry.anGivenFaceImage.size(); nIndex++ )
            Mix( nHash, (uint64_t)(int64_t)oGeometry.anGivenFaceImage[ nIndex ] );
        for ( size_t nIndex = 0; nIndex < oGeometry.anGivenImageUVs.size(); nIndex++ )
            Mix( nHash, Bits( oGeometry.anGivenImageUVs[ nIndex ] ) );
        for ( size_t nIndex = 0; nIndex < oGeometry.aoGivenFactor.size(); nIndex++ )
            MixColor( nHash, oGeometry.aoGivenFactor[ nIndex ] );
            // Cut-outs: the mesh's, and the parts' glTF alpha modes. Nothing
            // is mixed in for a mesh without either, so its hash is as it was.
        if ( oGeometry.pCutout )
        {
            const CMesh::SCutout &oCut = *oGeometry.pCutout;

            Mix( nHash, (uint64_t)(uintptr_t)( oCut.pImage ? oCut.pImage->GetImage() : NULL ) );
            Mix( nHash, (uint64_t)(int64_t)oCut.nChannel );
            Mix( nHash, Bits( oCut.nCutoff ) );
            if ( oCut.pImage )
            {
                Mix( nHash, Bits( oCut.pImage->GetScale( 0 ) ) );
                Mix( nHash, Bits( oCut.pImage->GetScale( 1 ) ) );
                Mix( nHash, Bits( oCut.pImage->GetOffset( 0 ) ) );
                Mix( nHash, Bits( oCut.pImage->GetOffset( 1 ) ) );
                Mix( nHash, (uint64_t)( oCut.pImage->GetRepeat() ? 1 : 0 ) );
            }
        }
        for ( size_t nIndex = 0; nIndex < oGeometry.aoRest.size(); nIndex++ )
            MixVector( nHash, oGeometry.aoRest[ nIndex ] );
        for ( size_t nIndex = 0; nIndex < oGeometry.aoPartMaterials.size(); nIndex++ )
        {
            const ModelFile::SMaterial &oMaterial = oGeometry.aoPartMaterials[ nIndex ];

            if ( oMaterial.nAlphaMode != 0 )
            {
                Mix( nHash, (uint64_t)(int64_t)oMaterial.nAlphaMode );
                Mix( nHash, Bits( oMaterial.nAlphaCutoff ) );
                Mix( nHash, Bits( oMaterial.nBaseAlpha ) );
            }
        }
        return nHash;
    }

    inline BOOL SameVector( const CVector &oA, const CVector &oB )
    {
        CVector &oFirst = const_cast<CVector &>( oA );
        CVector &oSecond = const_cast<CVector &>( oB );

        return ( Bits( oFirst.GetX() ) == Bits( oSecond.GetX() ) && Bits( oFirst.GetY() ) == Bits( oSecond.GetY() ) &&
                 Bits( oFirst.GetZ() ) == Bits( oSecond.GetZ() ) ) ? TRUE : FALSE;
    }

    BOOL SameVectors( const std::vector<CVector> &aoA, const std::vector<CVector> &aoB )
    {
        if ( aoA.size() != aoB.size() )
            return FALSE;
        for ( size_t nIndex = 0; nIndex < aoA.size(); nIndex++ )
        {
            if ( ! SameVector( aoA[ nIndex ], aoB[ nIndex ] ) )
                return FALSE;
        }
        return TRUE;
    }

    BOOL SameInputs( const CMesh::SGeometry &oA, const CMesh::SGeometry &oB )
    {
        if ( oA.pGiven || oB.pGiven )
            return ( oA.pGiven && oB.pGiven && oA.oSubdivision.Same( oB.oSubdivision ) && oA.bCageFlipped == oB.bCageFlipped &&
                     ( oA.pPlan == oB.pPlan || ( oA.pPlan && oB.pPlan && oA.pPlan->Same( *oB.pPlan ) ) ) &&
                     ( oA.pCage == oB.pCage || ( oA.pCage && oB.pCage && oA.pCage->Same( *oB.pCage ) ) ) &&
                     ( oA.pPush == oB.pPush || ( oA.pPush && oB.pPush && oA.pPush->Same( *oB.pPush ) ) ) && SameInputs( *oA.pGiven, *oB.pGiven ) ) ? TRUE : FALSE;
        if ( oA.bSmooth != oB.bSmooth || oA.bDoubleSided != oB.bDoubleSided || oA.anFaces != oB.anFaces ||
             oA.abGivenHasColor != oB.abGivenHasColor || oA.anUVs.size() != oB.anUVs.size() ||
             oA.aoGivenColors.size() != oB.aoGivenColors.size() ||
             oA.oUVMap.nType != oB.oUVMap.nType || oA.oUVMap.nAxis != oB.oUVMap.nAxis ||
             oA.oUVMap.bCenterGiven != oB.oUVMap.bCenterGiven || ! SameVector( oA.oUVMap.oCenter, oB.oUVMap.oCenter ) ||
             Bits( oA.oUVMap.anScale[ 0 ] ) != Bits( oB.oUVMap.anScale[ 0 ] ) ||
             Bits( oA.oUVMap.anScale[ 1 ] ) != Bits( oB.oUVMap.anScale[ 1 ] ) ||
             ! SameVectors( oA.aoVertices, oB.aoVertices ) || ! SameVectors( oA.aoGivenNormals, oB.aoGivenNormals ) ||
             ! SameVectors( oA.aoRest, oB.aoRest ) ||
             oA.anGivenParts != oB.anGivenParts || oA.astrParts != oB.astrParts || oA.apImages != oB.apImages ||
             oA.anGivenFaceImage != oB.anGivenFaceImage || oA.anGivenImageUVs.size() != oB.anGivenImageUVs.size() ||
             oA.aoGivenFactor.size() != oB.aoGivenFactor.size() || oA.aoPartMaterials.size() != oB.aoPartMaterials.size() )
            return FALSE;
        for ( size_t nIndex = 0; nIndex < oA.aoPartMaterials.size(); nIndex++ )
        {
            const ModelFile::SMaterial &oFirst = oA.aoPartMaterials[ nIndex ];
            const ModelFile::SMaterial &oSecond = oB.aoPartMaterials[ nIndex ];

            for ( int nMap = 0; nMap < ModelFile::MAP_COUNT; nMap++ )
            {
                if ( oFirst.anImage[ nMap ] != oSecond.anImage[ nMap ] )
                    return FALSE;
            }
            if ( oFirst.nAlphaMode != oSecond.nAlphaMode || Bits( oFirst.nAlphaCutoff ) != Bits( oSecond.nAlphaCutoff ) ||
                 Bits( oFirst.nBaseAlpha ) != Bits( oSecond.nBaseAlpha ) )
                return FALSE;
        }
        if ( ( oA.pCutout != NULL ) != ( oB.pCutout != NULL ) )
            return FALSE;
        if ( oA.pCutout )
        {
            const CMesh::SCutout &oFirst = *oA.pCutout;
            const CMesh::SCutout &oSecond = *oB.pCutout;
            const CImageTexture  *pFirst = oFirst.pImage.get();
            const CImageTexture  *pSecond = oSecond.pImage.get();

            if ( oFirst.nChannel != oSecond.nChannel || Bits( oFirst.nCutoff ) != Bits( oSecond.nCutoff ) ||
                 ( pFirst != NULL ) != ( pSecond != NULL ) )
                return FALSE;
            if ( pFirst && ( pFirst->GetImage() != pSecond->GetImage() || pFirst->GetRepeat() != pSecond->GetRepeat() ||
                             Bits( pFirst->GetScale( 0 ) ) != Bits( pSecond->GetScale( 0 ) ) ||
                             Bits( pFirst->GetScale( 1 ) ) != Bits( pSecond->GetScale( 1 ) ) ||
                             Bits( pFirst->GetOffset( 0 ) ) != Bits( pSecond->GetOffset( 0 ) ) ||
                             Bits( pFirst->GetOffset( 1 ) ) != Bits( pSecond->GetOffset( 1 ) ) ) )
                return FALSE;
        }
        for ( size_t nIndex = 0; nIndex < oA.anGivenImageUVs.size(); nIndex++ )
        {
            if ( Bits( oA.anGivenImageUVs[ nIndex ] ) != Bits( oB.anGivenImageUVs[ nIndex ] ) )
                return FALSE;
        }
        for ( size_t nIndex = 0; nIndex < oA.aoGivenFactor.size(); nIndex++ )
        {
            CColor &oFirst = const_cast<CColor &>( oA.aoGivenFactor[ nIndex ] );
            CColor &oSecond = const_cast<CColor &>( oB.aoGivenFactor[ nIndex ] );

            if ( Bits( oFirst.GetR() ) != Bits( oSecond.GetR() ) || Bits( oFirst.GetG() ) != Bits( oSecond.GetG() ) ||
                 Bits( oFirst.GetB() ) != Bits( oSecond.GetB() ) )
                return FALSE;
        }
        for ( size_t nIndex = 0; nIndex < oA.anUVs.size(); nIndex++ )
        {
            if ( Bits( oA.anUVs[ nIndex ] ) != Bits( oB.anUVs[ nIndex ] ) )
                return FALSE;
        }
        for ( size_t nIndex = 0; nIndex < oA.aoGivenColors.size(); nIndex++ )
        {
            CColor &oFirst = const_cast<CColor &>( oA.aoGivenColors[ nIndex ] );
            CColor &oSecond = const_cast<CColor &>( oB.aoGivenColors[ nIndex ] );

            if ( Bits( oFirst.GetR() ) != Bits( oSecond.GetR() ) || Bits( oFirst.GetG() ) != Bits( oSecond.GetG() ) ||
                 Bits( oFirst.GetB() ) != Bits( oSecond.GetB() ) )
                return FALSE;
        }
        return TRUE;
    }

        // The geometries alive, by the hash of what they were made from.
        // Entries are weak: a geometry goes when the last mesh using it
        // does. Those being built are listed too (without the lock, so
        // different shapes build at once), and a thread wanting the same
        // shape waits for it, so threads loading copies of a scene at once
        // build each shape once.
    std::mutex                                                          g_oGeometryLock;
    std::condition_variable                                             g_oBuilt;
    std::multimap<uint64_t, std::weak_ptr<const CMesh::SGeometry>>      g_oGeometries;
    std::multimap<uint64_t, const CMesh::SGeometry *>                   g_oBuilding;

    const std::vector<CVector> g_aoNoVertices;
}

void CMesh::SGeometry::RestFrame( int nFace, const CVector aoCorners[ 3 ], FLT anFrame[ 12 ] ) const
{
    const int *pnCorner = &anKept[ (size_t)nFace * 3 ];
    CVector    aoAt[ 3 ] = { aoCorners[ 0 ], aoCorners[ 1 ], aoCorners[ 2 ] };
    CVector    aoWas[ 3 ] = { aoRest[ (size_t)pnCorner[ 0 ] ], aoRest[ (size_t)pnCorner[ 1 ] ], aoRest[ (size_t)pnCorner[ 2 ] ] };

        // Two edges and the normal, bent and at rest.
    auto Axes = []( CVector aoFace[ 3 ], FLT aanAxis[ 3 ][ 3 ] ) -> FLT
    {
        for ( int nEdge = 0; nEdge < 2; nEdge++ )
        {
            aanAxis[ nEdge ][ 0 ] = aoFace[ nEdge + 1 ].GetX() - aoFace[ 0 ].GetX();
            aanAxis[ nEdge ][ 1 ] = aoFace[ nEdge + 1 ].GetY() - aoFace[ 0 ].GetY();
            aanAxis[ nEdge ][ 2 ] = aoFace[ nEdge + 1 ].GetZ() - aoFace[ 0 ].GetZ();
        }

        const FLT *a = aanAxis[ 0 ], *b = aanAxis[ 1 ];
        FLT       *n = aanAxis[ 2 ];

        n[ 0 ] = a[ 1 ] * b[ 2 ] - a[ 2 ] * b[ 1 ];
        n[ 1 ] = a[ 2 ] * b[ 0 ] - a[ 0 ] * b[ 2 ];
        n[ 2 ] = a[ 0 ] * b[ 1 ] - a[ 1 ] * b[ 0 ];

        FLT nLength = sqrt( n[ 0 ] * n[ 0 ] + n[ 1 ] * n[ 1 ] + n[ 2 ] * n[ 2 ] );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            n[ nAxis ] = ( nLength > 0.0 ) ? n[ nAxis ] / nLength : 0.0;
        return nLength;
    };
    FLT aanBent[ 3 ][ 3 ], aanRest[ 3 ][ 3 ];
    FLT nBent = Axes( aoAt, aanBent );
    FLT nRest = Axes( aoWas, aanRest );
        // Off the face, as much as the face itself has grown or shrunk.
    FLT nLift = ( nBent > 0.0 ) ? sqrt( nRest / nBent ) : 0.0;
        // The inverse of the bent axes: each row is the other two's cross
        // over the volume they span, which is nBent.
    const FLT *a = aanBent[ 0 ], *b = aanBent[ 1 ], *n = aanBent[ 2 ];
    FLT        aanInverse[ 3 ][ 3 ] = { { b[ 1 ] * n[ 2 ] - b[ 2 ] * n[ 1 ], b[ 2 ] * n[ 0 ] - b[ 0 ] * n[ 2 ], b[ 0 ] * n[ 1 ] - b[ 1 ] * n[ 0 ] },
                                        { n[ 1 ] * a[ 2 ] - n[ 2 ] * a[ 1 ], n[ 2 ] * a[ 0 ] - n[ 0 ] * a[ 2 ], n[ 0 ] * a[ 1 ] - n[ 1 ] * a[ 0 ] },
                                        { n[ 0 ] * nLift, n[ 1 ] * nLift, n[ 2 ] * nLift } };

    for ( int nEdge = 0; nEdge < 2; nEdge++ )
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            aanInverse[ nEdge ][ nAxis ] = ( nBent > 0.0 ) ? aanInverse[ nEdge ][ nAxis ] / nBent : 0.0;

    FLT anFirst[ 3 ] = { aoWas[ 0 ].GetX(), aoWas[ 0 ].GetY(), aoWas[ 0 ].GetZ() };

    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
            anFrame[ nRow * 4 + nColumn ] = aanRest[ 0 ][ nRow ] * aanInverse[ 0 ][ nColumn ] + aanRest[ 1 ][ nRow ] * aanInverse[ 1 ][ nColumn ] +
                                            aanRest[ 2 ][ nRow ] * aanInverse[ 2 ][ nColumn ];
        anFrame[ nRow * 4 + 3 ] = anFirst[ nRow ];
    }
}

BOOL CMesh::PoseFromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrPoseFields[] = { "animation", "time", "play", "speed", "start", "steps", "next", "morphs", NULL };
    const IASLib::CJsonNode *pPose = oNode.get( "pose" );

    m_oPose = SPose();
    if ( pPose == NULL )
        return TRUE;

    RayJson::CWhere          oWhere( "pose" );
    const IASLib::CJsonNode *pClip = pPose->isObject() ? pPose->get( "animation" ) : NULL;
    auto                     Clip = []( const IASLib::CJsonNode &oClip, std::string &strClip, int &nClip )
    {
        if ( oClip.isTextual() && ! std::string( oClip.textString() ).empty() )
            strClip = oClip.textString();
        else if ( oClip.isNumber() && oClip.doubleValue() >= 0.0 && oClip.doubleValue() < 1e6 && oClip.doubleValue() == floor( oClip.doubleValue() ) )
            nClip = (int)oClip.doubleValue();
        else
            return RayJson::Fail( "animation must be the name of one of the file's animations, or its number, counted from 0" );
        return (BOOL)TRUE;
    };

    if ( ! pPose->isObject() )
        return RayJson::Fail( "must be an object: an \"animation\" and a \"time\" in it, and \"morphs\"" );
    if ( ! RayJson::OnlyFields( *pPose, astrPoseFields ) || ! RayJson::GetNumber( *pPose, "time", m_oPose.nTime, FALSE ) )
        return FALSE;
    if ( pClip && ! Clip( *pClip, m_oPose.strClip, m_oPose.nClip ) )
        return FALSE;
    if ( ! ( m_oPose.nTime >= 0.0 ) )
        return RayJson::Fail( "time must be 0 or more, in seconds" );
    if ( ! pClip && pPose->get( "time" ) )
        return RayJson::Fail( "time is a time in an \"animation\"" );

    std::string strPlay;

    if ( ! RayJson::GetString( *pPose, "play", strPlay, FALSE ) || ! RayJson::GetNumber( *pPose, "speed", m_oPose.nSpeed, FALSE ) ||
         ! RayJson::GetNumber( *pPose, "start", m_oPose.nStart, FALSE ) || ! RayJson::GetInt( *pPose, "steps", m_oPose.nSteps, 1, 1024, FALSE ) )
        return FALSE;
    if ( pPose->get( "play" ) && strPlay != "loop" && strPlay != "once" )
        return RayJson::Fail( "play must be \"loop\" or \"once\"" );
    if ( ! pClip && ! strPlay.empty() )
        return RayJson::Fail( "play plays an \"animation\"" );
    if ( strPlay.empty() && ( pPose->get( "speed" ) || pPose->get( "start" ) || pPose->get( "steps" ) || pPose->get( "next" ) ) )
        return RayJson::Fail( "speed, start, steps and next go with \"play\"" );
    if ( ! std::isfinite( (double)m_oPose.nSpeed ) || ! std::isfinite( (double)m_oPose.nStart ) )
        return RayJson::Fail( "speed and start must be numbers" );
    m_oPose.nPlay = ( strPlay == "loop" ) ? SPose::PLAY_LOOP : ( strPlay == "once" ) ? SPose::PLAY_ONCE : SPose::PLAY_NOT;

    if ( const IASLib::CJsonNode *pNext = pPose->get( "next" ) )
    {
        static const char *const astrNextFields[] = { "animation", "frame", "blend", "time", "play", "speed", NULL };
        RayJson::CWhere          oNextWhere( "next" );

        if ( ! pNext->isArray() )
            return RayJson::Fail( "must be an array: the animations it goes on to, each with its \"frame\"" );
        for ( int nIndex = 0; nIndex < pNext->size(); nIndex++ )
        {
            RayJson::CWhere          oElement( "", nIndex );
            const IASLib::CJsonNode &oNode = *pNext->get( nIndex );
            SPose::SNext             oNext;
            std::string              strNextPlay = "loop";

            if ( ! oNode.isObject() )
                return RayJson::Fail( "must be an object: an \"animation\" and its \"frame\"" );
            if ( ! RayJson::OnlyFields( oNode, astrNextFields ) || ! RayJson::Field( oNode, "animation", TRUE ) ||
                 ! Clip( *oNode.get( "animation" ), oNext.strClip, oNext.nClip ) ||
                 ! RayJson::GetNumber( oNode, "frame", oNext.nFrame, TRUE ) || ! RayJson::GetNumber( oNode, "blend", oNext.nBlend, FALSE ) ||
                 ! RayJson::GetNumber( oNode, "time", oNext.nTime, FALSE ) || ! RayJson::GetNumber( oNode, "speed", oNext.nSpeed, FALSE ) ||
                 ! RayJson::GetString( oNode, "play", strNextPlay, FALSE ) )
                return FALSE;
            if ( strNextPlay != "loop" && strNextPlay != "once" )
                return RayJson::Fail( "play must be \"loop\" or \"once\"" );
            oNext.nPlay = ( strNextPlay == "loop" ) ? SPose::PLAY_LOOP : SPose::PLAY_ONCE;
            if ( ! ( oNext.nBlend >= 0.0 ) || ! std::isfinite( (double)oNext.nBlend ) )
                return RayJson::Fail( "blend must be 0 or more frames" );
            if ( ! ( oNext.nTime >= 0.0 ) )
                return RayJson::Fail( "time must be 0 or more, in seconds" );
            if ( ! std::isfinite( (double)oNext.nSpeed ) || ! std::isfinite( (double)oNext.nFrame ) )
                return RayJson::Fail( "speed and frame must be numbers" );
            if ( ! m_oPose.aoNext.empty() && ! ( oNext.nFrame > m_oPose.aoNext.back().nFrame ) )
                return RayJson::Fail( "the animations go in order of their frames, each after the last" );
            m_oPose.aoNext.push_back( oNext );
        }
    }

    const IASLib::CJsonNode *pMorphs = pPose->get( "morphs" );

    if ( pMorphs && ! pMorphs->isObject() && ! pMorphs->isArray() )
        return RayJson::Fail( "morphs must be weights by the targets' names, or a list of them in the file's order" );
    m_oPose.bMorphsInOrder = ( pMorphs && pMorphs->isArray() ) ? TRUE : FALSE;
    for ( int nMorph = 0; pMorphs && nMorph < pMorphs->size(); nMorph++ )
    {
        const IASLib::CJsonNode *pWeight = pMorphs->get( nMorph );
        std::string              strName;

        if ( ! m_oPose.bMorphsInOrder )
        {
            strName = static_cast<const IASLib::CObjectNode *>( pMorphs )->fieldNameString( nMorph );
            pWeight = pMorphs->get( strName.c_str() );
        }
        if ( pWeight == NULL || ! pWeight->isNumber() )
            return RayJson::Fail( "a morph target's weight must be a number: 0 is off, and 1 all the way on" );
        m_oPose.aoMorphs.push_back( std::make_pair( strName, (FLT)pWeight->doubleValue() ) );
    }
    m_oPose.bGiven = TRUE;
    return TRUE;
}

std::vector<ModelFile::SRig::SMix> CMesh::PoseMix( FLT nFrame, FLT nFps ) const
{
        // The clips were found when the model was read.
    const ModelFile::SRig              &oRig = *m_pModel->pRig;
    std::vector<ModelFile::SRig::SMix>  aoMix;
    auto                                Add = [ & ]( const std::string &strClip, int nClip, int nPlay, double dTime, FLT nSpeed, FLT nStart, double dWeight )
    {
        ModelFile::SRig::SMix   oMix;
        double                  dLength;

        oMix.nClip = strClip.empty() ? nClip : oRig.FindClip( strClip );
        oMix.dWeight = dWeight;
        dLength = ( oMix.nClip >= 0 && oMix.nClip < (int)oRig.aoClips.size() ) ? oRig.aoClips[ (size_t)oMix.nClip ].dLength : 0.0;
            // Until its first frame it stands at its first pose.
        if ( nFrame > nStart && nFps > 0.0 )
            dTime += (double)( nFrame - nStart ) / (double)nFps * (double)nSpeed;
        if ( ! ( dLength > 0.0 ) )
            dTime = 0.0;
        else if ( nPlay == SPose::PLAY_LOOP )
        {
            dTime = fmod( dTime, dLength );
            dTime = ( dTime < 0.0 ) ? dTime + dLength : dTime;
        }
        else
            dTime = (std::min)( (std::max)( dTime, 0.0 ), dLength );
        oMix.dTime = dTime;
            // One that has taken over leaves nothing of those before it.
        if ( dWeight >= 1.0 )
            aoMix.clear();
        aoMix.push_back( oMix );
    };

    Add( m_oPose.strClip, m_oPose.nClip, m_oPose.nPlay, (double)m_oPose.nTime, m_oPose.nSpeed, m_oPose.nStart, 1.0 );
    for ( const SPose::SNext &oNext : m_oPose.aoNext )
    {
        double t = ( oNext.nBlend > 0.0 ) ? (double)( ( nFrame - oNext.nFrame ) / oNext.nBlend ) : ( nFrame >= oNext.nFrame ) ? 1.0 : 0.0;

        if ( ! ( t > 0.0 ) )
            continue;
        t = (std::min)( t, 1.0 );
            // Slowly at first and at the end.
        Add( oNext.strClip, oNext.nClip, oNext.nPlay, (double)oNext.nTime, oNext.nSpeed, oNext.nFrame, t * t * ( 3.0 - ( 2.0 * t ) ) );
    }
    return aoMix;
}

void CMesh::PoseSteps( FLT nFrame, FLT nFps, FLT nShutter, std::vector<ModelFile::SRig::SMix> &aoAt,
                       std::vector< std::vector<ModelFile::SRig::SMix> > &aaoBlurAt ) const
{
    BOOL bStill = TRUE;

    aoAt = PoseMix( nFrame, nFps );
    aaoBlurAt.clear();

        // Each step stands for the middle of its share of the shutter's
        // time, as a moving object's copies do.
    for ( int nStep = 0; nShutter > 0.0 && nStep < m_oPose.nSteps; nStep++ )
    {
        aaoBlurAt.push_back( PoseMix( nFrame + ( nShutter * ( ( (FLT)nStep + 0.5 ) / (FLT)m_oPose.nSteps ) ), nFps ) );
        bStill = ( bStill && aaoBlurAt.back() == aoAt ) ? TRUE : FALSE;
    }
    if ( bStill )
        aaoBlurAt.clear();
}

BOOL CMesh::PoseAt( FLT nFrame, FLT nFps, FLT nShutter, BOOL &bChanged, std::string &strError )
{
    bChanged = FALSE;
    if ( ! PosePlays() || ! m_pModel || ! m_pModel->pRig )
        return TRUE;

    typedef std::vector<ModelFile::SRig::SMix> CMix;

    CMix                aoAt;
    std::vector<CMix>   aaoBlurAt;

    PoseSteps( nFrame, nFps, nShutter, aoAt, aaoBlurAt );
    if ( aoAt == m_aoPosedAt && aaoBlurAt == m_aaoBlurAt )
        return TRUE;
    bChanged = TRUE;
    m_apBlur.clear();
    m_aanBlurAreas.clear();
    m_aaoBlurAt = aaoBlurAt;

    std::vector< std::shared_ptr<const SGeometry> > apBlur;

    for ( const CMix &aoStep : aaoBlurAt )
    {
        m_aoPosedAt = aoStep;
        if ( ! PlaceModel( strError, FALSE ) )
            return FALSE;
        apBlur.push_back( m_pGeometry );
    }
    m_aoPosedAt = aoAt;
    if ( ! PlaceModel( strError ) )
        return FALSE;
    m_apBlur = apBlur;
    return TRUE;
}

BOOL CMesh::GetPivotBounds( CVector &oMinimum, CVector &oMaximum )
{
    const CMesh *pSource = m_pFaceSource ? m_pFaceSource : this;

    if ( ! pSource->PosePlays() || ! m_pGeometry )
        return GetBounds( oMinimum, oMaximum );
    oMinimum = pSource->m_oRestMinimum;
    oMaximum = pSource->m_oRestMaximum;
    BoxOf( oMinimum, oMaximum, [ this ]( const CVector &oPoint ) { return PlacePoint( oPoint ); } );
    return TRUE;
}

int CMesh::BlurStep( void ) const
{
    int nSteps = (int)m_apBlur.size();
    int nStep = (int)floor( (double)RayMotion::Time() * (double)nSteps );

    return ( nStep < 0 ) ? 0 : ( nStep >= nSteps ) ? nSteps - 1 : nStep;
}

namespace
{
    thread_local CMesh::CPlaying *t_pPlaying = NULL;
}

CMesh::CPlaying::CPlaying( void ) : m_pOuter( t_pPlaying )
{
    t_pPlaying = this;
}

CMesh::CPlaying::~CPlaying( void )
{
    t_pPlaying = m_pOuter;
}

void CMesh::CPlaying::Read( const CMesh *pMesh )
{
    if ( t_pPlaying )
        t_pPlaying->m_apMeshes.push_back( pMesh );
}

void CMesh::CPlaying::Gone( const CMesh *pMesh )
{
    for ( CPlaying *pPlaying = t_pPlaying; pPlaying; pPlaying = pPlaying->m_pOuter )
        pPlaying->m_apMeshes.erase( std::remove( pPlaying->m_apMeshes.begin(), pPlaying->m_apMeshes.end(), pMesh ), pPlaying->m_apMeshes.end() );
}

void CMesh::PoseToJson( IASLib::CObjectNode &oNode ) const
{
    if ( ! m_oPose.bGiven )
        return;

    IASLib::CObjectNode *pPose = oNode.putObject( "pose" );

    if ( ! m_oPose.strClip.empty() )
        pPose->put( "animation", m_oPose.strClip.c_str() );
    else if ( m_oPose.nClip >= 0 )
        pPose->put( "animation", m_oPose.nClip );
    if ( ! m_oPose.strClip.empty() || m_oPose.nClip >= 0 )
        RayJson::PutNumber( *pPose, "time", m_oPose.nTime );
    if ( m_oPose.nPlay != SPose::PLAY_NOT )
    {
        pPose->put( "play", ( m_oPose.nPlay == SPose::PLAY_LOOP ) ? "loop" : "once" );
        if ( m_oPose.nSpeed != 1.0 )
            RayJson::PutNumber( *pPose, "speed", m_oPose.nSpeed );
        if ( m_oPose.nStart != 0.0 )
            RayJson::PutNumber( *pPose, "start", m_oPose.nStart );
        if ( m_oPose.nSteps != 16 )
            pPose->put( "steps", m_oPose.nSteps );
        if ( ! m_oPose.aoNext.empty() )
        {
            IASLib::CArrayNode *pNext = pPose->putArray( "next" );

            for ( const SPose::SNext &oNext : m_oPose.aoNext )
            {
                IASLib::CObjectNode *pOne = pNext->addObject();

                if ( ! oNext.strClip.empty() )
                    pOne->put( "animation", oNext.strClip.c_str() );
                else
                    pOne->put( "animation", oNext.nClip );
                RayJson::PutNumber( *pOne, "frame", oNext.nFrame );
                if ( oNext.nBlend != 8.0 )
                    RayJson::PutNumber( *pOne, "blend", oNext.nBlend );
                if ( oNext.nTime != 0.0 )
                    RayJson::PutNumber( *pOne, "time", oNext.nTime );
                if ( oNext.nPlay != SPose::PLAY_LOOP )
                    pOne->put( "play", "once" );
                if ( oNext.nSpeed != 1.0 )
                    RayJson::PutNumber( *pOne, "speed", oNext.nSpeed );
            }
        }
    }
    if ( m_oPose.aoMorphs.empty() )
        return;
    if ( m_oPose.bMorphsInOrder )
    {
        IASLib::CArrayNode *pMorphs = pPose->putArray( "morphs" );

        for ( const auto &oMorph : m_oPose.aoMorphs )
            pMorphs->add( (double)oMorph.second );
    }
    else
    {
        IASLib::CObjectNode *pMorphs = pPose->putObject( "morphs" );

        for ( const auto &oMorph : m_oPose.aoMorphs )
            RayJson::PutNumber( *pMorphs, oMorph.first.c_str(), oMorph.second );
    }
}

CMesh::CMesh( void ) :
    m_bAtRest( FALSE ),
    m_oScale( 1.0, 1.0, 1.0 ),
    m_nFitSize( 0.0 ),
    m_nCreaseAngle( 0.0 ),
    m_bNodeWorld( FALSE ),
    m_bSubdivided( FALSE ),
    m_bJoinTriangles( TRUE ),
    m_bSmoothGiven( FALSE ),
    m_bModelMaterials( FALSE ),
    m_bOuter( FALSE ),
    m_nOuterScale( 1.0 ),
    m_oOuterRotation( 0.0, 0.0, 0.0 ),
    m_oOuterTranslation( 0.0, 0.0, 0.0 ),
    m_oRotation( 0.0, 0.0, 0.0 ),
    m_nAlign( ALIGN_NONE ),
    m_oTranslation( 0.0, 0.0, 0.0 ),
    m_bDoubleSided( FALSE ),
    m_bSmooth( FALSE ),
    m_bCavityTexture( FALSE ),
    m_pFaceSource( NULL ),
    m_bOwnMaterials( TRUE )
{
    m_oUVMap.nType = UVMAP_NONE;
    m_oUVMap.nAxis = 1;
    m_oUVMap.bCenterGiven = FALSE;
    m_oUVMap.anScale[ 0 ] = m_oUVMap.anScale[ 1 ] = 1.0;
    m_oMaterials.Add( new CDiffuseMaterial, 1.0 );
    m_oColor.Set( 0.5, 0.5, 0.5 );
}

CMesh::~CMesh( void )
{
    if ( PosePlays() )
        CPlaying::Gone( this );
}

int CMesh::SharedGeometries( void )
{
    std::lock_guard<std::mutex> oLock( g_oGeometryLock );
    int                         nCount = 0;

    for ( auto itEntry = g_oGeometries.begin(); itEntry != g_oGeometries.end(); ++itEntry )
    {
        if ( ! itEntry->second.expired() )
            nCount++;
    }
    return nCount;
}

const std::vector<CVector> &CMesh::GetVertices( void ) const
{
    return m_pGeometry ? m_pGeometry->aoVertices : g_aoNoVertices;
}

CTriangle *CMesh::MakeFace( int nFace )
{
    std::shared_ptr<const CBumpMap> pBump;
    CMaterialList                  *pMaterials = FaceMaterials( nFace, pBump );
    CMeshFace                      *pFace = new CMeshFace( this, nFace, *Now(), pMaterials, m_pPlace.get() );

    pFace->SetBump( pBump );
    if ( m_pTextureFrame )
        pFace->SetTextureFrame( m_pTextureFrame );
    return pFace;
}

BOOL CMesh::FaceColor( int nFace, CColor &oColor )
{
    std::unique_ptr<CTriangle>  pFace( MakeFace( nFace ) );
    CVector                     oAny;

    return pFace->SurfaceColor( oAny, oColor );
}

BOOL CMesh::FaceCoordsAt( int nFace, CVector oPoint, FLT &nU, FLT &nV )
{
    std::unique_ptr<CTriangle> pFace( MakeFace( nFace ) );

    return pFace->SurfaceCoords( oPoint, nU, nV );
}

CVector CMesh::FaceNormalAt( int nFace, CVector oPoint )
{
    std::unique_ptr<CTriangle> pFace( MakeFace( nFace ) );

    return pFace->NormalAt( oPoint );
}

BOOL CMesh::FaceHasBump( int nFace )
{
    std::unique_ptr<CTriangle> pFace( MakeFace( nFace ) );

    return pFace->GetBump() ? TRUE : FALSE;
}

CObjects *CMesh::HitPart( CRay &oRay, BOOL &bFlip, int &nFace )
{
    const SRayHit *pHit = oRay.HitOf( this );

    bFlip = FALSE;
    nFace = ( pHit && m_pGeometry ) ? pHit->nIndex : -1;
    return this;
}

std::unique_ptr<CObjects> CMesh::MakePart( int nFace )
{
    if ( ! m_pGeometry || nFace < 0 || nFace >= Now()->FaceCount() )
        return std::unique_ptr<CObjects>();
    return std::unique_ptr<CObjects>( MakeFace( nFace ) );
}

BOOL CMesh::SetGeometry( const std::vector<CVector> &aoVertices, const std::vector<int> &anFaces, BOOL bSmooth, BOOL bDoubleSided,
                         const std::vector<CVector> &aoNormals, const std::vector<FLT> &anUVs,
                         const std::vector<CColor> &aoFaceColors, const std::vector<unsigned char> &abHasColor,
                         const ModelFile::SModel *pModel, const std::vector<CVector> &aoRest,
                         const std::shared_ptr<const RaySubdivision::SCage> &pCage, BOOL bCageFlipped )
{
    if ( ! aoRest.empty() && aoRest.size() != aoVertices.size() )
        return FALSE;
    if ( ! aoNormals.empty() && aoNormals.size() != aoVertices.size() )
        return FALSE;
    if ( ! anUVs.empty() && anUVs.size() != aoVertices.size() * 2 )
        return FALSE;
    if ( ! aoFaceColors.empty() && ( aoFaceColors.size() != anFaces.size() / 3 || abHasColor.size() != aoFaceColors.size() ) )
        return FALSE;

    for ( size_t nIndex = 0; nIndex < anFaces.size(); nIndex++ )
    {
        if ( anFaces[ nIndex ] < 0 || anFaces[ nIndex ] >= (int)aoVertices.size() )
            return FALSE;
    }

    std::shared_ptr<SGeometry> pGeometry = std::make_shared<SGeometry>();

    pGeometry->aoVertices = aoVertices;
    pGeometry->anFaces = anFaces;
    pGeometry->aoGivenNormals = aoNormals;
    pGeometry->anUVs = anUVs;
    pGeometry->aoGivenColors = aoFaceColors;
    pGeometry->abGivenHasColor = abHasColor;
    pGeometry->bSmooth = bSmooth;
    pGeometry->bDoubleSided = bDoubleSided;
    pGeometry->oUVMap = m_oUVMap;
    pGeometry->pCutout = m_pCutout;
    pGeometry->aoRest = aoRest;
    if ( pModel )
    {
        size_t nFaces = anFaces.size() / 3;

        if ( pModel->anFacePart.size() == nFaces && ! pModel->astrParts.empty() )
        {
            pGeometry->anGivenParts = pModel->anFacePart;
            pGeometry->astrParts = pModel->astrParts;
            if ( pModel->aoPartMaterials.size() == pModel->astrParts.size() )
                pGeometry->aoPartMaterials = pModel->aoPartMaterials;
        }
        if ( pModel->anFaceImage.size() == nFaces && pModel->aoFaceFactor.size() == nFaces &&
             pModel->anFaceImageUVs.size() == nFaces * 6 && ! pModel->apImages.empty() )
        {
            pGeometry->apImages = pModel->apImages;
            pGeometry->anGivenFaceImage = pModel->anFaceImage;
            pGeometry->aoGivenFactor = pModel->aoFaceFactor;
            pGeometry->anGivenImageUVs = pModel->anFaceImageUVs;
        }
    }

    if ( pCage && m_bSubdivided )
    {
        if ( pCage->anPoint.size() != aoVertices.size() )
            return FALSE;
        pGeometry->pCage = pCage;
        pGeometry->oSubdivision = m_oSubdivision;
        if ( HasSize() && m_pPlan && m_pPlan->aabCut[ 0 ].size() == pCage->anCounts.size() )
            pGeometry->pPlan = m_pPlan;
        pGeometry->bCageFlipped = bCageFlipped;
    }
    if ( m_pDisplacement && ! anFaces.empty() )
    {
        std::shared_ptr<SGeometry::SPush> pPush = std::make_shared<SGeometry::SPush>();

        pPush->pBy = m_pDisplacement;
        pPush->nScale = m_bOuter ? m_nOuterScale : 1.0;
        pPush->nCrease = ( m_nCreaseAngle > 0.0 ) ? m_nCreaseAngle :
                         ( m_bSubdivided && m_oSubdivision.nCreaseAngle > 0.0 ) ? m_oSubdivision.nCreaseAngle :
                         ( bSmooth && m_bSmoothGiven ) ? 180.0 : CDisplacement::DEFAULT_CREASE;
        if ( aoRest.empty() )
            pPush->pFrame = m_pTextureFrame;
        pGeometry->pPush = pPush;
    }
    if ( pGeometry->pCage || pGeometry->pPush )
        pGeometry->pGiven = std::make_shared<const SGeometry>( *pGeometry );

    m_bSmooth = bSmooth;
    m_bDoubleSided = bDoubleSided;
    m_anAreaSum.clear();
    m_pGeometry.reset();
    m_pGeometry = Shared( pGeometry );
    return TRUE;
}

std::shared_ptr<const CMesh::SGeometry> CMesh::Shared( const std::shared_ptr<SGeometry> &pGeometry )
{
    uint64_t                        nHash = HashInputs( *pGeometry );
    std::unique_lock<std::mutex>    oLock( g_oGeometryLock );

        // Built already, or being built by another thread (which this one
        // waits for), from the same inputs: share it.
    for ( ;; )
    {
        for ( auto itEntry = g_oGeometries.lower_bound( nHash ); itEntry != g_oGeometries.end() && itEntry->first == nHash; ++itEntry )
        {
            std::shared_ptr<const SGeometry> pShared = itEntry->second.lock();

            if ( pShared && SameInputs( *pShared, *pGeometry ) )
                return pShared;
        }

        BOOL bBuilding = FALSE;

        for ( auto itEntry = g_oBuilding.lower_bound( nHash ); ! bBuilding && itEntry != g_oBuilding.end() && itEntry->first == nHash; ++itEntry )
            bBuilding = SameInputs( *itEntry->second, *pGeometry );
        if ( ! bBuilding )
            break;
        g_oBuilt.wait( oLock );
    }

        // Not built yet: build it, without the lock (other meshes build at
        // the same time), then keep it, and forget any that have gone.
    auto itBuilding = g_oBuilding.insert( std::make_pair( nHash, pGeometry.get() ) );

    oLock.unlock();
    Build( *pGeometry );
    oLock.lock();
    g_oBuilding.erase( itBuilding );
    for ( auto itEntry = g_oGeometries.begin(); itEntry != g_oGeometries.end(); )
    {
        if ( itEntry->second.expired() )
            itEntry = g_oGeometries.erase( itEntry );
        else
            ++itEntry;
    }
    g_oGeometries.insert( std::make_pair( nHash, std::weak_ptr<const SGeometry>( pGeometry ) ) );
    g_oBuilt.notify_all();
    return pGeometry;
}

BOOL CMesh::FitDetail( const std::vector<SSeen> &aoSeen, FLT nFps, BOOL &bChanged, std::string &strError )
{
    std::vector<FLT> anSeen;

    bChanged = FALSE;
    if ( ! HasSize() || ! m_pGeometry || ! m_pGeometry->pCage )
        return TRUE;
    anSeen.push_back( nFps );
    for ( const SSeen &oSeen : aoSeen )
    {
        CVector oAt( oSeen.oEye.oAt ), oForward( oSeen.oEye.oForward );

        anSeen.insert( anSeen.end(), { oSeen.nFrame, oAt.GetX(), oAt.GetY(), oAt.GetZ(), oForward.GetX(), oForward.GetY(), oForward.GetZ(),
                                       oSeen.oEye.nView, oSeen.oEye.nPixel } );
    }
    if ( m_pPlan && anSeen == m_anSeen )
        return TRUE;

    const SGeometry            &oGiven = m_pGeometry->Given();
    std::vector<CVector>        aoVertices( oGiven.aoVertices );
    RaySubdivision::SDetail     oDetail;
    RaySubdivision::SShape      oShape;

    std::shared_ptr<RaySubdivision::SPlan> pPlan = std::make_shared<RaySubdivision::SPlan>();

    oDetail.nSize = m_oSubdivision.nSize;
    if ( PosePlays() && m_pModel && m_pModel->pRig && ! aoSeen.empty() )
    {
            // A character is cut as its first pose is, all of it as finely
            // as the camera's nearest to any of it in the film asks: where
            // its box is in each of up to so many poses.
        const size_t            MOST_POSES = 240;
        const size_t            nStep = ( aoSeen.size() + MOST_POSES - 1 ) / MOST_POSES;
        const std::vector<int>  anFrom( GivenFrom() );
        const int               nPoses = (int)( ( aoSeen.size() + nStep - 1 ) / nStep );
        std::vector<CVector>    aoPlaced;
        FLT                     nLeast = 1e300;

        for ( int nPose = 0; nPose < nPoses; nPose++ )
        {
            const SSeen &oSeen = aoSeen[ (size_t)nPose * nStep ];
            CVector      oEye( oSeen.oEye.oAt );
            FLT          anEye[ 3 ] = { oEye.GetX(), oEye.GetY(), oEye.GetZ() };
            FLT          anLow[ 3 ] = { 1e300, 1e300, 1e300 }, anHigh[ 3 ] = { -1e300, -1e300, -1e300 };
            FLT          nSquare = 0.0;

            if ( nPose == 0 || aoSeen[ (size_t)nPose * nStep ].nFrame != aoSeen[ (size_t)( nPose - 1 ) * nStep ].nFrame )
            {
                if ( ! PlaceVertices( PoseMix( oSeen.nFrame, nFps ), aoPlaced, strError ) )
                    return FALSE;
                for ( size_t n = 0; nPose == 0 && n < anFrom.size(); n++ )
                    aoVertices[ n ] = aoPlaced[ (size_t)anFrom[ n ] ];
            }
            for ( CVector &oAt : aoPlaced )
            {
                FLT anAt[ 3 ] = { oAt.GetX(), oAt.GetY(), oAt.GetZ() };

                for ( int c = 0; c < 3; c++ )
                {
                    anLow[ c ] = (std::min)( anLow[ c ], anAt[ c ] );
                    anHigh[ c ] = (std::max)( anHigh[ c ], anAt[ c ] );
                }
            }
            for ( int c = 0; c < 3; c++ )
            {
                FLT nOff = (std::max)( (std::max)( anLow[ c ] - anEye[ c ], anEye[ c ] - anHigh[ c ] ), (FLT)0.0 );

                nSquare += nOff * nOff;
            }
            nLeast = (std::min)( nLeast, (FLT)SQRT( nSquare ) * oSeen.oEye.nPixel );
        }
        oDetail.nPixel = (std::max)( nLeast, (FLT)1e-12 );
    }
    else
    {
        for ( const SSeen &oSeen : aoSeen )
            oDetail.aoEyes.push_back( oSeen.oEye );
    }
    CutShape( oGiven, aoVertices, oShape );
    if ( ! RaySubdivision::Plan( oShape, *oGiven.pCage, m_oSubdivision.nLevels, oDetail, *pPlan ) )
    {
        strError = "would be cut into more than " + std::to_string( (long long)( RaySubdivision::MOST_TRIANGLES / 1e6 ) ) +
                   " million triangles, as near as the camera comes: give the subdivision a larger \"size\", or fewer \"levels\"";
        return FALSE;
    }
    m_anSeen.swap( anSeen );
    if ( m_pPlan && m_pPlan->Same( *pPlan ) )
        return TRUE;
    m_pPlan = pPlan;
    bChanged = TRUE;

    auto Again = [ this ]( const std::shared_ptr<const SGeometry> &pOld )
    {
        std::shared_ptr<SGeometry> pNew = std::make_shared<SGeometry>( pOld->Given() );

        pNew->pPlan = m_pPlan;
        pNew->pGiven = std::make_shared<const SGeometry>( *pNew );
        return Shared( pNew );
    };

    for ( std::shared_ptr<const SGeometry> &pStep : m_apBlur )
        pStep = Again( pStep );
    m_pGeometry = Again( m_pGeometry );
    m_anAreaSum.clear();
    m_aanBlurAreas.clear();
    return TRUE;
}

void CMesh::BuildCavity( SGeometry &oGeometry )
{
        // How hollow the surface is at each vertex, for the cavity texture.
    size_t                     nVertices = oGeometry.aoVertices.size();
    const std::vector<int>    &anKept = oGeometry.anKept;

    oGeometry.anVertexCavity.clear();
    if ( nVertices == 0 || anKept.empty() )
        return;

    std::vector<CVector> aoNormals;
    FLT                  nSize, nEdge;

    ShapeBasics( oGeometry, aoNormals, nSize, nEdge );

    if ( nSize <= 0.0 )
        return;

        // How hollow: how far the vertices a vertex shares a face with stand
        // out along its normal (its curvature, 2 d.n over |d| squared for
        // each), in units of a hundredth of the model's size, so a groove
        // reads the same however finely it was scanned; then smoothed over
        // the faces a few times, so a scan's noise doesn't read as grooves.
        // Outward bends count as 0.
    std::vector<double> adSum( nVertices, 0.0 );
    std::vector<int>    anCount( nVertices, 0 );

    for ( size_t nFace = 0; nFace + 2 < anKept.size(); nFace += 3 )
    {
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            size_t  nAt = (size_t)anKept[ nFace + (size_t)nCorner ];
            CVector oAt = oGeometry.aoVertices[ nAt ];
            CVector oNormal = aoNormals[ nAt ];

            for ( int nOther = 1; nOther < 3; nOther++ )
            {
                CVector oOther = oGeometry.aoVertices[ (size_t)anKept[ nFace + (size_t)( ( nCorner + nOther ) % 3 ) ] ];
                CVector oTo = oOther - oAt;
                FLT     nLength2 = oTo.Dot( oTo );

                if ( nLength2 <= 0.0 )
                    continue;
                adSum[ nAt ] += 2.0 * oTo.Dot( oNormal ) / nLength2;
                anCount[ nAt ]++;
            }
        }
    }

    std::vector<double> adValue( nVertices, 0.0 );

    for ( size_t nIndex = 0; nIndex < nVertices; nIndex++ )
        adValue[ nIndex ] = anCount[ nIndex ] ? (std::max)( 0.0, adSum[ nIndex ] / anCount[ nIndex ] * nSize ) : 0.0;

    for ( int nPass = 0; nPass < 4; nPass++ )
    {
        std::fill( adSum.begin(), adSum.end(), 0.0 );
        std::fill( anCount.begin(), anCount.end(), 0 );
        for ( size_t nFace = 0; nFace + 2 < anKept.size(); nFace += 3 )
        {
            size_t anAt[ 3 ] = { (size_t)anKept[ nFace ], (size_t)anKept[ nFace + 1 ], (size_t)anKept[ nFace + 2 ] };
            double dMean = ( adValue[ anAt[ 0 ] ] + adValue[ anAt[ 1 ] ] + adValue[ anAt[ 2 ] ] ) / 3.0;

            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                adSum[ anAt[ nCorner ] ] += dMean;
                anCount[ anAt[ nCorner ] ]++;
            }
        }
        for ( size_t nIndex = 0; nIndex < nVertices; nIndex++ )
        {
            if ( anCount[ nIndex ] )
                adValue[ nIndex ] = 0.5 * adValue[ nIndex ] + 0.5 * adSum[ nIndex ] / anCount[ nIndex ];
        }
    }
    oGeometry.anVertexCavity.resize( nVertices );
    for ( size_t nIndex = 0; nIndex < nVertices; nIndex++ )
        oGeometry.anVertexCavity[ nIndex ] = (float)adValue[ nIndex ];
}

void CMesh::ShapeBasics( const SGeometry &oGeometry, std::vector<CVector> &aoNormals, FLT &nSize, FLT &nEdge )
{
        // Each vertex's normal (the sum of its faces' normals), a hundredth
        // of the model's size (its bounding box's diagonal), and its faces'
        // mean edge.
    size_t                  nVertices = oGeometry.aoVertices.size();
    const std::vector<int> &anKept = oGeometry.anKept;
    double                  dEdges = 0.0;
    size_t                  nEdges = 0;

    aoNormals.assign( nVertices, CVector( 0.0, 0.0, 0.0 ) );
    nSize = nEdge = 0.0;
    if ( nVertices == 0 )
        return;
    for ( size_t nFace = 0; nFace + 2 < anKept.size(); nFace += 3 )
    {
        CVector oNormal = oGeometry.aoFaceNormals[ nFace / 3 ];

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            CVector &oSum = aoNormals[ (size_t)anKept[ nFace + (size_t)nCorner ] ];
            CVector  oFrom = oGeometry.aoVertices[ (size_t)anKept[ nFace + (size_t)nCorner ] ];
            CVector  oTo = oGeometry.aoVertices[ (size_t)anKept[ nFace + (size_t)( ( nCorner + 1 ) % 3 ) ] ];

            oSum = oSum + oNormal;
            dEdges += ( oTo - oFrom ).Magnitude();
            nEdges++;
        }
    }
    for ( size_t nIndex = 0; nIndex < nVertices; nIndex++ )
        aoNormals[ nIndex ].Normalize();

    CVector oLow = oGeometry.aoVertices[ 0 ], oHigh = oGeometry.aoVertices[ 0 ];

    for ( size_t nIndex = 1; nIndex < nVertices; nIndex++ )
    {
        CVector oVertex = oGeometry.aoVertices[ nIndex ];

        oLow.Set( (std::min)( oLow.GetX(), oVertex.GetX() ), (std::min)( oLow.GetY(), oVertex.GetY() ), (std::min)( oLow.GetZ(), oVertex.GetZ() ) );
        oHigh.Set( (std::max)( oHigh.GetX(), oVertex.GetX() ), (std::max)( oHigh.GetY(), oVertex.GetY() ), (std::max)( oHigh.GetZ(), oVertex.GetZ() ) );
    }
    nSize = ( oHigh - oLow ).Magnitude() / 100.0;
    nEdge = nEdges ? (FLT)( dEdges / nEdges ) : 0.0;
}

void CMesh::BuildBroad( SGeometry &oGeometry, SBroad &oBroad )
{
        // The surface's broad shape, for the cavity texture's facing and
        // height modes: its vertices and normals smoothed over the faces
        // until they reach oBroad.nDistance hundredths of the model's size
        // (each pass spreads them about an edge, so as many passes as the
        // square of that reach in edges, 1 to 400). A vertex takes in only
        // the faces whose normals are within oBroad.nCorner degrees of its
        // own, so the average stops at a sharp corner instead of going
        // around it. Then how far each vertex's normal turns from its broad
        // one (degrees), and how far it lies below its broad surface along
        // that normal (hundredths of the model's size).
    size_t                  nVertices = oGeometry.aoVertices.size();
    const std::vector<int> &anKept = oGeometry.anKept;
    std::vector<CVector>    aoNormals;
    FLT                     nSize, nEdge;

    oBroad.anBend.clear();
    oBroad.anDepth.clear();
    ShapeBasics( oGeometry, aoNormals, nSize, nEdge );
    if ( nSize <= 0.0 || nEdge <= 0.0 || anKept.empty() )
        return;

    double dReach = oBroad.nDistance * nSize / nEdge;
    int    nPasses = (int)(std::min)( 400.0, (std::max)( 1.0, floor( dReach * dReach + 0.5 ) ) );
    double dCorner = cos( (std::min)( 180.0, (std::max)( 0.0, (double)oBroad.nCorner ) ) * s_dPi / 180.0 );
    BOOL   bAll = ( oBroad.nCorner >= 180.0 ) ? TRUE : FALSE;

        // Which faces each vertex takes in (all of them, unless a corner
        // stops it), as a mask over its faces in order.
    std::vector<unsigned char> abTakes( anKept.size(), 1 );

    if ( ! bAll )
    {
        for ( size_t nAt = 0; nAt < anKept.size(); nAt++ )
        {
            CVector oFace = oGeometry.aoFaceNormals[ nAt / 3 ];

            abTakes[ nAt ] = ( oFace.Dot( aoNormals[ (size_t)anKept[ nAt ] ] ) >= dCorner ) ? 1 : 0;
        }
    }

    std::vector<CVector> aoBroad( aoNormals ), aoSums( nVertices );
    std::vector<CVector> aoLevel( oGeometry.aoVertices ), aoLevelSums( nVertices );
    std::vector<int>     anCount( nVertices );

    for ( int nPass = 0; nPass < nPasses; nPass++ )
    {
        std::fill( aoLevelSums.begin(), aoLevelSums.end(), CVector( 0.0, 0.0, 0.0 ) );
        std::fill( aoSums.begin(), aoSums.end(), CVector( 0.0, 0.0, 0.0 ) );
        std::fill( anCount.begin(), anCount.end(), 0 );
        for ( size_t nFace = 0; nFace + 2 < anKept.size(); nFace += 3 )
        {
            size_t  anAt[ 3 ] = { (size_t)anKept[ nFace ], (size_t)anKept[ nFace + 1 ], (size_t)anKept[ nFace + 2 ] };
            CVector oCentroid = aoLevel[ anAt[ 0 ] ] + aoLevel[ anAt[ 1 ] ];
            CVector oMean = aoBroad[ anAt[ 0 ] ] + aoBroad[ anAt[ 1 ] ];

            oCentroid = oCentroid + aoLevel[ anAt[ 2 ] ];
            oMean = oMean + aoBroad[ anAt[ 2 ] ];
            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                if ( ! abTakes[ nFace + (size_t)nCorner ] )
                    continue;

                CVector &oLevelSum = aoLevelSums[ anAt[ nCorner ] ];
                CVector &oSum = aoSums[ anAt[ nCorner ] ];

                oLevelSum = oLevelSum + oCentroid;
                oSum = oSum + oMean;
                anCount[ anAt[ nCorner ] ]++;
            }
        }
        for ( size_t nIndex = 0; nIndex < nVertices; nIndex++ )
        {
            if ( ! anCount[ nIndex ] )
                continue;
            aoLevel[ nIndex ] = aoLevelSums[ nIndex ] * ( 1.0 / ( 3.0 * anCount[ nIndex ] ) );
            if ( aoSums[ nIndex ].Magnitude() > 0.0 )
            {
                aoBroad[ nIndex ] = aoSums[ nIndex ];
                aoBroad[ nIndex ].Normalize();
            }
        }
    }
    oBroad.anBend.resize( nVertices );
    oBroad.anDepth.resize( nVertices );
    for ( size_t nIndex = 0; nIndex < nVertices; nIndex++ )
    {
        FLT     nCos = aoNormals[ nIndex ].Dot( aoBroad[ nIndex ] );
        CVector oVertex = oGeometry.aoVertices[ nIndex ];
        CVector oDown = aoLevel[ nIndex ] - oVertex;

        oBroad.anBend[ nIndex ] = (float)( acos( (std::max)( -1.0, (std::min)( 1.0, nCos ) ) ) * 180.0 / s_dPi );
        oBroad.anDepth[ nIndex ] = (float)( oDown.Dot( aoBroad[ nIndex ] ) / nSize );
    }
}

void CMesh::CutShape( const SGeometry &oGiven, const std::vector<CVector> &aoVertices, RaySubdivision::SShape &oShape )
{
    oShape.paoVertices = &aoVertices;
    oShape.panFaces = &oGiven.anFaces;
    oShape.paoNormals = oGiven.aoGivenNormals.empty() ? NULL : &oGiven.aoGivenNormals;
    oShape.paoRest = oGiven.aoRest.empty() ? NULL : &oGiven.aoRest;
    oShape.panUVs = oGiven.anUVs.empty() ? NULL : &oGiven.anUVs;
    oShape.panImageUVs = oGiven.anGivenImageUVs.empty() ? NULL : &oGiven.anGivenImageUVs;
    oShape.bFlipped = oGiven.bCageFlipped;
}

void CMesh::Cut( const SGeometry &oGiven, const std::vector<CVector> &aoVertices, RaySubdivision::SRefined &oRefined )
{
    RaySubdivision::SShape      oShape;
    RaySubdivision::SSettings   oSettings( oGiven.oSubdivision );

    CutShape( oGiven, aoVertices, oShape );
    if ( oGiven.pPlan )
    {
        RaySubdivision::Refine( oShape, *oGiven.pCage, oSettings, *oGiven.pPlan, oRefined );
        return;
    }
    if ( oSettings.nSize > 0.0 )
        oSettings.nLevels = 1;      // until the scene says how it is seen
    RaySubdivision::Refine( oShape, *oGiven.pCage, oSettings, oRefined );
}

BOOL CMesh::SGeometry::SPush::Same( const SPush &oOther ) const
{
    if ( ! ( pBy == oOther.pBy || pBy->Same( *oOther.pBy ) ) || nScale != oOther.nScale || nCrease != oOther.nCrease ||
         ( pFrame ? TRUE : FALSE ) != ( oOther.pFrame ? TRUE : FALSE ) )
        return FALSE;
    for ( int nAt = 0; pFrame && nAt < 12; nAt++ )
    {
        if ( pFrame->anMatrix[ nAt ] != oOther.pFrame->anMatrix[ nAt ] )
            return FALSE;
    }
    return TRUE;
}

void CMesh::Shape( SGeometry &oGeometry, std::vector<FLT> &anMapped )
{
    std::vector<int>    anPoint;
    int                 nPoints = 0;

    if ( ! oGeometry.pGiven )
        return;
    if ( oGeometry.pCage )
        CutCage( oGeometry, anPoint, nPoints );
    if ( ! oGeometry.pPush )
        return;
    if ( ! oGeometry.pCage )
    {
            // Vertices at the same place are one point: where they were
            // before the mesh was bent, so that it stays the same mesh.
        anPoint = RaySubdivision::JoinPlaces( oGeometry.aoRest.empty() ? oGeometry.aoVertices : oGeometry.aoRest );
        nPoints = (int)oGeometry.aoVertices.size();
    }
    PushOut( oGeometry, anPoint, nPoints, anMapped );
}

void CMesh::PushOut( SGeometry &oGeometry, std::vector<int> &anPoint, int nPoints, std::vector<FLT> &anMapped )
{
    const SGeometry::SPush &oPush = *oGeometry.pPush;

    if ( oGeometry.aoGivenNormals.empty() )
    {
        std::vector<int>    anFrom;
        auto                Split = [ & ]( std::vector<CVector> &aoList )
        {
            std::vector<CVector> aoNew;

            if ( aoList.empty() )
                return;
            aoNew.reserve( anFrom.size() );
            for ( int nFrom : anFrom )
                aoNew.push_back( aoList[ (size_t)nFrom ] );
            aoList.swap( aoNew );
        };

        CDisplacement::SplitCreases( oGeometry.aoVertices, oGeometry.aoRest.empty() ? oGeometry.aoVertices : oGeometry.aoRest, oPush.nCrease,
                                     oGeometry.anFaces, anPoint, nPoints, oGeometry.aoGivenNormals, anFrom );
        Split( oGeometry.aoVertices );
        Split( oGeometry.aoRest );
        if ( ! oGeometry.anUVs.empty() )
        {
            std::vector<FLT> anNew;

            anNew.reserve( anFrom.size() * 2 );
            for ( int nFrom : anFrom )
                anNew.insert( anNew.end(), &oGeometry.anUVs[ (size_t)nFrom * 2 ], &oGeometry.anUVs[ (size_t)nFrom * 2 ] + 2 );
            oGeometry.anUVs.swap( anNew );
        }
    }
    if ( oGeometry.anUVs.empty() && oGeometry.oUVMap.nType != UVMAP_NONE )
    {
            // Mapped before it is pushed, so that a picture doesn't stretch
            // over what it raises, and shows where it raised it.
        SGeometry oFlat;

        oFlat.oUVMap = oGeometry.oUVMap;
        oFlat.aoVertices = oGeometry.aoVertices;
        oFlat.anKept = oGeometry.anFaces;
        oFlat.aoFaceNormals.reserve( oFlat.anKept.size() / 3 );
        for ( size_t nAt = 0; nAt + 2 < oFlat.anKept.size(); nAt += 3 )
            oFlat.aoFaceNormals.push_back( CTriangle::FaceNormal( oFlat.aoVertices[ (size_t)oFlat.anKept[ nAt ] ],
                                                                  oFlat.aoVertices[ (size_t)oFlat.anKept[ nAt + 1 ] ],
                                                                  oFlat.aoVertices[ (size_t)oFlat.anKept[ nAt + 2 ] ] ) );
        MapUVs( oFlat );
        anMapped.swap( oFlat.anCornerUVs );
    }
    if ( oGeometry.aoRest.empty() )
    {
        oGeometry.aoRest = oGeometry.aoVertices;
        if ( oPush.pFrame )
        {
            for ( CVector &oRest : oGeometry.aoRest )
                oRest = oPush.pFrame->Apply( oRest );
        }
    }

    CDisplacement::SSurface oSurface;

    oSurface.paoVertices = &oGeometry.aoVertices;
    oSurface.paoNormals = &oGeometry.aoGivenNormals;
    oSurface.paoTexture = &oGeometry.aoRest;
    oSurface.panFaces = &oGeometry.anFaces;
    oSurface.panUVs = oGeometry.anUVs.empty() ? NULL : &oGeometry.anUVs;
    oSurface.panCornerUVs = anMapped.empty() ? NULL : &anMapped;
    oSurface.panPoint = &anPoint;
    oSurface.nPoints = nPoints;
    oSurface.nScale = oPush.nScale;
    oPush.pBy->Push( oSurface );
    if ( ! oGeometry.bSmooth )
        oGeometry.aoGivenNormals.clear();
}

void CMesh::CutCage( SGeometry &oGeometry, std::vector<int> &anPoint, int &nPoints )
{
    const SGeometry            &oGiven = *oGeometry.pGiven;
    RaySubdivision::SRefined    oRefined;

    Cut( oGiven, oGiven.aoVertices, oRefined );

        // Each new face's color and part are those of the face it is cut from.
    const size_t nFaces = oRefined.anOldFace.size();

    if ( ! oGiven.aoGivenColors.empty() )
    {
        oGeometry.aoGivenColors.resize( nFaces );
        oGeometry.abGivenHasColor.resize( nFaces );
    }
    if ( ! oGiven.anGivenParts.empty() )
        oGeometry.anGivenParts.resize( nFaces );
    if ( ! oGiven.anGivenFaceImage.empty() )
    {
        oGeometry.anGivenFaceImage.resize( nFaces );
        oGeometry.aoGivenFactor.resize( nFaces );
    }
    for ( size_t nFace = 0; nFace < nFaces; nFace++ )
    {
        size_t nOld = (size_t)oRefined.anOldFace[ nFace ];

        if ( ! oGiven.aoGivenColors.empty() )
        {
            oGeometry.aoGivenColors[ nFace ] = oGiven.aoGivenColors[ nOld ];
            oGeometry.abGivenHasColor[ nFace ] = oGiven.abGivenHasColor[ nOld ];
        }
        if ( ! oGiven.anGivenParts.empty() )
            oGeometry.anGivenParts[ nFace ] = oGiven.anGivenParts[ nOld ];
        if ( ! oGiven.anGivenFaceImage.empty() )
        {
            oGeometry.anGivenFaceImage[ nFace ] = oGiven.anGivenFaceImage[ nOld ];
            oGeometry.aoGivenFactor[ nFace ] = oGiven.aoGivenFactor[ nOld ];
        }
    }
    oGeometry.aoVertices.swap( oRefined.aoVertices );
    oGeometry.anFaces.swap( oRefined.anFaces );
    oGeometry.anUVs.swap( oRefined.anUVs );
    oGeometry.anGivenImageUVs.swap( oRefined.anImageUVs );
    oGeometry.aoRest.swap( oRefined.aoRest );
    anPoint.swap( oRefined.anPoint );
    nPoints = oRefined.nPoints;
        // To be pushed out, a mesh that was only cut and came with no
        // normals has its edges looked at first.
    if ( oGeometry.pPush ? ! ( oGeometry.oSubdivision.bLinear && oGiven.aoGivenNormals.empty() ) : oGeometry.bSmooth )
        oGeometry.aoGivenNormals.swap( oRefined.aoNormals );
    else
        oGeometry.aoGivenNormals.clear();
}

void CMesh::Build( SGeometry &oGeometry )
{
    std::vector<FLT>     anMapped;

    Shape( oGeometry, anMapped );

        // Each vertex's normal is the sum of the normals of the faces around
        // it, then made a unit vector.
    std::vector<CVector> aoSums( oGeometry.aoVertices.size(), CVector( 0.0, 0.0, 0.0 ) );
    std::vector<size_t>  anKeptFrom;        // where each kept face's indices start

    oGeometry.anKept.reserve( oGeometry.anFaces.size() );
    oGeometry.aoFaceNormals.reserve( oGeometry.anFaces.size() / 3 );
    anKeptFrom.reserve( oGeometry.anFaces.size() / 3 );
    for ( size_t nFace = 0; nFace + 2 < oGeometry.anFaces.size(); nFace += 3 )
    {
        CVector oNormal = CTriangle::FaceNormal( oGeometry.aoVertices[ (size_t)oGeometry.anFaces[ nFace ] ],
                                                 oGeometry.aoVertices[ (size_t)oGeometry.anFaces[ nFace + 1 ] ],
                                                 oGeometry.aoVertices[ (size_t)oGeometry.anFaces[ nFace + 2 ] ] );

        if ( oNormal.Magnitude() == 0.0 )
            continue;       // its corners are in a line: it has no surface
        if ( ! oGeometry.aoGivenColors.empty() )
        {
            oGeometry.aoFaceColors.push_back( oGeometry.aoGivenColors[ nFace / 3 ] );
            oGeometry.abFaceHasColor.push_back( oGeometry.abGivenHasColor[ nFace / 3 ] );
        }
        oGeometry.aoFaceNormals.push_back( oNormal );
        if ( ! oGeometry.anGivenParts.empty() )
            oGeometry.anFacePart.push_back( oGeometry.anGivenParts[ nFace / 3 ] );
        if ( ! oGeometry.anGivenFaceImage.empty() )
        {
            oGeometry.anFaceImage.push_back( oGeometry.anGivenFaceImage[ nFace / 3 ] );
            oGeometry.aoFaceFactor.push_back( oGeometry.aoGivenFactor[ nFace / 3 ] );
            for ( int nAt = 0; nAt < 6; nAt++ )
                oGeometry.anFaceImageUVs.push_back( oGeometry.anGivenImageUVs[ ( nFace / 3 ) * 6 + (size_t)nAt ] );
        }
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
            oGeometry.anKept.push_back( oGeometry.anFaces[ nFace + (size_t)nCorner ] );
        anKeptFrom.push_back( nFace );
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            CVector &oSum = aoSums[ (size_t)oGeometry.anFaces[ nFace + (size_t)nCorner ] ];
            oSum = oSum + oNormal;
        }
    }
    oGeometry.aoFaceNormals.shrink_to_fit();
    oGeometry.anKept.shrink_to_fit();

    for ( size_t nIndex = 0; nIndex < aoSums.size(); nIndex++ )
        aoSums[ nIndex ].Normalize();

    if ( oGeometry.bSmooth && oGeometry.aoGivenNormals.empty() )
        oGeometry.aoVertexNormals.swap( aoSums );
    else if ( oGeometry.bSmooth && oGeometry.pGiven )
        oGeometry.aoVertexNormals.swap( oGeometry.aoGivenNormals );
    else if ( oGeometry.bSmooth )
        oGeometry.aoVertexNormals = oGeometry.aoGivenNormals;
    std::vector<CVector>().swap( aoSums );

    if ( ! oGeometry.anUVs.empty() )
    {
        oGeometry.anCornerUVs.resize( anKeptFrom.size() * 6 );
        for ( size_t nKept = 0; nKept < anKeptFrom.size(); nKept++ )
        {
            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                size_t nVertex = (size_t)oGeometry.anFaces[ anKeptFrom[ nKept ] + (size_t)nCorner ];

                oGeometry.anCornerUVs[ ( nKept * 6 ) + ( (size_t)nCorner * 2 ) ] = oGeometry.anUVs[ nVertex * 2 ];
                oGeometry.anCornerUVs[ ( nKept * 6 ) + ( (size_t)nCorner * 2 ) + 1 ] = oGeometry.anUVs[ ( nVertex * 2 ) + 1 ];
            }
        }
    }

        // What was given is kept as it was given (pGiven), so a mesh that is
        // cut or pushed out, of millions of faces perhaps, doesn't keep what
        // it was made of twice.
    const BOOL bMapNeeded = ( oGeometry.anUVs.empty() && oGeometry.oUVMap.nType != UVMAP_NONE ) ? TRUE : FALSE;

    if ( oGeometry.pGiven )
    {
        std::vector<FLT>().swap( oGeometry.anUVs );
        std::vector<CVector>().swap( oGeometry.aoGivenNormals );
        if ( oGeometry.anFaces.size() == oGeometry.anKept.size() )
            std::vector<int>().swap( oGeometry.anFaces );
    }

        // The bounding box, a little larger than the vertices so rays that
        // graze an edge are not lost to rounding.
    if ( ! oGeometry.aoVertices.empty() )
    {
        FLT anMin[ 3 ] = { 1e300, 1e300, 1e300 };
        FLT anMax[ 3 ] = { -1e300, -1e300, -1e300 };

        for ( size_t nIndex = 0; nIndex < oGeometry.aoVertices.size(); nIndex++ )
        {
            CVector &oVertex = oGeometry.aoVertices[ nIndex ];
            FLT      anValue[ 3 ] = { oVertex.GetX(), oVertex.GetY(), oVertex.GetZ() };

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                if ( anValue[ nAxis ] < anMin[ nAxis ] ) anMin[ nAxis ] = anValue[ nAxis ];
                if ( anValue[ nAxis ] > anMax[ nAxis ] ) anMax[ nAxis ] = anValue[ nAxis ];
            }
        }
        FLT nMargin = 1e-6 * ( 1.0 + ABS( anMax[ 0 ] - anMin[ 0 ] ) + ABS( anMax[ 1 ] - anMin[ 1 ] ) + ABS( anMax[ 2 ] - anMin[ 2 ] ) );
        oGeometry.oMinimum.Set( anMin[ 0 ] - nMargin, anMin[ 1 ] - nMargin, anMin[ 2 ] - nMargin );
        oGeometry.oMaximum.Set( anMax[ 0 ] + nMargin, anMax[ 1 ] + nMargin, anMax[ 2 ] + nMargin );
        oGeometry.nMargin = nMargin;
        BuildTree( oGeometry, nMargin );
        BuildWide( oGeometry );
            // Rays walk aoWide, from the root's box.
        std::vector<SNode>( oGeometry.aoNodes.begin(), oGeometry.aoNodes.begin() + (std::min)( oGeometry.aoNodes.size(), (size_t)1 ) ).swap( oGeometry.aoNodes );
    }

    if ( ! anMapped.empty() )
    {
        oGeometry.anCornerUVs.reserve( anKeptFrom.size() * 6 );
        for ( size_t nFrom : anKeptFrom )
            oGeometry.anCornerUVs.insert( oGeometry.anCornerUVs.end(), &anMapped[ nFrom * 2 ], &anMapped[ nFrom * 2 ] + 6 );
    }
    else if ( bMapNeeded )
        MapUVs( oGeometry );

        // Which faces a cut-out masks: every face, by the mesh's own surface
        // coordinates, for the mesh's "cutout"; else a glTF part's faces
        // whose material masks them by its base color's alpha.
    size_t nKeptFaces = oGeometry.aoFaceNormals.size();
    BOOL   bAnyCut = FALSE;

    if ( oGeometry.pCutout && oGeometry.pCutout->pImage && oGeometry.anCornerUVs.size() == nKeptFaces * 6 )
    {
        oGeometry.anFaceCut.assign( nKeptFaces, (unsigned char)CUT_MESH );
        bAnyCut = ( nKeptFaces > 0 ) ? TRUE : FALSE;
    }
    else if ( ! oGeometry.aoPartMaterials.empty() && oGeometry.anFacePart.size() == nKeptFaces )
    {
        oGeometry.anFaceCut.assign( nKeptFaces, (unsigned char)CUT_NONE );
        for ( size_t nFace = 0; nFace < nKeptFaces; nFace++ )
        {
            int nPart = oGeometry.anFacePart[ nFace ];

            if ( nPart < 0 || (size_t)nPart >= oGeometry.aoPartMaterials.size() )
                continue;

            const ModelFile::SMaterial &oMaterial = oGeometry.aoPartMaterials[ (size_t)nPart ];
            int                         nImage = ( oGeometry.anFaceImage.size() == nKeptFaces ) ? oGeometry.anFaceImage[ nFace ] : -1;
            BOOL                        bAlphaImage = ( nImage >= 0 && (size_t)nImage < oGeometry.apImages.size() &&
                                                        oGeometry.apImages[ (size_t)nImage ] &&
                                                        ! oGeometry.apImages[ (size_t)nImage ]->anAlpha.empty() ) ? TRUE : FALSE;
            FLT                         nCutoff = ( oMaterial.nAlphaMode == 1 ) ? oMaterial.nAlphaCutoff : 0.5;

            if ( oMaterial.nAlphaMode != 0 && ( bAlphaImage || oMaterial.nBaseAlpha < nCutoff ) )
            {
                oGeometry.anFaceCut[ nFace ] = (unsigned char)CUT_MODEL;
                bAnyCut = TRUE;
            }
        }
    }
    if ( ! bAnyCut )
        oGeometry.anFaceCut.clear();
    oGeometry.anFaceCut.shrink_to_fit();
}

BOOL CMesh::CutAway( const SGeometry &oGeometry, int nFace, const CVector &oPoint )
{
    int nCut = oGeometry.anFaceCut[ (size_t)nFace ];

    if ( nCut == CUT_NONE )
        return FALSE;

        // Where the point is on the face, as weights of its corners.
    size_t   nAt = (size_t)nFace * 3;
    CVector &oA = const_cast<CVector &>( oGeometry.aoVertices[ (size_t)oGeometry.anKept[ nAt ] ] );
    CVector &oB = const_cast<CVector &>( oGeometry.aoVertices[ (size_t)oGeometry.anKept[ nAt + 1 ] ] );
    CVector &oC = const_cast<CVector &>( oGeometry.aoVertices[ (size_t)oGeometry.anKept[ nAt + 2 ] ] );
    CVector &oP = const_cast<CVector &>( oPoint );
    FLT      anE0[ 3 ] = { oB.GetX() - oA.GetX(), oB.GetY() - oA.GetY(), oB.GetZ() - oA.GetZ() };
    FLT      anE1[ 3 ] = { oC.GetX() - oA.GetX(), oC.GetY() - oA.GetY(), oC.GetZ() - oA.GetZ() };
    FLT      anE2[ 3 ] = { oP.GetX() - oA.GetX(), oP.GetY() - oA.GetY(), oP.GetZ() - oA.GetZ() };
    FLT      n00 = anE0[ 0 ] * anE0[ 0 ] + anE0[ 1 ] * anE0[ 1 ] + anE0[ 2 ] * anE0[ 2 ];
    FLT      n01 = anE0[ 0 ] * anE1[ 0 ] + anE0[ 1 ] * anE1[ 1 ] + anE0[ 2 ] * anE1[ 2 ];
    FLT      n11 = anE1[ 0 ] * anE1[ 0 ] + anE1[ 1 ] * anE1[ 1 ] + anE1[ 2 ] * anE1[ 2 ];
    FLT      n20 = anE2[ 0 ] * anE0[ 0 ] + anE2[ 1 ] * anE0[ 1 ] + anE2[ 2 ] * anE0[ 2 ];
    FLT      n21 = anE2[ 0 ] * anE1[ 0 ] + anE2[ 1 ] * anE1[ 1 ] + anE2[ 2 ] * anE1[ 2 ];
    FLT      nDenom = n00 * n11 - n01 * n01;

    if ( ! ( nDenom > 0.0 ) )
        return FALSE;

    FLT nWB = ( n11 * n20 - n01 * n21 ) / nDenom;
    FLT nWC = ( n00 * n21 - n01 * n20 ) / nDenom;
    FLT nWA = 1.0 - nWB - nWC;

    if ( nCut == CUT_MESH )
    {
        const FLT     *pUV = &oGeometry.anCornerUVs[ (size_t)nFace * 6 ];
        const SCutout &oCut = *oGeometry.pCutout;
        FLT            nU = nWA * pUV[ 0 ] + nWB * pUV[ 2 ] + nWC * pUV[ 4 ];
        FLT            nV = nWA * pUV[ 1 ] + nWB * pUV[ 3 ] + nWC * pUV[ 5 ];

        return ( oCut.pImage->ChannelAt( nU, nV, oCut.nChannel ) < oCut.nCutoff ) ? TRUE : FALSE;
    }

        // A glTF part: its base color image's alpha (image coordinates with v
        // down the image) times its base color factor's.
    const ModelFile::SMaterial &oMaterial = oGeometry.aoPartMaterials[ (size_t)oGeometry.anFacePart[ (size_t)nFace ] ];
    FLT                         nCutoff = ( oMaterial.nAlphaMode == 1 ) ? oMaterial.nAlphaCutoff : 0.5;
    int                         nImage = oGeometry.anFaceImage.empty() ? -1 : oGeometry.anFaceImage[ (size_t)nFace ];
    FLT                         nAlpha = oMaterial.nBaseAlpha;

    if ( nImage >= 0 && (size_t)nImage < oGeometry.apImages.size() && oGeometry.apImages[ (size_t)nImage ] )
    {
        const FLT *pUV = &oGeometry.anFaceImageUVs[ (size_t)nFace * 6 ];
        FLT        nU = nWA * pUV[ 0 ] + nWB * pUV[ 2 ] + nWC * pUV[ 4 ];
        FLT        nV = nWA * pUV[ 1 ] + nWB * pUV[ 3 ] + nWC * pUV[ 5 ];

        nAlpha *= CImageTexture::SampleChannel( *oGeometry.apImages[ (size_t)nImage ], nU, 1.0 - nV, CImageTexture::CHANNEL_ALPHA, TRUE );
    }
    return ( nAlpha < nCutoff ) ? TRUE : FALSE;
}

void CMesh::MapUVs( SGeometry &oGeometry )
{
        // For each axis, the two across it that u and v follow: along y, x
        // and z (a floor); along z, x and y (a wall); along x, z and y. Angles
        // about an axis run from the first toward the second, as on a sphere.
    static const int anAcross[ 3 ][ 2 ] = { { 2, 1 }, { 0, 2 }, { 0, 1 } };
    int     nA = oGeometry.oUVMap.nAxis;
    int     nB = anAcross[ nA ][ 0 ];
    int     nC = anAcross[ nA ][ 1 ];
    FLT     anMin[ 3 ] = { 1e300, 1e300, 1e300 };
    FLT     anMax[ 3 ] = { -1e300, -1e300, -1e300 };
    FLT     anCenter[ 3 ];
    FLT     anSize[ 3 ];

        // The vertices' own bounds (not the padded box rays are tested with).
    for ( size_t nIndex = 0; nIndex < oGeometry.aoVertices.size(); nIndex++ )
    {
        FLT anValue[ 3 ] = { oGeometry.aoVertices[ nIndex ].GetX(), oGeometry.aoVertices[ nIndex ].GetY(), oGeometry.aoVertices[ nIndex ].GetZ() };

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            if ( anValue[ nAxis ] < anMin[ nAxis ] ) anMin[ nAxis ] = anValue[ nAxis ];
            if ( anValue[ nAxis ] > anMax[ nAxis ] ) anMax[ nAxis ] = anValue[ nAxis ];
        }
    }

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        anSize[ nAxis ] = ( anMax[ nAxis ] > anMin[ nAxis ] ) ? anMax[ nAxis ] - anMin[ nAxis ] : 1.0;
        anCenter[ nAxis ] = ( anMin[ nAxis ] + anMax[ nAxis ] ) / 2.0;
    }
    if ( oGeometry.oUVMap.bCenterGiven )
    {
        anCenter[ 0 ] = oGeometry.oUVMap.oCenter.GetX();
        anCenter[ 1 ] = oGeometry.oUVMap.oCenter.GetY();
        anCenter[ 2 ] = oGeometry.oUVMap.oCenter.GetZ();
    }

    oGeometry.anCornerUVs.assign( (size_t)oGeometry.FaceCount() * 6, 0.0 );
    for ( size_t nFace = 0; nFace < (size_t)oGeometry.FaceCount(); nFace++ )
    {
        FLT         anUVs[ 6 ];
        BOOL        abPole[ 3 ] = { FALSE, FALSE, FALSE };
        int         nProject = nA;      // for box: the axis the face looks along most

        if ( oGeometry.oUVMap.nType == UVMAP_BOX )
        {
            CVector &oNormal = oGeometry.aoFaceNormals[ nFace ];
            FLT      anNormal[ 3 ] = { ABS( oNormal.GetX() ), ABS( oNormal.GetY() ), ABS( oNormal.GetZ() ) };

            nProject = ( anNormal[ 0 ] >= anNormal[ 1 ] && anNormal[ 0 ] >= anNormal[ 2 ] ) ? 0 : ( anNormal[ 1 ] >= anNormal[ 2 ] ) ? 1 : 2;
        }

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            CVector &oCorner = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ ( nFace * 3 ) + (size_t)nCorner ] ];
            FLT      anPoint[ 3 ] = { oCorner.GetX() - anCenter[ 0 ], oCorner.GetY() - anCenter[ 1 ], oCorner.GetZ() - anCenter[ 2 ] };
            FLT      nU = 0.0;
            FLT      nV = 0.0;

            switch ( oGeometry.oUVMap.nType )
            {
                case UVMAP_PLANAR:
                case UVMAP_BOX:
                {
                        // Projected along the axis onto the bounding box's
                        // side, 0 to 1 across it.
                    int nPB = anAcross[ nProject ][ 0 ];
                    int nPC = anAcross[ nProject ][ 1 ];

                    nU = ( anPoint[ nPB ] / anSize[ nPB ] ) + 0.5;
                    nV = ( anPoint[ nPC ] / anSize[ nPC ] ) + 0.5;
                    break;
                }

                case UVMAP_CYLINDRICAL:
                case UVMAP_SPHERICAL:
                {
                    FLT nAcross = SQRT( ( anPoint[ nB ] * anPoint[ nB ] ) + ( anPoint[ nC ] * anPoint[ nC ] ) );

                    abPole[ nCorner ] = ( nAcross < 1e-12 );
                    nU = 0.5 + ( (FLT)atan2( (double)anPoint[ nC ], (double)anPoint[ nB ] ) / ( 2.0 * PI ) );
                    if ( oGeometry.oUVMap.nType == UVMAP_CYLINDRICAL )
                        nV = ( anPoint[ nA ] / anSize[ nA ] ) + 0.5;
                    else
                    {
                        FLT nLength = SQRT( ( nAcross * nAcross ) + ( anPoint[ nA ] * anPoint[ nA ] ) );
                        nV = ( nLength > 0.0 ) ? 0.5 + ( ASIN( anPoint[ nA ] / nLength ) / PI ) : 0.5;
                    }
                    break;
                }
            }
            anUVs[ nCorner * 2 ] = nU;
            anUVs[ ( nCorner * 2 ) + 1 ] = nV;
        }

        if ( oGeometry.oUVMap.nType == UVMAP_CYLINDRICAL || oGeometry.oUVMap.nType == UVMAP_SPHERICAL )
        {
                // A corner on the axis has no angle of its own: give it the
                // others' average.
            FLT nSum = 0.0;
            int nCount = 0;

            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                if ( ! abPole[ nCorner ] )
                {
                    nSum += anUVs[ nCorner * 2 ];
                    nCount++;
                }
            }
                // A face across the seam (u wrapping from 1 to 0) is unwrapped
                // so its u values run on past 1 instead of back across the
                // whole texture.
            FLT nLow = 2.0, nHigh = -1.0;

            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                if ( abPole[ nCorner ] )
                    continue;
                if ( anUVs[ nCorner * 2 ] < nLow ) nLow = anUVs[ nCorner * 2 ];
                if ( anUVs[ nCorner * 2 ] > nHigh ) nHigh = anUVs[ nCorner * 2 ];
            }
            if ( nHigh - nLow > 0.5 )
            {
                nSum = 0.0;
                for ( int nCorner = 0; nCorner < 3; nCorner++ )
                {
                    if ( abPole[ nCorner ] )
                        continue;
                    if ( anUVs[ nCorner * 2 ] < 0.5 )
                        anUVs[ nCorner * 2 ] += 1.0;
                    nSum += anUVs[ nCorner * 2 ];
                }
            }
            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                if ( abPole[ nCorner ] && nCount > 0 )
                    anUVs[ nCorner * 2 ] = nSum / nCount;
            }
        }

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            anUVs[ nCorner * 2 ] *= oGeometry.oUVMap.anScale[ 0 ];
            anUVs[ ( nCorner * 2 ) + 1 ] *= oGeometry.oUVMap.anScale[ 1 ];
        }
        for ( int nIndex = 0; nIndex < 6; nIndex++ )
            oGeometry.anCornerUVs[ ( nFace * 6 ) + (size_t)nIndex ] = anUVs[ nIndex ];
    }
}

    // Leaves hold at least this many faces before a split is tried, and
    // a leaf no split helps can hold four times as many.
#define LEAF_FACES  4
    // The deepest the surface area heuristic builds; below it the tree splits
    // at the median, which adds at most 32 levels more. (WIDE_STACK, the
    // stack rays walk the tree with, has room for it.)
#define MAXIMUM_SAH_DEPTH   64
    // A mesh of at least this many faces builds its tree on every core.
#define PARALLEL_TREE_FACES 65536

BOOL CMesh::TreeIsAsOneThreadBuildsIt( void ) const
{
    if ( ! m_pGeometry )
        return TRUE;

    SGeometry oOne( *m_pGeometry ), oMany( *m_pGeometry );

    BuildTree( oOne, m_pGeometry->nMargin, FALSE );
    BuildTree( oMany, m_pGeometry->nMargin );
    if ( oOne.anOrder != m_pGeometry->anOrder || oOne.anOrder != oMany.anOrder || oOne.aoNodes.size() != oMany.aoNodes.size() )
        return FALSE;
    return ( oOne.aoNodes.empty() ||
             memcmp( oOne.aoNodes.data(), oMany.aoNodes.data(), oOne.aoNodes.size() * sizeof( SNode ) ) == 0 ) ? TRUE : FALSE;
}

void CMesh::BuildTree( SGeometry &oGeometry, FLT nMargin, BOOL bParallel )
{
    std::vector<FLT> anCenters( (size_t)oGeometry.FaceCount() * 3 );

    oGeometry.aoNodes.clear();
    oGeometry.anOrder.resize( (size_t)oGeometry.FaceCount() );
    for ( size_t nFace = 0; nFace < (size_t)oGeometry.FaceCount(); nFace++ )
    {
        oGeometry.anOrder[ nFace ] = (int)nFace;
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            CVector &oCorner = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ ( (size_t)nFace * 3 ) + (size_t)nCorner ] ];

            anCenters[ ( nFace * 3 ) ] += oCorner.GetX() / 3.0;
            anCenters[ ( nFace * 3 ) + 1 ] += oCorner.GetY() / 3.0;
            anCenters[ ( nFace * 3 ) + 2 ] += oCorner.GetZ() / 3.0;
        }
    }
    if ( oGeometry.FaceCount() == 0 )
        return;

    int nFaces = (int)(size_t)oGeometry.FaceCount();

    oGeometry.aoNodes.reserve( ( (size_t)nFaces * 2 ) / LEAF_FACES + 2 );
    if ( ! bParallel || nFaces < PARALLEL_TREE_FACES || RayParallel::Cores() < 2 )
    {
        BuildNode( oGeometry, oGeometry.aoNodes, 0, nFaces, anCenters, nMargin, 0 );
        return;
    }

        // A large mesh: the top of the tree is built here, down to subtrees
        // of a few thousand faces or a small share of the whole, which are
        // then built at once, each on its own (their runs of anOrder don't
        // overlap). Each is then put in its place: the nodes come out in the
        // same order, with the same children, as building it all in one go
        // (a node, its left subtree, then its right).
    std::vector<SNode>          aoTop;
    std::vector<SPendingNode>   aoPending;
    int                         nMost = (std::max)( nFaces / ( 8 * RayParallel::Cores() ), PARALLEL_TREE_FACES / 16 );

    BuildNode( oGeometry, aoTop, 0, nFaces, anCenters, nMargin, 0, &aoPending, nMost );

    std::vector< std::vector<SNode> > aaoSubtrees( aoPending.size() );

    RayParallel::For( (int)aoPending.size(), [ & ]( int nJob )
    {
        const SPendingNode &oPending = aoPending[ (size_t)nJob ];

        aaoSubtrees[ (size_t)nJob ].reserve( ( (size_t)oPending.nCount * 2 ) / LEAF_FACES + 2 );
        BuildNode( oGeometry, aaoSubtrees[ (size_t)nJob ], oPending.nFirst, oPending.nCount, anCenters, nMargin, oPending.nDepth );
    } );

        // A stand-in's nLeft is -2 less its number among the pending.
    std::vector<SNode> &aoNodes = oGeometry.aoNodes;
    auto Place = [ & ]( int nTop, auto &fnPlace ) -> int
    {
        const SNode &oTop = aoTop[ (size_t)nTop ];
        int          nNode = (int)aoNodes.size();

        if ( oTop.nLeft <= -2 )
        {
            const std::vector<SNode> &aoSubtree = aaoSubtrees[ (size_t)( -2 - oTop.nLeft ) ];

            for ( size_t nIndex = 0; nIndex < aoSubtree.size(); nIndex++ )
            {
                SNode oNode = aoSubtree[ nIndex ];

                if ( oNode.nLeft >= 0 )
                {
                    oNode.nLeft += nNode;
                    oNode.nRight += nNode;
                }
                aoNodes.push_back( oNode );
            }
            return nNode;
        }
        aoNodes.push_back( oTop );
        if ( oTop.nLeft >= 0 )
        {
            int nLeft = fnPlace( oTop.nLeft, fnPlace );
            int nRight = fnPlace( oTop.nRight, fnPlace );

            aoNodes[ (size_t)nNode ].nLeft = nLeft;
            aoNodes[ (size_t)nNode ].nRight = nRight;
        }
        return nNode;
    };

    Place( 0, Place );
}

int CMesh::BuildNode( SGeometry &oGeometry, std::vector<SNode> &aoNodes, int nFirst, int nCount, const std::vector<FLT> &anCenters,
                      FLT nMargin, int nDepth, std::vector<SPendingNode> *apPending, int nPendingMost )
{
    int     nNode = (int)aoNodes.size();

    if ( apPending && nCount <= nPendingMost )
    {
        SPendingNode oPending;
        SNode        oStandIn;

        oPending.nFirst = nFirst;
        oPending.nCount = nCount;
        oPending.nDepth = nDepth;
        oStandIn.nLeft = -2 - (int)apPending->size();
        oStandIn.nRight = -1;
        oStandIn.nFirst = nFirst;
        oStandIn.nCount = nCount;
        apPending->push_back( oPending );
        aoNodes.push_back( oStandIn );
        return nNode;
    }

    SNode   oNode;
    FLT     anLow[ 3 ] = { 1e300, 1e300, 1e300 };     // the faces' centers' extent
    FLT     anHigh[ 3 ] = { -1e300, -1e300, -1e300 };

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        oNode.anMin[ nAxis ] = 1e300;
        oNode.anMax[ nAxis ] = -1e300;
    }
    for ( int nIndex = nFirst; nIndex < nFirst + nCount; nIndex++ )
    {
        int nFace = oGeometry.anOrder[ (size_t)nIndex ];

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            CVector &oCorner = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ ( (size_t)nFace * 3 ) + (size_t)nCorner ] ];
            FLT      anValue[ 3 ] = { oCorner.GetX(), oCorner.GetY(), oCorner.GetZ() };

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                oNode.anMin[ nAxis ] = (std::min)( oNode.anMin[ nAxis ], anValue[ nAxis ] );
                oNode.anMax[ nAxis ] = (std::max)( oNode.anMax[ nAxis ], anValue[ nAxis ] );
            }
        }
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anLow[ nAxis ] = (std::min)( anLow[ nAxis ], anCenters[ ( (size_t)nFace * 3 ) + nAxis ] );
            anHigh[ nAxis ] = (std::max)( anHigh[ nAxis ], anCenters[ ( (size_t)nFace * 3 ) + nAxis ] );
        }
    }
        // A little larger, as the mesh's own box is: a face's hit test
        // allows a point a hair outside its edges.
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        oNode.anMin[ nAxis ] -= nMargin;
        oNode.anMax[ nAxis ] += nMargin;
    }
    oNode.nFirst = nFirst;
    oNode.nCount = nCount;
    oNode.nLeft = oNode.nRight = -1;
    aoNodes.push_back( oNode );

    if ( nCount <= LEAF_FACES )
        return nNode;

        // Split where the surface area heuristic says a ray will test the
        // fewest faces: the faces' centers are sorted into bins along each
        // axis, and each boundary between bins is tried, costing each side
        // its faces times its box's area (the chance a ray through this
        // box passes through that one).
    const int   BINS = 16;
    int         nBestAxis = -1;
    int         nBestBin = -1;
    FLT         nBestCost = 1e300;
    FLT         anSize[ 3 ] = { oNode.anMax[ 0 ] - oNode.anMin[ 0 ], oNode.anMax[ 1 ] - oNode.anMin[ 1 ], oNode.anMax[ 2 ] - oNode.anMin[ 2 ] };
    FLT         nArea = ( anSize[ 0 ] * anSize[ 1 ] ) + ( anSize[ 1 ] * anSize[ 2 ] ) + ( anSize[ 2 ] * anSize[ 0 ] );

        // Past a depth the traversal stack allows, split at the median, which
        // halves the faces and so ends within log2 of them more levels.
    for ( int nAxis = 0; nAxis < 3 && nArea > 0.0 && nDepth < MAXIMUM_SAH_DEPTH; nAxis++ )
    {
        FLT nExtent = anHigh[ nAxis ] - anLow[ nAxis ];

        if ( ! ( nExtent > 0.0 ) )
            continue;

        int nBinCount[ BINS ] = { 0 };
        FLT anBinMin[ BINS ][ 3 ];
        FLT anBinMax[ BINS ][ 3 ];

        for ( int nBin = 0; nBin < BINS; nBin++ )
        {
            for ( int nEach = 0; nEach < 3; nEach++ )
            {
                anBinMin[ nBin ][ nEach ] = 1e300;
                anBinMax[ nBin ][ nEach ] = -1e300;
            }
        }
        for ( int nIndex = nFirst; nIndex < nFirst + nCount; nIndex++ )
        {
            int nFace = oGeometry.anOrder[ (size_t)nIndex ];
            int nBin = (int)( ( anCenters[ ( (size_t)nFace * 3 ) + nAxis ] - anLow[ nAxis ] ) * BINS / nExtent );

            nBin = (std::min)( (std::max)( nBin, 0 ), BINS - 1 );
            nBinCount[ nBin ]++;
            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                CVector &oCorner = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ ( (size_t)nFace * 3 ) + (size_t)nCorner ] ];
                FLT      anValue[ 3 ] = { oCorner.GetX(), oCorner.GetY(), oCorner.GetZ() };

                for ( int nEach = 0; nEach < 3; nEach++ )
                {
                    anBinMin[ nBin ][ nEach ] = (std::min)( anBinMin[ nBin ][ nEach ], anValue[ nEach ] );
                    anBinMax[ nBin ][ nEach ] = (std::max)( anBinMax[ nBin ][ nEach ], anValue[ nEach ] );
                }
            }
        }

            // The area and count left of each boundary, then right of it.
        FLT anLeftArea[ BINS ];
        int anLeftCount[ BINS ];
        FLT anMin[ 3 ] = { 1e300, 1e300, 1e300 };
        FLT anMax[ 3 ] = { -1e300, -1e300, -1e300 };
        int nSum = 0;

        for ( int nBin = 0; nBin < BINS - 1; nBin++ )
        {
            nSum += nBinCount[ nBin ];
            for ( int nEach = 0; nEach < 3; nEach++ )
            {
                anMin[ nEach ] = (std::min)( anMin[ nEach ], anBinMin[ nBin ][ nEach ] );
                anMax[ nEach ] = (std::max)( anMax[ nEach ], anBinMax[ nBin ][ nEach ] );
            }
            anLeftCount[ nBin ] = nSum;
            anLeftArea[ nBin ] = ( nSum == 0 ) ? 0.0 :
                                 ( ( anMax[ 0 ] - anMin[ 0 ] ) * ( anMax[ 1 ] - anMin[ 1 ] ) ) +
                                 ( ( anMax[ 1 ] - anMin[ 1 ] ) * ( anMax[ 2 ] - anMin[ 2 ] ) ) +
                                 ( ( anMax[ 2 ] - anMin[ 2 ] ) * ( anMax[ 0 ] - anMin[ 0 ] ) );
        }
        for ( int nEach = 0; nEach < 3; nEach++ )
        {
            anMin[ nEach ] = 1e300;
            anMax[ nEach ] = -1e300;
        }
        nSum = 0;
        for ( int nBin = BINS - 1; nBin > 0; nBin-- )
        {
            nSum += nBinCount[ nBin ];
            for ( int nEach = 0; nEach < 3; nEach++ )
            {
                anMin[ nEach ] = (std::min)( anMin[ nEach ], anBinMin[ nBin ][ nEach ] );
                anMax[ nEach ] = (std::max)( anMax[ nEach ], anBinMax[ nBin ][ nEach ] );
            }
            if ( nSum == 0 || anLeftCount[ nBin - 1 ] == 0 )
                continue;

            FLT nRightArea = ( ( anMax[ 0 ] - anMin[ 0 ] ) * ( anMax[ 1 ] - anMin[ 1 ] ) ) +
                             ( ( anMax[ 1 ] - anMin[ 1 ] ) * ( anMax[ 2 ] - anMin[ 2 ] ) ) +
                             ( ( anMax[ 2 ] - anMin[ 2 ] ) * ( anMax[ 0 ] - anMin[ 0 ] ) );
            FLT nCost = 1.0 + ( ( ( anLeftArea[ nBin - 1 ] * anLeftCount[ nBin - 1 ] ) + ( nRightArea * nSum ) ) / nArea );

            if ( nCost < nBestCost )
            {
                nBestCost = nCost;
                nBestAxis = nAxis;
                nBestBin = nBin - 1;
            }
        }
    }

        // A small node no split helps stays a leaf.
    if ( nBestAxis >= 0 && nBestCost >= (FLT)nCount && nCount <= 4 * LEAF_FACES )
        return nNode;

    if ( nBestAxis >= 0 )
    {
        FLT  nLow = anLow[ nBestAxis ];
        FLT  nExtent = anHigh[ nBestAxis ] - nLow;
        auto itMiddle = std::partition( oGeometry.anOrder.begin() + nFirst, oGeometry.anOrder.begin() + nFirst + nCount,
                                        [ & ]( int nFace )
                                        {
                                            int nBin = (int)( ( anCenters[ ( (size_t)nFace * 3 ) + nBestAxis ] - nLow ) * BINS / nExtent );

                                            return (std::min)( (std::max)( nBin, 0 ), BINS - 1 ) <= nBestBin;
                                        } );
        int  nLeftCount = (int)( itMiddle - ( oGeometry.anOrder.begin() + nFirst ) );

        if ( nLeftCount > 0 && nLeftCount < nCount )
        {
            int nLeft = BuildNode( oGeometry, aoNodes, nFirst, nLeftCount, anCenters, nMargin, nDepth + 1, apPending, nPendingMost );
            int nRight = BuildNode( oGeometry, aoNodes, nFirst + nLeftCount, nCount - nLeftCount, anCenters, nMargin, nDepth + 1, apPending, nPendingMost );

            aoNodes[ (size_t)nNode ].nLeft = nLeft;
            aoNodes[ (size_t)nNode ].nRight = nRight;
            aoNodes[ (size_t)nNode ].nCount = 0;
            return nNode;
        }
    }

        // Otherwise (every center in one place) split at the median center
        // along the axis the centers spread furthest on.
    int nSplitAxis = 0;

    for ( int nAxis = 1; nAxis < 3; nAxis++ )
    {
        if ( anHigh[ nAxis ] - anLow[ nAxis ] > anHigh[ nSplitAxis ] - anLow[ nSplitAxis ] )
            nSplitAxis = nAxis;
    }

    int nHalf = nCount / 2;

    std::nth_element( oGeometry.anOrder.begin() + nFirst, oGeometry.anOrder.begin() + nFirst + nHalf, oGeometry.anOrder.begin() + nFirst + nCount,
                      [ & ]( int nA, int nB )
                      {
                          FLT nCenterA = anCenters[ ( (size_t)nA * 3 ) + nSplitAxis ];
                          FLT nCenterB = anCenters[ ( (size_t)nB * 3 ) + nSplitAxis ];

                          return ( nCenterA != nCenterB ) ? ( nCenterA < nCenterB ) : ( nA < nB );
                      } );

    int nLeft = BuildNode( oGeometry, aoNodes, nFirst, nHalf, anCenters, nMargin, nDepth + 1, apPending, nPendingMost );
    int nRight = BuildNode( oGeometry, aoNodes, nFirst + nHalf, nCount - nHalf, anCenters, nMargin, nDepth + 1, apPending, nPendingMost );

    aoNodes[ (size_t)nNode ].nLeft = nLeft;
    aoNodes[ (size_t)nNode ].nRight = nRight;
    aoNodes[ (size_t)nNode ].nCount = 0;
    return nNode;
}

BOOL CMesh::NodeEntry( const SNode &oNode, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit, FLT &nEntry )
{
    FLT nNear = 0.0;
    FLT nFar = nLimit;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        if ( anDirection[ nAxis ] == 0.0 )
        {
            if ( anOrigin[ nAxis ] < oNode.anMin[ nAxis ] || anOrigin[ nAxis ] > oNode.anMax[ nAxis ] )
                return FALSE;
            continue;
        }

        FLT nT1 = ( oNode.anMin[ nAxis ] - anOrigin[ nAxis ] ) / anDirection[ nAxis ];
        FLT nT2 = ( oNode.anMax[ nAxis ] - anOrigin[ nAxis ] ) / anDirection[ nAxis ];

        if ( nT1 > nT2 )
            std::swap( nT1, nT2 );
        if ( nT1 > nNear )
            nNear = nT1;
        if ( nT2 < nFar )
            nFar = nT2;
        if ( nNear > nFar )
            return FALSE;
    }
    nEntry = nNear;
    return TRUE;
}

    // Whether a ray meets face nFace of a geometry closer than nLimit.
static inline BOOL HitKeptFace( const CMesh::SGeometry &oGeometry, int nFace, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ],
                                FLT nLimit, FLT &nT, CVector &oPoint )
{
    size_t nAt = (size_t)nFace * 3;

    if ( ! CTriangle::HitFace( oGeometry.aoVertices[ (size_t)oGeometry.anKept[ nAt ] ], oGeometry.aoVertices[ (size_t)oGeometry.anKept[ nAt + 1 ] ],
                               oGeometry.aoVertices[ (size_t)oGeometry.anKept[ nAt + 2 ] ], oGeometry.aoFaceNormals[ (size_t)nFace ],
                               oGeometry.bDoubleSided, anOrigin, anDirection, nLimit, nT, oPoint ) )
        return FALSE;
        // A face an alpha cut-out masks isn't there where the mask is below
        // its cutoff: the ray goes on to whatever is behind it.
    if ( ! oGeometry.anFaceCut.empty() && CMesh::CutAway( oGeometry, nFace, oPoint ) )
        return FALSE;
    return TRUE;
}

    // How much larger aoWide's boxes are than aoNodes', as a share of the
    // distance from the mesh's middle to its farthest side: several times
    // what rounding to float, and testing in float, can move anything.
#define WIDE_MARGIN     4e-6
    // The nodes a walk of aoWide can have waiting: three a level.
#define WIDE_STACK      400

void CMesh::BuildWide( SGeometry &oGeometry )
{
    const std::vector<SNode>   &aoNodes = oGeometry.aoNodes;
    std::vector<SWideNode>     &aoWide = oGeometry.aoWide;

    aoWide.clear();
    if ( aoNodes.empty() )
        return;

    const SNode &oRoot = aoNodes[ 0 ];

    oGeometry.nReach = 0.0;
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        oGeometry.anMiddle[ nAxis ] = ( oRoot.anMin[ nAxis ] + oRoot.anMax[ nAxis ] ) / 2.0;
        oGeometry.nReach = (std::max)( oGeometry.nReach, ( oRoot.anMax[ nAxis ] - oRoot.anMin[ nAxis ] ) / 2.0 );
    }

    FLT  nMargin = WIDE_MARGIN * oGeometry.nReach;
    auto Area = [ & ]( int nNode )
    {
        const SNode &oNode = aoNodes[ (size_t)nNode ];
        FLT          nX = oNode.anMax[ 0 ] - oNode.anMin[ 0 ];
        FLT          nY = oNode.anMax[ 1 ] - oNode.anMin[ 1 ];
        FLT          nZ = oNode.anMax[ 2 ] - oNode.anMin[ 2 ];

        return ( nX * nY ) + ( nY * nZ ) + ( nZ * nX );
    };
        // The binary node each wide one stands for, in the order they are made.
    std::vector<int> anFrom( 1, 0 );

    aoWide.reserve( ( aoNodes.size() / 4 ) + 1 );
    for ( size_t nWide = 0; nWide < anFrom.size(); nWide++ )
    {
        int anPlace[ 4 ] = { anFrom[ nWide ], -1, -1, -1 };
        int nPlaces = 1;

            // The largest child that has children gives way to them, until
            // four places are taken.
        while ( nPlaces < 4 )
        {
            int nLargest = -1;

            for ( int nPlace = 0; nPlace < nPlaces; nPlace++ )
            {
                if ( aoNodes[ (size_t)anPlace[ nPlace ] ].nCount == 0 &&
                     ( nLargest < 0 || Area( anPlace[ nPlace ] ) > Area( anPlace[ nLargest ] ) ) )
                    nLargest = nPlace;
            }
            if ( nLargest < 0 )
                break;
            anPlace[ nPlaces++ ] = aoNodes[ (size_t)anPlace[ nLargest ] ].nRight;
            anPlace[ nLargest ] = aoNodes[ (size_t)anPlace[ nLargest ] ].nLeft;
        }

        SWideNode oWide;

        for ( int nPlace = 0; nPlace < 4; nPlace++ )
        {
            if ( nPlace >= nPlaces )
            {
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                {
                        // Not a number: no ray's test of it can come out true.
                    oWide.anMin[ nAxis ][ nPlace ] = (std::numeric_limits<float>::quiet_NaN)();
                    oWide.anMax[ nAxis ][ nPlace ] = (std::numeric_limits<float>::quiet_NaN)();
                }
                oWide.anChild[ nPlace ] = 0;
                oWide.anCount[ nPlace ] = -1;
                continue;
            }

            const SNode &oNode = aoNodes[ (size_t)anPlace[ nPlace ] ];

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                oWide.anMin[ nAxis ][ nPlace ] = (float)( oNode.anMin[ nAxis ] - oGeometry.anMiddle[ nAxis ] - nMargin );
                oWide.anMax[ nAxis ][ nPlace ] = (float)( oNode.anMax[ nAxis ] - oGeometry.anMiddle[ nAxis ] + nMargin );
            }
            oWide.anCount[ nPlace ] = oNode.nCount;
            if ( oNode.nCount > 0 )
                oWide.anChild[ nPlace ] = oNode.nFirst;
            else
            {
                oWide.anChild[ nPlace ] = (int)anFrom.size();
                anFrom.push_back( anPlace[ nPlace ] );
            }
        }
        aoWide.push_back( oWide );
    }
}

namespace
{
        // A ray as aoWide is walked with it: in float, from where it enters
        // the mesh's box, so a mesh far from the ray or from the scene's
        // origin loses nothing. A direction next to nothing along an axis
        // gets a huge inverse rather than an infinite one: no product with
        // it is ever 0 times infinity.
    struct SWideRay
    {
        float   anOrigin[ 3 ];
        float   anInverse[ 3 ];
        FLT     nStart;
        FLT     nSlack;

        SWideRay( const CMesh::SGeometry &oGeometry, const FLT anFrom[ 3 ], const FLT anDirection[ 3 ], FLT nEntry ) : nStart( nEntry )
        {
            FLT nMost = (std::max)( fabs( anDirection[ 0 ] ), (std::max)( fabs( anDirection[ 1 ] ), fabs( anDirection[ 2 ] ) ) );

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                FLT nAlong = anDirection[ nAxis ];
                FLT nLeast = 1e-15 * nMost;

                if ( fabs( nAlong ) < nLeast )
                    nAlong = ( nAlong < 0.0 ) ? -nLeast : nLeast;
                anOrigin[ nAxis ] = (float)( anFrom[ nAxis ] + ( anDirection[ nAxis ] * nEntry ) - oGeometry.anMiddle[ nAxis ] );
                anInverse[ nAxis ] = (float)( 1.0 / nAlong );
            }
            nSlack = 2.0 * WIDE_MARGIN * oGeometry.nReach / nMost;
        }
            // A distance along the ray as the boxes see it, never too short.
        float Limit( FLT nT ) const
        {
            FLT nFrom = ( ( nT - nStart ) * ( 1.0 + 1e-6 ) ) + nSlack;

            return ( nFrom < 1e30 ) ? (float)nFrom : 1e30f;
        }
    };

        // Which of a node's children the ray passes through before nLimit (a
        // bit each), and where it enters them.
    inline int HitsWide( const CMesh::SWideNode &oNode, const SWideRay &oRay, float nLimit, float anEntry[ 4 ] )
    {
#if defined( RAY_SIMD_SSE2 )
        __m128 oNear = _mm_setzero_ps();
        __m128 oFar = _mm_set1_ps( nLimit );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            __m128 oOrigin = _mm_set1_ps( oRay.anOrigin[ nAxis ] );
            __m128 oInverse = _mm_set1_ps( oRay.anInverse[ nAxis ] );
            __m128 oT1 = _mm_mul_ps( _mm_sub_ps( _mm_loadu_ps( oNode.anMin[ nAxis ] ), oOrigin ), oInverse );
            __m128 oT2 = _mm_mul_ps( _mm_sub_ps( _mm_loadu_ps( oNode.anMax[ nAxis ] ), oOrigin ), oInverse );

            oNear = _mm_max_ps( oNear, _mm_min_ps( oT1, oT2 ) );
            oFar = _mm_min_ps( oFar, _mm_max_ps( oT1, oT2 ) );
        }
        _mm_storeu_ps( anEntry, oNear );
        return _mm_movemask_ps( _mm_cmple_ps( oNear, oFar ) );
#else
        int nHits = 0;

        for ( int nChild = 0; nChild < 4; nChild++ )
        {
            float nNear = 0.0f;
            float nFar = nLimit;

            if ( oNode.anCount[ nChild ] < 0 )
                continue;
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                float nT1 = ( oNode.anMin[ nAxis ][ nChild ] - oRay.anOrigin[ nAxis ] ) * oRay.anInverse[ nAxis ];
                float nT2 = ( oNode.anMax[ nAxis ][ nChild ] - oRay.anOrigin[ nAxis ] ) * oRay.anInverse[ nAxis ];
                float nLow = ( nT1 < nT2 ) ? nT1 : nT2;
                float nHigh = ( nT1 < nT2 ) ? nT2 : nT1;

                nNear = ( nLow > nNear ) ? nLow : nNear;
                nFar = ( nHigh < nFar ) ? nHigh : nFar;
            }
            anEntry[ nChild ] = nNear;
            if ( nNear <= nFar )
                nHits |= 1 << nChild;
        }
        return nHits;
#endif
    }
}

BOOL CMesh::Intersect( CRay &oRay, CVector &oIntersect )
{
    return Intersect( oRay, oIntersect, NULL );
}

BOOL CMesh::Intersect( CRay &oRay, CVector &oIntersect, CObjects *pIgnore )
{
    CVector oHit;
    BOOL    bHit = FALSE;

    FLT     anOrigin[ 3 ];
    FLT     anDirection[ 3 ];
    FLT     nLimit = oRay.GetT();

    if ( pIgnore == this || ! m_pGeometry || Now()->aoWide.empty() )
        return FALSE;
    LocalRay( oRay, anOrigin, anDirection );

    const SGeometry &oGeometry = *Now();
    FLT              nEntry;

    if ( ! NodeEntry( oGeometry.aoNodes[ 0 ], anOrigin, anDirection, nLimit, nEntry ) )
        return FALSE;

        // A ray leaving one of this mesh's faces skips only that face.
    int         nSkip = pIgnore ? pIgnore->MeshFaceOf( this ) : -1;
    FLT         nBest = nLimit;
    int         nBestFace = -1;
    CVector     oBestHit;
    SWideRay    oWide( oGeometry, anOrigin, anDirection, nEntry );
    float       nBoxLimit = oWide.Limit( nBest );
    int         anStack[ WIDE_STACK ];      // a node, or a leaf's first face
    int         anCount[ WIDE_STACK ];
    float       anEntry[ WIDE_STACK ];      // where the ray enters each on the stack
    int         nStack = 0;
    FLT         nT;

        // The closest hit, and of faces hit at exactly the same distance the
        // first in the mesh, which is the face testing every face in order
        // finds. Each face is tested against the ray's own limit, so its
        // distance doesn't depend on the order the tree visits faces in;
        // boxes beyond the closest hit so far are skipped. The nearest child
        // of a node is visited first, so the closest hit is found sooner and
        // more boxes are skipped.
    anStack[ nStack ] = 0;
    anCount[ nStack ] = 0;
    anEntry[ nStack++ ] = 0.0f;
    while ( nStack > 0 )
    {
        nStack--;
        if ( anEntry[ nStack ] > nBoxLimit )
            continue;

        int nAt = anStack[ nStack ];
        int nFaces = anCount[ nStack ];

        if ( nFaces == 0 )
        {
            const SWideNode &oNode = oGeometry.aoWide[ (size_t)nAt ];
            float            anChild[ 4 ];
            int              nHits = HitsWide( oNode, oWide, nBoxLimit, anChild );
            int              nFloor = nStack;

                // Onto the stack, farthest first.
            for ( int nChild = 0; nHits != 0; nChild++, nHits >>= 1 )
            {
                if ( ! ( nHits & 1 ) )
                    continue;

                int nPlace = nStack++;

                while ( nPlace > nFloor && anEntry[ nPlace - 1 ] < anChild[ nChild ] )
                {
                    anStack[ nPlace ] = anStack[ nPlace - 1 ];
                    anCount[ nPlace ] = anCount[ nPlace - 1 ];
                    anEntry[ nPlace ] = anEntry[ nPlace - 1 ];
                    nPlace--;
                }
                anStack[ nPlace ] = oNode.anChild[ nChild ];
                anCount[ nPlace ] = oNode.anCount[ nChild ];
                anEntry[ nPlace ] = anChild[ nChild ];
            }
            continue;
        }

        for ( int nIndex = nAt; nIndex < nAt + nFaces; nIndex++ )
        {
            int nFace = oGeometry.anOrder[ (size_t)nIndex ];

            if ( nFace == nSkip || ! HitKeptFace( oGeometry, nFace, anOrigin, anDirection, nLimit, nT, oHit ) )
                continue;
            if ( nT < nBest || ( nT == nBest && nFace < nBestFace ) )
            {
                nBest = nT;
                nBestFace = nFace;
                oBestHit = oHit;
                nBoxLimit = oWide.Limit( nBest );
            }
        }
    }

    if ( nBestFace >= 0 )
    {
        bHit = TRUE;
        oRay.SetT( nBest );
        oIntersect = m_pPlace ? m_pPlace->Point( oBestHit ) : oBestHit;

        SRayHit oRecord = { this, NULL, NULL, nBestFace, FALSE, { 0.0, 0.0, 0.0, 0.0, 0.0 } };

        oRay.RecordHit( oRecord );
    }
    return bHit;
}

BOOL CMesh::Occludes( CRay &oRay, CObjects *pIgnore )
{
    FLT     anOrigin[ 3 ];
    FLT     anDirection[ 3 ];
    FLT     nLimit = oRay.GetT();

    if ( pIgnore == this || ! m_pGeometry || Now()->aoWide.empty() )
        return FALSE;
    LocalRay( oRay, anOrigin, anDirection );

    const SGeometry &oGeometry = *Now();
    FLT              nEntry;

    if ( ! NodeEntry( oGeometry.aoNodes[ 0 ], anOrigin, anDirection, nLimit, nEntry ) )
        return FALSE;

    int         nSkip = pIgnore ? pIgnore->MeshFaceOf( this ) : -1;
    SWideRay    oWide( oGeometry, anOrigin, anDirection, nEntry );
    float       nBoxLimit = oWide.Limit( nLimit );
    int         anStack[ WIDE_STACK ];
    int         nStack = 0;
    CVector     oHit;
    FLT         nT;

        // Any face that is hit will do, so a leaf's faces are tested as soon
        // as its box is, and only nodes wait on the stack.
    anStack[ nStack++ ] = 0;
    while ( nStack > 0 )
    {
        const SWideNode &oNode = oGeometry.aoWide[ (size_t)anStack[ --nStack ] ];
        float            anChild[ 4 ];
        int              nHits = HitsWide( oNode, oWide, nBoxLimit, anChild );

        for ( int nChild = 0; nHits != 0; nChild++, nHits >>= 1 )
        {
            if ( ! ( nHits & 1 ) )
                continue;
            if ( oNode.anCount[ nChild ] == 0 )
            {
                anStack[ nStack++ ] = oNode.anChild[ nChild ];
                continue;
            }
            for ( int nIndex = oNode.anChild[ nChild ]; nIndex < oNode.anChild[ nChild ] + oNode.anCount[ nChild ]; nIndex++ )
            {
                int nFace = oGeometry.anOrder[ (size_t)nIndex ];

                if ( nFace != nSkip && HitKeptFace( oGeometry, nFace, anOrigin, anDirection, nLimit, nT, oHit ) )
                    return TRUE;
            }
        }
    }
    return FALSE;
}

BOOL CMesh::GetBounds( CVector &oMinimum, CVector &oMaximum )
{
    if ( ! m_pGeometry || m_pGeometry->FaceCount() == 0 )
        return FALSE;
    oMinimum = m_pGeometry->oMinimum;
    oMaximum = m_pGeometry->oMaximum;
        // Everywhere it is while the shutter is open.
    for ( size_t nStep = 0; nStep < m_apBlur.size(); nStep++ )
    {
        CVector oLow( m_apBlur[ nStep ]->oMinimum );
        CVector oHigh( m_apBlur[ nStep ]->oMaximum );

        if ( nStep == 0 )
        {
            oMinimum = oLow;
            oMaximum = oHigh;
            continue;
        }
        oMinimum.Set( (std::min)( oMinimum.GetX(), oLow.GetX() ), (std::min)( oMinimum.GetY(), oLow.GetY() ), (std::min)( oMinimum.GetZ(), oLow.GetZ() ) );
        oMaximum.Set( (std::max)( oMaximum.GetX(), oHigh.GetX() ), (std::max)( oMaximum.GetY(), oHigh.GetY() ), (std::max)( oMaximum.GetZ(), oHigh.GetZ() ) );
    }
    if ( m_pPlace )
    {
            // The box round the placed box's corners.
        CVector oLow( oMinimum );
        CVector oHigh( oMaximum );
        FLT     anMin[ 3 ] = { 1e300, 1e300, 1e300 };
        FLT     anMax[ 3 ] = { -1e300, -1e300, -1e300 };

        for ( int nCorner = 0; nCorner < 8; nCorner++ )
        {
            CVector oCorner( ( nCorner & 1 ) ? oHigh.GetX() : oLow.GetX(), ( nCorner & 2 ) ? oHigh.GetY() : oLow.GetY(),
                             ( nCorner & 4 ) ? oHigh.GetZ() : oLow.GetZ() );
            CVector oAt( m_pPlace->Point( oCorner ) );
            FLT     anAt[ 3 ] = { oAt.GetX(), oAt.GetY(), oAt.GetZ() };

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                anMin[ nAxis ] = (std::min)( anMin[ nAxis ], anAt[ nAxis ] );
                anMax[ nAxis ] = (std::max)( anMax[ nAxis ], anAt[ nAxis ] );
            }
        }
            // A hair larger, for the rounding of the turn.
        FLT nPad = 1e-9 * ( 1.0 + (std::max)( fabs( anMax[ 0 ] - anMin[ 0 ] ), (std::max)( fabs( anMax[ 1 ] - anMin[ 1 ] ),
                                                                                           fabs( anMax[ 2 ] - anMin[ 2 ] ) ) ) );

        oMinimum.Set( anMin[ 0 ] - nPad, anMin[ 1 ] - nPad, anMin[ 2 ] - nPad );
        oMaximum.Set( anMax[ 0 ] + nPad, anMax[ 1 ] + nPad, anMax[ 2 ] + nPad );
    }
    return TRUE;
}

BOOL CMesh::IntersectEachFace( CRay &oRay, CVector &oIntersect )
{
    CVector oHit;
    BOOL    bHit = FALSE;
    FLT     nT;

    if ( ! m_pGeometry )
        return FALSE;

    FLT     anOrigin[ 3 ];
    FLT     anDirection[ 3 ];

    LocalRay( oRay, anOrigin, anDirection );
        // Each face only reports a hit closer than the ray's closest so far,
        // so the last face that reports one is the closest.
    for ( int nFace = 0; nFace < Now()->FaceCount(); nFace++ )
    {
        if ( HitKeptFace( *Now(), nFace, anOrigin, anDirection, oRay.GetT(), nT, oHit ) )
        {
            oRay.SetT( nT );
            bHit = TRUE;
            oIntersect = m_pPlace ? m_pPlace->Point( oHit ) : oHit;
        }
    }
    return bHit;
}

CColor CMesh::Shade( CScene &oScene, CRay &oRay, CVector &oIntersect )
{
        // The face the ray hit, as Intersect recorded it on the ray. Shading
        // traces more rays, which may hit this mesh again, so the face shades
        // through a stand-in of its own.
    const SRayHit  *pHit = oRay.HitOf( this );
    int             nHitFace = pHit ? pHit->nIndex : -1;

    if ( nHitFace < 0 || ! m_pGeometry )
        return CColor( 0, 0, 0 );

    std::shared_ptr<const CBumpMap> pBump;
    CMaterialList                  *pMaterials = FaceMaterials( nHitFace, pBump );
        // It wears the mesh's own list rather than a copy (1.1.5), unless a
        // texture drives an influence: a copy takes only the constants.
    CMeshFace                       oFace( this, nHitFace, *Now(), pMaterials, m_pPlace.get(), ! pMaterials->HasInfluenceMaps() );

    oFace.SetBump( pBump );
    if ( m_pTextureFrame )
        oFace.SetTextureFrame( m_pTextureFrame );
    return oFace.Shade( oScene, oRay, oIntersect );
}

void CMesh::SetBump( const std::shared_ptr<const CBumpMap> &pBump )
{
    m_pBump = pBump;
}

void CMesh::SetTextureFrame( const std::shared_ptr<const STextureFrame> &pFrame )
{
    m_pTextureFrame = pFrame;
}


void CMesh::UVMapToJson( IASLib::CObjectNode &oNode ) const
{
    if ( m_oUVMap.nType != UVMAP_NONE )
    {
        static const char *const astrTypes[] = { "none", "planar", "cylindrical", "spherical", "box" };
        static const char *const astrAxes[] = { "x", "y", "z" };
        IASLib::CObjectNode     *pMap = oNode.putObject( "uvMap" );

        pMap->put( "type", astrTypes[ m_oUVMap.nType ] );
        pMap->put( "axis", astrAxes[ m_oUVMap.nAxis ] );
        if ( m_oUVMap.bCenterGiven )
            RayJson::PutVector( *pMap, "center", m_oUVMap.oCenter );
        pMap->putArray( "scale" )->add( (double)m_oUVMap.anScale[ 0 ] )->add( (double)m_oUVMap.anScale[ 1 ] );
    }
}

CMesh::SPart::~SPart( void )
{
    for ( int nIndex = 0; nIndex < oMaterials.GetSize(); nIndex++ )
        delete oMaterials[ nIndex ];
    oMaterials.RemoveAll();
}

CMaterialList *CMesh::FaceMaterials( int nFace, std::shared_ptr<const CBumpMap> &pBump )
{
        // An instance's faces wear its mesh's materials, unless it has its own.
    if ( m_pFaceSource && ! m_bOwnMaterials )
        return m_pFaceSource->FaceMaterials( nFace, pBump );
    pBump = m_pBump;

    const SGeometry *pGeometry = Now();

    if ( m_anPartEntry.empty() || ! pGeometry || pGeometry->anFacePart.empty() || nFace < 0 ||
         (size_t)nFace >= pGeometry->anFacePart.size() )
        return &m_oMaterials;

    int nPart = pGeometry->anFacePart[ (size_t)nFace ];

    if ( nPart < 0 || (size_t)nPart >= m_anPartEntry.size() || m_anPartEntry[ (size_t)nPart ] < 0 )
        return &m_oMaterials;

    SPart &oPart = *m_apParts[ (size_t)m_anPartEntry[ (size_t)nPart ] ];

    if ( oPart.bBump )
        pBump = oPart.pBump;
    return &oPart.oMaterials;
}

std::vector<std::string> CMesh::GetPartNames( void ) const
{
    return m_pGeometry ? m_pGeometry->astrParts : std::vector<std::string>();
}

BOOL CMesh::ResolveParts( std::string &strError )
{
    std::vector<std::string> astrParts = GetPartNames();

        // Parts built from the model last time are built again.
    for ( size_t nEntry = m_apParts.size(); nEntry-- > 0; )
    {
        if ( m_apParts[ nEntry ]->bFromModel )
            m_apParts.erase( m_apParts.begin() + (long)nEntry );
    }
    m_anPartEntry.assign( astrParts.size(), -1 );
    for ( size_t nEntry = 0; nEntry < m_apParts.size(); nEntry++ )
    {
        BOOL bFound = FALSE;

        for ( size_t nPart = 0; nPart < astrParts.size(); nPart++ )
        {
            if ( astrParts[ nPart ] == m_apParts[ nEntry ]->strName )
            {
                m_anPartEntry[ nPart ] = (int)nEntry;
                bFound = TRUE;
            }
        }
        if ( ! bFound )
        {
            std::string strList;

            for ( size_t nPart = 0; nPart < astrParts.size(); nPart++ )
                strList += ( nPart ? ", \"" : "\"" ) + astrParts[ nPart ] + "\"";
            strError = "has no part named \"" + m_apParts[ nEntry ]->strName + "\" for the materialMap (" +
                       ( astrParts.empty() ? std::string( "it has no named parts" ) : "its parts are " + strList ) + ")";
            return FALSE;
        }
    }
    if ( m_bModelMaterials && m_pGeometry )
    {
        const std::vector<ModelFile::SMaterial> &aoMaterials = m_pGeometry->aoPartMaterials;

        for ( size_t nPart = 0; nPart < astrParts.size() && nPart < aoMaterials.size(); nPart++ )
        {
            if ( m_anPartEntry[ nPart ] >= 0 || ! aoMaterials[ nPart ].bKnown )
                continue;

            std::unique_ptr<SPart> pPart( new SPart );

            pPart->strName = astrParts[ nPart ];
            pPart->bFromModel = TRUE;
            if ( ! ModelPart( aoMaterials[ nPart ], *pPart, strError ) )
            {
                strError = "can't dress its part \"" + astrParts[ nPart ] + "\" in its own material: " + strError;
                return FALSE;
            }
            m_anPartEntry[ nPart ] = (int)m_apParts.size();
            m_apParts.push_back( std::move( pPart ) );
        }
    }
    return TRUE;
}

namespace
{
    std::string Number( FLT nValue )
    {
        char achText[ 40 ];

        snprintf( achText, sizeof( achText ), "%.17g", (double)nValue );
        return achText;
    }

    std::string ColorText( const CColor &oColor )
    {
        CColor &oValue = const_cast<CColor &>( oColor );

        return "[" + Number( oValue.GetR() ) + ", " + Number( oValue.GetG() ) + ", " + Number( oValue.GetB() ) + "]";
    }

    FLT Within( FLT nValue, FLT nMin, FLT nMax )
    {
        return ( nValue < nMin ) ? nMin : ( nValue > nMax ) ? nMax : nValue;
    }
}

BOOL CMesh::ModelPart( const ModelFile::SMaterial &oMaterial, SPart &oPart, std::string &strError )
{
        // glTF's metallic-roughness material as a "pbr" one, its images read
        // through faceColors; its extensions as a "layered" one around it;
        // its emission as a "glow"; its normal map as a bump map.
    BOOL        bMetalRough = ( oMaterial.anImage[ ModelFile::MAP_METALLIC_ROUGHNESS ] >= 0 ) ? TRUE : FALSE;
    FLT         nMetallic = Within( oMaterial.nMetallic, 0.0, 1.0 );
    FLT         nRoughness = Within( oMaterial.nRoughness, 0.0, 1.0 );
    std::string strMetalRough = "{ \"texture\": { \"type\": \"faceColors\", \"map\": \"metallicRoughness\", \"default\": [1, 1, 1] }, ";
    std::string strPbr = "{ \"type\": \"pbr\", \"influence\": 1, \"color\": { \"type\": \"faceColors\", \"sample\": \"uv\", \"default\": [1, 1, 1] }, ";

    strPbr += "\"metallic\": " + ( bMetalRough ? strMetalRough + "\"channel\": \"blue\", \"scale\": " + Number( nMetallic ) + " }" : Number( nMetallic ) ) + ", ";
    strPbr += "\"roughness\": " + ( bMetalRough ? strMetalRough + "\"channel\": \"green\", \"scale\": " + Number( nRoughness ) + " }" : Number( nRoughness ) ) + ", ";
    strPbr += "\"ior\": " + Number( Within( oMaterial.nIOR, 1.0, 5.0 ) ) + " }";

    CColor      oSheen( oMaterial.oSheen );
    BOOL        bSheen = ( oSheen.GetR() > 0.0 || oSheen.GetG() > 0.0 || oSheen.GetB() > 0.0 ) ? TRUE : FALSE;
    BOOL        bCoat = ( oMaterial.nClearcoat > 0.0 ) ? TRUE : FALSE;
    BOOL        bFilm = ( oMaterial.nIridescence > 0.0 ) ? TRUE : FALSE;
    std::string strMain = strPbr;

    if ( bSheen || bCoat || bFilm )
    {
        strMain = "{ \"type\": \"layered\", \"influence\": 1, \"base\": [ " + strPbr + " ]";
        if ( bSheen )
            strMain += ", \"sheen\": { \"color\": " + ColorText( oSheen ) + ", \"roughness\": " + Number( Within( oMaterial.nSheenRoughness, 0.0, 1.0 ) ) + " }";
        if ( bCoat )
            strMain += ", \"coat\": { \"weight\": " + Number( Within( oMaterial.nClearcoat, 0.0, 1.0 ) ) + ", \"ior\": 1.5, \"roughness\": " +
                       Number( Within( oMaterial.nClearcoatRoughness, 0.0, 1.0 ) ) + " }";
        if ( bFilm )
        {
            strMain += ", \"film\": { \"weight\": " + Number( Within( oMaterial.nIridescence, 0.0, 1.0 ) ) + ", \"ior\": " +
                       Number( Within( oMaterial.nIridescenceIOR, 1.0, 5.0 ) ) + ", \"thickness\": " +
                       Number( Within( oMaterial.nIridescenceThickness, 0.0, 5000.0 ) );
                // Without a coat, the film lies on the base material's index.
            if ( ! bCoat )
                strMain += ", \"over\": " + Number( Within( oMaterial.nIOR, 1.0, 5.0 ) );
            strMain += " }";
        }
        strMain += " }";
    }

    std::string strMaterials = "{ \"materials\": [ " + strMain;
    CColor      oEmissive( oMaterial.oEmissive );

    if ( oEmissive.GetR() > 0.0 || oEmissive.GetG() > 0.0 || oEmissive.GetB() > 0.0 )
    {
        std::string strColor = ColorText( oEmissive );

        if ( oMaterial.anImage[ ModelFile::MAP_EMISSIVE ] >= 0 )
            strColor = "{ \"type\": \"combine\", \"textures\": [ { \"type\": \"faceColors\", \"map\": \"emissive\", \"default\": [1, 1, 1] } ], \"color\": " +
                       strColor + " }";
        strMaterials += ", { \"type\": \"glow\", \"influence\": 1, \"color\": " + strColor + ", \"intensity\": " +
                        Number( Within( oMaterial.nEmissiveStrength, 0.0, 1000000.0 ) ) + " }";
    }
    strMaterials += " ] }";

    std::unique_ptr<IASLib::CJsonNode> pMaterials( RayJson::Parse( strMaterials ) );

    if ( ! pMaterials || ! oPart.oMaterials.FromJson( *pMaterials, "materials" ) )
    {
        strError = RayJson::GetError();
        return FALSE;
    }
    if ( oMaterial.anImage[ ModelFile::MAP_NORMAL ] >= 0 )
    {
        std::string strBump = "{ \"mode\": \"normal\", \"texture\": { \"type\": \"faceColors\", \"map\": \"normal\", \"default\": [0.5, 0.5, 1] }, "
                              "\"strength\": " + Number( Within( oMaterial.nNormalScale, 0.0, 100.0 ) ) + " }";
        std::unique_ptr<IASLib::CJsonNode> pBump( RayJson::Parse( strBump ) );
        std::shared_ptr<CBumpMap>          pNew( new CBumpMap );

        if ( ! pBump || ! pNew->FromJson( *pBump ) )
        {
            strError = RayJson::GetError();
            return FALSE;
        }
        oPart.pBump = pNew;
        oPart.bBump = TRUE;
    }
    return TRUE;
}

BOOL CMesh::MaterialMapFromJson( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pMap = oNode.get( "materialMap" );

    m_apParts.clear();
    m_anPartEntry.clear();
    if ( pMap == NULL )
        return TRUE;

    RayJson::CWhere oWhere( "materialMap" );

    if ( ! pMap->isObject() )
        return RayJson::Fail( "must be an object of part names, each { \"materials\": [...], \"bump\": {...} }" );

    const IASLib::CObjectNode &oMap = static_cast<const IASLib::CObjectNode &>( *pMap );

    for ( int nIndex = 0; nIndex < oMap.size(); nIndex++ )
    {
        static const char *const astrEntryFields[] = { "materials", "bump", NULL };
        const std::string       &strName = oMap.fieldNameString( nIndex );
        const IASLib::CJsonNode *pEntry = oMap.get( strName.c_str() );
        RayJson::CWhere          oEntryWhere( strName.c_str() );
        std::unique_ptr<SPart>   pPart( new SPart );

        if ( pEntry == NULL || ! RayJson::OnlyFields( *pEntry, astrEntryFields ) )
            return FALSE;
        if ( pEntry->get( "materials" ) == NULL )
            return RayJson::Fail( "needs \"materials\"" );
        pPart->strName = strName;
        if ( ! pPart->oMaterials.FromJson( *pEntry, "materials" ) )
            return FALSE;

        const IASLib::CJsonNode *pBump = pEntry->get( "bump" );

        if ( pBump )
        {
            RayJson::CWhere           oBumpWhere( "bump" );
            std::shared_ptr<CBumpMap> pNew( new CBumpMap );

            if ( ! pNew->FromJson( *pBump ) )
                return FALSE;
            pPart->pBump = pNew;
            pPart->bBump = TRUE;
        }
        m_apParts.push_back( std::move( pPart ) );
    }
    return TRUE;
}

void CMesh::MaterialMapToJson( IASLib::CObjectNode &oNode ) const
{
    BOOL bAny = FALSE;

    for ( const auto &pPart : m_apParts )
        bAny = bAny || ! pPart->bFromModel;
    if ( ! bAny )
        return;

    IASLib::CObjectNode *pMap = oNode.putObject( "materialMap" );

    for ( const auto &pPart : m_apParts )
    {
        if ( pPart->bFromModel )
            continue;

        IASLib::CObjectNode *pEntry = pMap->putObject( pPart->strName.c_str() );

        const_cast<CMaterialList &>( pPart->oMaterials ).ToJson( *pEntry->putArray( "materials" ) );
        if ( pPart->bBump && pPart->pBump )
            pPart->pBump->ToJson( *pEntry->putObject( "bump" ) );
    }
}

void CMesh::SetOuterPlacement( FLT nScale, const CVector &oRotation, const CVector &oTranslation )
{
    m_bOuter = TRUE;
    m_nOuterScale = nScale;
    m_oOuterRotation = oRotation;
    m_oOuterTranslation = oTranslation;
}

void CMesh::ApplyOuterToInline( void )
{
    if ( ! m_bOuter || IsFromFile() || ! m_pGeometry )
        return;

    const SGeometry      oOld = m_pGeometry->Given();
    const FLT            nToRadians = PI / 180.0;
    FLT                  nRX = m_oOuterRotation.GetX() * nToRadians;
    FLT                  nRY = m_oOuterRotation.GetY() * nToRadians;
    FLT                  nRZ = m_oOuterRotation.GetZ() * nToRadians;
    std::vector<CVector> aoVertices( oOld.aoVertices );
    std::vector<CVector> aoNormals( oOld.aoGivenNormals );

    for ( CVector &oVertex : aoVertices )
    {
        FLT anValue[ 3 ] = { oVertex.GetX() * m_nOuterScale, oVertex.GetY() * m_nOuterScale, oVertex.GetZ() * m_nOuterScale };

        RotateXYZ( anValue, nRX, nRY, nRZ );
        oVertex.Set( anValue[ 0 ] + m_oOuterTranslation.GetX(), anValue[ 1 ] + m_oOuterTranslation.GetY(),
                     anValue[ 2 ] + m_oOuterTranslation.GetZ() );
    }
    for ( CVector &oNormal : aoNormals )
    {
        FLT anValue[ 3 ] = { oNormal.GetX(), oNormal.GetY(), oNormal.GetZ() };

        RotateXYZ( anValue, nRX, nRY, nRZ );
        oNormal.Set( anValue[ 0 ], anValue[ 1 ], anValue[ 2 ] );
    }
    SetGeometry( aoVertices, oOld.anFaces, oOld.bSmooth, oOld.bDoubleSided, aoNormals, oOld.anUVs, oOld.aoGivenColors, oOld.abGivenHasColor,
                 NULL, oOld.aoRest, oOld.pCage, oOld.bCageFlipped );
}

void CMesh::ToJson( IASLib::CObjectNode &oNode )
{
    if ( IsFromFile() )
    {
        static const char *const astrAligns[] = { "none", "center", "bottom" };

        oNode.put( "file", RayJson::SceneFileName( m_strFile, m_strFilePath, m_pFileData ) );
        if ( m_pFileData && RayJson::EmbeddingData() )
        {
            RayJson::PutBinary( oNode, "data", m_pFileData );
        }
        if ( ! m_strNode.empty() )
            oNode.put( "node", m_strNode.c_str() );
        if ( ! m_strGltfMaterial.empty() )
            oNode.put( "gltfMaterial", m_strGltfMaterial.c_str() );
        if ( m_bNodeWorld )
            oNode.put( "nodeFrame", "world" );
        if ( m_bModelMaterials )
            RayJson::PutBool( oNode, "modelMaterials", TRUE );
        PoseToJson( oNode );
        if ( ! m_oGltfFiles.aoFiles.empty() )
        {
                // A .gltf's buffers and images go into an archive beside it,
                // under the names it gives them, and into a task's copy.
            std::string             strFolder = GltfFolder();
            IASLib::CObjectNode    *pFiles = RayJson::EmbeddingData() ? oNode.putObject( "files" ) : NULL;

            for ( size_t nFile = 0; nFile < m_oGltfFiles.aoFiles.size(); nFile++ )
            {
                const auto &oFile = m_oGltfFiles.aoFiles[ nFile ];

                RayJson::SceneFileName( strFolder + ModelFile::UnescapeUri( oFile.first ),
                                        ( nFile < m_astrGltfPaths.size() ) ? m_astrGltfPaths[ nFile ] : std::string(), oFile.second );
                if ( pFiles && oFile.second )
                    RayJson::PutBinary( *pFiles, oFile.first.c_str(), oFile.second );
            }
        }
        if ( m_nFitSize > 0.0 )
            RayJson::PutNumber( oNode, "fitSize", m_nFitSize );
        else
            RayJson::PutVector( oNode, "scale", m_oScale );
        RayJson::PutVector( oNode, "rotation", m_oRotation );
        oNode.put( "align", astrAligns[ m_nAlign ] );
        RayJson::PutVector( oNode, "translation", m_oTranslation );
            // (Unless it said, one that is pushed out keeps its sharp edges.)
        if ( ! m_pDisplacement || m_bSmoothGiven )
            RayJson::PutBool( oNode, "smooth", m_bSmooth );
        if ( m_nCreaseAngle > 0.0 )
            RayJson::PutNumber( oNode, "creaseAngle", m_nCreaseAngle );
        RayJson::PutBool( oNode, "doubleSided", m_bDoubleSided );
        SubdivisionToJson( oNode );
        DisplacementToJson( oNode );
        UVMapToJson( oNode );
        CutoutToJson( oNode );
        RayJson::PutColor( oNode, "color", m_oColor );
        m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
        BumpToJson( oNode );
        MaterialMapToJson( oNode );
        return;
    }

    static const SGeometry  oNone = SGeometry();
    const SGeometry        &oGeometry = m_pGeometry ? m_pGeometry->Given() : oNone;
    IASLib::CArrayNode     *pVertices = oNode.putArray( "vertices" );
    IASLib::CArrayNode     *pFaces = oNode.putArray( "faces" );

    if ( ! m_pDisplacement || m_bSmoothGiven )
        RayJson::PutBool( oNode, "smooth", m_bSmooth );
    RayJson::PutBool( oNode, "doubleSided", m_bDoubleSided );
    if ( ! oGeometry.aoGivenNormals.empty() )
    {
        IASLib::CArrayNode *pNormals = oNode.putArray( "normals" );

        for ( size_t nIndex = 0; nIndex < oGeometry.aoGivenNormals.size(); nIndex++ )
            RayJson::AddVector( *pNormals, oGeometry.aoGivenNormals[ nIndex ] );
    }
    SubdivisionToJson( oNode );
    DisplacementToJson( oNode );
    UVMapToJson( oNode );
    CutoutToJson( oNode );
    if ( ! oGeometry.anUVs.empty() )
    {
        IASLib::CArrayNode *pUVs = oNode.putArray( "uvs" );

        for ( size_t nIndex = 0; nIndex + 1 < oGeometry.anUVs.size(); nIndex += 2 )
            pUVs->addArray()->add( (double)oGeometry.anUVs[ nIndex ] )->add( (double)oGeometry.anUVs[ nIndex + 1 ] );
    }
    RayJson::PutColor( oNode, "color", m_oColor );
    m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
    BumpToJson( oNode );

    for ( size_t nIndex = 0; nIndex < oGeometry.aoVertices.size(); nIndex++ )
        RayJson::AddVector( *pVertices, oGeometry.aoVertices[ nIndex ] );
    if ( oGeometry.pCage )
    {
        size_t nFrom = 0;

        for ( int nCount : oGeometry.pCage->anCounts )
        {
            IASLib::CArrayNode *pFace = pFaces->addArray();

            for ( int nCorner = 0; nCorner < nCount; nCorner++ )
                pFace->add( oGeometry.anFaces[ (size_t)oGeometry.pCage->anFrom[ nFrom++ ] ] );
        }
        return;
    }
    for ( size_t nIndex = 0; nIndex + 2 < oGeometry.anFaces.size(); nIndex += 3 )
        pFaces->addArray()->add( oGeometry.anFaces[ nIndex ] )->add( oGeometry.anFaces[ nIndex + 1 ] )->add( oGeometry.anFaces[ nIndex + 2 ] );
}

BOOL CMesh::SubdivisionFromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrCutFields[] = { "levels", "size", "scheme", "creases", "corners", "creaseAngle", "borderCorners", "joinTriangles", NULL };
    const IASLib::CJsonNode *pCut = oNode.get( "subdivision" );
    const std::string        strLevels = "must be a whole number from 1 to " + std::to_string( RaySubdivision::MOST_LEVELS ) +
                                         ": how many times its faces are cut in four";

    m_bSubdivided = FALSE;
    m_oSubdivision = RaySubdivision::SSettings();
    m_bJoinTriangles = TRUE;
    if ( pCut == NULL )
        return TRUE;

    RayJson::CWhere          oWhere( "subdivision" );
    const IASLib::CJsonNode *pLevels = pCut->isObject() ? pCut->get( "levels" ) : pCut;
    std::string              strScheme = "catmull-clark", strCorners = "round";

    if ( ! pCut->isObject() && ! pCut->isNumber() )
        return RayJson::Fail( strLevels + ", or an object with \"levels\"" );
    if ( pLevels )
    {
        double dLevels = pLevels->isNumber() ? pLevels->doubleValue() : 0.0;
        BOOL   bSize = ( pCut->isObject() && pCut->get( "size" ) ) ? TRUE : FALSE;

        if ( bSize && ! ( dLevels >= 1.0 && dLevels <= (double)RaySubdivision::MOST_LEVELS_SEEN && dLevels == floor( dLevels ) ) )
            return RayJson::Fail( "levels must be a whole number from 1 to " + std::to_string( RaySubdivision::MOST_LEVELS_SEEN ) +
                                  ": how many times its faces are cut in four at most, however near they are" );
        if ( ! bSize && ! ( dLevels >= 1.0 && dLevels <= (double)RaySubdivision::MOST_LEVELS && dLevels == floor( dLevels ) ) )
            return RayJson::Fail( ( pCut->isObject() ? "levels " : "" ) + strLevels );
        m_oSubdivision.nLevels = (int)dLevels;
    }
    m_bSubdivided = TRUE;
    if ( ! pCut->isObject() )
        return TRUE;
    if ( ! RayJson::OnlyFields( *pCut, astrCutFields ) || ! RayJson::GetString( *pCut, "scheme", strScheme, FALSE ) ||
         ! RayJson::GetString( *pCut, "borderCorners", strCorners, FALSE ) ||
         ! RayJson::GetNumber( *pCut, "creaseAngle", m_oSubdivision.nCreaseAngle, FALSE ) ||
         ! RayJson::GetNumber( *pCut, "size", m_oSubdivision.nSize, FALSE ) ||
         ! RayJson::GetBool( *pCut, "joinTriangles", m_bJoinTriangles, FALSE ) )
        return FALSE;
    if ( pCut->get( "size" ) )
    {
        if ( ! ( m_oSubdivision.nSize >= 0.1 && m_oSubdivision.nSize <= 1000.0 ) )
            return RayJson::Fail( "size must be from 0.1 to 1000: how many pixels long the edges of its triangles may be" );
        if ( ! pLevels )
            m_oSubdivision.nLevels = RaySubdivision::MOST_LEVELS_SEEN;
    }
    if ( strScheme != "catmull-clark" && strScheme != "linear" )
        return RayJson::Fail( "scheme must be \"catmull-clark\" (smooth) or \"linear\" (cut, but the same shape)" );
    if ( strCorners != "round" && strCorners != "keep" )
        return RayJson::Fail( "borderCorners must be \"round\" or \"keep\"" );
    if ( ! ( m_oSubdivision.nCreaseAngle >= 0.0 && m_oSubdivision.nCreaseAngle <= 180.0 ) )
        return RayJson::Fail( "creaseAngle must be from 0 (off) to 180 degrees" );
    m_oSubdivision.bLinear = ( strScheme == "linear" ) ? TRUE : FALSE;
    m_oSubdivision.bKeepCorners = ( strCorners == "keep" ) ? TRUE : FALSE;
    if ( oNode.get( "file" ) && ( pCut->get( "creases" ) || pCut->get( "corners" ) ) )
        return RayJson::Fail( "creases and corners are for a mesh with its own \"vertices\"; a file holds its own, or takes a \"creaseAngle\"" );
    if ( ! oNode.get( "file" ) && pCut->get( "joinTriangles" ) )
        return RayJson::Fail( "joinTriangles is for a model loaded from a \"file\"" );
    return TRUE;
}

BOOL CMesh::CreasesFromJson( const IASLib::CJsonNode &oNode, const std::vector<int> &anFaces, RaySubdivision::SCage &oCage )
{
    const IASLib::CJsonNode *pCut = oNode.get( "subdivision" );

    if ( ! pCut || ! pCut->isObject() )
        return TRUE;

    RayJson::CWhere oWhere( "subdivision" );

    for ( int nList = 0; nList < 2; nList++ )
    {
        const char              *strList = nList ? "corners" : "creases";
        const int                nPlaces = nList ? 1 : 2;
        const IASLib::CJsonNode *pList = pCut->get( strList );

        if ( ! pList )
            continue;

        RayJson::CWhere     oListWhere( strList );
        const std::string   strWants = nList ? "must be a vertex, or [vertex, sharpness]" : "must be [a, b] or [a, b, sharpness]: the edge between two vertices";

        if ( ! pList->isArray() )
            return RayJson::Fail( nList ? "must be an array of vertices, or of [vertex, sharpness]" : "must be an array of [a, b] or [a, b, sharpness]" );
        for ( int nItem = 0; nItem < pList->size(); nItem++ )
        {
            RayJson::CWhere          oElement( "", nItem );
            const IASLib::CJsonNode &oItem = *pList->get( nItem );
            double                   adValue[ 3 ] = { 0.0, 0.0, 0.0 };
            FLT                      nSharpness = RaySubdivision::SHARP;

            if ( nList && oItem.isNumber() )
                adValue[ 0 ] = oItem.doubleValue();
            else
            {
                if ( ! oItem.isArray() || oItem.size() < nPlaces || oItem.size() > nPlaces + 1 )
                    return RayJson::Fail( strWants );
                for ( int nValue = 0; nValue < oItem.size(); nValue++ )
                {
                    if ( ! oItem.get( nValue )->isNumber() )
                        return RayJson::Fail( strWants );
                    adValue[ nValue ] = oItem.get( nValue )->doubleValue();
                }
                if ( oItem.size() > nPlaces )
                    nSharpness = (FLT)adValue[ nPlaces ];
            }
            for ( int nPlace = 0; nPlace < nPlaces; nPlace++ )
            {
                if ( ! ( adValue[ nPlace ] >= 0.0 && adValue[ nPlace ] < (double)oCage.anPoint.size() ) || adValue[ nPlace ] != floor( adValue[ nPlace ] ) )
                    return RayJson::Fail( "names a vertex the mesh doesn't have" );
            }
            if ( ! ( nSharpness >= 0.0 ) )
                return RayJson::Fail( "a sharpness must be 0 (smooth) or more; from 10 it is sharp however finely it is cut" );
            if ( nList )
            {
                oCage.aoCorners.push_back( std::make_pair( (int)adValue[ 0 ], nSharpness ) );
                continue;
            }

            RaySubdivision::SCrease oCrease;

            oCrease.nA = (int)adValue[ 0 ];
            oCrease.nB = (int)adValue[ 1 ];
            oCrease.nSharpness = nSharpness;
            if ( ! RaySubdivision::HasEdge( oCage, anFaces, oCrease.nA, oCrease.nB ) )
                return RayJson::Fail( "no face has an edge between those two vertices" );
            oCage.aoCreases.push_back( oCrease );
        }
    }
    return TRUE;
}

void CMesh::SubdivisionToJson( IASLib::CObjectNode &oNode ) const
{
    if ( ! m_bSubdivided )
        return;

    IASLib::CObjectNode *pCut = oNode.putObject( "subdivision" );

    pCut->put( "levels", m_oSubdivision.nLevels );
    if ( m_oSubdivision.nSize > 0.0 )
        RayJson::PutNumber( *pCut, "size", m_oSubdivision.nSize );
    pCut->put( "scheme", m_oSubdivision.bLinear ? "linear" : "catmull-clark" );
    if ( m_oSubdivision.nCreaseAngle > 0.0 )
        RayJson::PutNumber( *pCut, "creaseAngle", m_oSubdivision.nCreaseAngle );
    pCut->put( "borderCorners", m_oSubdivision.bKeepCorners ? "keep" : "round" );
    if ( IsFromFile() )
    {
        RayJson::PutBool( *pCut, "joinTriangles", m_bJoinTriangles );
        return;
    }
    if ( ! m_pGeometry || ! m_pGeometry->pCage )
        return;
    if ( ! m_pGeometry->pCage->aoCreases.empty() )
    {
        IASLib::CArrayNode *pCreases = pCut->putArray( "creases" );

        for ( const RaySubdivision::SCrease &oCrease : m_pGeometry->pCage->aoCreases )
            pCreases->addArray()->add( oCrease.nA )->add( oCrease.nB )->add( (double)oCrease.nSharpness );
    }
    if ( ! m_pGeometry->pCage->aoCorners.empty() )
    {
        IASLib::CArrayNode *pCorners = pCut->putArray( "corners" );

        for ( const std::pair<int, FLT> &oCorner : m_pGeometry->pCage->aoCorners )
            pCorners->addArray()->add( oCorner.first )->add( (double)oCorner.second );
    }
}

void CMesh::DisplacementToJson( IASLib::CObjectNode &oNode ) const
{
        // A mesh of the scene's own is written where an include put it.
    if ( m_pDisplacement )
        m_pDisplacement->ToJson( *oNode.putObject( "displacement" ), ( m_bOuter && ! IsFromFile() ) ? m_nOuterScale : 1.0 );
}

BOOL CMesh::DisplacementFromJson( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pPush = oNode.get( "displacement" );

    m_pDisplacement.reset();
    if ( ! pPush )
        return TRUE;

    RayJson::CWhere                 oWhere( "displacement" );
    std::shared_ptr<CDisplacement>  pNew = std::make_shared<CDisplacement>();

    if ( ! pNew->FromJson( *pPush ) )
        return FALSE;
    m_pDisplacement = pNew;
    return TRUE;
}

BOOL CMesh::ReadUVMap( const IASLib::CJsonNode &oNode, BOOL bUnused )
{
    (void)bUnused;
    const IASLib::CJsonNode *pMap = oNode.get( "uvMap" );

    if ( pMap )
    {
        static const char *const astrMapFields[] = { "axis", "center", "scale", NULL };
        static const char *const astrTypes[] = { "planar", "cylindrical", "spherical", "box" };
        RayJson::CWhere          oWhere( "uvMap" );
        std::string              strType;
        std::string              strAxis = "y";
        SUVMap                   oMap = m_oUVMap;

        if ( oNode.get( "uvs" ) )
            return RayJson::Fail( "a mesh takes \"uvs\" or a \"uvMap\", not both" );
        if ( ! RayJson::GetString( *pMap, "type", strType, TRUE ) || ! RayJson::OnlyFields( *pMap, astrMapFields ) ||
             ! RayJson::GetString( *pMap, "axis", strAxis, FALSE ) )
            return FALSE;

        oMap.nType = UVMAP_NONE;
        for ( int nType = 0; nType < 4; nType++ )
        {
            if ( strType == astrTypes[ nType ] )
                oMap.nType = nType + 1;
        }
        if ( oMap.nType == UVMAP_NONE )
            return RayJson::Fail( "unknown uvMap type \"" + strType + "\" (planar, cylindrical, spherical or box)" );
        if ( strAxis != "x" && strAxis != "y" && strAxis != "z" )
            return RayJson::Fail( "axis must be \"x\", \"y\" or \"z\"" );
        oMap.nAxis = strAxis[ 0 ] - 'x';

        oMap.bCenterGiven = ( pMap->get( "center" ) != NULL );
        if ( ! RayJson::GetVector( *pMap, "center", oMap.oCenter, FALSE ) )
            return FALSE;

        const IASLib::CJsonNode *pScale = pMap->get( "scale" );

        if ( pScale )
        {
            RayJson::CWhere oScaleWhere( "scale" );

            if ( ! pScale->isArray() || pScale->size() != 2 || ! pScale->get( 0 )->isNumber() || ! pScale->get( 1 )->isNumber() )
                return RayJson::Fail( "must be an array of two numbers, [u, v]" );
            oMap.anScale[ 0 ] = (FLT)pScale->get( 0 )->doubleValue();
            oMap.anScale[ 1 ] = (FLT)pScale->get( 1 )->doubleValue();
        }
        m_oUVMap = oMap;
    }

    return TRUE;
}

std::string CMesh::GltfFolder( void ) const
{
    size_t nSlash = m_strFile.find_last_of( "/\\" );

    return ( nSlash == std::string::npos ) ? std::string() : m_strFile.substr( 0, nSlash + 1 );
}

BOOL CMesh::ModelFromJson( const IASLib::CJsonNode &oNode, BOOL bSmooth, BOOL bDoubleSided )
{
    static const char *const astrAligns[] = { "none", "center", "bottom" };
    std::string              strAlign = astrAligns[ m_nAlign ];
    const IASLib::CJsonNode *pScale = oNode.get( "scale" );

    if ( ! RayJson::GetString( oNode, "file", m_strFile, TRUE ) ||
         ! RayJson::GetNumber( oNode, "fitSize", m_nFitSize, FALSE ) ||
         ! RayJson::GetVector( oNode, "rotation", m_oRotation, FALSE ) ||
         ! RayJson::GetString( oNode, "align", strAlign, FALSE ) ||
         ! RayJson::GetVector( oNode, "translation", m_oTranslation, FALSE ) )
        return FALSE;
    if ( m_strFile.empty() )
        return RayJson::Fail( "file can't be empty" );
    if ( oNode.get( "fitSize" ) && ! ( m_nFitSize > 0.0 ) )
        return RayJson::Fail( "fitSize must be more than 0" );
    if ( pScale )
    {
        RayJson::CWhere oWhere( "scale" );

        if ( oNode.get( "fitSize" ) )
            return RayJson::Fail( "a model takes a \"scale\" or a \"fitSize\", not both" );
        if ( pScale->isNumber() )
        {
            FLT nScale = (FLT)pScale->doubleValue();

            m_oScale.Set( nScale, nScale, nScale );
        }
        else if ( ! RayJson::ToVector( *pScale, m_oScale ) )
            return RayJson::Fail( "must be a number, or [x, y, z]" );
        if ( m_oScale.GetX() == 0.0 || m_oScale.GetY() == 0.0 || m_oScale.GetZ() == 0.0 )
            return RayJson::Fail( "can't be 0" );
    }

    m_nAlign = -1;
    for ( int nAlign = 0; nAlign < 3; nAlign++ )
    {
        if ( strAlign == astrAligns[ nAlign ] )
            m_nAlign = nAlign;
    }
    if ( m_nAlign < 0 )
    {
        m_nAlign = ALIGN_NONE;
        return RayJson::Fail( "unknown align \"" + strAlign + "\" (none, center or bottom)" );
    }

    std::string                 strData;
    std::string                 strError;
    const IASLib::CJsonNode    *pData = oNode.get( "data" );

    m_strNode.clear();
    m_strGltfMaterial.clear();
    if ( ! RayJson::GetString( oNode, "node", m_strNode, FALSE ) ||
         ! RayJson::GetString( oNode, "gltfMaterial", m_strGltfMaterial, FALSE ) )
        return FALSE;

    std::string strFrame = m_bNodeWorld ? "world" : "local";

    if ( ! RayJson::GetString( oNode, "nodeFrame", strFrame, FALSE ) ||
         ! RayJson::GetNumber( oNode, "creaseAngle", m_nCreaseAngle, FALSE ) )
        return FALSE;
    if ( strFrame != "local" && strFrame != "world" )
        return RayJson::Fail( "nodeFrame must be \"local\" (the node in its own frame) or \"world\" (where its parents put it)" );
    m_bNodeWorld = ( strFrame == "world" ) ? TRUE : FALSE;
    if ( oNode.get( "nodeFrame" ) && m_strNode.empty() )
        return RayJson::Fail( "nodeFrame is for a picked \"node\"" );
    if ( m_nCreaseAngle < 0.0 || m_nCreaseAngle > 180.0 )
        return RayJson::Fail( "creaseAngle must be from 0 (off) to 180 degrees" );
    if ( m_bSubdivided && m_nCreaseAngle > 0.0 )
        return RayJson::Fail( "a mesh with a \"subdivision\" has the smooth surface's own normals: give the subdivision the \"creaseAngle\"" );
    m_bModelMaterials = FALSE;
    if ( ! RayJson::GetBool( oNode, "modelMaterials", m_bModelMaterials, FALSE ) )
        return FALSE;
    if ( ! MaterialMapFromJson( oNode ) || ! PoseFromJson( oNode ) )
        return FALSE;

    if ( pData )
    {
            // The file's bytes, carried in a copy of the scene sent to a task.
        std::vector<unsigned char> anData;

        if ( ! RayJson::BinaryValue( *pData, anData ) )
            return RayJson::Fail( "data must be the model file's bytes, in base64" );
        strData.assign( anData.begin(), anData.end() );
        m_strFilePath.clear();
    }
    else if ( ! RayJson::ReadSceneFile( m_strFile, strData, m_strFilePath, strError ) )
        return RayJson::Fail( "can't open the model \"" + m_strFile + "\"" );

    m_oGltfFiles.aoFiles.clear();
    m_astrGltfPaths.clear();
    if ( ModelFile::IsGltf( strData, m_strFile ) )
    {
            // A .gltf names its buffers (and maybe PNG images) as other
            // files, beside it; a task's copy carries them in "files".
        std::vector<std::string>    astrUris;
        const IASLib::CJsonNode    *pFiles = oNode.get( "files" );

        if ( pFiles && ! pFiles->isObject() )
            return RayJson::Fail( "files must be an object of the files a .gltf names, in base64" );
        if ( ! ModelFile::GltfUris( strData, astrUris, strError ) )
            return RayJson::Fail( "the model \"" + m_strFile + "\" " + strError );
        for ( const std::string &strUri : astrUris )
        {
            std::string                 strFile, strPath;
            const IASLib::CJsonNode    *pFile = pFiles ? pFiles->get( strUri ) : NULL;

            if ( pFile )
            {
                std::vector<unsigned char> anData;

                if ( ! RayJson::BinaryValue( *pFile, anData ) )
                    return RayJson::Fail( "files: \"" + strUri + "\" must be the file's bytes, in base64" );
                strFile.assign( anData.begin(), anData.end() );
            }
            else if ( ! RayJson::ReadSceneFile( GltfFolder() + ModelFile::UnescapeUri( strUri ), strFile, strPath, strError ) )
            {
                    // A missing image only loses its color; a missing buffer is an error.
                std::string strLower( strUri );

                for ( char &chNext : strLower )
                    chNext = (char)tolower( (unsigned char)chNext );
                if ( strLower.size() >= 4 && strLower.compare( strLower.size() - 4, 4, ".png" ) == 0 )
                    continue;
                return RayJson::Fail( "can't open \"" + strUri + "\", which the model \"" + m_strFile + "\" names" );
            }
            m_oGltfFiles.aoFiles.push_back( std::make_pair( strUri, ShareFileData( strFile ) ) );
            m_astrGltfPaths.push_back( strPath );
        }
    }
    else if ( ModelFile::IsBlend( strData, m_strFile ) )
    {
        if ( ! m_strGltfMaterial.empty() || oNode.get( "files" ) || m_bModelMaterials || m_oPose.bGiven )
            return RayJson::Fail( "\"gltfMaterial\", \"files\", \"modelMaterials\" and \"pose\" are for glTF models" );
    }
    else if ( ! m_strNode.empty() || ! m_strGltfMaterial.empty() || oNode.get( "files" ) || m_bModelMaterials || m_oPose.bGiven )
        return RayJson::Fail( "\"node\" is for glTF and Blender models, and \"gltfMaterial\", \"files\", \"modelMaterials\" and \"pose\" for glTF ones" );

    m_bSmooth = bSmooth;
    m_bDoubleSided = bDoubleSided;
    if ( ! LoadModel( strData, m_strFile, strError ) )
        return RayJson::Fail( "the model \"" + m_strFile + "\" " + strError );
    m_pFileData = ShareFileData( strData );
    if ( PosePlays() )
        CPlaying::Read( this );
    return TRUE;
}

namespace
{
        // The cavity textures in a node, or anything in it: whether one
        // reads the surface's curvature, and the distance and corner of each
        // that reads its broad shape.
    void FindCavities( const IASLib::CJsonNode &oNode, BOOL &bCurvature, std::vector< std::pair<FLT, FLT> > &aoBroad )
    {
        if ( oNode.isArray() )
        {
            for ( int nIndex = 0; nIndex < (int)oNode.size(); nIndex++ )
            {
                if ( oNode.get( nIndex ) )
                    FindCavities( *oNode.get( nIndex ), bCurvature, aoBroad );
            }
            return;
        }

        const IASLib::CObjectNode *pObject = dynamic_cast<const IASLib::CObjectNode *>( &oNode );

        if ( ! pObject )
            return;

        const IASLib::CJsonNode *pType = oNode.get( "type" );

        if ( pType && pType->isTextual() && pType->textString() == "cavity" )
        {
            const IASLib::CJsonNode *pMode = oNode.get( "mode" );
            std::string              strMode = ( pMode && pMode->isTextual() ) ? pMode->textString() : std::string( "cavity" );

            if ( strMode == "cavity" )
                bCurvature = TRUE;
            else
            {
                const IASLib::CJsonNode *pDistance = oNode.get( "distance" );
                const IASLib::CJsonNode *pCorner = oNode.get( "corner" );
                std::pair<FLT, FLT>      oKey( ( pDistance && pDistance->isNumber() ) ? (FLT)pDistance->doubleValue() : CCavityTexture::DEFAULT_DISTANCE,
                                               ( pCorner && pCorner->isNumber() ) ? (FLT)pCorner->doubleValue() : CCavityTexture::DEFAULT_CORNER );

                if ( std::find( aoBroad.begin(), aoBroad.end(), oKey ) == aoBroad.end() )
                    aoBroad.push_back( oKey );
            }
        }
        for ( int nField = 0; nField < pObject->size(); nField++ )
        {
            if ( pObject->fieldValue( nField ) )
                FindCavities( *pObject->fieldValue( nField ), bCurvature, aoBroad );
        }
    }
}

BOOL CMesh::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "vertices", "faces", "normals", "uvs", "uvMap", "smooth", "doubleSided", "color", "materials", "bump",
                                              "file", "data", "scale", "fitSize", "rotation", "align", "translation", "node", "gltfMaterial", "files",
                                              "creaseAngle", "nodeFrame", "materialMap", "modelMaterials", "pose", "cutout",
                                              "subdivision", "displacement", NULL };
    static const char *const astrModelOnly[] = { "data", "scale", "fitSize", "rotation", "align", "translation", "node", "gltfMaterial", "files",
                                                 "creaseAngle", "nodeFrame", "materialMap", "modelMaterials", "pose", NULL };
    static const char *const astrInlineOnly[] = { "vertices", "faces", "normals", "uvs", NULL };
    std::vector<CVector>    aoVertices;
    std::vector<int>        anFaces;
    std::vector<CVector>    aoNormals;
    BOOL                    bGivenNormals = oNode.isObject() && ( oNode.get( "normals" ) != NULL );
        // Given normals are what smooth shading blends, so they make the
        // mesh smooth; saying "smooth": false with them is an error.
    BOOL                    bSmooth = bGivenNormals ? TRUE : m_bSmooth;
    BOOL                    bDoubleSided = m_bDoubleSided;

    if ( ! RayJson::OnlyFields( oNode, astrFields ) || ! SubdivisionFromJson( oNode ) || ! DisplacementFromJson( oNode ) )
        return FALSE;
        // A surface cut from a cage, or pushed out, is smooth unless it is
        // told not to be.
    if ( ( m_bSubdivided && ! m_oSubdivision.bLinear ) || m_pDisplacement )
        bSmooth = TRUE;
    m_bSmoothGiven = oNode.get( "smooth" ) ? TRUE : FALSE;
    if (
         ! RayJson::GetBool( oNode, "smooth", bSmooth, FALSE ) ||
         ! RayJson::GetBool( oNode, "doubleSided", bDoubleSided, FALSE ) ||
         ! RayJson::GetColor( oNode, "color", m_oColor, FALSE ) ||
         ! m_oMaterials.FromJson( oNode, "materials" ) ||
         ! BumpFromJson( oNode ) )
        return FALSE;
    m_bCavityTexture = FALSE;
    m_aoBroadKeys.clear();
    if ( oNode.get( "materials" ) )
        FindCavities( *oNode.get( "materials" ), m_bCavityTexture, m_aoBroadKeys );
    if ( oNode.get( "materialMap" ) )
        FindCavities( *oNode.get( "materialMap" ), m_bCavityTexture, m_aoBroadKeys );
    if ( bGivenNormals && ! bSmooth )
        return RayJson::Fail( "normals are only used by smooth shading, so \"smooth\" can't be false with them" );

    BOOL bFromFile = ( oNode.get( "file" ) != NULL );

    for ( int nField = 0; astrModelOnly[ nField ] && ! bFromFile; nField++ )
    {
        if ( oNode.get( astrModelOnly[ nField ] ) )
            return RayJson::Fail( std::string( "\"" ) + astrModelOnly[ nField ] + "\" places a model loaded from a \"file\"" );
    }
    for ( int nField = 0; astrInlineOnly[ nField ] && bFromFile; nField++ )
    {
        if ( oNode.get( astrInlineOnly[ nField ] ) )
            return RayJson::Fail( std::string( "a mesh takes its geometry from a \"file\" or from \"vertices\" and \"faces\", so not \"" ) +
                                  astrInlineOnly[ nField ] + "\" with a file" );
    }
    if ( ! ReadUVMap( oNode, FALSE ) || ! ReadCutout( oNode ) )
        return FALSE;
    if ( bFromFile )
    {
        if ( ! ModelFromJson( oNode, bSmooth, bDoubleSided ) )
            return FALSE;
        if ( m_pCutout && ! HasCutout() && GetFaceCount() > 0 )
        {
            RayJson::CWhere oWhere( "cutout" );
            return RayJson::Fail( "needs surface coordinates: the model's own, or a \"uvMap\"" );
        }
        return TRUE;
    }

    const IASLib::CJsonNode *pVertices = RayJson::Field( oNode, "vertices", TRUE );
    const IASLib::CJsonNode *pFaces = RayJson::Field( oNode, "faces", TRUE );
    std::shared_ptr<RaySubdivision::SCage> pCage;

    if ( m_bSubdivided )
        pCage = std::make_shared<RaySubdivision::SCage>();

    if ( pVertices == NULL || pFaces == NULL )
        return FALSE;

    {
        RayJson::CWhere oWhere( "vertices" );

        if ( ! pVertices->isArray() )
            return RayJson::Fail( "must be an array of [x, y, z] arrays" );
        aoVertices.resize( (size_t)pVertices->size() );
        for ( int nIndex = 0; nIndex < pVertices->size(); nIndex++ )
        {
            RayJson::CWhere oElement( "", nIndex );

            if ( ! RayJson::ToVector( *pVertices->get( nIndex ), aoVertices[ (size_t)nIndex ] ) )
                return FALSE;
        }
    }

    {
        RayJson::CWhere oWhere( "faces" );

        if ( ! pFaces->isArray() )
            return RayJson::Fail( "must be an array of [a, b, c] vertex indices" );
        anFaces.reserve( (size_t)pFaces->size() * 3 );
        for ( int nIndex = 0; nIndex < pFaces->size(); nIndex++ )
        {
            RayJson::CWhere             oElement( "", nIndex );
            const IASLib::CJsonNode    &oFace = *pFaces->get( nIndex );
            std::vector<int>            anCorners;

            if ( m_bSubdivided && ( ! oFace.isArray() || oFace.size() < 3 ) )
                return RayJson::Fail( "must be an array of three or more vertex indices" );
            if ( ! m_bSubdivided && ( ! oFace.isArray() || oFace.size() != 3 ) )
                return RayJson::Fail( "must be an array of three vertex indices (faces with more are for a mesh with a \"subdivision\")" );
            for ( int nCorner = 0; nCorner < oFace.size(); nCorner++ )
            {
                const IASLib::CJsonNode *pIndex = oFace.get( nCorner );
                double                   dIndex = ( pIndex && pIndex->isNumber() ) ? pIndex->doubleValue() : -1.0;

                if ( dIndex != floor( dIndex ) || dIndex < 0 || dIndex >= (double)aoVertices.size() )
                    return RayJson::Fail( "vertex indices must be whole numbers from 0 to " +
                                          std::to_string( (long)aoVertices.size() - 1 ) );
                anCorners.push_back( (int)dIndex );
            }
            if ( m_bSubdivided )
                RaySubdivision::AddFan( *pCage, anFaces.size() / 3, anCorners.size() );
            for ( size_t nCorner = 1; nCorner + 1 < anCorners.size(); nCorner++ )
            {
                anFaces.push_back( anCorners[ 0 ] );
                anFaces.push_back( anCorners[ nCorner ] );
                anFaces.push_back( anCorners[ nCorner + 1 ] );
            }
        }
    }

    if ( bGivenNormals )
    {
        const IASLib::CJsonNode *pNormals = oNode.get( "normals" );
        RayJson::CWhere          oWhere( "normals" );

        if ( ! pNormals->isArray() || pNormals->size() != (int)aoVertices.size() )
            return RayJson::Fail( "must be an array of [x, y, z] normals, one for each of the " +
                                  std::to_string( (long)aoVertices.size() ) + " vertices" );
        aoNormals.resize( aoVertices.size() );
        for ( int nIndex = 0; nIndex < pNormals->size(); nIndex++ )
        {
            RayJson::CWhere oElement( "", nIndex );

            if ( ! RayJson::ToVector( *pNormals->get( nIndex ), aoNormals[ (size_t)nIndex ] ) )
                return FALSE;
            if ( aoNormals[ (size_t)nIndex ].Magnitude() == 0.0 )
                return RayJson::Fail( "a normal can't be [0, 0, 0]" );
            aoNormals[ (size_t)nIndex ].Normalize();
        }
    }

    std::vector<FLT>            anUVs;
    const IASLib::CJsonNode    *pUVs = oNode.get( "uvs" );

    if ( pUVs )
    {
        RayJson::CWhere oWhere( "uvs" );

        if ( ! pUVs->isArray() || pUVs->size() != (int)aoVertices.size() )
            return RayJson::Fail( "must be an array of [u, v] pairs, one for each of the " +
                                  std::to_string( (long)aoVertices.size() ) + " vertices" );
        anUVs.reserve( aoVertices.size() * 2 );
        for ( int nIndex = 0; nIndex < pUVs->size(); nIndex++ )
        {
            const IASLib::CJsonNode *pPair = pUVs->get( nIndex );

            if ( ! pPair->isArray() || pPair->size() != 2 || ! pPair->get( 0 )->isNumber() || ! pPair->get( 1 )->isNumber() )
            {
                RayJson::CWhere oElement( "", nIndex );
                return RayJson::Fail( "must be a [u, v] pair" );
            }
            anUVs.push_back( (FLT)pPair->get( 0 )->doubleValue() );
            anUVs.push_back( (FLT)pPair->get( 1 )->doubleValue() );
        }
    }

    if ( pCage )
    {
        std::string strError;

        if ( anFaces.empty() )
            pCage.reset();
        else
        {
            pCage->anPoint = RaySubdivision::JoinPlaces( aoVertices );
            if ( ! CreasesFromJson( oNode, anFaces, *pCage ) )
                return FALSE;
            if ( ! CanCut( *pCage, strError ) )
                return RayJson::Fail( "the mesh " + strError );
            if ( bGivenNormals && ! m_oSubdivision.bLinear )
                return RayJson::Fail( "a mesh with a \"subdivision\" has the smooth surface's own normals, so it takes no \"normals\" unless the scheme is \"linear\"" );
        }
    }
    if ( ! SetGeometry( aoVertices, anFaces, bSmooth, bDoubleSided, aoNormals, anUVs, std::vector<CColor>(), std::vector<unsigned char>(), NULL,
                        std::vector<CVector>(), pCage ) )
        return FALSE;
    if ( m_pCutout && ! HasCutout() && GetFaceCount() > 0 )
    {
        RayJson::CWhere oWhere( "cutout" );
        return RayJson::Fail( "needs surface coordinates: \"uvs\" or a \"uvMap\"" );
    }
    return TRUE;
}

BOOL CMesh::ReadCutout( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pCut = oNode.get( "cutout" );

    m_pCutout.reset();
    if ( pCut == NULL )
        return TRUE;

    static const char *const astrCutFields[] = { "image", "channel", "cutoff", NULL };
    RayJson::CWhere          oWhere( "cutout" );
    std::shared_ptr<SCutout> pCutout = std::make_shared<SCutout>();
    std::string              strChannel = "alpha";
    const IASLib::CJsonNode *pImage = RayJson::Field( *pCut, "image", TRUE );

    if ( ! RayJson::OnlyFields( *pCut, astrCutFields ) || pImage == NULL ||
         ! RayJson::GetString( *pCut, "channel", strChannel, FALSE ) ||
         ! RayJson::GetNumber( *pCut, "cutoff", pCutout->nCutoff, FALSE ) )
        return FALSE;
    if ( ! ( pCutout->nCutoff >= 0.0 && pCutout->nCutoff <= 1.0 ) )
        return RayJson::Fail( "cutoff must be from 0 to 1" );
    pCutout->nChannel = CImageTexture::ChannelByName( strChannel );
    if ( pCutout->nChannel < 0 )
        return RayJson::Fail( "unknown channel \"" + strChannel + "\" (alpha, luminance, red, green or blue)" );

    std::shared_ptr<CImageTexture> pTexture = std::make_shared<CImageTexture>();

    {
        RayJson::CWhere oImageWhere( "image" );

        if ( ! pImage->isObject() )
            return RayJson::Fail( "must be an image, as an image texture gives one (\"file\", and \"scale\", \"offset\", \"repeat\")" );
        if ( ! pTexture->FromJson( *pImage ) )
            return FALSE;
    }
    if ( pCutout->nChannel == CImageTexture::CHANNEL_ALPHA && ! pTexture->HasAlpha() )
        return RayJson::Fail( "the image has no alpha: name another \"channel\" (luminance, for a black and white mask)" );
    pCutout->pImage = pTexture;
    m_pCutout = pCutout;
    return TRUE;
}

void CMesh::CutoutToJson( IASLib::CObjectNode &oNode ) const
{
    if ( ! m_pCutout || ! m_pCutout->pImage )
        return;

    IASLib::CObjectNode *pCut = oNode.putObject( "cutout" );

    m_pCutout->pImage->ToJson( *pCut->putObject( "image" ) );
    pCut->put( "channel", CImageTexture::ChannelName( m_pCutout->nChannel ) );
    RayJson::PutNumber( *pCut, "cutoff", m_pCutout->nCutoff );
}

void CMesh::SumAreasOf( const SGeometry &oGeometry, std::vector<FLT> &anSum )
{
    const std::vector<CVector> &aoVertices = oGeometry.aoVertices;
    int                         nFaces = oGeometry.FaceCount();

    if ( anSum.size() == (size_t)nFaces )
        return;

    FLT nSum = 0.0;

    anSum.resize( (size_t)nFaces );
    for ( int nFace = 0; nFace < nFaces; nFace++ )
    {
        CVector oA( aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 ] ] );
        CVector oB( aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 + 1 ] ] );
        CVector oC( aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 + 2 ] ] );
        CVector oAB( oB - oA );
        CVector oAC( oC - oA );
        CVector oCross( oAB.Cross( oAC ) );

        nSum = nSum + ( oCross.Magnitude() * 0.5 );
        anSum[ (size_t)nFace ] = nSum;
    }
}

void CMesh::SumAreas( void )
{
    if ( ! m_pGeometry )
        return;
    SumAreasOf( *m_pGeometry, m_anAreaSum );
    if ( m_aanBlurAreas.size() == m_apBlur.size() )
        return;
    m_aanBlurAreas.resize( m_apBlur.size() );
    for ( size_t nStep = 0; nStep < m_apBlur.size(); nStep++ )
        SumAreasOf( *m_apBlur[ nStep ], m_aanBlurAreas[ nStep ] );
}

void CMesh::PrepareShape( SGeometry &oGeometry )
{
    if ( m_bCavityTexture && ! oGeometry.bCavityBuilt )
    {
        BuildCavity( oGeometry );
        oGeometry.bCavityBuilt = TRUE;
    }
    for ( size_t nKey = 0; nKey < m_aoBroadKeys.size(); nKey++ )
    {
        if ( oGeometry.FindBroad( m_aoBroadKeys[ nKey ].first, m_aoBroadKeys[ nKey ].second ) )
            continue;

        SBroad oBroad;

        oBroad.nDistance = m_aoBroadKeys[ nKey ].first;
        oBroad.nCorner = m_aoBroadKeys[ nKey ].second;
        BuildBroad( oGeometry, oBroad );
        oGeometry.aoBroad.push_back( std::move( oBroad ) );
    }
}

void CMesh::PrepareToTrace( void )
{
    if ( GlowSamples() > 0 )
        SumAreas();
    if ( ( m_bCavityTexture || ! m_aoBroadKeys.empty() ) && m_pGeometry )
    {
            // Built once for each geometry, however many meshes share it.
        static std::mutex           s_oShapeLock;
        std::lock_guard<std::mutex> oLock( s_oShapeLock );

        PrepareShape( const_cast<SGeometry &>( *m_pGeometry ) );
        for ( const std::shared_ptr<const SGeometry> &pStep : m_apBlur )
            PrepareShape( const_cast<SGeometry &>( *pStep ) );
    }
}

BOOL CMesh::AimAt( const CVector &oFrom, FLT nU, FLT nV, CVector &oDirection, FLT &nWeight, FLT &nReach )
{
    CVector oMinimum;
    CVector oMaximum;

    if ( ! m_pGeometry || m_pGeometry->FaceCount() == 0 || ! GetBounds( oMinimum, oMaximum ) )
        return FALSE;
    SumAreas();
    if ( nU < 0.5 )
    {
            // Over the bounding sphere's cone. The weight is worked out
            // again where the ray lands.
        CVector oSum( oMinimum + oMaximum );
        CVector oSpan( oMaximum - oMinimum );

        if ( ! AimAtBall( oFrom, oSum * 0.5, oSpan.Magnitude() * 0.5, nU * 2.0, nV, oDirection, nWeight, nReach ) )
            return FALSE;
        nWeight = 1.0;
        return TRUE;
    }

        // Toward a point spread evenly over the faces by area.
    const SGeometry            &oGeometry = *Now();
    const std::vector<FLT>     &anAreaSum = AreasNow();
    const std::vector<CVector> &aoVertices = oGeometry.aoVertices;

    FLT     nTotal = anAreaSum.back();

    if ( ! ( nTotal > 0.0 ) )
        return FALSE;

    FLT     nPick = ( ( nU * 2.0 ) - 1.0 ) * nTotal;
    size_t  nFace = (size_t)( std::upper_bound( anAreaSum.begin(), anAreaSum.end(), nPick ) - anAreaSum.begin() );

    if ( nFace >= anAreaSum.size() )
        nFace = anAreaSum.size() - 1;

    FLT     nBefore = ( nFace > 0 ) ? anAreaSum[ nFace - 1 ] : 0.0;
    FLT     nArea = anAreaSum[ nFace ] - nBefore;
    FLT     nS = ( nArea > 0.0 ) ? ( nPick - nBefore ) / nArea : 0.5;

    nS = ( nS < 0.0 ) ? 0.0 : ( ( nS > 1.0 ) ? 1.0 : nS );

        // Evenly over the triangle (the square root folds the unit square
        // onto it).
    FLT     nRoot = SQRT( nS );
    CVector oA( PlacePoint( aoVertices[ (size_t)oGeometry.anKept[ nFace * 3 ] ] ) );
    CVector oB( PlacePoint( aoVertices[ (size_t)oGeometry.anKept[ nFace * 3 + 1 ] ] ) );
    CVector oC( PlacePoint( aoVertices[ (size_t)oGeometry.anKept[ nFace * 3 + 2 ] ] ) );
    CVector oPartA( oA * ( 1.0 - nRoot ) );
    CVector oPartB( oB * ( nRoot * ( 1.0 - nV ) ) );
    CVector oPartC( oC * ( nRoot * nV ) );
    CVector oAB( oPartA + oPartB );
    CVector oPoint( oAB + oPartC );
    CVector oFromAt( oFrom );
    CVector oTo( oPoint - oFromAt );
    FLT     nDistance = oTo.Magnitude();

    if ( ! ( nDistance > 1e-9 * ( 1.0 + oFromAt.Magnitude() ) ) )
        return FALSE;
    oDirection = oTo * ( 1.0 / nDistance );
    nReach = ( nDistance * 1.0001 ) + 1e-9;
        // A note for AimWeight: how far the point was, so a ray that met
        // another face before it (one hiding it) doesn't count.
    nWeight = - nDistance;
    return TRUE;
}

FLT CMesh::AimWeight( CRay &oRay, const CVector &oFrom, const CVector &oDirection, const CVector &oHit, FLT nWeight )
{
    CVector oMinimum;
    CVector oMaximum;
    CVector oFromAt( oFrom );
    CVector oHitAt( oHit );
    CVector oTo( oHitAt - oFromAt );
    FLT     nDistance = oTo.Magnitude();

    const SRayHit  *pRecord = oRay.HitOf( this );
    int             nHitFace = pRecord ? pRecord->nIndex : -1;

    SumAreas();
    if ( ! m_pGeometry || nHitFace < 0 || nHitFace >= Now()->FaceCount() || AreasNow().empty() ||
         ! GetBounds( oMinimum, oMaximum ) || ! ( nDistance > 0.0 ) )
        return 0.0;
        // A point on a face that another face hides.
    if ( nWeight < 0.0 && nDistance < ( - nWeight ) * ( 1.0 - 1e-6 ) - 1e-9 )
        return 0.0;

        // The chance the cone picked it: even over the cone, if it is in it.
    CVector oSum( oMinimum + oMaximum );
    CVector oSpan( oMaximum - oMinimum );
    CVector oCenter( oSum * 0.5 );
    FLT     nRadius = oSpan.Magnitude() * 0.5;
    CVector oAlong( oDirection );
    FLT     nCone = RayShared::BallDensity<FLT>( RayBridge::Vec( oFromAt ), RayBridge::Vec( oCenter ), nRadius, RayBridge::Vec( oDirection ) );

        // The chance the faces picked it: by the face's area seen from
        // there, d^2 / ( area cos ).
    CVector oFaceNormal( PlaceDirection( Now()->aoFaceNormals[ (size_t)nHitFace ] ) );
    FLT     nCosAt = ABS( oFaceNormal.Dot( oAlong ) );
    FLT     nArea = 0.0;
        // The faces' area where they are (an instance's grows with its scale).
    FLT     nTotal = m_pPlace ? AreasNow().back() * m_pPlace->AreaScale() : AreasNow().back();

    if ( nCosAt > 1e-12 )
        nArea = ( nDistance * nDistance ) / ( nTotal * nCosAt );
    else
        return ( nCone > 0.0 ) ? 2.0 / nCone : 0.0;

    FLT nChance = ( 0.5 * nCone ) + ( 0.5 * nArea );

    return ( nChance > 0.0 ) ? 1.0 / nChance : 0.0;
}

CMesh::SPlace CMesh::SPlace::Make( FLT nScale, const CVector &oRotation, const CVector &oMove )
{
    return Make( CVector( nScale, nScale, nScale ), oRotation, oMove );
}

CMesh::SPlace CMesh::SPlace::Make( const CVector &oScale, const CVector &oRotation, const CVector &oMove )
{
    SPlace  oPlace;
    CVector oBy( oScale );
    CVector oTurn( oRotation );
    FLT     nX = oTurn.GetX() * PI / 180.0;
    FLT     nY = oTurn.GetY() * PI / 180.0;
    FLT     nZ = oTurn.GetZ() * PI / 180.0;

        // Each column is where an axis goes.
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        FLT anAxis[ 3 ] = { 0.0, 0.0, 0.0 };

        anAxis[ nAxis ] = 1.0;
        if ( nX != 0.0 || nY != 0.0 || nZ != 0.0 )
            RotateXYZ( anAxis, nX, nY, nZ );
        for ( int nRow = 0; nRow < 3; nRow++ )
            oPlace.anTurn[ nRow ][ nAxis ] = anAxis[ nRow ];
    }
    oPlace.anScale[ 0 ] = oBy.GetX();
    oPlace.anScale[ 1 ] = oBy.GetY();
    oPlace.anScale[ 2 ] = oBy.GetZ();
    oPlace.bUniform = ( oPlace.anScale[ 0 ] == oPlace.anScale[ 1 ] && oPlace.anScale[ 1 ] == oPlace.anScale[ 2 ] ) ? TRUE : FALSE;
    oPlace.oMove = oMove;
    return oPlace;
}

FLT CMesh::SPlace::AreaScale( void ) const
{
    if ( bUniform )
        return anScale[ 0 ] * anScale[ 0 ];
    return pow( anScale[ 0 ] * anScale[ 1 ] * anScale[ 2 ], 2.0 / 3.0 );
}

CVector CMesh::SPlace::Point( const CVector &oPoint ) const
{
    CVector oIn( oPoint );
    CVector oBy( oMove );
    FLT     anIn[ 3 ] = { oIn.GetX() * anScale[ 0 ], oIn.GetY() * anScale[ 1 ], oIn.GetZ() * anScale[ 2 ] };

    return CVector( ( anTurn[ 0 ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ 0 ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ 0 ][ 2 ] * anIn[ 2 ] ) + oBy.GetX(),
                    ( anTurn[ 1 ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ 1 ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ 1 ][ 2 ] * anIn[ 2 ] ) + oBy.GetY(),
                    ( anTurn[ 2 ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ 2 ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ 2 ][ 2 ] * anIn[ 2 ] ) + oBy.GetZ() );
}

CVector CMesh::SPlace::Direction( const CVector &oDirection ) const
{
    CVector oIn( oDirection );
    FLT     anIn[ 3 ] = { oIn.GetX(), oIn.GetY(), oIn.GetZ() };

        // A normal goes by the inverse transpose: under a scale that differs
        // between axes, divided by it (a uniform one only changes its length).
    if ( ! bUniform )
    {
        FLT nLength = 0.0;

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anIn[ nAxis ] /= anScale[ nAxis ];
            nLength += anIn[ nAxis ] * anIn[ nAxis ];
        }
        nLength = sqrt( nLength );
        if ( nLength > 0.0 )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anIn[ nAxis ] /= nLength;
        }
    }
    return CVector( ( anTurn[ 0 ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ 0 ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ 0 ][ 2 ] * anIn[ 2 ] ),
                    ( anTurn[ 1 ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ 1 ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ 1 ][ 2 ] * anIn[ 2 ] ),
                    ( anTurn[ 2 ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ 2 ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ 2 ][ 2 ] * anIn[ 2 ] ) );
}

CVector CMesh::SPlace::Unpoint( const CVector &oPoint ) const
{
    CVector oIn( oPoint );
    CVector oBy( oMove );
    FLT     anIn[ 3 ] = { oIn.GetX() - oBy.GetX(), oIn.GetY() - oBy.GetY(), oIn.GetZ() - oBy.GetZ() };

        // The turn's inverse is its transpose.
    return CVector( ( ( anTurn[ 0 ][ 0 ] * anIn[ 0 ] ) + ( anTurn[ 1 ][ 0 ] * anIn[ 1 ] ) + ( anTurn[ 2 ][ 0 ] * anIn[ 2 ] ) ) / anScale[ 0 ],
                    ( ( anTurn[ 0 ][ 1 ] * anIn[ 0 ] ) + ( anTurn[ 1 ][ 1 ] * anIn[ 1 ] ) + ( anTurn[ 2 ][ 1 ] * anIn[ 2 ] ) ) / anScale[ 1 ],
                    ( ( anTurn[ 0 ][ 2 ] * anIn[ 0 ] ) + ( anTurn[ 1 ][ 2 ] * anIn[ 1 ] ) + ( anTurn[ 2 ][ 2 ] * anIn[ 2 ] ) ) / anScale[ 2 ] );
}

void CMesh::SPlace::Unray( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT anLocalOrigin[ 3 ], FLT anLocalDirection[ 3 ] ) const
{
    CVector oBy( oMove );
    FLT     anIn[ 3 ] = { anOrigin[ 0 ] - oBy.GetX(), anOrigin[ 1 ] - oBy.GetY(), anOrigin[ 2 ] - oBy.GetZ() };

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        anLocalOrigin[ nAxis ] = ( ( anTurn[ 0 ][ nAxis ] * anIn[ 0 ] ) + ( anTurn[ 1 ][ nAxis ] * anIn[ 1 ] ) +
                                   ( anTurn[ 2 ][ nAxis ] * anIn[ 2 ] ) ) / anScale[ nAxis ];
        anLocalDirection[ nAxis ] = ( ( anTurn[ 0 ][ nAxis ] * anDirection[ 0 ] ) + ( anTurn[ 1 ][ nAxis ] * anDirection[ 1 ] ) +
                                      ( anTurn[ 2 ][ nAxis ] * anDirection[ 2 ] ) ) / anScale[ nAxis ];
    }
}

void CMesh::LocalRay( CRay &oRay, FLT anOrigin[ 3 ], FLT anDirection[ 3 ] ) const
{
    FLT anSceneOrigin[ 3 ] = { oRay.GetX(), oRay.GetY(), oRay.GetZ() };
    FLT anSceneDirection[ 3 ] = { oRay.GetI(), oRay.GetJ(), oRay.GetK() };

    if ( m_pPlace )
        m_pPlace->Unray( anSceneOrigin, anSceneDirection, anOrigin, anDirection );
    else
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anOrigin[ nAxis ] = anSceneOrigin[ nAxis ];
            anDirection[ nAxis ] = anSceneDirection[ nAxis ];
        }
    }
}

void CMesh::CopyOf( CMesh *pSource, const SPlace &oPlace )
{
    m_pGeometry = pSource->m_pGeometry;
    m_apBlur = pSource->m_apBlur;
    m_aanBlurAreas.clear();
    m_pPlace.reset( new SPlace( oPlace ) );
    m_pFaceSource = pSource;
    m_bSmooth = pSource->m_bSmooth;
    m_bDoubleSided = pSource->m_bDoubleSided;
    m_anAreaSum.clear();

        // Textures are looked up where they were on the mesh, so they move,
        // turn and grow with the copy: the mesh's texture frame (or the
        // scene's space) after the placement's inverse.
    STextureFrame   oFrame;
    FLT             anInverse[ 12 ];

    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        CVector oBy( oPlace.oMove );
        FLT     anMove[ 3 ] = { oBy.GetX(), oBy.GetY(), oBy.GetZ() };

        for ( int nColumn = 0; nColumn < 3; nColumn++ )
            anInverse[ nRow * 4 + nColumn ] = oPlace.anTurn[ nColumn ][ nRow ] / oPlace.anScale[ nRow ];
        anInverse[ nRow * 4 + 3 ] = - ( ( anInverse[ nRow * 4 ] * anMove[ 0 ] ) + ( anInverse[ nRow * 4 + 1 ] * anMove[ 1 ] ) +
                                        ( anInverse[ nRow * 4 + 2 ] * anMove[ 2 ] ) );
    }
    if ( pSource->m_pTextureFrame )
    {
        const FLT *anOuter = pSource->m_pTextureFrame->anMatrix;

        for ( int nRow = 0; nRow < 3; nRow++ )
        {
            for ( int nColumn = 0; nColumn < 4; nColumn++ )
            {
                FLT nSum = ( nColumn == 3 ) ? anOuter[ nRow * 4 + 3 ] : 0.0;

                for ( int nK = 0; nK < 3; nK++ )
                    nSum += anOuter[ nRow * 4 + nK ] * anInverse[ nK * 4 + nColumn ];
                oFrame.anMatrix[ nRow * 4 + nColumn ] = nSum;
            }
        }
    }
    else
    {
        for ( int nAt = 0; nAt < 12; nAt++ )
            oFrame.anMatrix[ nAt ] = anInverse[ nAt ];
    }
    m_pTextureFrame = std::make_shared<const STextureFrame>( oFrame );
}

void CMesh::ForgetGeometry( void )
{
    m_pGeometry.reset();
    m_apBlur.clear();
    m_aanBlurAreas.clear();
    m_pFaceSource = NULL;
    m_anAreaSum.clear();
}

int CMesh::GlowSamples( void )
{
    if ( m_pFaceSource && ! m_bOwnMaterials )
        return GlowSamplesOf( m_pFaceSource->GetMaterials() );
    return CObjects::GlowSamples();
}
