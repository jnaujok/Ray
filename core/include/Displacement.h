/*************************************************************************
*   CDisplacement                                                        *
*                                                                        *
*   Heights that are in a mesh's shape, not only in how it is lit (which *
*   is a bump map's work): when the scene loads, each point of the mesh  *
*   is pushed along its normal by a texture read there. Its outline is   *
*   then rough, it casts its own shadows into its hollows, and a ray, a  *
*   shadow, bounced light and a graphics card see nothing but triangles. *
*   A mesh is only as rough as it has points, so it is cut finer first   *
*   by its "subdivision".                                                *
*                                                                        *
*   JSON settings: "texture" (required), "depth" (how far a texture      *
*   value of 1 pushes, in scene units; default 0.05; less than 0 pushes  *
*   in; a texture itself, if you like), and "middle" (the texture value  *
*   that leaves a point where it is; default 0).                         *
*                                                                        *
*   Or a "preset" with a relief (Presets.h), whose texture and depth they *
*   are, and what else it takes.                                         *
*                                                                        *
*   Vertices at one place (split by a seam of the surface coordinates or *
*   a sharp edge) are one point: they read the texture each where they   *
*   are on it, and are all pushed by the average, one way. That is what  *
*   keeps a seam from opening.                                           *
*                                                                        *
*   The texture is read where the surface was before it was pushed, and  *
*   so are the mesh's other textures, so a color and a height made from  *
*   the same pattern lie on each other. A patch as wide as the points    *
*   are apart is read, not a dot, as far as the texture can.             *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __DISPLACEMENT_H__
#define __DISPLACEMENT_H__

#include "Globals.h"
#include "Maps.h"
#include "Vector.h"

#include <cstdint>
#include <memory>
#include <vector>

class CTexture;

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CDisplacement
{
    protected:
        std::unique_ptr<CTexture>   m_pTexture;
        CScalarMap                  m_nDepth;
        FLT                         m_nMiddle;
        FLT                         m_nPlaced;
        std::unique_ptr<IASLib::CJsonNode> m_pPreset;  // what named a preset, as it was given, or NULL
        uint64_t                    m_anKey[ 2 ];   // of all it was read from, its images too

    public:
        static const FLT            DEFAULT_DEPTH;
            // Edges a flat mesh's faces meet at by more than this stay
            // sharp, unless it says otherwise (degrees).
        static const FLT            DEFAULT_CREASE;

                                CDisplacement( void );
                               ~CDisplacement( void );

        BOOL                    FromJson( const IASLib::CJsonNode &oNode );
            /// nPlaced is how much larger than its own units the mesh has
            /// been made since (an include's scale, in a task's copy).
        void                    ToJson( IASLib::CObjectNode &oNode, FLT nPlaced = 1.0 ) const;
        FLT                     GetPlaced( void ) const { return m_nPlaced; }
            /// Whether both push a mesh alike.
        BOOL                    Same( const CDisplacement &oOther ) const
                                { return ( m_anKey[ 0 ] == oOther.m_anKey[ 0 ] && m_anKey[ 1 ] == oOther.m_anKey[ 1 ] ) ? TRUE : FALSE; }
        uint64_t                Key( void ) const { return m_anKey[ 0 ]; }

            // A mesh to push out.
        struct SSurface
        {
            std::vector<CVector>       *paoVertices = NULL;     // where they are, and then where they are pushed to
            std::vector<CVector>       *paoNormals = NULL;      // one a vertex: which way it is pushed, and then the new surface's
            const std::vector<CVector> *paoTexture = NULL;      // where each vertex is to a texture read in space
            const std::vector<int>     *panFaces = NULL;        // three vertices a face
            const std::vector<FLT>     *panUVs = NULL;          // two a vertex, or NULL
            const std::vector<FLT>     *panCornerUVs = NULL;    // or six a face, or NULL
            const std::vector<int>     *panPoint = NULL;        // each vertex's point
            int                         nPoints = 0;
            FLT                         nScale = 1.0;           // how much larger than the scene's units it stands
        };

        void                    Push( const SSurface &oSurface ) const;

            /// Normals for a mesh that came with none: each vertex's is the
            /// sum of the faces about its point that turn less than nAngle
            /// degrees from its own, by their areas. A vertex whose faces
            /// don't all agree is split: anFrom is then the vertex each one
            /// was. Which are split is found from aoRest, where the mesh was
            /// before it was bent, so it is the same however it is bent.
        static void             SplitCreases( const std::vector<CVector> &aoVertices, const std::vector<CVector> &aoRest, FLT nAngle,
                                              std::vector<int> &anFaces, std::vector<int> &anPoint, int nPoints,
                                              std::vector<CVector> &aoNormals, std::vector<int> &anFrom );
};

#endif // __DISPLACEMENT_H__
