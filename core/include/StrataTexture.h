/*************************************************************************
*   CStrataTexture                                                       *
*                                                                        *
*   Layered rock: beds of uneven thickness, about one each "scale" along *
*   "axis" (default up y), bent into folds by "turbulence". Each bed is  *
*   as hard as chance has it, so some stand out as ledges and others are *
*   worn back. "mode":                                                   *
*                                                                        *
*       "height"    (the default) how far a bed stands out, with a       *
*                   crack along the joints                               *
*       "beds"      the same number without the cracks, for a color      *
*                                                                        *
*   JSON settings: those of CSolidTexture, "mode", "axis" and "edge" (how*
*   much of a bed the step to the next takes; 0.12).                     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __STRATATEXTURE_H__
#define __STRATATEXTURE_H__

#include "SolidTexture.h"

class CStrataTexture : public CSolidTexture
{
    protected:
        CVector                 m_oAxis;
        FLT                     m_nEdge;
        int                     m_nMode;

        virtual FLT             Pattern( FLT nX, FLT nY, FLT nZ ) const;
        virtual int             SnapshotKind( void ) const { return 12; }
        virtual void            SnapshotExtra( RaySnapshot::STexture &oTexture ) const;
        virtual void            ExtraToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            ExtraFromJson( const IASLib::CJsonNode &oNode );
        virtual const char *const *ExtraFields( void ) const;

    public:
                                CStrataTexture( void );

        virtual CTexture       *Clone( void ) const { return new CStrataTexture( *this ); }
        virtual const char     *GetName( void ) const { return "strata"; }
};

#endif // __STRATATEXTURE_H__
