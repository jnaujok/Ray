/*************************************************************************
*   TestScenes.h                                                         *
*                                                                        *
*   The small scenes, and the file reader, that format_test and          *
*   driver_test both use.                                                *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __TESTSCENES_H__
#define __TESTSCENES_H__

#include <stdio.h>
#include <string.h>
#include <string>

inline std::string ReadFile( const std::string &strFile )
{
    std::string strData;
    FILE       *pFile = fopen( strFile.c_str(), "rb" );
    char        achBuffer[ 8192 ];
    size_t      nRead;

    if ( pFile == NULL )
        return strData;
    while ( ( nRead = fread( achBuffer, 1, sizeof( achBuffer ), pFile ) ) > 0 )
        strData.append( achBuffer, nRead );
    fclose( pFile );
    return strData;
}

    // A scene with only what has no default: a camera.
static const char * const s_strMinimal =
    "{\n"
    "  \"format\": \"Ray scene\", \"version\": 3,\n"
    "  \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0] },\n"
    "  \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ],\n"
    "  \"lights\": [ { \"type\": \"point\", \"position\": [5, 5, -5], \"color\": [1, 1, 1] } ]\n"
    "}\n";

    // s_strMinimal with strFrom replaced by strTo.
inline std::string Minimal( const char *strFrom, const char *strTo )
{
    std::string strText = s_strMinimal;
    size_t      nAt = strText.find( strFrom );

    if ( nAt != std::string::npos )
        strText.replace( nAt, strlen( strFrom ), strTo );
    return strText;
}

    // A cube of six flat patches (degree 1), [-1, 1] on each axis, every
    // patch's normal (the u slope crossed with the v slope) outward.
inline std::string PatchCube( void )
{
    std::string strPatches;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        for ( int nSign = -1; nSign <= 1; nSign += 2 )
        {
            int nU = ( nSign > 0 ) ? ( nAxis + 1 ) % 3 : ( nAxis + 2 ) % 3;
            int nV = ( nSign > 0 ) ? ( nAxis + 2 ) % 3 : ( nAxis + 1 ) % 3;

            strPatches += strPatches.empty() ? "" : ", ";
            strPatches += "{ \"points\": [";
            for ( int t = 0; t <= 1; t++ )
            {
                for ( int u = 0; u <= 1; u++ )
                {
                    int an[ 3 ] = { 0, 0, 0 };

                    an[ nAxis ] = nSign;
                    an[ nU ] = ( 2 * u ) - 1;
                    an[ nV ] = ( 2 * t ) - 1;
                    strPatches += ( u + t > 0 ) ? ", " : "";
                    strPatches += "[" + std::to_string( an[ 0 ] ) + ", " + std::to_string( an[ 1 ] ) + ", " + std::to_string( an[ 2 ] ) + "]";
                }
            }
            strPatches += "] }";
        }
    }
    return "{ \"type\": \"bezier\", \"closed\": true, \"patches\": [ " + strPatches + " ] }";
}

    // An animated camera, ball and copy of a mesh, over eleven frames.
static const char * const s_strAnimated =
    "{\n"
    "  \"format\": \"Ray scene\", \"version\": 3,\n"
    "  \"settings\": { \"animation\": { \"start\": 0, \"end\": 10, \"fps\": 24 } },\n"
    "  \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0], \"interpolation\": \"linear\", \"keys\": [\n"
    "      { \"frame\": 0, \"position\": [0, 0, -10] }, { \"frame\": 10, \"position\": [0, 5, -10] } ] },\n"
    "  \"prototypes\": [ { \"type\": \"mesh\", \"name\": \"tri\", \"vertices\": [ [0, 0, 0], [1, 0, 0], [0, 1, 0] ], \"faces\": [ [0, 1, 2] ] } ],\n"
    "  \"objects\": [\n"
    "    { \"type\": \"animated\", \"interpolation\": \"linear\", \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ],\n"
    "      \"keys\": [ { \"frame\": 0, \"move\": [0, 0, 0] }, { \"frame\": 10, \"move\": [10, 0, 0], \"turn\": [0, 90, 0] } ] },\n"
    "    { \"type\": \"animated\", \"pivot\": [0, 0, 0], \"objects\": [ { \"type\": \"instance\", \"of\": \"tri\", \"position\": [2, 0, 0] } ],\n"
    "      \"keys\": [ { \"frame\": 0, \"turn\": [0, 0, 0] }, { \"frame\": 10, \"turn\": [0, 0, 90] } ] }\n"
    "  ],\n"
    "  \"lights\": [ { \"type\": \"point\", \"position\": [5, 5, -5], \"color\": [1, 1, 1] } ]\n"
    "}\n";

#endif // __TESTSCENES_H__
