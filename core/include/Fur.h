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
*   With a motion (1.8.4) the fur hangs, blows in the wind and swings on *
*   an animated object: a few hundred plain hairs, the movers, are       *
*   worked out as thin rods when the scene is loaded or goes to another  *
*   frame (FurMotion.cpp), and every hair bends as those round it do.    *
*                                                                        *
*   On a mesh whose pose plays (2.2) the hairs are planted on the skin   *
*   at rest and groomed there, and then each goes with its own spot of   *
*   the skin and turns as it does (FurSkin.h). The movers are pulled     *
*   along by their roots and kept out of the body as it bends, and while *
*   the shutter is open the hairs go on with the skin.                   *
*                                                                        *
*   The mesh is only what the fur grows on: give the scene the same mesh *
*   as an object of its own for the skin under it to show.               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __FUR_H__
#define __FUR_H__

#include "Curves.h"
#include "FurSkin.h"
#include "Keyframes.h"
#include "Maps.h"

#include <cstdint>
#include <memory>
#include <vector>

class CAnimated;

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
            int     nFace;          // the skin's face, and the share each of its corners has
            double  anShare[ 3 ];
        };

            // How the fur moves ("motion"). Lengths are the scene's, times
            // seconds.
        struct SMotion
        {
            CVector oGravity = CVector( 0.0, -9.81, 0.0 );
            CVector oWind = CVector( 0.0, 0.0, 0.0 );
            FLT     nGust = 0.0;            // the eddies' speed, as a share of the wind's
            FLT     nGustScale = 1.0;       // and their size
            FLT     nStiffness = 40.0;      // a level hair sags by gravity / (8 stiffness) of its length
            FLT     nDrag = 2.0;            // how fast a hair takes up the air's speed, by the second
            FLT     nDamping = 4.0;         // and its skin's
            FLT     nFriction = 0.5;
            FLT     nThickness = 0.0;       // how far hairs keep off what they meet (at least 1% of their length)
            FLT     nPush = 0.0;            // and off each other, as a share of how far apart the movers' roots are
            int     nMovers = 500;          // the hairs worked out
            FLT     nSettle = 1.0;          // how long it hangs before the animation starts
            FLT     nStep = 0.005;
        };

            // While one exists, furs with a motion that are read on this
            // thread grow no hairs until they are settled, and are listed.
        class CLoading
        {
                std::vector<CFur *>     m_apFurs;
                std::vector<CFur *>    *m_papOuter;

            public:
                                        CLoading( void );
                                       ~CLoading( void );
                std::vector<CFur *>    &GetFurs( void ) { return m_apFurs; }
        };

            // While one exists, a fur is written with where its motion has
            // it, for a copy of it to be there too.
        class CKeep
        {
            public:
                                        CKeep( void );
                                       ~CKeep( void );
        };

            // While one exists, a fur read on this thread is a copy of
            // oFrom: it takes its hairs rather than growing them again.
        class CSharing
        {
                const CFur             *m_pOuter;

            public:
                                        CSharing( const CFur *pFrom );
                                       ~CSharing( void );
                static const CFur      *From( void );
        };

    protected:
        typedef std::vector<ModelFile::SRig::SMix> CMix;

            // The spot a hair grown on a skin that bends is planted in.
        struct SPlant
        {
            int                 nFace;
            float               anShare[ 2 ];
        };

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
        double                  m_nDetail;          // the share of the hairs grown, the wider for it
        BOOL                    m_bAutoDetail;      // "auto": chosen from the camera (FitDetail)
        BOOL                    m_bFitted;          // and it has been
        BOOL                    m_bSkinCoords;      // textures are read where the hair grows ("coords": "skin")
        std::vector<SGuide>     m_aoGuides;

            // Worked out by Grow: each hair's root, by strand.
            // Where each hair grows, for textures read there (m_bSkinCoords).
        std::vector<SRoot>      m_aoRoots;

            // Its motion: the movers' places at the frame they were worked
            // out for, from their roots in the skin's frame, for a hair of
            // length 1; and where the steps got to, to go on from.
        BOOL                    m_bMotion;
        SMotion                 m_oMotion;
        std::vector<double>     m_anMoved;
        FLT                     m_nMovedFrame;
        BOOL                    m_bMovedGiven;      // the scene file had them ("baked")
        std::vector<double>     m_anAt;
        std::vector<double>     m_anSpeed;
        int                     m_nStepsMade;

            // For a skin whose pose plays: where its animations are at the
            // frame, and in each step of the shutter's time; whether it has
            // been bent since the hairs were last carried.
        std::unique_ptr<CFurSkin> m_pCarry;
        CMix                    m_aoPosedAt;
        std::vector<CMix>       m_aaoBlurAt;
        BOOL                    m_bPosedAnew;
        BOOL                    BendSkin( const CMix &aoMix, CFurSkin::SBent &oBent, std::vector<CVector> *paoVertices = NULL );
            // The grown hairs at rest, in oStore, carried to the skin bent
            // to aoMix.
        BOOL                    CarryHairs( const SStore &oStore, const std::vector<SPlant> &aoPlants, const CMix &aoMix, SStore &oCarried );

        BOOL                    Waits( void ) const;    // for Settle, or PoseAt
        void                    Register( void );
        void                    Unregister( void );
        void                    MotionToJson( IASLib::CObjectNode &oNode ) const;
        BOOL                    MotionFromJson( const IASLib::CJsonNode &oNode );
            // The movers' roots and their shapes as groomed.
        void                    RestMovers( const std::vector<double> &anAreas, std::vector<SRoot> &aoRoots, std::vector<double> &anRest ) const;

            // The skin's faces' areas, each added to those before it.
        BOOL                    SkinAreas( std::vector<double> &anAreas ) const;
        BOOL                    Grow( SStore &oStore, std::vector<SPlant> &aoPlants );
            // The nIndex-th of nCount roots spread over the skin, for one
            // use of them (nSalt).
        void                    Place( const std::vector<double> &anAreas, uint64_t nSalt, int nIndex, int nCount, SRoot &oRoot ) const;
            // A hair's shape before it is clumped: steps from its root,
            // m_nPoints of them. A plain hair has nothing of its own: no
            // stray, curl or random length.
        void                    Style( const SRoot &oRoot, uint64_t nKey, double *anShape, BOOL bPlain = FALSE ) const;
        BOOL                    ReadGuides( const IASLib::CJsonNode &oNode );
        void                    PrepareGuides( void );
        double                  LongestHair( const std::vector<double> &anAreas );

        virtual BOOL            PrepareShape( void );
        virtual void            ShapeToJson( IASLib::CObjectNode &oNode );
        virtual BOOL            ShapeFromJson( const IASLib::CJsonNode &oNode );
        virtual const char *const *ShapeFields( void );

    public:
                                DYNAMIC_OBJECTS( CFur );

                                CFur( void );
        virtual                ~CFur( void );

        const std::vector<SRoot> &GetRoots( void ) const { return m_aoRoots; }
        BOOL                    HasMotion( void ) const { return m_bMotion; }
            /// Whether it grows on a mesh whose pose plays.
        BOOL                    PosePlays( void ) const { return ( m_pSkin && m_pSkin->PosePlays() ) ? TRUE : FALSE; }
            /// Then: carries the hairs to where the skin is at frame nFrame,
            /// and in steps over nShutter of a frame from there (fur with a
            /// motion waits for Settle to). bChanged says if that was not
            /// where they were. FALSE, with RayJson::Fail, if it can't.
        BOOL                    PoseAt( FLT nFrame, FLT nFps, FLT nShutter, BOOL &bChanged );
            /// Whether its detail is chosen from the camera ("auto"), and
            /// what it is.
        BOOL                    HasAutoDetail( void ) const { return m_bAutoDetail; }
        double                  GetDetail( void ) const { return m_nDetail; }
            /// Then: grows it with as few hairs as look the same from the
            /// places aoEyes (where the camera is, in the space the fur was
            /// made in), a pixel being nPixel of the distance wide: a root
            /// is up to a third of a pixel. bChanged says if that is not as
            /// many as it had. FALSE, with RayJson::Fail, if it can't.
        BOOL                    FitDetail( const std::vector<CVector> &aoEyes, FLT nPixel, BOOL &bChanged );
            /// The box a moving or animated object turns it about the
            /// middle of: around its hairs, or the skin (at rest) when its
            /// pose plays or its detail is the camera's to choose.
        BOOL                    GetPivotBounds( CVector &oMinimum, CVector &oMaximum );
            /// Works out where the fur's motion has it at the animation's
            /// frame, among the scene's objects (it meets those that stand
            /// still) and carried by pCarrier (or NULL), and grows it there.
            /// FALSE, with RayJson::Fail, if it can't.
        BOOL                    Settle( const RayKeys::SAnimation &oAnimation, const std::vector<CObjects *> &apScene, const CAnimated *pCarrier );
            /// Whether saved scenes keep where fur was moved to (--bake).
        static void             SetSaveSettled( BOOL bSave );
            /// Fur's hairs go to a backend as curves do, but it reads their
            /// textures along the strand only.
        virtual BOOL            Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape );
            /// With "coords": "skin", the skin's own coordinates and place
            /// where the hair grows, all along it: fur patterned by a
            /// texture made for the skin.
        virtual void            TextureAt( CVector &oPoint, STexturePoint &oAt );
};

#endif // __FUR_H__
