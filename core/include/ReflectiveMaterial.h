#ifndef __REFLECTIVE_MATERIAL__
#define __REFLECTIVE_MATERIAL__

#include "Material.h"
#include "Globals.h"

class CReflectiveMaterial : public CMaterial
{
    protected:
        CColorMap           m_oColor;
        CScalarMap          m_nDiffuseReflectivity;
        BOOL                m_bFilterReflection;
            // GGX roughness: 0 is a perfect mirror; more blurs the
            // reflection, as of brushed or satin metal.
        CScalarMap          m_nRoughness;

    public:
                            DEFINE_MATERIAL( CReflectiveMaterial );

                            CReflectiveMaterial( CColor oColor, FLT nReflect );
        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject ) { return ColorAt( m_oColor, oPoint, pObject ); }
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial );


        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
            // No light shades it here: its light comes from GetColor without one.
        virtual BOOL        LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect,
                                     const CVector &oNormal )
                            { (void)oViewIncident; (void)oToLight; (void)oIntersect; (void)oNormal; return FALSE; }
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual BOOL        PhotonScatter( CVector &oPoint, CObjects *pObject, SPhotonScatter &oScatter );
        virtual BOOL        ScattersPhotons( void ) { return TRUE; }
        virtual void        SetColor( CColor &oColor ) { m_oColor = oColor; }
};

#endif
