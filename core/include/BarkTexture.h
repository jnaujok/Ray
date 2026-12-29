/*************************************************************************
*   CBarkTexture                                                         *
*                                                                        *
*   A tree's bark: long plates along "axis" (default up y) with deep     *
*   furrows between them, cracked across, about one each "scale" around  *
*   the trunk. 0 is the bottom of a furrow, so one ramp of colors and one*
*   displacement line up.                                                *
*                                                                        *
*   JSON settings: those of CSolidTexture, "axis", "length" (how many    *
*   times longer than wide a plate is; 5) and "furrow" (how wide the     *
*   furrows are, of a plate; 0.35).                                      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __BARKTEXTURE_H__
#define __BARKTEXTURE_H__

#include "SolidTexture.h"

class CBarkTexture : public CSolidTexture
{
    protected:
        CVector                 m_oAxis;
        FLT                     m_nLength;
        FLT                     m_nFurrow;

        virtual FLT             Pattern( FLT nX, FLT nY, FLT nZ ) const;
        virtual int             SnapshotKind( void ) const { return 13; }
        virtual void            SnapshotExtra( RaySnapshot::STexture &oTexture ) const;
        virtual void            ExtraToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            ExtraFromJson( const IASLib::CJsonNode &oNode );
        virtual const char *const *ExtraFields( void ) const;

    public:
                                CBarkTexture( void );

        virtual CTexture       *Clone( void ) const { return new CBarkTexture( *this ); }
        virtual const char     *GetName( void ) const { return "bark"; }
};

#endif // __BARKTEXTURE_H__
