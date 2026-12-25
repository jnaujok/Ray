/*************************************************************************
*   CFur                                                                 *
*                                                                        *
*   Fur (1.8.3): hairs grown on a mesh when the scene loads. The scene   *
*   gives the mesh and the groom (how many hairs, how long, which way    *
*   they are combed, how they clump, curl and frizz), never the hairs,   *
*   so a scene file and a farm carry settings, not millions of strands,  *
*   and every task grows the same hairs from the same seed.              *
*                                                                        *
*   Roots are spread evenly over the mesh's area. A hair leaves its root *
*   along the surface's normal and bends toward where it is combed, or   *
*   follows the guides: hairs the scene draws by hand, each carried from *
*   its own root's surface to this one's and blended by nearness, the    *
*   nearest counting most. Then it is pulled toward its clump's middle   *
*   hair, more toward the tip, and curled and frizzed.                   *
*                                                                        *
*   The mesh is only what the fur grows on: give the scene the same mesh *
*   as an object of its own for the skin under it to show.               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __FUR_H__
#define __FUR_H__

#include "Curves.h"
#include "Maps.h"

#include <cstdint>
#include <memory>
#include <vector>

class CMesh;

class CFur : public CCurves
{
    public:
            // Where a hair grows from: the point of the skin, its unit
            // normal, and the skin's surface coordinates there.
        struct SRoot
        {
            double  anAt[ 3 ];
            double  anNormal[ 3 ];
            double  nU;
            double  nV;
            BOOL    bHasUV;
        };

    protected:
            // A guide hair: its root, the skin's normal there, how long it
            // is, and its shape, as steps from its root at even lengths
            // along it.
        struct SGuide
        {
            std::vector<double> anGiven;        // as the scene gave it: x, y, z each
            double              anNormal[ 3 ];
            double              nLength;
            std::vector<double> anShape;        // m_nPoints of x, y, z
        };

        std::unique_ptr<CMesh>  m_pSkin;
        int                     m_nCount;           // hairs over the whole mesh, before density thins them
        CScalarMap              m_nDensity;         // the share of them kept, 0 to 1
        BOOL                    m_bLengthGiven;     // else, with guides, hairs are as long as those
        CScalarMap              m_nLength;
        FLT                     m_nLengthVariation; // up to this share shorter, at random
        int                     m_nPoints;          // control points a hair
        CVector                 m_oComb;            // which way hairs lie (0: none, they stand up)
        CScalarMap              m_nLay;             // how flat combed hairs lie, 0 to 1
        FLT                     m_nDroop;           // how much their own weight bends them down
        FLT                     m_nStray;           // how far each leans its own way
        CScalarMap              m_nClump;           // how much of the way to its clump's hair a tip goes, 0 to 1
        int                     m_nClumps;          // how many clumps (0: a clump for every 50 hairs)
        FLT                     m_nClumpShape;      // the power its pull grows by toward the tip
        FLT                     m_nCurl;            // a curl's radius
        FLT                     m_nCurls;           // turns from root to tip
        FLT                     m_nFrizz;           // a point's random step, as a share of the hair's length
        int                     m_nSeed;
        BOOL                    m_bSkinCoords;      // textures are read where the hair grows ("coords": "skin")
        std::vector<SGuide>     m_aoGuides;

            // Worked out by Grow: each hair's root, by strand.
        std::vector<SRoot>      m_aoRoots;

        BOOL                    Grow( void );
            // The nIndex-th of nCount roots spread over the skin, for one
            // use of them (nSalt).
        void                    Place( const std::vector<double> &anAreas, uint64_t nSalt, int nIndex, int nCount, SRoot &oRoot ) const;
            // A hair's shape before it is clumped: steps from its root,
            // m_nPoints of them.
        void                    Style( const SRoot &oRoot, uint64_t nKey, double *anShape ) const;
        BOOL                    ReadGuides( const IASLib::CJsonNode &oNode );
        void                    PrepareGuides( void );

        virtual BOOL            PrepareShape( void );
        virtual void            ShapeToJson( IASLib::CObjectNode &oNode );
        virtual BOOL            ShapeFromJson( const IASLib::CJsonNode &oNode );
        virtual const char *const *ShapeFields( void );

    public:
                                DYNAMIC_OBJECTS( CFur );

                                CFur( void );
        virtual                ~CFur( void );

        const std::vector<SRoot> &GetRoots( void ) const { return m_aoRoots; }
            /// Fur's hairs go to a backend as curves do, but it reads their
            /// textures along the strand only.
        virtual BOOL            Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape );
            /// With "coords": "skin", the skin's own coordinates and place
            /// where the hair grows, all along it: fur patterned by a
            /// texture made for the skin.
        virtual void            TextureAt( CVector &oPoint, STexturePoint &oAt );
};

#endif // __FUR_H__
