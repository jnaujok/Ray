/*************************************************************************
*   CBricksTexture                                                       *
*                                                                        *
*   Courses of brick with mortar between, made for a displacement and a  *
*   color that line up. "mode" picks what is looked up in the ramp:      *
*                                                                        *
*       "height"    (the default) 0 in the mortar, rising over a         *
*                   rounded edge to a brick's face; the bricks stand     *
*                   out unevenly by "uneven"                             *
*       "bricks"    each brick's own number, from 0.25 to 1, and 0       *
*                   for the mortar: with five colors, the first is the   *
*                   mortar's and each brick is a blend of the rest       *
*                                                                        *
*   It is solid: the courses go up "axis" ("y" by default, or "x" or     *
*   "z") and run on around the corners of a wall. With "solid" false it  *
*   lies on the surface instead, along u and up v, for a round chimney   *
*   with a uvMap.                                                        *
*                                                                        *
*   JSON settings: those of CSolidTexture, "mode", "axis", "solid",      *
*   "brick" ([length, height], default a real one's in meters), "mortar" *
*   (the joint's width), "bevel" (the edge's), "bond" (how far each      *
*   course is moved on, of a brick; 0.5) and "uneven" (0 to 1).          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __BRICKSTEXTURE_H__
#define __BRICKSTEXTURE_H__

#include "SolidTexture.h"

class CBricksTexture : public CSolidTexture
{
    protected:
            // Its length, height, mortar, bevel, bond and unevenness, as the
            // shared code takes them.
        FLT                     m_anBrick[ 6 ];
        int                     m_nMode;
        int                     m_nAxis;
        BOOL                    m_bSolid;

        virtual FLT             Pattern( FLT nX, FLT nY, FLT nZ ) const;
        virtual int             SnapshotKind( void ) const { return 11; }
        virtual void            SnapshotExtra( RaySnapshot::STexture &oTexture ) const;
        virtual void            ExtraToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            ExtraFromJson( const IASLib::CJsonNode &oNode );
        virtual const char *const *ExtraFields( void ) const;

    public:
                                CBricksTexture( void );

        virtual CTexture       *Clone( void ) const { return new CBricksTexture( *this ); }
        virtual const char     *GetName( void ) const { return "bricks"; }
        virtual CColor          ColorAt( const STexturePoint &oAt ) const;
};

#endif // __BRICKSTEXTURE_H__
