/*************************************************************************
*   GltfFile                                                             *
*                                                                        *
*   Reads glTF 2.0 models, .gltf (JSON, with its buffers in other files  *
*   or in data: URIs) and .glb (the binary container), into the same     *
*   triangle model as STL and OBJ. See ModelFile.h for what is read.     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "DracoDecoder.h"
#include "ModelFile.h"
#include "ImageTexture.h"
#include "JpegImage.h"
#include "PngImage.h"
#include "Rig.h"
#include "WebpImage.h"
#include "SceneJson.h"
#include "JSON/JsonNode.h"

#include <math.h>
#include <string.h>
#include <map>
#include <memory>

namespace
{
    uint32_t Get32( const unsigned char *pData )
    {
        return (uint32_t)pData[ 0 ] | ( (uint32_t)pData[ 1 ] << 8 ) | ( (uint32_t)pData[ 2 ] << 16 ) | ( (uint32_t)pData[ 3 ] << 24 );
    }

    BOOL FromBase64( const std::string &strText, std::string &strOut )
    {
        static const char *strDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        uint32_t nBits = 0;
        int      nCount = 0;

        strOut.clear();
        for ( char chNext : strText )
        {
            if ( chNext == '=' )
                break;
            if ( chNext == '\r' || chNext == '\n' || chNext == ' ' )
                continue;

            const char *pFound = strchr( strDigits, chNext );

            if ( pFound == NULL || chNext == '\0' )
                return FALSE;
            nBits = ( nBits << 6 ) | (uint32_t)( pFound - strDigits );
            nCount += 6;
            if ( nCount >= 8 )
            {
                nCount -= 8;
                strOut += (char)( ( nBits >> nCount ) & 0xFF );
            }
        }
        return TRUE;
    }

    using ModelFile::SMatrix;

    class CGltfReader
    {
        public:
            CGltfReader( const ModelFile::SGltfFiles *pFiles, ModelFile::SModel &oModel, std::string &strError ) :
                m_pFiles( pFiles ), m_oModel( oModel ), m_strError( strError ), m_pRoot( NULL ),
                m_bNormals( TRUE ), m_bCoords( TRUE ), m_bAnyColor( FALSE ) {}
            ~CGltfReader( void ) { delete m_pRoot; }

            BOOL Read( const std::string &strData, const std::string &strNode );
            std::string                     m_strMaterial;   // only primitives with this material, if set
            BOOL                            m_bWorld = FALSE;   // a picked node placed by its parents' transforms too
            BOOL                            m_bMaterialImages = FALSE;  // decode the metallicRoughness, normal and emissive images too
            std::shared_ptr<ModelFile::SRig> m_pRig;            // filled in with what bends the model, if there is one

        private:
            const ModelFile::SGltfFiles    *m_pFiles;
            ModelFile::SModel              &m_oModel;
            std::string                    &m_strError;
            IASLib::CJsonNode              *m_pRoot;
            std::vector<std::string>        m_astrBuffers;
            std::vector<CVector>            m_aoNormals;     // all the vertices' normals so far
            std::vector<FLT>                m_anCoords;      // and coordinates
            BOOL                            m_bNormals;      // every primitive so far had normals
            BOOL                            m_bCoords;       // and coordinates
            BOOL                            m_bAnyColor;
            std::vector<CColor>             m_aoFaceColors;
            std::vector<double>             m_adDracoColorCoords;    // a Draco primitive's base color coordinates
            int                             m_nNode = -1;            // the node whose mesh is being read
            int                             m_nSkin = -1;            // and its skin, or -1 (with m_pRig)
            int                             m_nHolds = 0;            // a skinned primitive's joints a vertex
            std::vector<double>             m_adJoints;              // and what they are
            std::vector<double>             m_adWeights;             // and how much each holds
                // Decoded base color images, by image index (width 0: none).
            struct SImage { std::shared_ptr<const CImageTexture::SImage> pImage; BOOL bTried = FALSE; };
            std::vector<SImage>             m_aoImages;

            BOOL Fail( const std::string &strWhy ) { m_strError = strWhy; return FALSE; }
            const IASLib::CJsonNode *Array( const char *strName ) const;
            BOOL Number( const IASLib::CJsonNode *pNode, const char *strField, double &dValue ) const;
            BOOL LoadBuffers( const std::string &strBinary );
            BOOL Uri( const std::string &strUri, std::string &strOut, const char *strWhat );
            BOOL BufferView( int nView, std::string &strOut );
            BOOL DracoPrimitive( const IASLib::CJsonNode &oPrimitive, const IASLib::CJsonNode &oDraco, std::vector<double> &adPoints,
                                 std::vector<double> &adNormals, std::vector<double> &adCoords, std::vector<size_t> &anOrder );
            BOOL Accessor( int nIndex, int nWidth, std::vector<double> &adOut );
            SMatrix NodeMatrix( const IASLib::CJsonNode &oNode ) const;
            void NodeParts( const IASLib::CJsonNode &oNode, double adT[ 3 ], double adR[ 4 ], double adS[ 3 ] ) const;
                // The nodes, skins and animations, for m_pRig, and one
                // primitive's part in it.
            BOOL RigNodes( void );
            BOOL RigSkins( void );
            BOOL RigClips( void );
            BOOL RigMorphs( const IASLib::CJsonNode &oPrimitive, BOOL bDraco, ModelFile::SRig::SPiece &oPiece );
            BOOL RigPiece( const IASLib::CJsonNode &oPrimitive, const IASLib::CJsonNode *pAttributes, BOOL bDraco, const std::vector<double> &adPoints,
                           const std::vector<double> &adNormals );
            BOOL Node( int nIndex, const SMatrix &oMatrix, int nDepth );
            BOOL Primitive( const IASLib::CJsonNode &oPrimitive, const SMatrix &oMatrix );
            BOOL BaseColor( int nMaterial, CColor &oFactor, int &nImage, int &nTexCoord );
            const CImageTexture::SImage *Image( int nImage );
                // A texture info's image (its texture's source), or -1.
            int  TextureImage( const IASLib::CJsonNode *pInfo );
                // An image's index in the model's apImages, adding it if it
                // decodes; -1 if it doesn't.
            int  ModelImage( int nImage );
                // A material's settings, for a part's aoPartMaterials.
            void Material( int nMaterial, ModelFile::SMaterial &oOut );
    };

    const IASLib::CJsonNode *CGltfReader::Array( const char *strName ) const
    {
        const IASLib::CJsonNode *pArray = m_pRoot->get( strName );

        return ( pArray && pArray->isArray() ) ? pArray : NULL;
    }

    BOOL CGltfReader::Number( const IASLib::CJsonNode *pNode, const char *strField, double &dValue ) const
    {
        const IASLib::CJsonNode *pValue = pNode ? pNode->get( strField ) : NULL;

        if ( pValue == NULL || ! pValue->isNumber() )
            return FALSE;
        dValue = pValue->doubleValue();
        return TRUE;
    }

    BOOL CGltfReader::Uri( const std::string &strUri, std::string &strOut, const char *strWhat )
    {
        if ( strUri.compare( 0, 5, "data:" ) == 0 )
        {
            size_t nComma = strUri.find( ',' );

            if ( nComma == std::string::npos || strUri.rfind( ";base64", nComma ) == std::string::npos ||
                 ! FromBase64( strUri.substr( nComma + 1 ), strOut ) )
                return Fail( std::string( "a " ) + strWhat + "'s data: URI isn't base64" );
            return TRUE;
        }
        if ( m_pFiles )
        {
            for ( const auto &oFile : m_pFiles->aoFiles )
            {
                if ( oFile.first == strUri && oFile.second )
                {
                    strOut = *oFile.second;
                    return TRUE;
                }
            }
        }
        return Fail( std::string( "its " ) + strWhat + " \"" + strUri + "\" is missing" );
    }

    BOOL CGltfReader::BufferView( int nView, std::string &strOut )
    {
        const IASLib::CJsonNode *pViews = Array( "bufferViews" );
        const IASLib::CJsonNode *pView = ( pViews && nView >= 0 ) ? pViews->get( nView ) : NULL;
        double                   dBuffer = 0.0, dOffset = 0.0, dLength = 0.0;

        if ( pView == NULL || ! pView->isObject() || ! Number( pView, "byteLength", dLength ) )
            return FALSE;
        Number( pView, "buffer", dBuffer );
        Number( pView, "byteOffset", dOffset );
        if ( dBuffer < 0.0 || (size_t)dBuffer >= m_astrBuffers.size() || dOffset < 0.0 || dLength < 0.0 ||
             (size_t)dOffset + (size_t)dLength > m_astrBuffers[ (size_t)dBuffer ].size() )
            return FALSE;
        strOut = m_astrBuffers[ (size_t)dBuffer ].substr( (size_t)dOffset, (size_t)dLength );
        return TRUE;
    }

        // A Draco-compressed primitive: its attributes are named by the
        // extension's own ids, and every corner of the decoded mesh becomes
        // a vertex, joined with the others where all its values match.
    BOOL CGltfReader::DracoPrimitive( const IASLib::CJsonNode &oPrimitive, const IASLib::CJsonNode &oDraco, std::vector<double> &adPoints,
                                      std::vector<double> &adNormals, std::vector<double> &adCoords, std::vector<size_t> &anOrder )
    {
        const IASLib::CJsonNode *pAttributes = oDraco.get( "attributes" );
        double                   dView = -1.0;
        std::string              strBytes, strWhy;
        Draco::SMesh             oMesh;

        if ( ! Number( &oDraco, "bufferView", dView ) || ! BufferView( (int)dView, strBytes ) )
            return Fail( "a Draco primitive's bufferView is missing" );
        if ( ! Draco::Decode( (const unsigned char *)strBytes.data(), strBytes.size(), oMesh, strWhy ) )
            return Fail( "a Draco primitive " + strWhy );

        auto Attribute = [ & ]( const std::string &strName, int nWidth ) -> const Draco::SAttribute *
        {
            double dId = -1.0;

            if ( ! Number( pAttributes, strName.c_str(), dId ) )
                return NULL;

            const Draco::SAttribute *pFound = oMesh.ByUniqueId( (int)dId );

            return ( pFound && pFound->nComponents >= nWidth ) ? pFound : NULL;
        };
        double dMaterial = -1.0;
        int    nColorCoord = 0;

        if ( Number( &oPrimitive, "material", dMaterial ) )
        {
            CColor oIgnored;
            int    nIgnored = -1;

            BaseColor( (int)dMaterial, oIgnored, nIgnored, nColorCoord );
        }

        const Draco::SAttribute *pPositions = Attribute( "POSITION", 3 );
        const Draco::SAttribute *pNormals = Attribute( "NORMAL", 3 );
        const Draco::SAttribute *pCoords = Attribute( "TEXCOORD_0", 2 );
        const Draco::SAttribute *pColorCoords = Attribute( "TEXCOORD_" + std::to_string( nColorCoord ), 2 );

        if ( pPositions == NULL )
            return Fail( "a Draco primitive has no POSITION" );

            // A skinned one's joints and weights, a set of four at a time.
        std::vector<const Draco::SAttribute *> apHolds;

        m_adJoints.clear();
        m_adWeights.clear();
        for ( int nSet = 0; m_nSkin >= 0; nSet++ )
        {
            const Draco::SAttribute *pJoints = Attribute( "JOINTS_" + std::to_string( nSet ), 4 );
            const Draco::SAttribute *pWeights = Attribute( "WEIGHTS_" + std::to_string( nSet ), 4 );

            if ( pJoints == NULL || pWeights == NULL )
                break;
            apHolds.push_back( pJoints );
            apHolds.push_back( pWeights );
        }
        m_nHolds = (int)apHolds.size() * 2;

        std::map<std::vector<int>, size_t> oJoined;
        std::vector<int>                   anKey( 4 + apHolds.size() );
        size_t                             nCorners = (size_t)oMesh.nFaces * 3;

        m_adDracoColorCoords.clear();
        for ( size_t c = 0; c < nCorners; c++ )
        {
            anKey[ 0 ] = pPositions->anCornerValue[ c ];
            anKey[ 1 ] = pNormals ? pNormals->anCornerValue[ c ] : -1;
            anKey[ 2 ] = pCoords ? pCoords->anCornerValue[ c ] : -1;
            anKey[ 3 ] = pColorCoords ? pColorCoords->anCornerValue[ c ] : -1;
            for ( size_t nHold = 0; nHold < apHolds.size(); nHold++ )
                anKey[ 4 + nHold ] = apHolds[ nHold ]->anCornerValue[ c ];

            auto oFound = oJoined.find( anKey );

            if ( oFound != oJoined.end() )
            {
                anOrder.push_back( oFound->second );
                continue;
            }

            size_t nVertex = adPoints.size() / 3;

            oJoined[ anKey ] = nVertex;
            anOrder.push_back( nVertex );
            for ( int k = 0; k < 3; k++ )
                adPoints.push_back( pPositions->afValues[ (size_t)anKey[ 0 ] * (size_t)pPositions->nComponents + (size_t)k ] );
            for ( int k = 0; pNormals && k < 3; k++ )
                adNormals.push_back( pNormals->afValues[ (size_t)anKey[ 1 ] * (size_t)pNormals->nComponents + (size_t)k ] );
            for ( int k = 0; pCoords && k < 2; k++ )
                adCoords.push_back( pCoords->afValues[ (size_t)anKey[ 2 ] * (size_t)pCoords->nComponents + (size_t)k ] );
            for ( int k = 0; pColorCoords && k < 2; k++ )
                m_adDracoColorCoords.push_back( pColorCoords->afValues[ (size_t)anKey[ 3 ] * (size_t)pColorCoords->nComponents + (size_t)k ] );
            for ( size_t nHold = 0; nHold < apHolds.size(); nHold++ )
            {
                for ( int k = 0; k < 4; k++ )
                    ( ( nHold % 2 ) ? m_adWeights : m_adJoints ).push_back(
                        apHolds[ nHold ]->afValues[ (size_t)anKey[ 4 + nHold ] * (size_t)apHolds[ nHold ]->nComponents + (size_t)k ] );
            }
        }
        return TRUE;
    }

    BOOL CGltfReader::LoadBuffers( const std::string &strBinary )
    {
        const IASLib::CJsonNode *pBuffers = Array( "buffers" );

        for ( int nIndex = 0; pBuffers && nIndex < pBuffers->size(); nIndex++ )
        {
            const IASLib::CJsonNode *pBuffer = pBuffers->get( nIndex );
            const IASLib::CJsonNode *pUri = pBuffer->get( "uri" );
            double                   dLength = 0.0;
            std::string              strData;

            if ( pUri && pUri->isTextual() )
            {
                if ( ! Uri( pUri->textString(), strData, "buffer" ) )
                    return FALSE;
            }
            else if ( nIndex == 0 )
                strData = strBinary;
            else
                return Fail( "a buffer has no data" );
            if ( Number( pBuffer, "byteLength", dLength ) && strData.size() < (size_t)dLength )
                return Fail( "a buffer is shorter than its byteLength" );
            m_astrBuffers.push_back( strData );
        }
        return TRUE;
    }

        // An accessor's values as doubles, nWidth a element (normalized
        // integers scaled to 0..1 or -1..1, as glTF says).
    BOOL CGltfReader::Accessor( int nIndex, int nWidth, std::vector<double> &adOut )
    {
        const IASLib::CJsonNode *pAccessors = Array( "accessors" );
        const IASLib::CJsonNode *pAccessor = pAccessors ? pAccessors->get( nIndex ) : NULL;

        if ( pAccessor == NULL || ! pAccessor->isObject() )
            return Fail( "an accessor is missing" );

        double      dType = 0.0, dCount = 0.0, dOffset = 0.0;
        const IASLib::CJsonNode *pType = pAccessor->get( "type" );
        std::string strType = ( pType && pType->isTextual() ) ? pType->textString() : "";
        int         nComponents = ( strType == "SCALAR" ) ? 1 : ( strType == "VEC2" ) ? 2 : ( strType == "VEC3" ) ? 3 :
                                  ( strType == "VEC4" ) ? 4 : ( strType == "MAT4" ) ? 16 : 0;
        const IASLib::CJsonNode *pNormalized = pAccessor->get( "normalized" );
        BOOL        bNormalized = ( pNormalized && pNormalized->isBoolean() && pNormalized->booleanValue() ) ? TRUE : FALSE;

        if ( ! Number( pAccessor, "componentType", dType ) || ! Number( pAccessor, "count", dCount ) || nComponents == 0 )
            return Fail( "an accessor lacks its componentType, count or type" );
        if ( nComponents < nWidth )
            return Fail( "an accessor has too few components" );
        Number( pAccessor, "byteOffset", dOffset );

        int nType = (int)dType;
        int nSize = ( nType == 5120 || nType == 5121 ) ? 1 : ( nType == 5122 || nType == 5123 ) ? 2 :
                    ( nType == 5125 || nType == 5126 ) ? 4 : 0;
        size_t nCount = (size_t)dCount;

        if ( nSize == 0 )
            return Fail( "an accessor has an unknown componentType" );
        if ( nCount > 100000000 )
            return Fail( "an accessor is too large" );
        adOut.assign( nCount * (size_t)nWidth, 0.0 );

        auto Value = [ & ]( const unsigned char *pAt ) -> double
        {
            switch ( nType )
            {
                case 5120: { double d = (double)(signed char)pAt[ 0 ]; return bNormalized ? (std::max)( d / 127.0, -1.0 ) : d; }
                case 5121: { double d = (double)pAt[ 0 ]; return bNormalized ? d / 255.0 : d; }
                case 5122: { double d = (double)(int16_t)( pAt[ 0 ] | ( pAt[ 1 ] << 8 ) ); return bNormalized ? (std::max)( d / 32767.0, -1.0 ) : d; }
                case 5123: { double d = (double)( pAt[ 0 ] | ( pAt[ 1 ] << 8 ) ); return bNormalized ? d / 65535.0 : d; }
                case 5125: return (double)Get32( pAt );
                default:   { uint32_t nBits = Get32( pAt ); float f; memcpy( &f, &nBits, 4 ); return (double)f; }
            }
        };

        auto ReadView = [ & ]( int nView, double dStart, size_t nItems, int nItemWidth, int nItemType, int nItemSize,
                               std::vector<double> *padValues, std::vector<size_t> *panIndices ) -> BOOL
        {
            const IASLib::CJsonNode *pViews = Array( "bufferViews" );
            const IASLib::CJsonNode *pView = pViews ? pViews->get( nView ) : NULL;
            double                   dBuffer = 0.0, dViewOffset = 0.0, dLength = 0.0, dStride = 0.0;

            if ( pView == NULL || ! pView->isObject() || ! Number( pView, "byteLength", dLength ) )
                return Fail( "a bufferView is missing" );
            Number( pView, "buffer", dBuffer );
            Number( pView, "byteOffset", dViewOffset );
            Number( pView, "byteStride", dStride );
            if ( (size_t)dBuffer >= m_astrBuffers.size() )
                return Fail( "a bufferView names a missing buffer" );

            const std::string &strBuffer = m_astrBuffers[ (size_t)dBuffer ];
            size_t nElement = (size_t)nItemSize * (size_t)nItemWidth;
            size_t nStride = ( dStride > 0.0 ) ? (size_t)dStride : nElement;
            size_t nBase = (size_t)dViewOffset + (size_t)dStart;

            if ( nItems > 0 && ( nBase + ( nItems - 1 ) * nStride + nElement > (size_t)dViewOffset + (size_t)dLength ||
                                 (size_t)dViewOffset + (size_t)dLength > strBuffer.size() ) )
                return Fail( "an accessor runs past its buffer" );

            const unsigned char *pData = (const unsigned char *)strBuffer.data();

            for ( size_t nItem = 0; nItem < nItems; nItem++ )
            {
                const unsigned char *pAt = pData + nBase + nItem * nStride;

                if ( panIndices )
                {
                    size_t nValue = ( nItemSize == 1 ) ? pAt[ 0 ] : ( nItemSize == 2 ) ? (size_t)( pAt[ 0 ] | ( pAt[ 1 ] << 8 ) ) : Get32( pAt );

                    ( *panIndices )[ nItem ] = nValue;
                }
                else
                {
                    for ( int nPart = 0; nPart < nWidth; nPart++ )
                        ( *padValues )[ nItem * (size_t)nWidth + (size_t)nPart ] = Value( pAt + (size_t)nPart * (size_t)nItemSize );
                }
            }
            (void)nItemType;
            return TRUE;
        };

        double dView = 0.0;

        if ( Number( pAccessor, "bufferView", dView ) &&
             ! ReadView( (int)dView, dOffset, nCount, nComponents, nType, nSize, &adOut, NULL ) )
            return FALSE;

            // Sparse: listed elements replaced.
        const IASLib::CJsonNode *pSparse = pAccessor->get( "sparse" );

        if ( pSparse && pSparse->isObject() )
        {
            const IASLib::CJsonNode *pIndices = pSparse->get( "indices" );
            const IASLib::CJsonNode *pValues = pSparse->get( "values" );
            double                   dSparse = 0.0, dIndexView = 0.0, dIndexType = 0.0, dValueView = 0.0;
            double                   dIndexOffset = 0.0, dValueOffset = 0.0;

            if ( ! Number( pSparse, "count", dSparse ) || ! Number( pIndices, "bufferView", dIndexView ) ||
                 ! Number( pIndices, "componentType", dIndexType ) || ! Number( pValues, "bufferView", dValueView ) )
                return Fail( "a sparse accessor is incomplete" );
            Number( pIndices, "byteOffset", dIndexOffset );
            Number( pValues, "byteOffset", dValueOffset );

            size_t              nSparse = (size_t)dSparse;
            int                 nIndexSize = ( (int)dIndexType == 5121 ) ? 1 : ( (int)dIndexType == 5123 ) ? 2 : 4;
            std::vector<size_t> anIndices( nSparse );
            std::vector<double> adValues( nSparse * (size_t)nWidth );

            if ( nSparse > nCount ||
                 ! ReadView( (int)dIndexView, dIndexOffset, nSparse, 1, (int)dIndexType, nIndexSize, NULL, &anIndices ) ||
                 ! ReadView( (int)dValueView, dValueOffset, nSparse, nComponents, nType, nSize, &adValues, NULL ) )
                return m_strError.empty() ? Fail( "a sparse accessor is damaged" ) : FALSE;
            for ( size_t nItem = 0; nItem < nSparse; nItem++ )
            {
                if ( anIndices[ nItem ] >= nCount )
                    return Fail( "a sparse accessor's index is out of range" );
                for ( int nPart = 0; nPart < nWidth; nPart++ )
                    adOut[ anIndices[ nItem ] * (size_t)nWidth + (size_t)nPart ] = adValues[ nItem * (size_t)nWidth + (size_t)nPart ];
            }
        }
        return TRUE;
    }

    void CGltfReader::NodeParts( const IASLib::CJsonNode &oNode, double adT[ 3 ], double adR[ 4 ], double adS[ 3 ] ) const
    {
        for ( int nIndex = 0; nIndex < 4; nIndex++ )
            adR[ nIndex ] = ( nIndex == 3 ) ? 1.0 : 0.0;
        for ( int nIndex = 0; nIndex < 3; nIndex++ )
        {
            adT[ nIndex ] = 0.0;
            adS[ nIndex ] = 1.0;
        }

        const IASLib::CJsonNode *pT = oNode.get( "translation" );
        const IASLib::CJsonNode *pR = oNode.get( "rotation" );
        const IASLib::CJsonNode *pS = oNode.get( "scale" );

        for ( int nIndex = 0; pT && pT->isArray() && nIndex < 3 && nIndex < pT->size(); nIndex++ )
            adT[ nIndex ] = pT->get( nIndex )->doubleValue();
        for ( int nIndex = 0; pR && pR->isArray() && nIndex < 4 && nIndex < pR->size(); nIndex++ )
            adR[ nIndex ] = pR->get( nIndex )->doubleValue();
        for ( int nIndex = 0; pS && pS->isArray() && nIndex < 3 && nIndex < pS->size(); nIndex++ )
            adS[ nIndex ] = pS->get( nIndex )->doubleValue();
    }

    SMatrix CGltfReader::NodeMatrix( const IASLib::CJsonNode &oNode ) const
    {
        SMatrix                  oMatrix = SMatrix::Identity();
        const IASLib::CJsonNode *pMatrix = oNode.get( "matrix" );

        if ( pMatrix && pMatrix->isArray() && pMatrix->size() == 16 )
        {
            for ( int nIndex = 0; nIndex < 16; nIndex++ )
                oMatrix.ad[ nIndex ] = pMatrix->get( nIndex )->doubleValue();
            return oMatrix;
        }

        double adT[ 3 ], adR[ 4 ], adS[ 3 ];

        NodeParts( oNode, adT, adR, adS );
        return SMatrix::FromParts( adT, adR, adS );
    }

    BOOL CGltfReader::RigNodes( void )
    {
        const IASLib::CJsonNode *pNodes = Array( "nodes" );

        m_pRig->aoNodes.resize( pNodes ? (size_t)pNodes->size() : 0 );
        for ( size_t nNode = 0; nNode < m_pRig->aoNodes.size(); nNode++ )
        {
            const IASLib::CJsonNode *pNode = pNodes->get( (int)nNode );
            ModelFile::SRig::SNode  &oNode = m_pRig->aoNodes[ nNode ];

            if ( ! pNode->isObject() )
                return Fail( "a node is missing" );

            const IASLib::CJsonNode *pMatrix = pNode->get( "matrix" );
            const IASLib::CJsonNode *pChildren = pNode->get( "children" );

            if ( pMatrix && pMatrix->isArray() && pMatrix->size() == 16 )
            {
                oNode.bMatrix = TRUE;
                oNode.oMatrix = NodeMatrix( *pNode );
            }
            NodeParts( *pNode, oNode.adT, oNode.adR, oNode.adS );

                // Its mesh's morph targets, which start as the node says, or
                // else as the mesh does, or else all off.
            const IASLib::CJsonNode *pMeshes = Array( "meshes" );
            double                   dMesh = 0.0;
            const IASLib::CJsonNode *pMesh = ( Number( pNode, "mesh", dMesh ) && pMeshes ) ? pMeshes->get( (int)dMesh ) : NULL;
            const IASLib::CJsonNode *pPrimitives = pMesh ? pMesh->get( "primitives" ) : NULL;
            const IASLib::CJsonNode *pFirst = ( pPrimitives && pPrimitives->isArray() && pPrimitives->size() > 0 ) ? pPrimitives->get( 0 ) : NULL;
            const IASLib::CJsonNode *pTargets = pFirst ? pFirst->get( "targets" ) : NULL;

            if ( pTargets && pTargets->isArray() )
            {
                const IASLib::CJsonNode *pWeights = pNode->get( "weights" ) ? pNode->get( "weights" ) : pMesh->get( "weights" );
                const IASLib::CJsonNode *pExtras = pMesh->get( "extras" );
                const IASLib::CJsonNode *pNames = ( pExtras && pExtras->isObject() ) ? pExtras->get( "targetNames" ) : NULL;

                oNode.adMorphs.assign( (size_t)pTargets->size(), 0.0 );
                oNode.astrMorphs.resize( oNode.adMorphs.size() );
                for ( int nTarget = 0; nTarget < pTargets->size(); nTarget++ )
                {
                    if ( pWeights && pWeights->isArray() && nTarget < pWeights->size() )
                        oNode.adMorphs[ (size_t)nTarget ] = pWeights->get( nTarget )->doubleValue();
                    if ( pNames && pNames->isArray() && nTarget < pNames->size() && pNames->get( nTarget )->isTextual() )
                        oNode.astrMorphs[ (size_t)nTarget ] = pNames->get( nTarget )->textString();
                }
            }
            for ( int nChild = 0; pChildren && pChildren->isArray() && nChild < pChildren->size(); nChild++ )
            {
                int nKid = pChildren->get( nChild )->intValue();

                if ( nKid < 0 || (size_t)nKid >= m_pRig->aoNodes.size() )
                    return Fail( "a node's child is missing" );
                m_pRig->aoNodes[ (size_t)nKid ].nParent = (int)nNode;
            }
        }
        return TRUE;
    }

    BOOL CGltfReader::RigSkins( void )
    {
        const IASLib::CJsonNode *pSkins = Array( "skins" );

        for ( int nSkin = 0; pSkins && nSkin < pSkins->size(); nSkin++ )
        {
            const IASLib::CJsonNode *pSkin = pSkins->get( nSkin );
            const IASLib::CJsonNode *pJoints = pSkin->get( "joints" );
            ModelFile::SRig::SSkin   oSkin;
            double                   dBind = 0.0;
            std::vector<double>      adBind;

            if ( pJoints == NULL || ! pJoints->isArray() || pJoints->size() == 0 )
                return Fail( "a skin has no joints" );
            for ( int nJoint = 0; nJoint < pJoints->size(); nJoint++ )
            {
                int nNode = pJoints->get( nJoint )->intValue();

                if ( nNode < 0 || (size_t)nNode >= m_pRig->aoNodes.size() )
                    return Fail( "a skin's joint is a missing node" );
                oSkin.anJoints.push_back( nNode );
            }
            oSkin.aoInverseBind.assign( oSkin.anJoints.size(), SMatrix::Identity() );
            if ( Number( pSkin, "inverseBindMatrices", dBind ) )
            {
                if ( ! Accessor( (int)dBind, 16, adBind ) )
                    return FALSE;
                if ( adBind.size() < oSkin.anJoints.size() * 16 )
                    return Fail( "a skin has fewer inverse bind matrices than joints" );
                for ( size_t nAt = 0; nAt < oSkin.anJoints.size() * 16; nAt++ )
                    oSkin.aoInverseBind[ nAt / 16 ].ad[ nAt % 16 ] = adBind[ nAt ];
            }
            m_pRig->aoSkins.push_back( oSkin );
        }
        return TRUE;
    }

    BOOL CGltfReader::RigClips( void )
    {
        const IASLib::CJsonNode *pClips = Array( "animations" );

        for ( int nClip = 0; pClips && nClip < pClips->size(); nClip++ )
        {
            const IASLib::CJsonNode *pClip = pClips->get( nClip );
            const IASLib::CJsonNode *pName = pClip->get( "name" );
            const IASLib::CJsonNode *pChannels = pClip->get( "channels" );
            const IASLib::CJsonNode *pSamplers = pClip->get( "samplers" );
            ModelFile::SRig::SClip   oClip;

            if ( pName && pName->isTextual() )
                oClip.strName = pName->textString();
            for ( int nChannel = 0; pChannels && pChannels->isArray() && nChannel < pChannels->size(); nChannel++ )
            {
                const IASLib::CJsonNode    *pChannel = pChannels->get( nChannel );
                const IASLib::CJsonNode    *pTarget = pChannel->get( "target" );
                const IASLib::CJsonNode    *pPath = pTarget ? pTarget->get( "path" ) : NULL;
                std::string                 strPath = ( pPath && pPath->isTextual() ) ? pPath->textString() : "";
                double                      dNode = -1.0, dSampler = -1.0, dInput = -1.0, dOutput = -1.0;
                ModelFile::SRig::SChannel   oChannel;

                    // One without a node, or that moves something else, says
                    // nothing about the nodes.
                if ( ! Number( pTarget, "node", dNode ) ||
                     ( strPath != "translation" && strPath != "rotation" && strPath != "scale" && strPath != "weights" ) )
                    continue;
                oChannel.nNode = (int)dNode;
                oChannel.nPath = ( strPath == "translation" ) ? ModelFile::SRig::PATH_TRANSLATION :
                                 ( strPath == "rotation" ) ? ModelFile::SRig::PATH_ROTATION :
                                 ( strPath == "weights" ) ? ModelFile::SRig::PATH_MORPHS : ModelFile::SRig::PATH_SCALE;

                const IASLib::CJsonNode    *pSampler = ( Number( pChannel, "sampler", dSampler ) && pSamplers && pSamplers->isArray() &&
                                                         dSampler >= 0.0 && dSampler < pSamplers->size() ) ? pSamplers->get( (int)dSampler ) : NULL;
                const IASLib::CJsonNode    *pKeys = pSampler ? pSampler->get( "interpolation" ) : NULL;
                std::string                 strKeys = ( pKeys && pKeys->isTextual() ) ? pKeys->textString() : "LINEAR";

                if ( dNode < 0.0 || (size_t)dNode >= m_pRig->aoNodes.size() || ! Number( pSampler, "input", dInput ) ||
                     ! Number( pSampler, "output", dOutput ) )
                    return Fail( "an animation's channel is incomplete" );
                oChannel.nMorphs = (int)m_pRig->aoNodes[ (size_t)dNode ].adMorphs.size();
                if ( oChannel.nPath == ModelFile::SRig::PATH_MORPHS && oChannel.nMorphs == 0 )
                    continue;       // nothing to weigh
                if ( strKeys != "LINEAR" && strKeys != "STEP" && strKeys != "CUBICSPLINE" )
                    return Fail( "an animation has an unknown interpolation \"" + strKeys + "\"" );
                oChannel.nKeys = ( strKeys == "STEP" ) ? ModelFile::SRig::KEYS_STEP :
                                 ( strKeys == "LINEAR" ) ? ModelFile::SRig::KEYS_LINEAR : ModelFile::SRig::KEYS_CUBIC;
                if ( ! Accessor( (int)dInput, 1, oChannel.adTimes ) || ! Accessor( (int)dOutput, ( oChannel.nPath == ModelFile::SRig::PATH_MORPHS ) ? 1 : oChannel.Width(), oChannel.adValues ) )
                    return FALSE;
                if ( oChannel.adTimes.empty() ||
                     oChannel.adValues.size() < oChannel.adTimes.size() * (size_t)oChannel.Width() * ( strKeys == "CUBICSPLINE" ? 3 : 1 ) )
                    return Fail( "an animation has fewer values than keys" );
                for ( size_t nKey = 1; nKey < oChannel.adTimes.size(); nKey++ )
                {
                    if ( ! ( oChannel.adTimes[ nKey ] >= oChannel.adTimes[ nKey - 1 ] ) )
                        return Fail( "an animation's keys are out of order" );
                }
                oClip.dLength = (std::max)( oClip.dLength, oChannel.adTimes.back() );
                oClip.aoChannels.push_back( oChannel );
            }
            m_pRig->aoClips.push_back( oClip );
        }
        return TRUE;
    }

    BOOL CGltfReader::RigMorphs( const IASLib::CJsonNode &oPrimitive, BOOL bDraco, ModelFile::SRig::SPiece &oPiece )
    {
        const IASLib::CJsonNode *pTargets = oPrimitive.get( "targets" );

        if ( pTargets == NULL || ! pTargets->isArray() )
            return TRUE;
        if ( bDraco )
        {
            oPiece.bLostMorphs = TRUE;
            return TRUE;
        }
        for ( int nTarget = 0; nTarget < pTargets->size(); nTarget++ )
        {
            const IASLib::CJsonNode    *pTarget = pTargets->get( nTarget );
            double                      dPlaces = 0.0, dNormals = 0.0;
            std::vector<double>         adPlaces, adNormals;
            ModelFile::SRig::SMorph     oMorph;

            if ( Number( pTarget, "POSITION", dPlaces ) && ! Accessor( (int)dPlaces, 3, adPlaces ) )
                return FALSE;
            if ( Number( pTarget, "NORMAL", dNormals ) && ! Accessor( (int)dNormals, 3, adNormals ) )
                return FALSE;
            if ( ( ! adPlaces.empty() && adPlaces.size() != oPiece.nCount * 3 ) || ( ! adNormals.empty() && adNormals.size() != oPiece.nCount * 3 ) )
                return Fail( "a morph target doesn't have a place for every point" );
            adPlaces.resize( oPiece.nCount * 3, 0.0 );
            adNormals.resize( oPiece.nCount * 3, 0.0 );
            for ( size_t nPoint = 0; nPoint < oPiece.nCount; nPoint++ )
            {
                const double *pdPlace = &adPlaces[ nPoint * 3 ], *pdNormal = &adNormals[ nPoint * 3 ];

                if ( pdPlace[ 0 ] == 0.0 && pdPlace[ 1 ] == 0.0 && pdPlace[ 2 ] == 0.0 &&
                     pdNormal[ 0 ] == 0.0 && pdNormal[ 1 ] == 0.0 && pdNormal[ 2 ] == 0.0 )
                    continue;
                oMorph.anPoints.push_back( (uint32_t)nPoint );
                oMorph.adMoves.insert( oMorph.adMoves.end(), pdPlace, pdPlace + 3 );
                oMorph.adMoves.insert( oMorph.adMoves.end(), pdNormal, pdNormal + 3 );
            }
            oPiece.aoMorphs.push_back( oMorph );
        }
        return TRUE;
    }

    BOOL CGltfReader::RigPiece( const IASLib::CJsonNode &oPrimitive, const IASLib::CJsonNode *pAttributes, BOOL bDraco, const std::vector<double> &adPoints,
                                const std::vector<double> &adNormals )
    {
        ModelFile::SRig::SPiece oPiece;

        oPiece.nNode = m_nNode;
        oPiece.nFirst = m_oModel.aoVertices.size();
        oPiece.nCount = adPoints.size() / 3;
        oPiece.adPoints = adPoints;
        oPiece.adNormals = adNormals;
        oPiece.bNormals = adNormals.empty() ? FALSE : TRUE;
        if ( ! RigMorphs( oPrimitive, bDraco, oPiece ) )
            return FALSE;
        if ( m_nSkin >= 0 && ! bDraco )
        {
                // Four joints a vertex in each set, side by side.
            std::vector< std::vector<double> > aadJoints, aadWeights;

            for ( int nSet = 0; ; nSet++ )
            {
                std::string         strSet = std::to_string( nSet );
                double              dJoints = 0.0, dWeights = 0.0;
                std::vector<double> adJoints, adWeights;

                if ( ! Number( pAttributes, ( "JOINTS_" + strSet ).c_str(), dJoints ) ||
                     ! Number( pAttributes, ( "WEIGHTS_" + strSet ).c_str(), dWeights ) )
                    break;
                if ( ! Accessor( (int)dJoints, 4, adJoints ) || ! Accessor( (int)dWeights, 4, adWeights ) )
                    return FALSE;
                if ( adJoints.size() != oPiece.nCount * 4 || adWeights.size() != oPiece.nCount * 4 )
                    return Fail( "a primitive has fewer joints or weights than points" );
                aadJoints.push_back( adJoints );
                aadWeights.push_back( adWeights );
            }
            m_nHolds = (int)aadJoints.size() * 4;
            m_adJoints.clear();
            m_adWeights.clear();
            for ( size_t nPoint = 0; nPoint < oPiece.nCount; nPoint++ )
            {
                for ( size_t nSet = 0; nSet < aadJoints.size(); nSet++ )
                {
                    m_adJoints.insert( m_adJoints.end(), &aadJoints[ nSet ][ nPoint * 4 ], &aadJoints[ nSet ][ nPoint * 4 ] + 4 );
                    m_adWeights.insert( m_adWeights.end(), &aadWeights[ nSet ][ nPoint * 4 ], &aadWeights[ nSet ][ nPoint * 4 ] + 4 );
                }
            }
        }
            // A primitive that no joint holds moves with its node.
        if ( m_nSkin >= 0 && m_nHolds > 0 )
        {
            size_t nJoints = m_pRig->aoSkins[ (size_t)m_nSkin ].anJoints.size();

            oPiece.nSkin = m_nSkin;
            oPiece.nJoints = m_nHolds;
            oPiece.anJoints.resize( m_adJoints.size() );
            oPiece.adWeights = m_adWeights;
            for ( size_t nPoint = 0; nPoint < oPiece.nCount; nPoint++ )
            {
                size_t nFirst = nPoint * (size_t)m_nHolds;
                double dSum = 0.0;

                for ( size_t nHold = nFirst; nHold < nFirst + (size_t)m_nHolds; nHold++ )
                {
                    double &dWeight = oPiece.adWeights[ nHold ];

                    if ( ! ( dWeight > 0.0 ) )
                        dWeight = 0.0;      // an unused place's joint doesn't matter
                    else if ( m_adJoints[ nHold ] < 0.0 || m_adJoints[ nHold ] >= (double)nJoints )
                        return Fail( "a vertex is held by a joint its skin doesn't have" );
                    else
                        oPiece.anJoints[ nHold ] = (int)m_adJoints[ nHold ];
                    dSum += dWeight;
                }
                for ( size_t nHold = nFirst; nHold < nFirst + (size_t)m_nHolds; nHold++ )
                    oPiece.adWeights[ nHold ] = ( dSum > 0.0 ) ? oPiece.adWeights[ nHold ] / dSum : ( nHold == nFirst ) ? 1.0 : 0.0;
            }
        }
        m_pRig->aoPieces.push_back( oPiece );
        return TRUE;
    }

    BOOL CGltfReader::Node( int nIndex, const SMatrix &oMatrix, int nDepth )
    {
        const IASLib::CJsonNode *pNodes = Array( "nodes" );
        const IASLib::CJsonNode *pNode = pNodes ? pNodes->get( nIndex ) : NULL;

        if ( pNode == NULL || ! pNode->isObject() )
            return Fail( "a node is missing" );
        if ( nDepth > 64 )
            return Fail( "its nodes nest too deeply (or loop)" );

        double dMesh = 0.0;

        if ( Number( pNode, "mesh", dMesh ) )
        {
            const IASLib::CJsonNode *pMeshes = Array( "meshes" );
            const IASLib::CJsonNode *pMesh = pMeshes ? pMeshes->get( (int)dMesh ) : NULL;
            const IASLib::CJsonNode *pPrimitives = pMesh ? pMesh->get( "primitives" ) : NULL;

            if ( pPrimitives == NULL || ! pPrimitives->isArray() )
                return Fail( "a mesh is missing" );
            if ( m_pRig )
            {
                double dSkin = -1.0;

                Number( pNode, "skin", dSkin );
                m_nNode = nIndex;
                m_nSkin = (int)dSkin;
                if ( m_nSkin >= (int)m_pRig->aoSkins.size() )
                    return Fail( "a node's skin is missing" );
            }
            for ( int nPrimitive = 0; nPrimitive < pPrimitives->size(); nPrimitive++ )
            {
                if ( ! Primitive( *pPrimitives->get( nPrimitive ), oMatrix ) )
                    return FALSE;
            }
        }

        const IASLib::CJsonNode *pChildren = pNode->get( "children" );

        for ( int nChild = 0; pChildren && pChildren->isArray() && nChild < pChildren->size(); nChild++ )
        {
            int nChildIndex = pChildren->get( nChild )->intValue();
            const IASLib::CJsonNode *pChild = pNodes->get( nChildIndex );

            if ( pChild == NULL )
                return Fail( "a node's child is missing" );
            if ( ! Node( nChildIndex, oMatrix * NodeMatrix( *pChild ), nDepth + 1 ) )
                return FALSE;
        }
        return TRUE;
    }

    BOOL CGltfReader::BaseColor( int nMaterial, CColor &oFactor, int &nImage, int &nTexCoord )
    {
        oFactor = CColor( 1.0, 1.0, 1.0 );
        nImage = -1;
        nTexCoord = 0;

        const IASLib::CJsonNode *pMaterials = Array( "materials" );
        const IASLib::CJsonNode *pMaterial = ( pMaterials && nMaterial >= 0 ) ? pMaterials->get( nMaterial ) : NULL;
        const IASLib::CJsonNode *pPbr = pMaterial ? pMaterial->get( "pbrMetallicRoughness" ) : NULL;

        if ( pPbr == NULL )
            return FALSE;

        const IASLib::CJsonNode *pFactor = pPbr->get( "baseColorFactor" );

        if ( pFactor && pFactor->isArray() && pFactor->size() >= 3 )
            oFactor = CColor( pFactor->get( 0 )->doubleValue(), pFactor->get( 1 )->doubleValue(), pFactor->get( 2 )->doubleValue() );

        const IASLib::CJsonNode *pTexture = pPbr->get( "baseColorTexture" );
        double                   dTexture = 0.0, dCoord = 0.0;

        if ( Number( pTexture, "index", dTexture ) )
        {
            const IASLib::CJsonNode *pTextures = Array( "textures" );
            const IASLib::CJsonNode *pEntry = pTextures ? pTextures->get( (int)dTexture ) : NULL;
            double                   dSource = 0.0;

                // The plain source (PNG or JPEG) where there is one, since
                // it is usually the lossless original; else EXT_texture_webp's
                // source, for files that ship only WebP. KTX2
                // (KHR_texture_basisu) isn't read.
            const IASLib::CJsonNode *pExtensions = pEntry ? pEntry->get( "extensions" ) : NULL;
            const IASLib::CJsonNode *pWebp = pExtensions ? pExtensions->get( "EXT_texture_webp" ) : NULL;

            if ( Number( pEntry, "source", dSource ) || Number( pWebp, "source", dSource ) )
                nImage = (int)dSource;
            if ( Number( pTexture, "texCoord", dCoord ) )
                nTexCoord = (int)dCoord;
        }
        return TRUE;
    }

    const CImageTexture::SImage *CGltfReader::Image( int nImage )
    {
        const IASLib::CJsonNode *pImages = Array( "images" );

        if ( pImages == NULL || nImage < 0 || nImage >= pImages->size() )
            return NULL;
        if ( m_aoImages.size() < (size_t)pImages->size() )
            m_aoImages.resize( (size_t)pImages->size() );

        SImage &oImage = m_aoImages[ (size_t)nImage ];

        if ( ! oImage.bTried )
        {
            const IASLib::CJsonNode *pImage = pImages->get( nImage );
            const IASLib::CJsonNode *pUri = pImage->get( "uri" );
            std::string              strData, strWhy;
            double                   dView = 0.0;

            oImage.bTried = TRUE;
            if ( Number( pImage, "bufferView", dView ) )
            {
                const IASLib::CJsonNode *pViews = Array( "bufferViews" );
                const IASLib::CJsonNode *pView = pViews ? pViews->get( (int)dView ) : NULL;
                double                   dBuffer = 0.0, dOffset = 0.0, dLength = 0.0;

                if ( pView && Number( pView, "byteLength", dLength ) )
                {
                    Number( pView, "buffer", dBuffer );
                    Number( pView, "byteOffset", dOffset );
                    if ( (size_t)dBuffer < m_astrBuffers.size() && (size_t)( dOffset + dLength ) <= m_astrBuffers[ (size_t)dBuffer ].size() )
                        strData = m_astrBuffers[ (size_t)dBuffer ].substr( (size_t)dOffset, (size_t)dLength );
                }
            }
            else if ( pUri && pUri->isTextual() )
            {
                std::string strSaved = m_strError;

                if ( ! Uri( pUri->textString(), strData, "image" ) )
                {
                    strData.clear();
                    m_strError = strSaved;
                }
            }
                // PNG, JPEG or WebP (shared with every other reader of the
                // same bytes); anything else (KTX2, or an image that won't
                // decode) leaves the base color factor alone, and the model
                // says so.
            if ( CPngImage::IsPng( strData ) || CJpegImage::IsJpeg( strData ) || CWebpImage::IsWebp( strData ) )
                oImage.pImage = CImageTexture::SharedImage( strData, "image", strWhy );
            if ( ! oImage.pImage && ( ! strData.empty() || ( pUri && pUri->isTextual() ) ) )
                m_oModel.nSkippedImages++;
        }
        return oImage.pImage ? oImage.pImage.get() : NULL;
    }

    int CGltfReader::TextureImage( const IASLib::CJsonNode *pInfo )
    {
        double dTexture = 0.0;

        if ( ! Number( pInfo, "index", dTexture ) )
            return -1;

        const IASLib::CJsonNode *pTextures = Array( "textures" );
        const IASLib::CJsonNode *pEntry = pTextures ? pTextures->get( (int)dTexture ) : NULL;
        const IASLib::CJsonNode *pExtensions = pEntry ? pEntry->get( "extensions" ) : NULL;
        const IASLib::CJsonNode *pWebp = pExtensions ? pExtensions->get( "EXT_texture_webp" ) : NULL;
        double                   dSource = 0.0;

        if ( Number( pEntry, "source", dSource ) || Number( pWebp, "source", dSource ) )
            return (int)dSource;
        return -1;
    }

    int CGltfReader::ModelImage( int nImage )
    {
        if ( nImage < 0 || Image( nImage ) == NULL )
            return -1;

        std::shared_ptr<const CImageTexture::SImage> pShared = m_aoImages[ (size_t)nImage ].pImage;

        for ( size_t nAt = 0; nAt < m_oModel.apImages.size(); nAt++ )
        {
            if ( m_oModel.apImages[ nAt ] == pShared )
                return (int)nAt;
        }
        m_oModel.apImages.push_back( pShared );
        return (int)m_oModel.apImages.size() - 1;
    }

    void CGltfReader::Material( int nMaterial, ModelFile::SMaterial &oOut )
    {
        const IASLib::CJsonNode *pMaterials = Array( "materials" );
        const IASLib::CJsonNode *pMaterial = ( pMaterials && nMaterial >= 0 ) ? pMaterials->get( nMaterial ) : NULL;

        oOut = ModelFile::SMaterial();
        if ( pMaterial == NULL || ! pMaterial->isObject() )
            return;
        oOut.bKnown = TRUE;

        auto Color = [ & ]( const IASLib::CJsonNode *pNode, const char *strField, CColor &oColor )
        {
            const IASLib::CJsonNode *pValue = pNode ? pNode->get( strField ) : NULL;

            if ( pValue && pValue->isArray() && pValue->size() >= 3 )
                oColor = CColor( pValue->get( 0 )->doubleValue(), pValue->get( 1 )->doubleValue(), pValue->get( 2 )->doubleValue() );
        };
        auto Scalar = [ & ]( const IASLib::CJsonNode *pNode, const char *strField, FLT &nValue )
        {
            double dValue = 0.0;

            if ( Number( pNode, strField, dValue ) )
                nValue = (FLT)dValue;
        };

        const IASLib::CJsonNode *pPbr = pMaterial->get( "pbrMetallicRoughness" );

        Color( pPbr, "baseColorFactor", oOut.oBaseFactor );
        Scalar( pPbr, "metallicFactor", oOut.nMetallic );

            // Alpha cut-outs: MASK cuts below alphaCutoff; BLEND (partial
            // transparency, which Ray doesn't do yet) is cut as MASK at 0.5.
        const IASLib::CJsonNode *pAlphaMode = pMaterial->get( "alphaMode" );
        const IASLib::CJsonNode *pBaseFactor = pPbr ? pPbr->get( "baseColorFactor" ) : NULL;

        if ( pAlphaMode && pAlphaMode->isTextual() )
        {
            if ( pAlphaMode->textString() == "MASK" )
            {
                oOut.nAlphaMode = 1;
                Scalar( pMaterial, "alphaCutoff", oOut.nAlphaCutoff );
            }
            else if ( pAlphaMode->textString() == "BLEND" )
                oOut.nAlphaMode = 2;
        }
        if ( pBaseFactor && pBaseFactor->isArray() && pBaseFactor->size() >= 4 && pBaseFactor->get( 3 )->isNumber() )
            oOut.nBaseAlpha = (FLT)pBaseFactor->get( 3 )->doubleValue();
        Scalar( pPbr, "roughnessFactor", oOut.nRoughness );
        Color( pMaterial, "emissiveFactor", oOut.oEmissive );

        const IASLib::CJsonNode *pNormal = pMaterial->get( "normalTexture" );

        Scalar( pNormal, "scale", oOut.nNormalScale );
        if ( m_bMaterialImages )
        {
            oOut.anImage[ ModelFile::MAP_METALLIC_ROUGHNESS ] = ModelImage( TextureImage( pPbr ? pPbr->get( "metallicRoughnessTexture" ) : NULL ) );
            oOut.anImage[ ModelFile::MAP_NORMAL ] = ModelImage( TextureImage( pNormal ) );
            oOut.anImage[ ModelFile::MAP_EMISSIVE ] = ModelImage( TextureImage( pMaterial->get( "emissiveTexture" ) ) );
        }

        const IASLib::CJsonNode *pExtensions = pMaterial->get( "extensions" );
        const IASLib::CJsonNode *pStrength = pExtensions ? pExtensions->get( "KHR_materials_emissive_strength" ) : NULL;
        const IASLib::CJsonNode *pIor = pExtensions ? pExtensions->get( "KHR_materials_ior" ) : NULL;
        const IASLib::CJsonNode *pClearcoat = pExtensions ? pExtensions->get( "KHR_materials_clearcoat" ) : NULL;
        const IASLib::CJsonNode *pSheen = pExtensions ? pExtensions->get( "KHR_materials_sheen" ) : NULL;
        const IASLib::CJsonNode *pIridescence = pExtensions ? pExtensions->get( "KHR_materials_iridescence" ) : NULL;

        Scalar( pStrength, "emissiveStrength", oOut.nEmissiveStrength );
        Scalar( pIor, "ior", oOut.nIOR );
        Scalar( pClearcoat, "clearcoatFactor", oOut.nClearcoat );
        Scalar( pClearcoat, "clearcoatRoughnessFactor", oOut.nClearcoatRoughness );
        Color( pSheen, "sheenColorFactor", oOut.oSheen );
        Scalar( pSheen, "sheenRoughnessFactor", oOut.nSheenRoughness );
        Scalar( pIridescence, "iridescenceFactor", oOut.nIridescence );
        Scalar( pIridescence, "iridescenceIor", oOut.nIridescenceIOR );
        Scalar( pIridescence, "iridescenceThicknessMaximum", oOut.nIridescenceThickness );
    }

    BOOL CGltfReader::Primitive( const IASLib::CJsonNode &oPrimitive, const SMatrix &oMatrix )
    {
        double dMode = 4.0;

        Number( &oPrimitive, "mode", dMode );
        if ( dMode != 4.0 && dMode != 5.0 && dMode != 6.0 )
            return TRUE;        // points and lines have no faces

        const IASLib::CJsonNode *pExtensions = oPrimitive.get( "extensions" );
        const IASLib::CJsonNode *pDraco = pExtensions ? pExtensions->get( "KHR_draco_mesh_compression" ) : NULL;

        if ( pExtensions && pExtensions->get( "EXT_meshopt_compression" ) )
            return Fail( "is meshopt-compressed, which Ray doesn't decode" );

        const IASLib::CJsonNode *pAttributes = oPrimitive.get( "attributes" );
        double                   dPosition = 0.0, dNormal = 0.0, dIndices = 0.0, dMaterial = -1.0;
        std::vector<double>      adPoints, adNormals, adCoords, adIndices;
        std::vector<size_t>      anDracoOrder;

        if ( pDraco )
        {
            if ( ! DracoPrimitive( oPrimitive, *pDraco, adPoints, adNormals, adCoords, anDracoOrder ) )
                return FALSE;
            dMode = 4.0;
        }
        else
        {
            if ( ! Number( pAttributes, "POSITION", dPosition ) )
                return Fail( "a primitive has no POSITION" );
            if ( ! Accessor( (int)dPosition, 3, adPoints ) )
                return FALSE;
        }

        size_t  nPoints = adPoints.size() / 3;
        CColor  oFactor( 1.0, 1.0, 1.0 );
        int     nImage = -1, nTexCoord = 0;
        BOOL    bColored = FALSE;

        if ( Number( &oPrimitive, "material", dMaterial ) )
            bColored = BaseColor( (int)dMaterial, oFactor, nImage, nTexCoord );

            // The part this primitive's faces belong to: its material's name
            // (or "material N" for one without a name).
        int nPart = -1;

        if ( dMaterial >= 0.0 )
        {
            const IASLib::CJsonNode *pAllMaterials = Array( "materials" );
            const IASLib::CJsonNode *pThis = pAllMaterials ? pAllMaterials->get( (int)dMaterial ) : NULL;
            const IASLib::CJsonNode *pPartName = pThis ? pThis->get( "name" ) : NULL;
            std::string              strPart = ( pPartName && pPartName->isTextual() ) ? std::string( pPartName->textString() )
                                                                                         : "material " + std::to_string( (int)dMaterial );

            for ( size_t nAt = 0; nAt < m_oModel.astrParts.size() && nPart < 0; nAt++ )
            {
                if ( m_oModel.astrParts[ nAt ] == strPart )
                    nPart = (int)nAt;
            }
            if ( nPart < 0 )
            {
                ModelFile::SMaterial oMaterial;

                nPart = (int)m_oModel.astrParts.size();
                m_oModel.astrParts.push_back( strPart );
                Material( (int)dMaterial, oMaterial );
                m_oModel.aoPartMaterials.push_back( oMaterial );
            }
        }
        if ( ! m_strMaterial.empty() )
        {
            const IASLib::CJsonNode *pMaterials = Array( "materials" );
            const IASLib::CJsonNode *pMaterial = ( pMaterials && dMaterial >= 0.0 ) ? pMaterials->get( (int)dMaterial ) : NULL;
            const IASLib::CJsonNode *pName = pMaterial ? pMaterial->get( "name" ) : NULL;

            if ( pName == NULL || ! pName->isTextual() || pName->textString() != m_strMaterial )
                return TRUE;
        }

        std::string strCoord = "TEXCOORD_" + std::to_string( nTexCoord );
        double dCoord = 0.0, dCoord0 = 0.0;
        BOOL   bHasNormals = pDraco ? ( adNormals.size() == adPoints.size() ) : Number( pAttributes, "NORMAL", dNormal );
        BOOL   bHasCoords = pDraco ? ( adCoords.size() == nPoints * 2 ) : Number( pAttributes, "TEXCOORD_0", dCoord0 );

        if ( ! pDraco && bHasNormals && ! Accessor( (int)dNormal, 3, adNormals ) )
            return FALSE;
        if ( ! pDraco && bHasCoords && ! Accessor( (int)dCoord0, 2, adCoords ) )
            return FALSE;
        if ( adNormals.size() != adPoints.size() )
            bHasNormals = FALSE;
        if ( adCoords.size() != nPoints * 2 )
            bHasCoords = FALSE;

        std::vector<double> adColorCoords( adCoords );

        if ( pDraco )
        {
            if ( nTexCoord != 0 )
                adColorCoords = m_adDracoColorCoords;
        }
        else if ( nTexCoord != 0 && Number( pAttributes, strCoord.c_str(), dCoord ) && ! Accessor( (int)dCoord, 2, adColorCoords ) )
            return FALSE;

        std::vector<size_t> anOrder;

        if ( pDraco )
            anOrder = anDracoOrder;
        else if ( Number( &oPrimitive, "indices", dIndices ) )
        {
            if ( ! Accessor( (int)dIndices, 1, adIndices ) )
                return FALSE;
            anOrder.resize( adIndices.size() );
            for ( size_t nItem = 0; nItem < adIndices.size(); nItem++ )
            {
                if ( adIndices[ nItem ] < 0.0 || (size_t)adIndices[ nItem ] >= nPoints )
                    return Fail( "an index is out of range" );
                anOrder[ nItem ] = (size_t)adIndices[ nItem ];
            }
        }
        else
        {
            anOrder.resize( nPoints );
            for ( size_t nItem = 0; nItem < nPoints; nItem++ )
                anOrder[ nItem ] = nItem;
        }

            // glTF is right-handed and Ray's scenes are left-handed: z is
            // negated, and each face turned back round, so the model isn't
            // mirrored. Normals go through the inverse transpose.
        const double *m = oMatrix.ad;
        double        adInverse[ 9 ];

        oMatrix.Normals( adInverse );

        size_t nFirst = m_oModel.aoVertices.size();

        if ( m_pRig && ! RigPiece( oPrimitive, pAttributes, pDraco ? TRUE : FALSE, adPoints, bHasNormals ? adNormals : std::vector<double>() ) )
            return FALSE;
        for ( size_t nPoint = 0; nPoint < nPoints; nPoint++ )
        {
            double x = adPoints[ nPoint * 3 ], y = adPoints[ nPoint * 3 + 1 ], z = adPoints[ nPoint * 3 + 2 ];

            m_oModel.aoVertices.push_back( CVector( m[ 0 ] * x + m[ 4 ] * y + m[ 8 ] * z + m[ 12 ],
                                                    m[ 1 ] * x + m[ 5 ] * y + m[ 9 ] * z + m[ 13 ],
                                                    -( m[ 2 ] * x + m[ 6 ] * y + m[ 10 ] * z + m[ 14 ] ) ) );
            if ( bHasNormals )
            {
                double nx = adNormals[ nPoint * 3 ], ny = adNormals[ nPoint * 3 + 1 ], nz = adNormals[ nPoint * 3 + 2 ];
                double ox = adInverse[ 0 ] * nx + adInverse[ 1 ] * ny + adInverse[ 2 ] * nz;
                double oy = adInverse[ 3 ] * nx + adInverse[ 4 ] * ny + adInverse[ 5 ] * nz;
                double oz = adInverse[ 6 ] * nx + adInverse[ 7 ] * ny + adInverse[ 8 ] * nz;
                double dLength = sqrt( ox * ox + oy * oy + oz * oz );

                if ( dLength > 0.0 )
                {
                    ox /= dLength;
                    oy /= dLength;
                    oz /= dLength;
                }
                m_aoNormals.push_back( CVector( ox, oy, -oz ) );
            }
            else
                m_aoNormals.push_back( CVector( 0.0, 1.0, 0.0 ) );
                // glTF's v runs down from the image's top; Ray's runs up
                // from its bottom (as OBJ's does), so it is turned over.
            m_anCoords.push_back( bHasCoords ? adCoords[ nPoint * 2 ] : 0.0 );
            m_anCoords.push_back( bHasCoords ? 1.0 - adCoords[ nPoint * 2 + 1 ] : 0.0 );
        }
        if ( ! bHasNormals )
            m_bNormals = FALSE;
        if ( ! bHasCoords )
            m_bCoords = FALSE;

        std::vector<size_t> anFaces;

        if ( dMode == 4.0 )
        {
            for ( size_t nItem = 0; nItem + 2 < anOrder.size(); nItem += 3 )
            {
                anFaces.push_back( anOrder[ nItem ] );
                anFaces.push_back( anOrder[ nItem + 1 ] );
                anFaces.push_back( anOrder[ nItem + 2 ] );
            }
        }
        else if ( dMode == 5.0 )
        {
            for ( size_t nItem = 0; nItem + 2 < anOrder.size(); nItem++ )
            {
                BOOL bEven = ( nItem % 2 == 0 ) ? TRUE : FALSE;

                anFaces.push_back( anOrder[ bEven ? nItem : nItem + 1 ] );
                anFaces.push_back( anOrder[ bEven ? nItem + 1 : nItem ] );
                anFaces.push_back( anOrder[ nItem + 2 ] );
            }
        }
        else
        {
            for ( size_t nItem = 1; nItem + 1 < anOrder.size(); nItem++ )
            {
                anFaces.push_back( anOrder[ 0 ] );
                anFaces.push_back( anOrder[ nItem ] );
                anFaces.push_back( anOrder[ nItem + 1 ] );
            }
        }

        const CImageTexture::SImage *pImage = ( bColored && nImage >= 0 ) ? Image( nImage ) : NULL;
        int                          nModelImage = -1;
            // Whether the part's material has other images, read through the
            // same coordinates as its base color.
        BOOL                         bOtherImages = FALSE;

        if ( nPart >= 0 && (size_t)nPart < m_oModel.aoPartMaterials.size() && adColorCoords.size() == nPoints * 2 )
        {
            const ModelFile::SMaterial &oPartMaterial = m_oModel.aoPartMaterials[ (size_t)nPart ];

            for ( int nMap = ModelFile::MAP_METALLIC_ROUGHNESS; nMap < ModelFile::MAP_COUNT; nMap++ )
            {
                if ( oPartMaterial.anImage[ nMap ] >= 0 )
                    bOtherImages = TRUE;
            }
        }

        if ( pImage && adColorCoords.size() == nPoints * 2 )
        {
            std::shared_ptr<const CImageTexture::SImage> pShared = m_aoImages[ (size_t)nImage ].pImage;

            for ( size_t nAt = 0; nAt < m_oModel.apImages.size() && nModelImage < 0; nAt++ )
            {
                if ( m_oModel.apImages[ nAt ] == pShared )
                    nModelImage = (int)nAt;
            }
            if ( nModelImage < 0 )
            {
                nModelImage = (int)m_oModel.apImages.size();
                m_oModel.apImages.push_back( pShared );
            }
        }

        for ( size_t nFace = 0; nFace + 2 < anFaces.size(); nFace += 3 )
        {
            size_t a = anFaces[ nFace ], b = anFaces[ nFace + 1 ], c = anFaces[ nFace + 2 ];

            if ( a == b || b == c || a == c )
                continue;       // degenerate
                // Turned back round with the mirroring.
            m_oModel.anFaces.push_back( (int)( nFirst + a ) );
            m_oModel.anFaces.push_back( (int)( nFirst + c ) );
            m_oModel.anFaces.push_back( (int)( nFirst + b ) );

            CColor oColor( oFactor );

            if ( pImage && adColorCoords.size() == nPoints * 2 )
            {
                    // The texture at the face's middle, sRGB to linear,
                    // wrapped as glTF's default sampler does.
                double dU = ( adColorCoords[ a * 2 ] + adColorCoords[ b * 2 ] + adColorCoords[ c * 2 ] ) / 3.0;
                double dV = ( adColorCoords[ a * 2 + 1 ] + adColorCoords[ b * 2 + 1 ] + adColorCoords[ c * 2 + 1 ] ) / 3.0;
                int    nX = (int)( ( dU - floor( dU ) ) * pImage->nWidth );
                int    nY = (int)( ( dV - floor( dV ) ) * pImage->nHeight );

                nX = (std::min)( (std::max)( nX, 0 ), pImage->nWidth - 1 );
                nY = (std::min)( (std::max)( nY, 0 ), pImage->nHeight - 1 );

                const BYTE *pPixel = &pImage->anPixels[ ( (size_t)nY * (size_t)pImage->nWidth + (size_t)nX ) * 3 ];
                double      adLinear[ 3 ];

                for ( int nChannel = 0; nChannel < 3; nChannel++ )
                {
                    double dValue = pPixel[ nChannel ] / 255.0;

                    adLinear[ nChannel ] = ( dValue <= 0.04045 ) ? dValue / 12.92 : pow( ( dValue + 0.055 ) / 1.055, 2.4 );
                }
                oColor = CColor( oFactor.GetR() * adLinear[ 0 ], oFactor.GetG() * adLinear[ 1 ], oFactor.GetB() * adLinear[ 2 ] );
            }
            if ( bColored )
                m_bAnyColor = TRUE;
            m_aoFaceColors.push_back( oColor );
            m_oModel.abHasColor.push_back( bColored ? 1 : 0 );
            m_oModel.anFacePart.push_back( nPart );
            m_oModel.anFaceImage.push_back( nModelImage );
            m_oModel.aoFaceFactor.push_back( oFactor );
                // The corners in the order they were kept (a, c, b).
            size_t anCorner[ 3 ] = { a, c, b };

            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                BOOL bHave = ( nModelImage >= 0 || bOtherImages ) ? TRUE : FALSE;

                m_oModel.anFaceImageUVs.push_back( bHave ? adColorCoords[ anCorner[ nCorner ] * 2 ] : 0.0 );
                m_oModel.anFaceImageUVs.push_back( bHave ? adColorCoords[ anCorner[ nCorner ] * 2 + 1 ] : 0.0 );
            }
        }
        return TRUE;
    }

    BOOL CGltfReader::Read( const std::string &strData, const std::string &strNode )
    {
        std::string strJson, strBinary;
        const unsigned char *pData = (const unsigned char *)strData.data();

        if ( strData.size() >= 12 && memcmp( pData, "glTF", 4 ) == 0 )
        {
            uint32_t nVersion = Get32( pData + 4 );
            uint32_t nLength = Get32( pData + 8 );
            size_t   nAt = 12;

            if ( nVersion != 2 )
                return Fail( "is glTF version " + std::to_string( nVersion ) + "; Ray reads version 2" );
            if ( nLength > strData.size() )
                return Fail( "is cut short" );
            while ( nAt + 8 <= nLength )
            {
                uint32_t nChunk = Get32( pData + nAt );
                uint32_t nType = Get32( pData + nAt + 4 );

                if ( nAt + 8 + (size_t)nChunk > nLength )
                    return Fail( "has a chunk that runs past its end" );
                if ( nType == 0x4E4F534A && strJson.empty() )
                    strJson = strData.substr( nAt + 8, nChunk );
                else if ( nType == 0x004E4942 && strBinary.empty() )
                    strBinary = strData.substr( nAt + 8, nChunk );
                nAt += 8 + (size_t)nChunk;
            }
            if ( strJson.empty() )
                return Fail( "has no JSON chunk" );
        }
        else
            strJson = strData;

        IASLib::CJsonNode *pRoot = RayJson::Parse( strJson );

        if ( pRoot == NULL || ! pRoot->isObject() )
        {
            delete pRoot;
            return Fail( "isn't glTF: " + RayJson::GetError() );
        }
        m_pRoot = pRoot;

        const IASLib::CJsonNode *pAsset = m_pRoot->get( "asset" );
        const IASLib::CJsonNode *pVersion = pAsset ? pAsset->get( "version" ) : NULL;

        if ( pVersion == NULL || ! pVersion->isTextual() || pVersion->textString().compare( 0, 1, "2" ) != 0 )
            return Fail( "isn't glTF 2.0 (its asset.version)" );

        const IASLib::CJsonNode *pRequired = Array( "extensionsRequired" );

        for ( int nIndex = 0; pRequired && nIndex < pRequired->size(); nIndex++ )
        {
            std::string strName = pRequired->get( nIndex )->textString();

            if ( strName == "EXT_meshopt_compression" )
                return Fail( "needs " + strName + ", which Ray doesn't decode" );
        }
        if ( ! LoadBuffers( strBinary ) )
            return FALSE;

        const IASLib::CJsonNode *pNodes = Array( "nodes" );

        if ( m_pRig && ( ! RigNodes() || ! RigSkins() || ! RigClips() ) )
            return FALSE;
        if ( ! strNode.empty() )
        {
                // The named node and its children, in its own frame.
            int nFound = -1;

            for ( int nIndex = 0; pNodes && nIndex < pNodes->size(); nIndex++ )
            {
                const IASLib::CJsonNode *pName = pNodes->get( nIndex )->get( "name" );

                if ( pName && pName->isTextual() && pName->textString() == strNode )
                {
                    nFound = nIndex;
                    break;
                }
            }
            if ( nFound < 0 )
                return Fail( "has no node named \"" + strNode + "\"" );
            if ( m_pRig && ! m_bWorld )
                m_pRig->nFrame = nFound;

            SMatrix oFrame = SMatrix::Identity();

            if ( m_bWorld )
            {
                    // The node's parents, root first: their matrices are
                    // applied in turn before the node's own (Node adds that).
                std::vector<int> anChain;
                int              nChild = nFound;

                for ( int nGuard = 0; nGuard < pNodes->size(); nGuard++ )
                {
                    int nParent = -1;

                    for ( int nIndex = 0; nIndex < pNodes->size() && nParent < 0; nIndex++ )
                    {
                        const IASLib::CJsonNode *pChildren = pNodes->get( nIndex )->get( "children" );

                        for ( int nAt = 0; pChildren && pChildren->isArray() && nAt < pChildren->size(); nAt++ )
                        {
                            if ( pChildren->get( nAt )->intValue() == nChild )
                                nParent = nIndex;
                        }
                    }
                    if ( nParent < 0 )
                        break;
                    anChain.insert( anChain.begin(), nParent );
                    nChild = nParent;
                }
                for ( int nParent : anChain )
                    oFrame = oFrame * NodeMatrix( *pNodes->get( nParent ) );
                oFrame = oFrame * NodeMatrix( *pNodes->get( nFound ) );
            }
            if ( ! Node( nFound, oFrame, 0 ) )
                return FALSE;
        }
        else
        {
            const IASLib::CJsonNode *pScenes = Array( "scenes" );
            double                   dScene = 0.0;

            Number( m_pRoot, "scene", dScene );

            const IASLib::CJsonNode *pScene = pScenes ? pScenes->get( (int)dScene ) : NULL;
            const IASLib::CJsonNode *pRoots = pScene ? pScene->get( "nodes" ) : NULL;

            if ( pRoots && pRoots->isArray() )
            {
                for ( int nIndex = 0; nIndex < pRoots->size(); nIndex++ )
                {
                    int nRoot = pRoots->get( nIndex )->intValue();
                    const IASLib::CJsonNode *pNode = pNodes ? pNodes->get( nRoot ) : NULL;

                    if ( pNode == NULL )
                        return Fail( "a scene names a missing node" );
                    if ( ! Node( nRoot, NodeMatrix( *pNode ), 0 ) )
                        return FALSE;
                }
            }
            else
            {
                    // No scene: every node that is no node's child.
                std::vector<unsigned char> abChild( pNodes ? (size_t)pNodes->size() : 0, 0 );

                for ( int nIndex = 0; pNodes && nIndex < pNodes->size(); nIndex++ )
                {
                    const IASLib::CJsonNode *pChildren = pNodes->get( nIndex )->get( "children" );

                    for ( int nChild = 0; pChildren && pChildren->isArray() && nChild < pChildren->size(); nChild++ )
                    {
                        int nKid = pChildren->get( nChild )->intValue();

                        if ( nKid >= 0 && (size_t)nKid < abChild.size() )
                            abChild[ (size_t)nKid ] = 1;
                    }
                }
                for ( int nIndex = 0; pNodes && nIndex < pNodes->size(); nIndex++ )
                {
                    if ( ! abChild[ (size_t)nIndex ] && ! Node( nIndex, NodeMatrix( *pNodes->get( nIndex ) ), 0 ) )
                        return FALSE;
                }
            }
        }

        if ( m_oModel.anFaces.empty() )
            return Fail( m_strMaterial.empty() ? "has no triangles" : "has no triangles with the material \"" + m_strMaterial + "\"" );
        if ( m_pRig )
        {
                // At rest its skins hold it, not its nodes: the shape a pose
                // bends, which sets its size and where its textures lie.
            m_pRig->nVertices = m_oModel.aoVertices.size();
            if ( ! m_pRig->Bend( -1, 0.0, m_oModel.aoVertices, m_aoNormals, m_strError ) )
                return FALSE;
            m_oModel.pRig = m_pRig;
        }
        if ( m_bNormals )
            m_oModel.aoNormals = m_aoNormals;
        if ( m_bCoords )
            m_oModel.anUVs = m_anCoords;
        if ( m_bAnyColor )
            m_oModel.aoFaceColors = m_aoFaceColors;
        else
            m_oModel.abHasColor.clear();
        if ( m_oModel.apImages.empty() )
        {
            m_oModel.anFaceImage.clear();
            m_oModel.aoFaceFactor.clear();
            m_oModel.anFaceImageUVs.clear();
        }
        if ( m_oModel.astrParts.empty() )
            m_oModel.anFacePart.clear();
        return TRUE;
    }
}

namespace ModelFile
{

BOOL IsGltf( const std::string &strData, const std::string &strName )
{
    std::string strLower( strName );

    for ( char &chNext : strLower )
        chNext = (char)tolower( (unsigned char)chNext );
    if ( strData.size() >= 4 && memcmp( strData.data(), "glTF", 4 ) == 0 )
        return TRUE;
    return ( strLower.size() >= 5 && strLower.compare( strLower.size() - 5, 5, ".gltf" ) == 0 ) ||
           ( strLower.size() >= 4 && strLower.compare( strLower.size() - 4, 4, ".glb" ) == 0 );
}

BOOL ReadGltf( const std::string &strData, const SGltfFiles *pFiles, const std::string &strNode,
               const std::string &strMaterial, SModel &oModel, std::string &strError, BOOL bWorld, BOOL bMaterialImages, BOOL bRig )
{
    CGltfReader oReader( pFiles, oModel, strError );

    oReader.m_strMaterial = strMaterial;
    oReader.m_bWorld = bWorld;
    oReader.m_bMaterialImages = bMaterialImages;
    if ( bRig )
        oReader.m_pRig = std::make_shared<SRig>();
    oModel = SModel();
    return oReader.Read( strData, strNode );
}

BOOL GltfUris( const std::string &strData, std::vector<std::string> &astrUris, std::string &strError )
{
    astrUris.clear();
    if ( strData.size() >= 4 && memcmp( strData.data(), "glTF", 4 ) == 0 )
    {
            // A .glb's JSON names files too, though they're rarely there.
        if ( strData.size() < 20 )
            return TRUE;

        uint32_t nChunk = Get32( (const unsigned char *)strData.data() + 12 );

        if ( 20 + (size_t)nChunk > strData.size() )
            return TRUE;
        return GltfUris( strData.substr( 20, nChunk ), astrUris, strError );
    }

    std::unique_ptr<IASLib::CJsonNode> pRoot( RayJson::Parse( strData ) );

    if ( ! pRoot || ! pRoot->isObject() )
    {
        strError = "isn't glTF: " + RayJson::GetError();
        return FALSE;
    }

    const char *astrKinds[] = { "buffers", "images" };

    for ( const char *strKind : astrKinds )
    {
        const IASLib::CJsonNode *pList = pRoot->get( strKind );

        for ( int nIndex = 0; pList && pList->isArray() && nIndex < pList->size(); nIndex++ )
        {
            const IASLib::CJsonNode *pUri = pList->get( nIndex )->get( "uri" );

            if ( pUri && pUri->isTextual() && pUri->textString().compare( 0, 5, "data:" ) != 0 )
            {
                std::string strUri = pUri->textString();
                std::string strLower( strUri );

                for ( char &chNext : strLower )
                    chNext = (char)tolower( (unsigned char)chNext );
                    // Images only if they're PNGs, the only kind Ray reads.
                if ( strcmp( strKind, "images" ) == 0 &&
                     ! ( strLower.size() >= 4 && strLower.compare( strLower.size() - 4, 4, ".png" ) == 0 ) )
                    continue;
                if ( strUri.find( ".." ) != std::string::npos || strUri.find( ':' ) != std::string::npos ||
                     ( ! strUri.empty() && ( strUri[ 0 ] == '/' || strUri[ 0 ] == '\\' ) ) )
                {
                    strError = "names a file outside its folder (\"" + strUri + "\")";
                    return FALSE;
                }
                astrUris.push_back( strUri );
            }
        }
    }
    return TRUE;
}

}
