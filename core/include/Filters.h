/*************************************************************************
*   CFilters                                                             *
*                                                                        *
*   What a camera's filters, and its white balance, do to the light it   *
*   sees ("filters", "spectrum", "whiteBalance" and "filterCompensation" *
*   on the camera; all off unless given, so a camera without them makes  *
*   exactly the image it always did).                                    *
*                                                                        *
*   A color filter passes each wavelength in its own share (its          *
*   transmission curve): the Kodak Wratten gelatins ("wratten-25"), the  *
*   Schott colored glasses ("schott-og550"), neutral density ("nd" with  *
*   a "density", or "nd-0.9"), color conversion and light balancing      *
*   ("wratten-80a", or "conversion" with a "mired" shift), or a curve of *
*   your own ("custom", a "transmission" of [nanometers, share] pairs).  *
*   The built-in curves are modeled from each filter's published         *
*   50% wavelengths and peak transmission (a cut-off filter as a smooth  *
*   step, a band filter as two), not measured: they get the colors and   *
*   the filter factors about right. A conversion filter's curve is the   *
*   ratio of two black bodies a "mired" apart, which is what it is made  *
*   to be.                                                               *
*                                                                        *
*   Every scene color stands for a spectrum (see RaySpectrum::Basis), so *
*   the camera can see it through the filters two ways ("spectrum"):     *
*                                                                        *
*   "matrix"    (the default) the filters, worked out once over the      *
*               whole range, become one 3 by 3 matrix each sample's      *
*               color is multiplied by. It costs nothing.                *
*   "spectral"  every camera ray is traced as four single wavelengths,   *
*               one from each quarter of the range, and each filter      *
*               passes its own share of each. It costs four rays a       *
*               sample, and gives the same image on average, but what    *
*               depends on the wavelength is filtered by it too: through *
*               a red filter only red light's focus and dispersion show. *
*                                                                        *
*   A filter takes away light; the photographer opens up to make up for  *
*   it by the "filter factor" (1 over the share of white daylight it     *
*   passes, as panchromatic film sees it: a fifth by red, two fifths     *
*   each by green and blue), and so does the camera unless               *
*   "filterCompensation" is false.                                       *
*                                                                        *
*   A filter's "position" is "front" (the default: over the lens) or     *
*   "rear" (a gelatin in a slot behind the lens). A rear filter is a     *
*   plate of glass in the light's path to the film, traced as part of    *
*   the lens, so it moves the focus back by about a third of its         *
*   "thickness" (mm; default 0.1, a gelatin of index 1.53, or 2 for a    *
*   named "glass"); "gap" (mm, default 1) is its distance behind the     *
*   lens's rear element. A camera has at most one.                       *
*                                                                        *
*   A "polarizer" (linear or circular: they make the same picture) is a  *
*   neutral gray of 0.38 to unpolarized light (filter factor 2.6) that   *
*   passes polarized light by its "angle" (degrees, default 0: the       *
*   transmission axis across the picture, turning counterclockwise) and  *
*   "efficiency" (default 0.98): it darkens the sky 90 degrees from the  *
*   sun and takes the glare off water and glass when turned across their *
*   polarization (see Polarizer.h). A camera has at most one.            *
*                                                                        *
*   Two filters spread light over the image instead, once it is traced   *
*   (by the master, so engines and threads agree):                       *
*                                                                        *
*   "star"       a cross screen: each pixel brighter than "threshold"    *
*                (default 1) sends "strength" (default 0.05) of its      *
*                light above it out along "points" streaks (default 4,   *
*                even, 2 to 16) "length" long (a share of the image's    *
*                width, default 0.08), turned "angle" degrees. Each      *
*                streak is a diffraction pattern, so red reaches farther *
*                than blue and its tip fans into color.                  *
*   "diffusion"  a mist or soft-focus glass: "strength" (default 0.2) of *
*                each pixel's light above "threshold" (default 0, all of *
*                it: a softened, lower-contrast picture with glowing     *
*                highlights; a higher threshold blooms only those)       *
*                spreads "radius" wide (default 0.03 of the width).      *
*                                                                        *
*   "whiteBalance" (a light spectrum's name, or a number of kelvin)      *
*   balances the picture for that light instead of D65 daylight, as a    *
*   tungsten film or a digital camera's setting does.                    *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __FILTERS_H__
#define __FILTERS_H__

#include "Globals.h"
#include "Color.h"

#include <string>
#include <vector>

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CFilters
{
    public:
        enum EKind { KIND_COLOR = 0, KIND_STAR = 1, KIND_DIFFUSION = 2, KIND_POLARIZER = 3 };

            // What a polarizer passes of unpolarized light (a filter factor of
            // 2.6, about 1.4 stops), and how nearly it stops light polarized
            // across its axis, by default.
        static constexpr FLT    POLARIZER_TRANSMISSION = 0.38;
        static constexpr FLT    POLARIZER_EFFICIENCY = 0.98;

        struct SFilter
        {
            std::string         strName;            // as the scene file names it
            int                 nKind = KIND_COLOR;
                // A color filter: a built-in curve (an index in the table),
                // or one of these.
            int                 nShape = -1;
            FLT                 nDensity = 0.0;     // "nd"
            FLT                 nMired = 0.0;       // "conversion"
            std::vector<FLT>    anTable;            // "custom": nanometers, share, ...
            BOOL                bRear = FALSE;
            FLT                 nThickness = 0.0;   // rear: mm (0: the default)
            FLT                 nGap = 1.0;         // rear: mm behind the rear element
            std::string         strGlass;           // rear: a named glass, or empty for gelatin
                // A star or diffusion filter.
            int                 nPoints = 4;
            FLT                 nLength = 0.08;
            FLT                 nStrength = 0.0;
            FLT                 nThreshold = 1.0;
            FLT                 nAngle = 0.0;
            FLT                 nRadius = 0.03;
                // A polarizer ("angle" is its transmission axis).
            FLT                 nEfficiency = POLARIZER_EFFICIENCY;
        };

            // The built-in color filters, for the docs and the tests.
        struct SShape
        {
            const char *strName;
            const char *strNote;
            int         nType;                      // EShape
            FLT         nLow, nLowWidth;            // the rising edge's 50% point and width, nm
            FLT         nHigh, nHighWidth;          // the falling edge's
            FLT         nPeak;                      // the most it passes
            FLT         nExtra;                     // mired shift, or the share past the falling edge
        };
        enum EShape { SHAPE_LONG = 0, SHAPE_SHORT, SHAPE_BAND, SHAPE_BAND_TAIL, SHAPE_MIRED, SHAPE_FLAT };
        static const SShape    *GetShapes( int &nCount );

    protected:
        std::vector<SFilter>    m_aoFilters;
        BOOL                    m_bSpectral;        // "spectrum": "spectral"
        BOOL                    m_bCompensate;      // "filterCompensation"
        std::string             m_strBalance;       // "whiteBalance": a light spectrum, or empty
        FLT                     m_nBalanceKelvin;   // or a temperature (0: none)
            // Worked out by Prepare.
        BOOL                    m_bColor;           // any color filter, or a white balance
        FLT                     m_aanMatrix[ 3 ][ 3 ];
        FLT                     m_anScale[ 3 ];     // compensation over the white balance, by channel
        FLT                     m_nFactor;          // the filters' filter factor

        void                    Prepare( void );
        static FLT              ShapeTransmission( const SShape &oShape, FLT nNanometers );
        static FLT              FilterTransmission( const SFilter &oFilter, FLT nNanometers );
        void                    Star( const SFilter &oFilter, std::vector<FLT> &anColors, int nWidth, int nHeight ) const;

    public:
                                CFilters( void );

            /// Whether any of it is on (filters, a white balance or the
            /// spectral mode).
        BOOL                    IsOn( void ) const { return ( ! m_aoFilters.empty() || m_bSpectral || m_nBalanceKelvin > 0.0 || ! m_strBalance.empty() ) ? TRUE : FALSE; }
            /// Whether sample colors are changed (color filters or a white
            /// balance).
        BOOL                    ChangesColor( void ) const { return m_bColor; }
            /// Whether camera rays go as single wavelengths ("spectral").
        BOOL                    IsSpectral( void ) const { return m_bSpectral; }
        const std::vector<SFilter> &GetFilters( void ) const { return m_aoFilters; }
            /// The share of each wavelength every color filter together
            /// passes.
        FLT                     Transmission( FLT nNanometers ) const;
            /// The color filters' filter factor (1: none), and how many
            /// stops that is.
        FLT                     GetFactor( void ) const { return m_nFactor; }
            /// A sample's color seen through the filters, in the matrix mode.
        CColor                  Filter( const CColor &oColor ) const;
            /// In the spectral mode, what a wavelength of a sample of color c
            /// adds to the pixel: anFactor[ i ] * sum of anBasis[ j ] * c[ j ].
        void                    SpectralFactors( FLT nNanometers, FLT anFactor[ 3 ], FLT anBasis[ 3 ] ) const;
            /// The plate a rear filter puts behind the lens: FALSE if there
            /// is none.
        BOOL                    GetRearPlate( FLT &nThickness, FLT &nGap, std::string &strGlass ) const;
            /// The polarizer, if there is one: its axis in degrees from the
            /// picture's horizontal (counterclockwise) and its efficiency.
        BOOL                    GetPolarizer( FLT &nAngle, FLT &nEfficiency ) const;
            /// Whether a star or diffusion filter needs the whole image.
        BOOL                    NeedsWholeImage( void ) const;
            /// Spreads the light of an image of linear colors (red, green and
            /// blue for each pixel, row by row) in place, as the star and
            /// diffusion filters do, in their order.
        void                    Apply( std::vector<FLT> &anColors, int nWidth, int nHeight ) const;
            /// What the filters are, for --describe.
        std::string             Describe( void ) const;

            /// A light's or a glow's "spectrum" (a name from RaySpectrum)
            /// and, for "blackbody", its "kelvin": nLight -1 if none. FALSE,
            /// with RayJson::Fail, if bad. The color is what to multiply
            /// the light by.
        static BOOL             ReadSpectrum( const IASLib::CJsonNode &oNode, int &nLight, FLT &nKelvin, CColor &oColor );
        static void             WriteSpectrum( IASLib::CObjectNode &oNode, int nLight, FLT nKelvin );

            /// Writes its fields into the camera's object.
        void                    ToJson( IASLib::CObjectNode &oCamera ) const;
            /// Reads its fields from the camera's object; FALSE, with
            /// RayJson::Fail, if one is bad.
        BOOL                    FromJson( const IASLib::CJsonNode &oCamera );
};

#endif // __FILTERS_H__
