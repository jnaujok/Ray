/*************************************************************************
*   Rig                                                                  *
*                                                                        *
*   Bends a glTF character into a pose. See Rig.h.                       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Rig.h"
#include "Parallel.h"

#include <math.h>
#include <algorithm>

namespace ModelFile
{

void SRig::MixMovers( std::vector<uint64_t> &anOut, const std::function<void ( uint64_t &, double )> &fnMix ) const
{
    anOut.assign( nVertices, 0 );
    for ( const SPiece &oPiece : aoPieces )
    {
        std::vector< std::pair<int, double> > aoHolds;

        for ( size_t nPoint = 0; nPoint < oPiece.nCount && oPiece.nFirst + nPoint < nVertices; nPoint++ )
        {
            uint64_t &nOut = anOut[ oPiece.nFirst + nPoint ];

            if ( oPiece.nSkin < 0 )
            {
                fnMix( nOut, (double)oPiece.nNode );
                continue;
            }
            aoHolds.clear();
            for ( size_t nHold = nPoint * (size_t)oPiece.nJoints; nHold < ( nPoint + 1 ) * (size_t)oPiece.nJoints; nHold++ )
            {
                if ( oPiece.adWeights[ nHold ] > 0.0 )
                    aoHolds.push_back( std::make_pair( aoSkins[ (size_t)oPiece.nSkin ].anJoints[ (size_t)oPiece.anJoints[ nHold ] ], oPiece.adWeights[ nHold ] ) );
            }
            std::sort( aoHolds.begin(), aoHolds.end() );
            for ( const std::pair<int, double> &oHold : aoHolds )
            {
                fnMix( nOut, (double)oHold.first );
                fnMix( nOut, (double)(float)oHold.second );
            }
        }
        for ( size_t nMorph = 0; nMorph < oPiece.aoMorphs.size(); nMorph++ )
        {
            const SMorph &oMorph = oPiece.aoMorphs[ nMorph ];

            for ( size_t nAt = 0; nAt < oMorph.anPoints.size(); nAt++ )
            {
                size_t        nVertex = oPiece.nFirst + oMorph.anPoints[ nAt ];
                const double *pdMove = &oMorph.adMoves[ nAt * 6 ];

                if ( nVertex >= nVertices || ( pdMove[ 0 ] == 0.0 && pdMove[ 1 ] == 0.0 && pdMove[ 2 ] == 0.0 ) )
                    continue;
                fnMix( anOut[ nVertex ], (double)nMorph );
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    fnMix( anOut[ nVertex ], pdMove[ nAxis ] );
            }
        }
    }
}

SMatrix SMatrix::Identity( void )
{
    SMatrix oMatrix;

    for ( int nIndex = 0; nIndex < 16; nIndex++ )
        oMatrix.ad[ nIndex ] = ( nIndex % 5 == 0 ) ? 1.0 : 0.0;
    return oMatrix;
}

SMatrix SMatrix::FromParts( const double adT[ 3 ], const double adR[ 4 ], const double adS[ 3 ] )
{
    SMatrix oMatrix = Identity();
    double  x = adR[ 0 ], y = adR[ 1 ], z = adR[ 2 ], w = adR[ 3 ];
    double  adRot[ 9 ] = { 1 - 2 * ( y * y + z * z ), 2 * ( x * y + z * w ), 2 * ( x * z - y * w ),
                           2 * ( x * y - z * w ), 1 - 2 * ( x * x + z * z ), 2 * ( y * z + x * w ),
                           2 * ( x * z + y * w ), 2 * ( y * z - x * w ), 1 - 2 * ( x * x + y * y ) };

    for ( int nColumn = 0; nColumn < 3; nColumn++ )
        for ( int nRow = 0; nRow < 3; nRow++ )
            oMatrix.ad[ nRow + 4 * nColumn ] = adRot[ nRow + 3 * nColumn ] * adS[ nColumn ];
    oMatrix.ad[ 12 ] = adT[ 0 ];
    oMatrix.ad[ 13 ] = adT[ 1 ];
    oMatrix.ad[ 14 ] = adT[ 2 ];
    return oMatrix;
}

SMatrix SMatrix::operator *( const SMatrix &oOther ) const
{
    SMatrix oOut;

    for ( int nColumn = 0; nColumn < 4; nColumn++ )
    {
        for ( int nRow = 0; nRow < 4; nRow++ )
        {
            double dSum = 0.0;

            for ( int nK = 0; nK < 4; nK++ )
                dSum += ad[ nRow + 4 * nK ] * oOther.ad[ nK + 4 * nColumn ];
            oOut.ad[ nRow + 4 * nColumn ] = dSum;
        }
    }
    return oOut;
}

void SMatrix::Normals( double adInverse[ 9 ] ) const
{
    const double *m = ad;
    double a = m[ 0 ], b = m[ 4 ], c = m[ 8 ], d = m[ 1 ], e = m[ 5 ], f = m[ 9 ], g = m[ 2 ], h = m[ 6 ], i = m[ 10 ];
    double dDet = a * ( e * i - f * h ) - b * ( d * i - f * g ) + c * ( d * h - e * g );

    if ( dDet == 0.0 )
        dDet = 1.0;
    adInverse[ 0 ] = ( e * i - f * h ) / dDet; adInverse[ 1 ] = ( f * g - d * i ) / dDet; adInverse[ 2 ] = ( d * h - e * g ) / dDet;
    adInverse[ 3 ] = ( c * h - b * i ) / dDet; adInverse[ 4 ] = ( a * i - c * g ) / dDet; adInverse[ 5 ] = ( b * g - a * h ) / dDet;
    adInverse[ 6 ] = ( b * f - c * e ) / dDet; adInverse[ 7 ] = ( c * d - a * f ) / dDet; adInverse[ 8 ] = ( a * e - b * d ) / dDet;
}

BOOL SMatrix::Inverse( SMatrix &oInverse ) const
{
    const double *m = ad;
    double dDet = m[ 0 ] * ( m[ 5 ] * m[ 10 ] - m[ 9 ] * m[ 6 ] ) - m[ 4 ] * ( m[ 1 ] * m[ 10 ] - m[ 9 ] * m[ 2 ] ) +
                  m[ 8 ] * ( m[ 1 ] * m[ 6 ] - m[ 5 ] * m[ 2 ] );
    double adTurn[ 9 ];

    if ( dDet == 0.0 )
        return FALSE;
        // The 3x3 part's inverse is the transpose of its transpose's.
    Normals( adTurn );
    oInverse = Identity();
    for ( int nRow = 0; nRow < 3; nRow++ )
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
            oInverse.ad[ nRow + 4 * nColumn ] = adTurn[ nColumn * 3 + nRow ];
    for ( int nRow = 0; nRow < 3; nRow++ )
        oInverse.ad[ 12 + nRow ] = -( oInverse.ad[ nRow ] * m[ 12 ] + oInverse.ad[ nRow + 4 ] * m[ 13 ] + oInverse.ad[ nRow + 8 ] * m[ 14 ] );
    return TRUE;
}

namespace
{
    void NormalizeTurn( double *pdTurn )
    {
        double dLength = sqrt( pdTurn[ 0 ] * pdTurn[ 0 ] + pdTurn[ 1 ] * pdTurn[ 1 ] + pdTurn[ 2 ] * pdTurn[ 2 ] + pdTurn[ 3 ] * pdTurn[ 3 ] );

        for ( int nPart = 0; nPart < 4; nPart++ )
            pdTurn[ nPart ] = ( dLength > 0.0 ) ? pdTurn[ nPart ] / dLength : ( nPart == 3 ) ? 1.0 : 0.0;
    }

        // The turn a share t of the way from one to the other, the short way
        // round. pdOut may be pdA.
    void Slerp( const double *pdA, const double *pdB, double t, double *pdOut )
    {
        double adA[ 4 ] = { pdA[ 0 ], pdA[ 1 ], pdA[ 2 ], pdA[ 3 ] };
        double adB[ 4 ] = { pdB[ 0 ], pdB[ 1 ], pdB[ 2 ], pdB[ 3 ] };

        NormalizeTurn( adA );
        NormalizeTurn( adB );

        double dDot = adA[ 0 ] * adB[ 0 ] + adA[ 1 ] * adB[ 1 ] + adA[ 2 ] * adB[ 2 ] + adA[ 3 ] * adB[ 3 ];
        double dSign = ( dDot < 0.0 ) ? -1.0 : 1.0;
        double dA = 1.0 - t, dB = t;

        dDot = fabs( dDot );
        if ( dDot < 0.9999995 )
        {
            double dAngle = acos( dDot ), dSine = sin( dAngle );

            dA = sin( ( 1.0 - t ) * dAngle ) / dSine;
            dB = sin( t * dAngle ) / dSine;
        }
        for ( int nPart = 0; nPart < 4; nPart++ )
            pdOut[ nPart ] = dA * adA[ nPart ] + dSign * dB * adB[ nPart ];
    }
}

void SRig::SChannel::At( double dTime, double *pdOut ) const
{
    size_t nKeysCount = adTimes.size();
    size_t nWidth = (size_t)Width();
    size_t nStride = ( nKeys == KEYS_CUBIC ) ? nWidth * 3 : nWidth;
    size_t nMiddle = ( nKeys == KEYS_CUBIC ) ? nWidth : 0;
        // The first key after the time.
    size_t nAfter = (size_t)( std::upper_bound( adTimes.begin(), adTimes.end(), dTime ) - adTimes.begin() );

    if ( nAfter == 0 || nAfter == nKeysCount || nKeys == KEYS_STEP )
    {
        size_t nKey = ( nAfter == 0 ) ? 0 : nAfter - 1;

        for ( size_t nPart = 0; nPart < nWidth; nPart++ )
            pdOut[ nPart ] = adValues[ nKey * nStride + nMiddle + nPart ];
    }
    else
    {
        double        dGap = adTimes[ nAfter ] - adTimes[ nAfter - 1 ];
        double        t = ( dTime - adTimes[ nAfter - 1 ] ) / dGap;
        const double *pdA = &adValues[ ( nAfter - 1 ) * nStride + nMiddle ];
        const double *pdB = &adValues[ nAfter * nStride + nMiddle ];

        if ( nKeys == KEYS_CUBIC )
        {
            const double *pdOutTangent = pdA + nWidth;
            const double *pdInTangent = pdB - nWidth;
            double        t2 = t * t, t3 = t2 * t;

            for ( size_t nPart = 0; nPart < nWidth; nPart++ )
                pdOut[ nPart ] = ( 2.0 * t3 - 3.0 * t2 + 1.0 ) * pdA[ nPart ] + dGap * ( t3 - 2.0 * t2 + t ) * pdOutTangent[ nPart ] +
                                 ( 3.0 * t2 - 2.0 * t3 ) * pdB[ nPart ] + dGap * ( t3 - t2 ) * pdInTangent[ nPart ];
        }
        else if ( nPath == PATH_ROTATION )
        {
            Slerp( pdA, pdB, t, pdOut );
        }
        else
        {
            for ( size_t nPart = 0; nPart < nWidth; nPart++ )
                pdOut[ nPart ] = pdA[ nPart ] + t * ( pdB[ nPart ] - pdA[ nPart ] );
        }
    }
    if ( nPath == PATH_ROTATION )
        NormalizeTurn( pdOut );
}

int SRig::FindClip( const std::string &strName ) const
{
    for ( size_t nClip = 0; nClip < aoClips.size(); nClip++ )
    {
        if ( aoClips[ nClip ].strName == strName )
            return (int)nClip;
    }
    return -1;
}

std::string SRig::ClipNames( void ) const
{
    std::string strNames;

    for ( size_t nClip = 0; nClip < aoClips.size(); nClip++ )
        strNames += ( nClip ? ", " : "" ) + ( aoClips[ nClip ].strName.empty() ? std::to_string( nClip ) : "\"" + aoClips[ nClip ].strName + "\"" );
    return strNames;
}

std::string SRig::MorphNames( void ) const
{
    std::string              strNames;
    std::vector<std::string> astrSeen;

    for ( const SNode &oNode : aoNodes )
    {
        for ( size_t nMorph = 0; nMorph < oNode.astrMorphs.size(); nMorph++ )
        {
            std::string strName = oNode.astrMorphs[ nMorph ].empty() ? std::to_string( nMorph ) : "\"" + oNode.astrMorphs[ nMorph ] + "\"";

            if ( std::find( astrSeen.begin(), astrSeen.end(), strName ) != astrSeen.end() )
                continue;
            astrSeen.push_back( strName );
            strNames += ( astrSeen.size() > 1 ? ", " : "" ) + strName;
        }
    }
    return strNames;
}

BOOL SRig::CheckWeights( const std::vector<SWeight> &aoWeights, std::string &strError ) const
{
    for ( const SWeight &oWeight : aoWeights )
    {
        BOOL bFound = FALSE;

        for ( const SNode &oNode : aoNodes )
        {
            if ( oWeight.nTarget >= 0 ? oWeight.nTarget < (int)oNode.astrMorphs.size() :
                 std::find( oNode.astrMorphs.begin(), oNode.astrMorphs.end(), oWeight.strName ) != oNode.astrMorphs.end() )
                bFound = TRUE;
        }
        if ( bFound )
            continue;

        std::string strNames = MorphNames();

        strError = "has no morph target " + ( oWeight.nTarget >= 0 ? std::to_string( oWeight.nTarget ) : "\"" + oWeight.strName + "\"" ) +
                   ( strNames.empty() ? "; it has none" : "; it has " + strNames );
        return FALSE;
    }
    return TRUE;
}

BOOL SRig::PoseNodes( int nClip, double dTime, std::vector<SNode> &aoPosed, std::string &strError ) const
{
    aoPosed = aoNodes;
    if ( nClip >= (int)aoClips.size() )
    {
        strError = "has no animation " + std::to_string( nClip );
        return FALSE;
    }
    if ( nClip >= 0 )
    {
        for ( const SChannel &oChannel : aoClips[ (size_t)nClip ].aoChannels )
        {
            SNode &oNode = aoPosed[ (size_t)oChannel.nNode ];

            if ( oChannel.nPath == PATH_MORPHS )
                oChannel.At( dTime, oNode.adMorphs.data() );
            else
                oChannel.At( dTime, ( oChannel.nPath == PATH_TRANSLATION ) ? oNode.adT : ( oChannel.nPath == PATH_ROTATION ) ? oNode.adR : oNode.adS );
        }
    }
    return TRUE;
}

BOOL SRig::Bend( int nClip, double dTime, std::vector<CVector> &aoVertices, std::vector<CVector> &aoNormals, std::string &strError,
                 const std::vector<SWeight> *paoWeights ) const
{
    std::vector<SMix> aoMix( 1 );

    aoMix[ 0 ].nClip = nClip;
    aoMix[ 0 ].dTime = dTime;
    return Bend( aoMix, aoVertices, aoNormals, strError, paoWeights );
}

BOOL SRig::Bend( const std::vector<SMix> &aoMix, std::vector<CVector> &aoVertices, std::vector<CVector> &aoNormals, std::string &strError,
                 const std::vector<SWeight> *paoWeights ) const
{
    std::vector<SNode> aoPosed( aoNodes );
    std::vector<SNode> aoNext;

    for ( size_t nMix = 0; nMix < aoMix.size(); nMix++ )
    {
        double t = aoMix[ nMix ].dWeight;

        if ( ! PoseNodes( aoMix[ nMix ].nClip, aoMix[ nMix ].dTime, ( nMix == 0 ) ? aoPosed : aoNext, strError ) )
            return FALSE;
        if ( nMix == 0 )
            continue;
        if ( t >= 1.0 )
        {
            aoPosed.swap( aoNext );
            continue;
        }
        for ( size_t nNode = 0; nNode < aoPosed.size(); nNode++ )
        {
            SNode       &oNode = aoPosed[ nNode ];
            const SNode &oTo = aoNext[ nNode ];

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                oNode.adT[ nAxis ] += t * ( oTo.adT[ nAxis ] - oNode.adT[ nAxis ] );
                oNode.adS[ nAxis ] += t * ( oTo.adS[ nAxis ] - oNode.adS[ nAxis ] );
            }
                // One that neither clip turns stays exactly as it is.
            if ( ! std::equal( oNode.adR, oNode.adR + 4, oTo.adR ) )
            {
                Slerp( oNode.adR, oTo.adR, t, oNode.adR );
                NormalizeTurn( oNode.adR );
            }
            for ( size_t nMorph = 0; nMorph < oNode.adMorphs.size(); nMorph++ )
                oNode.adMorphs[ nMorph ] += t * ( oTo.adMorphs[ nMorph ] - oNode.adMorphs[ nMorph ] );
        }
    }

    if ( paoWeights )
    {
        for ( const SWeight &oWeight : *paoWeights )
        {
            for ( SNode &oNode : aoPosed )
            {
                for ( size_t nMorph = 0; nMorph < oNode.adMorphs.size(); nMorph++ )
                {
                    if ( oWeight.nTarget >= 0 ? (size_t)oWeight.nTarget == nMorph : oWeight.strName == oNode.astrMorphs[ nMorph ] )
                        oNode.adMorphs[ nMorph ] = oWeight.dWeight;
                }
            }
        }
    }

        // Where every node is in the file's scene: its parents' first.
    std::vector<SMatrix>       aoWorld( aoNodes.size() );
    std::vector<unsigned char> abDone( aoNodes.size(), 0 );
    std::vector<size_t>        anChain;

    for ( size_t nNode = 0; nNode < aoNodes.size(); nNode++ )
    {
        anChain.clear();
        for ( int nAt = (int)nNode; nAt >= 0 && ! abDone[ (size_t)nAt ]; nAt = aoPosed[ (size_t)nAt ].nParent )
        {
            if ( anChain.size() > aoNodes.size() )
            {
                strError = "has nodes that loop";
                return FALSE;
            }
            anChain.push_back( (size_t)nAt );
        }
        while ( ! anChain.empty() )
        {
            size_t       nAt = anChain.back();
            const SNode &oNode = aoPosed[ nAt ];
            SMatrix      oOwn = oNode.bMatrix ? oNode.oMatrix : SMatrix::FromParts( oNode.adT, oNode.adR, oNode.adS );

            aoWorld[ nAt ] = ( oNode.nParent >= 0 ) ? aoWorld[ (size_t)oNode.nParent ] * oOwn : oOwn;
            abDone[ nAt ] = 1;
            anChain.pop_back();
        }
    }

    SMatrix oFrame = SMatrix::Identity();

    if ( nFrame >= 0 && ! aoWorld[ (size_t)nFrame ].Inverse( oFrame ) )
    {
        strError = "has a node scaled to nothing in this pose, so it has no frame of its own";
        return FALSE;
    }

    aoVertices.assign( nVertices, CVector( 0.0, 0.0, 0.0 ) );
    aoNormals.assign( nVertices, CVector( 0.0, 1.0, 0.0 ) );
    for ( const SPiece &oPiece : aoPieces )
    {
            // The points and normals its morph targets make, before its
            // joints move them.
        const std::vector<double> &adMorphs = aoPosed[ (size_t)oPiece.nNode ].adMorphs;
        std::vector<double>        adMorphed, adMorphedNormals;

        for ( size_t nMorph = 0; nMorph < adMorphs.size(); nMorph++ )
        {
            double dWeight = adMorphs[ nMorph ];

            if ( dWeight == 0.0 )
                continue;
            if ( oPiece.bLostMorphs )
            {
                strError = "has morph targets on a Draco-compressed mesh, which a pose can't use";
                return FALSE;
            }
            if ( nMorph >= oPiece.aoMorphs.size() )
                continue;
            if ( adMorphed.empty() )
            {
                adMorphed = oPiece.adPoints;
                adMorphedNormals = oPiece.adNormals;
            }

            const SMorph &oMorph = oPiece.aoMorphs[ nMorph ];

            for ( size_t nMoved = 0; nMoved < oMorph.anPoints.size(); nMoved++ )
            {
                size_t nPoint = (size_t)oMorph.anPoints[ nMoved ] * 3;

                for ( size_t nAxis = 0; nAxis < 3; nAxis++ )
                {
                    adMorphed[ nPoint + nAxis ] += dWeight * oMorph.adMoves[ nMoved * 6 + nAxis ];
                    if ( oPiece.bNormals )
                        adMorphedNormals[ nPoint + nAxis ] += dWeight * oMorph.adMoves[ nMoved * 6 + 3 + nAxis ];
                }
            }
        }

        const std::vector<double> &adPoints = adMorphed.empty() ? oPiece.adPoints : adMorphed;
        const std::vector<double> &adNormals = adMorphed.empty() ? oPiece.adNormals : adMorphedNormals;

            // What each joint does to a vertex (or the one node does).
        std::vector<SMatrix> aoJoints;

        if ( oPiece.nSkin >= 0 )
        {
            const SSkin &oSkin = aoSkins[ (size_t)oPiece.nSkin ];

            for ( size_t nJoint = 0; nJoint < oSkin.anJoints.size(); nJoint++ )
                aoJoints.push_back( oFrame * aoWorld[ (size_t)oSkin.anJoints[ nJoint ] ] * oSkin.aoInverseBind[ nJoint ] );
        }
        else
            aoJoints.push_back( oFrame * aoWorld[ (size_t)oPiece.nNode ] );

        const size_t nRun = 4096;

        RayParallel::For( (int)( ( oPiece.nCount + nRun - 1 ) / nRun ), [ & ]( int nJob )
        {
            for ( size_t nPoint = (size_t)nJob * nRun; nPoint < (std::min)( oPiece.nCount, ( (size_t)nJob + 1 ) * nRun ); nPoint++ )
            {
                SMatrix oBlend = aoJoints[ 0 ];

                if ( oPiece.nSkin >= 0 )
                {
                    for ( int nAt = 0; nAt < 16; nAt++ )
                        oBlend.ad[ nAt ] = 0.0;
                    for ( size_t nHold = nPoint * (size_t)oPiece.nJoints; nHold < ( nPoint + 1 ) * (size_t)oPiece.nJoints; nHold++ )
                    {
                        double dWeight = oPiece.adWeights[ nHold ];

                        if ( dWeight == 0.0 )
                            continue;

                        const SMatrix &oJoint = aoJoints[ (size_t)oPiece.anJoints[ nHold ] ];

                        for ( int nAt = 0; nAt < 16; nAt++ )
                            oBlend.ad[ nAt ] += dWeight * oJoint.ad[ nAt ];
                    }
                }

                const double *m = oBlend.ad;
                double        x = adPoints[ nPoint * 3 ], y = adPoints[ nPoint * 3 + 1 ], z = adPoints[ nPoint * 3 + 2 ];

                aoVertices[ oPiece.nFirst + nPoint ].Set( m[ 0 ] * x + m[ 4 ] * y + m[ 8 ] * z + m[ 12 ],
                                                          m[ 1 ] * x + m[ 5 ] * y + m[ 9 ] * z + m[ 13 ],
                                                          -( m[ 2 ] * x + m[ 6 ] * y + m[ 10 ] * z + m[ 14 ] ) );
                if ( ! oPiece.bNormals )
                    continue;

                double adTurn[ 9 ];
                double nx = adNormals[ nPoint * 3 ], ny = adNormals[ nPoint * 3 + 1 ], nz = adNormals[ nPoint * 3 + 2 ];

                oBlend.Normals( adTurn );

                double ox = adTurn[ 0 ] * nx + adTurn[ 1 ] * ny + adTurn[ 2 ] * nz;
                double oy = adTurn[ 3 ] * nx + adTurn[ 4 ] * ny + adTurn[ 5 ] * nz;
                double oz = adTurn[ 6 ] * nx + adTurn[ 7 ] * ny + adTurn[ 8 ] * nz;
                double dLength = sqrt( ox * ox + oy * oy + oz * oz );

                if ( dLength > 0.0 )
                    aoNormals[ oPiece.nFirst + nPoint ].Set( ox / dLength, oy / dLength, -( oz / dLength ) );
            }
        } );
    }
    return TRUE;
}

}
