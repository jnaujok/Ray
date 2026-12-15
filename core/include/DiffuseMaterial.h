#ifndef __DIFFUSE_MATERIAL__
#define __DIFFUSE_MATERIAL__

#include "Material.h"
#include "Globals.h"

class CDiffuseMaterial : public CMaterial
{
    protected:
        CColorMap           m_oColor;
        BOOL                m_bDiffuseCast;

    public:
                            DEFINE_MATERIAL( CDiffuseMaterial );

        virtual BOOL        LitBySky( void ) { return TRUE; }
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial );

                            CDiffuseMaterial( CColor &oColor );
        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject ) { return ColorAt( m_oColor, oPoint, pObject ); }


        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual BOOL        LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect,
                                     const CVector &oNormal );
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual void        SetColor( CColor &oColor ) { m_oColor = oColor; }
};

#endif
