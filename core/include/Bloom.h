/*************************************************************************
*   CBloom                                                               *
*                                                                        *
*   The glow round bright lights in a photograph ("bloom" on the         *
*   camera): light scattered in the lens and the film or sensor spreads  *
*   a little of a bright area's light over its surroundings, so a lamp,  *
*   a neon tube or the sun on chrome wears a soft halo in the image.     *
*                                                                        *
*   Once the image is traced, the light of each pixel above "threshold"  *
*   (in each of red, green and blue; default 1, where the image would    *
*   clip; 0 spreads every pixel's light) is spread: "strength" of it (0  *
*   to 1; default 0, off) moves into two Gaussians, three fifths into    *
*   one a quarter of "radius" wide and two fifths into one "radius"      *
*   wide (the wider one's sigma, as a share of the image's width;        *
*   default 0.02), so the halo is bright close in and fades far out, and *
*   the image's light is kept. It works on the linear colors, before     *
*   the color model, so it goes with any color model (and comes before   *
*   a film's own spread and grain).                                      *
*                                                                        *
*   It needs the whole image, so the master applies it once every tile   *
*   is in: networked engines and threads give the same image.            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __BLOOM_H__
#define __BLOOM_H__

#include "Globals.h"

#include <vector>

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CBloom
{
    protected:
        FLT                 m_nStrength;
        FLT                 m_nRadius;
        FLT                 m_nThreshold;

    public:
                            CBloom( void ) : m_nStrength( 0.0 ), m_nRadius( 0.02 ), m_nThreshold( 1.0 ) {}

        BOOL                IsOn( void ) const { return ( m_nStrength > 0.0 ) ? TRUE : FALSE; }
        FLT                 GetStrength( void ) const { return m_nStrength; }
        FLT                 GetRadius( void ) const { return m_nRadius; }
        FLT                 GetThreshold( void ) const { return m_nThreshold; }
        void                Set( FLT nStrength, FLT nRadius, FLT nThreshold )
                            { m_nStrength = nStrength; m_nRadius = nRadius; m_nThreshold = nThreshold; }

            /// Spreads the bright light of an image of linear colors (red,
            /// green and blue for each pixel, row by row) in place.
        void                Apply( std::vector<FLT> &anColors, int nWidth, int nHeight ) const;

        void                ToJson( IASLib::CObjectNode &oNode ) const;
            /// Reads its settings from an object; FALSE, with RayJson::Fail,
            /// if one is bad.
        BOOL                FromJson( const IASLib::CJsonNode &oNode );
};

#endif // __BLOOM_H__
