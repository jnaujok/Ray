/*************************************************************************
*   CCurves                                                              *
*                                                                        *
*   Strands: hair, fur, grass, thread, wire. Each strand is a list of    *
*   control points with a width at each, so a hair can taper to its tip, *
*   and the curve through them is a Catmull-Rom spline (through every    *
*   point, the default), a uniform cubic B-spline (smoother, near the    *
*   points; it starts on the first and ends on the last), cubic Bezier   *
*   pieces (3k + 1 points) or straight pieces ("linear"). Round strands  *
*   are tubes, traced as such; "flat" strands are ribbons that turn to   *
*   face each ray, as RenderMan's curves did, which is cheaper and looks *
*   the same once a hair is thinner than a pixel.                        *
*                                                                        *
*   How a ray finds one: every piece becomes a cubic Bezier curve with   *
*   the radius as a fourth coordinate, cut into a few nearly straight    *
*   parts, each with a box of its own in the object's tree. A part the   *
*   ray passes near is moved into the ray's frame (the ray down z) and   *
*   halved, by de Casteljau's algorithm, until it is straight to within  *
*   a twentieth of its width; halves the ray misses are dropped at once. *
*   The straight tapered piece left is solved exactly: a cone for a      *
*   round strand, the nearest point of its axis for a flat one. This is  *
*   the subdivision of Nakamaru and Ohno (2002), as pbrt uses, ending in *
*   the cone of Reshetov and Luebke's phantom intersector (2018), rather *
*   than that paper's iteration: it never fails to converge, so no hair  *
*   has holes.                                                           *
*                                                                        *
*   A strand is an open tube: its ends have no caps (a hair's root is in *
*   the skin and its tip is a point).                                    *
*                                                                        *
*   Surface coordinates: u around the strand (across a flat one), v from *
*   root (0) to tip (1).                                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __CURVES_H__
#define __CURVES_H__

#include "LocalShape.h"
#include "SharedLocalShapes.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class CCurves : public CLocalShape
{
    public:
        enum EBasis { BASIS_CATMULL_ROM = 0, BASIS_BSPLINE, BASIS_BEZIER, BASIS_LINEAR };

            // A strand as the scene gives it: its points, the width each
            // gave (below 0: it gave none), and the strand's own width from
            // root to tip (below 0: none, the object's is used).
        struct SStrand
        {
            std::vector<double> anPoints;       // x, y, z each
            std::vector<double> anWidths;       // one a point
            double              nRootWidth;
            double              nTipWidth;
            BOOL                bObject;        // written as { "points": ... }, not a bare list

                                SStrand( void ) : nRootWidth( -1.0 ), nTipWidth( -1.0 ), bObject( FALSE ) {}
        };

            // One cubic Bezier piece of a strand: four points, each x, y, z
            // and the radius there.
        struct SSegment
        {
            double  anPoints[ 4 ][ 4 ];
            double  anStart[ 3 ];       // square to the planes it ends at (see MakeParts)
            double  anEnd[ 3 ];
            int     nStrand;
            int     nInStrand;          // which of its strand's pieces
            int     nOfStrand;          // how many pieces its strand has
        };

    protected:
            // The strands as they are traced: only their points, in one block,
            // since fur has millions. A strand's cubic pieces, the planes
            // they end at and their parts are worked out again whenever a ray
            // needs one (SegmentOf, PartOf), always the same way.
        struct SStore
        {
            std::vector<double>     anWide;     // x, y, z and radius each, for strands a scene gives
            std::vector<double>     anGrown;    // x, y, z each, for grown ones, whose width is the object's
            int                     nPoints;    // every grown strand's
            std::vector<uint32_t>   anFirst;    // each given strand's first piece, and the number of pieces

            size_t                  Strands( void ) const
                                    { return nPoints ? anGrown.size() / ( (size_t)nPoints * 3 ) : ( anFirst.empty() ? 0 : anFirst.size() - 1 ); }
        };

            // A nearly straight part of a piece, with a box in the tree: which
            // of the piece's halves (or quarters) it is, and the halvings left
            // to do when a ray tests it.
        struct SPart
        {
            uint32_t    nStrand;
            uint32_t    nPiece : 20;            // in its strand
            uint32_t    nPath : 8;              // 1, then a bit a halving: 0 the first half
            uint32_t    nDepth : 4;
        };
        struct SNode
        {
            float       anLow[ 3 ];
            uint32_t    nNext;          // a leaf's first part, or the right child (the left one follows its parent)
            float       anHigh[ 3 ];
            uint32_t    nCount;         // a leaf's parts, or 0
        };
        struct SBuild;                  // a part while the tree is built (Curves.cpp)

            // The strands and the tree over their parts, in the shape's own
            // frame. Never changed once made, so copies of a scene (the
            // editor's or the command line's, and the one threads trace)
            // share one.
        struct STree
        {
            SStore                  oStore;
            int                     nBasis;
            double                  nRootWidth;
            double                  nTipWidth;
            uint64_t                nHash;          // of all that
            std::vector<SPart>      aoParts;        // in the tree's order
            std::vector<SNode>      aoNodes;
            double                  anLow[ 3 ];
            double                  anHigh[ 3 ];
            double                  nSize;
        };
        struct SFound
        {
            double  nT;
            double  nAlong;             // the segment's parameter
            double  nAcross;            // -1 to 1 across a flat strand
            int     nSegment;
        };

        std::vector<SStrand>    m_aoStrands;
            // The strand file the strands came from ("file"), if any: its
            // name as the scene gave it, where on the disk it was found
            // and its bytes, to save and send on.
        std::string             m_strFile;
        std::string             m_strFilePath;
        std::shared_ptr<const std::string> m_pFileData;
        int                     m_nBasis;
        BOOL                    m_bFlat;
            // Light goes through its strands (a hair material): only where
            // a ray enters a round strand counts, so one that starts on a
            // strand leaves by its far side. Set by PrepareToTrace.
        BOOL                    m_bThrough;
        double                  m_nRootWidth;
        double                  m_nTipWidth;

            // Worked out by PrepareShape; never NULL.
        std::shared_ptr<const STree> m_pTree;
            // While the shutter is open and the strands bend (fur on a skin
            // that moves), those of each step of that time, else empty. A
            // ray meets the ones of its own time.
        std::vector< std::shared_ptr<const STree> > m_apBlur;
        int                 BlurStep( void ) const;
        const STree        *Tree( void ) const { return m_apBlur.empty() ? m_pTree.get() : m_apBlur[ (size_t)BlurStep() ].get(); }

        virtual BOOL        PrepareShape( void );
        virtual BOOL        LocalHit( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT )
                            { return LocalHit( anOrigin, anDirection, nLow, nHigh, nT, NULL ); }
        virtual BOOL        LocalHit( CRay &oRay, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT )
                            { return LocalHit( anOrigin, anDirection, nLow, nHigh, nT, &oRay ); }
        BOOL                LocalHit( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT, CRay *pRay );
        virtual void        LocalNormal( const FLT anPoint[ 3 ], FLT anNormal[ 3 ] );
        virtual void        LocalCoords( const FLT anPoint[ 3 ], FLT &nU, FLT &nV );
        virtual void        LocalBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ] );
        virtual void        ShapeToJson( IASLib::CObjectNode &oNode );
        virtual BOOL        ShapeFromJson( const IASLib::CJsonNode &oNode );
        virtual const char *const *ShapeFields( void );
        virtual void        LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals );
        virtual BOOL        CenterRequired( void ) { return FALSE; }

            // Reads and writes a width: a number, or [root, tip].
        static BOOL         ReadWidth( const IASLib::CJsonNode &oNode, double &nRoot, double &nTip );
        static void         WriteWidth( IASLib::CObjectNode &oNode, double nRoot, double nTip );
            // FALSE, with RayJson::Fail, if the object's widths won't do.
        BOOL                CheckWidth( void ) const;
            // The given strands' points into oStore.
        BOOL                StoreStrands( SStore &oStore ) const;
            // Makes m_pTree over the strands in oStore, which it takes; or
            // shares the tree of an object with the same strands. Grown
            // strands are nWiden times the object's width.
        void                BuildTree( SStore &oStore, double nWiden = 1.0 );
        static bool         SameStrands( const STree &oA, const STree &oB );
        static void         BuildNode( std::vector<SNode> &aoNodes, SBuild *pParts, size_t nAlone, size_t nFirst, size_t nCount,
                                       std::vector<size_t> *pAside );

        int                 PiecesOf( size_t nStrand ) const
                            { return Tree()->oStore.nPoints ? Tree()->oStore.nPoints - 1 : (int)( Tree()->oStore.anFirst[ nStrand + 1 ] - Tree()->oStore.anFirst[ nStrand ] ); }
        size_t              FirstPiece( size_t nStrand ) const
                            { return Tree()->oStore.nPoints ? nStrand * (size_t)( Tree()->oStore.nPoints - 1 ) : (size_t)Tree()->oStore.anFirst[ nStrand ]; }
        size_t              StrandOf( size_t nSegment ) const;
            // The planes a part of a piece ends at.
        void                PartEnds( size_t nStrand, int nPiece, const double anPiece[ 4 ][ 4 ], int nPath, double anStart[ 3 ],
                                      double anEnd[ 3 ] ) const;
        void                StrandPoint( size_t nStrand, int nPoint, double anPoint[ 4 ] ) const;
            // The Bezier points of a strand's piece.
        void                PieceOf( size_t nStrand, int nPiece, double anBezier[ 4 ][ 4 ] ) const;
            // The planes it ends at: where two pieces of a strand meet, both
            // end at the one that halves the angle between them.
        void                EndsOf( size_t nStrand, int nPiece, const double anBezier[ 4 ][ 4 ], double anStart[ 3 ], double anEnd[ 3 ] ) const;
            // Where a point of the surface is: its segment, the parameter
            // along it and how far across a flat strand, from the hit on the
            // ray being shaded if it is that point, else by searching.
        BOOL                Locate( const double anPoint[ 3 ], SFound &oFound );
            // The frame at a point of the surface: the strand's direction
            // there (root to tip) and the outward normal.
        BOOL                FrameAt( const FLT anPoint[ 3 ], double anTangent[ 3 ], double anNormal[ 3 ], SFound &oFound );

    public:
                            DYNAMIC_OBJECTS( CCurves );

                            CCurves( void );
        virtual            ~CCurves( void );

            /// Whether a shadow ray meets a strand: stops at the first found.
        virtual BOOL        Occludes( CRay &oRay, CObjects *pIgnore );

            /// Sets the strands directly and prepares them; FALSE (with
            /// RayJson::Fail) if one is bad.
        BOOL                SetStrands( const std::vector<SStrand> &aoStrands, int nBasis, BOOL bFlat, double nRootWidth,
                                        double nTipWidth );
        const std::vector<SStrand> &GetStrands( void ) const { return m_aoStrands; }
            /// The strands of a strand file's text: pbrt's curve shapes
            /// (each `Shape "curve"`, with its points and widths), gzipped
            /// or not. FALSE, with what is wrong in strError, if it has none.
        static BOOL         ReadStrandFile( const std::string &strData, std::vector<SStrand> &aoStrands, int &nBasis, BOOL &bFlat,
                                            std::string &strError );
            /// How many strands are traced, and one's points (x, y, z each).
        size_t              StrandCount( void ) const { return Tree()->oStore.Strands(); }
        std::vector<double> StrandPoints( size_t nStrand ) const;
        size_t              SegmentCount( void ) const { return StrandCount() ? FirstPiece( StrandCount() - 1 ) + (size_t)PiecesOf( StrandCount() - 1 ) : 0; }
        SSegment            GetSegment( size_t nSegment ) const;
            /// Whether both keep the same strands, once.
        bool                SharesStrandsWith( const CCurves &oOther ) const { return m_pTree == oOther.m_pTree && m_apBlur == oOther.m_apBlur; }
            /// The memory the strands and their tree take.
        size_t              GetBytes( void ) const;
            /// How many shapes the strands have while the shutter is open.
        int                 GetBlurSteps( void ) const { return m_apBlur.empty() ? 1 : (int)m_apBlur.size(); }
        int                 PartCount( void ) const { return (int)Tree()->aoParts.size(); }
        BOOL                IsFlat( void ) const { return m_bFlat; }
            // For a render backend (SceneSnapshot.h): its pieces, which the
            // backend tests with curves of its own. Ribbons are not carried.
        virtual int         SnapshotLocal( double anShape[ 8 ] ) { anShape[ 0 ] = 0.0; return RayShared::LOCAL_CURVES; }
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape );

            /// The strand's unit direction, root to tip, at a point on its
            /// surface, in the scene's frame. FALSE if the point isn't on it.
        BOOL                TangentAt( CVector &oPoint, CVector &oTangent );
            /// The same, with the point of the strand's axis the surface
            /// point belongs to and the strand's radius there.
        BOOL                AxisAt( CVector &oPoint, CVector &oTangent, CVector &oCenter, FLT &nRadius );
            /// Finds whether a material lets light through its strands.
        virtual void        PrepareToTrace( void );

            /// A segment's point (x, y, z and radius) and its slope at a
            /// parameter from 0 to 1.
        static void         Evaluate( const SSegment &oSegment, double nAt, double anPoint[ 4 ], double anSlope[ 4 ] );
};

#endif // __CURVES_H__
