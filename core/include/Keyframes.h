/*************************************************************************
*   RayKeys                                                              *
*                                                                        *
*   Keyframes for animation. A track is a run of keys, each a frame      *
*   number and a few numbers (a position, a turn, an angle), and gives   *
*   the numbers at any frame between them: "linear" goes straight from   *
*   key to key, "smooth" (the default) follows a Catmull-Rom curve       *
*   through every key, its speed changing gently from one span to the    *
*   next, and "step" holds each key until the next. A key with "ease"    *
*   comes to rest there (a smooth curve's tangent is zero at it), so a   *
*   camera move eases in and out. Before the first key a track holds     *
*   it, and after the last it holds that one.                            *
*                                                                        *
*   SAnimation is the scene's "animation" setting: the frames to render, *
*   the frame rate, the frame the scene is at, and the shutter (the      *
*   share of a frame's time it is open, for motion blur between frames). *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __KEYFRAMES_H__
#define __KEYFRAMES_H__

#include "Globals.h"

#include <string>
#include <vector>

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

namespace RayKeys
{
    enum EInterpolation
    {
        SMOOTH,
        LINEAR,
        STEP
    };

        /// The interpolation named strName ("smooth", "linear" or "step");
        /// FALSE (with RayJson::Fail) for any other.
    BOOL            ParseInterpolation( const std::string &strName, EInterpolation &nInterpolation );
    const char     *InterpolationName( EInterpolation nInterpolation );

    class CTrack
    {
        public:
            struct SKey
            {
                FLT                 nFrame;
                FLT                 anValues[ 3 ];
                BOOL                bEase;
            };

        protected:
            std::vector<SKey>       m_aoKeys;       // by frame, rising
            int                     m_nValues;

        public:
            explicit                CTrack( int nValues = 3 ) : m_nValues( nValues ) {}

            void                    Clear( void ) { m_aoKeys.clear(); }
                /// Adds a key after the others (frames must rise).
            void                    Add( FLT nFrame, const FLT *anValues, BOOL bEase );
            BOOL                    IsEmpty( void ) const { return m_aoKeys.empty(); }
            int                     GetKeyCount( void ) const { return (int)m_aoKeys.size(); }
                /// The numbers at nFrame.
            void                    At( FLT nFrame, EInterpolation nInterpolation, FLT *anOut ) const;
    };

        // The scene's "animation" setting (in "settings").
    struct SAnimation
    {
        BOOL    bOn = FALSE;        // given in the scene
        FLT     nStart = 0.0;       // the first frame to render
        FLT     nEnd = 0.0;         // the last
        FLT     nStep = 1.0;        // frames from one rendered frame to the next
        FLT     nFps = 24.0;        // frames a second (for showing them)
        FLT     nFrame = 0.0;       // the frame the scene is at
        FLT     nShutter = 0.0;     // the share of a frame the shutter is open (0: no blur)

        void    ToJson( IASLib::CObjectNode &oNode ) const;
        BOOL    FromJson( const IASLib::CJsonNode &oNode );
            /// How many frames the range holds.
        int     FrameCount( void ) const;
            /// The nIndex'th frame of the range (from 0).
        FLT     FrameAt( int nIndex ) const { return nStart + ( nStep * (FLT)nIndex ); }
    };
}

#endif // __KEYFRAMES_H__
