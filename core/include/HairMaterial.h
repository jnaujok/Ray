/*************************************************************************
*   HairMaterial                                                         *
*                                                                        *
*   What a hair does with light (1.8.2). "chiang" is the model of        *
*   Chiang, Bitterli, Tappan and Burley (2016), worked out in            *
*   SharedHair.h: light glints off the hair's surface, passes through    *
*   its pigmented inside and bounces within it, and none is made or      *
*   lost but what the pigment takes. "kajiya-kay" is Kajiya and Kay's    *
*   1989 model, a matte strand with a highlight, for a drawn look.       *
*                                                                        *
*   A hair is lit by the scene's lights directly, and by everything      *
*   else (the sky, glowing things, other hairs) along one ray a          *
*   shading, sent where the hair would scatter light from. Light goes    *
*   through a hair, so a strand wearing this lets rays out of itself     *
*   (LetsLightThrough, which Curves.h asks).                             *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __HAIR_MATERIAL__
#define __HAIR_MATERIAL__

#include "Material.h"
#include "Globals.h"

class CHairMaterial : public CMaterial
{
    public:
        enum EModel { MODEL_CHIANG = 0, MODEL_KAJIYA_KAY };

            // The hair's frame at a point: unit axes along the hair, across
            // it and toward the viewer, the viewer's direction in it, and
            // how far across the hair's width the point is (-1 to 1).
        struct SFrame
        {
            FLT     anAlong[ 3 ];
            FLT     anAcross[ 3 ];
            FLT     anToward[ 3 ];
            FLT     anOut[ 3 ];
            FLT     nH;
        };

    protected:
        int                 m_nModel;
        CColorMap           m_oColor;
        BOOL                m_bColor;           // the scene gave a color: it sets the pigment
        CScalarMap          m_nMelanin;
        CScalarMap          m_nPheomelanin;
        CScalarMap          m_nRoughness;
        CScalarMap          m_nRoughnessAround;
        FLT                 m_nTilt;
        FLT                 m_nIOR;
        CColorMap           m_oHighlight;
        FLT                 m_nShininess;

        void                Frame( CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect, SFrame &oFrame );
            // The pigment's absorption at a point, and the color a thick
            // head of such hair has.
        void                Absorption( CMapPoint &oAt, CVector &oIntersect, CObjects *pIntersect, FLT nBetaN, FLT anSigmaA[ 3 ] );
            // What a light of color 1 along anIn (in the frame) adds.
        void                Lit( const SFrame &oFrame, const FLT anIn[ 3 ], CVector &oIntersect, CObjects *pIntersect, FLT anLit[ 3 ] );

    public:
                            DEFINE_MATERIAL( CHairMaterial );

        virtual BOOL        LitByGlows( void ) { return FALSE; }
        virtual BOOL        LetsLightThrough( void ) { return TRUE; }
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial );
        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject );

        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual void        SetColor( CColor &oColor ) { m_oColor = oColor; m_bColor = TRUE; }
};

#endif
