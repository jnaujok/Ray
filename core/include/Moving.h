/*************************************************************************
*   CMoving                                                              *
*                                                                        *
*   Objects that move while the camera's shutter is open, for motion     *
*   blur: "objects" (any but lights and meshes) turn by "turn" (degrees  *
*   about x, then y, then z) about "pivot" and move by "move" between    *
*   the shutter opening and closing. Where the scene gives them is where *
*   they are when it opens. The turn grows evenly with time, so a turn   *
*   about one axis spins at a steady rate.                               *
*                                                                        *
*   The objects are copied "steps" times (32 unless given), each copy    *
*   placed where they are at the middle of its share of the shutter, and *
*   a ray meets the copies for the time it is traced at (RayMotion::     *
*   Time). Each copy is a real object where it is, so it shades, casts   *
*   shadows and takes its textures (which move with it) exactly as one   *
*   standing still would; only the number of steps limits how smooth a  *
*   long streak looks.                                                   *
*                                                                        *
*   Like a csg, it keeps what its last Intersect hit for Shade, so a     *
*   scene that traces on several threads gives each its own copy. A      *
*   glowing object inside it shows its glow but doesn't light the scene. *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __MOVING_H__
#define __MOVING_H__

#include "Objects.h"

#include <vector>

class CMoving : public CObjects
{
    protected:
        std::vector<CObjects *>                 m_apObjects;    // as the scene gives them (owned)
        CVector                                 m_oMove;
        CVector                                 m_oTurn;        // degrees about x, then y, then z
        CVector                                 m_oPivot;
        BOOL                                    m_bPivotGiven;  // else the middle of the objects' bounds
        int                                     m_nSteps;

            // The placed copies, step by step (owned), and the box around
            // every step's objects.
        std::vector< std::vector<CObjects *> >  m_aapSteps;
        BOOL                                    m_bHasBounds;
        CVector                                 m_oMinimum;
        CVector                                 m_oMaximum;

            // The copy the ray being shaded hit (its hit record's pPart,
            // see CRay::Shading), or NULL.
        CObjects                               *ShadedCopy( void ) const;

        void                                    Clear( void );
            // Makes the placed copies; FALSE (with RayJson::Fail) if an
            // object can't move so.
        BOOL                                    Build( void );
            // The copies for the time this thread traces at.
        std::vector<CObjects *>                &Now( void );
            // The copy a point query goes to: the one the ray being shaded
            // hit, else the first of the current step.
        CObjects                               *Current( void );

    public:
                                                DYNAMIC_OBJECTS( CMoving );
                                                CMoving( void );
        virtual                                ~CMoving( void );

            /// Builds one in code: takes ownership of the objects, then
            /// Build them with SetMotion. FALSE (with RayJson::Fail) if
            /// one can't move.
        void                                    AddObject( CObjects *pObject ) { m_apObjects.push_back( pObject ); }
        BOOL                                    SetMotion( const CVector &oMove, const CVector &oTurn, int nSteps,
                                                           const CVector *pPivot = NULL );
        int                                     GetObjectCount( void ) const { return (int)m_apObjects.size(); }
        CObjects                               *GetObject( int nIndex ) { return m_apObjects[ (size_t)nIndex ]; }
        int                                     GetSteps( void ) const { return m_nSteps; }
            /// The placed copies of step nStep (for tests).
        const std::vector<CObjects *>          &GetStep( int nStep ) const { return m_aapSteps[ (size_t)nStep ]; }
            /// Which step a shutter time (0 up to 1) falls in.
        int                                     StepAt( FLT nTime ) const;

        virtual BOOL                            Intersect( CRay &oRay, CVector &oIntersect );
        virtual BOOL                            Intersect( CRay &oRay, CVector &oIntersect, CObjects *pIgnore );
        virtual BOOL                            Occludes( CRay &oRay, CObjects *pIgnore );
        virtual void                            PrepareToTrace( void );
        virtual BOOL                            GetBounds( CVector &oMinimum, CVector &oMaximum );
        virtual BOOL                            SurfaceCoords( CVector &oPoint, FLT &nU, FLT &nV );
        virtual BOOL                            SurfaceColor( CVector &oPoint, CColor &oColor );
        virtual BOOL                            SurfaceImage( CVector &oPoint, int nMap, CColor &oColor );
        virtual CVector                         TextureSpace( const CVector &oPoint ) const;
        virtual BOOL                            SurfaceNormal( CVector &oPoint, CVector &oNormal );
        virtual CObjects                       *HitPart( CRay &oRay, BOOL &bFlip, int &nFace );
        virtual BOOL                            IsClosed( void );
        virtual int                             MeshFaceOf( const CObjects *pMesh ) const;
        virtual BOOL                            SameSurface( const CObjects *pOther ) const;
        virtual BOOL                            AimAt( const CVector &oFrom, FLT nU, FLT nV, CVector &oDirection, FLT &nWeight,
                                                       FLT &nReach )
                                                { (void)oFrom; (void)nU; (void)nV; (void)oDirection; (void)nWeight; (void)nReach; return FALSE; }
        virtual CColor                          Shade( CScene &oScene, CRay &oRay, CVector &oIntersect );
        virtual BOOL                            Place( const SPlacement &oPlace );
};

#endif // __MOVING_H__
