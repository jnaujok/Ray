/*************************************************************************
*   CAnimated                                                            *
*                                                                        *
*   Objects that follow keyframes, for animation: "objects" (any but     *
*   lights; meshes and instances too) are moved by "move" and turned by  *
*   "turn" (degrees about x, then y, then z, about "pivot", the middle   *
*   of their bounds unless given) as its "keys" give them at each frame  *
*   (see Keyframes.h; "interpolation" smooth, linear or step). Each key  *
*   gives a "frame" and either or both of "move" and "turn"; one that    *
*   gives neither still marks a frame the other keys pass through.       *
*   Where the scene gives the objects is where they are with no move     *
*   and no turn. Turns add up as numbers, so 720 is two whole turns.     *
*                                                                        *
*   The scene puts it at its frame (CScene::SetFrame). With the          *
*   animation's shutter open (its "shutter", a share of a frame), the    *
*   objects are copied "steps" times (16 unless given) over the time     *
*   the shutter is open, as a moving object is (Moving.h), so they blur  *
*   as they move; with it shut they are copied once. It goes among the   *
*   scene's objects, not inside a csg, a moving object or another        *
*   animated one.                                                        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __ANIMATED_H__
#define __ANIMATED_H__

#include "Moving.h"
#include "Keyframes.h"

#include <vector>

class CAnimated : public CMoving
{
    public:
        struct SKey
        {
            FLT         nFrame = 0.0;
            BOOL        bMove = FALSE;
            BOOL        bTurn = FALSE;
            BOOL        bEase = FALSE;
            CVector     oMove;
            CVector     oTurn;
        };

    protected:
        std::vector<SKey>           m_aoKeys;
        RayKeys::EInterpolation     m_nInterpolation;
        FLT                         m_nFrame;
        FLT                         m_nShutter;

        virtual int                 StepsToBuild( void ) const;
        virtual SPlacement          PlacementAt( FLT nTime ) const;

    public:
                                    DYNAMIC_OBJECTS( CAnimated );
                                    CAnimated( void );
        virtual                    ~CAnimated( void );

            /// Builds one in code: AddObject the objects, then SetKeys.
        BOOL                        SetKeys( const std::vector<SKey> &aoKeys, RayKeys::EInterpolation nInterpolation,
                                             const CVector *pPivot = NULL, int nSteps = 16 );
            /// Puts the objects where the keys have them at nFrame, copied
            /// over the shutter's share of a frame (0: once). FALSE (with
            /// RayJson::Fail) if an object can't move.
        BOOL                        SetFrame( FLT nFrame, FLT nShutter );
        FLT                         GetFrame( void ) const { return m_nFrame; }
            /// Where the keys put the objects at nFrame (for tests).
        SPlacement                  PlacementAtFrame( FLT nFrame ) const;
            /// Whether it blurs: copied more than once.
        BOOL                        Blurs( void ) const { return GetBuiltSteps() > 1 ? TRUE : FALSE; }
};

#endif // __ANIMATED_H__
