#include "Globals.h"

#include "Lens.h"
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

    // Rays across the rear element, each way, to measure the exposure.
#define EXPOSURE_GRID       128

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
        {   121.8712,  11.0229, 1.51750,  23.698, FALSE, 60.50, CLens::GLASS_NONE },
        {   -54.7011,   3.4644, 1.57600,  22.319, FALSE, 41.00, CLens::GLASS_NONE },
        { -1622.2606,  17.8010, 1.00000,  20.714, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  40.7901, 1.00000,  18.727, TRUE ,  0.00, CLens::GLASS_NONE },
        {   139.2370,   3.4644, 1.57600,  17.976, FALSE, 41.00, CLens::GLASS_NONE },
        {    61.7415,  11.0454, 1.00000,  19.027, FALSE,  0.00, CLens::GLASS_NONE },
        {    80.1014,   8.6609, 1.51750,  26.942, FALSE, 60.50, CLens::GLASS_NONE },
        {  -176.3308,   0.0000, 1.00000,  27.423, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Chevalier landscape lens, 380 mm f/15 (1839): the Giroux daguerreotype camera's achromat (reconstruction).
    const CLens::SSurface s_aoChevalierLandscape[] =
    {
        {     0.0000,  79.9334, 1.00000,  12.667, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -760.5087,   6.8632, 1.57600,  37.568, FALSE, 41.00, CLens::GLASS_NONE },
        {   197.4503,  13.7264, 1.51750,  40.472, FALSE, 60.50, CLens::GLASS_NONE },
        {  -142.1900,   0.0000, 1.00000,  41.544, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Speed Panchro 50 mm f/2 (US 1,955,591 example, Lee): 6 elements, 4 groups (patent example).
    const CLens::SSurface s_aoSpeedPanchro50mm[] =
    {
        {    38.3224,   4.0023, 1.61000,  15.040, FALSE, 53.30, CLens::GLASS_NONE },
        {   197.5152,   0.2501, 1.00000,  14.448, FALSE,  0.00, CLens::GLASS_NONE },
        {    20.0617,   7.5044, 1.61500,  12.348, FALSE, 56.10, CLens::GLASS_NONE },
        {    51.7802,   2.2013, 1.61340,  10.425, FALSE, 36.90, CLens::GLASS_NONE },
        {    12.8575,   5.5032, 1.00000,   8.781, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   5.5032, 1.00000,   8.187, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -15.5090,   2.2513, 1.64690,   8.176, FALSE, 33.70, CLens::GLASS_NONE },
        {    25.0146,   7.8546, 1.64370,   9.712, FALSE, 48.30, CLens::GLASS_NONE },
        {   -20.7621,   0.2501, 1.00000,  11.182, FALSE,  0.00, CLens::GLASS_NONE },
        {    70.0409,   4.0524, 1.62340,  12.925, FALSE, 56.30, CLens::GLASS_NONE },
        {   -50.5295,   0.0000, 1.00000,  13.129, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Sonnar 50 mm f/1.5 (US 1,975,678, Bertele, 1932): 7 elements, 3 groups (patent example).
    const CLens::SSurface s_aoSonnar50mmF15[] =
    {
        {    33.5190,   5.4146, 1.63750,  17.333, FALSE, 56.10, CLens::GLASS_NONE },
        {   214.9185,   0.2578, 1.00000,  16.984, FALSE,  0.00, CLens::GLASS_NONE },
        {    19.2141,   6.0334, 1.67270,  15.001, FALSE, 47.30, CLens::GLASS_NONE },
        {    53.8057,   3.9191, 1.46750,  14.242, FALSE, 65.70, CLens::GLASS_NONE },
        {  -127.3721,   0.9798, 1.68900,  13.246, FALSE, 31.00, CLens::GLASS_NONE },
        {    11.4171,   5.3630, 1.00000,   9.787, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   1.8049, 1.00000,   9.389, TRUE ,  0.00, CLens::GLASS_NONE },
        {   981.8479,   1.7533, 1.54810,   9.701, FALSE, 45.90, CLens::GLASS_NONE },
        {    30.8632,  11.5512, 1.65780,   9.615, FALSE, 51.20, CLens::GLASS_NONE },
        {   -11.3758,   4.3317, 1.54880,  10.322, FALSE, 63.00, CLens::GLASS_NONE },
        {   -45.9261,   0.0000, 1.00000,  12.885, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Helios 40 85 mm f/1.5: the Biotar f/1.4 of US 1,786,916 Ex. 2 (Merte) at 85 mm and f/1.5 (patent example).
    const CLens::SSurface s_aoHelios4085mm[] =
    {
        {    71.1215,   9.1454, 1.64238,  29.857, FALSE, 48.00, CLens::GLASS_NONE },
        {   273.0862,   1.4037, 1.00000,  29.075, FALSE,  0.00, CLens::GLASS_NONE },
        {    38.1130,  13.2289, 1.62306,  26.840, FALSE, 56.90, CLens::GLASS_NONE },
        {  -978.3464,   4.2962, 1.57566,  25.569, FALSE, 41.20, CLens::GLASS_NONE },
        {    24.0758,   8.0395, 1.00000,  19.115, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   8.0395, 1.00000,  18.552, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -32.7533,   4.2962, 1.67270,  18.801, FALSE, 32.20, CLens::GLASS_NONE },
        {    42.9622,  18.0526, 1.64238,  21.508, FALSE, 48.00, CLens::GLASS_NONE },
        {   -45.2592,   0.8252, 1.00000,  22.857, FALSE,  0.00, CLens::GLASS_NONE },
        {    90.1780,  11.8252, 1.64238,  23.890, FALSE, 48.00, CLens::GLASS_NONE },
        {  -102.0883,   0.0000, 1.00000,  24.330, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Helios 44-2 58 mm f/2 (the Biotar 58/2): Merte's Biotar reoptimized for f/2 on 35 mm (reconstruction).
    const CLens::SSurface s_aoHelios44258mm[] =
    {
        {    40.8910,   5.4363, 1.64238,  20.838, FALSE, 48.00, CLens::GLASS_NONE },
        {   105.9543,   0.0253, 1.00000,  19.963, FALSE,  0.00, CLens::GLASS_NONE },
        {    22.6474,   7.8638, 1.62306,  16.645, FALSE, 56.90, CLens::GLASS_NONE },
        {  -205.2037,   2.5538, 1.57566,  16.177, FALSE, 41.20, CLens::GLASS_NONE },
        {    14.6186,  10.2911, 1.00000,  10.310, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   5.2215, 1.00000,   9.154, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -19.2230,   2.5538, 1.67270,   9.152, FALSE, 32.20, CLens::GLASS_NONE },
        {    28.5389,  10.7311, 1.64238,  11.292, FALSE, 48.00, CLens::GLASS_NONE },
        {   -26.6540,   0.0253, 1.00000,  14.044, FALSE,  0.00, CLens::GLASS_NONE },
        {    63.5616,   7.0293, 1.64238,  17.222, FALSE, 48.00, CLens::GLASS_NONE },
        {   -62.4964,   0.0000, 1.00000,  17.631, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Bausch & Lomb Super Baltar 50 mm f/2.3: a double Gauss, 6 elements, 4 groups (reconstruction).
    const CLens::SSurface s_aoSuperBaltar50mm[] =
    {
        {    26.5648,   3.4556, 1.67000,  11.665, FALSE, 47.10, CLens::GLASS_NONE },
        {    58.5731,   4.5806, 1.00000,  10.981, FALSE,  0.00, CLens::GLASS_NONE },
        {    17.0693,   3.6991, 1.67000,   9.829, FALSE, 47.10, CLens::GLASS_NONE },
        {    84.3658,   3.0098, 1.69900,   9.342, FALSE, 30.10, CLens::GLASS_NONE },
        {    11.8826,   2.8069, 1.00000,   7.539, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  11.0663, 1.00000,   7.187, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -12.6092,   1.0845, 1.60300,   7.883, FALSE, 38.00, CLens::GLASS_NONE },
        {    55.5709,   5.5739, 1.65800,  10.221, FALSE, 57.30, CLens::GLASS_NONE },
        {   -19.1618,   0.0230, 1.00000,  10.971, FALSE,  0.00, CLens::GLASS_NONE },
        {   124.8891,   2.9593, 1.71700,  12.395, FALSE, 48.00, CLens::GLASS_NONE },
        {   -36.8738,   0.0000, 1.00000,  12.458, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Nikkor-P 105 mm f/2.5 (Wakimoto, 1954): a Sonnar, 5 elements, 3 groups (reconstruction).
    const CLens::SSurface s_aoNikkorP105mm[] =
    {
        {    87.4127,  14.8244, 1.62040,  24.564, FALSE, 60.30, CLens::GLASS_NONE },
        {   377.8638,   0.0566, 1.00000,  21.638, FALSE,  0.00, CLens::GLASS_NONE },
        {    45.7373,  16.9422, 1.69100,  20.225, FALSE, 54.70, CLens::GLASS_NONE },
        {    79.5992,  10.5889, 1.62040,  16.036, FALSE, 60.30, CLens::GLASS_NONE },
        {   -35.4276,   5.2944, 1.64770,  14.397, FALSE, 33.80, CLens::GLASS_NONE },
        {    27.9137,   2.9099, 1.00000,  11.775, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  20.9938, 1.00000,  11.275, TRUE ,  0.00, CLens::GLASS_NONE },
        {    80.8327,  12.7066, 1.69100,  14.676, FALSE, 54.70, CLens::GLASS_NONE },
        {  -975.9636,   0.0000, 1.00000,  15.962, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Nikkor 105 mm f/2.5 (Shimizu, 1971): a Xenotar type, 5 elements, 4 groups (reconstruction).
    const CLens::SSurface s_aoNikkor105mm[] =
    {
        {    60.9252,  10.1780, 1.69100,  21.734, FALSE, 54.70, CLens::GLASS_NONE },
        {   118.1423,   3.1221, 1.00000,  20.499, FALSE,  0.00, CLens::GLASS_NONE },
        {    37.8456,  13.0860, 1.69100,  19.609, FALSE, 54.70, CLens::GLASS_NONE },
        {   134.1674,   3.6350, 1.64770,  16.787, FALSE, 33.80, CLens::GLASS_NONE },
        {    25.4812,   7.8809, 1.00000,  14.588, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  24.7780, 1.00000,  13.683, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -25.9766,   3.6350, 1.64770,  14.263, FALSE, 33.80, CLens::GLASS_NONE },
        {  -386.1392,  10.1780, 1.69100,  17.220, FALSE, 54.70, CLens::GLASS_NONE },
        {   -36.9955,   2.7473, 1.00000,  19.394, FALSE,  0.00, CLens::GLASS_NONE },
        {   150.1946,   7.2700, 1.69100,  21.914, FALSE, 54.70, CLens::GLASS_NONE },
        {   -97.1572,   0.0000, 1.00000,  22.225, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Leica Summicron 35 mm f/2 (1958, eight elements): 8 elements, 6 groups (reconstruction).
    const CLens::SSurface s_aoSummicron35mm[] =
    {
        {    63.7603,   4.3238, 1.69100,   0.100, FALSE, 54.70, CLens::GLASS_NONE },
        {   273.8336,   2.4359, 1.00000,   0.100, FALSE,  0.00, CLens::GLASS_NONE },
        {    37.8251,   5.1886, 1.69100,   0.100, FALSE, 54.70, CLens::GLASS_NONE },
        {    83.6269,   1.0010, 1.00000,   0.100, FALSE,  0.00, CLens::GLASS_NONE },
        {    27.4865,   7.7829, 1.69100,   0.100, FALSE, 54.70, CLens::GLASS_NONE },
        {    54.1848,   2.1619, 1.64770,   0.100, FALSE, 33.80, CLens::GLASS_NONE },
        {    12.6728,   7.6523, 1.00000,   0.100, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   0.9252, 1.00000,   4.879, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -12.5872,   2.1619, 1.62000,   0.100, FALSE, 36.40, CLens::GLASS_NONE },
        {  5778.4445,   7.7829, 1.69100,   0.100, FALSE, 54.70, CLens::GLASS_NONE },
        {   -20.2169,   0.0432, 1.00000,   0.100, FALSE,  0.00, CLens::GLASS_NONE },
        {  4065.7950,   4.3238, 1.69100,   0.100, FALSE, 54.70, CLens::GLASS_NONE },
        {   -39.6524,   0.0432, 1.00000,   0.100, FALSE,  0.00, CLens::GLASS_NONE },
        {    51.1806,   3.4591, 1.69100,   0.100, FALSE, 54.70, CLens::GLASS_NONE },
        {   -88.9387,   0.0000, 1.00000,   0.100, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Planar 50 mm f/0.7 (1966): the Barry Lyndon lens, its rear element 4 mm from the film (reconstruction).
    const CLens::SSurface s_aoPlanar50mmF07[] =
    {
        {    85.0016,  11.1556, 1.64238,  36.504, FALSE, 48.00, CLens::GLASS_NONE },
        {   563.9923,   0.0519, 1.00000,  34.939, FALSE,  0.00, CLens::GLASS_NONE },
        {    49.4678,  16.1367, 1.62306,  30.059, FALSE, 56.90, CLens::GLASS_NONE },
        {  -107.9343,   5.2405, 1.57566,  27.998, FALSE, 41.20, CLens::GLASS_NONE },
        {    29.0512,  11.5854, 1.00000,  18.057, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  15.5174, 1.00000,  23.101, TRUE ,  0.00, CLens::GLASS_NONE },
        {   -37.2262,   5.2405, 1.67270,   6.909, FALSE, 32.20, CLens::GLASS_NONE },
        {    32.3245,  22.0206, 1.64238,   9.333, FALSE, 48.00, CLens::GLASS_NONE },
        {   -61.6152,   0.0519, 1.00000,  16.022, FALSE,  0.00, CLens::GLASS_NONE },
        {    60.7980,  14.4244, 1.64238,  17.909, FALSE, 48.00, CLens::GLASS_NONE },
        {  -310.5600,  25.8713, 1.00000,  19.091, FALSE,  0.00, CLens::GLASS_NONE },
        {    32.0499,  14.5282, 1.74400,  23.860, FALSE, 44.90, CLens::GLASS_NONE },
        {   216.8893,   0.0519, 1.00000,  21.857, FALSE,  0.00, CLens::GLASS_NONE },
        {    30.2701,  12.4527, 1.74400,  18.930, FALSE, 44.90, CLens::GLASS_NONE },
        {    19.2537,   0.0000, 1.00000,  12.816, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Series XV triple convertible, both cells: 312 mm f/6.8 on 8 x 10 (reconstruction).
    const CLens::SSurface s_aoCookeXv312mm[] =
    {
        {   156.1958,  13.6428, 1.61100,  41.436, FALSE, 58.80, CLens::GLASS_NONE },
        {   371.8122,   6.8212, 1.57600,  37.136, FALSE, 41.00, CLens::GLASS_NONE },
        {    81.9470,  18.1902, 1.61100,  32.269, FALSE, 58.80, CLens::GLASS_NONE },
        {   200.4196,  22.7379, 1.00000,  26.380, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  22.7379, 1.00000,  19.938, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -161.2327,  18.1902, 1.61100,  25.178, FALSE, 58.80, CLens::GLASS_NONE },
        {   -86.5581,   6.8212, 1.57600,  31.279, FALSE, 41.00, CLens::GLASS_NONE },
        {  1765.6772,  13.6428, 1.61100,  36.582, FALSE, 58.80, CLens::GLASS_NONE },
        {  -117.4748,   0.0000, 1.00000,  39.405, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Series XV, front cell alone (the stop behind it), f/12.5 (reconstruction).
    const CLens::SSurface s_aoCookeXvFront[] =
    {
        {   156.1958,  13.6428, 1.61100,  36.435, FALSE, 58.80, CLens::GLASS_NONE },
        {   371.8122,   6.8212, 1.57600,  32.902, FALSE, 41.00, CLens::GLASS_NONE },
        {    81.9470,  18.1902, 1.61100,  29.442, FALSE, 58.80, CLens::GLASS_NONE },
        {   200.4196,  22.7379, 1.00000,  25.272, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   0.0000, 1.00000,  23.569, TRUE ,  0.00, CLens::GLASS_NONE },
    };

        // Cooke Series XV, rear cell alone (the stop in front of it), f/12.5 (reconstruction).
    const CLens::SSurface s_aoCookeXvRear[] =
    {
        {     0.0000,  22.7379, 1.00000,  17.392, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -161.2327,  18.1902, 1.61100,  18.980, FALSE, 58.80, CLens::GLASS_NONE },
        {   -86.5581,   6.8212, 1.57600,  23.409, FALSE, 41.00, CLens::GLASS_NONE },
        {  1765.6772,  13.6428, 1.61100,  26.141, FALSE, 58.80, CLens::GLASS_NONE },
        {  -117.4748,   0.0000, 1.00000,  28.829, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Goerz Artar 300 mm f/9: an apochromatic dialyte, 4 air-spaced elements (modern glass) (reconstruction).
    const CLens::SSurface s_aoGoerzArtar300mm[] =
    {
        {    93.2173,   7.8171, 1.48656,  34.167, FALSE,  0.00,  9 /* n-fk51a */ },
        { -1606.3404,  29.7702, 1.00000,  33.567, FALSE,  0.00, CLens::GLASS_NONE },
        {  -119.3285,   3.1269, 1.61336,  14.038, FALSE,  0.00, 13 /* n-kzfs4 */ },
        {   108.4919,   4.8801, 1.00000,  13.971, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,   0.0816, 1.00000,  13.689, TRUE ,  0.00, CLens::GLASS_NONE },
        {    43.5901,   3.1269, 1.61336,  14.332, FALSE,  0.00, 13 /* n-kzfs4 */ },
        {    42.3313,  18.9489, 1.00000,  14.037, FALSE,  0.00, CLens::GLASS_NONE },
        {   199.8132,   7.8171, 1.48656,  22.832, FALSE,  0.00,  9 /* n-fk51a */ },
        {   -94.0147,   0.0000, 1.00000,  24.127, FALSE,  0.00, CLens::GLASS_NONE },
    };

        // Zeiss Protar 200 mm f/7.2 (Rudolph, 1890): the first anastigmat, 4 elements, 2 groups (reconstruction).
    const CLens::SSurface s_aoZeissProtar200mm[] =
    {
        {    90.6514,   8.9978, 1.51600,  28.434, FALSE, 60.00, CLens::GLASS_NONE },
        {  -107.1728,   5.3986, 1.54800,  27.832, FALSE, 45.80, CLens::GLASS_NONE },
        {   135.8011,  25.8310, 1.00000,  23.049, FALSE,  0.00, CLens::GLASS_NONE },
        {     0.0000,  20.8960, 1.00000,  12.591, TRUE ,  0.00, CLens::GLASS_NONE },
        {  -202.3143,   5.3986, 1.54800,  20.044, FALSE, 45.80, CLens::GLASS_NONE },
        {   239.5617,  13.4966, 1.61100,  23.016, FALSE, 58.80, CLens::GLASS_NONE },
        {   -96.8924,   0.0000, 1.00000,  26.450, FALSE,  0.00, CLens::GLASS_NONE },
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
        // END HISTORIC ENTRIES
    };

        // Another point in the unit square for a ray's nTry-th cast, from
        // its first point: a hash of the two, so it is the same on every run
        // and in every task.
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

CLens::CLens( void ) :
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
    m_nFocalLength( 0.0 ),
    m_nWideOpen( 0.0 ),
    m_nStopRadius( 0.0 ),
    m_nSensorZ( 0.0 ),
    m_nFocusedAt( 0.0 ),
    m_nExposure( 1.0 ),
    m_bPrepared( FALSE ),
    m_nPupilReach( 0.0 )
{
}

BOOL CLens::SetPrescription( const char *strName )
{
    int                     nCount;
    const SPrescription    *aoPrescriptions = GetPrescriptions( nCount );

    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( strcmp( aoPrescriptions[ nIndex ].strName, strName ) == 0 )
        {
            m_aoSurfaces.assign( aoPrescriptions[ nIndex ].aoSurfaces,
                                 aoPrescriptions[ nIndex ].aoSurfaces + aoPrescriptions[ nIndex ].nSurfaces );
            m_strPrescription = strName;
            m_bPrepared = FALSE;
                // A Sellmeier glass's d-line index, exactly as traced.
            for ( size_t nSurface = 0; nSurface < m_aoSurfaces.size(); nSurface++ )
            {
                if ( m_aoSurfaces[ nSurface ].nGlass != GLASS_NONE )
                    m_aoSurfaces[ nSurface ].nIor = SellmeierIndex( m_aoSurfaces[ nSurface ].nGlass, WAVELENGTH_D );
            }
            for ( int nChannel = 0; nChannel < 4; nChannel++ )
                m_anIorTable[ nChannel ].clear();
            return TRUE;
        }
    }
    return FALSE;
}

void CLens::SetSurfaces( const std::vector<SSurface> &aoSurfaces )
{
    m_aoSurfaces = aoSurfaces;
    m_strPrescription.clear();
    m_bPrepared = FALSE;
    for ( int nChannel = 0; nChannel < 4; nChannel++ )
        m_anIorTable[ nChannel ].clear();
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

BOOL CLens::Trace( FLT anOrigin[ 3 ], FLT anDirection[ 3 ], BOOL bForward, FLT nStopRadius, int nChannel,
                   std::vector<FLT> *panPath ) const
{
    int nCount = (int)m_aoSurfaces.size();

    for ( int nStep = 0; nStep < nCount; nStep++ )
    {
        int             nIndex = bForward ? nStep : ( nCount - 1 - nStep );
        const SSurface &oSurface = m_aoSurfaces[ (size_t)nIndex ];
        FLT             nBefore = IorAt( nIndex - 1, nChannel );
        FLT             nAfter = IorAt( nIndex, nChannel );
        FLT             nVertex = m_anVertexZ[ (size_t)nIndex ];
        FLT             anHit[ 3 ];
        FLT             anNormal[ 3 ];

        if ( oSurface.nRadius == 0.0 )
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

BOOL CLens::ImageZ( FLT nObjectZ, BOOL bInfinity, FLT &nImageZ, int nChannel ) const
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
        anOrigin[ 0 ] = 0.0;
        anOrigin[ 1 ] = PARAXIAL_HEIGHT;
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

        anOrigin[ 0 ] = 0.0;
        if ( nDistance > 1.0 )
        {
            anOrigin[ 1 ] = PARAXIAL_HEIGHT * ( nDistance - 1.0 ) / nDistance;
            anOrigin[ 2 ] = -1.0;
        }
        else
        {
            anOrigin[ 1 ] = 0.0;
            anOrigin[ 2 ] = nObjectZ;
        }
        anDirection[ 0 ] = 0.0;
        anDirection[ 1 ] = PARAXIAL_HEIGHT;
        anDirection[ 2 ] = nDistance;
        Normalize( anDirection );
    }

    if ( ! Trace( anOrigin, anDirection, TRUE, nFullStop, nChannel ) || anDirection[ 1 ] == 0.0 )
        return FALSE;

    nImageZ = anOrigin[ 2 ] + ( ( -anOrigin[ 1 ] / anDirection[ 1 ] ) * anDirection[ 2 ] );
    return TRUE;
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

        // Every index, worked out once.
    for ( int nChannel = 0; nChannel < 4; nChannel++ )
    {
        std::vector<FLT> anTable( m_aoSurfaces.size() + 1 );

        for ( int nIndex = -1; nIndex < (int)m_aoSurfaces.size(); nIndex++ )
            anTable[ (size_t)( nIndex + 1 ) ] = WorkOutIor( nIndex, nChannel );
        m_anIorTable[ nChannel ].swap( anTable );
    }

    m_anVertexZ.assign( m_aoSurfaces.size(), 0.0 );
    for ( size_t nIndex = 1; nIndex < m_aoSurfaces.size(); nIndex++ )
        m_anVertexZ[ nIndex ] = m_anVertexZ[ nIndex - 1 ] + m_aoSurfaces[ nIndex - 1 ].nThickness;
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

        // Focus: put the sensor where the focus distance is imaged.
    m_nFocusedAt = ( m_nFocusDistance > 0.0 ) ? m_nFocusDistance : nDefaultFocus;
    if ( ! ( m_nFocusedAt > 0.0 ) || ! ImageZ( -m_nFocusedAt * m_nMillimetersPerUnit, FALSE, m_nSensorZ ) ||
         ! ( m_nSensorZ > m_anVertexZ.back() ) )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "the lens can't focus at %g scene units (%g mm)",
                  (double)m_nFocusedAt, (double)( m_nFocusedAt * m_nMillimetersPerUnit ) );
        strError = achBuffer;
        return FALSE;
    }

        // Exposure: the share of rays from the sensor's center to the rear
        // element that get through.
    {
        FLT nRear = m_aoSurfaces[ AimIndex() ].nAperture;
        int nTried = 0;
        int nPassed = 0;

        for ( int nRow = 0; nRow < EXPOSURE_GRID; nRow++ )
        {
            for ( int nColumn = 0; nColumn < EXPOSURE_GRID; nColumn++ )
            {
                FLT nX = ( ( ( nColumn + 0.5 ) / EXPOSURE_GRID ) * 2.0 - 1.0 ) * nRear;
                FLT nY = ( ( ( nRow + 0.5 ) / EXPOSURE_GRID ) * 2.0 - 1.0 ) * nRear;

                if ( ( nX * nX ) + ( nY * nY ) > nRear * nRear )
                    continue;

                FLT anOrigin[ 3 ] = { 0.0, 0.0, m_nSensorZ };
                FLT anDirection[ 3 ] = { nX, nY, m_anVertexZ[ AimIndex() ] - m_nSensorZ };

                Normalize( anDirection );
                nTried++;
                if ( Trace( anOrigin, anDirection, FALSE, m_nStopRadius ) )
                    nPassed++;
            }
        }
        if ( nPassed == 0 )
        {
            strError = "no light reaches the center of the sensor";
            return FALSE;
        }
        m_nExposure = (FLT)nTried / (FLT)nPassed;
    }

        // The exit pupil tables: kept if they are already for this setup,
        // taken from the scene file if it brought ones for it, else worked
        // out.
    m_nPupilReach = ( m_nSensorWidth / 2.0 ) * PUPIL_REACH;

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
        for ( int nRow = 0; nRow < PUPIL_GRID; nRow++ )
        {
            for ( int nColumn = 0; nColumn < PUPIL_GRID; nColumn++ )
            {
                FLT nX = ( ( nColumn + 0.5 ) * nCell ) - nRear;
                FLT nY = ( ( nRow + 0.5 ) * nCell ) - nRear;
                BOOL bPassed = FALSE;

                if ( ( nX * nX ) + ( nY * nY ) > nRear * nRear )
                    continue;

                    // From points across the ring, in any channel.
                for ( int nRadius = 0; ! bPassed && nRadius < PUPIL_RADII; nRadius++ )
                {
                    FLT nSensorX = ( ( nRing + ( (FLT)nRadius / ( PUPIL_RADII - 1 ) ) ) / PUPIL_RINGS ) * m_nPupilReach;

                    for ( int nChannel = 0; ! bPassed && nChannel < nChannels; nChannel++ )
                    {
                        FLT anOrigin[ 3 ] = { nSensorX, 0.0, m_nSensorZ };
                        FLT anDirection[ 3 ] = { nX - nSensorX, nY, m_anVertexZ[ AimIndex() ] - m_nSensorZ };

                        Normalize( anDirection );
                        bPassed = Trace( anOrigin, anDirection, FALSE, m_nStopRadius, anChannels[ nChannel ] );
                    }
                }
                if ( bPassed )
                {
                    anPassed.push_back( nX );
                    anPassed.push_back( nY );
                    nMinX = ( nX < nMinX ) ? nX : nMinX;
                    nMaxX = ( nX > nMaxX ) ? nX : nMaxX;
                    nMinY = ( nY < nMinY ) ? nY : nMinY;
                    nMaxY = ( nY > nMaxY ) ? nY : nMaxY;
                }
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

        if ( ! Next( dCount ) || dCount != PUPIL_RINGS )
            return false;
        aoRings.assign( PUPIL_RINGS, CLens::SPupil() );
        for ( int nRing = 0; nRing < PUPIL_RINGS; nRing++ )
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
            if ( ! Next( dCount ) || ( dCount != 0.0 && dCount != PUPIL_RINGS + 1 ) )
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
                IASLib::CThread( "lens tables", true ),
                m_nNext( nNext ),
                m_nJobs( nJobs ),
                m_fnJob( fnJob )
            {
                SetNoDelete( true );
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

    PutBigEndian( anBytes, 2.0 );       // the tables' layout and how they are worked out
    PutBigEndian( anBytes, (double)PUPIL_RINGS );
    PutBigEndian( anBytes, (double)PUPIL_GRID );
    PutBigEndian( anBytes, (double)PUPIL_RADII );
    PutBigEndian( anBytes, (double)PUPIL_REACH );
    PutBigEndian( anBytes, (double)EXPOSURE_GRID );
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

    pTables->aoRings.assign( PUPIL_RINGS, SPupil() );
    for ( size_t nIndex = 0; nIndex < anChannels.size(); nIndex++ )
        pTables->anPass[ anChannels[ nIndex ] ].assign( PUPIL_RINGS + 1, 0.0 );

        // Jobs: every ring, then every channel's share at every ring edge.
    int  nJobs = PUPIL_RINGS + ( (int)anChannels.size() * ( PUPIL_RINGS + 1 ) );
    auto Job = [ & ]( int nJob )
    {
        if ( nJob < PUPIL_RINGS )
            FindPupil( nJob, pTables->aoRings[ (size_t)nJob ] );
        else
        {
            int nShare = nJob - PUPIL_RINGS;
            int nChannel = anChannels[ (size_t)( nShare / ( PUPIL_RINGS + 1 ) ) ];
            int nKnot = nShare % ( PUPIL_RINGS + 1 );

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
    FLT nRear = m_aoSurfaces[ AimIndex() ].nAperture;
    FLT nSensorX = ( (FLT)nKnot / PUPIL_RINGS ) * m_nPupilReach;
    int nTried = 0;
    int nPassed = 0;

        // The same grid the exposure is measured on, so at the center this
        // is exactly the share the exposure makes up for.
    for ( int nRow = 0; nRow < EXPOSURE_GRID; nRow++ )
    {
        for ( int nColumn = 0; nColumn < EXPOSURE_GRID; nColumn++ )
        {
            FLT nX = ( ( ( nColumn + 0.5 ) / EXPOSURE_GRID ) * 2.0 - 1.0 ) * nRear;
            FLT nY = ( ( ( nRow + 0.5 ) / EXPOSURE_GRID ) * 2.0 - 1.0 ) * nRear;

            if ( ( nX * nX ) + ( nY * nY ) > nRear * nRear )
                continue;

            FLT anOrigin[ 3 ] = { nSensorX, 0.0, m_nSensorZ };
            FLT anDirection[ 3 ] = { nX - nSensorX, nY, m_anVertexZ[ AimIndex() ] - m_nSensorZ };

            Normalize( anDirection );
            nTried++;
            if ( Trace( anOrigin, anDirection, FALSE, m_nStopRadius, nChannel ) )
                nPassed++;
        }
    }
    return nTried ? (FLT)nPassed / (FLT)nTried : 0.0;
}

BOOL CLens::RayFor( FLT nScreenX, FLT nScreenY, FLT nAspect, FLT nLensU, FLT nLensV, FLT anOrigin[ 3 ], FLT anDirection[ 3 ],
                    int nChannel, FLT *pnWeight ) const
{
    if ( pnWeight )
        *pnWeight = 1.0;
    if ( ! m_bPrepared || ! ( nAspect > 0.0 ) )
        return FALSE;

    FLT nHalfWidth = m_nSensorWidth / 2.0;
    FLT nHalfHeight = nHalfWidth / nAspect;
    FLT nRear = m_aoSurfaces[ AimIndex() ].nAperture;
    FLT nX = 0.0;
    FLT nY = 0.0;

        // The image lands upside down and mirrored on the sensor.
    anOrigin[ 0 ] = -nScreenX * nHalfWidth;
    anOrigin[ 1 ] = -nScreenY * nHalfHeight;
    anOrigin[ 2 ] = m_nSensorZ;

    FLT nFromCenter = SQRT( ( anOrigin[ 0 ] * anOrigin[ 0 ] ) + ( anOrigin[ 1 ] * anOrigin[ 1 ] ) );
    int nRing = ( m_nPupilReach > 0.0 ) ? (int)( ( nFromCenter / m_nPupilReach ) * PUPIL_RINGS ) : PUPIL_RINGS;

    if ( nRing < 0 || nRing >= PUPIL_RINGS || ! m_pTables )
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
        FLT     nU = nLensU;
        FLT     nV = nLensV;
        FLT     anStart[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };

        for ( int nTry = 0; nTry < PUPIL_TRIES; nTry++ )
        {
            FLT nDiscX, nDiscY;

            if ( nTry > 0 )
                RetryPoint( nLensU, nLensV, nTry, nU, nV );
            ConcentricDisc( nU, nV, nDiscX, nDiscY );

            FLT nPupilX = oPupil.nCenterX + ( nDiscX * oPupil.nHalfX );
            FLT nPupilY = oPupil.nCenterY + ( nDiscY * oPupil.nHalfY );

            nX = ( nPupilX * nCos ) - ( nPupilY * nSin );
            nY = ( nPupilX * nSin ) + ( nPupilY * nCos );
            if ( ( nX * nX ) + ( nY * nY ) > nRear * nRear )
                continue;       // off the rear element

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
                {
                        // The share that gets through, between this ring's
                        // edges.
                    FLT                     nAcross = ( ( nFromCenter / m_nPupilReach ) * PUPIL_RINGS ) - nRing;
                    int                     nSlot = ( nChannel >= CHANNEL_RED && nChannel <= CHANNEL_BLUE ) ? nChannel : CHANNEL_ALL;

                        // A single wavelength takes the share of the
                        // nearest of the three channels the lens measured.
                    if ( IsSpectral( nChannel ) )
                    {
                        FLT nMicrometers = ChannelWavelength( nChannel ) / 1000.0;

                        nSlot = ( nMicrometers >= ( WAVELENGTH_C + WAVELENGTH_D ) / 2.0 ) ? CHANNEL_RED :
                                ( nMicrometers >= ( WAVELENGTH_D + WAVELENGTH_F ) / 2.0 ) ? CHANNEL_GREEN : CHANNEL_BLUE;
                    }
                    const std::vector<FLT> &anPass = m_pTables->anPass[ nSlot ];

                        // A channel that isn't traced (a chromatic lens's
                        // all-channel ray) has no share: it is only aimed.
                    *pnWeight = anPass.empty() ? 1.0 :
                                ( anPass[ (size_t)nRing ] * ( 1.0 - nAcross ) ) + ( anPass[ (size_t)nRing + 1 ] * nAcross );
                }
                return TRUE;
            }
        }
        return FALSE;       // nothing got through: black
    }

    anDirection[ 0 ] = nX - anOrigin[ 0 ];
    anDirection[ 1 ] = nY - anOrigin[ 1 ];
    anDirection[ 2 ] = m_anVertexZ[ AimIndex() ] - anOrigin[ 2 ];
    Normalize( anDirection );

    return Trace( anOrigin, anDirection, FALSE, m_nStopRadius, nChannel );
}

std::string CLens::Describe( void ) const
{
    char achBuffer[ 512 ];

    snprintf( achBuffer, sizeof( achBuffer ),
              "%s: %.1f mm, f/%.2f (opens to f/%.2f), focused at %g scene units, sensor %.1f mm wide, %.2f mm behind the rear surface",
              m_strPrescription.empty() ? "lens" : m_strPrescription.c_str(), (double)m_nFocalLength, (double)GetFNumber(),
              (double)m_nWideOpen, (double)m_nFocusedAt, (double)m_nSensorWidth, (double)GetFilmDistance() );

    std::string strDescription = achBuffer;

    if ( m_bBladed )
    {
        snprintf( achBuffer, sizeof( achBuffer ), "; a %d-bladed iris", m_nBlades );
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

        for ( size_t nIndex = 0; nIndex < m_aoSurfaces.size(); nIndex++ )
        {
            const SSurface         &oSurface = m_aoSurfaces[ nIndex ];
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
        }
    }
    if ( m_nFNumber > 0.0 )
        RayJson::PutNumber( oNode, "fNumber", m_nFNumber );
    if ( m_nFocusDistance > 0.0 )
        RayJson::PutNumber( oNode, "focusDistance", m_nFocusDistance );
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
                                              "bladeRotation", NULL };
    static const char *const astrSurface[] = { "radius", "thickness", "ior", "aperture", "stop", "abbe", "glass", NULL };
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
         ! RayJson::GetNumber( oNode, "bladeRotation", m_nBladeRotation, FALSE ) )
        return FALSE;
    if ( m_nBlades == 1 || m_nBlades == 2 )
        return RayJson::Fail( "blades must be 0 (a round opening) or from 3 to 64" );
    if ( m_nBladeRounding < 0.0 || m_nBladeRounding > 1.0 )
        return RayJson::Fail( "bladeRounding must be from 0 (straight blades) to 1 (round)" );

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

    const IASLib::CJsonNode *pSurfaces = oNode.get( "surfaces" );

    if ( bHasLens && pSurfaces == NULL && strPrescription.empty() && ! m_aoSurfaces.empty() )
        return TRUE;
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
        SSurface                    oSurface = { 0.0, 0.0, 1.0, 0.0, FALSE, 0.0, GLASS_NONE };
        std::string                 strGlass;

        if ( ! RayJson::OnlyFields( oSurfaceNode, astrSurface ) ||
             ! RayJson::GetNumber( oSurfaceNode, "radius", oSurface.nRadius, TRUE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "thickness", oSurface.nThickness, TRUE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "ior", oSurface.nIor, FALSE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "aperture", oSurface.nAperture, TRUE ) ||
             ! RayJson::GetBool( oSurfaceNode, "stop", oSurface.bStop, FALSE ) ||
             ! RayJson::GetNumber( oSurfaceNode, "abbe", oSurface.nAbbe, FALSE ) ||
             ! RayJson::GetString( oSurfaceNode, "glass", strGlass, FALSE ) )
            return FALSE;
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
        if ( oSurface.nRadius != 0.0 && ABS( oSurface.nRadius ) < oSurface.nAperture )
            return RayJson::Fail( "the surface is wider than its sphere (|radius| must be at least the aperture)" );
        if ( oSurface.bStop && ++nStops > 1 )
            return RayJson::Fail( "a lens has only one aperture stop" );
        aoSurfaces.push_back( oSurface );
    }
    SetSurfaces( aoSurfaces );
    return TRUE;
}
