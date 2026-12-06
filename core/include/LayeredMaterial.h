/*************************************************************************
*   CLayeredMaterial                                                     *
*                                                                        *
*   A surface built up in layers: any materials as the "base", and over  *
*   them, in this order from the bottom, an optional "sheen" (the soft   *
*   glow at the edges of cloth: velvet, satin, peach fuzz), an optional  *
*   clear "coat" (the lacquer on car paint or a varnished table) and an  *
*   optional thin "film" on top of that (soap bubbles, oil slicks, the   *
*   blue of a beetle's shell).                                           *
*                                                                        *
*   The coat is a dielectric interface of index "ior": it reflects by    *
*   the exact Fresnel equations, sharply or (with "roughness", GGX)      *
*   blurred, and the light it reflects never reaches the base, so the    *
*   base is dimmed by (1 - its reflectance) on the way in and out, and   *
*   tinted by "tint" (colored lacquer). Each light also gives the coat a *
*   GGX highlight ("highlight", default true), as if it were at least    *
*   slightly rough (roughness 0.05), since a point light has no size to  *
*   see in a mirror.                                                     *
*                                                                        *
*   The film is a layer "thickness" nanometers thick of index "ior":     *
*   light reflected from its top and bottom interferes, so its           *
*   reflectance is worked out at 32 wavelengths across the visible range *
*   (the Airy formula, both polarizations) and each wavelength is seen   *
*   as the CIE 1931 color matching functions say (RaySpectrum), giving   *
*   the colors that change with thickness and angle. It lies on the coat *
*   (its index the coat's), or with no coat on a substrate of index      *
*   "over" (default 1: a film with air on both sides, a soap bubble).    *
*   With a film and no coat, the film is the top interface: its          *
*   reflection is traced and the base is dimmed as under a coat.         *
*                                                                        *
*   The sheen is Estevez and Kulla's "Charlie" sheen (2017), as glTF's   *
*   KHR_materials_sheen gives it: "color" times a lobe of "roughness"    *
*   that rises toward grazing, lit by each light, with the base under it *
*   dimmed by the share of light it takes (worked out once, numerically, *
*   for each angle and roughness).                                       *
*                                                                        *
*   Every number and color here can be a map, so a texture can vary the  *
*   film's thickness (the swirls of an oil slick) or the coat's weight.  *
*   "weight" (0 to 1) fades the coat or film in.                         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __LAYERED_MATERIAL__
#define __LAYERED_MATERIAL__

#include "Material.h"
#include "MaterialList.h"
#include "Globals.h"

class CLayeredMaterial : public CMaterial
{
    protected:
        CMaterialList       m_oBase;

        BOOL                m_bCoat;
        CScalarMap          m_nCoatWeight;
        CScalarMap          m_nCoatIOR;
        CScalarMap          m_nCoatRoughness;
        CColorMap           m_oCoatTint;
        BOOL                m_bCoatTinted;
        BOOL                m_bHighlight;

        BOOL                m_bSheen;
        CColorMap           m_oSheenColor;
        CScalarMap          m_nSheenRoughness;

        BOOL                m_bFilm;
        CScalarMap          m_nFilmWeight;
        CScalarMap          m_nFilmThickness;
        CScalarMap          m_nFilmIOR;
        CScalarMap          m_nFilmOver;
        BOOL                m_bFilmOverGiven;

            // The layers' settings at one point.
        struct SAt
        {
            FLT             nTopWeight;         // how much of the top interface there is (0: none)
            FLT             nCoatIOR;
            FLT             nRoughness;         // the top interface's roughness
            BOOL            bFilm;
            FLT             nFilmWeight;
            FLT             nThickness;
            FLT             nFilmIOR;
            FLT             nOver;              // the index under the film
            CColor          oTint;              // what the coat's tint does to the light through it
            CColor          oSheen;             // black: no sheen
            FLT             nSheenRoughness;
        };
        void                Settings( CVector &oIntersect, CObjects *pIntersect, SAt &oAt );
            // The top interface's reflectance in each channel at this cosine.
        void                TopReflectance( const SAt &oAt, FLT nCos, FLT anR[ 3 ] );

    public:
                            DEFINE_MATERIAL( CLayeredMaterial );
        virtual            ~CLayeredMaterial( void );

        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual BOOL        LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal );
        virtual BOOL        LitBySky( void );
        virtual BOOL        Glows( void );
        virtual int         LightSamples( void );
        virtual CColor      GlowEstimate( void );
        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject );
        virtual void        SetColor( CColor &oColor );

            /// The base materials (for tests).
        CMaterialList      &GetBase( void ) { return m_oBase; }

            /// A dielectric interface's reflectance (air to index nIOR) at
            /// this cosine of the angle of incidence, unpolarized: the exact
            /// Fresnel equations.
        static FLT          Reflectance( FLT nCos, FLT nIOR );
            /// A thin film's reflectance at one wavelength: air above, a film
            /// nNanometers thick of index nFilm, a substrate of index nOver.
        static FLT          FilmReflectance( FLT nCos, FLT nFilm, FLT nThickness, FLT nOver, FLT nWavelength );
            /// The same, as linear red, green and blue: the reflectance at
            /// 32 wavelengths, each weighed by how it looks.
        static void         FilmColor( FLT nCos, FLT nFilm, FLT nThickness, FLT nOver, FLT anRGB[ 3 ] );
            /// The share of light a sheen of color white and this roughness
            /// sends back seen at this cosine (its directional albedo).
        static FLT          SheenAlbedo( FLT nCos, FLT nRoughness );
            /// The Charlie sheen's value (times pi, in Ray's units, where a
            /// white diffuse surface is 1) for these cosines.
        static FLT          Sheen( FLT nNDotL, FLT nNDotV, FLT nNDotH, FLT nRoughness );
};

#endif
