/*************************************************************************
*   Subdivision                                                          *
*                                                                        *
*   Smooth surfaces from coarse ones: a cage of faces with any number of *
*   corners each, cut finer again and again by Catmull and Clark's rule  *
*   (1978), each time every face into one four-sided face a corner. What *
*   it tends to is smooth everywhere but at a few points, and the points *
*   given here are on that surface itself (the limit), with its own      *
*   normals, not those of the last cut's faces (Halstead, Kass and       *
*   DeRose, 1993).                                                       *
*                                                                        *
*   Edges can be kept sharp, or partly sharp (DeRose, Kass and Truong,   *
*   1998): an edge of sharpness 2.5 is cut as a sharp one twice, half as *
*   one the third time, and is smooth from there. SHARP and up is sharp  *
*   for ever, as are the edges of a hole or an open sheet.               *
*                                                                        *
*   Surface coordinates are smoothed with the surface, but go straight   *
*   along the seams where they part, so an image stays inside its        *
*   islands.                                                             *
*                                                                        *
*   What the points are numbered, and which faces they make, depends on  *
*   the cage's faces alone, not on where its points are: a character's   *
*   cage bent two ways gives two surfaces with the same faces.           *
*                                                                        *
*   Or each part of it is cut only as finely as it is seen (3.2): a plan *
*   says which faces are cut, worked out from everywhere a film's camera *
*   goes, so it is one surface from its first frame to its last. A face  *
*   next to one that is cut finer has the finer one's points in its own  *
*   edge, so nothing opens between them.                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SUBDIVISION_H__
#define __SUBDIVISION_H__

#include "Globals.h"
#include "Vector.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace RaySubdivision
{
        // An edge, or a point, this sharp is never smoothed.
    const FLT SHARP = 10.0;
        // How far a cage can be cut, and into how many triangles.
    const int MOST_LEVELS = 10;
    const double MOST_TRIANGLES = 100e6;
        // And where it is cut only as finely as it is seen.
    const int MOST_LEVELS_SEEN = 20;

    struct SCrease
    {
        int                 nA = 0;         // its ends, two of the mesh's vertices
        int                 nB = 0;
        FLT                 nSharpness = SHARP;
    };

        // How a mesh's triangles go together into a cage, and what is sharp.
    struct SCage
    {
            // Each face's number of corners, and where among the mesh's
            // triangles' corners (its faces, three numbers each) each of
            // them is. A face's first triangle is the one its first corner
            // is in, and has its color and part.
        std::vector<int>    anCounts;
        std::vector<int>    anFrom;
            // Vertices at one place (split where surface coordinates part,
            // say) are one point of the cage: each vertex's point, named by
            // one of its vertices.
        std::vector<int>    anPoint;
        std::vector<SCrease> aoCreases;
        std::vector< std::pair<int, FLT> > aoCorners;   // points kept sharp

        BOOL                Same( const SCage &oOther ) const;
    };

    struct SSettings
    {
        int                 nLevels = 2;            // how many times it is cut
        BOOL                bLinear = FALSE;        // cut, but not smoothed
        BOOL                bKeepCorners = FALSE;   // an open sheet's corners stay
        FLT                 nCreaseAngle = 0.0;     // >0: edges its faces meet at by more are sharp (degrees)
        FLT                 nSize = 0.0;            // >0: cut until its edges are this many pixels long, at most nLevels times

        BOOL                Same( const SSettings &oOther ) const
                            {
                                return ( nLevels == oOther.nLevels && bLinear == oOther.bLinear && bKeepCorners == oOther.bKeepCorners &&
                                         nCreaseAngle == oOther.nCreaseAngle && nSize == oOther.nSize ) ? TRUE : FALSE;
                            }
    };

        // Where a surface is seen from: the camera at some moment of the
        // film, in the mesh's own space.
    struct SEye
    {
        CVector             oAt;
        CVector             oForward;               // a unit vector
        FLT                 nView = PI;             // from there to the picture's corner, in radians
        FLT                 nPixel = 0.001;         // how wide a pixel is, a step away
    };

        // How finely a surface is seen.
    struct SDetail
    {
        std::vector<SEye>   aoEyes;
        FLT                 nSize = 1.0;            // how many pixels long an edge may be
        FLT                 nPixel = 0.0;           // >0: a pixel is this wide on all of it, whatever the eyes (a mesh that bends)
    };

        // Which faces are cut: a list for each level, first the cage's
        // faces, then the faces of those that were cut, in their order.
    struct SPlan
    {
        std::vector< std::vector<unsigned char> > aabCut;

        BOOL                Same( const SPlan &oOther ) const { return ( aabCut == oOther.aabCut ) ? TRUE : FALSE; }
        uint64_t            Key( void ) const;
    };

        // A mesh to be cut. The normals are only for a linear cut.
    struct SShape
    {
        const std::vector<CVector>     *paoVertices = NULL;
        const std::vector<int>         *panFaces = NULL;        // the triangles
        const std::vector<CVector>     *paoNormals = NULL;      // one a vertex, or NULL
        const std::vector<CVector>     *paoRest = NULL;         // where each vertex was before it was bent, or NULL
        const std::vector<FLT>         *panUVs = NULL;          // two a vertex, or NULL
        const std::vector<FLT>         *panImageUVs = NULL;     // six a triangle, or NULL
        BOOL                            bFlipped = FALSE;       // its triangles' second and third corners have changed places
    };

    struct SRefined
    {
        std::vector<CVector>            aoVertices;
        std::vector<CVector>            aoNormals;
        std::vector<CVector>            aoRest;         // with paoRest
        std::vector<FLT>                anUVs;          // with panUVs
        std::vector<int>                anFaces;
        std::vector<int>                anOldFace;      // the triangle of the mesh each face's color and part are from
        std::vector<FLT>                anImageUVs;     // with panImageUVs, six a face
        std::vector<int>                anPoint;        // each vertex's point: those at one place have the same
        int                             nPoints = 0;
    };

        /// How many triangles a cage is cut into.
    double      CountTriangles( const SCage &oCage, int nLevels );

    void        Refine( const SShape &oShape, const SCage &oCage, const SSettings &oSettings, SRefined &oRefined );

        /// Which faces of a cage to cut, at most nLevels times, so that no
        /// edge is longer than oDetail allows where it is. What a picture
        /// doesn't show is cut up to OFF_VIEW times as coarsely. FALSE if
        /// it would be more than MOST_TRIANGLES.
    const FLT OFF_VIEW = 8.0;
    BOOL        Plan( const SShape &oShape, const SCage &oCage, int nLevels, const SDetail &oDetail, SPlan &oPlan );

        /// The surface with only a plan's faces cut.
    void        Refine( const SShape &oShape, const SCage &oCage, const SSettings &oSettings, const SPlan &oPlan, SRefined &oRefined );

        /// Each vertex's point when those at exactly the same place are one:
        /// the first of them. anApart, if not empty, is a number a vertex:
        /// only those with the same go together.
    std::vector<int> JoinPlaces( const std::vector<CVector> &aoVertices, const std::vector<uint64_t> &anApart = std::vector<uint64_t>() );

        /// The faces of a mesh of triangles alone, for a cage: pairs of
        /// triangles that were one four-sided face, as far as can be told,
        /// put together again, and the others as they are. anKind, if not
        /// empty, is a number a triangle: only those with the same join.
    void        JoinTriangles( const std::vector<CVector> &aoVertices, const std::vector<int> &anFaces, const std::vector<int> &anKind,
                               std::vector<int> &anCounts, std::vector<int> &anFrom );
        /// Adds a face of nCorners corners, whose triangles, fanned from its
        /// first corner, are the mesh's from nTriangle on. bTurned: each of
        /// them was turned round, so the face is too.
    void        AddFan( SCage &oCage, size_t nTriangle, size_t nCorners, BOOL bTurned = FALSE );
        /// A cage's faces when each triangle is one.
    void        EachTriangle( size_t nTriangles, std::vector<int> &anCounts, std::vector<int> &anFrom );
        /// Whether two vertices' points are the ends of an edge of the cage.
    BOOL        HasEdge( const SCage &oCage, const std::vector<int> &anFaces, int nA, int nB );
}

#endif // __SUBDIVISION_H__
