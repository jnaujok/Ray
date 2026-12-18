#include "Globals.h"

#include "FilmColorModel.h"
#include "SrgbColorModel.h"
#include "ImageFile.h"
#include "Color.h"
#include "SceneJson.h"
#include "Spectrum.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace
{
        // 2026-alpha-0.29.10: Polaroid's instant prints. Frames from the films'
        // published picture and print sizes; the rest (cast, marks, fading) are
        // representative values chosen to look like prints of the time, not
        // measurements.
    const CFilmColorModel::SInstant s_oPolacolor =         // 100-series pack: 95 x 73 mm on a 108 x 83 mm print
    {
        { 6.5, 6.5, 4.0, 6.0 }, { 0.80, 0.80, 0.77 }, { 0.92, 0.90, 0.82 }, { 1.10, 0.97, 0.93 },
        0, 0.035, 0.020, 0.55, 7.0, 0.35, { 0.04, 0.10, 0.08 }, 0.030
    };
    const CFilmColorModel::SInstant s_oPack107 =           // the same pack, black and white
    {
        { 6.5, 6.5, 4.0, 6.0 }, { 0.80, 0.80, 0.78 }, { 0.90, 0.89, 0.84 }, { 1.0, 1.0, 1.0 },
        0, 0.030, 0.015, 0.50, 6.0, 0.35, { 0.03, 0.03, 0.03 }, 0.020
    };
    const CFilmColorModel::SInstant s_oPack87 =            // 80-series square pack: 73 x 73 mm on 83 x 86 mm
    {
        { 5.0, 5.0, 4.5, 8.5 }, { 0.80, 0.80, 0.78 }, { 0.90, 0.89, 0.84 }, { 1.0, 1.0, 1.0 },
        3, 0.030, 0.015, 0.50, 6.0, 0.35, { 0.03, 0.03, 0.03 }, 0.020
    };
    const CFilmColorModel::SInstant s_oRoll20 =            // Swinger roll film: 73 x 55 mm on 83 x 64 mm
    {
        { 5.0, 5.0, 4.5, 4.5 }, { 0.78, 0.78, 0.76 }, { 0.88, 0.87, 0.81 }, { 1.0, 1.0, 1.0 },
        0, 0.045, 0.030, 0.65, 6.0, 0.45, { 0.05, 0.05, 0.05 }, 0.035
    };
    const CFilmColorModel::SInstant s_oSx70 =              // integral: 79 x 79 mm on an 88 x 107 mm print, the pod below
    {
        { 4.5, 4.5, 6.0, 22.0 }, { 0.86, 0.86, 0.84 }, { 0.90, 0.86, 0.74 }, { 0.92, 1.02, 1.00 },
        3, 0.030, 0.012, 0.45, 5.0, 0.0, { 0.10, 0.06, 0.03 }, 0.035
    };

        // The Kodak films flown on Apollo, then historic emulsions from the
        // daguerreotype on (approximate; see the header).
    const CFilmColorModel::SStock s_aoStocks[] =
    {
        { "ektachrome-ms", "Kodak Ektachrome MS (SO-368), ISO 64 color reversal: Apollo's workhorse",
          TRUE, 64.0,
          { { 0.92, 0.08, 0.00 }, { 0.05, 0.89, 0.06 }, { 0.00, 0.04, 0.96 } },
          { 1.75, 1.80, 1.85 }, 0.18, 3.30, 0.80, 0.011,
          0.10, 0.015, 0.030, 0.250, { 1.00, 0.45, 0.15 },
          RaySpectrum::SENSITIVITY_NONE, CFilmColorModel::TONE_NEUTRAL, 0.1, 0.88, "1968" },
        { "ektachrome-ef", "Kodak Ektachrome EF (SO-168), ISO 160 color reversal for low light",
          TRUE, 160.0,
          { { 0.90, 0.10, 0.00 }, { 0.06, 0.87, 0.07 }, { 0.00, 0.05, 0.95 } },
          { 1.65, 1.70, 1.70 }, 0.22, 3.20, 0.82, 0.015,
          0.12, 0.020, 0.040, 0.300, { 1.00, 0.45, 0.15 },
          RaySpectrum::SENSITIVITY_NONE, CFilmColorModel::TONE_NEUTRAL, 0.1, 0.88, "1968" },
        { "panatomic-x", "Kodak Panatomic-X (3400), ISO 80 fine-grain black and white, as a print",
          FALSE, 80.0,
          { { 0.22, 0.60, 0.18 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.55, 1.55, 1.55 }, 0.10, 2.40, 0.75, 0.006,
          0.06, 0.010, 0.015, 0.150, { 1.00, 1.00, 1.00 },
          RaySpectrum::SENSITIVITY_NONE, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.82, "1933" },
        { "high-speed-2485", "Kodak High Speed Recording (2485), ISO 6000 black and white, as a print",
          FALSE, 6000.0,
          { { 0.40, 0.45, 0.15 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.25, 1.25, 1.25 }, 0.20, 2.00, 0.80, 0.045,
          0.20, 0.030, 0.080, 0.400, { 1.00, 1.00, 1.00 },
          RaySpectrum::SENSITIVITY_NONE, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.82, "1968" },
        { "daguerreotype", "Daguerreotype: a silvered copper plate fumed with iodine, ISO about 0.002 (minutes in sunlight), "
          "blue- and violet-sensitive, a direct positive of silver-mercury highlights on a dark mirror",
          FALSE, 0.002,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.60, 1.60, 1.60 }, 0.06, 2.00, 0.85, 0.001,
          0.03, 0.015, 0.0, 0.0, { 0.0, 0.0, 0.0 },
          RaySpectrum::SENSITIVITY_IODIDE, CFilmColorModel::TONE_DAGUERREOTYPE, 60.0, 0.90, "1839" },
        { "ambrotype", "Ambrotype: a wet collodion negative on glass, backed in black so it shows as a positive, ISO about 1, "
          "blue-sensitive",
          FALSE, 1.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.25, 1.25, 1.25 }, 0.08, 1.80, 0.80, 0.003,
          0.04, 0.020, 0.010, 0.200, { 1.0, 1.0, 1.0 },
          RaySpectrum::SENSITIVITY_COLLODION, CFilmColorModel::TONE_AMBROTYPE, 10.0, 0.85, "1854" },
        { "tintype", "Tintype: wet collodion on black-japanned iron, ISO about 1, blue-sensitive, a direct positive in creams "
          "and browns",
          FALSE, 1.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.10, 1.10, 1.10 }, 0.10, 1.60, 0.80, 0.004,
          0.05, 0.020, 0.0, 0.0, { 0.0, 0.0, 0.0 },
          RaySpectrum::SENSITIVITY_COLLODION, CFilmColorModel::TONE_TINTYPE, 10.0, 0.85, "1856" },
        { "collodion", "Wet collodion glass negative, ISO about 1, blue-sensitive, printed on albumen paper",
          FALSE, 1.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.50, 1.50, 1.50 }, 0.08, 2.20, 0.80, 0.003,
          0.04, 0.020, 0.010, 0.200, { 1.0, 1.0, 1.0 },
          RaySpectrum::SENSITIVITY_COLLODION, CFilmColorModel::TONE_ALBUMEN, 10.0, 0.85, "1851" },
        { "dry-plate", "Gelatin dry plate, ISO about 10, blue-sensitive (\"ordinary\"), printed on gelatin silver paper",
          FALSE, 10.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.50, 1.50, 1.50 }, 0.10, 2.30, 0.78, 0.010,
          0.06, 0.020, 0.030, 0.300, { 1.0, 1.0, 1.0 },
          RaySpectrum::SENSITIVITY_BLUE, CFilmColorModel::TONE_WARM, 1.0, 0.80, "1880" },
        { "verichrome", "Kodak Verichrome roll film, ISO 50, orthochromatic: blind to red",
          FALSE, 50.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.45, 1.45, 1.45 }, 0.10, 2.30, 0.76, 0.016,
          0.08, 0.015, 0.030, 0.200, { 1.0, 1.0, 1.0 },
          RaySpectrum::SENSITIVITY_ORTHO, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.80, "1931" },
        { "super-xx", "Kodak Super-XX, ISO 100 panchromatic, the stock of Citizen Kane's deep focus",
          FALSE, 100.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.50, 1.50, 1.50 }, 0.10, 2.40, 0.76, 0.020,
          0.08, 0.015, 0.030, 0.200, { 1.0, 1.0, 1.0 },
          RaySpectrum::SENSITIVITY_PAN, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.80, "1940" },
        { "tri-x", "Kodak Tri-X, ISO 400 panchromatic, coarse-grained",
          FALSE, 400.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.60, 1.60, 1.60 }, 0.12, 2.40, 0.76, 0.025,
          0.10, 0.020, 0.040, 0.250, { 1.0, 1.0, 1.0 },
          RaySpectrum::SENSITIVITY_PAN, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.80, "1954" },
        { "kodachrome-25", "Kodak Kodachrome 25, ISO 25 color reversal, fine-grained and saturated",
          TRUE, 25.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.90, 1.95, 1.95 }, 0.15, 3.60, 0.85, 0.007,
          0.08, 0.012, 0.025, 0.250, { 1.00, 0.45, 0.15 },
          RaySpectrum::SENSITIVITY_COLOR_RED, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.88, "1974" },
            // 2026-alpha-0.29.9: the slide film of large-format landscape work from 1990 on,
            // steeper and more saturated than Kodachrome, with poor reciprocity past a second
            // (approximate, from Fujifilm's data sheet: RMS granularity 9, Dmax about 3.8).
        { "velvia-50", "Fujichrome Velvia 50 (RVP), ISO 50 color reversal, high contrast and saturation",
          TRUE, 50.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 2.15, 2.20, 2.20 }, 0.15, 3.80, 0.90, 0.007,
          0.07, 0.010, 0.020, 0.200, { 1.00, 0.45, 0.15 },
          RaySpectrum::SENSITIVITY_COLOR_RED, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.85, "1990" },
            // 2026-alpha-0.38.4.20: Technicolor's three-strip process (Process 4), 1932 to
            // 1955. A beam-splitting prism behind the lens exposed three black and white
            // negatives at once, one through a green filter and a red and blue pair
            // in a bipack, each a clean separation; prints were made by dye transfer
            // (imbibition), cyan, magenta and yellow dyes soaked from relief matrices
            // into a blank carrying a faint silver key image. Hence the look: deep,
            // pure reds and greens, clean whites, dense shadows and almost no grain.
            // Approximate: the camera's speed was about ASA 5 in 1935 and 8 to 12 by
            // the late 1930s; the curves are a dye-transfer print's.
        { "technicolor", "Technicolor three-strip (Process 4, 1932 to 1955), ISO 8, printed by dye transfer: deep, pure reds "
          "and greens, dense shadows, almost grainless",
          TRUE, 8.0,
          { { 0.97, 0.03, 0.00 }, { 0.02, 0.96, 0.02 }, { 0.00, 0.03, 0.97 } },
          { 2.30, 2.20, 2.10 }, 0.06, 3.20, 0.72, 0.003,
          0.06, 0.010, 0.020, 0.200, { 1.00, 0.45, 0.15 },
          RaySpectrum::SENSITIVITY_NONE, CFilmColorModel::TONE_NEUTRAL, 1.0, 0.90, "1932", NULL, 0.20 },
            // 2026-alpha-0.29.10: Polaroid instant films, positives on paper (or, for SX-70,
            // seen through the integral film's window). Speeds are Polaroid's; the curves
            // are steep over a short range (about two stops of latitude either way), with
            // soft blacks, and the dyes' diffusion softens the picture (irradiation).
        { "polacolor", "Polaroid Polacolor (Type 108, 1963), ISO 75 peel-apart color print: muted, leaning to cyan, "
          "warm highlights, soft blacks",
          TRUE, 75.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.45, 1.40, 1.35 }, 0.10, 1.70, 0.72, 0.004,
          0.30, 0.040, 0.0, 0.0, { 0.0, 0.0, 0.0 },
          RaySpectrum::SENSITIVITY_COLOR_RED, CFilmColorModel::TONE_NEUTRAL, 0.5, 0.80, "1963", &s_oPolacolor },
        { "type-107", "Polaroid Type 107 (1959; the 107C pack, 1964), ISO 3000 peel-apart black and white print",
          FALSE, 3000.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.70, 1.70, 1.70 }, 0.06, 1.55, 0.70, 0.008,
          0.25, 0.030, 0.0, 0.0, { 0.0, 0.0, 0.0 },
          RaySpectrum::SENSITIVITY_PAN, CFilmColorModel::TONE_NEUTRAL, 0.5, 0.80, "1959", &s_oPack107 },
        { "type-87", "Polaroid Type 87 (1971), ISO 3000 square peel-apart black and white print for the 80-series cameras",
          FALSE, 3000.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.70, 1.70, 1.70 }, 0.06, 1.55, 0.70, 0.008,
          0.25, 0.030, 0.0, 0.0, { 0.0, 0.0, 0.0 },
          RaySpectrum::SENSITIVITY_PAN, CFilmColorModel::TONE_NEUTRAL, 0.5, 0.80, "1971", &s_oPack87 },
        { "type-20", "Polaroid Type 20 (1965), the Swinger's black and white roll film, a wallet-sized print "
          "(ISO 3000, approximate)",
          FALSE, 3000.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.80, 1.80, 1.80 }, 0.08, 1.45, 0.70, 0.010,
          0.30, 0.040, 0.0, 0.0, { 0.0, 0.0, 0.0 },
          RaySpectrum::SENSITIVITY_PAN, CFilmColorModel::TONE_NEUTRAL, 0.5, 0.80, "1965", &s_oRoll20 },
        { "sx-70", "Polaroid SX-70 (1972), ISO 150 integral color print, developing in the light in its white frame: "
          "soft and warm",
          TRUE, 150.0,
          { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } },
          { 1.40, 1.45, 1.40 }, 0.16, 1.65, 0.78, 0.004,
          0.35, 0.050, 0.0, 0.0, { 0.0, 0.0, 0.0 },
          RaySpectrum::SENSITIVITY_COLOR_RED, CFilmColorModel::TONE_NEUTRAL, 0.5, 0.80, "1972", &s_oSx70 },
    };

        // How black and white images are shown.
    const CFilmColorModel::STone s_aoTones[] =
    {
        { "neutral",       "a neutral print or slide",                                   { 0.0, 0.0, 0.0 },       { 1.0, 1.0, 1.0 } },
        { "warm",          "warm-tone gelatin silver paper",                             { 0.010, 0.008, 0.006 }, { 0.95, 0.93, 0.87 } },
        { "sepia",         "toned in sepia: brown silver sulfide",                       { 0.035, 0.018, 0.008 }, { 0.95, 0.90, 0.78 } },
        { "selenium",      "toned in selenium: purple-brown blacks",                     { 0.020, 0.012, 0.018 }, { 0.96, 0.95, 0.92 } },
        { "platinum",      "a platinum print: soft, warm grays on matte paper",          { 0.030, 0.027, 0.022 }, { 0.93, 0.91, 0.86 } },
        { "cyanotype",     "a cyanotype: Prussian blue",                                 { 0.004, 0.030, 0.120 }, { 0.93, 0.95, 0.97 } },
        { "albumen",       "an albumen print: purple-brown on yellowed egg-white paper", { 0.040, 0.020, 0.014 }, { 0.88, 0.80, 0.62 } },
        { "daguerreotype", "a daguerreotype: silver-mercury highlights on a dark mirror", { 0.030, 0.034, 0.042 }, { 0.78, 0.77, 0.72 } },
        { "ambrotype",     "an ambrotype: cream silver against its black backing",       { 0.020, 0.018, 0.016 }, { 0.80, 0.76, 0.64 } },
        { "tintype",       "a tintype: cream and brown on black-japanned iron",          { 0.035, 0.028, 0.022 }, { 0.70, 0.63, 0.50 } },
    };

        // A grain value for a pixel and layer: a normal deviate from a hash,
        // the same on every run.
    uint64_t Mix( uint64_t nValue )
    {
        nValue ^= nValue >> 30;
        nValue *= 0xbf58476d1ce4e5b9ull;
        nValue ^= nValue >> 27;
        nValue *= 0x94d049bb133111ebull;
        nValue ^= nValue >> 31;
        return nValue;
    }

    double Normal( int nSeed, int nX, int nY, int nLayer )
    {
        uint64_t nHash = Mix( Mix( Mix( Mix( (uint64_t)(uint32_t)nSeed ) ^ (uint64_t)(uint32_t)nX ) ^ (uint64_t)(uint32_t)nY ) ^
                              (uint64_t)(uint32_t)nLayer );
        double   dU = ( (double)( nHash >> 11 ) + 0.5 ) / 9007199254740992.0;
        double   dV = ( (double)( Mix( nHash ) >> 11 ) + 0.5 ) / 9007199254740992.0;

        return sqrt( -2.0 * log( dU ) ) * cos( 2.0 * 3.14159265358979323846 * dV );
    }
}

double CFilmColorModel::Deviate( int nSeed, int nX, int nY, int nLayer )
{
    return Normal( nSeed, nX, nY, nLayer );
}

const CFilmColorModel::SStock *CFilmColorModel::GetStocks( int &nCount )
{
    nCount = (int)( sizeof( s_aoStocks ) / sizeof( s_aoStocks[ 0 ] ) );
    return s_aoStocks;
}

const CFilmColorModel::STone *CFilmColorModel::GetTones( int &nCount )
{
    nCount = (int)( sizeof( s_aoTones ) / sizeof( s_aoTones[ 0 ] ) );
    return s_aoTones;
}

    // The scene's names for a print's layers (SetPrintLayer's order).
static const char *const s_astrPrintLayers[ 4 ] = { "cyan", "magenta", "yellow", "key" };
    // The lab's processes (2026-alpha-0.38.4.22.2): each setting, its range
    // and its default (off).
struct SLabSetting { const char *strName; FLT nLow; FLT nHigh; FLT nOff; };
static const SLabSetting s_aoLab[ 7 ] = {
    { "flash", 0.0, 1.0, 0.0 },
    { "printerRed", 0.0, 50.0, 25.0 }, { "printerGreen", 0.0, 50.0, 25.0 }, { "printerBlue", 0.0, 50.0, 25.0 },
    { "bleachBypass", 0.0, 1.0, 0.0 }, { "enr", 0.0, 1.0, 0.0 }, { "cross", 0.0, 1.0, 0.0 } };

FLT *CFilmColorModel::LabSetting( int nIndex )
{
    switch ( nIndex )
    {
        case 0: return &m_nFlash;
        case 1: case 2: case 3: return &m_anPrinterLights[ nIndex - 1 ];
        case 4: return &m_nBleachBypass;
        case 5: return &m_nEnr;
        default: return &m_nCross;
    }
}

FLT CFilmColorModel::LabValue( int nIndex ) const
{
    return *const_cast<CFilmColorModel *>( this )->LabSetting( nIndex );
}

CFilmColorModel::CFilmColorModel( void ) :
    m_strStock( s_aoStocks[ 0 ].strName ),
    m_pStock( &s_aoStocks[ 0 ] ),
    m_nIso( 0.0 ),
    m_nShutter( 1.0 / 250.0 ),
    m_nFStop( 11.0 ),
    m_bLensStop( FALSE ),
    m_nWorkingStop( 11.0 ),
    m_nWidth( 55.0 ),
    m_nGrain( 1.0 ),
    m_nSpread( 1.0 ),
    m_nSeed( 0 ),
    m_nTone( -1 ),
    m_nDevelopment( 1.0 ),
    m_bReciprocity( TRUE ),
    m_nAge( 0.0 ),
    m_bFrame( TRUE ),
    m_nProcessing( 1.0 ),
    m_nKeyScale( 1.0 ),
    m_nFlash( 0.0 ),
    m_nBleachBypass( 0.0 ),
    m_nEnr( 0.0 ),
    m_nCross( 0.0 )
{
    m_anDyes[ 0 ] = m_anDyes[ 1 ] = m_anDyes[ 2 ] = 1.0;
    m_anPrinterLights[ 0 ] = m_anPrinterLights[ 1 ] = m_anPrinterLights[ 2 ] = 25.0;
    SetStock( s_aoStocks[ 0 ].strName );
}

BOOL CFilmColorModel::SetStock( const char *strName )
{
    int             nCount;
    const SStock   *aoStocks = GetStocks( nCount );

    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( strcmp( aoStocks[ nIndex ].strName, strName ) == 0 )
        {
            m_pStock = &aoStocks[ nIndex ];
            m_strStock = strName;

                // The layers' weights on red, green and blue: the stock's
                // own, or from its spectral curves.
            const SStock &oStock = *m_pStock;

            for ( int nLayer = 0; nLayer < 3; nLayer++ )
            {
                int nCurve = oStock.nSensitivity;

                if ( nCurve != RaySpectrum::SENSITIVITY_NONE && oStock.bColor )
                    nCurve = ( nLayer == 0 ) ? RaySpectrum::SENSITIVITY_COLOR_RED :
                             ( ( nLayer == 1 ) ? RaySpectrum::SENSITIVITY_COLOR_GREEN : RaySpectrum::SENSITIVITY_COLOR_BLUE );
                if ( nCurve == RaySpectrum::SENSITIVITY_NONE || ( nLayer > 0 && ! oStock.bColor ) )
                {
                    for ( int nChannel = 0; nChannel < 3; nChannel++ )
                        m_aanSensitivity[ nLayer ][ nChannel ] = oStock.anSensitivity[ nLayer ][ nChannel ];
                }
                else
                    RaySpectrum::SensitivityWeights( nCurve, m_aanSensitivity[ nLayer ] );
            }
            return TRUE;
        }
    }
    return FALSE;
}

FLT CFilmColorModel::ExposureFactor( void ) const
{
    FLT nIso = ( m_nIso > 0.0 ) ? m_nIso : m_pStock->nIso;

    FLT nStop = m_bLensStop ? m_nWorkingStop : m_nFStop;

    return 256.0 * m_nShutter * nIso / ( nStop * nStop ) * ReciprocityFactor();
}

FLT CFilmColorModel::ReciprocityFactor( void ) const
{
        // Schwarzschild: past the stock's time t0 an exposure of time t acts
        // as one of t0 (t / t0)^p, p < 1.
    FLT nTime = m_pStock->nReciprocityTime;

    if ( ! m_bReciprocity || ! ( nTime > 0.0 ) || ! ( m_nShutter > nTime ) )
        return 1.0;
    return (FLT)pow( (double)( m_nShutter / nTime ), (double)m_pStock->nSchwarzschild - 1.0 );
}

void CFilmColorModel::LayerExposures( const CColor &oColor, FLT anExposure[ 3 ] ) const
{
    CColor  oSource( oColor );
    FLT     anRGB[ 3 ] = { oSource.GetR(), oSource.GetG(), oSource.GetB() };
    FLT     nFactor = ExposureFactor();
    int     nLayers = m_pStock->bColor ? 3 : 1;

    for ( int nLayer = 0; nLayer < 3; nLayer++ )
    {
        FLT nSum = 0.0;

        if ( nLayer < nLayers )
        {
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                if ( anRGB[ nChannel ] > 0.0 )
                    nSum += m_aanSensitivity[ nLayer ][ nChannel ] * anRGB[ nChannel ];
            }
        }
        anExposure[ nLayer ] = nSum * nFactor;
    }

        // The lab (2026-alpha-0.38.4.22.2). Printer lights: each point a
        // printer light is raised over the lab's neutral 25 prints that
        // layer 0.025 log exposure denser (12 points a stop), darkening its
        // color. Pre-flashing: a faint even exposure before the picture,
        // lifting the shadows and lowering their contrast.
    for ( int nLayer = 0; nLayer < nLayers; nLayer++ )
    {
        if ( nLayers == 3 && m_anPrinterLights[ nLayer ] != 25.0 )
            anExposure[ nLayer ] *= (FLT)pow( 10.0, -0.025 * (double)( m_anPrinterLights[ nLayer ] - 25.0 ) );
        if ( m_nFlash > 0.0 )
            anExposure[ nLayer ] += m_nFlash * 0.18;
    }
}

FLT CFilmColorModel::Density( int nLayer, FLT nExposure ) const
{
        // A logistic curve in the logarithm of exposure, falling from the
        // maximum density to the base (a positive: a slide, or a print of a
        // negative), as steep as the layer's gamma where it is steepest,
        // and through the mid density at mid gray.
    const SStock   &oStock = *m_pStock;
    double          dRange = (double)( oStock.nMaxDensity - oStock.nMinDensity );
    double          dGamma = (double)oStock.anGamma[ ( nLayer >= 0 && nLayer < 3 ) ? nLayer : 0 ];

    if ( m_nDevelopment != 1.0 )
        dGamma *= (double)m_nDevelopment;

    double          dShift = 0.0;

    if ( m_nCross > 0.0 && oStock.bColor && nLayer >= 0 && nLayer < 3 )
    {
            // Cross-processing: a slide film developed in a negative's
            // chemistry (E-6 in C-41) comes out steep and garish, each layer
            // by its own amount; printed, the highlights go yellow-green and
            // the shadows blue-cyan. Representative, not measured.
        static const double s_adGamma[ 3 ] = { 0.30, 0.22, 0.10 };
        static const double s_adShift[ 3 ] = { 0.02, 0.06, -0.12 };

        dGamma *= 1.0 + (double)m_nCross * s_adGamma[ nLayer ];
        dShift = (double)m_nCross * s_adShift[ nLayer ];
    }

    double          dSteep = 4.0 * dGamma / dRange;
    double          dCenter = -log( dRange / (double)( oStock.nMidDensity - oStock.nMinDensity ) - 1.0 ) / dSteep;
    double          dLog = log10( ( (double)nExposure > 1e-12 ) ? (double)nExposure / 0.18 : 1e-12 / 0.18 );

    if ( dShift != 0.0 )
        dLog += dShift;

    return (FLT)( oStock.nMinDensity + dRange / ( 1.0 + exp( dSteep * ( dLog - dCenter ) ) ) );
}

FLT CFilmColorModel::Transmission( FLT nDensity ) const
{
    return (FLT)pow( 10.0, -(double)( nDensity - m_pStock->nMinDensity ) );
}

void CFilmColorModel::DensitiesToLinear( const FLT anDensity[ 3 ], FLT anShown[ 3 ] ) const
{
    const SInstant *pInstant = m_pStock->pInstant;

    if ( ! m_pStock->bColor )
    {
        int nTone = GetTone();
        FLT nPassed = Transmission( anDensity[ 0 ] );

            // A toned print or a direct positive: its black and its base,
            // mixed by the light the image passes.
        const STone &oTone = s_aoTones[ nTone ];

        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anShown[ nChannel ] = oTone.anDark[ nChannel ] + ( ( oTone.anLight[ nChannel ] - oTone.anDark[ nChannel ] ) * nPassed );
        if ( pInstant )
        {
                // The print's paper, yellowing with age.
            FLT nYellow = (FLT)pow( 10.0, -(double)( pInstant->nStain * m_nAge / 10.0 ) );

            anShown[ 0 ] *= pInstant->anBase[ 0 ];
            anShown[ 1 ] *= pInstant->anBase[ 1 ] * (FLT)sqrt( (double)nYellow );
            anShown[ 2 ] *= pInstant->anBase[ 2 ] * nYellow;
        }
        return;
    }

        // The print's layers remixed: each dye's density over the base
        // scaled (the key still comes from the green record as exposed).
    const FLT  *pnDye = anDensity;
    FLT         anDye[ 3 ];

    if ( m_anDyes[ 0 ] != 1.0 || m_anDyes[ 1 ] != 1.0 || m_anDyes[ 2 ] != 1.0 )
    {
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anDye[ nChannel ] = m_pStock->nMinDensity + ( anDensity[ nChannel ] - m_pStock->nMinDensity ) * m_anDyes[ nChannel ];
        pnDye = anDye;
    }

    if ( m_nBleachBypass > 0.0 || m_nEnr > 0.0 )
    {
            // Silver left in the print (2026-alpha-0.38.4.22.2): skipping the
            // bleach keeps the developed silver beside the dyes, a neutral
            // density following the image (denser blacks, more contrast, the
            // colors muted); Technicolor's ENR, a partial bleach bypass in a
            // bath of its own, keeps it mostly in the shadows. The dyes are
            // muted toward their mean, as the silver veils them.
        double dRange = (double)( m_pStock->nMaxDensity - m_pStock->nMinDensity );
        double dMean = 0.0;

        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            dMean += (double)( pnDye[ nChannel ] - m_pStock->nMinDensity ) / 3.0;

        double dShadow = ( dRange > 0.0 ) ? dMean / dRange : 0.0;
        double dSilver = 0.3 * (double)m_nBleachBypass * dMean * ( 0.4 + 2.0 * dShadow ) + 0.9 * (double)m_nEnr * dMean * dShadow * dShadow;
        double dMute = 0.5 * (double)m_nBleachBypass + 0.25 * (double)m_nEnr;

        if ( dMute > 1.0 )
            dMute = 1.0;
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
        {
            double dOver = (double)( pnDye[ nChannel ] - m_pStock->nMinDensity );

            anDye[ nChannel ] = m_pStock->nMinDensity + (FLT)( dOver + ( dMean - dOver ) * dMute + dSilver );
        }
        pnDye = anDye;
    }

    FLT nKeyStrength = m_pStock->nKey;

    if ( m_nKeyScale != 1.0 )
        nKeyStrength *= m_nKeyScale;
    if ( nKeyStrength > 0.0 )
    {
            // A dye-transfer print's silver key, from the green record.
        FLT nKey = nKeyStrength * ( anDensity[ 1 ] - m_pStock->nMinDensity );

        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anShown[ nChannel ] = Transmission( pnDye[ nChannel ] + nKey );
        return;
    }
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anShown[ nChannel ] = Transmission( pnDye[ nChannel ] ) * ( pInstant ? pInstant->anBase[ nChannel ] : 1.0 );
}

void CFilmColorModel::DensitiesToRGB( const FLT anDensity[ 3 ], BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const
{
    if ( ! m_pStock->bColor && ! m_pStock->pInstant && GetTone() == TONE_NEUTRAL )
    {
        BYTE nGray = ToByte( CSrgbColorModel::Encode( Transmission( anDensity[ 0 ] ) ) );

        nRed = nGreen = nBlue = nGray;
        return;
    }

    FLT anShown[ 3 ];

    DensitiesToLinear( anDensity, anShown );
    nRed = ToByte( CSrgbColorModel::Encode( anShown[ 0 ] ) );
    nGreen = ToByte( CSrgbColorModel::Encode( anShown[ 1 ] ) );
    nBlue = ToByte( CSrgbColorModel::Encode( anShown[ 2 ] ) );
}

FLT CFilmColorModel::ValueNoise( int nSeed, int nSalt, FLT nX, FLT nY, FLT nCell )
{
    double  dX = (double)nX / (double)nCell;
    double  dY = (double)nY / (double)nCell;
    double  dX0 = floor( dX );
    double  dY0 = floor( dY );
    double  dU = dX - dX0;
    double  dV = dY - dY0;
    int     nX0 = (int)dX0;
    int     nY0 = (int)dY0;
    double  adCorner[ 4 ];

    for ( int nCorner = 0; nCorner < 4; nCorner++ )
    {
        uint64_t nHash = Mix( Mix( Mix( Mix( (uint64_t)(uint32_t)nSeed ^ 0x9e3779b97f4a7c15ull ) ^ (uint64_t)(uint32_t)nSalt ) ^
                                   (uint64_t)(uint32_t)( nX0 + ( nCorner & 1 ) ) ) ^ (uint64_t)(uint32_t)( nY0 + ( nCorner >> 1 ) ) );

        adCorner[ nCorner ] = (double)( nHash >> 11 ) / 9007199254740992.0;
    }
    dU = dU * dU * ( 3.0 - 2.0 * dU );
    dV = dV * dV * ( 3.0 - 2.0 * dV );
    return (FLT)( ( adCorner[ 0 ] + ( adCorner[ 1 ] - adCorner[ 0 ] ) * dU ) * ( 1.0 - dV ) +
                  ( adCorner[ 2 ] + ( adCorner[ 3 ] - adCorner[ 2 ] ) * dU ) * dV );
}

void CFilmColorModel::InstantDensities( FLT anDensity[ 3 ], FLT nDevelop ) const
{
    const SInstant *pInstant = m_pStock->pInstant;
    int             nLayers = m_pStock->bColor ? 3 : 1;

    if ( ! pInstant )
        return;
    for ( int nLayer = 0; nLayer < nLayers; nLayer++ )
    {
            // The dye laid down: the stock's cast, the development it got,
            // and what age has faded.
        double dKept = ( m_nAge > 0.0 ) ? pow( 1.0 - (double)pInstant->anFade[ nLayer ], (double)m_nAge / 10.0 ) : 1.0;

        anDensity[ nLayer ] = m_pStock->nMinDensity + ( anDensity[ nLayer ] - m_pStock->nMinDensity ) *
                              (FLT)( (double)pInstant->anDye[ nLayer ] * (double)nDevelop * dKept );
    }
    if ( m_pStock->bColor && m_nAge > 0.0 )
        anDensity[ 2 ] += pInstant->nStain * m_nAge / 10.0;
}

FLT CFilmColorModel::Development( FLT nX, FLT nY, FLT nWidth, FLT nHeight ) const
{
    const SInstant *pInstant = m_pStock->pInstant;
    FLT             nScale = m_nProcessing;

    if ( ! pInstant || ! ( nScale > 0.0 ) )
        return 1.0;

        // Along the spread (0 at the pod's side of the picture, 1 at the far
        // side) and across it, in mm.
    const FLT  *anMargin = pInstant->anMargin;
    BOOL        bAcross = ( pInstant->nPod >= 2 ) ? FALSE : TRUE;   // spread along x
    FLT         nStart = bAcross ? anMargin[ 0 ] : anMargin[ 2 ];
    FLT         nEnd = bAcross ? nWidth - anMargin[ 1 ] : nHeight - anMargin[ 3 ];
    FLT         nAt = bAcross ? nX : nY;
    FLT         nSide = bAcross ? nY : nX;
    FLT         nFar;                   // mm from the far edge of the picture

    if ( pInstant->nPod == 0 || pInstant->nPod == 2 )
        nFar = nEnd - nAt;
    else
        nFar = nAt - nStart;

    FLT nAlong = ( nEnd > nStart ) ? 1.0 - nFar / ( nEnd - nStart ) : 0.0;

        // Development wanders over the picture, the rollers leave faint
        // streaks along the spread, and the reagent thins toward the far side.
    FLT nDevelop = 1.0 + nScale * pInstant->nUneven * 1.7 * ( 2.0 * ValueNoise( m_nSeed, 1, nX, nY, 14.0 ) - 1.0 )
                       + nScale * pInstant->nStreaks * ( 2.0 * ValueNoise( m_nSeed, 2, nSide, 0.0, 0.7 ) - 1.0 )
                       - nScale * 0.04 * nAlong;

        // Where the reagent ran out at the far edge it leaves blotches it
        // never reached.
    if ( pInstant->nMarks > 0.0 && nFar < pInstant->nMarkWidth )
    {
        FLT nNear = 1.0 - ( ( nFar > 0.0 ) ? nFar : 0.0 ) / pInstant->nMarkWidth;
        FLT nBlot = ValueNoise( m_nSeed, 3, nX, nY, 2.2 ) * 0.7 + ValueNoise( m_nSeed, 5, nX, nY, 0.8 ) * 0.3 + 0.45 * nNear;
        FLT nEdge = ( nBlot - 0.55 ) / 0.25;

        nEdge = ( nEdge < 0.0 ) ? 0.0 : ( ( nEdge > 1.0 ) ? 1.0 : nEdge );
        nEdge = nEdge * nEdge * ( 3.0 - 2.0 * nEdge );
        nDevelop *= 1.0 - nScale * pInstant->nMarks * nNear * nEdge;
    }
    return ( nDevelop > 0.0 ) ? nDevelop : 0.0;
}

BOOL CFilmColorModel::InPicture( FLT nX, FLT nY, FLT nWidth, FLT nHeight ) const
{
    const SInstant *pInstant = m_pStock->pInstant;

    if ( ! pInstant || ! m_bFrame )
        return TRUE;

        // Each edge of the picture: the mask's, wandering where the reagent
        // stopped (twice as far on the far side).
    FLT         nRagged = pInstant->nRagged * m_nProcessing;
    const FLT  *anMargin = pInstant->anMargin;
    FLT         anWander[ 4 ];

    for ( int nEdge = 0; nEdge < 4; nEdge++ )
    {
        FLT nFar = ( nEdge == ( pInstant->nPod ^ 1 ) ) ? 2.0 : 1.0;

        anWander[ nEdge ] = ( nRagged > 0.0 ) ?
            nRagged * nFar * ( ValueNoise( m_nSeed, 10 + nEdge, ( nEdge < 2 ) ? nY : nX, 0.0, 2.5 ) - 0.5 ) : 0.0;
    }
    return ( nX >= anMargin[ 0 ] + anWander[ 0 ] && nX <= nWidth - anMargin[ 1 ] - anWander[ 1 ] &&
             nY >= anMargin[ 2 ] + anWander[ 2 ] && nY <= nHeight - anMargin[ 3 ] - anWander[ 3 ] ) ? TRUE : FALSE;
}

void CFilmColorModel::ToRGB( const CColor &oColor, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const
{
    FLT anExposure[ 3 ];
    FLT anDensity[ 3 ];

    LayerExposures( oColor, anExposure );
    for ( int nLayer = 0; nLayer < 3; nLayer++ )
        anDensity[ nLayer ] = Density( nLayer, anExposure[ nLayer ] );
    InstantDensities( anDensity, 1.0 );
    DensitiesToRGB( anDensity, nRed, nGreen, nBlue );
}

CColor CFilmColorModel::ToLinear( const CColor &oColor ) const
{
    return oColor;
}

std::vector<FLT> CFilmColorModel::Kernel( FLT nSigma )
{
    std::vector<FLT> anKernel;

    if ( ! ( nSigma > 0.0 ) )
    {
        anKernel.push_back( 1.0 );
        return anKernel;
    }

    int     nRadius = (int)ceil( 3.0 * (double)nSigma );
    double  dSum = 0.0;

    if ( nRadius < 1 )
        nRadius = 1;
    for ( int nOffset = 0; nOffset <= nRadius; nOffset++ )
    {
        double dValue = exp( -0.5 * ( (double)nOffset * nOffset ) / ( (double)nSigma * nSigma ) );

        anKernel.push_back( (FLT)dValue );
        dSum += ( nOffset == 0 ) ? dValue : 2.0 * dValue;
    }
    for ( size_t nIndex = 0; nIndex < anKernel.size(); nIndex++ )
        anKernel[ nIndex ] = (FLT)( (double)anKernel[ nIndex ] / dSum );
    return anKernel;
}

namespace
{
        // A separable blur with a one-sided kernel, edges held (so every
        // pixel's weights still sum to one).
    void Blur( const std::vector<FLT> &anIn, std::vector<FLT> &anOut, int nWidth, int nHeight, const std::vector<FLT> &anKernel )
    {
        int                 nRadius = (int)anKernel.size() - 1;
        std::vector<FLT>    anRow( anIn.size() );

        for ( int nY = 0; nY < nHeight; nY++ )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
            {
                double dSum = 0.0;

                for ( int nOffset = -nRadius; nOffset <= nRadius; nOffset++ )
                {
                    int nAt = nX + nOffset;

                    nAt = ( nAt < 0 ) ? 0 : ( ( nAt >= nWidth ) ? nWidth - 1 : nAt );
                    dSum += (double)anKernel[ (size_t)( ( nOffset < 0 ) ? -nOffset : nOffset ) ] *
                            (double)anIn[ (size_t)nY * (size_t)nWidth + (size_t)nAt ];
                }
                anRow[ (size_t)nY * (size_t)nWidth + (size_t)nX ] = (FLT)dSum;
            }
        }
        anOut.assign( anIn.size(), 0.0 );
        for ( int nY = 0; nY < nHeight; nY++ )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
            {
                double dSum = 0.0;

                for ( int nOffset = -nRadius; nOffset <= nRadius; nOffset++ )
                {
                    int nAt = nY + nOffset;

                    nAt = ( nAt < 0 ) ? 0 : ( ( nAt >= nHeight ) ? nHeight - 1 : nAt );
                    dSum += (double)anKernel[ (size_t)( ( nOffset < 0 ) ? -nOffset : nOffset ) ] *
                            (double)anRow[ (size_t)nAt * (size_t)nWidth + (size_t)nX ];
                }
                anOut[ (size_t)nY * (size_t)nWidth + (size_t)nX ] = (FLT)dSum;
            }
        }
    }
}

void CFilmColorModel::Spread( std::vector<FLT> &anLayer, int nWidth, int nHeight,
                              FLT nShareA, FLT nSigmaA, FLT nShareB, FLT nSigmaB )
{
    std::vector<FLT> anA;
    std::vector<FLT> anB;

    if ( nWidth <= 0 || nHeight <= 0 || ( ! ( nShareA > 0.0 ) && ! ( nShareB > 0.0 ) ) )
        return;
    if ( nShareA > 0.0 )
        Blur( anLayer, anA, nWidth, nHeight, Kernel( nSigmaA ) );
    if ( nShareB > 0.0 )
        Blur( anLayer, anB, nWidth, nHeight, Kernel( nSigmaB ) );

    FLT nKeep = 1.0 - ( ( nShareA > 0.0 ) ? nShareA : 0.0 ) - ( ( nShareB > 0.0 ) ? nShareB : 0.0 );

    for ( size_t nIndex = 0; nIndex < anLayer.size(); nIndex++ )
    {
        double dValue = (double)nKeep * anLayer[ nIndex ];

        if ( nShareA > 0.0 )
            dValue += (double)nShareA * anA[ nIndex ];
        if ( nShareB > 0.0 )
            dValue += (double)nShareB * anB[ nIndex ];
        anLayer[ nIndex ] = (FLT)dValue;
    }
}

void CFilmColorModel::Finish( CImageFile &oImage ) const
{
    if ( ! oImage.KeepsLinear() )
        return;

    int                         nWidth = (int)oImage.GetWidth();
    int                         nHeight = (int)oImage.GetHeight();
    const std::vector<float>   &anLinear = oImage.GetLinear();
    size_t                      nPixels = (size_t)nWidth * (size_t)nHeight;
    int                         nLayers = m_pStock->bColor ? 3 : 1;
    std::vector<FLT>            aanLayer[ 3 ];
    FLT                         nPixelMm = ( nWidth > 0 ) ? m_nWidth / (FLT)nWidth : 1.0;

    if ( anLinear.size() < nPixels * 3 )
        return;

        // Expose each layer.
    for ( int nLayer = 0; nLayer < nLayers; nLayer++ )
        aanLayer[ nLayer ].resize( nPixels );
    for ( size_t nIndex = 0; nIndex < nPixels; nIndex++ )
    {
        CColor  oColor( anLinear[ nIndex * 3 ], anLinear[ nIndex * 3 + 1 ], anLinear[ nIndex * 3 + 2 ] );
        FLT     anExposure[ 3 ];

        LayerExposures( oColor, anExposure );
        for ( int nLayer = 0; nLayer < nLayers; nLayer++ )
            aanLayer[ nLayer ][ nIndex ] = anExposure[ nLayer ];
    }

        // Spread the light in the emulsion: a bright area overexposes its
        // surroundings by the same share of its light, so the more it is
        // overexposed, the farther its glow reaches past the shoulder.
    for ( int nLayer = 0; nLayer < nLayers; nLayer++ )
    {
        Spread( aanLayer[ nLayer ], nWidth, nHeight,
                m_nSpread * m_pStock->nIrradiation, m_pStock->nIrradiationRadius / nPixelMm,
                m_nSpread * m_pStock->nHalation * m_pStock->anHalationTint[ nLayer ], m_pStock->nHalationRadius / nPixelMm );
    }

        // Develop: the curve, then grain in density (Selwyn: its RMS goes as
        // the aperture's width, here a pixel's).
    FLT nGrain = m_nGrain * m_pStock->nGrain * ( 0.048 / nPixelMm );
    const SInstant *pInstant = m_pStock->pInstant;
    FLT             nPrintWidth = nPixelMm * (FLT)nWidth;
    FLT             nPrintHeight = nPixelMm * (FLT)nHeight;

    for ( int nY = 0; nY < nHeight; nY++ )
    {
        for ( int nX = 0; nX < nWidth; nX++ )
        {
            size_t  nIndex = (size_t)nY * (size_t)nWidth + (size_t)nX;
            FLT     anDensity[ 3 ] = { 0.0, 0.0, 0.0 };
            BYTE    nRed, nGreen, nBlue;

            for ( int nLayer = 0; nLayer < nLayers; nLayer++ )
            {
                FLT nDensity = Density( nLayer, aanLayer[ nLayer ][ nIndex ] );

                if ( nGrain > 0.0 )
                    nDensity += nGrain * (FLT)sqrt( (double)( ( nDensity > 0.0 ) ? nDensity : 0.0 ) ) *
                                (FLT)Normal( m_nSeed, nX, nY, nLayer );
                anDensity[ nLayer ] = nDensity;
            }
            if ( pInstant )
            {
                    // An instant print: the picture as its reagent developed
                    // it, inside its frame (the frame's edge 4 x 4 sampled).
                FLT nMmX = ( (FLT)nX + 0.5 ) * nPixelMm;
                FLT nMmY = ( (FLT)nY + 0.5 ) * nPixelMm;
                FLT anShown[ 3 ];
                int nInside = 0;

                InstantDensities( anDensity, Development( nMmX, nMmY, nPrintWidth, nPrintHeight ) );
                DensitiesToLinear( anDensity, anShown );
                for ( int nSub = 0; nSub < 16; nSub++ )
                {
                    if ( InPicture( ( (FLT)nX + ( (FLT)( nSub & 3 ) + 0.5 ) / 4.0 ) * nPixelMm,
                                    ( (FLT)nY + ( (FLT)( nSub >> 2 ) + 0.5 ) / 4.0 ) * nPixelMm, nPrintWidth, nPrintHeight ) )
                        nInside++;
                }
                for ( int nChannel = 0; nChannel < 3; nChannel++ )
                    anShown[ nChannel ] = ( anShown[ nChannel ] * (FLT)nInside + pInstant->anFrame[ nChannel ] * (FLT)( 16 - nInside ) ) / 16.0;
                oImage.PutRGB( nX, nY, ToByte( CSrgbColorModel::Encode( anShown[ 0 ] ) ),
                               ToByte( CSrgbColorModel::Encode( anShown[ 1 ] ) ), ToByte( CSrgbColorModel::Encode( anShown[ 2 ] ) ) );
                continue;
            }
            DensitiesToRGB( anDensity, nRed, nGreen, nBlue );
            oImage.PutRGB( nX, nY, nRed, nGreen, nBlue );
        }
    }
}

void CFilmColorModel::ToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "stock", m_strStock );
    if ( m_nIso > 0.0 )
        RayJson::PutNumber( oNode, "iso", m_nIso );
    RayJson::PutNumber( oNode, "shutter", m_nShutter );
    if ( m_bLensStop )
        oNode.put( "fStop", "lens" );
    else
        RayJson::PutNumber( oNode, "fStop", m_nFStop );
    RayJson::PutNumber( oNode, "width", m_nWidth );
    if ( m_nGrain != 1.0 )
        RayJson::PutNumber( oNode, "grain", m_nGrain );
    if ( m_nSpread != 1.0 )
        RayJson::PutNumber( oNode, "spread", m_nSpread );
    if ( m_nSeed != 0 )
        oNode.put( "seed", m_nSeed );
    if ( m_nTone >= 0 )
        oNode.put( "tone", s_aoTones[ m_nTone ].strName );
    if ( m_nDevelopment != 1.0 )
        RayJson::PutNumber( oNode, "development", m_nDevelopment );
    if ( ! m_bReciprocity )
        RayJson::PutBool( oNode, "reciprocity", FALSE );
    if ( m_nAge != 0.0 )
        RayJson::PutNumber( oNode, "age", m_nAge );
    if ( ! m_bFrame )
        RayJson::PutBool( oNode, "frame", FALSE );
    if ( m_nProcessing != 1.0 )
        RayJson::PutNumber( oNode, "processing", m_nProcessing );
    for ( int nLayer = 0; nLayer < 4; nLayer++ )
    {
        if ( GetPrintLayer( nLayer ) != 1.0 )
            RayJson::PutNumber( oNode, s_astrPrintLayers[ nLayer ], GetPrintLayer( nLayer ) );
    }
    for ( int nIndex = 0; nIndex < 7; nIndex++ )
    {
        FLT nValue = LabValue( nIndex );

        if ( nValue != s_aoLab[ nIndex ].nOff )
            RayJson::PutNumber( oNode, s_aoLab[ nIndex ].strName, nValue );
    }
}

BOOL CFilmColorModel::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "stock", "iso", "shutter", "fStop", "width", "grain", "spread", "seed", "tone", "development",
                                              "reciprocity", "age", "frame", "processing", "cyan", "magenta", "yellow", "key",
                                              "flash", "printerRed", "printerGreen", "printerBlue", "bleachBypass", "enr", "cross", NULL };
    std::string strStock = m_strStock;
    FLT         nIso = m_nIso;
    FLT         nShutter = m_nShutter;
    FLT         nFStop = m_nFStop;
    FLT         nWidth = m_nWidth;
    FLT         nGrain = m_nGrain;
    FLT         nSpread = m_nSpread;
    int         nSeed = m_nSeed;
    BOOL        bLensStop = m_bLensStop;
    std::string strTone;
    FLT         nDevelopment = m_nDevelopment;
    BOOL        bReciprocity = m_bReciprocity;
    int         nTone = m_nTone;
    FLT         nAge = m_nAge;
    BOOL        bFrame = m_bFrame;
    FLT         nProcessing = m_nProcessing;
    FLT         anLayers[ 4 ] = { m_anDyes[ 0 ], m_anDyes[ 1 ], m_anDyes[ 2 ], m_nKeyScale };
    FLT         anLab[ 7 ];

    for ( int nIndex = 0; nIndex < 7; nIndex++ )
        anLab[ nIndex ] = *LabSetting( nIndex );

    if ( ! oNode.isObject() )
        return TRUE;

        // "fStop": "lens" exposes at the camera lens's working stop.
    const IASLib::CJsonNode *pStop = oNode.get( "fStop" );

    if ( pStop && pStop->isTextual() )
    {
        std::string strStop;

        if ( ! RayJson::GetString( oNode, "fStop", strStop, TRUE ) )
            return FALSE;
        if ( strStop != "lens" )
        {
            RayJson::CWhere oWhere( "fStop" );

            return RayJson::Fail( "fStop must be a number or \"lens\" (the camera lens's working stop)" );
        }
        bLensStop = TRUE;
    }
    else if ( pStop )
        bLensStop = FALSE;
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetString( oNode, "stock", strStock, FALSE ) ||
         ! RayJson::GetNumber( oNode, "iso", nIso, FALSE ) ||
         ! RayJson::GetNumber( oNode, "shutter", nShutter, FALSE ) ||
         ( ! bLensStop && ! RayJson::GetNumber( oNode, "fStop", nFStop, FALSE ) ) ||
         ! RayJson::GetNumber( oNode, "width", nWidth, FALSE ) ||
         ! RayJson::GetNumber( oNode, "grain", nGrain, FALSE ) ||
         ! RayJson::GetNumber( oNode, "spread", nSpread, FALSE ) ||
         ! RayJson::GetInt( oNode, "seed", nSeed, 0, 2147483647, FALSE ) ||
         ! RayJson::GetString( oNode, "tone", strTone, FALSE ) ||
         ! RayJson::GetNumber( oNode, "development", nDevelopment, FALSE ) ||
         ! RayJson::GetBool( oNode, "reciprocity", bReciprocity, FALSE ) ||
         ! RayJson::GetNumber( oNode, "age", nAge, FALSE ) ||
         ! RayJson::GetBool( oNode, "frame", bFrame, FALSE ) ||
         ! RayJson::GetNumber( oNode, "processing", nProcessing, FALSE ) )
        return FALSE;
    for ( int nLayer = 0; nLayer < 4; nLayer++ )
    {
        if ( ! RayJson::GetNumber( oNode, s_astrPrintLayers[ nLayer ], anLayers[ nLayer ], FALSE ) )
            return FALSE;
        if ( ! ( anLayers[ nLayer ] >= 0.0 && anLayers[ nLayer ] <= 4.0 ) )
        {
            RayJson::CWhere oWhere( s_astrPrintLayers[ nLayer ] );

            return RayJson::Fail( "a print layer's strength must be from 0 to 4 (1 is the stock's own)" );
        }
    }
    for ( int nIndex = 0; nIndex < 7; nIndex++ )
    {
        const SLabSetting &oLab = s_aoLab[ nIndex ];

        if ( ! RayJson::GetNumber( oNode, oLab.strName, anLab[ nIndex ], FALSE ) )
            return FALSE;
        if ( ! ( anLab[ nIndex ] >= oLab.nLow && anLab[ nIndex ] <= oLab.nHigh ) )
        {
            RayJson::CWhere oWhere( oLab.strName );

            char strRange[ 64 ];

            snprintf( strRange, sizeof( strRange ), " must be from %g to %g", (double)oLab.nLow, (double)oLab.nHigh );
            return RayJson::Fail( std::string( oLab.strName ) + strRange );
        }
    }
    if ( ! SetStock( strStock.c_str() ) )
    {
        RayJson::CWhere oWhere( "stock" );

        return RayJson::Fail( "unknown film stock \"" + strStock + "\"" );
    }
    if ( oNode.get( "tone" ) != NULL )
    {
        RayJson::CWhere oWhere( "tone" );

        nTone = -1;
        for ( int nIndex = 0; nIndex < TONE_COUNT; nIndex++ )
        {
            if ( strTone == s_aoTones[ nIndex ].strName )
                nTone = nIndex;
        }
        if ( nTone < 0 )
            return RayJson::Fail( "unknown tone \"" + strTone + "\"" );
        if ( m_pStock->bColor && nTone != TONE_NEUTRAL )
            return RayJson::Fail( "a color stock can't be toned" );
    }
    if ( ( oNode.get( "age" ) != NULL || oNode.get( "frame" ) != NULL || oNode.get( "processing" ) != NULL ) &&
         m_pStock->pInstant == NULL )
        return RayJson::Fail( "age, frame and processing belong to instant (Polaroid) stocks" );
        // A color print's layers and the lab's color processes do nothing to
        // a black and white stock (so a camera can keep them as its stock
        // changes); pre-flashing works on any.
    if ( ! ( nAge >= 0.0 && nAge <= 100.0 ) )
        return RayJson::Fail( "age (an instant print's, in years) must be from 0 to 100" );
    if ( ! ( nProcessing >= 0.0 && nProcessing <= 3.0 ) )
        return RayJson::Fail( "processing (a scale on an instant print's development marks) must be from 0 to 3" );
    if ( ! ( nDevelopment >= 0.5 && nDevelopment <= 2.0 ) )
        return RayJson::Fail( "development (a scale on the stock's contrast) must be from 0.5 to 2" );
    if ( nIso < 0.0 || nIso != nIso || ( oNode.get( "iso" ) != NULL && ! ( nIso > 0.0 ) ) )
        return RayJson::Fail( "iso must be a positive film speed" );
    if ( ! ( nShutter > 0.0 ) || ! isfinite( (double)nShutter ) )
        return RayJson::Fail( "shutter must be a positive time in seconds" );
    if ( ! ( nFStop > 0.0 ) || ! isfinite( (double)nFStop ) )
        return RayJson::Fail( "fStop must be positive" );
    if ( ! ( nWidth > 0.0 ) || ! isfinite( (double)nWidth ) )
        return RayJson::Fail( "width (the image's width on the film, in mm) must be positive" );
    if ( ! ( nGrain >= 0.0 ) || ! isfinite( (double)nGrain ) )
        return RayJson::Fail( "grain can't be negative" );
    if ( ! ( nSpread >= 0.0 ) || ! ( nSpread * ( m_pStock->nIrradiation + m_pStock->nHalation ) < 1.0 ) )
        return RayJson::Fail( "spread must be at least 0 and leave some light where it falls" );
    m_nIso = nIso;
    m_nShutter = nShutter;
    m_nFStop = nFStop;
    m_bLensStop = bLensStop;
    m_nWidth = nWidth;
    m_nGrain = nGrain;
    m_nSpread = nSpread;
    m_nSeed = nSeed;
    m_nTone = nTone;
    m_nDevelopment = nDevelopment;
    m_bReciprocity = bReciprocity;
    m_nAge = nAge;
    m_bFrame = bFrame;
    m_nProcessing = nProcessing;
    for ( int nLayer = 0; nLayer < 4; nLayer++ )
        SetPrintLayer( nLayer, anLayers[ nLayer ] );
    for ( int nIndex = 0; nIndex < 7; nIndex++ )
        *LabSetting( nIndex ) = anLab[ nIndex ];
    return TRUE;
}
