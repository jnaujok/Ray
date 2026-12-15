#include "Globals.h"

#include "Lens.h"
#include "LensPlan.h"
#include "SimdLevel.h"
#include "SceneJson.h"
#include "Threading/Thread.h"
#include "JSON/ObjectNode.h"

#include <atomic>
#include <functional>
#include <thread>

#include <math.h>
#include <stdio.h>
#include <string.h>

    // A ray must travel at least this far (mm) to reach the next surface.
#define LENS_EPSILON        1e-9

    // Height (mm) of the near-axis rays used to find the focus.
#define PARAXIAL_HEIGHT     1e-3

    // Rays across the rear element, each way, to find where light gets
    // through, then across that part of it, to measure how much does.
#define EXPOSURE_GRID       128
#define EXPOSURE_FINE       128

    // The exit pupil is found for this many rings of the sensor, out to
    // PUPIL_REACH times its half width, by tracing a grid of PUPIL_GRID by
    // PUPIL_GRID points on the rear element from PUPIL_RADII points across
    // each ring.
#define PUPIL_RINGS         64
#define PUPIL_REACH         2.0
#define PUPIL_GRID          64
#define PUPIL_RADII         3
    // A ray the lens blocks is cast again, at another point in the exit
    // pupil, up to this many times in all.
#define PUPIL_TRIES         64
    // An anamorphic lens's exit pupil is found for a grid of PUPIL_CELLS by
    // PUPIL_CELLS cells over a quarter of the sensor, out to
    // PUPIL_CELL_REACH times its half width each way, from 3 by 3 points
    // across each cell.
#define PUPIL_CELLS         24
#define PUPIL_CELL_REACH    1.5

    // The Fraunhofer lines, in micrometers: the channels' wavelengths.
#define WAVELENGTH_C        0.65627     // red
#define WAVELENGTH_D        0.58756     // green
#define WAVELENGTH_F        0.48613     // blue

namespace
{
        // The double Gauss of US patent 2,673,491 (Tronnier): 50 mm, f/2,
        // as tabulated by Kolb, Mitchell and Hanrahan, "A Realistic Camera
        // Model for Computer Graphics" (1995), with its Abbe numbers (three
        // of its glasses are catalogue glasses: SF15 1.699/30.1, F5
        // 1.603/38.0 and LaF3 1.717/48.0). Apertures are semi-apertures.
    const CLens::SSurface s_aoDoubleGauss50[] =
    {
        {  29.475, 3.76,  1.67,  12.6,  FALSE, 47.1 },
        {  84.83,  0.12,  1.0,   12.6,  FALSE, 0.0  },
        {  19.275, 4.025, 1.67,  11.5,  FALSE, 47.1 },
        {  40.77,  3.275, 1.699, 11.5,  FALSE, 30.1 },
        {  12.75,  5.705, 1.0,   9.0,   FALSE, 0.0  },
        {   0.0,   4.5,   1.0,   8.55,  TRUE,  0.0  },
        { -14.495, 1.18,  1.603, 8.5,   FALSE, 38.0 },
        {  40.77,  6.065, 1.658, 10.0,  FALSE, 57.3 },
        { -20.385, 0.19,  1.0,   10.0,  FALSE, 0.0  },
        { 437.065, 3.22,  1.717, 10.0,  FALSE, 48.0 },
        { -39.73,  0.0,   1.0,   10.0,  FALSE, 0.0  },
    };

        // The Apollo Hasselblads' Carl Zeiss lenses, at their nominal focal
        // lengths, written by tools/apollo_lenses.py (which says where each
        // comes from): patent examples where Zeiss published one, and
        // reconstructions where it didn't. Glasses are (nd, Vd), or fused
        // silica and calcium fluoride by their Sellmeier formulas.
    // BEGIN APOLLO LENSES (tools/apollo_lenses.py --write)
        // Zeiss Biogon 38 mm f/4.5 (US 2,721,499 Ex. 2, Bertele): the SWC's lens (patent example).
    const CLens::SSurface s_aoBiogon38mm[] =
    {
        {    41.4500,   1.4052, 1.50380,  20.557, FALSE, 66.70, CLens::GLASS_NONE },
        {    19.9882,   5.0132, 1.00000,  16.693, FALSE,  0.00, CLens::GLASS_NONE },
        {    41.8715,   1.4052, 1.48697,  16.651, FALSE, 70.30, CLens::GLASS_NONE },
        {    19.2628,  13.2925, 1.00000,  14.321, FALSE,  0.00, CLens::GLASS_NONE },
        {    21.3592,  11.1278, 1.72050,  10.418, FALSE, 50.30, CLens::GLASS_NONE },
        {     9.6352,   5.0512, 1.60739,   5.720, FALSE, 59.50, CLens::GLASS_NONE },
        {   -74.0281,   0.8925, 1.00000,   5.605, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   0.8925, 1.00000,   5.276, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -95.9722,   1.0634, 1.56993,   5.485, FALSE, 57.50, CLens::GLASS_NONE },
        {    11.6177,   9.0010, 1.62500,   5.433, FALSE, 53.30, CLens::GLASS_NONE },
        {    -9.6884,   6.9121, 1.71966,   7.017, FALSE, 29.30, CLens::GLASS_NONE },
        {   -21.7922,  14.8117, 1.00000,  10.124, FALSE,  0.00, CLens::GLASS_NONE },
        {   -15.2484,   3.7219, 1.64200,  13.615, FALSE, 58.10, CLens::GLASS_NONE },
        {   -38.9813,   0.0000, 1.00000,  18.730, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Biogon 60 mm f/5.6 (HDC): a reconstruction from the Biogon of US 2,721,499 (reconstruction).
    const CLens::SSurface s_aoBiogon60mm[] =
    {
        {    66.6472,   2.2594, 1.50380,  23.804, FALSE, 66.70, CLens::GLASS_NONE },
        {    32.1389,   8.0607, 1.00000,  20.874, FALSE,  0.00, CLens::GLASS_NONE },
        {    67.3250,   2.2594, 1.48697,  19.316, FALSE, 70.30, CLens::GLASS_NONE },
        {    30.9726,  21.3730, 1.00000,  17.512, FALSE,  0.00, CLens::GLASS_NONE },
        {    34.3434,  17.8923, 1.72050,  12.590, FALSE, 50.30, CLens::GLASS_NONE },
        {    15.4924,   8.1217, 1.60739,   7.278, FALSE, 59.50, CLens::GLASS_NONE },
        {  -119.0294,   1.4350, 1.00000,   7.210, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   1.4350, 1.00000,   6.817, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -154.3132,   1.7098, 1.56993,   7.052, FALSE, 57.50, CLens::GLASS_NONE },
        {    18.6800,  14.4726, 1.62500,   6.996, FALSE, 53.30, CLens::GLASS_NONE },
        {   -15.5779,  11.1140, 1.71966,   8.791, FALSE, 29.30, CLens::GLASS_NONE },
        {   -35.0395,  23.8156, 1.00000,  12.185, FALSE,  0.00, CLens::GLASS_NONE },
        {   -24.5179,   5.9844, 1.64200,  16.936, FALSE, 58.10, CLens::GLASS_NONE },
        {   -62.6779,   0.0000, 1.00000,  21.142, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Biogon 60 mm f/5.6 with the Hasselblad Data Camera's Reseau plate (3 mm, assumed BK7) (reconstruction).
    const CLens::SSurface s_aoBiogon60mmReseau[] =
    {
        {    66.6472,   2.2594, 1.50380,  23.804, FALSE, 66.70, CLens::GLASS_NONE },
        {    32.1389,   8.0607, 1.00000,  20.874, FALSE,  0.00, CLens::GLASS_NONE },
        {    67.3250,   2.2594, 1.48697,  19.316, FALSE, 70.30, CLens::GLASS_NONE },
        {    30.9726,  21.3730, 1.00000,  17.512, FALSE,  0.00, CLens::GLASS_NONE },
        {    34.3434,  17.8923, 1.72050,  12.590, FALSE, 50.30, CLens::GLASS_NONE },
        {    15.4924,   8.1217, 1.60739,   7.278, FALSE, 59.50, CLens::GLASS_NONE },
        {  -119.0294,   1.4350, 1.00000,   7.210, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   1.4350, 1.00000,   6.817, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -154.3132,   1.7098, 1.56993,   7.052, FALSE, 57.50, CLens::GLASS_NONE },
        {    18.6800,  14.4726, 1.62500,   6.996, FALSE, 53.30, CLens::GLASS_NONE },
        {   -15.5779,  11.1140, 1.71966,   8.791, FALSE, 29.30, CLens::GLASS_NONE },
        {   -35.0395,  23.8156, 1.00000,  12.185, FALSE,  0.00, CLens::GLASS_NONE },
        {   -24.5179,   5.9844, 1.64200,  16.936, FALSE, 58.10, CLens::GLASS_NONE },
        {   -62.6779,  28.1442, 1.00000,  21.142, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   3.0000, 1.51680,  38.921, FALSE, 64.17, CLens::GLASS_NONE },
        {     0.0000,   0.0000, 1.00000,  39.951, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Planar 80 mm f/2.8 (US 2,724,994 Ex. I, Lange): 5 elements, 4 groups (patent example).
    const CLens::SSurface s_aoPlanar80mm[] =
    {
        {    35.4269,   1.4976, 1.62536,  18.885, FALSE, 35.60, CLens::GLASS_NONE },
        {    21.4086,   6.2904, 1.62041,  16.785, FALSE, 60.30, CLens::GLASS_NONE },
        {    77.0610,   0.1000, 1.00000,  16.492, FALSE,  0.00, CLens::GLASS_NONE },
        {    23.3390,   9.3455, 1.76182,  14.173, FALSE, 26.50, CLens::GLASS_NONE },
        {    15.1559,   5.0160, 1.00000,  10.192, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  11.4631, 1.00000,   9.721, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -14.3079,   2.0968, 1.76182,  11.509, FALSE, 26.50, CLens::GLASS_NONE },
        {   -18.8071,   0.1000, 1.00000,  13.591, FALSE,  0.00, CLens::GLASS_NONE },
        {   -90.2793,   6.2304, 1.62041,  17.546, FALSE, 60.30, CLens::GLASS_NONE },
        {   -22.3526,   0.0000, 1.00000,  17.570, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Planar 100 mm f/3.5: the Planar of US 2,724,994 Ex. II at 100 mm and f/3.5 (patent family).
    const CLens::SSurface s_aoPlanar100mm[] =
    {
        {    44.3409,   2.6240, 1.69895,  19.468, FALSE, 30.10, CLens::GLASS_NONE },
        {    29.2120,   6.9980, 1.69347,  17.740, FALSE, 53.50, CLens::GLASS_NONE },
        {    84.7329,   0.1250, 1.00000,  16.461, FALSE,  0.00, CLens::GLASS_NONE },
        {    29.6350,  11.5970, 1.69895,  14.968, FALSE, 30.10, CLens::GLASS_NONE },
        {    18.9690,   6.2700, 1.00000,  10.358, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  14.2250, 1.00000,   9.805, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -17.9080,   2.4370, 1.76182,  12.294, FALSE, 26.50, CLens::GLASS_NONE },
        {   -23.5390,   0.2500, 1.00000,  14.174, FALSE,  0.00, CLens::GLASS_NONE },
        {  -111.3798,   7.5360, 1.62041,  16.744, FALSE, 60.30, CLens::GLASS_NONE },
        {   -27.5770,   0.0000, 1.00000,  17.975, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss UV-Sonnar 105 mm f/4.3: a reconstruction, 7 air-spaced silica and CaF2 singlets (reconstruction).
    const CLens::SSurface s_aoUvSonnar105mm[] =
    {
        {    54.5009,   5.4284, 1.43385,  19.813, FALSE,  0.00, CLens::GLASS_CALCIUM_FLUORIDE },
        { -1717.0898,   0.0511, 1.00000,  19.101, FALSE,  0.00, CLens::GLASS_NONE },
        {    35.5205,   5.4284, 1.43385,  16.686, FALSE,  0.00, CLens::GLASS_CALCIUM_FLUORIDE },
        {   150.0824,   4.3967, 1.00000,  15.356, FALSE,  0.00, CLens::GLASS_NONE },
        {   305.5709,   2.1714, 1.45846,  11.912, FALSE,  0.00, CLens::GLASS_FUSED_SILICA },
        {    24.7485,   2.5099, 1.00000,   9.865, FALSE,  0.00, CLens::GLASS_NONE },
        {    45.1191,   4.0714, 1.43385,   9.786, FALSE,  0.00, CLens::GLASS_CALCIUM_FLUORIDE },
        {    84.2113,   3.0320, 1.00000,   9.428, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   6.7024, 1.00000,   8.821, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -31.5643,   1.9000, 1.45846,   8.653, FALSE,  0.00, CLens::GLASS_FUSED_SILICA },
        {    70.7389,   4.7040, 1.00000,   9.925, FALSE,  0.00, CLens::GLASS_NONE },
        {   129.9417,   4.3427, 1.43385,  13.958, FALSE,  0.00, CLens::GLASS_CALCIUM_FLUORIDE },
        {   -34.5025,   0.0511, 1.00000,  14.307, FALSE,  0.00, CLens::GLASS_NONE },
        {  -307.3190,   3.2570, 1.43385,  15.481, FALSE,  0.00, CLens::GLASS_CALCIUM_FLUORIDE },
        {   -54.9856,   0.0000, 1.00000,  15.940, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Sonnar 250 mm f/5.6: a reconstruction, 4 elements in 3 groups (reconstruction).
    const CLens::SSurface s_aoSonnar250mm[] =
    {
        {    69.3792,   4.1771, 1.51680,  22.924, FALSE, 64.17, CLens::GLASS_NONE },
        {   106.4639,   0.0600, 1.00000,  22.596, FALSE,  0.00, CLens::GLASS_NONE },
        {    49.1698,   5.2212, 1.61272,  22.409, FALSE, 58.63, CLens::GLASS_NONE },
        {   252.7009,   2.0886, 1.62004,  22.159, FALSE, 36.37, CLens::GLASS_NONE },
        {    55.5050,  35.9424, 1.00000,  21.020, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  24.7546, 1.00000,  16.552, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -21.4267,   1.8273, 1.67270,  14.822, FALSE, 32.21, CLens::GLASS_NONE },
        {   -22.8450,   0.0000, 1.00000,  15.341, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Tele-Tessar 500 mm f/8: a reconstruction, 5 elements in 3 groups (reconstruction).
    const CLens::SSurface s_aoTeleTessar500mm[] =
    {
        {   169.5291,   7.7600, 1.62041,  33.579, FALSE, 60.32, CLens::GLASS_NONE },
        {  -205.7221,   3.1035, 1.62004,  33.318, FALSE, 36.37, CLens::GLASS_NONE },
        {   344.2272,   0.2200, 1.00000,  32.424, FALSE,  0.00, CLens::GLASS_NONE },
        {    96.4665,   6.2075, 1.51680,  31.862, FALSE, 64.17, CLens::GLASS_NONE },
        {   132.5401,  98.6090, 1.00000,  30.889, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  41.7590, 1.00000,  18.959, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -67.2490,   3.1035, 1.67270,  15.039, FALSE, 32.21, CLens::GLASS_NONE },
        {   -56.7160,   5.4320, 1.61272,  15.107, FALSE, 58.63, CLens::GLASS_NONE },
        {  -106.1150,   0.0000, 1.00000,  15.540, FALSE,  0.00, CLens::GLASS_NONE },
    };

    // END APOLLO LENSES

        // Historic lenses (2026-alpha-0.29.1), written by
        // tools/historic_lenses.py, which says where each comes from: the
        // patent's own example where its scan could be read, else a
        // reconstruction of the lens's published construction. Sellmeier
        // glasses are numbered as in the glass table.
    // BEGIN HISTORIC LENSES (tools/historic_lenses.py --write)
        // Petzval portrait lens, 150 mm f/3.6 (1840): cemented achromat, stop, air-spaced pair (reconstruction).
    const CLens::SSurface s_aoPetzvalPortrait[] =
    {
        {   121.8712,  11.0229, 1.51750,  23.369, FALSE, 60.50, CLens::GLASS_NONE },
        {   -54.7011,   3.4644, 1.57600,  22.167, FALSE, 41.00, CLens::GLASS_NONE },
        { -1622.2606,  17.8010, 1.00000,  21.225, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  40.7901, 1.00000,  18.727, TRUE ,  0.00, CLens::GLASS_NONE },
        {   139.2370,   3.4644, 1.57600,  24.466, FALSE, 41.00, CLens::GLASS_NONE },
        {    61.7415,  11.0454, 1.00000,  25.015, FALSE,  0.00, CLens::GLASS_NONE },
        {    80.1014,   8.6609, 1.51750,  31.310, FALSE, 60.50, CLens::GLASS_NONE },
        {  -176.3308,   0.0000, 1.00000,  31.326, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Chevalier landscape lens, 380 mm f/15 (1839): the Giroux daguerreotype camera's achromat (reconstruction).
    const CLens::SSurface s_aoChevalierLandscape[] =
    {
        {     0.0000,  79.9334, 1.00000,  12.667, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -760.5087,   6.8632, 1.57600,  37.406, FALSE, 41.00, CLens::GLASS_NONE },
        {   197.4503,  13.7264, 1.51750,  40.299, FALSE, 60.50, CLens::GLASS_NONE },
        {  -142.1900,   0.0000, 1.00000,  41.390, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Speed Panchro 50 mm f/2 (US 1,955,591 example, Lee): 6 elements, 4 groups (patent example).
    const CLens::SSurface s_aoSpeedPanchro50mm[] =
    {
        {    38.3224,   4.0023, 1.61000,  14.988, FALSE, 53.30, CLens::GLASS_NONE },
        {   197.5152,   0.2501, 1.00000,  14.391, FALSE,  0.00, CLens::GLASS_NONE },
        {    20.0617,   7.5044, 1.61500,  12.502, FALSE, 56.10, CLens::GLASS_NONE },
        {    51.7802,   2.2013, 1.61340,  10.504, FALSE, 36.90, CLens::GLASS_NONE },
        {    12.8575,   5.5032, 1.00000,   8.758, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   5.5032, 1.00000,   8.187, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -15.5090,   2.2513, 1.64690,   8.152, FALSE, 33.70, CLens::GLASS_NONE },
        {    25.0146,   7.8546, 1.64370,   9.705, FALSE, 48.30, CLens::GLASS_NONE },
        {   -20.7621,   0.2501, 1.00000,  11.177, FALSE,  0.00, CLens::GLASS_NONE },
        {    70.0409,   4.0524, 1.62340,  12.918, FALSE, 56.30, CLens::GLASS_NONE },
        {   -50.5295,   0.0000, 1.00000,  13.123, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Sonnar 50 mm f/1.5 (US 1,975,678, Bertele, 1932): 7 elements, 3 groups (patent example).
    const CLens::SSurface s_aoSonnar50mmF15[] =
    {
        {    33.5190,   5.4146, 1.63750,  20.193, FALSE, 56.10, CLens::GLASS_NONE },
        {   214.9185,   0.2578, 1.00000,  20.173, FALSE,  0.00, CLens::GLASS_NONE },
        {    19.2141,   6.0334, 1.67270,  15.052, FALSE, 47.30, CLens::GLASS_NONE },
        {    53.8057,   3.9191, 1.46750,  14.230, FALSE, 65.70, CLens::GLASS_NONE },
        {  -127.3721,   0.9798, 1.68900,  13.124, FALSE, 31.00, CLens::GLASS_NONE },
        {    11.4171,   5.3630, 1.00000,   9.736, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   1.8049, 1.00000,   9.389, TRUE ,  0.00, CLens::GLASS_NONE },
        {   981.8479,   1.7533, 1.54810,   9.641, FALSE, 45.90, CLens::GLASS_NONE },
        {    30.8632,  11.5512, 1.65780,   9.760, FALSE, 51.20, CLens::GLASS_NONE },
        {   -11.3758,   4.3317, 1.54880,  10.290, FALSE, 63.00, CLens::GLASS_NONE },
        {   -45.9261,   0.0000, 1.00000,  12.849, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Helios 40 85 mm f/1.5: the Biotar f/1.4 of US 1,786,916 Ex. 2 (Merte) at 85 mm and f/1.5 (patent example).
    const CLens::SSurface s_aoHelios4085mm[] =
    {
        {    71.1215,   9.1454, 1.64238,  30.134, FALSE, 48.00, CLens::GLASS_NONE },
        {   273.0862,   1.4037, 1.00000,  29.195, FALSE,  0.00, CLens::GLASS_NONE },
        {    38.1130,  13.2289, 1.62306,  26.672, FALSE, 56.90, CLens::GLASS_NONE },
        {  -978.3464,   4.2962, 1.57566,  25.341, FALSE, 41.20, CLens::GLASS_NONE },
        {    24.0758,   8.0395, 1.00000,  19.010, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   8.0395, 1.00000,  18.552, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -32.7533,   4.2962, 1.67270,  18.664, FALSE, 32.20, CLens::GLASS_NONE },
        {    42.9622,  18.0526, 1.64238,  21.452, FALSE, 48.00, CLens::GLASS_NONE },
        {   -45.2592,   0.8252, 1.00000,  23.118, FALSE,  0.00, CLens::GLASS_NONE },
        {    90.1780,  11.8252, 1.64238,  23.754, FALSE, 48.00, CLens::GLASS_NONE },
        {  -102.0883,   0.0000, 1.00000,  24.203, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Helios 44-2 58 mm f/2 (the Biotar 58/2): Merte's Biotar reoptimized for f/2 on 35 mm (reconstruction).
    const CLens::SSurface s_aoHelios44258mm[] =
    {
        {    40.8910,   5.4363, 1.64238,  21.537, FALSE, 48.00, CLens::GLASS_NONE },
        {   105.9543,   0.0253, 1.00000,  20.759, FALSE,  0.00, CLens::GLASS_NONE },
        {    22.6474,   7.8638, 1.62306,  17.143, FALSE, 56.90, CLens::GLASS_NONE },
        {  -205.2037,   2.5538, 1.57566,  17.133, FALSE, 41.20, CLens::GLASS_NONE },
        {    14.6186,  10.2911, 1.00000,  10.681, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   5.2215, 1.00000,   9.154, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -19.2230,   2.5538, 1.67270,   9.129, FALSE, 32.20, CLens::GLASS_NONE },
        {    28.5389,  10.7311, 1.64238,  11.248, FALSE, 48.00, CLens::GLASS_NONE },
        {   -26.6540,   0.0253, 1.00000,  14.016, FALSE,  0.00, CLens::GLASS_NONE },
        {    63.5616,   7.0293, 1.64238,  17.179, FALSE, 48.00, CLens::GLASS_NONE },
        {   -62.4964,   0.0000, 1.00000,  17.593, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Bausch & Lomb Super Baltar 50 mm f/2.3: a double Gauss, 6 elements, 4 groups (reconstruction).
    const CLens::SSurface s_aoSuperBaltar50mm[] =
    {
        {    26.5648,   3.4556, 1.67000,  11.789, FALSE, 47.10, CLens::GLASS_NONE },
        {    58.5731,   4.5806, 1.00000,  11.297, FALSE,  0.00, CLens::GLASS_NONE },
        {    17.0693,   3.6991, 1.67000,   9.785, FALSE, 47.10, CLens::GLASS_NONE },
        {    84.3658,   3.0098, 1.69900,   9.292, FALSE, 30.10, CLens::GLASS_NONE },
        {    11.8826,   2.8069, 1.00000,   7.507, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  11.0663, 1.00000,   7.187, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -12.6092,   1.0845, 1.60300,   7.869, FALSE, 38.00, CLens::GLASS_NONE },
        {    55.5709,   5.5739, 1.65800,  10.196, FALSE, 57.30, CLens::GLASS_NONE },
        {   -19.1618,   0.0230, 1.00000,  10.953, FALSE,  0.00, CLens::GLASS_NONE },
        {   124.8891,   2.9593, 1.71700,  12.372, FALSE, 48.00, CLens::GLASS_NONE },
        {   -36.8738,   0.0000, 1.00000,  12.436, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Nikkor-P 105 mm f/2.5 (Wakimoto, 1954): a Sonnar, 5 elements, 3 groups (reconstruction).
    const CLens::SSurface s_aoNikkorP105mm[] =
    {
        {    87.4127,  14.8244, 1.62040,  24.341, FALSE, 60.30, CLens::GLASS_NONE },
        {   377.8638,   0.0566, 1.00000,  21.505, FALSE,  0.00, CLens::GLASS_NONE },
        {    45.7373,  16.9422, 1.69100,  20.529, FALSE, 54.70, CLens::GLASS_NONE },
        {    79.5992,  10.5889, 1.62040,  16.238, FALSE, 60.30, CLens::GLASS_NONE },
        {   -35.4276,   5.2944, 1.64770,  14.297, FALSE, 33.80, CLens::GLASS_NONE },
        {    27.9137,   2.9099, 1.00000,  11.642, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  20.9938, 1.00000,  11.275, TRUE ,  0.00, CLens::GLASS_NONE },
        {    80.8327,  12.7066, 1.69100,  14.667, FALSE, 54.70, CLens::GLASS_NONE },
        {  -975.9636,   0.0000, 1.00000,  15.954, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Nikkor 105 mm f/2.5 (Shimizu, 1971): a Xenotar type, 5 elements, 4 groups (reconstruction).
    const CLens::SSurface s_aoNikkor105mm[] =
    {
        {    60.9252,  10.1780, 1.69100,  22.354, FALSE, 54.70, CLens::GLASS_NONE },
        {   118.1423,   3.1221, 1.00000,  20.863, FALSE,  0.00, CLens::GLASS_NONE },
        {    37.8456,  13.0860, 1.69100,  19.609, FALSE, 54.70, CLens::GLASS_NONE },
        {   134.1674,   3.6350, 1.64770,  16.783, FALSE, 33.80, CLens::GLASS_NONE },
        {    25.4812,   7.8809, 1.00000,  14.585, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  24.7780, 1.00000,  13.683, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -25.9766,   3.6350, 1.64770,  14.142, FALSE, 33.80, CLens::GLASS_NONE },
        {  -386.1392,  10.1780, 1.69100,  17.059, FALSE, 54.70, CLens::GLASS_NONE },
        {   -36.9955,   2.7473, 1.00000,  19.252, FALSE,  0.00, CLens::GLASS_NONE },
        {   150.1946,   7.2700, 1.69100,  21.749, FALSE, 54.70, CLens::GLASS_NONE },
        {   -97.1572,   0.0000, 1.00000,  22.068, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Leica Summicron 35 mm f/2 (1958, eight elements): 8 elements, 6 groups (reconstruction).
    const CLens::SSurface s_aoSummicron35mm[] =
    {
        {    67.4783,   4.5309, 1.69100,  28.491, FALSE, 54.70, CLens::GLASS_NONE },
        {   278.7889,   2.0183, 1.00000,  28.486, FALSE,  0.00, CLens::GLASS_NONE },
        {    39.9668,   5.4370, 1.69100,  22.739, FALSE, 54.70, CLens::GLASS_NONE },
        {    86.3552,   0.9195, 1.00000,  21.674, FALSE,  0.00, CLens::GLASS_NONE },
        {    28.8266,   8.1556, 1.69100,  16.964, FALSE, 54.70, CLens::GLASS_NONE },
        {    42.8920,   2.2654, 1.64770,  12.094, FALSE, 33.80, CLens::GLASS_NONE },
        {    13.3054,   7.8991, 1.00000,   8.437, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   1.0296, 1.00000,   5.025, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -13.2766,   2.2654, 1.62000,   5.231, FALSE, 36.40, CLens::GLASS_NONE },
        {  -651.3486,   8.1556, 1.69100,   6.242, FALSE, 54.70, CLens::GLASS_NONE },
        {   -21.1963,   0.0956, 1.00000,  10.090, FALSE,  0.00, CLens::GLASS_NONE },
        {   842.2648,   4.5309, 1.69100,  12.006, FALSE, 54.70, CLens::GLASS_NONE },
        {   -41.3183,   0.1968, 1.00000,  12.959, FALSE,  0.00, CLens::GLASS_NONE },
        {    51.0269,   3.6247, 1.69100,  14.670, FALSE, 54.70, CLens::GLASS_NONE },
        {   -92.0715,   0.0000, 1.00000,  14.720, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Planar 50 mm f/0.7 (1966): the Barry Lyndon lens, its rear element 4 mm from the film (reconstruction).
    const CLens::SSurface s_aoPlanar50mmF07[] =
    {
        {    85.0016,  11.1556, 1.64238,  37.912, FALSE, 48.00, CLens::GLASS_NONE },
        {   563.9923,   0.0519, 1.00000,  36.846, FALSE,  0.00, CLens::GLASS_NONE },
        {    49.4678,  16.1367, 1.62306,  32.599, FALSE, 56.90, CLens::GLASS_NONE },
        {  -107.9343,   5.2405, 1.57566,  32.568, FALSE, 41.20, CLens::GLASS_NONE },
        {    29.0512,  11.5854, 1.00000,  22.689, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  15.5174, 1.00000,  23.101, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -37.2262,   5.2405, 1.67270,  21.936, FALSE, 32.20, CLens::GLASS_NONE },
        {    32.3245,  22.0206, 1.64238,  28.510, FALSE, 48.00, CLens::GLASS_NONE },
        {   -61.6152,   0.0519, 1.00000,  28.519, FALSE,  0.00, CLens::GLASS_NONE },
        {    60.7980,  14.4244, 1.64238,  37.333, FALSE, 48.00, CLens::GLASS_NONE },
        {  -310.5600,  25.8713, 1.00000,  37.303, FALSE,  0.00, CLens::GLASS_NONE },
        {    32.0499,  14.5282, 1.74400,  28.809, FALSE, 44.90, CLens::GLASS_NONE },
        {   216.8893,   0.0519, 1.00000,  28.747, FALSE,  0.00, CLens::GLASS_NONE },
        {    30.2701,  12.4527, 1.74400,  19.882, FALSE, 44.90, CLens::GLASS_NONE },
        {    19.2537,   0.0000, 1.00000,  12.813, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Series XV triple convertible, both cells: 312 mm f/6.8 on 8 x 10 (reconstruction).
    const CLens::SSurface s_aoCookeXv312mm[] =
    {
        {   156.1958,  13.6428, 1.61100,  41.146, FALSE, 58.80, CLens::GLASS_NONE },
        {   371.8122,   6.8212, 1.57600,  36.836, FALSE, 41.00, CLens::GLASS_NONE },
        {    81.9470,  18.1902, 1.61100,  32.011, FALSE, 58.80, CLens::GLASS_NONE },
        {   200.4196,  22.7379, 1.00000,  26.105, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  22.7379, 1.00000,  19.938, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -161.2327,  18.1902, 1.61100,  24.810, FALSE, 58.80, CLens::GLASS_NONE },
        {   -86.5581,   6.8212, 1.57600,  30.932, FALSE, 41.00, CLens::GLASS_NONE },
        {  1765.6772,  13.6428, 1.61100,  36.172, FALSE, 58.80, CLens::GLASS_NONE },
        {  -117.4748,   0.0000, 1.00000,  39.044, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Series XV, front cell alone (the stop behind it), f/12.5 (reconstruction).
    const CLens::SSurface s_aoCookeXvFront[] =
    {
        {   156.1958,  13.6428, 1.61100,  35.103, FALSE, 58.80, CLens::GLASS_NONE },
        {   371.8122,   6.8212, 1.57600,  31.552, FALSE, 41.00, CLens::GLASS_NONE },
        {    81.9470,  18.1902, 1.61100,  28.343, FALSE, 58.80, CLens::GLASS_NONE },
        {   200.4196,  22.7379, 1.00000,  25.393, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   0.0000, 1.00000,  23.569, TRUE ,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Series XV, rear cell alone (the stop in front of it), f/12.5 (reconstruction).
    const CLens::SSurface s_aoCookeXvRear[] =
    {
        {     0.0000,  22.7379, 1.00000,  17.392, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -161.2327,  18.1902, 1.61100,  18.925, FALSE, 58.80, CLens::GLASS_NONE },
        {   -86.5581,   6.8212, 1.57600,  23.138, FALSE, 41.00, CLens::GLASS_NONE },
        {  1765.6772,  13.6428, 1.61100,  25.843, FALSE, 58.80, CLens::GLASS_NONE },
        {  -117.4748,   0.0000, 1.00000,  28.545, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Goerz Artar 300 mm f/9: an apochromatic dialyte, 4 air-spaced elements (modern glass) (reconstruction).
    const CLens::SSurface s_aoGoerzArtar300mm[] =
    {
        {    93.2173,   7.8171, 1.48656,  34.039, FALSE,  0.00,  9 /* n-fk51a */ },
        { -1606.3404,  29.7702, 1.00000,  33.419, FALSE,  0.00, CLens::GLASS_NONE },
        {  -119.3285,   3.1269, 1.61336,  13.950, FALSE,  0.00, 13 /* n-kzfs4 */ },
        {   108.4919,   4.8801, 1.00000,  13.884, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   0.0816, 1.00000,  13.689, TRUE ,  0.00, CLens::GLASS_NONE },
        {    43.5901,   3.1269, 1.61336,  14.240, FALSE,  0.00, 13 /* n-kzfs4 */ },
        {    42.3313,  18.9489, 1.00000,  13.948, FALSE,  0.00, CLens::GLASS_NONE },
        {   199.8132,   7.8171, 1.48656,  22.514, FALSE,  0.00,  9 /* n-fk51a */ },
        {   -94.0147,   0.0000, 1.00000,  23.845, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Protar 200 mm f/7.2 (Rudolph, 1890): the first anastigmat, 4 elements, 2 groups (reconstruction).
    const CLens::SSurface s_aoZeissProtar200mm[] =
    {
        {    90.6514,   8.9978, 1.51600,  28.347, FALSE, 60.00, CLens::GLASS_NONE },
        {  -107.1728,   5.3986, 1.54800,  27.719, FALSE, 45.80, CLens::GLASS_NONE },
        {   135.8011,  25.8310, 1.00000,  22.959, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  20.8960, 1.00000,  12.591, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -202.3143,   5.3986, 1.54800,  19.715, FALSE, 45.80, CLens::GLASS_NONE },
        {   239.5617,  13.4966, 1.61100,  22.660, FALSE, 58.80, CLens::GLASS_NONE },
        {   -96.8924,   0.0000, 1.00000,  26.135, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Plasmat 150 mm f/5.6 (the type of the Symmar-S, Sironar-N and Nikkor-W): 6 elements, 4 groups, on 4 x 5 (reconstruction).
    const CLens::SSurface s_aoPlasmat150mm[] =
    {
        {    59.0348,   9.7272, 1.62040,  39.609, FALSE, 60.30, CLens::GLASS_NONE },
        {   132.3460,   1.0941, 1.00000,  38.900, FALSE,  0.00, CLens::GLASS_NONE },
        {    46.3707,  12.1590, 1.62040,  31.622, FALSE, 60.30, CLens::GLASS_NONE },
        {    78.1209,   3.6477, 1.60340,  26.731, FALSE, 38.00, CLens::GLASS_NONE },
        {    28.1540,  21.9800, 1.00000,  19.965, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  24.5201, 1.00000,   9.345, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -38.4039,   3.6477, 1.60340,  22.467, FALSE, 38.00, CLens::GLASS_NONE },
        {  -421.5771,  12.1590, 1.62040,  30.359, FALSE, 60.30, CLens::GLASS_NONE },
        {   -45.1018,   0.0895, 1.00000,  31.475, FALSE,  0.00, CLens::GLASS_NONE },
        { -2562.0534,   9.7272, 1.62040,  40.399, FALSE, 60.30, CLens::GLASS_NONE },
        {   -92.1766,   0.0000, 1.00000,  40.858, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Taylor Hobson Cooke Ortal 50 mm f/2 (television, about 1955): the Speed Panchro design as a stand-in (stand-in).
    const CLens::SSurface s_aoCookeOrtal50mm[] =
    {
        {    38.3224,   4.0023, 1.61000,  16.993, FALSE, 53.30, CLens::GLASS_NONE },
        {   197.5152,   0.2501, 1.00000,  16.568, FALSE,  0.00, CLens::GLASS_NONE },
        {    20.0617,   7.5044, 1.61500,  13.411, FALSE, 56.10, CLens::GLASS_NONE },
        {    51.7802,   2.2013, 1.61340,  10.690, FALSE, 36.90, CLens::GLASS_NONE },
        {    12.8575,   5.5032, 1.00000,   8.758, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   5.5032, 1.00000,   8.187, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -15.5090,   2.2513, 1.64690,   8.239, FALSE, 33.70, CLens::GLASS_NONE },
        {    25.0146,   7.8546, 1.64370,  11.516, FALSE, 48.30, CLens::GLASS_NONE },
        {   -20.7621,   0.2501, 1.00000,  12.415, FALSE,  0.00, CLens::GLASS_NONE },
        {    70.0409,   4.0524, 1.62340,  15.457, FALSE, 56.30, CLens::GLASS_NONE },
        {   -50.5295,   0.0000, 1.00000,  15.495, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Taylor Hobson Cooke Ortal 75 mm f/2 (television, about 1955): the Speed Panchro design as a stand-in (stand-in).
    const CLens::SSurface s_aoCookeOrtal75mm[] =
    {
        {    57.4835,   6.0035, 1.61000,  20.708, FALSE, 53.30, CLens::GLASS_NONE },
        {   296.2729,   0.3752, 1.00000,  19.984, FALSE,  0.00, CLens::GLASS_NONE },
        {    30.0926,  11.2566, 1.61500,  18.446, FALSE, 56.10, CLens::GLASS_NONE },
        {    77.6703,   3.3019, 1.61340,  15.538, FALSE, 36.90, CLens::GLASS_NONE },
        {    19.2863,   8.2548, 1.00000,  13.087, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   8.2548, 1.00000,  12.280, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -23.2636,   3.3770, 1.64690,  12.178, FALSE, 33.70, CLens::GLASS_NONE },
        {    37.5219,  11.7819, 1.64370,  14.219, FALSE, 48.30, CLens::GLASS_NONE },
        {   -31.1432,   0.3752, 1.00000,  15.523, FALSE,  0.00, CLens::GLASS_NONE },
        {   105.0613,   6.0785, 1.62340,  17.290, FALSE, 56.30, CLens::GLASS_NONE },
        {   -75.7942,   0.0000, 1.00000,  17.639, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Taylor Hobson Cooke Ortal 127 mm f/2.8 (television, about 1955): the Speed Panchro design as a stand-in (stand-in).
    const CLens::SSurface s_aoCookeOrtal127mm[] =
    {
        {    97.3388,  10.1659, 1.61000,  24.559, FALSE, 53.30, CLens::GLASS_NONE },
        {   501.6887,   0.6354, 1.00000,  23.484, FALSE,  0.00, CLens::GLASS_NONE },
        {    50.9567,  19.0611, 1.61500,  22.632, FALSE, 56.10, CLens::GLASS_NONE },
        {   131.5217,   5.5913, 1.61340,  18.252, FALSE, 36.90, CLens::GLASS_NONE },
        {    32.6581,  13.9782, 1.00000,  16.012, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  13.9782, 1.00000,  14.853, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -39.3930,   5.7183, 1.64690,  14.352, FALSE, 33.70, CLens::GLASS_NONE },
        {    63.5371,  19.9506, 1.64370,  15.793, FALSE, 48.30, CLens::GLASS_NONE },
        {   -52.7358,   0.6354, 1.00000,  18.034, FALSE,  0.00, CLens::GLASS_NONE },
        {   177.9038,  10.2930, 1.62340,  18.660, FALSE, 56.30, CLens::GLASS_NONE },
        {  -128.3449,   0.0000, 1.00000,  19.210, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Taylor Hobson Cooke Ortal 203 mm f/4 (television, about 1955): the Speed Panchro design as a stand-in (stand-in).
    const CLens::SSurface s_aoCookeOrtal203mm[] =
    {
        {   155.5888,  16.2495, 1.61000,  26.969, FALSE, 53.30, CLens::GLASS_NONE },
        {   801.9119,   1.0156, 1.00000,  25.785, FALSE,  0.00, CLens::GLASS_NONE },
        {    81.4505,  30.4678, 1.61500,  25.291, FALSE, 56.10, CLens::GLASS_NONE },
        {   210.2277,   8.9372, 1.61340,  20.162, FALSE, 36.90, CLens::GLASS_NONE },
        {    52.2015,  22.3430, 1.00000,  18.249, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  22.3430, 1.00000,  16.619, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -62.9667,   9.1403, 1.64690,  16.046, FALSE, 33.70, CLens::GLASS_NONE },
        {   101.5593,  31.8896, 1.64370,  17.098, FALSE, 48.30, CLens::GLASS_NONE },
        {   -84.2942,   1.0156, 1.00000,  19.912, FALSE,  0.00, CLens::GLASS_NONE },
        {   284.3659,  16.4526, 1.62340,  20.055, FALSE, 56.30, CLens::GLASS_NONE },
        {  -205.1497,   0.0000, 1.00000,  20.304, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Polaroid Swinger 100 mm f/12 (1965): a single acrylic meniscus behind its stop (reconstruction).
    const CLens::SSurface s_aoSwinger100mm[] =
    {
        {     0.0000,   6.8387, 1.00000,   4.167, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -24.1716,   2.8282, 1.49170,   5.871, FALSE, 57.40, CLens::GLASS_NONE },
        {   -16.8302,   0.0000, 1.00000,   6.825, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Polaroid Colorpack 114 mm f/8.8 (1969): a three-element glass triplet (reconstruction).
    const CLens::SSurface s_aoColorpack114mm[] =
    {
        {    32.7588,   3.7970, 1.62040,  12.700, FALSE, 60.30, CLens::GLASS_NONE },
        {   410.0837,   7.3228, 1.00000,  11.914, FALSE,  0.00, CLens::GLASS_NONE },
        {   -69.8559,   1.1391, 1.62000,   5.658, FALSE, 36.40, CLens::GLASS_NONE },
        {    33.7506,   2.0480, 1.00000,   5.425, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   7.4313, 1.00000,   5.379, TRUE ,  0.00, CLens::GLASS_NONE },
        {   175.3825,   3.3224, 1.62040,   9.468, FALSE, 60.30, CLens::GLASS_NONE },
        {   -50.8386,   0.0000, 1.00000,  10.289, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Polaroid Big Shot 220 mm f/29 (1971): a single acrylic meniscus, fixed at about 1 m (reconstruction).
    const CLens::SSurface s_aoBigShot220mm[] =
    {
        {     0.0000,  15.0451, 1.00000,   3.793, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -53.1775,   6.2220, 1.49170,   6.350, FALSE, 57.40, CLens::GLASS_NONE },
        {   -37.0265,   0.0000, 1.00000,   7.650, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Polaroid SX-70 116 mm f/8 (1972): four glass elements, a Tessar type, focused by its front element (reconstruction).
    const CLens::SSurface s_aoSx70116mm[] =
    {
        {    33.5632,   3.3256, 1.62040,  11.719, FALSE, 60.30, CLens::GLASS_NONE },
        {   718.6310,   6.9499, 1.00000,  11.067, FALSE,  0.00, CLens::GLASS_NONE },
        {   -77.5898,   0.9977, 1.58140,   6.406, FALSE, 40.80, CLens::GLASS_NONE },
        {    32.2735,   1.8968, 1.00000,   6.157, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  11.0654, 1.00000,   6.083, TRUE ,  0.00, CLens::GLASS_NONE },
        {   368.0000,   0.9977, 1.54810,  11.665, FALSE, 45.80, CLens::GLASS_NONE },
        {    54.3911,   3.3256, 1.62040,  12.499, FALSE, 60.30, CLens::GLASS_NONE },
        {   -56.0868,   0.0000, 1.00000,  12.717, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Leica Noctilux 50 mm f/1.2 (US 3,459,468, Marx and Sindel, 1966): 6 elements, 4 groups, 2 aspheric (patent example).
    const CLens::SSurface s_aoNoctilux50mmF12[] =
    {
        {    57.4979,   6.4941, 1.81264,  26.222, FALSE, 45.20, CLens::GLASS_NONE, 0, { -3.355305363e-07, -3.445563262e-10, 1.088137558e-12, -2.074941724e-15, 1.471901312e-18 } },
        {   228.3431,   0.1998, 1.00000,  25.285, FALSE,  0.00, CLens::GLASS_NONE },
        {    28.7240,  11.2898, 1.88978,  19.979, FALSE, 40.50, CLens::GLASS_NONE },
        {   121.5898,   2.0981, 1.77793,  16.646, FALSE, 25.90, CLens::GLASS_NONE },
        {    17.4342,   6.7439, 1.00000,  13.085, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   6.7439, 1.00000,  12.376, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -22.4796,   1.5486, 1.83106,  12.124, FALSE, 30.00, CLens::GLASS_NONE },
        {    69.1873,   9.0418, 1.88978,  13.732, FALSE, 40.50, CLens::GLASS_NONE },
        {   -33.2199,   0.0500, 1.00000,  15.434, FALSE,  0.00, CLens::GLASS_NONE },
        {    58.9466,   5.8447, 1.68815,  18.946, FALSE, 54.60, CLens::GLASS_NONE },
        {   -53.6014,   0.0000, 1.00000,  18.948, FALSE,  0.00, CLens::GLASS_NONE, 0, { 3.781582801e-06, -3.486395397e-09, -2.047198645e-12, 2.799563425e-15, 1.128814003e-17 } },
    };

        // Leica Noctilux 50 mm f/0.95 (2008): 8 elements, 5 groups, 2 aspheric (reconstruction).
    const CLens::SSurface s_aoNoctilux50mmF095[] =
    {
        {   202.6900,   8.4268, 1.81264,  31.166, FALSE, 45.20, CLens::GLASS_NONE, 0, { -6.227765588e-07, -1.372130607e-10, 1.756615287e-13, -1.989349119e-16, 8.381003837e-20 } },
        {   145.9087,   0.0261, 1.00000,  28.727, FALSE,  0.00, CLens::GLASS_NONE },
        {   138.6316,   3.8928, 1.88300,  28.677, FALSE, 40.80, CLens::GLASS_NONE },
        {  -739.6922,   0.0261, 1.00000,  28.527, FALSE,  0.00, CLens::GLASS_NONE },
        {    33.3534,  14.6497, 1.88978,  24.375, FALSE, 40.50, CLens::GLASS_NONE },
        {   246.2412,   2.7225, 1.77793,  21.489, FALSE, 25.90, CLens::GLASS_NONE },
        {    22.5289,   7.6749, 1.00000,  16.846, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   4.1575, 1.00000,  16.134, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -36.2767,   2.0094, 1.83106,  16.618, FALSE, 30.00, CLens::GLASS_NONE },
        {    28.0959,  11.7327, 1.88978,  18.126, FALSE, 40.50, CLens::GLASS_NONE },
        {   -47.1045,   0.0261, 1.00000,  18.433, FALSE,  0.00, CLens::GLASS_NONE },
        {    43.5495,   8.4344, 1.88300,  21.737, FALSE, 40.80, CLens::GLASS_NONE },
        {  -113.3448,   1.9464, 1.61336,  21.671, FALSE,  0.00, 13 /* n-kzfs4 */ },
        {   249.2500,   0.0000, 1.00000,  21.114, FALSE,  0.00, CLens::GLASS_NONE, 0, { 2.946490118e-06, 5.742733256e-10, -3.304858296e-13, 2.684079736e-16, 6.42746522e-19 } },
    };

        // Canon K35 55 mm T1.3: a Gauss with one aspheric surface, from Canon's FD 55 mm f/1.2 AL line (reconstruction).
    const CLens::SSurface s_aoK3555mm[] =
    {
        {    94.9038,   7.9940, 1.81264,  44.514, FALSE, 45.20, CLens::GLASS_NONE, 0, { -3.977641105e-07, -8.455885235e-11, 2.540826724e-13, -3.197488098e-16, 1.496902488e-19 } },
        {   363.4336,   0.0314, 1.00000,  44.513, FALSE,  0.00, CLens::GLASS_NONE },
        {    32.8588,  13.8972, 1.88978,  27.825, FALSE, 40.50, CLens::GLASS_NONE },
        {    57.7643,   2.5827, 1.77793,  22.084, FALSE, 25.90, CLens::GLASS_NONE },
        {    20.8545,   8.5581, 1.00000,  15.174, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   4.6153, 1.00000,  14.412, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -26.9935,   1.9062, 1.83106,  14.853, FALSE, 30.00, CLens::GLASS_NONE },
        {    32.9804,  11.1301, 1.88978,  17.251, FALSE, 40.50, CLens::GLASS_NONE },
        {   -37.8674,   0.0314, 1.00000,  17.836, FALSE,  0.00, CLens::GLASS_NONE },
        {    81.6763,   7.1946, 1.68815,  19.312, FALSE, 54.60, CLens::GLASS_NONE },
        {  -118.7006,   0.0314, 1.00000,  19.847, FALSE,  0.00, CLens::GLASS_NONE },
        {    52.4535,   3.0774, 1.69350,  22.953, FALSE, 53.30, CLens::GLASS_NONE },
        {    99.8851,   0.0000, 1.00000,  22.985, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Canon K35 85 mm T1.3: a long Gauss with one aspheric surface (reconstruction).
    const CLens::SSurface s_aoK3585mm[] =
    {
        {    72.7564,  11.2701, 1.81264,  33.586, FALSE, 45.20, CLens::GLASS_NONE, 0, { -1.696912139e-07, -7.310284182e-11, 2.295142063e-14, -1.45315007e-17, 3.42264651e-21 } },
        {   155.8652,   0.0497, 1.00000,  31.898, FALSE,  0.00, CLens::GLASS_NONE },
        {    50.6029,  19.5927, 1.88978,  30.373, FALSE, 40.50, CLens::GLASS_NONE },
        {   686.4027,   3.6411, 1.77793,  25.734, FALSE, 25.90, CLens::GLASS_NONE },
        {    28.5754,  10.2370, 1.00000,  20.522, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   5.4397, 1.00000,  19.578, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -41.8065,   2.6899, 1.71740,  20.141, FALSE, 29.50, CLens::GLASS_NONE },
        {   106.5173,   0.0497, 1.00000,  21.558, FALSE,  0.00, CLens::GLASS_NONE },
        {    99.3507,  12.1481, 1.88300,  21.658, FALSE, 40.80, CLens::GLASS_NONE },
        {   -59.1554,   0.0497, 1.00000,  22.286, FALSE,  0.00, CLens::GLASS_NONE },
        {   112.4624,  10.1523, 1.78800,  21.460, FALSE, 47.40, CLens::GLASS_NONE },
        {  -197.7167,   0.0000, 1.00000,  20.578, FALSE,  0.00, CLens::GLASS_NONE },
    };

    // END HISTORIC LENSES

    const CLens::SPrescription s_aoPrescriptions[] =
    {
        { "double-gauss-50mm", "50 mm f/2 double Gauss (US 2,673,491, Tronnier), a classic standard lens",
          s_aoDoubleGauss50, (int)( sizeof( s_aoDoubleGauss50 ) / sizeof( s_aoDoubleGauss50[ 0 ] ) ) },
        // BEGIN APOLLO ENTRIES
        { "biogon-38mm", "Zeiss Biogon 38 mm f/4.5 (US 2,721,499 Ex. 2, Bertele): the SWC's lens",
          s_aoBiogon38mm, (int)( sizeof( s_aoBiogon38mm ) / sizeof( s_aoBiogon38mm[ 0 ] ) ) },
        { "biogon-60mm", "Zeiss Biogon 60 mm f/5.6 (HDC): a reconstruction from the Biogon of US 2,721,499",
          s_aoBiogon60mm, (int)( sizeof( s_aoBiogon60mm ) / sizeof( s_aoBiogon60mm[ 0 ] ) ) },
        { "biogon-60mm-reseau", "Zeiss Biogon 60 mm f/5.6 with the Hasselblad Data Camera's Reseau plate (3 mm, assumed BK7)",
          s_aoBiogon60mmReseau, (int)( sizeof( s_aoBiogon60mmReseau ) / sizeof( s_aoBiogon60mmReseau[ 0 ] ) ) },
        { "planar-80mm", "Zeiss Planar 80 mm f/2.8 (US 2,724,994 Ex. I, Lange): 5 elements, 4 groups",
          s_aoPlanar80mm, (int)( sizeof( s_aoPlanar80mm ) / sizeof( s_aoPlanar80mm[ 0 ] ) ) },
        { "planar-100mm", "Zeiss Planar 100 mm f/3.5: the Planar of US 2,724,994 Ex. II at 100 mm and f/3.5",
          s_aoPlanar100mm, (int)( sizeof( s_aoPlanar100mm ) / sizeof( s_aoPlanar100mm[ 0 ] ) ) },
        { "uv-sonnar-105mm", "Zeiss UV-Sonnar 105 mm f/4.3: a reconstruction, 7 air-spaced silica and CaF2 singlets",
          s_aoUvSonnar105mm, (int)( sizeof( s_aoUvSonnar105mm ) / sizeof( s_aoUvSonnar105mm[ 0 ] ) ) },
        { "sonnar-250mm", "Zeiss Sonnar 250 mm f/5.6: a reconstruction, 4 elements in 3 groups",
          s_aoSonnar250mm, (int)( sizeof( s_aoSonnar250mm ) / sizeof( s_aoSonnar250mm[ 0 ] ) ) },
        { "tele-tessar-500mm", "Zeiss Tele-Tessar 500 mm f/8: a reconstruction, 5 elements in 3 groups",
          s_aoTeleTessar500mm, (int)( sizeof( s_aoTeleTessar500mm ) / sizeof( s_aoTeleTessar500mm[ 0 ] ) ) },
        // END APOLLO ENTRIES
        // BEGIN HISTORIC ENTRIES
        { "petzval-portrait", "Petzval portrait lens, 150 mm f/3.6 (1840): cemented achromat, stop, air-spaced pair (reconstruction)",
          s_aoPetzvalPortrait, (int)( sizeof( s_aoPetzvalPortrait ) / sizeof( s_aoPetzvalPortrait[ 0 ] ) ) },
        { "chevalier-landscape", "Chevalier landscape lens, 380 mm f/15 (1839): the Giroux daguerreotype camera's achromat (reconstruction)",
          s_aoChevalierLandscape, (int)( sizeof( s_aoChevalierLandscape ) / sizeof( s_aoChevalierLandscape[ 0 ] ) ) },
        { "speed-panchro-50mm", "Cooke Speed Panchro 50 mm f/2 (US 1,955,591 example, Lee): 6 elements, 4 groups (patent example)",
          s_aoSpeedPanchro50mm, (int)( sizeof( s_aoSpeedPanchro50mm ) / sizeof( s_aoSpeedPanchro50mm[ 0 ] ) ) },
        { "sonnar-50mm-f1.5", "Zeiss Sonnar 50 mm f/1.5 (US 1,975,678, Bertele, 1932): 7 elements, 3 groups (patent example)",
          s_aoSonnar50mmF15, (int)( sizeof( s_aoSonnar50mmF15 ) / sizeof( s_aoSonnar50mmF15[ 0 ] ) ) },
        { "helios-40-85mm", "Helios 40 85 mm f/1.5: the Biotar f/1.4 of US 1,786,916 Ex. 2 (Merte) at 85 mm and f/1.5 (patent example)",
          s_aoHelios4085mm, (int)( sizeof( s_aoHelios4085mm ) / sizeof( s_aoHelios4085mm[ 0 ] ) ) },
        { "helios-44-2-58mm", "Helios 44-2 58 mm f/2 (the Biotar 58/2): Merte's Biotar reoptimized for f/2 on 35 mm (reconstruction)",
          s_aoHelios44258mm, (int)( sizeof( s_aoHelios44258mm ) / sizeof( s_aoHelios44258mm[ 0 ] ) ) },
        { "super-baltar-50mm", "Bausch & Lomb Super Baltar 50 mm f/2.3: a double Gauss, 6 elements, 4 groups (reconstruction)",
          s_aoSuperBaltar50mm, (int)( sizeof( s_aoSuperBaltar50mm ) / sizeof( s_aoSuperBaltar50mm[ 0 ] ) ) },
        { "nikkor-p-105mm", "Nikkor-P 105 mm f/2.5 (Wakimoto, 1954): a Sonnar, 5 elements, 3 groups (reconstruction)",
          s_aoNikkorP105mm, (int)( sizeof( s_aoNikkorP105mm ) / sizeof( s_aoNikkorP105mm[ 0 ] ) ) },
        { "nikkor-105mm", "Nikkor 105 mm f/2.5 (Shimizu, 1971): a Xenotar type, 5 elements, 4 groups (reconstruction)",
          s_aoNikkor105mm, (int)( sizeof( s_aoNikkor105mm ) / sizeof( s_aoNikkor105mm[ 0 ] ) ) },
        { "summicron-35mm", "Leica Summicron 35 mm f/2 (1958, eight elements): 8 elements, 6 groups (reconstruction)",
          s_aoSummicron35mm, (int)( sizeof( s_aoSummicron35mm ) / sizeof( s_aoSummicron35mm[ 0 ] ) ) },
        { "planar-50mm-f0.7", "Zeiss Planar 50 mm f/0.7 (1966): the Barry Lyndon lens, its rear element 4 mm from the film (reconstruction)",
          s_aoPlanar50mmF07, (int)( sizeof( s_aoPlanar50mmF07 ) / sizeof( s_aoPlanar50mmF07[ 0 ] ) ) },
        { "cooke-xv-312mm", "Cooke Series XV triple convertible, both cells: 312 mm f/6.8 on 8 x 10 (reconstruction)",
          s_aoCookeXv312mm, (int)( sizeof( s_aoCookeXv312mm ) / sizeof( s_aoCookeXv312mm[ 0 ] ) ) },
        { "cooke-xv-front", "Cooke Series XV, front cell alone (the stop behind it), f/12.5 (reconstruction)",
          s_aoCookeXvFront, (int)( sizeof( s_aoCookeXvFront ) / sizeof( s_aoCookeXvFront[ 0 ] ) ) },
        { "cooke-xv-rear", "Cooke Series XV, rear cell alone (the stop in front of it), f/12.5 (reconstruction)",
          s_aoCookeXvRear, (int)( sizeof( s_aoCookeXvRear ) / sizeof( s_aoCookeXvRear[ 0 ] ) ) },
        { "goerz-artar-300mm", "Goerz Artar 300 mm f/9: an apochromatic dialyte, 4 air-spaced elements (modern glass) (reconstruction)",
          s_aoGoerzArtar300mm, (int)( sizeof( s_aoGoerzArtar300mm ) / sizeof( s_aoGoerzArtar300mm[ 0 ] ) ) },
        { "zeiss-protar-200mm", "Zeiss Protar 200 mm f/7.2 (Rudolph, 1890): the first anastigmat, 4 elements, 2 groups (reconstruction)",
          s_aoZeissProtar200mm, (int)( sizeof( s_aoZeissProtar200mm ) / sizeof( s_aoZeissProtar200mm[ 0 ] ) ) },
        { "plasmat-150mm", "Plasmat 150 mm f/5.6 (the type of the Symmar-S, Sironar-N and Nikkor-W): 6 elements, 4 groups, on 4 x 5 (reconstruction)",
          s_aoPlasmat150mm, (int)( sizeof( s_aoPlasmat150mm ) / sizeof( s_aoPlasmat150mm[ 0 ] ) ) },
        { "cooke-ortal-50mm", "Taylor Hobson Cooke Ortal 50 mm f/2 (television, about 1955): the Speed Panchro design as a stand-in (stand-in)",
          s_aoCookeOrtal50mm, (int)( sizeof( s_aoCookeOrtal50mm ) / sizeof( s_aoCookeOrtal50mm[ 0 ] ) ) },
        { "cooke-ortal-75mm", "Taylor Hobson Cooke Ortal 75 mm f/2 (television, about 1955): the Speed Panchro design as a stand-in (stand-in)",
          s_aoCookeOrtal75mm, (int)( sizeof( s_aoCookeOrtal75mm ) / sizeof( s_aoCookeOrtal75mm[ 0 ] ) ) },
        { "cooke-ortal-127mm", "Taylor Hobson Cooke Ortal 127 mm f/2.8 (television, about 1955): the Speed Panchro design as a stand-in (stand-in)",
          s_aoCookeOrtal127mm, (int)( sizeof( s_aoCookeOrtal127mm ) / sizeof( s_aoCookeOrtal127mm[ 0 ] ) ) },
        { "cooke-ortal-203mm", "Taylor Hobson Cooke Ortal 203 mm f/4 (television, about 1955): the Speed Panchro design as a stand-in (stand-in)",
          s_aoCookeOrtal203mm, (int)( sizeof( s_aoCookeOrtal203mm ) / sizeof( s_aoCookeOrtal203mm[ 0 ] ) ) },
        { "swinger-100mm", "Polaroid Swinger 100 mm f/12 (1965): a single acrylic meniscus behind its stop (reconstruction)",
          s_aoSwinger100mm, (int)( sizeof( s_aoSwinger100mm ) / sizeof( s_aoSwinger100mm[ 0 ] ) ) },
        { "colorpack-114mm", "Polaroid Colorpack 114 mm f/8.8 (1969): a three-element glass triplet (reconstruction)",
          s_aoColorpack114mm, (int)( sizeof( s_aoColorpack114mm ) / sizeof( s_aoColorpack114mm[ 0 ] ) ) },
        { "big-shot-220mm", "Polaroid Big Shot 220 mm f/29 (1971): a single acrylic meniscus, fixed at about 1 m (reconstruction)",
          s_aoBigShot220mm, (int)( sizeof( s_aoBigShot220mm ) / sizeof( s_aoBigShot220mm[ 0 ] ) ) },
        { "sx-70-116mm", "Polaroid SX-70 116 mm f/8 (1972): four glass elements, a Tessar type, focused by its front element (reconstruction)",
          s_aoSx70116mm, (int)( sizeof( s_aoSx70116mm ) / sizeof( s_aoSx70116mm[ 0 ] ) ) },
        { "noctilux-50mm-f1.2", "Leica Noctilux 50 mm f/1.2 (US 3,459,468, Marx and Sindel, 1966): 6 elements, 4 groups, 2 aspheric (patent example)",
          s_aoNoctilux50mmF12, (int)( sizeof( s_aoNoctilux50mmF12 ) / sizeof( s_aoNoctilux50mmF12[ 0 ] ) ) },
        { "noctilux-50mm-f0.95", "Leica Noctilux 50 mm f/0.95 (2008): 8 elements, 5 groups, 2 aspheric (reconstruction)",
          s_aoNoctilux50mmF095, (int)( sizeof( s_aoNoctilux50mmF095 ) / sizeof( s_aoNoctilux50mmF095[ 0 ] ) ) },
        { "k35-55mm", "Canon K35 55 mm T1.3: a Gauss with one aspheric surface, from Canon's FD 55 mm f/1.2 AL line (reconstruction)",
          s_aoK3555mm, (int)( sizeof( s_aoK3555mm ) / sizeof( s_aoK3555mm[ 0 ] ) ) },
        { "k35-85mm", "Canon K35 85 mm T1.3: a long Gauss with one aspheric surface (reconstruction)",
          s_aoK3585mm, (int)( sizeof( s_aoK3585mm ) / sizeof( s_aoK3585mm[ 0 ] ) ) },
        // END HISTORIC ENTRIES
    };

        // Afocal attachments, front to back; the last surface's thickness is
        // the gap the lens gives. Both are reconstructions: achromatic
        // doublets of BK7 and SF2 in a reversed Galilean telescope, made
        // afocal paraxially and bent to cut their spherical aberration (the
        // Kollmorgen's under 0.01 degree at full aperture, the Kowa's 0.11).
        //
        // A 2x anamorphic in the manner of Kowa's 1960s attachments for
        // Bell & Howell and others: a negative cylindrical doublet, then a
        // positive one twice its focal length, both curved across x only,
        // so the lens sees twice as wide a field across and the same up and
        // down. Its focus ring moves the front doublet (the gap after
        // surface 3).
    const CLens::SSurface s_aoKowaAnamorphic2x[] =
    {
        {   -95.0000,   4.0000, 1.51680,  27.000, FALSE, 64.17, CLens::GLASS_NONE, 0.0, { 0, 0, 0, 0, 0 }, CLens::CYLINDER_X },
        {    32.9000,   5.0000, 1.64770,  27.000, FALSE, 33.85, CLens::GLASS_NONE, 0.0, { 0, 0, 0, 0, 0 }, CLens::CYLINDER_X },
        {    75.9000,  98.6755, 1.00000,  27.000, FALSE,  0.00, CLens::GLASS_NONE, 0.0, { 0, 0, 0, 0, 0 }, CLens::CYLINDER_X },
        {    80.0000,   6.0000, 1.51680,  24.000, FALSE, 64.17, CLens::GLASS_NONE, 0.0, { 0, 0, 0, 0, 0 }, CLens::CYLINDER_X },
        {  -125.5000,   3.0000, 1.64770,  24.000, FALSE, 33.85, CLens::GLASS_NONE, 0.0, { 0, 0, 0, 0, 0 }, CLens::CYLINDER_X },
        {  1562.0000,  10.0000, 1.00000,  24.000, FALSE,  0.00, CLens::GLASS_NONE, 0.0, { 0, 0, 0, 0, 0 }, CLens::CYLINDER_X },
    };

        // A 0.73x wide-angle adapter after the Kollmorgen projection
        // attachment Ed DiGiulio fitted to the Planar 50 mm f/0.7 for Barry
        // Lyndon, making it about 36.5 mm: spherical, so the picture stays
        // round.
    const CLens::SSurface s_aoKollmorgenAdapter[] =
    {
        {  -514.4220,   5.0000, 1.51680,  40.000, FALSE, 64.17, CLens::GLASS_NONE },
        {    48.5080,   7.0000, 1.64770,  40.000, FALSE, 33.85, CLens::GLASS_NONE },
        {    73.9910,  47.9110, 1.00000,  40.000, FALSE,  0.00, CLens::GLASS_NONE },
        {   159.0720,  12.0000, 1.51680,  48.000, FALSE, 64.17, CLens::GLASS_NONE },
        {  -188.2630,   5.0000, 1.64770,  48.000, FALSE, 33.85, CLens::GLASS_NONE },
        {  -242.6780,   5.0000, 1.00000,  48.000, FALSE,  0.00, CLens::GLASS_NONE },
    };

    const CLens::SAttachment s_aoAttachments[] =
    {
        { "kowa-anamorphic-2x", "2x anamorphic attachment, after Kowa's for Bell & Howell (1960s): cylindrical doublets, the front one focusing (reconstruction)",
          s_aoKowaAnamorphic2x, (int)( sizeof( s_aoKowaAnamorphic2x ) / sizeof( s_aoKowaAnamorphic2x[ 0 ] ) ), 2 },
        { "kollmorgen-0.73x", "Kollmorgen 0.73x wide-angle adapter, as fitted to the Planar 50 mm f/0.7 for Barry Lyndon (reconstruction)",
          s_aoKollmorgenAdapter, (int)( sizeof( s_aoKollmorgenAdapter ) / sizeof( s_aoKollmorgenAdapter[ 0 ] ) ), -1 },
    };

        // Another point in the unit square for a ray's nTry-th cast, from
        // its first point: a hash of the two, so it is the same on every run
        // and in every task.
        // Rays from the film gathered to be traced together (CLens::TraceMany).
    struct SRayBatch
    {
        std::vector<FLT>            anOX, anOY, anOZ, anDX, anDY, anDZ;
        std::vector<unsigned char>  abPassed;

        void Clear( void )
        {
            anOX.clear(); anOY.clear(); anOZ.clear(); anDX.clear(); anDY.clear(); anDZ.clear(); abPassed.clear();
        }
        void Add( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ] )
        {
            anOX.push_back( anOrigin[ 0 ] ); anOY.push_back( anOrigin[ 1 ] ); anOZ.push_back( anOrigin[ 2 ] );
            anDX.push_back( anDirection[ 0 ] ); anDY.push_back( anDirection[ 1 ] ); anDZ.push_back( anDirection[ 2 ] );
        }
        int Size( void ) const { return (int)anOX.size(); }
    };

    void RetryPoint( FLT nU, FLT nV, int nTry, FLT &nNextU, FLT &nNextV )
    {
        double      dU = (double)nU;
        double      dV = (double)nV;
        uint64_t    nBitsU, nBitsV;

        memcpy( &nBitsU, &dU, sizeof( nBitsU ) );
        memcpy( &nBitsV, &dV, sizeof( nBitsV ) );

        uint64_t nKey = nBitsU ^ ( nBitsV * 0x9E3779B97F4A7C15ull ) ^ ( (uint64_t)nTry << 56 );

        for ( int nRound = 0; nRound < 2; nRound++ )
        {
            nKey += 0x9E3779B97F4A7C15ull;

            uint64_t nMix = nKey;

            nMix = ( nMix ^ ( nMix >> 30 ) ) * 0xBF58476D1CE4E5B9ull;
            nMix = ( nMix ^ ( nMix >> 27 ) ) * 0x94D049BB133111EBull;
            nMix ^= nMix >> 31;
            ( nRound == 0 ? nNextU : nNextV ) = (FLT)( (double)( nMix >> 11 ) / 9007199254740992.0 );
        }
    }

        // Shirley and Chiu's concentric map from the unit square to the unit
        // disc, which keeps an even spread even.
    void ConcentricDisc( FLT nU, FLT nV, FLT &nX, FLT &nY )
    {
        FLT nA = ( 2.0 * nU ) - 1.0;
        FLT nB = ( 2.0 * nV ) - 1.0;
        FLT nRadius = 0.0;
        FLT nAngle = 0.0;

        if ( nA != 0.0 || nB != 0.0 )
        {
            if ( ( nA * nA ) > ( nB * nB ) )
            {
                nRadius = nA;
                nAngle = ( PI / 4.0 ) * ( nB / nA );
            }
            else
            {
                nRadius = nB;
                nAngle = ( PI / 2.0 ) - ( ( PI / 4.0 ) * ( nA / nB ) );
            }
        }
        nX = nRadius * COS( nAngle );
        nY = nRadius * SIN( nAngle );
    }

    void Normalize( FLT anVector[ 3 ] )
    {
        FLT nLength = SQRT( ( anVector[ 0 ] * anVector[ 0 ] ) + ( anVector[ 1 ] * anVector[ 1 ] ) + ( anVector[ 2 ] * anVector[ 2 ] ) );

        if ( nLength > 0.0 )
        {
            anVector[ 0 ] /= nLength;
            anVector[ 1 ] /= nLength;
            anVector[ 2 ] /= nLength;
        }
    }
}

const CLens::SPrescription *CLens::GetPrescriptions( int &nCount )
{
    nCount = (int)( sizeof( s_aoPrescriptions ) / sizeof( s_aoPrescriptions[ 0 ] ) );
    return s_aoPrescriptions;
}

const CLens::SAttachment *CLens::GetAttachments( int &nCount )
{
    nCount = (int)( sizeof( s_aoAttachments ) / sizeof( s_aoAttachments[ 0 ] ) );
    return s_aoAttachments;
}

BOOL CLens::SetAttachment( const char *strName, FLT nGap )
{
    if ( strName == NULL || strName[ 0 ] == '\0' )
    {
        m_strAttachment.clear();
        m_nAttachmentGap = nGap;
        Combine();
        return TRUE;
    }

    int                 nCount;
    const SAttachment  *aoAttachments = GetAttachments( nCount );

    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( strcmp( aoAttachments[ nIndex ].strName, strName ) == 0 )
        {
            m_strAttachment = strName;
            m_nAttachmentGap = nGap;
            Combine();
            return TRUE;
        }
    }
    return FALSE;
}

void CLens::Combine( void )
{
    int                 nCount;
    const SAttachment  *aoAttachments = GetAttachments( nCount );

    m_aoSurfaces.clear();
    m_nAttachmentSurfaces = 0;
    m_nFocusSurface = -1;
    for ( int nIndex = 0; nIndex < nCount && ! m_strAttachment.empty(); nIndex++ )
    {
        if ( m_strAttachment == aoAttachments[ nIndex ].strName )
        {
            m_aoSurfaces.assign( aoAttachments[ nIndex ].aoSurfaces, aoAttachments[ nIndex ].aoSurfaces + aoAttachments[ nIndex ].nSurfaces );
            m_aoSurfaces.back().nThickness = m_nAttachmentGap;
            m_nAttachmentSurfaces = aoAttachments[ nIndex ].nSurfaces;
            m_nFocusSurface = aoAttachments[ nIndex ].nFocusSurface;
        }
    }
    m_aoSurfaces.insert( m_aoSurfaces.end(), m_aoPrime.begin(), m_aoPrime.end() );
    m_nPlateSurfaces = 0;
    if ( m_nPlateThickness > 0.0 && ! m_aoSurfaces.empty() )
    {
            // The rear filter: its glass, then air again. Prepare sizes it.
        SSurface    oPlate = SSurface();
        int         nGlass = m_strPlateGlass.empty() ? (int)GLASS_NONE : GlassByName( m_strPlateGlass );

        m_aoSurfaces.back().nThickness = m_nPlateGap;
        oPlate.nRadius = 0.0;
        oPlate.nThickness = m_nPlateThickness;
        oPlate.nGlass = nGlass;
        oPlate.nIor = ( nGlass != GLASS_NONE ) ? SellmeierIndex( nGlass, WAVELENGTH_D ) : 1.53;
        oPlate.nAperture = m_aoSurfaces.back().nAperture;
        m_aoSurfaces.push_back( oPlate );
        oPlate.nThickness = 0.0;
        oPlate.nGlass = GLASS_NONE;
        oPlate.nIor = 1.0;
        m_aoSurfaces.push_back( oPlate );
        m_nPlateSurfaces = 2;
    }
    m_bAnamorphic = FALSE;
    for ( size_t nSurface = 0; nSurface < m_aoSurfaces.size(); nSurface++ )
    {
        if ( m_aoSurfaces[ nSurface ].nCylinder != CYLINDER_NONE )
            m_bAnamorphic = TRUE;
    }
    m_bPrepared = FALSE;
    for ( int nChannel = 0; nChannel < 4; nChannel++ )
        m_anIorTable[ nChannel ].clear();
}

void CLens::SetRearPlate( FLT nThickness, FLT nGap, const std::string &strGlass )
{
    if ( nThickness < 0.0 )
        nThickness = 0.0;
    if ( nThickness == m_nPlateThickness && ( nThickness == 0.0 || ( nGap == m_nPlateGap && strGlass == m_strPlateGlass ) ) )
        return;
    m_nPlateThickness = nThickness;
    m_nPlateGap = nGap;
    m_strPlateGlass = strGlass;
    Combine();
}

void CLens::PlaceVertices( void )
{
    m_anVertexZ.assign( m_aoSurfaces.size(), 0.0 );
    for ( size_t nIndex = 1; nIndex < m_aoSurfaces.size(); nIndex++ )
    {
        m_anVertexZ[ nIndex ] = m_anVertexZ[ nIndex - 1 ] + m_aoSurfaces[ nIndex - 1 ].nThickness;
        if ( (int)nIndex - 1 == m_nFocusSurface )
            m_anVertexZ[ nIndex ] += m_nFocusShift;
    }
}

CLens::CLens( void ) :
    m_nAttachmentGap( 10.0 ),
    m_nAttachmentSurfaces( 0 ),
    m_nFocusSurface( -1 ),
    m_nFocusShift( 0.0 ),
    m_bAnamorphic( FALSE ),
    m_nSqueeze( 1.0 ),
    m_nFNumber( 0.0 ),
    m_nFocusDistance( 0.0 ),
    m_nSensorWidth( 36.0 ),
    m_nMillimetersPerUnit( 1000.0 ),
    m_nSeed( 0 ),
    m_bChromatic( TRUE ),
    m_nBlades( 0 ),
    m_nBladeRounding( 0.0 ),
    m_nBladeRotation( 0.0 ),
    m_bBladed( FALSE ),
    m_nCoating( COATING_NONE ),
    m_nGhosts( 0.0 ),
    m_nTransmission( 1.0 ),
    m_bExtension( FALSE ),
    m_nExtension( 0.0 ),
    m_nFilmRadius( 0.0 ),
    m_nPlateThickness( 0.0 ),
    m_nPlateGap( 1.0 ),
    m_nPlateSurfaces( 0 ),
    m_bMoved( FALSE ),
    m_nPivotZ( 0.0 ),
    m_nFilmSpread( 0.0 ),
    m_nBellows( 1.0 ),
    m_nImageCircle( 0.0 ),
    m_nFocalLength( 0.0 ),
    m_nWideOpen( 0.0 ),
    m_nStopRadius( 0.0 ),
    m_nSensorZ( 0.0 ),
    m_nFocusedAt( 0.0 ),
    m_nExposure( 1.0 ),
    m_bPrepared( FALSE ),
    m_nPupilReach( 0.0 )
{
    for ( int nIndex = 0; nIndex < 9; nIndex++ )
        m_anFrontTurn[ nIndex ] = m_anBackTurn[ nIndex ] = ( nIndex % 4 == 0 ) ? 1.0 : 0.0;
}

BOOL CLens::SetPrescription( const char *strName )
{
    int                     nCount;
    const SPrescription    *aoPrescriptions = GetPrescriptions( nCount );

    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( strcmp( aoPrescriptions[ nIndex ].strName, strName ) == 0 )
        {
            m_aoPrime.assign( aoPrescriptions[ nIndex ].aoSurfaces,
                              aoPrescriptions[ nIndex ].aoSurfaces + aoPrescriptions[ nIndex ].nSurfaces );
            m_strPrescription = strName;
                // A Sellmeier glass's d-line index, exactly as traced.
            for ( size_t nSurface = 0; nSurface < m_aoPrime.size(); nSurface++ )
            {
                if ( m_aoPrime[ nSurface ].nGlass != GLASS_NONE )
                    m_aoPrime[ nSurface ].nIor = SellmeierIndex( m_aoPrime[ nSurface ].nGlass, WAVELENGTH_D );
            }
            Combine();
            return TRUE;
        }
    }
    return FALSE;
}

void CLens::SetSurfaces( const std::vector<SSurface> &aoSurfaces )
{
    m_aoPrime = aoSurfaces;
    m_strPrescription.clear();
    Combine();
}

FLT CLens::IorAt( int nIndex, int nChannel ) const
{
        // A single wavelength has no table: work it out each time.
    if ( IsSpectral( nChannel ) )
        return WorkOutIor( nIndex, nChannel );

    const std::vector<FLT> &anTable = m_anIorTable[ ( nChannel >= 0 && nChannel < 4 ) ? nChannel : 0 ];

    if ( (size_t)( nIndex + 1 ) < anTable.size() && anTable.size() == m_aoSurfaces.size() + 1 )
        return anTable[ (size_t)( nIndex + 1 ) ];
    return WorkOutIor( nIndex, nChannel );
}

FLT CLens::WorkOutIor( int nIndex, int nChannel ) const
{
    if ( nIndex < 0 )
        return 1.0;

    const SSurface &oSurface = m_aoSurfaces[ (size_t)nIndex ];

    if ( ! m_bChromatic )
        return oSurface.nIor;
    if ( oSurface.nGlass != GLASS_NONE )
    {
            // Green, and every channel traced together, are at the d line,
            // which is the surface's nIor.
        if ( nChannel == CHANNEL_ALL || nChannel == CHANNEL_GREEN )
            return oSurface.nIor;
        if ( IsSpectral( nChannel ) )
            return SellmeierIndex( oSurface.nGlass, ChannelWavelength( nChannel ) / 1000.0 );
        return SellmeierIndex( oSurface.nGlass, ( nChannel == CHANNEL_RED ) ? WAVELENGTH_C : WAVELENGTH_F );
    }
    return DispersedIndex( oSurface.nIor, oSurface.nAbbe, nChannel );
}

namespace
{
        // The Sellmeier glasses: n^2 = 1 + sum of B_i L^2 / ( L^2 - C_i ),
        // L in micrometers. The crystals give C_i as wavelengths (squared
        // here); the Schott glasses as squared wavelengths, from Schott's
        // optical glass data sheets (their nd and vd checked against the
        // catalogue to 3e-4 and 0.05).
    struct SGlass
    {
        const char *strName;
        double      adB[ 3 ];
        double      adC[ 3 ];
        bool        bWavelengths;   // adC are wavelengths, to be squared
        const char *strNote;
    };

    const SGlass s_aoGlasses[] =
    {
        { NULL, { 0, 0, 0 }, { 0, 0, 0 }, false, NULL },
            // I. H. Malitson, JOSA 55 (1965), fused silica, 0.21-3.71 um,
            // and Applied Optics 2 (1963), calcium fluoride, 0.23-9.7 um.
        { "fused-silica", { 0.6961663, 0.4079426, 0.8974794 }, { 0.0684043, 0.1162414, 9.896161 }, true, "fused silica" },
        { "calcium-fluoride", { 0.5675888, 0.4710914, 3.8484723 }, { 0.050263605, 0.1003909, 34.649040 }, true, "calcium fluoride" },
        { "n-bk7", { 1.03961212, 0.231792344, 1.01046945 }, { 0.00600069867, 0.0200179144, 103.560653 }, false, "borosilicate crown 517/642" },
        { "k5", { 1.08511833, 0.199562005, 0.930511663 }, { 0.00661099503, 0.024110866, 111.982777 }, false, "crown 522/595" },
        { "n-bak4", { 1.28834642, 0.132817724, 0.945395373 }, { 0.00779980626, 0.0315631177, 105.965875 }, false, "barium crown 569/560" },
        { "n-sk4", { 1.32993741, 0.228542996, 0.988465211 }, { 0.00716874107, 0.0246455892, 100.886364 }, false, "dense crown 613/586" },
        { "n-sk16", { 1.34317774, 0.241144399, 0.994317969 }, { 0.00704687339, 0.0229005, 92.7508526 }, false, "dense crown 620/603" },
        { "n-ssk8", { 1.44857867, 0.117965926, 1.06937528 }, { 0.00869310149, 0.0421566593, 111.300666 }, false, "extra dense crown 618/498" },
        { "n-fk51a", { 0.971247817, 0.216901417, 0.904651666 }, { 0.00472301995, 0.0153575612, 168.68133 }, false, "fluor crown 487/845, anomalous dispersion" },
        { "n-lak9", { 1.46231905, 0.344399589, 1.15508372 }, { 0.00724270156, 0.0243353131, 85.4686868 }, false, "lanthanum crown 691/547" },
        { "n-laf2", { 1.80984227, 0.15729555, 1.0930037 }, { 0.0101711622, 0.0442431765, 100.687748 }, false, "lanthanum flint 744/449" },
        { "llf1", { 1.21640125, 0.13366454, 0.883399468 }, { 0.00857807248, 0.0420143003, 107.59306 }, false, "extra light flint 548/458" },
        { "n-kzfs4", { 1.35055424, 0.197575506, 1.09962992 }, { 0.0087628207, 0.0371767201, 90.3866994 }, false, "short flint 613/445, anomalous dispersion" },
        { "f2", { 1.34533359, 0.209073176, 0.937357162 }, { 0.00997743871, 0.0470450767, 111.886764 }, false, "flint 620/364" },
        { "sf2", { 1.40301821, 0.231767504, 0.939056586 }, { 0.0105795466, 0.0493226978, 112.405955 }, false, "dense flint 648/339" },
        { "sf5", { 1.52481889, 0.187085527, 1.42729015 }, { 0.011254756, 0.0588995392, 129.141675 }, false, "dense flint 673/322" },
        { "n-sf6", { 1.77931763, 0.338149866, 2.08734474 }, { 0.0133714182, 0.0617533621, 174.01759 }, false, "dense flint 805/254" },
        { "n-sf10", { 1.62153902, 0.256287842, 1.64447552 }, { 0.0122241457, 0.0595736775, 147.468793 }, false, "dense flint 728/285" },
    };
    const int s_nGlasses = (int)( sizeof( s_aoGlasses ) / sizeof( s_aoGlasses[ 0 ] ) );
}

FLT CLens::SellmeierIndex( int nGlass, FLT nMicrometers )
{
    if ( nGlass <= GLASS_NONE || nGlass >= s_nGlasses )
        return 1.0;

    const SGlass   &oGlass = s_aoGlasses[ nGlass ];
    double          dSquare = (double)nMicrometers * (double)nMicrometers;
    double          dSum = 1.0;

    for ( int nTerm = 0; nTerm < 3; nTerm++ )
    {
        double dC = oGlass.bWavelengths ? oGlass.adC[ nTerm ] * oGlass.adC[ nTerm ] : oGlass.adC[ nTerm ];

        dSum += oGlass.adB[ nTerm ] * dSquare / ( dSquare - dC );
    }
    return (FLT)sqrt( dSum );
}

const char *CLens::GlassName( int nGlass )
{
    return ( nGlass > GLASS_NONE && nGlass < s_nGlasses ) ? s_aoGlasses[ nGlass ].strName : NULL;
}

int CLens::GlassByName( const std::string &strName )
{
    for ( int nGlass = 1; nGlass < s_nGlasses; nGlass++ )
    {
        if ( strName == s_aoGlasses[ nGlass ].strName )
            return nGlass;
    }
    return GLASS_NONE;
}

int CLens::GlassCount( void )
{
    return s_nGlasses - 1;
}

const char *CLens::GlassNote( int nGlass )
{
    return ( nGlass > GLASS_NONE && nGlass < s_nGlasses ) ? s_aoGlasses[ nGlass ].strNote : NULL;
}

int CLens::WavelengthChannel( FLT nNanometers )
{
    return CHANNEL_SPECTRAL + (int)floor( ( nNanometers * 100.0 ) + 0.5 );
}

FLT CLens::IndexAt( FLT nIor, FLT nAbbe, FLT nMicrometers )
{
        // Cauchy's n = A + B / wavelength^2, through n at the d line and the
        // Abbe number V = ( n_d - 1 ) / ( n_F - n_C ).
    FLT nB = ( nIor - 1.0 ) /
             ( nAbbe * ( ( 1.0 / ( WAVELENGTH_F * WAVELENGTH_F ) ) - ( 1.0 / ( WAVELENGTH_C * WAVELENGTH_C ) ) ) );
    FLT nA = nIor - ( nB / ( WAVELENGTH_D * WAVELENGTH_D ) );

    return nA + ( nB / ( nMicrometers * nMicrometers ) );
}

FLT CLens::DispersedIndex( FLT nIor, FLT nAbbe, int nChannel )
{
    if ( nChannel == CHANNEL_ALL || nChannel == CHANNEL_GREEN || ! ( nAbbe > 0.0 ) || nIor == 1.0 )
        return nIor;
    if ( IsSpectral( nChannel ) )
        return IndexAt( nIor, nAbbe, ChannelWavelength( nChannel ) / 1000.0 );
    return IndexAt( nIor, nAbbe, ( nChannel == CHANNEL_RED ) ? WAVELENGTH_C : WAVELENGTH_F );
}

BOOL CLens::IsChromatic( void ) const
{
    if ( ! m_bChromatic )
        return FALSE;
    for ( size_t nIndex = 0; nIndex < m_aoSurfaces.size(); nIndex++ )
    {
        if ( ( m_aoSurfaces[ nIndex ].nAbbe > 0.0 && m_aoSurfaces[ nIndex ].nIor != 1.0 ) ||
             m_aoSurfaces[ nIndex ].nGlass != GLASS_NONE )
            return TRUE;
    }
    return FALSE;
}

FLT CLens::FocalLengthIn( int nChannel ) const
{
    FLT anOrigin[ 3 ] = { 0.0, PARAXIAL_HEIGHT, -1.0 };
    FLT anDirection[ 3 ] = { 0.0, 0.0, 1.0 };

    if ( ! m_bPrepared || ! Trace( anOrigin, anDirection, TRUE, 1e300, nChannel ) || anDirection[ 1 ] >= 0.0 )
        return 0.0;
    return -PARAXIAL_HEIGHT / ( anDirection[ 1 ] / anDirection[ 2 ] );
}

BOOL CLens::IsAspheric( const SSurface &oSurface )
{
    if ( oSurface.nConic != 0.0 )
        return TRUE;
    for ( int nTerm = 0; nTerm < 5; nTerm++ )
    {
        if ( oSurface.anAspheric[ nTerm ] != 0.0 )
            return TRUE;
    }
    return FALSE;
}

BOOL CLens::AsphereSag( const SSurface &oSurface, FLT nR2, FLT &nSag, FLT *pnSlope )
{
    FLT nC = ( oSurface.nRadius != 0.0 ) ? 1.0 / oSurface.nRadius : 0.0;
    FLT nK = 1.0 + oSurface.nConic;
    FLT nUnder = 1.0 - ( nK * nC * nC * nR2 );

    if ( nUnder < 0.0 )
        return FALSE;

    FLT nRoot = SQRT( nUnder );
    FLT nPower = nR2;                       // r^4 for A4, then r^6, ...
    FLT nSlope = 0.0;

        // The conic: c r^2 / ( 1 + root ), whose slope in r^2 is
        // c / ( 2 root ) (the same for every k, as the derivative shows).
    nSag = ( nC * nR2 ) / ( 1.0 + nRoot );
    if ( pnSlope )
        nSlope = ( nRoot > 0.0 ) ? nC / ( 2.0 * nRoot ) : 1e300;
    for ( int nTerm = 0; nTerm < 5; nTerm++ )
    {
            // A_(2m+4) r^(2m+4) = A (r^2)^(m+2); slope (m+2) A (r^2)^(m+1).
        nSlope += (FLT)( nTerm + 2 ) * oSurface.anAspheric[ nTerm ] * nPower;
        nPower *= nR2;
        nSag += oSurface.anAspheric[ nTerm ] * nPower;
    }
    if ( pnSlope )
        *pnSlope = nSlope;
    return TRUE;
}

BOOL CLens::Meet( int nIndex, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT anHit[ 3 ], FLT anNormal[ 3 ] ) const
{
    const SSurface &oSurface = m_aoSurfaces[ (size_t)nIndex ];
    FLT             nVertex = m_anVertexZ[ (size_t)nIndex ];

    if ( IsAspheric( oSurface ) )
    {
            // An asphere: Newton's method on where the ray's depth
            // behind the vertex plane equals the surface's sag, from
            // where it meets the vertex plane.
        if ( anDirection[ 2 ] == 0.0 )
            return FALSE;

        FLT  nT = ( nVertex - anOrigin[ 2 ] ) / anDirection[ 2 ];
        BOOL bFound = FALSE;

        for ( int nStep = 0; nStep < 40; nStep++ )
        {
            FLT nX = anOrigin[ 0 ] + ( nT * anDirection[ 0 ] );
            FLT nY = anOrigin[ 1 ] + ( nT * anDirection[ 1 ] );
            FLT nZ = anOrigin[ 2 ] + ( nT * anDirection[ 2 ] ) - nVertex;
            FLT nSag, nSlope;

            if ( ! AsphereSag( oSurface, ( nX * nX ) + ( nY * nY ), nSag, &nSlope ) )
                return FALSE;

            FLT nMiss = nZ - nSag;
            FLT nRate = anDirection[ 2 ] - ( nSlope * 2.0 * ( ( nX * anDirection[ 0 ] ) + ( nY * anDirection[ 1 ] ) ) );

            if ( nRate == 0.0 )
                return FALSE;

            FLT nStepT = nMiss / nRate;

            nT -= nStepT;
            if ( ABS( nStepT ) < 1e-12 * ( 1.0 + ABS( nT ) ) )
            {
                bFound = TRUE;
                break;
            }
        }
        if ( ! bFound || nT <= LENS_EPSILON )
            return FALSE;
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );

        FLT nSag, nSlope;

        if ( ! AsphereSag( oSurface, ( anHit[ 0 ] * anHit[ 0 ] ) + ( anHit[ 1 ] * anHit[ 1 ] ), nSag, &nSlope ) )
            return FALSE;
            // The surface is z = vertex + sag( x^2 + y^2 ); its normal,
            // toward the scene at the vertex, is ( 2 x s', 2 y s', -1 ).
        anNormal[ 0 ] = 2.0 * anHit[ 0 ] * nSlope;
        anNormal[ 1 ] = 2.0 * anHit[ 1 ] * nSlope;
        anNormal[ 2 ] = -1.0;
        Normalize( anNormal );
    }
    else if ( oSurface.nRadius == 0.0 )
    {
            // A flat surface.
        if ( anDirection[ 2 ] == 0.0 )
            return FALSE;

        FLT nT = ( nVertex - anOrigin[ 2 ] ) / anDirection[ 2 ];

        if ( nT <= LENS_EPSILON )
            return FALSE;
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );
        anNormal[ 0 ] = 0.0;
        anNormal[ 1 ] = 0.0;
        anNormal[ 2 ] = -1.0;
    }
    else if ( oSurface.nCylinder != CYLINDER_NONE )
    {
            // A cylinder whose axis runs across the lens (along y for one
            // curved in x-z, along x for one curved in y-z): the circle of
            // its section, met in that plane.
        int nAcross = ( oSurface.nCylinder == CYLINDER_X ) ? 0 : 1;
        FLT nCenterZ = nVertex + oSurface.nRadius;
        FLT nFromU = anOrigin[ nAcross ];
        FLT nFromZ = anOrigin[ 2 ] - nCenterZ;
        FLT nA = ( anDirection[ nAcross ] * anDirection[ nAcross ] ) + ( anDirection[ 2 ] * anDirection[ 2 ] );
        FLT nB = ( nFromU * anDirection[ nAcross ] ) + ( nFromZ * anDirection[ 2 ] );
        FLT nC = ( nFromU * nFromU ) + ( nFromZ * nFromZ ) - ( oSurface.nRadius * oSurface.nRadius );
        FLT nDiscriminant = ( nB * nB ) - ( nA * nC );
        BOOL bFound = FALSE;

        if ( nA <= 0.0 || nDiscriminant < 0.0 )
            return FALSE;

        FLT anRoots[ 2 ] = { ( -nB - SQRT( nDiscriminant ) ) / nA, ( -nB + SQRT( nDiscriminant ) ) / nA };

        for ( int nRoot = 0; nRoot < 2 && ! bFound; nRoot++ )
        {
            FLT nT = anRoots[ nRoot ];

            if ( nT <= LENS_EPSILON )
                continue;
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );
            if ( ( anHit[ 2 ] - nCenterZ ) * oSurface.nRadius < 0.0 )
                bFound = TRUE;
        }
        if ( ! bFound )
            return FALSE;
        anNormal[ 0 ] = anNormal[ 1 ] = 0.0;
        anNormal[ nAcross ] = anHit[ nAcross ] / oSurface.nRadius;
        anNormal[ 2 ] = ( anHit[ 2 ] - nCenterZ ) / oSurface.nRadius;
    }
    else
    {
            // A sphere centered on the axis. Of the two places the ray
            // meets it, the surface is the one on the vertex's side of
            // the center.
        FLT anCenter[ 3 ] = { 0.0, 0.0, nVertex + oSurface.nRadius };
        FLT anFromCenter[ 3 ] = { anOrigin[ 0 ] - anCenter[ 0 ], anOrigin[ 1 ] - anCenter[ 1 ], anOrigin[ 2 ] - anCenter[ 2 ] };
        FLT nB = ( anFromCenter[ 0 ] * anDirection[ 0 ] ) + ( anFromCenter[ 1 ] * anDirection[ 1 ] ) + ( anFromCenter[ 2 ] * anDirection[ 2 ] );
        FLT nC = ( anFromCenter[ 0 ] * anFromCenter[ 0 ] ) + ( anFromCenter[ 1 ] * anFromCenter[ 1 ] ) +
                 ( anFromCenter[ 2 ] * anFromCenter[ 2 ] ) - ( oSurface.nRadius * oSurface.nRadius );
        FLT nDiscriminant = ( nB * nB ) - nC;
        BOOL bFound = FALSE;

        if ( nDiscriminant < 0.0 )
            return FALSE;

        FLT anRoots[ 2 ] = { -nB - SQRT( nDiscriminant ), -nB + SQRT( nDiscriminant ) };

        for ( int nRoot = 0; nRoot < 2 && ! bFound; nRoot++ )
        {
            FLT nT = anRoots[ nRoot ];

            if ( nT <= LENS_EPSILON )
                continue;
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );
            if ( ( anHit[ 2 ] - anCenter[ 2 ] ) * oSurface.nRadius < 0.0 )
                bFound = TRUE;
        }
        if ( ! bFound )
            return FALSE;

            // Points toward the scene at the vertex, whatever the sign
            // of the radius.
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anNormal[ nAxis ] = ( anHit[ nAxis ] - anCenter[ nAxis ] ) / oSurface.nRadius;
    }

    return TRUE;
}

BOOL CLens::Step( int nIndex, FLT anOrigin[ 3 ], FLT anDirection[ 3 ], BOOL bForward, BOOL bReflect, FLT nStopRadius, int nChannel,
                  std::vector<FLT> *panPath ) const
{
    const SSurface &oSurface = m_aoSurfaces[ (size_t)nIndex ];
    FLT             nBefore = IorAt( nIndex - 1, nChannel );
    FLT             nAfter = IorAt( nIndex, nChannel );
    FLT             anHit[ 3 ];
    FLT             anNormal[ 3 ];

    if ( ! Meet( nIndex, anOrigin, anDirection, anHit, anNormal ) )
        return FALSE;

        // Past the surface's edge (or the stop's opening) is the barrel.
    if ( oSurface.bStop && m_bBladed )
    {
        if ( ! InsideStop( anHit[ 0 ], anHit[ 1 ], nStopRadius ) )
            return FALSE;
    }
    else
    {
        FLT nLimit = oSurface.bStop ? nStopRadius : oSurface.nAperture;

        if ( ( ( anHit[ 0 ] * anHit[ 0 ] ) + ( anHit[ 1 ] * anHit[ 1 ] ) ) > ( nLimit * nLimit ) )
            return FALSE;
    }

        // Snell's law, with the normal turned against the ray.
    FLT nCosIn = -( ( anNormal[ 0 ] * anDirection[ 0 ] ) + ( anNormal[ 1 ] * anDirection[ 1 ] ) + ( anNormal[ 2 ] * anDirection[ 2 ] ) );

    if ( nCosIn < 0.0 )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anNormal[ nAxis ] = -anNormal[ nAxis ];
        nCosIn = -nCosIn;
    }

        // A ghost's reflection off the surface (its coating's share of
        // the light, which the caller weighs it by).
    if ( bReflect )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anDirection[ nAxis ] += 2.0 * nCosIn * anNormal[ nAxis ];
            anOrigin[ nAxis ] = anHit[ nAxis ];
        }
        Normalize( anDirection );
        if ( panPath )
            panPath->insert( panPath->end(), anHit, anHit + 3 );
        return TRUE;
    }

    FLT nEta = bForward ? ( nBefore / nAfter ) : ( nAfter / nBefore );
    FLT nSin2Out = nEta * nEta * ( 1.0 - ( nCosIn * nCosIn ) );

    if ( nSin2Out > 1.0 )
        return FALSE;       // totally reflected inside the glass

    FLT nCosOut = SQRT( 1.0 - nSin2Out );

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        anDirection[ nAxis ] = ( nEta * anDirection[ nAxis ] ) + ( ( ( nEta * nCosIn ) - nCosOut ) * anNormal[ nAxis ] );
        anOrigin[ nAxis ] = anHit[ nAxis ];
    }
    Normalize( anDirection );
    if ( panPath )
        panPath->insert( panPath->end(), anHit, anHit + 3 );
    return TRUE;
}

BOOL CLens::Trace( FLT anOrigin[ 3 ], FLT anDirection[ 3 ], BOOL bForward, FLT nStopRadius, int nChannel,
                   std::vector<FLT> *panPath ) const
{
    int nCount = (int)m_aoSurfaces.size();

    for ( int nStep = 0; nStep < nCount; nStep++ )
    {
        if ( ! Step( bForward ? nStep : ( nCount - 1 - nStep ), anOrigin, anDirection, bForward, FALSE, nStopRadius, nChannel, panPath ) )
            return FALSE;
    }
    return TRUE;
}

BOOL CLens::LanePlan( int nChannel, std::vector<RayLensPlan::SSurface> &aoPlan ) const
{
    int nCount = (int)m_aoSurfaces.size();

    aoPlan.clear();
    aoPlan.reserve( (size_t)nCount );
    for ( int nStep = 0; nStep < nCount; nStep++ )
    {
        int                     nIndex = nCount - 1 - nStep;
        const SSurface         &oSurface = m_aoSurfaces[ (size_t)nIndex ];
        RayLensPlan::SSurface   oPlan;

        if ( IsAspheric( oSurface ) || ( oSurface.bStop && m_bBladed ) )
            return FALSE;
        if ( oSurface.nRadius == 0.0 )
            oPlan.nKind = RayLensPlan::KIND_FLAT;
        else if ( oSurface.nCylinder != CYLINDER_NONE )
            oPlan.nKind = ( oSurface.nCylinder == CYLINDER_X ) ? RayLensPlan::KIND_CYLINDER_X : RayLensPlan::KIND_CYLINDER_Y;
        else
            oPlan.nKind = RayLensPlan::KIND_SPHERE;

            // As Meet and Step work them out.
        FLT nLimit = oSurface.bStop ? m_nStopRadius : oSurface.nAperture;
        FLT nBefore = IorAt( nIndex - 1, nChannel );
        FLT nAfter = IorAt( nIndex, nChannel );

        oPlan.nVertex = m_anVertexZ[ (size_t)nIndex ];
        oPlan.nRadius = oSurface.nRadius;
        oPlan.nCenterZ = oPlan.nVertex + oSurface.nRadius;
        oPlan.nRadius2 = oSurface.nRadius * oSurface.nRadius;
        oPlan.nLimit2 = nLimit * nLimit;
        oPlan.nEta = nAfter / nBefore;
        aoPlan.push_back( oPlan );
    }
    return TRUE;
}

void CLens::TraceMany( int nRays, FLT *anOX, FLT *anOY, FLT *anOZ, FLT *anDX, FLT *anDY, FLT *anDZ,
                       int nChannel, unsigned char *abPassed ) const
{
    RaySimd::ELevel                     eLevel = RaySimd::Active();
    std::vector<RayLensPlan::SSurface>  aoPlan;

    if ( nRays <= 0 )
        return;
#if defined( RAY_SIMD_KERNELS_X86 ) && ! defined( __NUMERIC_COPROCESSOR )
    if ( eLevel != RaySimd::LEVEL_OFF && LanePlan( nChannel, aoPlan ) )
    {
        RayLensPlan::SPlan oPlan;

        oPlan.nSurfaces = (int)aoPlan.size();
        oPlan.pSurfaces = aoPlan.empty() ? NULL : &aoPlan[ 0 ];
        if ( eLevel == RaySimd::LEVEL_AVX512 )
            RayLensAvx512::TraceMany( oPlan, nRays, anOX, anOY, anOZ, anDX, anDY, anDZ, abPassed );
        else if ( eLevel == RaySimd::LEVEL_AVX2 )
            RayLensAvx2::TraceMany( oPlan, nRays, anOX, anOY, anOZ, anDX, anDY, anDZ, abPassed );
        else
            RayLensSse2::TraceMany( oPlan, nRays, anOX, anOY, anOZ, anDX, anDY, anDZ, abPassed );
        return;
    }
#else
    (void)eLevel;
#endif
        // One at a time.
    for ( int nRay = 0; nRay < nRays; nRay++ )
    {
        FLT anOrigin[ 3 ] = { anOX[ nRay ], anOY[ nRay ], anOZ[ nRay ] };
        FLT anDirection[ 3 ] = { anDX[ nRay ], anDY[ nRay ], anDZ[ nRay ] };

        abPassed[ nRay ] = Trace( anOrigin, anDirection, FALSE, m_nStopRadius, nChannel ) ? 1 : 0;
        anOX[ nRay ] = anOrigin[ 0 ];
        anOY[ nRay ] = anOrigin[ 1 ];
        anOZ[ nRay ] = anOrigin[ 2 ];
        anDX[ nRay ] = anDirection[ 0 ];
        anDY[ nRay ] = anDirection[ 1 ];
        anDZ[ nRay ] = anDirection[ 2 ];
    }
}

void CLens::LaneDiagnosis( const void *pRays, int nRay, int nChannel ) const
{
#if defined( RAY_SIMD_KERNELS_X86 ) && ! defined( __NUMERIC_COPROCESSOR )
    const SRayBatch                    &oRays = *(const SRayBatch *)pRays;
    std::vector<RayLensPlan::SSurface>  aoPlan;
    int                                 nCount = (int)m_aoSurfaces.size();

#if defined( __FMA__ )
    printf( "  diagnosis: Lens.cpp built with FMA, compiler %s\n", __VERSION__ );
#elif defined( __VERSION__ )
    printf( "  diagnosis: Lens.cpp built without FMA, compiler %s\n", __VERSION__ );
#endif
    if ( ! LanePlan( nChannel, aoPlan ) )
        return;
    for ( int nSteps = 1; nSteps <= nCount; nSteps++ )
    {
        FLT anO[ 3 ] = { oRays.anOX[ (size_t)nRay ], oRays.anOY[ (size_t)nRay ], oRays.anOZ[ (size_t)nRay ] };
        FLT anD[ 3 ] = { oRays.anDX[ (size_t)nRay ], oRays.anDY[ (size_t)nRay ], oRays.anDZ[ (size_t)nRay ] };
        BOOL bScalar = TRUE;

        for ( int nStep = 0; nStep < nSteps && bScalar; nStep++ )
            bScalar = Step( nCount - 1 - nStep, anO, anD, FALSE, FALSE, m_nStopRadius, nChannel );

        double anLO[ 3 ] = { oRays.anOX[ (size_t)nRay ], oRays.anOY[ (size_t)nRay ], oRays.anOZ[ (size_t)nRay ] };
        double anLD[ 3 ] = { oRays.anDX[ (size_t)nRay ], oRays.anDY[ (size_t)nRay ], oRays.anDZ[ (size_t)nRay ] };
        unsigned char bLane = 0;
        RayLensPlan::SPlan oPlan;

        oPlan.nSurfaces = nSteps;
        oPlan.pSurfaces = &aoPlan[ 0 ];
        RayLensSse2::TraceMany( oPlan, 1, &anLO[ 0 ], &anLO[ 1 ], &anLO[ 2 ], &anLD[ 0 ], &anLD[ 1 ], &anLD[ 2 ], &bLane );
        if ( memcmp( anO, anLO, sizeof( anO ) ) != 0 || memcmp( anD, anLD, sizeof( anD ) ) != 0 )
        {
            const RayLensPlan::SSurface &oS = aoPlan[ (size_t)( nSteps - 1 ) ];

            printf( "  diagnosis: first differs at step %d (kind %d, vertex %.17g, radius %.17g, eta %.17g): "
                    "scalar %.17g %.17g %.17g / %.17g %.17g %.17g, lane %.17g %.17g %.17g / %.17g %.17g %.17g\n",
                    nSteps, oS.nKind, oS.nVertex, oS.nRadius, oS.nEta, (double)anO[ 0 ], (double)anO[ 1 ], (double)anO[ 2 ],
                    (double)anD[ 0 ], (double)anD[ 1 ], (double)anD[ 2 ], anLO[ 0 ], anLO[ 1 ], anLO[ 2 ], anLD[ 0 ], anLD[ 1 ], anLD[ 2 ] );
            return;
        }
    }
#else
    (void)pRays; (void)nRay; (void)nChannel;
#endif
}

int CLens::CheckLanes( int nRays, int nChannel, int &nPassed ) const
{
    SRayBatch       oRays;
    FLT             nRear = m_aoSurfaces.empty() ? 0.0 : m_aoSurfaces[ AimIndex() ].nAperture;
    FLT             nAimZ = m_aoSurfaces.empty() ? 0.0 : m_anVertexZ[ AimIndex() ];
    FLT             nHalf = m_nSensorWidth / 2.0;
    unsigned int    nState = 12345u;
    auto Next = [ & ]( void ) -> FLT
    {
        nState = ( nState * 1664525u ) + 1013904223u;
        return ( (FLT)( nState >> 8 ) / (FLT)( 1u << 24 ) );
    };

    nPassed = 0;
    for ( int nRay = 0; nRay < nRays; nRay++ )
    {
        FLT anOrigin[ 3 ] = { ( ( 2.0 * Next() ) - 1.0 ) * nHalf, ( ( 2.0 * Next() ) - 1.0 ) * nHalf, m_nSensorZ };
        FLT nX = ( ( 2.0 * Next() ) - 1.0 ) * nRear;
        FLT nY = ( ( 2.0 * Next() ) - 1.0 ) * nRear;
        FLT anDirection[ 3 ] = { nX - anOrigin[ 0 ], nY - anOrigin[ 1 ], nAimZ - anOrigin[ 2 ] };

        Normalize( anDirection );
        oRays.Add( anOrigin, anDirection );
    }
        // Along the axis, at the rear element's edge, and with no direction.
    {
        FLT anOrigin[ 3 ] = { 0.0, 0.0, m_nSensorZ };
        FLT anAlong[ 3 ] = { 0.0, 0.0, ( nAimZ > m_nSensorZ ) ? 1.0 : -1.0 };
        FLT anEdge[ 3 ] = { nRear, 0.0, nAimZ - m_nSensorZ };
        FLT anNone[ 3 ] = { 0.0, 0.0, 0.0 };

        Normalize( anEdge );
        oRays.Add( anOrigin, anAlong );
        oRays.Add( anOrigin, anEdge );
        oRays.Add( anOrigin, anNone );
    }

    int             nCount = oRays.Size();
    RaySimd::ELevel eWas = RaySimd::Active();
    SRayBatch       oScalar( oRays );
    int             nDiffer = 0;

    oScalar.abPassed.assign( (size_t)nCount, 0 );
    RaySimd::SetLevel( RaySimd::LEVEL_OFF );
    TraceMany( nCount, &oScalar.anOX[ 0 ], &oScalar.anOY[ 0 ], &oScalar.anOZ[ 0 ], &oScalar.anDX[ 0 ], &oScalar.anDY[ 0 ],
               &oScalar.anDZ[ 0 ], nChannel, &oScalar.abPassed[ 0 ] );
    for ( int nRay = 0; nRay < nCount; nRay++ )
        nPassed += oScalar.abPassed[ (size_t)nRay ];
    for ( int nLevel = RaySimd::LEVEL_SSE2; nLevel <= (int)RaySimd::Supported(); nLevel++ )
    {
        SRayBatch oLanes( oRays );

        oLanes.abPassed.assign( (size_t)nCount, 0 );
        RaySimd::SetLevel( (RaySimd::ELevel)nLevel );
        TraceMany( nCount, &oLanes.anOX[ 0 ], &oLanes.anOY[ 0 ], &oLanes.anOZ[ 0 ], &oLanes.anDX[ 0 ], &oLanes.anDY[ 0 ],
                   &oLanes.anDZ[ 0 ], nChannel, &oLanes.abPassed[ 0 ] );
        for ( int nRay = 0; nRay < nCount; nRay++ )
        {
            size_t nAt = (size_t)nRay;
            BOOL   bSame = ( oLanes.abPassed[ nAt ] == oScalar.abPassed[ nAt ] ) ? TRUE : FALSE;

                // A ray that got out must come out bit for bit the same.
            if ( bSame && oScalar.abPassed[ nAt ] )
            {
                const FLT *apnA[ 6 ] = { &oLanes.anOX[ nAt ], &oLanes.anOY[ nAt ], &oLanes.anOZ[ nAt ], &oLanes.anDX[ nAt ], &oLanes.anDY[ nAt ], &oLanes.anDZ[ nAt ] };
                const FLT *apnB[ 6 ] = { &oScalar.anOX[ nAt ], &oScalar.anOY[ nAt ], &oScalar.anOZ[ nAt ], &oScalar.anDX[ nAt ], &oScalar.anDY[ nAt ], &oScalar.anDZ[ nAt ] };

                for ( int nValue = 0; nValue < 6; nValue++ )
                    bSame = bSame && ( memcmp( apnA[ nValue ], apnB[ nValue ], sizeof( FLT ) ) == 0 );
            }
            if ( ! bSame )
            {
                    // Say what differs, once a level, so a failure can be read.
                if ( nDiffer == 0 || nRay == nCount - 1 )
                    printf( "  lanes (%s) differ from one at a time for ray %d of %d: passed %d / %d, "
                            "origin %.17g %.17g %.17g / %.17g %.17g %.17g, direction %.17g %.17g %.17g / %.17g %.17g %.17g\n",
                            RaySimd::LevelName( (RaySimd::ELevel)nLevel ), nRay, nCount, oLanes.abPassed[ nAt ], oScalar.abPassed[ nAt ],
                            (double)oLanes.anOX[ nAt ], (double)oLanes.anOY[ nAt ], (double)oLanes.anOZ[ nAt ],
                            (double)oScalar.anOX[ nAt ], (double)oScalar.anOY[ nAt ], (double)oScalar.anOZ[ nAt ],
                            (double)oLanes.anDX[ nAt ], (double)oLanes.anDY[ nAt ], (double)oLanes.anDZ[ nAt ],
                            (double)oScalar.anDX[ nAt ], (double)oScalar.anDY[ nAt ], (double)oScalar.anDZ[ nAt ] );
                if ( nDiffer == 0 )
                    LaneDiagnosis( &oRays, nRay, nChannel );
                nDiffer++;
            }
        }
    }
    RaySimd::SetLevel( eWas );
    return nDiffer;
}

const char *CLens::CoatingName( int nCoating )
{
    static const char *const astrNames[] = { "none", "uncoated", "single", "multi" };

    return ( nCoating >= 0 && nCoating <= COATING_MULTI ) ? astrNames[ nCoating ] : NULL;
}

FLT CLens::Reflectance( int nIndex, int nChannel ) const
{
    if ( m_nCoating == COATING_NONE || nIndex < 0 || nIndex >= (int)m_aoSurfaces.size() )
        return 0.0;

    FLT nBefore = IorAt( nIndex - 1, nChannel );
    FLT nAfter = IorAt( nIndex, nChannel );

    if ( ABS( nBefore - nAfter ) < 1e-9 )
        return 0.0;

    FLT  nStep = ( nBefore - nAfter ) / ( nBefore + nAfter );
    FLT  nBare = nStep * nStep;
    BOOL bAir = ( nBefore == 1.0 || nAfter == 1.0 ) ? TRUE : FALSE;

        // A cemented surface reflects by its own small step in index.
    if ( m_nCoating == COATING_UNCOATED || ! bAir )
        return nBare;
    if ( m_nCoating == COATING_MULTI )
        return 0.003;

        // A quarter-wave of MgF2 (n 1.38) at 550 nm: the thin-film sum of the
        // light reflected off its top and off the glass beneath.
    FLT nGlass = ( nBefore == 1.0 ) ? nAfter : nBefore;
    FLT nFilm = 1.38;
    FLT nTop = ( 1.0 - nFilm ) / ( 1.0 + nFilm );
    FLT nBottom = ( nFilm - nGlass ) / ( nFilm + nGlass );
    FLT nNanometers = IsSpectral( nChannel ) ? ChannelWavelength( nChannel ) :
                      ( nChannel == CHANNEL_RED ) ? WAVELENGTH_C * 1000.0 :
                      ( nChannel == CHANNEL_BLUE ) ? WAVELENGTH_F * 1000.0 : WAVELENGTH_D * 1000.0;
    FLT nCos = COS( PI * 550.0 / nNanometers );     // cos 2 delta, delta = 2 pi n t / lambda, n t = 550 / 4

    return ( ( nTop * nTop ) + ( nBottom * nBottom ) + ( 2.0 * nTop * nBottom * nCos ) ) /
           ( 1.0 + ( nTop * nTop * nBottom * nBottom ) + ( 2.0 * nTop * nBottom * nCos ) );
}

BOOL CLens::TraceGhost( FLT anOrigin[ 3 ], FLT anDirection[ 3 ], int nFirst, int nSecond, int nChannel ) const
{
    int nCount = (int)m_aoSurfaces.size();

        // Out from the sensor to the first surface, which reflects it.
    for ( int nIndex = nCount - 1; nIndex > nFirst; nIndex-- )
    {
        if ( ! Step( nIndex, anOrigin, anDirection, FALSE, FALSE, m_nStopRadius, nChannel ) )
            return FALSE;
    }
    if ( ! Step( nFirst, anOrigin, anDirection, FALSE, TRUE, m_nStopRadius, nChannel ) )
        return FALSE;
        // Back toward the sensor to the second, which reflects it out again.
    for ( int nIndex = nFirst + 1; nIndex < nSecond; nIndex++ )
    {
        if ( ! Step( nIndex, anOrigin, anDirection, TRUE, FALSE, m_nStopRadius, nChannel ) )
            return FALSE;
    }
    if ( ! Step( nSecond, anOrigin, anDirection, TRUE, TRUE, m_nStopRadius, nChannel ) )
        return FALSE;
    for ( int nIndex = nSecond - 1; nIndex >= 0; nIndex-- )
    {
        if ( ! Step( nIndex, anOrigin, anDirection, FALSE, FALSE, m_nStopRadius, nChannel ) )
            return FALSE;
    }
    return TRUE;
}

FLT CLens::StopEdge( FLT nAngle, FLT nStopRadius ) const
{
    if ( m_nBlades < 3 )
        return nStopRadius;

        // A regular polygon of nBlades sides with the circle's area: its
        // corners at nCorner from the axis, its edges' middles at nCorner
        // cos( pi / n ). Rounding bows each edge toward the circle.
    FLT nSector = 2.0 * PI / (FLT)m_nBlades;
    FLT nCorner = nStopRadius * SQRT( nSector / SIN( nSector ) );
    FLT nTurned = nAngle - ( m_nBladeRotation * PI / 180.0 );
    FLT nWithin = nTurned - ( nSector * floor( nTurned / nSector ) ) - ( 0.5 * nSector );
    FLT nEdge = nCorner * COS( 0.5 * nSector ) / COS( nWithin );

    return nEdge + ( m_nBladeRounding * ( nStopRadius - nEdge ) );
}

BOOL CLens::InsideStop( FLT nX, FLT nY, FLT nStopRadius ) const
{
    FLT nSquare = ( nX * nX ) + ( nY * nY );

    if ( nSquare == 0.0 )
        return TRUE;

    FLT nEdge = StopEdge( atan2( nY, nX ), nStopRadius );

    return ( nSquare <= nEdge * nEdge ) ? TRUE : FALSE;
}

void CLens::GlassAfter( int nIndex, FLT &nIndexD, FLT &nAbbe ) const
{
    nIndexD = 1.0;
    nAbbe = 0.0;
    if ( nIndex < 0 || nIndex >= (int)m_aoSurfaces.size() )
        return;

    const SSurface &oSurface = m_aoSurfaces[ (size_t)nIndex ];

    if ( oSurface.nGlass != GLASS_NONE )
    {
        FLT nD = SellmeierIndex( oSurface.nGlass, 0.5875618 );
        FLT nF = SellmeierIndex( oSurface.nGlass, 0.4861327 );
        FLT nC = SellmeierIndex( oSurface.nGlass, 0.6562725 );

        nIndexD = nD;
        nAbbe = ( nF > nC ) ? ( nD - 1.0 ) / ( nF - nC ) : 0.0;
        return;
    }
    nIndexD = oSurface.nIor;
    nAbbe = ( oSurface.nIor > 1.0 ) ? oSurface.nAbbe : 0.0;
}

BOOL CLens::TracePath( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], int nChannel, std::vector<FLT> &anPoints ) const
{
    FLT anFrom[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };
    FLT anWay[ 3 ] = { anDirection[ 0 ], anDirection[ 1 ], anDirection[ 2 ] };

    anPoints.clear();
    if ( ! m_bPrepared )
        return FALSE;
    Normalize( anWay );
    if ( ! Trace( anFrom, anWay, TRUE, m_nStopRadius, nChannel, &anPoints ) || ! ( anWay[ 2 ] > 0.0 ) )
        return FALSE;

        // On to the sensor plane.
    FLT nT = ( m_nSensorZ - anFrom[ 2 ] ) / anWay[ 2 ];

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
        anPoints.push_back( anFrom[ nAxis ] + ( nT * anWay[ nAxis ] ) );
    return TRUE;
}

BOOL CLens::ImageZ( FLT nObjectZ, BOOL bInfinity, FLT &nImageZ, int nChannel, int nAxis ) const
{
    FLT anOrigin[ 3 ];
    FLT anDirection[ 3 ];
    FLT nFullStop = 0.0;

    for ( size_t nIndex = 0; nIndex < m_aoSurfaces.size(); nIndex++ )
    {
        if ( m_aoSurfaces[ nIndex ].bStop )
            nFullStop = m_aoSurfaces[ nIndex ].nAperture;
    }

    if ( bInfinity )
    {
        anOrigin[ 1 - nAxis ] = 0.0;
        anOrigin[ nAxis ] = PARAXIAL_HEIGHT;
        anOrigin[ 2 ] = -1.0;
        anDirection[ 0 ] = 0.0;
        anDirection[ 1 ] = 0.0;
        anDirection[ 2 ] = 1.0;
    }
    else
    {
            // The ray from the object point to height PARAXIAL_HEIGHT at the
            // front surface, started 1 mm in front of the lens rather than at
            // a distant object, where the sphere tests would lose precision.
        FLT nDistance = -nObjectZ;

        anOrigin[ 1 - nAxis ] = 0.0;
        if ( nDistance > 1.0 )
        {
            anOrigin[ nAxis ] = PARAXIAL_HEIGHT * ( nDistance - 1.0 ) / nDistance;
            anOrigin[ 2 ] = -1.0;
        }
        else
        {
            anOrigin[ nAxis ] = 0.0;
            anOrigin[ 2 ] = nObjectZ;
        }
        anDirection[ 1 - nAxis ] = 0.0;
        anDirection[ nAxis ] = PARAXIAL_HEIGHT;
        anDirection[ 2 ] = nDistance;
        Normalize( anDirection );
    }

    if ( ! Trace( anOrigin, anDirection, TRUE, nFullStop, nChannel ) || anDirection[ nAxis ] == 0.0 )
        return FALSE;

    nImageZ = anOrigin[ 2 ] + ( ( -anOrigin[ nAxis ] / anDirection[ nAxis ] ) * anDirection[ 2 ] );
    return TRUE;
}

FLT CLens::PlaneFocalLength( int nAxis, int nChannel ) const
{
    FLT nFullStop = 0.0;

    for ( size_t nIndex = 0; nIndex < m_aoSurfaces.size(); nIndex++ )
    {
        if ( m_aoSurfaces[ nIndex ].bStop )
            nFullStop = m_aoSurfaces[ nIndex ].nAperture;
    }

    FLT anOrigin[ 3 ] = { 0.0, 0.0, -1.0 };
    FLT anDirection[ 3 ] = { 0.0, 0.0, 1.0 };

    anOrigin[ nAxis ] = PARAXIAL_HEIGHT;
    if ( ! Trace( anOrigin, anDirection, TRUE, nFullStop, nChannel ) || anDirection[ nAxis ] >= 0.0 )
        return 0.0;
    return -PARAXIAL_HEIGHT / ( anDirection[ nAxis ] / anDirection[ 2 ] );
}


FLT CLens::GetFilmDistance( void ) const
{
    return m_anVertexZ.empty() ? 0.0 : m_nSensorZ - m_anVertexZ.back();
}

BOOL CLens::Prepare( FLT nDefaultFocus, std::string &strError )
{
    m_bBladed = FALSE;
    char    achBuffer[ 256 ];
    int     nStops = 0;
    FLT     nFullStop = 0.0;

    m_bPrepared = FALSE;
    for ( int nChannel = 0; nChannel < 4; nChannel++ )
        m_anIorTable[ nChannel ].clear();
    if ( m_aoSurfaces.empty() )
    {
        strError = "a lens needs at least one surface";
        return FALSE;
    }

        // A rear filter must pass everything: wide open while the focal
        // length is found, then sized below.
    if ( m_nPlateSurfaces == 2 && m_aoSurfaces.size() >= 3 )
    {
        size_t nPlate = m_aoSurfaces.size() - 2;

        m_aoSurfaces[ nPlate ].nAperture = m_aoSurfaces[ nPlate + 1 ].nAperture = 1.0e6;
    }

        // Every index, worked out once.
    for ( int nChannel = 0; nChannel < 4; nChannel++ )
    {
        std::vector<FLT> anTable( m_aoSurfaces.size() + 1 );

        for ( int nIndex = -1; nIndex < (int)m_aoSurfaces.size(); nIndex++ )
            anTable[ (size_t)( nIndex + 1 ) ] = WorkOutIor( nIndex, nChannel );
        m_anIorTable[ nChannel ].swap( anTable );
    }

    m_nFocusShift = 0.0;
    m_nSqueeze = 1.0;
    PlaceVertices();
    for ( size_t nIndex = 0; nIndex < m_aoSurfaces.size(); nIndex++ )
    {
        if ( m_aoSurfaces[ nIndex ].bStop )
        {
            nStops++;
            nFullStop = m_aoSurfaces[ nIndex ].nAperture;
        }
    }

        // The focal length, from a ray coming in parallel near the axis.
    {
        FLT anOrigin[ 3 ] = { 0.0, PARAXIAL_HEIGHT, -1.0 };
        FLT anDirection[ 3 ] = { 0.0, 0.0, 1.0 };

        if ( ! Trace( anOrigin, anDirection, TRUE, nFullStop ) || anDirection[ 1 ] >= 0.0 )
        {
            strError = "the lens doesn't bring light to a focus behind it (it isn't a converging lens)";
            return FALSE;
        }
        m_nFocalLength = -PARAXIAL_HEIGHT / ( anDirection[ 1 ] / anDirection[ 2 ] );
    }

        // A rear filter covers every ray from the rear element to the film's
        // corners, the film taken as no nearer than half the focal length.
    if ( m_nPlateSurfaces == 2 && m_aoSurfaces.size() >= 3 )
    {
        size_t  nPlate = m_aoSurfaces.size() - 2;
        FLT     nRear = m_aoSurfaces[ nPlate - 1 ].nAperture;
        FLT     nCover = nRear + ( ( m_nPlateGap + m_nPlateThickness ) * ( ( 0.62 * m_nSensorWidth ) + nRear ) /
                                   ( 0.5 * ABS( m_nFocalLength ) ) ) + 0.5;

        m_aoSurfaces[ nPlate ].nAperture = m_aoSurfaces[ nPlate + 1 ].nAperture = nCover;
    }

        // Wide open: the entrance pupil is the widest beam of parallel rays
        // the lens lets through.
    {
        FLT nLow = 0.0;
        FLT nHigh = m_aoSurfaces[ 0 ].nAperture;

        for ( int nStep = 0; nStep < 60; nStep++ )
        {
            FLT nMiddle = ( nLow + nHigh ) / 2.0;
            FLT anOrigin[ 3 ] = { 0.0, nMiddle, -1.0 };
            FLT anDirection[ 3 ] = { 0.0, 0.0, 1.0 };

            if ( Trace( anOrigin, anDirection, TRUE, nFullStop ) )
                nLow = nMiddle;
            else
                nHigh = nMiddle;
        }
        if ( nLow <= 0.0 )
        {
            strError = "no light gets through the lens";
            return FALSE;
        }
        m_nWideOpen = m_nFocalLength / ( 2.0 * nLow );
    }

    if ( m_nFNumber > 0.0 )
    {
        if ( nStops == 0 )
        {
            strError = "an f-number needs a surface marked as the aperture stop";
            return FALSE;
        }
        if ( m_nFNumber < m_nWideOpen - 1e-9 )
        {
            snprintf( achBuffer, sizeof( achBuffer ), "the lens opens only to f/%.2f", (double)m_nWideOpen );
            strError = achBuffer;
            return FALSE;
        }
            // The entrance pupil grows in step with the stop's opening.
        m_nStopRadius = nFullStop * ( m_nWideOpen / m_nFNumber );
        m_bBladed = ( m_nBlades >= 3 && m_nStopRadius < nFullStop * ( 1.0 - 1e-12 ) ) ? TRUE : FALSE;
    }
    else
        m_nStopRadius = nFullStop;

        // Focus: put the sensor where the focus distance is imaged, or the
        // bellows' extension past where infinity is.
    if ( m_bExtension )
    {
        FLT nInfinityZ;

        if ( m_bAnamorphic )
        {
            strError = "an anamorphic lens focuses with its attachment, not by bellows extension";
            return FALSE;
        }
        if ( ! ImageZ( 0.0, TRUE, nInfinityZ ) || ! ( nInfinityZ + m_nExtension > m_anVertexZ.back() ) )
        {
            snprintf( achBuffer, sizeof( achBuffer ), "the lens can't put the film %g mm past infinity focus", (double)m_nExtension );
            strError = achBuffer;
            return FALSE;
        }
        m_nSensorZ = nInfinityZ + m_nExtension;
        m_nFocusedAt = 0.0;
    }
    else
    {
        m_nFocusedAt = ( m_nFocusDistance > 0.0 ) ? m_nFocusDistance : nDefaultFocus;
        if ( ! ( m_nFocusedAt > 0.0 ) || ! ImageZ( -m_nFocusedAt * m_nMillimetersPerUnit, FALSE, m_nSensorZ ) ||
             ! ( m_nSensorZ > m_anVertexZ.back() ) )
        {
            snprintf( achBuffer, sizeof( achBuffer ), "the lens can't focus at %g scene units (%g mm)",
                      (double)m_nFocusedAt, (double)( m_nFocusedAt * m_nMillimetersPerUnit ) );
            strError = achBuffer;
            return FALSE;
        }
    }

        // An anamorphic lens: its attachment's focus ring brings the x-z
        // plane to the same focus as the y-z plane, and the squeeze is the
        // ratio of the two planes' focal lengths.
    if ( m_bAnamorphic )
    {
        if ( m_nFocusSurface >= 0 )
        {
            FLT nObjectZ = -m_nFocusedAt * m_nMillimetersPerUnit;
            FLT nRoom = m_aoSurfaces[ (size_t)m_nFocusSurface ].nThickness;

                // How far the x-z plane's image is from the y-z plane's (the
                // focus ring moves the lens behind it, and the film with it).
            auto Miss = [ & ]( FLT nShift, FLT &nMiss ) -> BOOL
            {
                FLT nAcross, nUp;

                m_nFocusShift = nShift;
                PlaceVertices();
                if ( ! ImageZ( nObjectZ, FALSE, nAcross, CHANNEL_ALL, 0 ) || ! ImageZ( nObjectZ, FALSE, nUp, CHANNEL_ALL, 1 ) )
                    return FALSE;
                nMiss = nAcross - nUp;
                return TRUE;
            };
            FLT  nLow = -0.9 * nRoom, nHigh = 0.9 * nRoom, nLowMiss, nHighMiss;

            if ( ! Miss( nLow, nLowMiss ) || ! Miss( nHigh, nHighMiss ) || ( nLowMiss * nHighMiss > 0.0 ) )
            {
                strError = "the anamorphic attachment can't focus at that distance";
                return FALSE;
            }
            for ( int nStep = 0; nStep < 100; nStep++ )
            {
                FLT nMiddle = ( nLow + nHigh ) / 2.0, nMiss;

                if ( ! Miss( nMiddle, nMiss ) )
                    break;
                if ( ( nMiss < 0.0 ) == ( nLowMiss < 0.0 ) )
                {
                    nLow = nMiddle;
                    nLowMiss = nMiss;
                }
                else
                    nHigh = nMiddle;
            }
            m_nFocusShift = ( nLow + nHigh ) / 2.0;
            PlaceVertices();
            if ( ! ImageZ( nObjectZ, FALSE, m_nSensorZ ) || ! ( m_nSensorZ > m_anVertexZ.back() ) )
            {
                strError = "the anamorphic lens can't focus at that distance";
                return FALSE;
            }
        }

        FLT nAcross = PlaneFocalLength( 0 );

        if ( ! ( nAcross > 0.0 ) )
        {
            strError = "the lens doesn't bring light to a focus across (in x)";
            return FALSE;
        }
        m_nSqueeze = PlaneFocalLength( 1 ) / nAcross;
    }

        // The bellows factor: how much farther the film is from the rear
        // principal plane than the focal length.
    m_nBellows = 1.0;
    {
        FLT nInfinityZ;

        if ( m_nFocalLength > 0.0 && ImageZ( 0.0, TRUE, nInfinityZ ) )
            m_nBellows = ( m_nSensorZ - ( nInfinityZ - m_nFocalLength ) ) / m_nFocalLength;
    }

        // Movements: each standard's turn, the lens turning round its stop.
    m_bMoved = m_oMovements.Any();
    m_nFilmSpread = 0.0;
    m_nPivotZ = m_anVertexZ[ AimIndex() ];
    for ( size_t nIndex = 0; nIndex < m_aoSurfaces.size(); nIndex++ )
    {
        if ( m_aoSurfaces[ nIndex ].bStop )
        {
            m_nPivotZ = m_anVertexZ[ nIndex ];
            break;
        }
    }
    {
        auto Turn = [ ]( FLT nAboutX, FLT nAboutY, FLT anTurn[ 9 ] )
        {
                // Turned round y (by nAboutY) after round x (by nAboutX), in
                // radians.
            FLT nCosX = COS( nAboutX ), nSinX = SIN( nAboutX );
            FLT nCosY = COS( nAboutY ), nSinY = SIN( nAboutY );

            anTurn[ 0 ] = nCosY;  anTurn[ 1 ] = nSinY * nSinX; anTurn[ 2 ] = nSinY * nCosX;
            anTurn[ 3 ] = 0.0;    anTurn[ 4 ] = nCosX;         anTurn[ 5 ] = -nSinX;
            anTurn[ 6 ] = -nSinY; anTurn[ 7 ] = nCosY * nSinX; anTurn[ 8 ] = nCosY * nCosX;
        };
        FLT nDegree = PI / 180.0;

            // A forward tilt turns the lens's axis down, a swing turns it
            // right; a back tilt takes the film's top away from the lens, a
            // back swing its right side.
        Turn( -m_oMovements.nTilt * nDegree, -m_oMovements.nSwing * nDegree, m_anFrontTurn );
        Turn( m_oMovements.nBackTilt * nDegree, -m_oMovements.nBackSwing * nDegree, m_anBackTurn );
    }

        // Exposure: the share of rays from the sensor's center to the rear
        // element that get through.
    {
        FLT nShare = PassShare( 0.0, 0.0, m_nSensorZ, CHANNEL_ALL );

        if ( nShare <= 0.0 )
        {
            strError = "no light reaches the center of the sensor";
            return FALSE;
        }
        m_nExposure = 1.0 / nShare;
    }

        // The exit pupil tables: kept if they are already for this setup,
        // taken from the scene file if it brought ones for it, else worked
        // out.
    m_nPupilReach = ( m_nSensorWidth / 2.0 ) * ( m_bAnamorphic ? PUPIL_CELL_REACH : PUPIL_REACH );
    if ( m_bMoved )
    {
            // A moved lens sees the film off its axis: far enough out to
            // cover it, and points of tilted film off the film plane.
        FLT nDegree = PI / 180.0;
        FLT nFront = ( ABS( m_oMovements.nTilt ) + ABS( m_oMovements.nSwing ) ) * nDegree;
        FLT nAll = nFront + ( ( ABS( m_oMovements.nBackTilt ) + ABS( m_oMovements.nBackSwing ) ) * nDegree );

        if ( nFront > 1.2 || nAll > 1.2 )
        {
            strError = "the movements turn the lens or the film too far (tilts and swings together under about 70 degrees)";
            return FALSE;
        }
        m_nPupilReach += SQRT( ( m_oMovements.nRise * m_oMovements.nRise ) + ( m_oMovements.nShift * m_oMovements.nShift ) ) +
                         ( ABS( m_nSensorZ - m_nPivotZ ) * SIN( nFront ) );
        m_nFilmSpread = m_nPupilReach * SIN( nAll ) + ( ABS( m_nSensorZ - m_nPivotZ ) * ( 1.0 - COS( nFront ) ) );
    }
    if ( m_nFilmRadius != 0.0 && ABS( m_nFilmRadius ) <= m_nPupilReach )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "curved film needs a radius over %.1f mm (wider than the film)", (double)m_nPupilReach );
        strError = achBuffer;
        return FALSE;
    }

    std::string strKey = TablesKey();

    if ( ! m_pTables || m_strTablesKey != strKey )
    {
        if ( m_pLoadedTables && m_strLoadedKey == strKey )
            m_pTables = m_pLoadedTables;
        else
            BuildTables();
        m_strTablesKey = strKey;
    }
    m_pLoadedTables.reset();
        // The image circle: where the share of light reaching the film
        // falls to nothing.
    m_nImageCircle = 0.0;
    if ( ! m_bAnamorphic && m_pTables )
    {
        const std::vector<FLT> &anPass = m_pTables->anPass[ IsChromatic() ? CHANNEL_GREEN : CHANNEL_ALL ];

        for ( size_t nKnot = 1; nKnot < anPass.size(); nKnot++ )
        {
            if ( anPass[ nKnot ] <= 0.0 )
            {
                m_nImageCircle = 2.0 * ( (FLT)nKnot / PUPIL_RINGS ) * m_nPupilReach;
                break;
            }
        }
    }
        // The reflecting surfaces, for ghosts, and the T-stop's transmission.
    m_anReflecting.clear();
    m_nTransmission = 1.0;
    for ( int nIndex = 0; nIndex < (int)m_aoSurfaces.size(); nIndex++ )
    {
        FLT nReflect = Reflectance( nIndex, CHANNEL_ALL );

        if ( nReflect > 0.0 )
        {
            m_anReflecting.push_back( nIndex );
            m_nTransmission *= 1.0 - nReflect;
        }
    }
    m_bPrepared = TRUE;
    return TRUE;
}

void CLens::FindPupil( int nRing, SPupil &oPupil ) const
{
    FLT                 nRear = m_aoSurfaces[ AimIndex() ].nAperture;
    FLT                 nCell = ( 2.0 * nRear ) / PUPIL_GRID;
    int                 anChannels[ 3 ] = { CHANNEL_ALL, CHANNEL_ALL, CHANNEL_ALL };
    int                 nChannels = 1;
    std::vector<FLT>    anPassed;       // x, y of each grid point that got through
    std::vector<FLT>    anFrom;         // x, y, z of each film point traced from

        // Points across the ring (on the +x axis), or across the cell.
    if ( m_bAnamorphic )
    {
        FLT nSide = m_nPupilReach / PUPIL_CELLS;
        int nColumn = nRing % PUPIL_CELLS;
        int nRow = nRing / PUPIL_CELLS;

        for ( int nUp = 0; nUp < 3; nUp++ )
        {
            for ( int nAcross = 0; nAcross < 3; nAcross++ )
            {
                FLT nAtX = ( nColumn + ( nAcross / 2.0 ) ) * nSide;
                FLT nAtY = ( nRow + ( nUp / 2.0 ) ) * nSide;

                anFrom.push_back( nAtX );
                anFrom.push_back( nAtY );
                anFrom.push_back( m_nSensorZ - FilmSag( SQRT( ( nAtX * nAtX ) + ( nAtY * nAtY ) ) ) );
            }
        }
    }
    else
    {
        for ( int nRadius = 0; nRadius < PUPIL_RADII; nRadius++ )
        {
            FLT nAt = ( ( nRing + ( (FLT)nRadius / ( PUPIL_RADII - 1 ) ) ) / PUPIL_RINGS ) * m_nPupilReach;

            anFrom.push_back( nAt );
            anFrom.push_back( 0.0 );
            anFrom.push_back( m_nSensorZ - FilmSag( nAt ) );
        }
    }

        // Tilted film, or film the moved lens sees aslant, strays off the
        // film plane: from points as far before and behind it too.
    if ( m_nFilmSpread > 0.0 )
    {
        size_t nPoints = anFrom.size();

        for ( size_t nAt = 0; nAt < nPoints; nAt += 3 )
        {
            for ( int nSide = -1; nSide <= 1; nSide += 2 )
            {
                anFrom.push_back( anFrom[ nAt ] );
                anFrom.push_back( anFrom[ nAt + 1 ] );
                anFrom.push_back( anFrom[ nAt + 2 ] + ( nSide * m_nFilmSpread ) );
            }
        }
    }

        // A chromatic lens's pupil is where any of its colors gets through.
    if ( IsChromatic() )
    {
        anChannels[ 0 ] = CHANNEL_RED;
        anChannels[ 1 ] = CHANNEL_GREEN;
        anChannels[ 2 ] = CHANNEL_BLUE;
        nChannels = 3;
    }

    {
        FLT     nMinX = 1e300, nMaxX = -1e300, nMinY = 1e300, nMaxY = -1e300;

        anPassed.clear();

            // The grid's points on the rear element, and whether any ray
            // gets through to each. Each point tries the film points and
            // channels in turn until one does; here every point still
            // waiting takes its next try together with the others.
        std::vector<FLT>            anGridX, anGridY;
        std::vector<unsigned char>  abThrough;
        std::vector<int>            anWaiting;
        SRayBatch                   oBatch;

        for ( int nRow = 0; nRow < PUPIL_GRID; nRow++ )
        {
            for ( int nColumn = 0; nColumn < PUPIL_GRID; nColumn++ )
            {
                FLT nX = ( ( nColumn + 0.5 ) * nCell ) - nRear;
                FLT nY = ( ( nRow + 0.5 ) * nCell ) - nRear;

                if ( ( nX * nX ) + ( nY * nY ) > nRear * nRear )
                    continue;
                anWaiting.push_back( (int)anGridX.size() );
                anGridX.push_back( nX );
                anGridY.push_back( nY );
            }
        }
        abThrough.assign( anGridX.size(), 0 );
        for ( size_t nFrom = 0; ! anWaiting.empty() && nFrom < anFrom.size(); nFrom += 3 )
        {
            FLT nSensorX = anFrom[ nFrom ];
            FLT nSensorY = anFrom[ nFrom + 1 ];
            FLT nSensorZ = anFrom[ nFrom + 2 ];

            for ( int nChannel = 0; ! anWaiting.empty() && nChannel < nChannels; nChannel++ )
            {
                oBatch.Clear();
                for ( size_t nWait = 0; nWait < anWaiting.size(); nWait++ )
                {
                    FLT nX = anGridX[ (size_t)anWaiting[ nWait ] ];
                    FLT nY = anGridY[ (size_t)anWaiting[ nWait ] ];
                    FLT anOrigin[ 3 ] = { nSensorX, nSensorY, nSensorZ };
                    FLT anDirection[ 3 ] = { nX - nSensorX, nY - nSensorY, m_anVertexZ[ AimIndex() ] - nSensorZ };

                    Normalize( anDirection );
                    oBatch.Add( anOrigin, anDirection );
                }
                oBatch.abPassed.assign( (size_t)oBatch.Size(), 0 );
                TraceMany( oBatch.Size(), &oBatch.anOX[ 0 ], &oBatch.anOY[ 0 ], &oBatch.anOZ[ 0 ], &oBatch.anDX[ 0 ], &oBatch.anDY[ 0 ],
                           &oBatch.anDZ[ 0 ], anChannels[ nChannel ], &oBatch.abPassed[ 0 ] );

                std::vector<int> anStill;

                for ( size_t nWait = 0; nWait < anWaiting.size(); nWait++ )
                {
                    if ( oBatch.abPassed[ nWait ] )
                        abThrough[ (size_t)anWaiting[ nWait ] ] = 1;
                    else
                        anStill.push_back( anWaiting[ nWait ] );
                }
                anWaiting.swap( anStill );
            }
        }
        for ( size_t nPoint = 0; nPoint < anGridX.size(); nPoint++ )
        {
            if ( abThrough[ nPoint ] )
            {
                FLT nX = anGridX[ nPoint ];
                FLT nY = anGridY[ nPoint ];

                anPassed.push_back( nX );
                anPassed.push_back( nY );
                nMinX = ( nX < nMinX ) ? nX : nMinX;
                nMaxX = ( nX > nMaxX ) ? nX : nMaxX;
                nMinY = ( nY < nMinY ) ? nY : nMinY;
                nMaxY = ( nY > nMaxY ) ? nY : nMaxY;
            }
        }

        oPupil.bOpen = anPassed.empty() ? FALSE : TRUE;
        if ( ! oPupil.bOpen )
            return;

            // An ellipse in the passing points' bounding box, grown until it
            // holds the whole cell around every one of them, and a little
            // more, so nothing that gets through is left out.
        oPupil.nCenterX = ( nMinX + nMaxX ) / 2.0;
        oPupil.nCenterY = ( nMinY + nMaxY ) / 2.0;
        oPupil.nHalfX = ( ( nMaxX - nMinX ) / 2.0 ) + ( nCell / 2.0 );
        oPupil.nHalfY = ( ( nMaxY - nMinY ) / 2.0 ) + ( nCell / 2.0 );

        FLT nFarthest = 0.0;

        for ( size_t nAt = 0; nAt < anPassed.size(); nAt += 2 )
        {
            FLT nDX = anPassed[ nAt ] - oPupil.nCenterX;
            FLT nDY = anPassed[ nAt + 1 ] - oPupil.nCenterY;

                // The cell's corner farthest from the center.
            nDX = ( nDX >= 0.0 ) ? nDX + ( nCell / 2.0 ) : nDX - ( nCell / 2.0 );
            nDY = ( nDY >= 0.0 ) ? nDY + ( nCell / 2.0 ) : nDY - ( nCell / 2.0 );

            FLT nReach = ( ( nDX * nDX ) / ( oPupil.nHalfX * oPupil.nHalfX ) ) + ( ( nDY * nDY ) / ( oPupil.nHalfY * oPupil.nHalfY ) );

            nFarthest = ( nReach > nFarthest ) ? nReach : nFarthest;
        }

        FLT nGrow = ( nFarthest > 1.0 ) ? SQRT( nFarthest ) : 1.0;

        oPupil.nHalfX *= nGrow * 1.01;
        oPupil.nHalfY *= nGrow * 1.01;

            // No smaller than the whole rear element (light gets through all
            // of it, as when the stop is the last surface): aim at that.
        if ( oPupil.nHalfX * oPupil.nHalfY >= nRear * nRear )
        {
            oPupil.nCenterX = oPupil.nCenterY = 0.0;
            oPupil.nHalfX = oPupil.nHalfY = nRear;
        }
    }
}






namespace
{
    void PutBigEndian( std::vector<unsigned char> &anOut, double dValue )
    {
        uint64_t nBits;

        memcpy( &nBits, &dValue, sizeof( nBits ) );
        for ( int nByte = 7; nByte >= 0; nByte-- )
            anOut.push_back( (unsigned char)( nBits >> ( nByte * 8 ) ) );
    }

    double GetBigEndian( const std::vector<unsigned char> &anIn, size_t nAt )
    {
        uint64_t nBits = 0;
        double   dValue;

        for ( int nByte = 0; nByte < 8; nByte++ )
            nBits = ( nBits << 8 ) | anIn[ nAt + (size_t)nByte ];
        memcpy( &dValue, &nBits, sizeof( dValue ) );
        return dValue;
    }

        // The tables as bytes: each ring's center, half widths and whether it
        // is open; then, for each channel, how many shares and the shares.
        // Doubles, big-endian, so they read back exactly anywhere.
    std::vector<unsigned char> TablesToBytes( const std::vector<CLens::SPupil> &aoRings, const std::vector<FLT> *aanPass )
    {
        std::vector<unsigned char> anOut;

        PutBigEndian( anOut, (double)aoRings.size() );
        for ( size_t nRing = 0; nRing < aoRings.size(); nRing++ )
        {
            PutBigEndian( anOut, (double)aoRings[ nRing ].nCenterX );
            PutBigEndian( anOut, (double)aoRings[ nRing ].nCenterY );
            PutBigEndian( anOut, (double)aoRings[ nRing ].nHalfX );
            PutBigEndian( anOut, (double)aoRings[ nRing ].nHalfY );
            PutBigEndian( anOut, aoRings[ nRing ].bOpen ? 1.0 : 0.0 );
        }
        for ( int nChannel = 0; nChannel < 4; nChannel++ )
        {
            PutBigEndian( anOut, (double)aanPass[ nChannel ].size() );
            for ( size_t nKnot = 0; nKnot < aanPass[ nChannel ].size(); nKnot++ )
                PutBigEndian( anOut, (double)aanPass[ nChannel ][ nKnot ] );
        }
        return anOut;
    }

    bool BytesToTables( const std::vector<unsigned char> &anIn, std::vector<CLens::SPupil> &aoRings, std::vector<FLT> *aanPass )
    {
        size_t nAt = 0;

        auto Next = [ & ]( double &dValue ) -> bool
        {
            if ( nAt + 8 > anIn.size() )
                return false;
            dValue = GetBigEndian( anIn, nAt );
            nAt += 8;
            return true;
        };

        double dCount;

        if ( ! Next( dCount ) || ( dCount != PUPIL_RINGS && dCount != PUPIL_CELLS * PUPIL_CELLS ) )
            return false;

        int nPupils = (int)dCount;
        int nKnots = ( nPupils == PUPIL_RINGS ) ? ( PUPIL_RINGS + 1 ) : ( ( PUPIL_CELLS + 1 ) * ( PUPIL_CELLS + 1 ) );

        aoRings.assign( (size_t)nPupils, CLens::SPupil() );
        for ( int nRing = 0; nRing < nPupils; nRing++ )
        {
            double adValue[ 5 ];

            for ( int nValue = 0; nValue < 5; nValue++ )
            {
                if ( ! Next( adValue[ nValue ] ) )
                    return false;
            }
            aoRings[ (size_t)nRing ].nCenterX = (FLT)adValue[ 0 ];
            aoRings[ (size_t)nRing ].nCenterY = (FLT)adValue[ 1 ];
            aoRings[ (size_t)nRing ].nHalfX = (FLT)adValue[ 2 ];
            aoRings[ (size_t)nRing ].nHalfY = (FLT)adValue[ 3 ];
            aoRings[ (size_t)nRing ].bOpen = ( adValue[ 4 ] != 0.0 ) ? TRUE : FALSE;
        }
        for ( int nChannel = 0; nChannel < 4; nChannel++ )
        {
            if ( ! Next( dCount ) || ( dCount != 0.0 && dCount != nKnots ) )
                return false;
            aanPass[ nChannel ].assign( (size_t)dCount, 0.0 );
            for ( size_t nKnot = 0; nKnot < aanPass[ nChannel ].size(); nKnot++ )
            {
                double dValue;

                if ( ! Next( dValue ) )
                    return false;
                aanPass[ nChannel ][ nKnot ] = (FLT)dValue;
            }
        }
        return nAt == anIn.size();
    }

        // One of the threads working out the tables: takes jobs (a ring, or
        // a channel's share at a ring's edge) until there are none left.
    class CTableWorker : public IASLib::CThread
    {
        protected:
            std::atomic<int>       &m_nNext;
            int                     m_nJobs;
            std::function<void( int )> m_fnJob;

        public:
            CTableWorker( std::atomic<int> &nNext, int nJobs, std::function<void( int )> fnJob ) :
                IASLib::CThread( "lens tables", true, false, true ),
                m_nNext( nNext ),
                m_nJobs( nJobs ),
                m_fnJob( fnJob )
            {
                Resume();
            }

            virtual void *Run( void )
            {
                for ( int nJob = m_nNext++; nJob < m_nJobs; nJob = m_nNext++ )
                    m_fnJob( nJob );
                return NULL;
            }
    };
}

std::string CLens::TablesKey( void ) const
{
    std::vector<unsigned char>  anBytes;
    uint64_t                    nHash = 1469598103934665603ull;     // FNV-1a
    char                        achKey[ 32 ];

    PutBigEndian( anBytes, 3.0 );       // the tables' layout and how they are worked out
    PutBigEndian( anBytes, (double)PUPIL_RINGS );
    PutBigEndian( anBytes, (double)PUPIL_GRID );
    PutBigEndian( anBytes, (double)PUPIL_RADII );
    PutBigEndian( anBytes, (double)PUPIL_REACH );
    if ( m_bAnamorphic )
    {
        PutBigEndian( anBytes, 600.0 + (double)PUPIL_CELLS );
        PutBigEndian( anBytes, (double)PUPIL_CELL_REACH );
    }
    PutBigEndian( anBytes, (double)EXPOSURE_GRID );
    PutBigEndian( anBytes, (double)EXPOSURE_FINE );
    for ( size_t nIndex = 0; nIndex < m_aoSurfaces.size(); nIndex++ )
    {
        PutBigEndian( anBytes, (double)m_aoSurfaces[ nIndex ].nRadius );
        PutBigEndian( anBytes, (double)m_aoSurfaces[ nIndex ].nThickness );
        PutBigEndian( anBytes, (double)m_aoSurfaces[ nIndex ].nIor );
        PutBigEndian( anBytes, (double)m_aoSurfaces[ nIndex ].nAperture );
        PutBigEndian( anBytes, m_aoSurfaces[ nIndex ].bStop ? 1.0 : 0.0 );
        PutBigEndian( anBytes, (double)m_aoSurfaces[ nIndex ].nAbbe );
        if ( m_aoSurfaces[ nIndex ].nGlass != GLASS_NONE )
            PutBigEndian( anBytes, 100.0 + (double)m_aoSurfaces[ nIndex ].nGlass );
        if ( m_aoSurfaces[ nIndex ].nCylinder != CYLINDER_NONE )
            PutBigEndian( anBytes, 400.0 + (double)m_aoSurfaces[ nIndex ].nCylinder );
        if ( (int)nIndex == m_nFocusSurface && m_nFocusShift != 0.0 )
            PutBigEndian( anBytes, 500.0 + (double)m_nFocusShift );
        if ( IsAspheric( m_aoSurfaces[ nIndex ] ) )
        {
            PutBigEndian( anBytes, 300.0 + (double)m_aoSurfaces[ nIndex ].nConic );
            for ( int nTerm = 0; nTerm < 5; nTerm++ )
                PutBigEndian( anBytes, (double)m_aoSurfaces[ nIndex ].anAspheric[ nTerm ] );
        }
    }
    PutBigEndian( anBytes, (double)m_nStopRadius );
    if ( m_bBladed )
    {
        PutBigEndian( anBytes, 200.0 + (double)m_nBlades );
        PutBigEndian( anBytes, (double)m_nBladeRounding );
        PutBigEndian( anBytes, (double)m_nBladeRotation );
    }
    PutBigEndian( anBytes, (double)m_nSensorZ );
    PutBigEndian( anBytes, (double)m_nSensorWidth );
    PutBigEndian( anBytes, IsChromatic() ? 1.0 : 0.0 );
    if ( m_bMoved )
    {
        PutBigEndian( anBytes, 700.0 );
        PutBigEndian( anBytes, (double)m_nPupilReach );
        PutBigEndian( anBytes, (double)m_nFilmSpread );
    }
    if ( m_nFilmRadius != 0.0 )
        PutBigEndian( anBytes, 800.0 + (double)m_nFilmRadius );

    for ( size_t nIndex = 0; nIndex < anBytes.size(); nIndex++ )
    {
        nHash ^= anBytes[ nIndex ];
        nHash *= 1099511628211ull;
    }
    snprintf( achKey, sizeof( achKey ), "%016llx", (unsigned long long)nHash );
    return achKey;
}

void CLens::BuildTables( void )
{
    std::shared_ptr<STables>    pTables = std::make_shared<STables>();
    std::vector<int>            anChannels;
    std::atomic<int>            nNext( 0 );

        // The channels rays are traced in: red, green and blue apart for a
        // chromatic lens, else all at once.
    if ( IsChromatic() )
        anChannels = { CHANNEL_RED, CHANNEL_GREEN, CHANNEL_BLUE };
    else
        anChannels = { CHANNEL_ALL };

    int nPupils = m_bAnamorphic ? ( PUPIL_CELLS * PUPIL_CELLS ) : PUPIL_RINGS;
    int nKnots = m_bAnamorphic ? ( ( PUPIL_CELLS + 1 ) * ( PUPIL_CELLS + 1 ) ) : ( PUPIL_RINGS + 1 );

    pTables->aoRings.assign( (size_t)nPupils, SPupil() );
    for ( size_t nIndex = 0; nIndex < anChannels.size(); nIndex++ )
        pTables->anPass[ anChannels[ nIndex ] ].assign( (size_t)nKnots, 0.0 );

        // Jobs: every ring (or cell), then every channel's share at every
        // ring edge (or cell corner).
    int  nJobs = nPupils + ( (int)anChannels.size() * nKnots );
    auto Job = [ & ]( int nJob )
    {
        if ( nJob < nPupils )
            FindPupil( nJob, pTables->aoRings[ (size_t)nJob ] );
        else
        {
            int nShare = nJob - nPupils;
            int nChannel = anChannels[ (size_t)( nShare / nKnots ) ];
            int nKnot = nShare % nKnots;

            pTables->anPass[ nChannel ][ (size_t)nKnot ] = FindPass( nKnot, nChannel );
        }
    };

    int nThreads = (int)std::thread::hardware_concurrency();

    nThreads = ( nThreads < 1 ) ? 1 : ( nThreads > nJobs ) ? nJobs : nThreads;

    std::vector<CTableWorker *> apWorkers;

    for ( int nThread = 0; nThread < nThreads; nThread++ )
        apWorkers.push_back( new CTableWorker( nNext, nJobs, Job ) );
    for ( size_t nThread = 0; nThread < apWorkers.size(); nThread++ )
    {
        apWorkers[ nThread ]->Join();
        delete apWorkers[ nThread ];
    }
    m_pTables = pTables;
}

FLT CLens::FindPass( int nKnot, int nChannel ) const
{
    FLT nSensorX = ( (FLT)nKnot / PUPIL_RINGS ) * m_nPupilReach;
    FLT nSensorY = 0.0;

    if ( m_bAnamorphic )
    {
        nSensorX = ( (FLT)( nKnot % ( PUPIL_CELLS + 1 ) ) / PUPIL_CELLS ) * m_nPupilReach;
        nSensorY = ( (FLT)( nKnot / ( PUPIL_CELLS + 1 ) ) / PUPIL_CELLS ) * m_nPupilReach;
    }
        // Curved film's place there (tilted film strays a little either
        // side, and takes the flat film's share).
    FLT nSensorZ = ( m_nFilmRadius != 0.0 ) ? m_nSensorZ - FilmSag( SQRT( ( nSensorX * nSensorX ) + ( nSensorY * nSensorY ) ) ) : m_nSensorZ;

        // Measured as the exposure is, so at the center this is exactly the
        // share the exposure makes up for.
    return PassShare( nSensorX, nSensorY, nSensorZ, nChannel );
}

FLT CLens::PassShare( FLT nSensorX, FLT nSensorY, FLT nSensorZ, int nChannel ) const
{
    FLT                 nRear = m_aoSurfaces[ AimIndex() ].nAperture;
    FLT                 nCell = ( 2.0 * nRear ) / EXPOSURE_GRID;
    FLT                 nMinX = 1e300, nMaxX = -1e300, nMinY = 1e300, nMaxY = -1e300;
    SRayBatch           oBatch;
    std::vector<FLT>    anAt;       // x, y of each ray in the batch
        // The rays toward points of the rear element, traced together.
    auto Aim = [ & ]( FLT nX, FLT nY )
    {
        if ( ( nX * nX ) + ( nY * nY ) > nRear * nRear )
            return;

        FLT anOrigin[ 3 ] = { nSensorX, nSensorY, nSensorZ };
        FLT anDirection[ 3 ] = { nX - nSensorX, nY - nSensorY, m_anVertexZ[ AimIndex() ] - nSensorZ };

        Normalize( anDirection );
        oBatch.Add( anOrigin, anDirection );
        anAt.push_back( nX );
        anAt.push_back( nY );
    };
    auto TraceAll = [ & ]( void )
    {
        oBatch.abPassed.assign( (size_t)oBatch.Size(), 0 );
        if ( oBatch.Size() > 0 )
            TraceMany( oBatch.Size(), &oBatch.anOX[ 0 ], &oBatch.anOY[ 0 ], &oBatch.anOZ[ 0 ], &oBatch.anDX[ 0 ], &oBatch.anDY[ 0 ],
                       &oBatch.anDZ[ 0 ], nChannel, &oBatch.abPassed[ 0 ] );
    };

        // Where on the rear element light gets through, roughly: a coarse
        // grid over all of it. Stopped down, only a few of its cells pass,
        // too few to measure the share by (it would step from one ring of
        // the sensor to the next, and show as rings in the picture).
    for ( int nRow = 0; nRow < EXPOSURE_GRID; nRow++ )
    {
        for ( int nColumn = 0; nColumn < EXPOSURE_GRID; nColumn++ )
            Aim( ( ( nColumn + 0.5 ) * nCell ) - nRear, ( ( nRow + 0.5 ) * nCell ) - nRear );
    }
    TraceAll();
    for ( int nRay = 0; nRay < oBatch.Size(); nRay++ )
    {
        if ( oBatch.abPassed[ (size_t)nRay ] )
        {
            FLT nX = anAt[ (size_t)( nRay * 2 ) ];
            FLT nY = anAt[ (size_t)( nRay * 2 ) + 1 ];

            nMinX = ( nX < nMinX ) ? nX : nMinX;
            nMaxX = ( nX > nMaxX ) ? nX : nMaxX;
            nMinY = ( nY < nMinY ) ? nY : nMinY;
            nMaxY = ( nY > nMaxY ) ? nY : nMaxY;
        }
    }
    if ( nMinX > nMaxX )
        return 0.0;

        // So a fine grid over that part, a cell wider all round, measures
        // it: the share is the area that passes over the rear element's.
    nMinX -= nCell;
    nMaxX += nCell;
    nMinY -= nCell;
    nMaxY += nCell;

    FLT nWide = ( nMaxX - nMinX ) / EXPOSURE_FINE;
    FLT nHigh = ( nMaxY - nMinY ) / EXPOSURE_FINE;
    int nPassed = 0;

    oBatch.Clear();
    anAt.clear();
    for ( int nRow = 0; nRow < EXPOSURE_FINE; nRow++ )
    {
        for ( int nColumn = 0; nColumn < EXPOSURE_FINE; nColumn++ )
            Aim( nMinX + ( ( nColumn + 0.5 ) * nWide ), nMinY + ( ( nRow + 0.5 ) * nHigh ) );
    }
    TraceAll();
    for ( int nRay = 0; nRay < oBatch.Size(); nRay++ )
        nPassed += oBatch.abPassed[ (size_t)nRay ];

    FLT nShare = ( nPassed * nWide * nHigh ) / ( PI * nRear * nRear );

    return ( nShare > 1.0 ) ? 1.0 : nShare;
}

FLT CLens::FilmSag( FLT nRadius ) const
{
    if ( m_nFilmRadius == 0.0 )
        return 0.0;

    FLT nR = ABS( m_nFilmRadius );
    FLT nSag = nR - SQRT( ( nR * nR ) - ( nRadius * nRadius ) );

    return ( m_nFilmRadius > 0.0 ) ? nSag : -nSag;
}

void CLens::FilmPoint( FLT nX, FLT nY, FLT anPoint[ 3 ] ) const
{
    FLT nZ = ( m_nFilmRadius != 0.0 ) ? -FilmSag( SQRT( ( nX * nX ) + ( nY * nY ) ) ) : 0.0;

    if ( ! m_bMoved )
    {
        anPoint[ 0 ] = nX;
        anPoint[ 1 ] = nY;
        anPoint[ 2 ] = ( m_nFilmRadius != 0.0 ) ? m_nSensorZ + nZ : m_nSensorZ;
        return;
    }

        // On the back, turned round the film's center; then seen from the
        // lens, which is raised, shifted and turned round its stop.
    FLT anBody[ 3 ];

    for ( int nRow = 0; nRow < 3; nRow++ )
        anBody[ nRow ] = ( m_anBackTurn[ nRow * 3 ] * nX ) + ( m_anBackTurn[ ( nRow * 3 ) + 1 ] * nY ) + ( m_anBackTurn[ ( nRow * 3 ) + 2 ] * nZ );
    anBody[ 0 ] -= m_oMovements.nShift;
    anBody[ 1 ] -= m_oMovements.nRise;
    anBody[ 2 ] += m_nSensorZ - m_nPivotZ;
    for ( int nRow = 0; nRow < 3; nRow++ )
        anPoint[ nRow ] = ( m_anFrontTurn[ nRow ] * anBody[ 0 ] ) + ( m_anFrontTurn[ 3 + nRow ] * anBody[ 1 ] ) + ( m_anFrontTurn[ 6 + nRow ] * anBody[ 2 ] );
    anPoint[ 2 ] += m_nPivotZ;
}

FLT CLens::GetWorkingStop( void ) const
{
    return ( GetFNumber() / SQRT( m_nTransmission ) ) * m_nBellows;
}

void CLens::ToCameraFrame( FLT anOrigin[ 3 ], FLT anDirection[ 3 ] ) const
{
    if ( m_bMoved )
    {
            // From the lens's frame back to the camera's.
        FLT anAt[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] - m_nPivotZ };
        FLT anWay[ 3 ] = { anDirection[ 0 ], anDirection[ 1 ], anDirection[ 2 ] };

        for ( int nRow = 0; nRow < 3; nRow++ )
        {
            anOrigin[ nRow ] = ( m_anFrontTurn[ nRow * 3 ] * anAt[ 0 ] ) + ( m_anFrontTurn[ ( nRow * 3 ) + 1 ] * anAt[ 1 ] ) +
                               ( m_anFrontTurn[ ( nRow * 3 ) + 2 ] * anAt[ 2 ] );
            anDirection[ nRow ] = ( m_anFrontTurn[ nRow * 3 ] * anWay[ 0 ] ) + ( m_anFrontTurn[ ( nRow * 3 ) + 1 ] * anWay[ 1 ] ) +
                                  ( m_anFrontTurn[ ( nRow * 3 ) + 2 ] * anWay[ 2 ] );
        }
        anOrigin[ 0 ] += m_oMovements.nShift;
        anOrigin[ 1 ] += m_oMovements.nRise;
        anOrigin[ 2 ] += m_nPivotZ;
    }
}

BOOL CLens::RayFor( FLT nScreenX, FLT nScreenY, FLT nAspect, FLT nLensU, FLT nLensV, FLT anOrigin[ 3 ], FLT anDirection[ 3 ],
                    int nChannel, FLT *pnWeight ) const
{
    if ( pnWeight )
        *pnWeight = 1.0;
    if ( ! m_bPrepared || ! ( nAspect > 0.0 ) )
        return FALSE;

    FLT nHalfWidth = m_nSensorWidth / 2.0;
        // An anamorphic lens squeezes the picture across: each pixel is as
        // much taller than wide on the sensor, so it comes out unsqueezed.
    FLT nHalfHeight = nHalfWidth * m_nSqueeze / nAspect;
    FLT anFilm[ 3 ];

        // The image lands upside down and mirrored on the film.
    FilmPoint( -nScreenX * nHalfWidth, -nScreenY * nHalfHeight, anFilm );
    if ( ! RayFrom( anFilm, nLensU, nLensV, anOrigin, anDirection, nChannel, pnWeight ) )
        return FALSE;
    ToCameraFrame( anOrigin, anDirection );
    return TRUE;
}

FLT CLens::PassWeight( int nChannel, int nRing, FLT nFromCenter, int nRow, int nColumn, FLT nAcrossX, FLT nAcrossY, FLT nShare ) const
{
        // The share that gets through, between this ring's edges.
    FLT                     nWeight;
    FLT                     nAcross = ( ( nFromCenter / m_nPupilReach ) * PUPIL_RINGS ) - nRing;
    int                     nSlot = ( nChannel >= CHANNEL_RED && nChannel <= CHANNEL_BLUE ) ? nChannel : CHANNEL_ALL;

        // A single wavelength takes the share of the nearest of the three
        // channels the lens measured.
    if ( IsSpectral( nChannel ) )
    {
        FLT nMicrometers = ChannelWavelength( nChannel ) / 1000.0;

        nSlot = ( nMicrometers >= ( WAVELENGTH_C + WAVELENGTH_D ) / 2.0 ) ? CHANNEL_RED :
                ( nMicrometers >= ( WAVELENGTH_D + WAVELENGTH_F ) / 2.0 ) ? CHANNEL_GREEN : CHANNEL_BLUE;
    }
    const std::vector<FLT> &anPass = m_pTables->anPass[ nSlot ];

        // A channel that isn't traced (a chromatic lens's all-channel ray)
        // has no share: it is only aimed.
    if ( anPass.empty() )
        nWeight = 1.0;
    else if ( m_bAnamorphic )
    {
            // Between the cell's four corners.
        size_t nCorner = (size_t)( ( nRow * ( PUPIL_CELLS + 1 ) ) + nColumn );
        size_t nAbove = nCorner + PUPIL_CELLS + 1;

        nWeight = ( ( ( anPass[ nCorner ] * ( 1.0 - nAcrossX ) ) + ( anPass[ nCorner + 1 ] * nAcrossX ) ) * ( 1.0 - nAcrossY ) ) +
                  ( ( ( anPass[ nAbove ] * ( 1.0 - nAcrossX ) ) + ( anPass[ nAbove + 1 ] * nAcrossX ) ) * nAcrossY );
    }
    else
        nWeight = ( anPass[ (size_t)nRing ] * ( 1.0 - nAcross ) ) + ( anPass[ (size_t)nRing + 1 ] * nAcross );
    if ( nShare != 1.0 )
        nWeight *= nShare;
    return nWeight;
}

int CLens::RayFromStart( const FLT anFilm[ 3 ], FLT nLensU, FLT nLensV, FLT anOrigin[ 3 ], FLT anDirection[ 3 ], SAim &oAim ) const
{
    FLT nRear = m_aoSurfaces[ AimIndex() ].nAperture;
    FLT nShare = 1.0;           // what an ordinary ray counts for: all, unless some are ghosts

    if ( m_nGhosts > 0.0 && m_anReflecting.size() >= 2 )
    {
            // A share of the rays are ghosts, picked by a hash of the ray's
            // lens point (so every task picks the same): each a pair of
            // reflecting surfaces, aimed anywhere on the rear element, and
            // weighed by the light the pair reflects over the chance of
            // picking it. The rest count for the share left.
        FLT nPick, nPair;

        RetryPoint( nLensU, nLensV, 101, nPick, nPair );
        if ( nPick < m_nGhosts )
            return AIM_ALONE;       // a ghost: traced one at a time
        nShare = 1.0 / ( 1.0 - m_nGhosts );
    }
    FLT nX = 0.0;
    FLT nY = 0.0;

    anOrigin[ 0 ] = anFilm[ 0 ];
    anOrigin[ 1 ] = anFilm[ 1 ];
    anOrigin[ 2 ] = anFilm[ 2 ];

    FLT nFromCenter = SQRT( ( anOrigin[ 0 ] * anOrigin[ 0 ] ) + ( anOrigin[ 1 ] * anOrigin[ 1 ] ) );
    int nRing = ( m_nPupilReach > 0.0 ) ? (int)( ( nFromCenter / m_nPupilReach ) * PUPIL_RINGS ) : PUPIL_RINGS;
    FLT nAcrossX = 0.0;     // an anamorphic lens's place in its cell, 0 to 1 each way
    FLT nAcrossY = 0.0;
    int nColumn = 0;
    int nRow = 0;

    if ( m_bAnamorphic )
    {
        FLT nCellX = ( m_nPupilReach > 0.0 ) ? ( ABS( anOrigin[ 0 ] ) / m_nPupilReach ) * PUPIL_CELLS : PUPIL_CELLS;
        FLT nCellY = ( m_nPupilReach > 0.0 ) ? ( ABS( anOrigin[ 1 ] ) / m_nPupilReach ) * PUPIL_CELLS : PUPIL_CELLS;

        nColumn = (int)nCellX;
        nRow = (int)nCellY;
        nAcrossX = nCellX - nColumn;
        nAcrossY = nCellY - nRow;
        nRing = ( nColumn >= PUPIL_CELLS || nRow >= PUPIL_CELLS ) ? -1 : ( nRow * PUPIL_CELLS ) + nColumn;
        if ( m_pTables && m_pTables->aoRings.size() != (size_t)( PUPIL_CELLS * PUPIL_CELLS ) )
            nRing = -1;
    }
    else if ( m_pTables && m_pTables->aoRings.size() != (size_t)PUPIL_RINGS )
        nRing = -1;

    if ( nRing < 0 || nRing >= (int)( m_pTables ? m_pTables->aoRings.size() : 0 ) )
    {
            // Beyond the rings: anywhere on the rear element, by Shirley and
            // Chiu's concentric map from the unit square to the disc, which
            // keeps an even spread even.
        ConcentricDisc( nLensU, nLensV, nX, nY );
        nX *= nRear;
        nY *= nRear;
        anDirection[ 0 ] = nX - anOrigin[ 0 ];
        anDirection[ 1 ] = nY - anOrigin[ 1 ];
        anDirection[ 2 ] = m_anVertexZ[ AimIndex() ] - anOrigin[ 2 ];
        Normalize( anDirection );
        oAim.bPupil = FALSE;
        oAim.nShare = nShare;
        return AIM_TRACE;
    }
    else
    {
            // Inside the exit pupil's ellipse for this ring, found for a
            // point on the +x axis, turned to where this point is. A ray the
            // lens blocks is cast again at another point, until one gets
            // through; it counts for the share of rays aimed anywhere on the
            // rear element that would have, so the image is exactly as bright
            // (and vignetted) as before, without the noise of blocked rays.
        const SPupil &oPupil = m_pTables->aoRings[ (size_t)nRing ];

        if ( ! oPupil.bOpen )
            return AIM_BLOCKED;

        FLT     nCos = ( nFromCenter > 0.0 ) ? anOrigin[ 0 ] / nFromCenter : 1.0;
        FLT     nSin = ( nFromCenter > 0.0 ) ? anOrigin[ 1 ] / nFromCenter : 0.0;
        FLT     nMirrorX = ( anOrigin[ 0 ] < 0.0 ) ? -1.0 : 1.0;    // an anamorphic's quarter, mirrored
        FLT     nMirrorY = ( anOrigin[ 1 ] < 0.0 ) ? -1.0 : 1.0;
        FLT     nU = nLensU;
        FLT     nV = nLensV;
        FLT     anStart[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };

            // The first try only; a blocked one goes on one ray at a time.
        FLT nDiscX, nDiscY;

        ConcentricDisc( nU, nV, nDiscX, nDiscY );

        FLT nPupilX = oPupil.nCenterX + ( nDiscX * oPupil.nHalfX );
        FLT nPupilY = oPupil.nCenterY + ( nDiscY * oPupil.nHalfY );

        if ( m_bAnamorphic )
        {
            nX = nPupilX * nMirrorX;
            nY = nPupilY * nMirrorY;
        }
        else
        {
            nX = ( nPupilX * nCos ) - ( nPupilY * nSin );
            nY = ( nPupilX * nSin ) + ( nPupilY * nCos );
        }
        if ( ( nX * nX ) + ( nY * nY ) > nRear * nRear )
            return AIM_ALONE;       // off the rear element

        anOrigin[ 0 ] = anStart[ 0 ];
        anOrigin[ 1 ] = anStart[ 1 ];
        anOrigin[ 2 ] = anStart[ 2 ];
        anDirection[ 0 ] = nX - anOrigin[ 0 ];
        anDirection[ 1 ] = nY - anOrigin[ 1 ];
        anDirection[ 2 ] = m_anVertexZ[ AimIndex() ] - anOrigin[ 2 ];
        Normalize( anDirection );
        oAim.bPupil = TRUE;
        oAim.nRing = nRing;
        oAim.nFromCenter = nFromCenter;
        oAim.nRow = nRow;
        oAim.nColumn = nColumn;
        oAim.nAcrossX = nAcrossX;
        oAim.nAcrossY = nAcrossY;
        oAim.nShare = nShare;
        return AIM_TRACE;
    }
}

BOOL CLens::RayFrom( const FLT anFilm[ 3 ], FLT nLensU, FLT nLensV, FLT anOrigin[ 3 ], FLT anDirection[ 3 ],
                     int nChannel, FLT *pnWeight ) const
{
    FLT nRear = m_aoSurfaces[ AimIndex() ].nAperture;
    FLT nShare = 1.0;           // what an ordinary ray counts for: all, unless some are ghosts

    if ( m_nGhosts > 0.0 && m_anReflecting.size() >= 2 )
    {
            // A share of the rays are ghosts, picked by a hash of the ray's
            // lens point (so every task picks the same): each a pair of
            // reflecting surfaces, aimed anywhere on the rear element, and
            // weighed by the light the pair reflects over the chance of
            // picking it. The rest count for the share left.
        FLT nPick, nPair, nAimU, nAimV;

        RetryPoint( nLensU, nLensV, 101, nPick, nPair );
        if ( nPick < m_nGhosts )
        {
            int nSurfaces = (int)m_anReflecting.size();
            int nPairs = nSurfaces * ( nSurfaces - 1 ) / 2;
            int nWhich = (int)( nPair * nPairs );
            int nFirst = 0;

            if ( nWhich >= nPairs )
                nWhich = nPairs - 1;
            while ( nWhich >= nSurfaces - 1 - nFirst )
            {
                nWhich -= nSurfaces - 1 - nFirst;
                nFirst++;
            }

            int nSecond = nFirst + 1 + nWhich;

            FLT nX, nY;

            RetryPoint( nLensU, nLensV, 102, nAimU, nAimV );
            ConcentricDisc( nAimU, nAimV, nX, nY );
            anOrigin[ 0 ] = anFilm[ 0 ];
            anOrigin[ 1 ] = anFilm[ 1 ];
            anOrigin[ 2 ] = anFilm[ 2 ];
            anDirection[ 0 ] = ( nX * nRear ) - anOrigin[ 0 ];
            anDirection[ 1 ] = ( nY * nRear ) - anOrigin[ 1 ];
            anDirection[ 2 ] = m_anVertexZ[ AimIndex() ] - anOrigin[ 2 ];
            Normalize( anDirection );
            if ( ! TraceGhost( anOrigin, anDirection, m_anReflecting[ (size_t)nFirst ], m_anReflecting[ (size_t)nSecond ], nChannel ) )
                return FALSE;
            if ( pnWeight )
                *pnWeight = Reflectance( m_anReflecting[ (size_t)nFirst ], nChannel ) *
                            Reflectance( m_anReflecting[ (size_t)nSecond ], nChannel ) * (FLT)nPairs / m_nGhosts;
            return TRUE;
        }
        nShare = 1.0 / ( 1.0 - m_nGhosts );
    }
    FLT nX = 0.0;
    FLT nY = 0.0;

    anOrigin[ 0 ] = anFilm[ 0 ];
    anOrigin[ 1 ] = anFilm[ 1 ];
    anOrigin[ 2 ] = anFilm[ 2 ];

    FLT nFromCenter = SQRT( ( anOrigin[ 0 ] * anOrigin[ 0 ] ) + ( anOrigin[ 1 ] * anOrigin[ 1 ] ) );
    int nRing = ( m_nPupilReach > 0.0 ) ? (int)( ( nFromCenter / m_nPupilReach ) * PUPIL_RINGS ) : PUPIL_RINGS;
    FLT nAcrossX = 0.0;     // an anamorphic lens's place in its cell, 0 to 1 each way
    FLT nAcrossY = 0.0;
    int nColumn = 0;
    int nRow = 0;

    if ( m_bAnamorphic )
    {
        FLT nCellX = ( m_nPupilReach > 0.0 ) ? ( ABS( anOrigin[ 0 ] ) / m_nPupilReach ) * PUPIL_CELLS : PUPIL_CELLS;
        FLT nCellY = ( m_nPupilReach > 0.0 ) ? ( ABS( anOrigin[ 1 ] ) / m_nPupilReach ) * PUPIL_CELLS : PUPIL_CELLS;

        nColumn = (int)nCellX;
        nRow = (int)nCellY;
        nAcrossX = nCellX - nColumn;
        nAcrossY = nCellY - nRow;
        nRing = ( nColumn >= PUPIL_CELLS || nRow >= PUPIL_CELLS ) ? -1 : ( nRow * PUPIL_CELLS ) + nColumn;
        if ( m_pTables && m_pTables->aoRings.size() != (size_t)( PUPIL_CELLS * PUPIL_CELLS ) )
            nRing = -1;
    }
    else if ( m_pTables && m_pTables->aoRings.size() != (size_t)PUPIL_RINGS )
        nRing = -1;

    if ( nRing < 0 || nRing >= (int)( m_pTables ? m_pTables->aoRings.size() : 0 ) )
    {
            // Beyond the rings: anywhere on the rear element, by Shirley and
            // Chiu's concentric map from the unit square to the disc, which
            // keeps an even spread even.
        ConcentricDisc( nLensU, nLensV, nX, nY );
        nX *= nRear;
        nY *= nRear;
    }
    else
    {
            // Inside the exit pupil's ellipse for this ring, found for a
            // point on the +x axis, turned to where this point is. A ray the
            // lens blocks is cast again at another point, until one gets
            // through; it counts for the share of rays aimed anywhere on the
            // rear element that would have, so the image is exactly as bright
            // (and vignetted) as before, without the noise of blocked rays.
        const SPupil &oPupil = m_pTables->aoRings[ (size_t)nRing ];

        if ( ! oPupil.bOpen )
            return FALSE;

        FLT     nCos = ( nFromCenter > 0.0 ) ? anOrigin[ 0 ] / nFromCenter : 1.0;
        FLT     nSin = ( nFromCenter > 0.0 ) ? anOrigin[ 1 ] / nFromCenter : 0.0;
        FLT     nMirrorX = ( anOrigin[ 0 ] < 0.0 ) ? -1.0 : 1.0;    // an anamorphic's quarter, mirrored
        FLT     nMirrorY = ( anOrigin[ 1 ] < 0.0 ) ? -1.0 : 1.0;
        FLT     nU = nLensU;
        FLT     nV = nLensV;
        FLT     anStart[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };

            // An aim on the rear element for a try, FALSE if off it.
        auto Aim = [ & ]( int nTry, FLT &nAimX, FLT &nAimY ) -> BOOL
        {
            FLT nDiscX, nDiscY;

            if ( nTry > 0 )
                RetryPoint( nLensU, nLensV, nTry, nU, nV );
            ConcentricDisc( nU, nV, nDiscX, nDiscY );

            FLT nPupilX = oPupil.nCenterX + ( nDiscX * oPupil.nHalfX );
            FLT nPupilY = oPupil.nCenterY + ( nDiscY * oPupil.nHalfY );

            if ( m_bAnamorphic )
            {
                nAimX = nPupilX * nMirrorX;
                nAimY = nPupilY * nMirrorY;
            }
            else
            {
                nAimX = ( nPupilX * nCos ) - ( nPupilY * nSin );
                nAimY = ( nPupilX * nSin ) + ( nPupilY * nCos );
            }
            return ( ( nAimX * nAimX ) + ( nAimY * nAimY ) > nRear * nRear ) ? FALSE : TRUE;
        };
            // In SIMD lanes, the tries after the first go a lane each, and
            // the first of them (in order) that gets through is taken, just
            // as if they had been traced one after another.
        int nLanes = RaySimd::Width( RaySimd::Active() );

        for ( int nTry = 0; nTry < PUPIL_TRIES; )
        {
            if ( nTry == 0 || nLanes <= 1 )
            {
                if ( Aim( nTry++, nX, nY ) )
                {
                    anOrigin[ 0 ] = anStart[ 0 ];
                    anOrigin[ 1 ] = anStart[ 1 ];
                    anOrigin[ 2 ] = anStart[ 2 ];
                    anDirection[ 0 ] = nX - anOrigin[ 0 ];
                    anDirection[ 1 ] = nY - anOrigin[ 1 ];
                    anDirection[ 2 ] = m_anVertexZ[ AimIndex() ] - anOrigin[ 2 ];
                    Normalize( anDirection );
                    if ( Trace( anOrigin, anDirection, FALSE, m_nStopRadius, nChannel ) )
                    {
                        if ( pnWeight )
                            *pnWeight = PassWeight( nChannel, nRing, nFromCenter, nRow, nColumn, nAcrossX, nAcrossY, nShare );
                        return TRUE;
                    }
                }
                continue;
            }

            FLT             anOX[ 8 ], anOY[ 8 ], anOZ[ 8 ], anDX[ 8 ], anDY[ 8 ], anDZ[ 8 ];
            unsigned char   abPassed[ 8 ];
            int             nRays = 0;
            int             nMost = ( nLanes > 8 ) ? 8 : nLanes;

            while ( nRays < nMost && nTry < PUPIL_TRIES )
            {
                if ( ! Aim( nTry++, nX, nY ) )
                    continue;

                FLT anWay[ 3 ] = { nX - anStart[ 0 ], nY - anStart[ 1 ], m_anVertexZ[ AimIndex() ] - anStart[ 2 ] };

                Normalize( anWay );
                anOX[ nRays ] = anStart[ 0 ];
                anOY[ nRays ] = anStart[ 1 ];
                anOZ[ nRays ] = anStart[ 2 ];
                anDX[ nRays ] = anWay[ 0 ];
                anDY[ nRays ] = anWay[ 1 ];
                anDZ[ nRays ] = anWay[ 2 ];
                nRays++;
            }
            if ( nRays == 0 )
                continue;
            TraceMany( nRays, anOX, anOY, anOZ, anDX, anDY, anDZ, nChannel, abPassed );
            for ( int nRay = 0; nRay < nRays; nRay++ )
            {
                if ( abPassed[ nRay ] )
                {
                    anOrigin[ 0 ] = anOX[ nRay ];
                    anOrigin[ 1 ] = anOY[ nRay ];
                    anOrigin[ 2 ] = anOZ[ nRay ];
                    anDirection[ 0 ] = anDX[ nRay ];
                    anDirection[ 1 ] = anDY[ nRay ];
                    anDirection[ 2 ] = anDZ[ nRay ];
                    if ( pnWeight )
                        *pnWeight = PassWeight( nChannel, nRing, nFromCenter, nRow, nColumn, nAcrossX, nAcrossY, nShare );
                    return TRUE;
                }
            }
        }
        return FALSE;       // nothing got through: black
    }

    anDirection[ 0 ] = nX - anOrigin[ 0 ];
    anDirection[ 1 ] = nY - anOrigin[ 1 ];
    anDirection[ 2 ] = m_anVertexZ[ AimIndex() ] - anOrigin[ 2 ];
    Normalize( anDirection );
    if ( pnWeight && nShare != 1.0 )
        *pnWeight = nShare;

    return Trace( anOrigin, anDirection, FALSE, m_nStopRadius, nChannel );
}

void CLens::RayForMany( int nRays, const FLT *anScreenX, const FLT *anScreenY, FLT nAspect, const FLT *anLensU, const FLT *anLensV,
                        int nChannel, FLT *anOrigins, FLT *anDirections, FLT *anWeights, unsigned char *abMade ) const
{
    std::vector<SAim>   aoAim( (size_t)nRays );
    std::vector<int>    anTraced;       // the rays whose first try is traced together
    SRayBatch           oBatch;
    FLT                 nHalfWidth = m_nSensorWidth / 2.0;
    FLT                 nHalfHeight = nHalfWidth * m_nSqueeze / nAspect;
    auto Alone = [ & ]( int nRay )
    {
        abMade[ nRay ] = RayFor( anScreenX[ nRay ], anScreenY[ nRay ], nAspect, anLensU[ nRay ], anLensV[ nRay ],
                                 &anOrigins[ nRay * 3 ], &anDirections[ nRay * 3 ], nChannel, &anWeights[ nRay ] ) ? 1 : 0;
    };

    for ( int nRay = 0; nRay < nRays; nRay++ )
    {
        anWeights[ nRay ] = 1.0;
        abMade[ nRay ] = 0;
        if ( ! m_bPrepared || ! ( nAspect > 0.0 ) )
            continue;

        FLT anFilm[ 3 ];
        FLT anOrigin[ 3 ];
        FLT anDirection[ 3 ];

        FilmPoint( -anScreenX[ nRay ] * nHalfWidth, -anScreenY[ nRay ] * nHalfHeight, anFilm );

        int nStart = RayFromStart( anFilm, anLensU[ nRay ], anLensV[ nRay ], anOrigin, anDirection, aoAim[ (size_t)nRay ] );

        if ( nStart == AIM_BLOCKED )
            continue;
        if ( nStart == AIM_ALONE )
        {
            Alone( nRay );
            continue;
        }
        anTraced.push_back( nRay );
        oBatch.Add( anOrigin, anDirection );
    }
    if ( anTraced.empty() )
        return;
    oBatch.abPassed.assign( (size_t)oBatch.Size(), 0 );
    TraceMany( oBatch.Size(), &oBatch.anOX[ 0 ], &oBatch.anOY[ 0 ], &oBatch.anOZ[ 0 ], &oBatch.anDX[ 0 ], &oBatch.anDY[ 0 ],
               &oBatch.anDZ[ 0 ], nChannel, &oBatch.abPassed[ 0 ] );
    for ( size_t nAt = 0; nAt < anTraced.size(); nAt++ )
    {
        int         nRay = anTraced[ nAt ];
        const SAim &oAim = aoAim[ (size_t)nRay ];

        if ( ! oBatch.abPassed[ nAt ] )
        {
                // Blocked: through the pupil, the next tries one ray at a
                // time (Trace repeats the first and blocks it again);
                // beyond the rings, it stays blocked.
            if ( oAim.bPupil )
                Alone( nRay );
            continue;
        }

        FLT *anOrigin = &anOrigins[ nRay * 3 ];
        FLT *anDirection = &anDirections[ nRay * 3 ];

        anOrigin[ 0 ] = oBatch.anOX[ nAt ];
        anOrigin[ 1 ] = oBatch.anOY[ nAt ];
        anOrigin[ 2 ] = oBatch.anOZ[ nAt ];
        anDirection[ 0 ] = oBatch.anDX[ nAt ];
        anDirection[ 1 ] = oBatch.anDY[ nAt ];
        anDirection[ 2 ] = oBatch.anDZ[ nAt ];
        if ( oAim.bPupil )
            anWeights[ nRay ] = PassWeight( nChannel, oAim.nRing, oAim.nFromCenter, oAim.nRow, oAim.nColumn, oAim.nAcrossX, oAim.nAcrossY,
                                            oAim.nShare );
        else if ( oAim.nShare != 1.0 )
            anWeights[ nRay ] = oAim.nShare;
        ToCameraFrame( anOrigin, anDirection );
        abMade[ nRay ] = 1;
    }
}

std::string CLens::Describe( void ) const
{
    char achBuffer[ 512 ];

    snprintf( achBuffer, sizeof( achBuffer ),
              "%s: %.1f mm, f/%.2f (opens to f/%.2f), focused at %g scene units, sensor %.1f mm wide, %.2f mm behind the rear surface",
              m_strPrescription.empty() ? "lens" : m_strPrescription.c_str(), (double)m_nFocalLength, (double)GetFNumber(),
              (double)m_nWideOpen, (double)m_nFocusedAt, (double)m_nSensorWidth, (double)GetFilmDistance() );

    std::string strDescription = achBuffer;

    if ( m_bExtension )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; bellows %g mm past infinity focus", (double)m_nExtension );
        strDescription += achBuffer;
    }
    if ( m_nBellows > 1.0005 )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; bellows factor %.2f (%.1f stops)", (double)m_nBellows,
                  (double)( 2.0 * log2( (double)m_nBellows ) ) );
        strDescription += achBuffer;
    }
    if ( m_oMovements.Any() )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; movements: rise %g mm, shift %g mm, tilt %g, swing %g, back tilt %g, back swing %g",
                  (double)m_oMovements.nRise, (double)m_oMovements.nShift, (double)m_oMovements.nTilt, (double)m_oMovements.nSwing,
                  (double)m_oMovements.nBackTilt, (double)m_oMovements.nBackSwing );
        strDescription += achBuffer;
    }
    if ( m_nFilmRadius != 0.0 )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; film curved to a %g mm radius", (double)m_nFilmRadius );
        strDescription += achBuffer;
    }
    if ( m_nImageCircle > 0.0 )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; image circle %.0f mm", (double)m_nImageCircle );
        strDescription += achBuffer;
    }
    if ( ! m_strAttachment.empty() )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; behind a %s attachment", m_strAttachment.c_str() );
        strDescription += achBuffer;
    }
    if ( m_bAnamorphic )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; anamorphic, squeezing %.3fx (%.1f mm across)", (double)m_nSqueeze,
                  (double)( m_nFocalLength / m_nSqueeze ) );
        strDescription += achBuffer;
    }
    if ( m_bBladed )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; a %d-bladed iris", m_nBlades );
        strDescription += achBuffer;
    }
    if ( m_nCoating != COATING_NONE )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; %s, T/%.2f%s", CoatingName( m_nCoating ),
                  (double)( GetFNumber() / SQRT( m_nTransmission ) ), ( m_nGhosts > 0.0 ) ? ", with ghosts" : m_oFlare.bOn ? ", with flare" : "" );
        strDescription += achBuffer;
    }
    if ( IsChromatic() )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; chromatic: focal length %.3f mm red, %.3f green, %.3f blue",
                  (double)FocalLengthIn( CHANNEL_RED ), (double)FocalLengthIn( CHANNEL_GREEN ), (double)FocalLengthIn( CHANNEL_BLUE ) );
        strDescription += achBuffer;
    }
    return strDescription;
}

void CLens::ToJson( IASLib::CObjectNode &oNode ) const
{
    if ( ! m_strPrescription.empty() )
        oNode.put( "prescription", m_strPrescription );
    else
    {
        IASLib::CArrayNode *pSurfaces = oNode.putArray( "surfaces" );

        for ( size_t nIndex = 0; nIndex < m_aoPrime.size(); nIndex++ )
        {
            const SSurface         &oSurface = m_aoPrime[ nIndex ];
            IASLib::CObjectNode    *pSurface = pSurfaces->addObject();

            RayJson::PutNumber( *pSurface, "radius", oSurface.nRadius );
            RayJson::PutNumber( *pSurface, "thickness", oSurface.nThickness );
            if ( oSurface.nGlass == GLASS_NONE )
                RayJson::PutNumber( *pSurface, "ior", oSurface.nIor );
            RayJson::PutNumber( *pSurface, "aperture", oSurface.nAperture );
            if ( oSurface.bStop )
                RayJson::PutBool( *pSurface, "stop", TRUE );
            if ( oSurface.nGlass != GLASS_NONE )
                pSurface->put( "glass", GlassName( oSurface.nGlass ) );
            else if ( oSurface.nAbbe > 0.0 )
                RayJson::PutNumber( *pSurface, "abbe", oSurface.nAbbe );
            if ( oSurface.nCylinder != CYLINDER_NONE )
                pSurface->put( "cylinder", ( oSurface.nCylinder == CYLINDER_X ) ? "x" : "y" );
            if ( oSurface.nConic != 0.0 )
                RayJson::PutNumber( *pSurface, "conic", oSurface.nConic );
            if ( IsAspheric( oSurface ) )
            {
                IASLib::CArrayNode *pTerms = pSurface->putArray( "aspheric" );
                int                 nLast = 4;

                while ( nLast > 0 && oSurface.anAspheric[ nLast ] == 0.0 )
                    nLast--;
                for ( int nTerm = 0; nTerm <= nLast; nTerm++ )
                    pTerms->add( (double)oSurface.anAspheric[ nTerm ] );
            }
        }
    }
    if ( ! m_strAttachment.empty() )
    {
        oNode.put( "attachment", m_strAttachment );
        RayJson::PutNumber( oNode, "attachmentGap", m_nAttachmentGap );
    }
    if ( m_nFNumber > 0.0 )
        RayJson::PutNumber( oNode, "fNumber", m_nFNumber );
    if ( m_nFocusDistance > 0.0 )
        RayJson::PutNumber( oNode, "focusDistance", m_nFocusDistance );
    if ( m_bExtension )
        RayJson::PutNumber( oNode, "extension", m_nExtension );
    if ( m_oMovements.Any() )
    {
        IASLib::CObjectNode *pMovements = oNode.putObject( "movements" );

        if ( m_oMovements.nRise != 0.0 )
            RayJson::PutNumber( *pMovements, "rise", m_oMovements.nRise );
        if ( m_oMovements.nShift != 0.0 )
            RayJson::PutNumber( *pMovements, "shift", m_oMovements.nShift );
        if ( m_oMovements.nTilt != 0.0 )
            RayJson::PutNumber( *pMovements, "tilt", m_oMovements.nTilt );
        if ( m_oMovements.nSwing != 0.0 )
            RayJson::PutNumber( *pMovements, "swing", m_oMovements.nSwing );
        if ( m_oMovements.nBackTilt != 0.0 )
            RayJson::PutNumber( *pMovements, "backTilt", m_oMovements.nBackTilt );
        if ( m_oMovements.nBackSwing != 0.0 )
            RayJson::PutNumber( *pMovements, "backSwing", m_oMovements.nBackSwing );
    }
    if ( m_nFilmRadius != 0.0 )
        RayJson::PutNumber( oNode, "filmRadius", m_nFilmRadius );
    if ( m_oFlare.bOn )
    {
        static const SFlare     oDefault;
        IASLib::CObjectNode    *pFlare = oNode.putObject( "flare" );

        if ( ! m_oFlare.bGhosts )
            RayJson::PutBool( *pFlare, "ghosts", FALSE );
        if ( m_oFlare.nGrid != oDefault.nGrid )
            pFlare->put( "grid", m_oFlare.nGrid );
        if ( m_oFlare.nWavelengths != oDefault.nWavelengths )
            pFlare->put( "wavelengths", m_oFlare.nWavelengths );
        if ( m_oFlare.nStray != oDefault.nStray )
            pFlare->put( "veil", m_oFlare.nStray );
        if ( m_oFlare.nBarrel != oDefault.nBarrel )
            RayJson::PutNumber( *pFlare, "barrel", m_oFlare.nBarrel );
        if ( m_oFlare.nSheen != oDefault.nSheen )
            RayJson::PutNumber( *pFlare, "gloss", m_oFlare.nSheen );
        if ( m_oFlare.nSamples != oDefault.nSamples )
            pFlare->put( "samples", m_oFlare.nSamples );
    }
    if ( m_nCoating != COATING_NONE )
        oNode.put( "coating", CoatingName( m_nCoating ) );
    if ( m_nGhosts > 0.0 )
        RayJson::PutNumber( oNode, "ghosts", m_nGhosts );
    if ( m_nBlades > 0 )
    {
        oNode.put( "blades", m_nBlades );
        if ( m_nBladeRounding != 0.0 )
            RayJson::PutNumber( oNode, "bladeRounding", m_nBladeRounding );
        if ( m_nBladeRotation != 0.0 )
            RayJson::PutNumber( oNode, "bladeRotation", m_nBladeRotation );
    }
    RayJson::PutNumber( oNode, "sensorWidth", m_nSensorWidth );
    RayJson::PutNumber( oNode, "millimetersPerUnit", m_nMillimetersPerUnit );
    oNode.put( "seed", m_nSeed );
    if ( ! m_bChromatic )
        RayJson::PutBool( oNode, "chromatic", FALSE );
    if ( m_pTables )
    {
            // The exit pupil tables, exactly, with the fingerprint of the
            // setup they are for, so tasks and later loads needn't work them
            // out again.
        IASLib::CObjectNode *pTables = oNode.putObject( "exitPupil" );

        pTables->put( "key", m_strTablesKey );
        RayJson::PutBinary( *pTables, "data", TablesToBytes( m_pTables->aoRings, m_pTables->anPass ) );
    }
}

BOOL CLens::FromJson( const IASLib::CJsonNode &oNode, BOOL bHasLens )
{
    static const char *const astrFields[] = { "prescription", "surfaces", "fNumber", "focusDistance", "sensorWidth",
                                              "millimetersPerUnit", "seed", "chromatic", "exitPupil", "blades", "bladeRounding",
                                              "bladeRotation", "coating", "ghosts", "attachment", "attachmentGap", "movements",
                                              "extension", "filmRadius", "flare", NULL };
    static const char *const astrSurface[] = { "radius", "thickness", "ior", "aperture", "stop", "abbe", "glass", "conic", "aspheric",
                                               "cylinder", NULL };
    std::string             strPrescription;

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetString( oNode, "prescription", strPrescription, FALSE ) ||
         ! RayJson::GetNumber( oNode, "fNumber", m_nFNumber, FALSE ) ||
         ! RayJson::GetNumber( oNode, "focusDistance", m_nFocusDistance, FALSE ) ||
         ! RayJson::GetNumber( oNode, "sensorWidth", m_nSensorWidth, FALSE ) ||
         ! RayJson::GetNumber( oNode, "millimetersPerUnit", m_nMillimetersPerUnit, FALSE ) ||
         ! RayJson::GetInt( oNode, "seed", m_nSeed, 0, 2147483647, FALSE ) ||
         ! RayJson::GetBool( oNode, "chromatic", m_bChromatic, FALSE ) ||
         ! RayJson::GetInt( oNode, "blades", m_nBlades, 0, 64, FALSE ) ||
         ! RayJson::GetNumber( oNode, "bladeRounding", m_nBladeRounding, FALSE ) ||
         ! RayJson::GetNumber( oNode, "bladeRotation", m_nBladeRotation, FALSE ) ||
         ! RayJson::GetNumber( oNode, "ghosts", m_nGhosts, FALSE ) )
        return FALSE;

    std::string strCoating;

    if ( oNode.get( "coating" ) )
    {
        RayJson::CWhere oCoating( "coating" );

        if ( ! RayJson::GetString( oNode, "coating", strCoating, TRUE ) )
            return FALSE;
        m_nCoating = -1;
        for ( int nCoating = COATING_NONE; nCoating <= COATING_MULTI; nCoating++ )
        {
            if ( strCoating == CoatingName( nCoating ) )
                m_nCoating = nCoating;
        }
        if ( m_nCoating < 0 )
            return RayJson::Fail( "unknown coating \"" + strCoating + "\" (none, uncoated, single or multi)" );
    }
    if ( m_nGhosts < 0.0 || m_nGhosts > 0.5 )
        return RayJson::Fail( "ghosts (the share of rays traced as ghosts) must be from 0 to 0.5" );
    if ( m_nGhosts > 0.0 && m_nCoating == COATING_NONE )
        return RayJson::Fail( "ghosts need a coating (uncoated, single or multi): with none nothing reflects" );
    if ( oNode.get( "flare" ) )
    {
        static const char *const astrFlare[] = { "ghosts", "grid", "wavelengths", "veil", "barrel", "gloss", "samples", NULL };
        const IASLib::CJsonNode *pFlare = oNode.get( "flare" );
        RayJson::CWhere          oWhere( "flare" );
        SFlare                   oFlare;

        if ( ! pFlare->isObject() )
            return RayJson::Fail( "flare must be an object (empty for the defaults)" );
        if ( ! RayJson::OnlyFields( *pFlare, astrFlare ) ||
             ! RayJson::GetBool( *pFlare, "ghosts", oFlare.bGhosts, FALSE ) ||
             ! RayJson::GetInt( *pFlare, "grid", oFlare.nGrid, 0, 4096, FALSE ) ||
             ! RayJson::GetInt( *pFlare, "wavelengths", oFlare.nWavelengths, 1, 64, FALSE ) ||
             ! RayJson::GetInt( *pFlare, "veil", oFlare.nStray, 0, 2000000000, FALSE ) ||
             ! RayJson::GetNumber( *pFlare, "barrel", oFlare.nBarrel, FALSE ) ||
             ! RayJson::GetNumber( *pFlare, "gloss", oFlare.nSheen, FALSE ) ||
             ! RayJson::GetInt( *pFlare, "samples", oFlare.nSamples, 1, 256, FALSE ) )
            return FALSE;
        if ( oFlare.nBarrel < 0.0 || oFlare.nBarrel > 1.0 )
            return RayJson::Fail( "barrel (the black inside the barrel's reflectance) must be from 0 to 1" );
        if ( oFlare.nSheen < 0.0 || oFlare.nSheen > 1.0 )
            return RayJson::Fail( "gloss must be from 0 (matte) to 1 (smooth paint)" );
        oFlare.bOn = TRUE;
        m_oFlare = oFlare;
    }
    if ( m_oFlare.bOn && m_nGhosts > 0.0 )
        return RayJson::Fail( "a lens takes ghosts (ghost rays from the camera) or flare (traced from the lights), not both" );
    if ( m_nBlades == 1 || m_nBlades == 2 )
        return RayJson::Fail( "blades must be 0 (a round opening) or from 3 to 64" );
    if ( m_nBladeRounding < 0.0 || m_nBladeRounding > 1.0 )
        return RayJson::Fail( "bladeRounding must be from 0 (straight blades) to 1 (round)" );

    std::string strAttachment;
    FLT         nGap = 10.0;

    if ( ! RayJson::GetString( oNode, "attachment", strAttachment, FALSE ) ||
         ! RayJson::GetNumber( oNode, "attachmentGap", nGap, FALSE ) )
        return FALSE;
    if ( ! strAttachment.empty() )
    {
        int                 nCount;
        const SAttachment  *aoAttachments = GetAttachments( nCount );
        BOOL                bKnown = FALSE;
        std::string         strNames;

        for ( int nIndex = 0; nIndex < nCount; nIndex++ )
        {
            bKnown = bKnown || ( strAttachment == aoAttachments[ nIndex ].strName );
            strNames += std::string( nIndex ? ", " : "" ) + aoAttachments[ nIndex ].strName;
        }
        if ( ! bKnown )
            return RayJson::Fail( "unknown attachment \"" + strAttachment + "\" (there are " + strNames + ")" );
    }
    if ( oNode.get( "attachmentGap" ) != NULL && strAttachment.empty() )
        return RayJson::Fail( "attachmentGap needs an attachment" );
    if ( nGap < 0.0 )
        return RayJson::Fail( "attachmentGap can't be negative" );
    m_strAttachment = strAttachment;
    m_nAttachmentGap = nGap;

    const IASLib::CJsonNode *pTables = oNode.get( "exitPupil" );

    m_pLoadedTables.reset();
    m_strLoadedKey.clear();
    if ( pTables )
    {
        static const char *const astrTables[] = { "key", "data", NULL };
        RayJson::CWhere          oWhere( "exitPupil" );
        std::string              strKey;
        const IASLib::CJsonNode *pData = pTables->isObject() ? pTables->get( "data" ) : NULL;
        std::vector<unsigned char> anData;
        std::shared_ptr<STables> pLoaded = std::make_shared<STables>();

        if ( ! RayJson::OnlyFields( *pTables, astrTables ) || ! RayJson::GetString( *pTables, "key", strKey, TRUE ) )
            return FALSE;
        if ( pData == NULL || ! RayJson::BinaryValue( *pData, anData ) || ! BytesToTables( anData, pLoaded->aoRings, pLoaded->anPass ) )
            return RayJson::Fail( "data must be the exit pupil tables, in base64" );
        m_pLoadedTables = pLoaded;
        m_strLoadedKey = strKey;
    }

    if ( m_nFNumber < 0.0 )
        return RayJson::Fail( "fNumber must be positive" );
    if ( m_nFocusDistance < 0.0 )
        return RayJson::Fail( "focusDistance must be positive" );
    if ( ! ( m_nSensorWidth > 0.0 ) )
        return RayJson::Fail( "sensorWidth must be positive" );
    if ( ! ( m_nMillimetersPerUnit > 0.0 ) )
        return RayJson::Fail( "millimetersPerUnit must be positive" );

        // Movements, bellows extension and curved film.
    {
        const IASLib::CJsonNode *pMovements = oNode.get( "movements" );

        m_oMovements = SMovements();
        if ( pMovements )
        {
            static const char *const astrMovements[] = { "rise", "shift", "tilt", "swing", "backTilt", "backSwing", NULL };
            RayJson::CWhere oWhere( "movements" );

            if ( ! pMovements->isObject() )
                return RayJson::Fail( "must be an object of rise, shift, tilt, swing, backTilt and backSwing" );
            if ( ! RayJson::OnlyFields( *pMovements, astrMovements ) ||
                 ! RayJson::GetNumber( *pMovements, "rise", m_oMovements.nRise, FALSE ) ||
                 ! RayJson::GetNumber( *pMovements, "shift", m_oMovements.nShift, FALSE ) ||
                 ! RayJson::GetNumber( *pMovements, "tilt", m_oMovements.nTilt, FALSE ) ||
                 ! RayJson::GetNumber( *pMovements, "swing", m_oMovements.nSwing, FALSE ) ||
                 ! RayJson::GetNumber( *pMovements, "backTilt", m_oMovements.nBackTilt, FALSE ) ||
                 ! RayJson::GetNumber( *pMovements, "backSwing", m_oMovements.nBackSwing, FALSE ) )
                return FALSE;

            const FLT anAngles[] = { m_oMovements.nTilt, m_oMovements.nSwing, m_oMovements.nBackTilt, m_oMovements.nBackSwing };

            for ( FLT nAngle : anAngles )
            {
                if ( ! ( ABS( nAngle ) <= 45.0 ) )
                    return RayJson::Fail( "tilts and swings must be from -45 to 45 degrees" );
            }
            if ( ! isfinite( (double)m_oMovements.nRise ) || ! isfinite( (double)m_oMovements.nShift ) )
                return RayJson::Fail( "rise and shift must be numbers of mm" );
        }
        m_bExtension = ( oNode.get( "extension" ) != NULL ) ? TRUE : FALSE;
        m_nExtension = 0.0;
        m_nFilmRadius = 0.0;
        if ( ! RayJson::GetNumber( oNode, "extension", m_nExtension, FALSE ) ||
             ! RayJson::GetNumber( oNode, "filmRadius", m_nFilmRadius, FALSE ) )
            return FALSE;
        if ( m_bExtension && m_nFocusDistance > 0.0 )
            return RayJson::Fail( "give a lens either a focusDistance or a bellows extension, not both" );
        if ( m_bExtension && ! ( m_nExtension >= 0.0 ) )
            return RayJson::Fail( "extension (mm of bellows past infinity focus) can't be negative" );
        if ( ! isfinite( (double)m_nFilmRadius ) )
            return RayJson::Fail( "filmRadius must be a number of mm (0: flat)" );
    }

    const IASLib::CJsonNode *pSurfaces = oNode.get( "surfaces" );

    if ( bHasLens && pSurfaces == NULL && strPrescription.empty() && ! m_aoPrime.empty() )
    {
        Combine();
        return TRUE;
    }
    if ( ( pSurfaces != NULL ) == ! strPrescription.empty() )
        return RayJson::Fail( "a lens needs a \"prescription\" (a built-in lens's name) or its \"surfaces\", but not both" );

    if ( ! strPrescription.empty() )
    {
        if ( ! SetPrescription( strPrescription.c_str() ) )
            return RayJson::Fail( "unknown lens prescription \"" + strPrescription + "\"" );
        return TRUE;
    }

    RayJson::CWhere         oWhere( "surfaces" );
    std::vector<SSurface>   aoSurfaces;
    int                     nStops = 0;

    if ( ! pSurfaces->isArray() || pSurfaces->size() == 0 )
        return RayJson::Fail( "must be an array of surfaces, front to back" );
    for ( int nIndex = 0; nIndex < pSurfaces->size(); nIndex++ )
    {
        RayJson::CWhere             oElement( "", nIndex );
        const IASLib::CJsonNode    &oSurfaceNode = *pSurfaces->get( nIndex );
        SSurface                    oSurface = { 0.0, 0.0, 1.0, 0.0, FALSE, 0.0, GLASS_NONE, 0.0, { 0, 0, 0, 0, 0 }, CYLINDER_NONE };
        std::string                 strGlass;
        std::string                 strCylinder;

        if ( ! RayJson::OnlyFields( oSurfaceNode, astrSurface ) ||
             ! RayJson::GetNumber( oSurfaceNode, "radius", oSurface.nRadius, TRUE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "thickness", oSurface.nThickness, TRUE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "ior", oSurface.nIor, FALSE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "aperture", oSurface.nAperture, TRUE ) ||
             ! RayJson::GetBool( oSurfaceNode, "stop", oSurface.bStop, FALSE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "abbe", oSurface.nAbbe, FALSE ) ||
             ! RayJson::GetString( oSurfaceNode, "glass", strGlass, FALSE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "conic", oSurface.nConic, FALSE ) ||
             ! RayJson::GetString( oSurfaceNode, "cylinder", strCylinder, FALSE ) )
            return FALSE;
        if ( oSurfaceNode.get( "cylinder" ) != NULL )
        {
            RayJson::CWhere oCylinder( "cylinder" );

            if ( strCylinder == "x" )
                oSurface.nCylinder = CYLINDER_X;
            else if ( strCylinder == "y" )
                oSurface.nCylinder = CYLINDER_Y;
            else
                return RayJson::Fail( "must be \"x\" (curved across x, straight along y) or \"y\"" );
        }

        const IASLib::CJsonNode *pTerms = oSurfaceNode.get( "aspheric" );

        if ( pTerms )
        {
            RayJson::CWhere oTerms( "aspheric" );

            if ( ! pTerms->isArray() || pTerms->size() < 1 || pTerms->size() > 5 )
                return RayJson::Fail( "must be 1 to 5 numbers: A4, A6, A8, A10 and A12" );
            for ( int nTerm = 0; nTerm < pTerms->size(); nTerm++ )
            {
                const IASLib::CJsonNode *pTerm = pTerms->get( nTerm );

                if ( ! pTerm || ! pTerm->isNumber() )
                    return RayJson::Fail( "must be numbers" );
                oSurface.anAspheric[ nTerm ] = (FLT)pTerm->doubleValue();
            }
        }
        if ( oSurfaceNode.get( "glass" ) != NULL )
        {
            RayJson::CWhere oGlass( "glass" );

            if ( oSurfaceNode.get( "ior" ) != NULL || oSurfaceNode.get( "abbe" ) != NULL )
                return RayJson::Fail( "a surface gives a glass by name or its ior and abbe, not both" );
            oSurface.nGlass = GlassByName( strGlass );
            if ( oSurface.nGlass == GLASS_NONE )
                return RayJson::Fail( "unknown glass \"" + strGlass + "\" (fused-silica, calcium-fluoride or a Schott glass such as n-bk7; see scenes/README.md)" );
            oSurface.nIor = SellmeierIndex( oSurface.nGlass, WAVELENGTH_D );
        }
        if ( oSurface.nAbbe < 0.0 )
            return RayJson::Fail( "abbe can't be negative" );
        if ( oSurface.nThickness < 0.0 )
            return RayJson::Fail( "thickness can't be negative" );
        if ( ! ( oSurface.nIor >= 1.0 ) )
            return RayJson::Fail( "ior must be at least 1" );
        if ( ! ( oSurface.nAperture > 0.0 ) )
            return RayJson::Fail( "aperture (the surface's radius in mm) must be positive" );
        if ( oSurface.bStop && oSurface.nRadius != 0.0 )
            return RayJson::Fail( "the aperture stop must be flat (radius 0)" );
        if ( oSurface.bStop && IsAspheric( oSurface ) )
            return RayJson::Fail( "the aperture stop can't be aspheric" );
        if ( oSurface.nCylinder != CYLINDER_NONE && ( oSurface.bStop || oSurface.nRadius == 0.0 || IsAspheric( oSurface ) ) )
            return RayJson::Fail( "a cylinder must be curved (a radius), and can't be the stop or aspheric" );
        if ( oSurface.nRadius != 0.0 && ! IsAspheric( oSurface ) && ABS( oSurface.nRadius ) < oSurface.nAperture )
            return RayJson::Fail( "the surface is wider than its sphere (|radius| must be at least the aperture)" );
        if ( oSurface.bStop && ++nStops > 1 )
            return RayJson::Fail( "a lens has only one aperture stop" );
        aoSurfaces.push_back( oSurface );
    }
    SetSurfaces( aoSurfaces );
    return TRUE;
}
