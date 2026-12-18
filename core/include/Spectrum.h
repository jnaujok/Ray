/*************************************************************************
*   RaySpectrum                                                          *
*                                                                        *
*   Light as a spectrum, for dispersion traced wavelength by wavelength  *
*   (a camera's "dispersion": "spectral"). Where white light would split *
*   into colors (dispersive glass, a chromatic lens), it splits instead  *
*   into four rays at single wavelengths, one from each quarter of the   *
*   visible range, all at the same place in their quarters: where comes  *
*   from which of its pixel's samples the ray is                         *
*   (CRay::WavelengthOffset), so a pixel's samples take one each of as   *
*   many                                                                 *
*   strata. What each sees is weighed by how a wavelength looks: the CIE *
*   1931 color matching functions (Wyman, Sloan and Shirley's 2013 fit), *
*   turned to linear sRGB, and scaled so an even spread of wavelengths   *
*   adds up to exactly white. Over a pixel's samples the wavelengths     *
*   spread evenly over the range, so a prism fans light into a smooth    *
*   rainbow instead of three bars.                                       *
*                                                                        *
*   sRGB can't show the purest spectral colors, so the weights go below  *
*   zero in places (red, between about 440 and 540 nm); averaged over a  *
*   pixel they come out right, and the color model clips what is left.   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SPECTRUM_H__
#define __SPECTRUM_H__

#include "Globals.h"

#include <string>

namespace RaySpectrum
{
        // The range traced, in nanometers.
    const FLT   SHORTEST = 380.0;
    const FLT   LONGEST = 720.0;
        // How many rays a split makes: one in each part of the range. Four,
        // all at the same place in their parts, give a far smoother result
        // than three (a quarter of three's grain in red, a fifth in green)
        // for a third more rays.
    const int   PARTS = 4;

        /// How a wavelength (in nanometers) looks, as linear red, green and
        /// blue, scaled so their average over the range is 1 each.
    void        Weights( FLT nNanometers, FLT anRGB[ 3 ] );
        /// The fit's average red, green and blue over the range, which
        /// Weights divides by (for the GPU backend).
    void        Averages( double adAverage[ 3 ] );
        /// The wavelength of part nPart (0 to PARTS - 1) of a split, at
        /// nWhere (0 up to 1) evenly across that part.
    FLT         PartWavelength( int nPart, FLT nWhere );
        /// The wavelength (in nanometers) part nPart of a split takes at
        /// nWhere (0 up to 1), and its weights.
    void        PartWeights( int nPart, FLT nWhere, FLT &nNanometers, FLT anRGB[ 3 ] );

        // Light spectra (a light's or a glow's "spectrum"). Colors are
        // white-balanced to CIE D65: a light of that spectrum is white, and
        // what any other gives is its spectrum's color under that balance
        // (each of red, green and blue as the spectrum's share over D65's),
        // scaled so its luminance is 1, so a spectrum changes a light's
        // color, never its brightness.
    enum ELight { LIGHT_D65 = 0, LIGHT_E, LIGHT_A, LIGHT_BLACKBODY, LIGHT_CANDLE, LIGHT_TUNGSTEN, LIGHT_PHOTOFLOOD,
                  LIGHT_FLASH, LIGHT_SODIUM_LOW, LIGHT_SODIUM_HIGH, LIGHT_MERCURY, LIGHT_FLUORESCENT, LIGHT_LED,
                  LIGHT_NEON, LIGHT_ARGON_MERCURY, LIGHT_COUNT };
        /// A light spectrum's name in scene files ("d65", "tungsten", ...)
        /// and what it is.
    const char *LightName( int nLight );
    const char *LightNote( int nLight );
        /// The light spectrum of that name, or -1.
    int         LightByName( const std::string &strName );
        /// A light spectrum's relative power at a wavelength; nKelvin is
        /// the temperature of LIGHT_BLACKBODY.
    FLT         LightPower( int nLight, FLT nKelvin, FLT nNanometers );
        /// A black body's relative power at a wavelength (Planck's law).
    FLT         Blackbody( FLT nKelvin, FLT nNanometers );
        /// CIE D65 at a wavelength, scaled so its average over the range is
        /// 1 (the CIE's table, 10 nm apart, between its rows in a line).
    FLT         D65( FLT nNanometers );
        /// The linear color of a light spectrum, white-balanced to D65 and
        /// scaled to luminance 1.
    void        LightColor( int nLight, FLT nKelvin, FLT anRGB[ 3 ] );

        // RGB to spectrum: a color (r, g, b) stands for the spectrum
        // D65(l) * ( r B0(l) + g B1(l) + b B2(l) ), from three smooth bands
        // (blue, green and red, adding up to 1 at every wavelength) mixed so
        // that the spectrum seen again gives exactly (r, g, b) back. White
        // is D65 itself, and the step from color to spectrum and back is
        // linear, so a filter's effect on any color is a 3 by 3 matrix:
        // what the camera's "matrix" mode uses, and what its "spectral" mode
        // gets on average.
        /// The bands at a wavelength (B0, B1 and B2).
    void        Basis( FLT nNanometers, FLT anBasis[ 3 ] );
        /// What a wavelength of that spectrum adds to each of red, green and
        /// blue, before multiplying by its power: the weights over D65's
        /// average weighted power (so with Basis, a color comes back as
        /// itself on average over the range).
    void        BalancedWeights( FLT nNanometers, FLT anRGB[ 3 ] );
        /// The luminance of a linear color.
    inline FLT  Luminance( FLT nR, FLT nG, FLT nB ) { return ( 0.2126 * nR ) + ( 0.7152 * nG ) + ( 0.0722 * nB ); }
        /// How many steps the range is summed in, and the wavelength of the
        /// middle of one.
    const int   STEPS = 680;
    inline FLT  StepWavelength( int nStep ) { return SHORTEST + ( ( ( (FLT)nStep + 0.5 ) / (FLT)STEPS ) * ( LONGEST - SHORTEST ) ); }
        // Spectral sensitivities of photographic emulsions and electronic
        // pickups, relative (their peak about 1). A film layer or a tube is
        // exposed by the scene's colors through SensitivityWeights: how much
        // of each of red, green and blue it takes in, from the spectrum
        // each color stands for (Basis, under D65), scaled to add up to 1
        // (so white daylight exposes it as fully as any other).
    enum ESensitivity { SENSITIVITY_NONE = 0,   // a stock's own red, green and blue mix
                        SENSITIVITY_IODIDE,     // silver iodide: the daguerreotype, violet and blue to about 480 nm
                        SENSITIVITY_COLLODION,  // wet collodion (iodide and bromide), to about 510 nm
                        SENSITIVITY_BLUE,       // a gelatin dry plate (bromide), blue to about 520 nm
                        SENSITIVITY_ORTHO,      // orthochromatic: blue and green, blind past about 590 nm
                        SENSITIVITY_PAN,        // panchromatic: to about 660 nm, with a dip near 500
                        SENSITIVITY_COLOR_BLUE, // a color film's three layers
                        SENSITIVITY_COLOR_GREEN,
                        SENSITIVITY_COLOR_RED,
                        SENSITIVITY_IMAGE_ORTHICON,// an image orthicon's S-10 photocathode: blue-rich, to about 650 nm
                        SENSITIVITY_VIDICON,    // antimony trisulfide: broad, near the eye's, rich in red
                        SENSITIVITY_PLUMBICON,  // lead oxide: strongest about 500 nm, weak in red past 620
                        SENSITIVITY_COUNT };
        /// A sensitivity's relative response at a wavelength.
    FLT         Sensitivity( int nSensitivity, FLT nNanometers );
        /// Its weights on red, green and blue, adding up to 1.
    void        SensitivityWeights( int nSensitivity, FLT anRGB[ 3 ] );
}

#endif // __SPECTRUM_H__
