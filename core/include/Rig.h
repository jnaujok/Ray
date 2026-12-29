/*************************************************************************
*   Rig                                                                  *
*                                                                        *
*   What bends a glTF character (2.0.0): its nodes, the skins that hang  *
*   its vertices on some of them (the joints), and its animations, kept  *
*   with a model that a mesh gives a "pose". Bend works out where every  *
*   vertex is at a time in one of the animations.                        *
*                                                                        *
*   As glTF says, a skinned vertex goes where its joints take it, each   *
*   joint's transform after its inverse bind matrix, blended by the      *
*   vertex's weights; the transform of the node that holds the mesh is   *
*   left out. A mesh without a skin moves with its node. Keys are read   *
*   with step, linear (rotations the short way round the sphere) or      *
*   cubic spline interpolation, and held before the first and after the  *
*   last. A mesh's morph targets (2.0.1: a smile, an open mouth) move    *
*   its vertices first, each by its weight: the file's, an animation's   *
*   or the scene's own.                                                  *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __RIG_H__
#define __RIG_H__

#include "Globals.h"
#include "Vector.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ModelFile
{
        // A column-major 4x4 matrix, as glTF writes them.
    struct SMatrix
    {
        double ad[ 16 ];

        static SMatrix  Identity( void );
            // A move, a turn (a quaternion, x y z w) and a scale.
        static SMatrix  FromParts( const double adT[ 3 ], const double adR[ 4 ], const double adS[ 3 ] );

        SMatrix         operator *( const SMatrix &oOther ) const;
            // The inverse of a matrix that ends in 0 0 0 1; FALSE if it has none.
        BOOL            Inverse( SMatrix &oInverse ) const;
            // The inverse's transpose, row by row, for normals.
        void            Normals( double adInverse[ 9 ] ) const;
    };

    struct SRig
    {
        struct SNode
        {
            int                     nParent = -1;
            BOOL                    bMatrix = FALSE;    // placed by oMatrix, not the three parts
            SMatrix                 oMatrix = SMatrix::Identity();
            double                  adT[ 3 ] = { 0.0, 0.0, 0.0 };
            double                  adR[ 4 ] = { 0.0, 0.0, 0.0, 1.0 };
            double                  adS[ 3 ] = { 1.0, 1.0, 1.0 };
                // Its mesh's morph targets: how far each is on, and its name
                // ("" when the file doesn't say).
            std::vector<double>     adMorphs;
            std::vector<std::string> astrMorphs;
        };

        enum EPath { PATH_TRANSLATION = 0, PATH_ROTATION, PATH_SCALE, PATH_MORPHS };
        enum EKeys { KEYS_STEP = 0, KEYS_LINEAR, KEYS_CUBIC };

            // One node's move, turn or scale, or its mesh's morph weights,
            // through a clip.
        struct SChannel
        {
            int                     nNode = -1;
            int                     nPath = PATH_TRANSLATION;
            int                     nKeys = KEYS_LINEAR;
            std::vector<double>     adTimes;
            int                     nMorphs = 0;    // PATH_MORPHS: how many weights a key has
            std::vector<double>     adValues;   // 3, 4 or nMorphs a key; with KEYS_CUBIC, the tangent in, the value and the tangent out

            int                     Width( void ) const { return ( nPath == PATH_MORPHS ) ? nMorphs : ( nPath == PATH_ROTATION ) ? 4 : 3; }
            void                    At( double dTime, double *pdOut ) const;
        };

        struct SClip
        {
            std::string             strName;
            double                  dLength = 0.0;  // its last key's time
            std::vector<SChannel>   aoChannels;
        };

        struct SSkin
        {
            std::vector<int>        anJoints;       // nodes
            std::vector<SMatrix>    aoInverseBind;  // one a joint
        };

            // A morph target of a primitive: the vertices it moves, and how
            // far, all the way on.
        struct SMorph
        {
            std::vector<uint32_t>   anPoints;       // of the piece's
            std::vector<double>     adMoves;        // three of place, then three of normal, a vertex
        };

            // A weight the scene gives, instead of the file's: for the
            // targets with a name, or for target nTarget of every mesh.
        struct SWeight
        {
            std::string             strName;
            int                     nTarget = -1;
            double                  dWeight = 0.0;
        };

            // A run of the model's vertices, from one primitive.
        struct SPiece
        {
            int                     nNode = -1;     // the node that holds it
            int                     nSkin = -1;     // or -1: it moves with its node
            size_t                  nFirst = 0;     // its first vertex
            size_t                  nCount = 0;
            BOOL                    bNormals = FALSE;
            int                     nJoints = 0;    // how many joints a vertex has (4, 8...)
            std::vector<double>     adPoints;       // three a vertex, as the file gives them
            std::vector<double>     adNormals;      // likewise, or empty
            std::vector<int>        anJoints;       // nJoints a vertex, indices into the skin's
            std::vector<double>     adWeights;      // nJoints a vertex, adding up to 1
            std::vector<SMorph>     aoMorphs;
            BOOL                    bLostMorphs = FALSE;    // it has targets, but Draco compression put its points in another order
        };

        std::vector<SNode>          aoNodes;
        std::vector<SClip>          aoClips;
        std::vector<SSkin>          aoSkins;
        std::vector<SPiece>         aoPieces;
        size_t                      nVertices = 0;
        int                         nFrame = -1;    // the node whose own frame the model is in, or -1: the file's scene

            // Mixes what moves each vertex (its joints and weights, and its
            // morph targets' moves) into a number for each.
        void            MixMovers( std::vector<uint64_t> &anOut, const std::function<void ( uint64_t &, double )> &fnMix ) const;
            // The clip with a name, or -1.
        int             FindClip( const std::string &strName ) const;
            // The clips' names, for a message.
        std::string     ClipNames( void ) const;
            // The morph targets' names, likewise, and whether the scene's
            // weights are for targets there are.
        std::string     MorphNames( void ) const;
        BOOL            CheckWeights( const std::vector<SWeight> &aoWeights, std::string &strError ) const;
            // A clip at a time in it, and how far it has taken over from the
            // ones before it in a list (1: altogether).
        struct SMix
        {
            int                     nClip = -1;
            double                  dTime = 0.0;
            double                  dWeight = 1.0;

            bool                    operator ==( const SMix &oOther ) const
                                    { return nClip == oOther.nClip && dTime == oOther.dTime && dWeight == oOther.dWeight; }
        };

            // Every vertex, and its normal, at a time in a clip (-1: the
            // nodes as the file leaves them), in the model's coordinates
            // (z turned round from the file's). aoNormals is as long as
            // aoVertices, with up for vertices without one.
        BOOL            Bend( int nClip, double dTime, std::vector<CVector> &aoVertices, std::vector<CVector> &aoNormals,
                              std::string &strError, const std::vector<SWeight> *paoWeights = NULL ) const;
            // Likewise, with clips mixed: each node's move, turn and scale
            // go from what the clips before make them toward the next one's.
        BOOL            Bend( const std::vector<SMix> &aoMix, std::vector<CVector> &aoVertices, std::vector<CVector> &aoNormals,
                              std::string &strError, const std::vector<SWeight> *paoWeights = NULL ) const;

    protected:
        BOOL            PoseNodes( int nClip, double dTime, std::vector<SNode> &aoPosed, std::string &strError ) const;
    };
}

#endif // __RIG_H__
