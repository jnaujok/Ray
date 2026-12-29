/*************************************************************************
*   ModelFile                                                            *
*                                                                        *
*   See ModelFile.h.                                                     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "ModelFile.h"
#include "PlaceIndex.h"
#include "Rig.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <tuple>
#include <unordered_map>

namespace
{
    std::string Lower( const std::string &strText )
    {
        std::string strLower( strText );

        for ( size_t nIndex = 0; nIndex < strLower.size(); nIndex++ )
        {
            if ( strLower[ nIndex ] >= 'A' && strLower[ nIndex ] <= 'Z' )
                strLower[ nIndex ] = (char)( strLower[ nIndex ] - 'A' + 'a' );
        }
        return strLower;
    }

    BOOL EndsWith( const std::string &strText, const char *strEnd )
    {
        size_t nLength = strlen( strEnd );

        return strText.size() >= nLength && strText.compare( strText.size() - nLength, nLength, strEnd ) == 0;
    }

    uint32_t Little32( const unsigned char *pData )
    {
        return (uint32_t)pData[ 0 ] | ( (uint32_t)pData[ 1 ] << 8 ) | ( (uint32_t)pData[ 2 ] << 16 ) | ( (uint32_t)pData[ 3 ] << 24 );
    }

    float LittleFloat( const unsigned char *pData )
    {
        uint32_t nBits = Little32( pData );
        float    fValue;

        memcpy( &fValue, &nBits, sizeof( fValue ) );
        return fValue;
    }

        // The creases' and corners' points, given by number in the file, as
        // vertices of the model; those of no vertex are left out.
    void NameCreases( RaySubdivision::SCage &oCage, const std::vector<int> &anVertexOf )
    {
        std::vector<RaySubdivision::SCrease>  aoCreases;
        std::vector< std::pair<int, FLT> >    aoCorners;

        for ( RaySubdivision::SCrease oCrease : oCage.aoCreases )
        {
            oCrease.nA = anVertexOf[ (size_t)oCrease.nA ];
            oCrease.nB = anVertexOf[ (size_t)oCrease.nB ];
            if ( oCrease.nA >= 0 && oCrease.nB >= 0 && oCrease.nSharpness > 0.0 )
                aoCreases.push_back( oCrease );
        }
        for ( std::pair<int, FLT> oCorner : oCage.aoCorners )
        {
            oCorner.first = anVertexOf[ (size_t)oCorner.first ];
            if ( oCorner.first >= 0 && oCorner.second > 0.0 )
                aoCorners.push_back( oCorner );
        }
        oCage.aoCreases.swap( aoCreases );
        oCage.aoCorners.swap( aoCorners );
    }

        // Joins corners at exactly the same place into one vertex.
    class CWelder
    {
        public:
            explicit CWelder( ModelFile::SModel &oModel ) : m_oModel( oModel ) {}

            int Add( double dX, double dY, double dZ )
            {
                SKey oKey = { dX, dY, dZ };
                auto it = m_oIndex.find( oKey );

                if ( it != m_oIndex.end() )
                    return it->second;

                int nIndex = (int)m_oModel.aoVertices.size();

                m_oModel.aoVertices.push_back( CVector( dX, dY, dZ ) );
                m_oIndex.emplace( oKey, nIndex );
                return nIndex;
            }

        private:
            struct SKey
            {
                double  adValue[ 3 ];

                bool operator ==( const SKey &oOther ) const
                {
                    return adValue[ 0 ] == oOther.adValue[ 0 ] && adValue[ 1 ] == oOther.adValue[ 1 ] && adValue[ 2 ] == oOther.adValue[ 2 ];
                }
            };
            struct SHash
            {
                size_t operator ()( const SKey &oKey ) const
                {
                    uint64_t nHash = 0;

                    for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    {
                            // +0.0 and -0.0 are the same place.
                        double   dValue = ( oKey.adValue[ nAxis ] == 0.0 ) ? 0.0 : oKey.adValue[ nAxis ];
                        uint64_t nBits;

                        memcpy( &nBits, &dValue, sizeof( nBits ) );
                            // Mixed so every bit reaches the low ones: a float
                            // made a double has 29 low bits of zeros, and some
                            // tables pick a bucket by the low bits alone.
                        nHash = ( nHash ^ nBits ) + 0x9E3779B97F4A7C15ULL;
                        nHash = ( nHash ^ ( nHash >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
                        nHash = ( nHash ^ ( nHash >> 27 ) ) * 0x94D049BB133111EBULL;
                        nHash ^= nHash >> 31;
                    }
                    return (size_t)nHash;
                }
            };

            ModelFile::SModel                          &m_oModel;
            std::unordered_map<SKey, int, SHash>        m_oIndex;
    };

    BOOL Finite( double dValue )
    {
        return std::isfinite( dValue ) ? TRUE : FALSE;
    }

    BOOL ReadBinaryStl( const std::string &strData, ModelFile::SModel &oModel, std::string &strError )
    {
        const unsigned char *pData = (const unsigned char *)strData.data();
        uint32_t             nCount = Little32( pData + 80 );
        CWelder              oWelder( oModel );
        std::string          strHeader( strData, 0, 80 );
        size_t               nColorAt = strHeader.find( "COLOR=" );
        BOOL                 bMagics = ( nColorAt != std::string::npos && nColorAt + 10 <= 80 );
        CColor               oModelColor( 1.0, 1.0, 1.0 );
        BOOL                 bAnyColor = FALSE;

        if ( bMagics )
        {
            const unsigned char *pColor = pData + nColorAt + 6;

            oModelColor.Set( pColor[ 0 ] / 255.0, pColor[ 1 ] / 255.0, pColor[ 2 ] / 255.0 );
        }
        oModel.anFaces.reserve( (size_t)nCount * 3 );
        oModel.aoFaceColors.resize( nCount );
        oModel.abHasColor.resize( nCount, 0 );
        for ( uint32_t nFace = 0; nFace < nCount; nFace++ )
        {
            const unsigned char *pFace = pData + 84 + ( (size_t)nFace * 50 );

            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                const unsigned char *pCorner = pFace + 12 + ( nCorner * 12 );
                double               dX = LittleFloat( pCorner );
                double               dY = LittleFloat( pCorner + 4 );
                double               dZ = LittleFloat( pCorner + 8 );

                if ( ! Finite( dX ) || ! Finite( dY ) || ! Finite( dZ ) )
                {
                    strError = "triangle " + std::to_string( (unsigned long)nFace + 1 ) + " has a corner that isn't a number";
                    return FALSE;
                }
                oModel.anFaces.push_back( oWelder.Add( dX, dY, dZ ) );
            }

            unsigned int nAttribute = (unsigned int)pFace[ 48 ] | ( (unsigned int)pFace[ 49 ] << 8 );
            unsigned int nLow = nAttribute & 31;
            unsigned int nMiddle = ( nAttribute >> 5 ) & 31;
            unsigned int nHigh = ( nAttribute >> 10 ) & 31;

            if ( bMagics )
            {
                    // Bit 15 clear: the face's own color, red first.
                if ( ( nAttribute & 0x8000 ) == 0 )
                    oModel.aoFaceColors[ nFace ].Set( nLow / 31.0, nMiddle / 31.0, nHigh / 31.0 );
                else
                    oModel.aoFaceColors[ nFace ] = oModelColor;
                oModel.abHasColor[ nFace ] = 1;
                bAnyColor = TRUE;
            }
            else if ( nAttribute & 0x8000 )
            {
                    // VisCAM and SolidView: bit 15 set, blue first.
                oModel.aoFaceColors[ nFace ].Set( nHigh / 31.0, nMiddle / 31.0, nLow / 31.0 );
                oModel.abHasColor[ nFace ] = 1;
                bAnyColor = TRUE;
            }
        }
        if ( ! bAnyColor )
        {
            oModel.aoFaceColors.clear();
            oModel.abHasColor.clear();
        }
        return TRUE;
    }

        // The next word of an ASCII file, or FALSE at its end.
    BOOL NextWord( const std::string &strData, size_t &nAt, std::string &strWord )
    {
        while ( nAt < strData.size() && isspace( (unsigned char)strData[ nAt ] ) )
            nAt++;
        if ( nAt >= strData.size() )
            return FALSE;

        size_t nStart = nAt;

        while ( nAt < strData.size() && ! isspace( (unsigned char)strData[ nAt ] ) )
            nAt++;
        strWord.assign( strData, nStart, nAt - nStart );
        return TRUE;
    }

    BOOL ToNumber( const std::string &strWord, double &dValue )
    {
        char *pEnd = NULL;

        if ( strWord.empty() )
            return FALSE;
        dValue = strtod( strWord.c_str(), &pEnd );
        return ( pEnd && *pEnd == '\0' && Finite( dValue ) ) ? TRUE : FALSE;
    }

    BOOL ReadAsciiStl( const std::string &strData, ModelFile::SModel &oModel, std::string &strError )
    {
        size_t      nAt = 0;
        std::string strWord;
        CWelder     oWelder( oModel );
        int         nCorners = 0;
        long        nFacets = 0;

        while ( NextWord( strData, nAt, strWord ) )
        {
            std::string strLower = Lower( strWord );

            if ( strLower == "facet" )
            {
                if ( nCorners != 0 )
                {
                    strError = "facet " + std::to_string( nFacets ) + " doesn't have three vertices";
                    return FALSE;
                }
                nFacets++;
            }
            else if ( strLower == "vertex" )
            {
                double adValue[ 3 ];

                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                {
                    if ( ! NextWord( strData, nAt, strWord ) || ! ToNumber( strWord, adValue[ nAxis ] ) )
                    {
                        strError = "a vertex in facet " + std::to_string( nFacets ) + " doesn't have three numbers";
                        return FALSE;
                    }
                }
                if ( nCorners == 3 )
                {
                    strError = "facet " + std::to_string( nFacets ) + " has more than three vertices";
                    return FALSE;
                }
                oModel.anFaces.push_back( oWelder.Add( adValue[ 0 ], adValue[ 1 ], adValue[ 2 ] ) );
                nCorners++;
            }
            else if ( strLower == "endfacet" )
            {
                if ( nCorners != 3 )
                {
                    strError = "facet " + std::to_string( nFacets ) + " doesn't have three vertices";
                    return FALSE;
                }
                nCorners = 0;
            }
        }
        if ( nCorners != 0 )
        {
            strError = "the file ends inside facet " + std::to_string( nFacets );
            return FALSE;
        }
        return TRUE;
    }

        // Reads one OBJ index ("3", "-1"), counted from 1 or back from the
        // last of nCount read so far, into a 0-based index.
    BOOL ObjIndex( const std::string &strText, size_t nCount, int &nIndex )
    {
        char *pEnd = NULL;
        long  nValue;

        if ( strText.empty() )
            return FALSE;
        nValue = strtol( strText.c_str(), &pEnd, 10 );
        if ( ! pEnd || *pEnd != '\0' || nValue == 0 )
            return FALSE;
        if ( nValue < 0 )
            nValue += (long)nCount;
        else
            nValue -= 1;
        if ( nValue < 0 || nValue >= (long)nCount )
            return FALSE;
        nIndex = (int)nValue;
        return TRUE;
    }
}

namespace ModelFile
{

BOOL ReadStl( const std::string &strData, SModel &oModel, std::string &strError )
{
    oModel = SModel();
    if ( strData.size() >= 84 )
    {
        uint32_t nCount = Little32( (const unsigned char *)strData.data() + 80 );

        if ( 84 + ( (uint64_t)nCount * 50 ) == (uint64_t)strData.size() )
        {
            if ( nCount == 0 )
            {
                strError = "has no triangles";
                return FALSE;
            }
            return ReadBinaryStl( strData, oModel, strError );
        }
    }

    size_t nStart = 0;

    while ( nStart < strData.size() && isspace( (unsigned char)strData[ nStart ] ) )
        nStart++;
    if ( Lower( strData.substr( nStart, 5 ) ) != "solid" )
    {
        strError = "isn't an STL file (neither the size of a binary one nor starting \"solid\")";
        return FALSE;
    }
        // Text has no zero bytes; a binary file does, in its header or its
        // numbers, so one of the wrong length is reported as that.
    if ( strData.find( '\0' ) != std::string::npos )
    {
        strError = "is a binary STL whose size doesn't match its count of triangles";
        return FALSE;
    }
    if ( ! ReadAsciiStl( strData, oModel, strError ) )
        return FALSE;
    if ( oModel.anFaces.empty() )
    {
        strError = "has no triangles";
        return FALSE;
    }
    return TRUE;
}

BOOL ReadObj( const std::string &strData, SModel &oModel, std::string &strError, BOOL bCage )
{
    std::vector<CVector>    aoPositions;
    std::vector<FLT>        anTexCoords;        // u, v pairs
    std::vector<CVector>    aoNormals;
        // The corners of every triangle, as (position, coordinates, normal)
        // indices, -1 where a corner has none.
    std::vector< std::tuple<int, int, int> > aoCorners;
    std::shared_ptr<RaySubdivision::SCage>  pCage = bCage ? std::make_shared<RaySubdivision::SCage>() : std::shared_ptr<RaySubdivision::SCage>();
    size_t                  nAt = 0;
    long                    nLine = 0;
    std::string             strLine;
    std::string             strWord;
    std::vector<std::string>    astrWords;

    oModel = SModel();
    while ( nAt < strData.size() )
    {
        size_t nEnd = strData.find( '\n', nAt );
        strLine.assign( strData, nAt, ( nEnd == std::string::npos ) ? std::string::npos : nEnd - nAt );

        nAt = ( nEnd == std::string::npos ) ? strData.size() : nEnd + 1;
        nLine++;

        size_t nHash = strLine.find( '#' );

        if ( nHash != std::string::npos )
            strLine.erase( nHash );

        size_t nWord = 0;

        astrWords.clear();
        while ( NextWord( strLine, nWord, strWord ) )
            astrWords.push_back( strWord );
        if ( astrWords.empty() )
            continue;

        const std::string &strKey = astrWords[ 0 ];
            // Where an error is: put together only for one.
        auto               Where = [ & ]( void ) { return "line " + std::to_string( nLine ); };

        if ( strKey == "v" || strKey == "vn" )
        {
            double adValue[ 3 ];

            if ( astrWords.size() < 4 )
            {
                strError = Where() + ": \"" + strKey + "\" needs three numbers";
                return FALSE;
            }
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                if ( ! ToNumber( astrWords[ (size_t)nAxis + 1 ], adValue[ nAxis ] ) )
                {
                    strError = Where() + ": \"" + astrWords[ (size_t)nAxis + 1 ] + "\" isn't a number";
                    return FALSE;
                }
            }
            ( ( strKey == "v" ) ? aoPositions : aoNormals ).push_back( CVector( adValue[ 0 ], adValue[ 1 ], adValue[ 2 ] ) );
        }
        else if ( strKey == "vt" )
        {
            double dU;
            double dV = 0.0;

            if ( astrWords.size() < 2 || ! ToNumber( astrWords[ 1 ], dU ) ||
                 ( astrWords.size() >= 3 && ! ToNumber( astrWords[ 2 ], dV ) ) )
            {
                strError = Where() + ": \"vt\" needs one or two numbers";
                return FALSE;
            }
            anTexCoords.push_back( (FLT)dU );
            anTexCoords.push_back( (FLT)dV );
        }
        else if ( strKey == "f" )
        {
            std::vector< std::tuple<int, int, int> > aoFace;

            if ( astrWords.size() < 4 )
            {
                strError = Where() + ": a face needs at least three corners";
                return FALSE;
            }
            for ( size_t nCorner = 1; nCorner < astrWords.size(); nCorner++ )
            {
                const std::string &strCorner = astrWords[ nCorner ];
                size_t             nSlash1 = strCorner.find( '/' );
                size_t             nSlash2 = ( nSlash1 == std::string::npos ) ? std::string::npos : strCorner.find( '/', nSlash1 + 1 );
                std::string        strV = strCorner.substr( 0, nSlash1 );
                std::string        strT = ( nSlash1 == std::string::npos ) ? "" :
                                          strCorner.substr( nSlash1 + 1, ( nSlash2 == std::string::npos ) ? std::string::npos : nSlash2 - nSlash1 - 1 );
                std::string        strN = ( nSlash2 == std::string::npos ) ? "" : strCorner.substr( nSlash2 + 1 );
                int                nV = -1;
                int                nT = -1;
                int                nN = -1;

                if ( ! ObjIndex( strV, aoPositions.size(), nV ) ||
                     ( ! strT.empty() && ! ObjIndex( strT, anTexCoords.size() / 2, nT ) ) ||
                     ( ! strN.empty() && ! ObjIndex( strN, aoNormals.size(), nN ) ) )
                {
                    strError = Where() + ": the corner \"" + strCorner + "\" names something not yet given";
                    return FALSE;
                }
                aoFace.push_back( std::make_tuple( nV, nT, nN ) );
            }
            if ( bCage )
                RaySubdivision::AddFan( *pCage, aoCorners.size() / 3, aoFace.size() );
                // A fan of triangles from the first corner.
            for ( size_t nCorner = 1; nCorner + 1 < aoFace.size(); nCorner++ )
            {
                aoCorners.push_back( aoFace[ 0 ] );
                aoCorners.push_back( aoFace[ nCorner ] );
                aoCorners.push_back( aoFace[ nCorner + 1 ] );
            }
        }
        else if ( bCage && strKey == "t" && astrWords.size() >= 3 && ( astrWords[ 1 ] == "crease" || astrWords[ 1 ] == "corner" ) )
        {
                // "t crease 2/1/0 a b s": two vertices, counted from 0, and
                // how sharp the edge between them is; "t corner 1/1/0 a s".
            const BOOL      bCrease = ( astrWords[ 1 ] == "crease" ) ? TRUE : FALSE;
            const size_t    nWants = bCrease ? 6 : 5;
            double          adValue[ 3 ] = { 0.0, 0.0, 0.0 };
            const size_t    nPlaces = bCrease ? 2 : 1;

            for ( size_t nWord = 3; nWord < nWants; nWord++ )
            {
                if ( astrWords.size() != nWants || ! ToNumber( astrWords[ nWord ], adValue[ nWord - 3 ] ) ||
                     ( nWord - 3 < nPlaces && ( adValue[ nWord - 3 ] < 0.0 || adValue[ nWord - 3 ] >= (double)aoPositions.size() ||
                                                adValue[ nWord - 3 ] != floor( adValue[ nWord - 3 ] ) ) ) )
                {
                    strError = Where() + ": \"t " + astrWords[ 1 ] + "\" needs " +
                               ( bCrease ? "2/1/0, two vertices (counted from 0) and a sharpness" : "1/1/0, a vertex (counted from 0) and a sharpness" );
                    return FALSE;
                }
            }
            if ( bCrease )
            {
                RaySubdivision::SCrease oCrease;

                oCrease.nA = (int)adValue[ 0 ];
                oCrease.nB = (int)adValue[ 1 ];
                oCrease.nSharpness = (std::max)( 0.0, adValue[ 2 ] );
                pCage->aoCreases.push_back( oCrease );
            }
            else
                pCage->aoCorners.push_back( std::make_pair( (int)adValue[ 0 ], (FLT)(std::max)( 0.0, adValue[ 1 ] ) ) );
        }
            // Anything else (o, g, s, usemtl, mtllib, l, p, ...) is ignored.
    }

    if ( aoCorners.empty() )
    {
        strError = "has no faces";
        return FALSE;
    }

    BOOL bAllUVs = TRUE;
    BOOL bAllNormals = TRUE;

    for ( size_t nCorner = 0; nCorner < aoCorners.size(); nCorner++ )
    {
        if ( std::get<1>( aoCorners[ nCorner ] ) < 0 )
            bAllUVs = FALSE;
        if ( std::get<2>( aoCorners[ nCorner ] ) < 0 )
            bAllNormals = FALSE;
    }

        // One vertex for each different corner.
    CPlaceIndex         oVertexOf;
    std::vector<int>    anFirstOf( bCage ? aoPositions.size() : 0, -1 );     // each position's first vertex

    oModel.anFaces.reserve( aoCorners.size() );
    for ( size_t nCorner = 0; nCorner < aoCorners.size(); nCorner++ )
    {
        std::tuple<int, int, int> oKey = std::make_tuple( std::get<0>( aoCorners[ nCorner ] ),
                                                          bAllUVs ? std::get<1>( aoCorners[ nCorner ] ) : -1,
                                                          bAllNormals ? std::get<2>( aoCorners[ nCorner ] ) : -1 );
        bool   bNew;
        size_t nIndex = oVertexOf.Find( std::get<0>( oKey ), std::get<1>( oKey ), std::get<2>( oKey ), bNew );

        if ( bNew )
        {
            oModel.aoVertices.push_back( aoPositions[ (size_t)std::get<0>( oKey ) ] );
            if ( bCage )
            {
                int &nFirst = anFirstOf[ (size_t)std::get<0>( oKey ) ];

                nFirst = ( nFirst < 0 ) ? (int)nIndex : nFirst;
                pCage->anPoint.push_back( nFirst );
            }
            if ( bAllUVs )
            {
                oModel.anUVs.push_back( anTexCoords[ (size_t)std::get<1>( oKey ) * 2 ] );
                oModel.anUVs.push_back( anTexCoords[ ( (size_t)std::get<1>( oKey ) * 2 ) + 1 ] );
            }
            if ( bAllNormals )
            {
                CVector oNormal( aoNormals[ (size_t)std::get<2>( oKey ) ] );

                if ( oNormal.Magnitude() == 0.0 )
                {
                    strError = "a normal is [0, 0, 0]";
                    return FALSE;
                }
                oNormal.Normalize();
                oModel.aoNormals.push_back( oNormal );
            }
        }
        oModel.anFaces.push_back( (int)nIndex );
    }
    if ( bCage )
    {
        NameCreases( *pCage, anFirstOf );
        oModel.pCage = pCage;
    }
    return TRUE;
}

std::string UnescapeUri( const std::string &strUri )
{
    std::string strOut;

    for ( size_t nIndex = 0; nIndex < strUri.size(); nIndex++ )
    {
        if ( strUri[ nIndex ] == '%' && nIndex + 2 < strUri.size() && isxdigit( (unsigned char)strUri[ nIndex + 1 ] ) &&
             isxdigit( (unsigned char)strUri[ nIndex + 2 ] ) )
        {
            strOut += (char)strtol( strUri.substr( nIndex + 1, 2 ).c_str(), NULL, 16 );
            nIndex += 2;
        }
        else
            strOut += strUri[ nIndex ];
    }
    return strOut;
}

}

namespace
{
        // A PLY property: its type's size in bytes and whether it is a float,
        // signed or not; a list's count type too.
    struct SPlyType
    {
        int     nSize = 0;
        BOOL    bFloat = FALSE;
        BOOL    bSigned = FALSE;
    };

    BOOL PlyType( const std::string &strName, SPlyType &oType )
    {
        static const struct { const char *pName; int nSize; BOOL bFloat; BOOL bSigned; } aoTypes[] =
        {
            { "char", 1, FALSE, TRUE }, { "int8", 1, FALSE, TRUE }, { "uchar", 1, FALSE, FALSE }, { "uint8", 1, FALSE, FALSE },
            { "short", 2, FALSE, TRUE }, { "int16", 2, FALSE, TRUE }, { "ushort", 2, FALSE, FALSE }, { "uint16", 2, FALSE, FALSE },
            { "int", 4, FALSE, TRUE }, { "int32", 4, FALSE, TRUE }, { "uint", 4, FALSE, FALSE }, { "uint32", 4, FALSE, FALSE },
            { "float", 4, TRUE, TRUE }, { "float32", 4, TRUE, TRUE }, { "double", 8, TRUE, TRUE }, { "float64", 8, TRUE, TRUE },
        };

        for ( const auto &oEntry : aoTypes )
        {
            if ( strName == oEntry.pName )
            {
                oType.nSize = oEntry.nSize;
                oType.bFloat = oEntry.bFloat;
                oType.bSigned = oEntry.bSigned;
                return TRUE;
            }
        }
        return FALSE;
    }

    struct SPlyProperty
    {
        std::string strName;
        SPlyType    oType;
        BOOL        bList = FALSE;
        SPlyType    oCount;
    };

    struct SPlyElement
    {
        std::string                 strName;
        uint64_t                    nCount = 0;
        std::vector<SPlyProperty>   aoProperties;
    };

        // Reads PLY numbers one after another, as text or binary.
    class CPlyReader
    {
        public:
            CPlyReader( const std::string &strData, size_t nAt, int nFormat ) : m_strData( strData ), m_nAt( nAt ), m_nFormat( nFormat ) {}

            BOOL Number( const SPlyType &oType, double &dValue )
            {
                if ( m_nFormat == 0 )
                {
                    while ( m_nAt < m_strData.size() && isspace( (unsigned char)m_strData[ m_nAt ] ) )
                        m_nAt++;
                    if ( m_nAt >= m_strData.size() )
                        return FALSE;

                    const char *pStart = m_strData.c_str() + m_nAt;
                    char       *pEnd = NULL;

                    dValue = strtod( pStart, &pEnd );
                    if ( pEnd == pStart )
                        return FALSE;
                    m_nAt += (size_t)( pEnd - pStart );
                    return TRUE;
                }
                if ( m_nAt + (size_t)oType.nSize > m_strData.size() )
                    return FALSE;

                unsigned char   abBytes[ 8 ];
                const unsigned char *pData = (const unsigned char *)m_strData.data() + m_nAt;

                for ( int i = 0; i < oType.nSize; i++ )
                    abBytes[ i ] = ( m_nFormat == 1 ) ? pData[ i ] : pData[ oType.nSize - 1 - i ];
                m_nAt += (size_t)oType.nSize;

                uint64_t nBits = 0;

                for ( int i = oType.nSize - 1; i >= 0; i-- )
                    nBits = ( nBits << 8 ) | abBytes[ i ];
                if ( oType.bFloat )
                {
                    if ( oType.nSize == 4 )
                    {
                        uint32_t    nWord = (uint32_t)nBits;
                        float       fValue;

                        memcpy( &fValue, &nWord, sizeof( fValue ) );
                        dValue = fValue;
                    }
                    else
                        memcpy( &dValue, &nBits, sizeof( dValue ) );
                }
                else if ( oType.bSigned )
                {
                    int     nShift = 64 - ( 8 * oType.nSize );

                    dValue = (double)( (int64_t)( nBits << nShift ) >> nShift );
                }
                else
                    dValue = (double)nBits;
                return TRUE;
            }

        private:
            const std::string  &m_strData;
            size_t              m_nAt;
            int                 m_nFormat;      // 0 text, 1 little-endian, 2 big-endian
    };
}

namespace ModelFile
{

BOOL ReadPly( const std::string &strData, SModel &oModel, std::string &strError, BOOL bCage )
{
    oModel = SModel();
    if ( strData.compare( 0, 3, "ply" ) != 0 )
    {
        strError = "isn't a PLY file (it doesn't start \"ply\")";
        return FALSE;
    }

    size_t                      nEnd = strData.find( "end_header" );
    int                         nFormat = -1;
    std::vector<SPlyElement>    aoElements;

    if ( nEnd == std::string::npos )
    {
        strError = "is a PLY file with no end_header";
        return FALSE;
    }

    size_t      nLine = strData.find( '\n' );

    while ( nLine != std::string::npos && nLine < nEnd )
    {
        size_t      nNext = strData.find( '\n', nLine + 1 );
        std::string strLine = strData.substr( nLine + 1, ( nNext == std::string::npos ? strData.size() : nNext ) - nLine - 1 );
        std::vector<std::string> astrWords;
        size_t      nAt = 0;

        while ( nAt < strLine.size() )
        {
            while ( nAt < strLine.size() && isspace( (unsigned char)strLine[ nAt ] ) )
                nAt++;

            size_t nStart = nAt;

            while ( nAt < strLine.size() && ! isspace( (unsigned char)strLine[ nAt ] ) )
                nAt++;
            if ( nAt > nStart )
                astrWords.push_back( strLine.substr( nStart, nAt - nStart ) );
        }
        nLine = nNext;
        if ( astrWords.empty() )
            continue;
        if ( astrWords[ 0 ] == "format" && astrWords.size() >= 2 )
        {
            if ( astrWords[ 1 ] == "ascii" )
                nFormat = 0;
            else if ( astrWords[ 1 ] == "binary_little_endian" )
                nFormat = 1;
            else if ( astrWords[ 1 ] == "binary_big_endian" )
                nFormat = 2;
            else
            {
                strError = "is a PLY file of an unknown format \"" + astrWords[ 1 ] + "\"";
                return FALSE;
            }
        }
        else if ( astrWords[ 0 ] == "element" && astrWords.size() >= 3 )
        {
            SPlyElement oElement;

            oElement.strName = astrWords[ 1 ];
            oElement.nCount = strtoull( astrWords[ 2 ].c_str(), NULL, 10 );
            aoElements.push_back( oElement );
        }
        else if ( astrWords[ 0 ] == "property" && ! aoElements.empty() )
        {
            SPlyProperty oProperty;
            BOOL         bTyped;

            if ( astrWords.size() >= 5 && astrWords[ 1 ] == "list" )
            {
                oProperty.bList = TRUE;
                bTyped = PlyType( astrWords[ 2 ], oProperty.oCount ) && PlyType( astrWords[ 3 ], oProperty.oType );
                oProperty.strName = astrWords[ 4 ];
            }
            else if ( astrWords.size() >= 3 )
            {
                bTyped = PlyType( astrWords[ 1 ], oProperty.oType );
                oProperty.strName = astrWords[ 2 ];
            }
            else
                bTyped = FALSE;
            if ( ! bTyped )
            {
                strError = "is a PLY file with a property Ray can't read: \"" + strLine + "\"";
                return FALSE;
            }
            aoElements.back().aoProperties.push_back( oProperty );
        }
    }
    if ( nFormat < 0 )
    {
        strError = "is a PLY file with no format line";
        return FALSE;
    }

    size_t nBody = strData.find( '\n', nEnd );

    nBody = ( nBody == std::string::npos ) ? strData.size() : nBody + 1;

    std::shared_ptr<RaySubdivision::SCage> pCage = bCage ? std::make_shared<RaySubdivision::SCage>() : std::shared_ptr<RaySubdivision::SCage>();
    CPlyReader          oReader( strData, nBody, nFormat );
    uint64_t            nVertices = 0;
    std::vector<double> adValues;

    for ( const SPlyElement &oElement : aoElements )
    {
        BOOL    bVertex = ( oElement.strName == "vertex" );
        BOOL    bFace = ( oElement.strName == "face" );
            // x, y, z, the normal, and texture coordinates under any of
            // their usual names (u v, s t, texture_u texture_v).
        int     anAt[ 8 ] = { -1, -1, -1, -1, -1, -1, -1, -1 };
        static const char *const astrAxes[ 14 ] = { "x", "y", "z", "nx", "ny", "nz", "u", "v",
                                                    "s", "t", "texture_u", "texture_v", "texture_s", "texture_t" };
        static const int anSlot[ 14 ] = { 0, 1, 2, 3, 4, 5, 6, 7, 6, 7, 6, 7, 6, 7 };

        for ( size_t nProperty = 0; nProperty < oElement.aoProperties.size(); nProperty++ )
        {
            for ( int nAxis = 0; nAxis < 14; nAxis++ )
            {
                if ( ! oElement.aoProperties[ nProperty ].bList && oElement.aoProperties[ nProperty ].strName == astrAxes[ nAxis ] )
                    anAt[ anSlot[ nAxis ] ] = (int)nProperty;
            }
        }
        if ( bVertex && ( anAt[ 0 ] < 0 || anAt[ 1 ] < 0 || anAt[ 2 ] < 0 ) )
        {
            strError = "is a PLY file whose vertices have no x, y and z";
            return FALSE;
        }

        BOOL    bNormals = bVertex && anAt[ 3 ] >= 0 && anAt[ 4 ] >= 0 && anAt[ 5 ] >= 0;
        BOOL    bUVs = bVertex && anAt[ 6 ] >= 0 && anAt[ 7 ] >= 0;

        if ( bVertex )
        {
            if ( oElement.nCount > 200000000ULL )
            {
                strError = "is a PLY file with too many vertices";
                return FALSE;
            }
            nVertices = oElement.nCount;
            oModel.aoVertices.reserve( (size_t)nVertices );
            if ( bNormals )
                oModel.aoNormals.reserve( (size_t)nVertices );
            if ( bUVs )
                oModel.anUVs.reserve( 2 * (size_t)nVertices );
        }
        adValues.resize( oElement.aoProperties.size() );
        for ( uint64_t nItem = 0; nItem < oElement.nCount; nItem++ )
        {
            for ( size_t nProperty = 0; nProperty < oElement.aoProperties.size(); nProperty++ )
            {
                const SPlyProperty &oProperty = oElement.aoProperties[ nProperty ];

                if ( ! oProperty.bList )
                {
                    if ( ! oReader.Number( oProperty.oType, adValues[ nProperty ] ) )
                    {
                        strError = "is a PLY file that ends inside its " + oElement.strName + " list";
                        return FALSE;
                    }
                    continue;
                }

                double  dCount;

                if ( ! oReader.Number( oProperty.oCount, dCount ) || dCount < 0.0 || dCount > 1e6 )
                {
                    strError = "is a PLY file with a bad list in its " + oElement.strName + " list";
                    return FALSE;
                }

                int                 nCount = (int)dCount;
                std::vector<int>    anCorners;

                for ( int nCorner = 0; nCorner < nCount; nCorner++ )
                {
                    double dIndex;

                    if ( ! oReader.Number( oProperty.oType, dIndex ) )
                    {
                        strError = "is a PLY file that ends inside its " + oElement.strName + " list";
                        return FALSE;
                    }
                    anCorners.push_back( (int)dIndex );
                }
                if ( ! bFace || ( oProperty.strName != "vertex_indices" && oProperty.strName != "vertex_index" ) )
                    continue;
                for ( int nCorner : anCorners )
                {
                    if ( nCorner < 0 || (uint64_t)nCorner >= nVertices )
                    {
                        strError = "is a PLY file with a face naming a vertex it doesn't have";
                        return FALSE;
                    }
                }
                if ( bCage && nCount > 2 )
                    RaySubdivision::AddFan( *pCage, oModel.anFaces.size() / 3, (size_t)nCount );
                    // A polygon, fanned into triangles from its first corner.
                for ( int nCorner = 2; nCorner < nCount; nCorner++ )
                {
                    oModel.anFaces.push_back( anCorners[ 0 ] );
                    oModel.anFaces.push_back( anCorners[ (size_t)nCorner - 1 ] );
                    oModel.anFaces.push_back( anCorners[ (size_t)nCorner ] );
                }
            }
            if ( bVertex )
            {
                oModel.aoVertices.push_back( CVector( adValues[ (size_t)anAt[ 0 ] ], adValues[ (size_t)anAt[ 1 ] ], adValues[ (size_t)anAt[ 2 ] ] ) );
                if ( bNormals )
                {
                    CVector oNormal( adValues[ (size_t)anAt[ 3 ] ], adValues[ (size_t)anAt[ 4 ] ], adValues[ (size_t)anAt[ 5 ] ] );

                    oModel.aoNormals.push_back( oNormal );
                }
                if ( bUVs )
                {
                    oModel.anUVs.push_back( adValues[ (size_t)anAt[ 6 ] ] );
                    oModel.anUVs.push_back( adValues[ (size_t)anAt[ 7 ] ] );
                }
            }
        }
    }
    if ( oModel.anFaces.empty() )
    {
        strError = "has no faces";
        return FALSE;
    }
    if ( bCage )
    {
            // Its vertices' coordinates are its points', so a seam has two
            // points at one place.
        pCage->anPoint = RaySubdivision::JoinPlaces( oModel.aoVertices );
        oModel.pCage = pCage;
    }
    return TRUE;
}

void MakeCage( SModel &oModel, BOOL bJoin )
{
    if ( oModel.pCage )
        return;

    std::shared_ptr<RaySubdivision::SCage>  pCage = std::make_shared<RaySubdivision::SCage>();
    std::vector<uint64_t>                   anApart;
    auto                                    Mix = []( uint64_t &nHash, double dValue )
    {
        uint64_t nBits;

        dValue += 0.0;      // -0 is 0
        memcpy( &nBits, &dValue, sizeof( nBits ) );
        nHash = ( nHash ^ nBits ) * 0x9E3779B97F4A7C15ULL;
        nHash ^= nHash >> 31;
    };

        // Vertices at one place that something moves apart (lips that meet)
        // are two points.
    if ( oModel.pRig )
        oModel.pRig->MixMovers( anApart, Mix );
    pCage->anPoint = RaySubdivision::JoinPlaces( oModel.aoVertices, anApart );

    if ( bJoin )
    {
            // A vertex with the same coordinates and normal as another at
            // its place is the same as it.
        std::vector<uint64_t>   anLooks( oModel.aoVertices.size(), 0 );
        std::vector<int>        anFaces( oModel.anFaces ), anKind( oModel.anFaces.size() / 3, 0 );

        for ( size_t nVertex = 0; nVertex < anLooks.size(); nVertex++ )
        {
            Mix( anLooks[ nVertex ], (double)pCage->anPoint[ nVertex ] );
            if ( ! oModel.anUVs.empty() )
            {
                Mix( anLooks[ nVertex ], oModel.anUVs[ nVertex * 2 ] );
                Mix( anLooks[ nVertex ], oModel.anUVs[ nVertex * 2 + 1 ] );
            }
            if ( ! oModel.aoNormals.empty() )
            {
                Mix( anLooks[ nVertex ], oModel.aoNormals[ nVertex ].GetX() );
                Mix( anLooks[ nVertex ], oModel.aoNormals[ nVertex ].GetY() );
                Mix( anLooks[ nVertex ], oModel.aoNormals[ nVertex ].GetZ() );
            }
        }

        std::vector<int> anSame = RaySubdivision::JoinPlaces( oModel.aoVertices, anLooks );

        for ( int &nVertex : anFaces )
            nVertex = anSame[ (size_t)nVertex ];
        for ( size_t nFace = 0; nFace < anKind.size(); nFace++ )
            anKind[ nFace ] = ( ( oModel.anFacePart.empty() ? 0 : oModel.anFacePart[ nFace ] ) * 4096 ) +
                              ( oModel.anFaceImage.empty() ? 0 : oModel.anFaceImage[ nFace ] );
        RaySubdivision::JoinTriangles( oModel.aoVertices, anFaces, anKind, pCage->anCounts, pCage->anFrom );
    }
    else
        RaySubdivision::EachTriangle( oModel.anFaces.size() / 3, pCage->anCounts, pCage->anFrom );
    oModel.pCage = pCage;
}

}

namespace ModelFile
{

BOOL Read( const std::string &strData, const std::string &strName, SModel &oModel, std::string &strError, BOOL bCage )
{
    std::string strLower = Lower( strName );

    if ( IsGltf( strData, strName ) )
        return ReadGltf( strData, NULL, "", "", oModel, strError );
    if ( IsBlend( strData, strName ) )
        return ReadBlend( strData, "", oModel, strError, bCage );

    if ( EndsWith( strLower, ".stl" ) )
        return ReadStl( strData, oModel, strError );
    if ( EndsWith( strLower, ".obj" ) )
        return ReadObj( strData, oModel, strError, bCage );
    if ( EndsWith( strLower, ".ply" ) || strData.compare( 0, 4, "ply\n" ) == 0 || strData.compare( 0, 5, "ply\r\n" ) == 0 )
        return ReadPly( strData, oModel, strError, bCage );

        // Otherwise by the contents: a binary STL's size, an ASCII STL's
        // "solid", or else OBJ.
    if ( strData.size() >= 84 &&
         84 + ( (uint64_t)Little32( (const unsigned char *)strData.data() + 80 ) * 50 ) == (uint64_t)strData.size() )
        return ReadStl( strData, oModel, strError );

    size_t nStart = 0;

    while ( nStart < strData.size() && isspace( (unsigned char)strData[ nStart ] ) )
        nStart++;
    if ( Lower( strData.substr( nStart, 5 ) ) == "solid" )
        return ReadStl( strData, oModel, strError );
    return ReadObj( strData, oModel, strError, bCage );
}

}
