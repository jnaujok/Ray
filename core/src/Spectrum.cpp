/*************************************************************************
*   RaySpectrum                                                          *
*                                                                        *
*   See Spectrum.h.                                                      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Spectrum.h"

#include <math.h>

namespace
{
        // One lobe of the fit: a Gaussian with a different width on each
        // side of its peak.
    double Lobe( double dWavelength, double dPeak, double dBelow, double dAbove )
    {
        double dSpread = ( dWavelength - dPeak ) / ( ( dWavelength < dPeak ) ? dBelow : dAbove );

        return exp( -0.5 * dSpread * dSpread );
    }

        // The CIE 1931 2-degree color matching functions, by Wyman, Sloan and
        // Shirley's multi-lobe fit ("Simple Analytic Approximations to the
        // CIE XYZ Color Matching Functions", 2013), turned to linear sRGB.
    void LinearRGB( double dWavelength, double adRGB[ 3 ] )
    {
        double dX = ( 1.056 * Lobe( dWavelength, 599.8, 37.9, 31.0 ) ) + ( 0.362 * Lobe( dWavelength, 442.0, 16.0, 26.7 ) ) -
                    ( 0.065 * Lobe( dWavelength, 501.1, 20.4, 26.2 ) );
        double dY = ( 0.821 * Lobe( dWavelength, 568.8, 46.9, 40.5 ) ) + ( 0.286 * Lobe( dWavelength, 530.9, 16.3, 31.1 ) );
        double dZ = ( 1.217 * Lobe( dWavelength, 437.0, 11.8, 36.0 ) ) + ( 0.681 * Lobe( dWavelength, 459.0, 26.0, 13.8 ) );

        adRGB[ 0 ] = ( 3.2406 * dX ) - ( 1.5372 * dY ) - ( 0.4986 * dZ );
        adRGB[ 1 ] = ( -0.9689 * dX ) + ( 1.8758 * dY ) + ( 0.0415 * dZ );
        adRGB[ 2 ] = ( 0.0557 * dX ) - ( 0.2040 * dY ) + ( 1.0570 * dZ );
    }

        // The average of each over the range, found once by summing it at
        // the middles of many small steps.
    struct SAverage
    {
        double  adAverage[ 3 ];

        SAverage( void )
        {
            const int   STEPS = 34000;
            double      dStep = ( (double)RaySpectrum::LONGEST - (double)RaySpectrum::SHORTEST ) / STEPS;

            adAverage[ 0 ] = adAverage[ 1 ] = adAverage[ 2 ] = 0.0;
            for ( int nStep = 0; nStep < STEPS; nStep++ )
            {
                double adRGB[ 3 ];

                LinearRGB( (double)RaySpectrum::SHORTEST + ( ( nStep + 0.5 ) * dStep ), adRGB );
                for ( int nIndex = 0; nIndex < 3; nIndex++ )
                    adAverage[ nIndex ] += adRGB[ nIndex ];
            }
            for ( int nIndex = 0; nIndex < 3; nIndex++ )
                adAverage[ nIndex ] /= STEPS;
        }
    };

    const SAverage &Average( void )
    {
        static const SAverage oAverage;

        return oAverage;
    }
}

void RaySpectrum::Weights( FLT nNanometers, FLT anRGB[ 3 ] )
{
    const SAverage &oAverage = Average();
    double          adRGB[ 3 ];

    LinearRGB( (double)nNanometers, adRGB );
    for ( int nIndex = 0; nIndex < 3; nIndex++ )
        anRGB[ nIndex ] = (FLT)( adRGB[ nIndex ] / oAverage.adAverage[ nIndex ] );
}

void RaySpectrum::PartWeights( int nPart, FLT nWhere, FLT &nNanometers, FLT anRGB[ 3 ] )
{
    nNanometers = PartWavelength( nPart, nWhere );
    Weights( nNanometers, anRGB );
}

FLT RaySpectrum::PartWavelength( int nPart, FLT nWhere )
{
    return SHORTEST + ( ( ( nPart + nWhere ) / PARTS ) * ( LONGEST - SHORTEST ) );
}

namespace
{
        // CIE D65, 380 to 720 nm, 10 nm apart (CIE 15:2004, Table T.1).
    const double s_adD65[] = { 49.9755, 54.6482, 82.7549, 91.486, 93.4318, 86.6823, 104.865, 117.008, 117.812, 114.861,
                               115.923, 108.811, 109.354, 107.802, 104.79, 107.689, 104.405, 104.046, 100.0, 96.3342,
                               95.788, 88.6856, 90.0062, 89.5991, 87.6987, 83.2886, 83.6992, 80.0268, 80.2146, 82.2778,
                               78.2842, 69.7213, 71.6091, 74.349, 61.604 };
    const int    D65_ROWS = (int)( sizeof( s_adD65 ) / sizeof( s_adD65[ 0 ] ) );

    double RawD65( double dNanometers )
    {
        double dAt = ( dNanometers - 380.0 ) / 10.0;

        if ( dAt <= 0.0 )
            return s_adD65[ 0 ];
        if ( dAt >= D65_ROWS - 1 )
            return s_adD65[ D65_ROWS - 1 ];

        int     nRow = (int)dAt;
        double  dFraction = dAt - nRow;

        return ( s_adD65[ nRow ] * ( 1.0 - dFraction ) ) + ( s_adD65[ nRow + 1 ] * dFraction );
    }

        // An emission line (or band): a Gaussian of that height and width.
    double Line( double dNanometers, double dCenter, double dSigma, double dHeight )
    {
        double dSpread = ( dNanometers - dCenter ) / dSigma;

        return dHeight * exp( -0.5 * dSpread * dSpread );
    }

    struct SLine
    {
        double  dCenter;
        double  dHeight;
    };

        // Neon's strongest visible lines (NIST), with rough relative
        // strengths: the orange-red of a neon sign.
    const SLine s_aoNeon[] = { { 585.25, 20.0 }, { 588.19, 10.0 }, { 594.48, 10.0 }, { 597.55, 5.0 }, { 603.00, 6.0 },
                               { 607.43, 10.0 }, { 609.62, 10.0 }, { 614.31, 15.0 }, { 616.36, 8.0 }, { 621.73, 8.0 },
                               { 626.65, 10.0 }, { 630.48, 6.0 }, { 633.44, 10.0 }, { 638.30, 10.0 }, { 640.22, 20.0 },
                               { 650.65, 15.0 }, { 659.90, 8.0 }, { 667.83, 6.0 }, { 671.70, 4.0 }, { 692.95, 10.0 },
                               { 703.24, 15.0 } };
        // Mercury's visible lines.
    const SLine s_aoMercury[] = { { 404.66, 0.4 }, { 435.83, 1.0 }, { 546.07, 1.0 }, { 576.96, 0.25 }, { 579.07, 0.25 } };

    double Lines( double dNanometers, const SLine *aoLines, int nLines, double dSigma )
    {
        double dSum = 0.0;

        for ( int nLine = 0; nLine < nLines; nLine++ )
            dSum += Line( dNanometers, aoLines[ nLine ].dCenter, dSigma, aoLines[ nLine ].dHeight );
        return dSum;
    }

    struct SLightSpectrum
    {
        const char *strName;
        const char *strNote;
    };

    const SLightSpectrum s_aoLights[ RaySpectrum::LIGHT_COUNT ] =
    {
        { "d65", "CIE D65, average daylight (the white point)" },
        { "e", "equal energy at every wavelength" },
        { "a", "CIE illuminant A, a household tungsten lamp (2856 K)" },
        { "blackbody", "a black body at \"kelvin\"" },
        { "candle", "a candle flame (a black body at 1850 K)" },
        { "tungsten", "a studio tungsten lamp (3200 K)" },
        { "photoflood", "a photoflood lamp (3400 K)" },
        { "flash", "an electronic flash (a black body at 5600 K)" },
        { "sodium-low", "a low-pressure sodium street lamp (the D lines at 589 nm)" },
        { "sodium-high", "a high-pressure sodium lamp (a broad, self-reversed band round 590 nm)" },
        { "mercury", "a mercury-vapor lamp (lines at 405, 436, 546 and 577-579 nm)" },
        { "fluorescent", "a cool-white fluorescent tube (a halophosphate band and mercury's lines)" },
        { "led", "a white LED (a blue die under a yellow phosphor)" },
        { "neon", "a neon sign tube (neon's red-orange lines)" },
        { "argon-mercury", "a \"blue neon\" tube: argon with a little mercury" },
    };

    double RawBlackbody( double dKelvin, double dNanometers )
    {
        const double C2 = 1.4387769e7;     // nm K
        double       dLambda = dNanometers / 560.0;

        return 1.0 / ( dLambda * dLambda * dLambda * dLambda * dLambda * ( exp( C2 / ( dNanometers * dKelvin ) ) - 1.0 ) );
    }

    double RawLight( int nLight, double dKelvin, double dNanometers )
    {
        switch ( nLight )
        {
            case RaySpectrum::LIGHT_D65:            return RawD65( dNanometers );
            case RaySpectrum::LIGHT_E:              return 1.0;
            case RaySpectrum::LIGHT_A:              return RawBlackbody( 2856.0, dNanometers );
            case RaySpectrum::LIGHT_BLACKBODY:      return RawBlackbody( dKelvin, dNanometers );
            case RaySpectrum::LIGHT_CANDLE:         return RawBlackbody( 1850.0, dNanometers );
            case RaySpectrum::LIGHT_TUNGSTEN:       return RawBlackbody( 3200.0, dNanometers );
            case RaySpectrum::LIGHT_PHOTOFLOOD:     return RawBlackbody( 3400.0, dNanometers );
            case RaySpectrum::LIGHT_FLASH:          return RawBlackbody( 5600.0, dNanometers );
            case RaySpectrum::LIGHT_SODIUM_LOW:
                return Line( dNanometers, 588.995, 1.0, 1.0 ) + Line( dNanometers, 589.592, 1.0, 0.5 );
            case RaySpectrum::LIGHT_SODIUM_HIGH:
                return ( Line( dNanometers, 595.0, 40.0, 1.0 ) * ( 1.0 - Line( dNanometers, 589.3, 4.0, 0.85 ) ) ) +
                       Line( dNanometers, 568.8, 2.0, 0.3 ) + Line( dNanometers, 615.4, 2.0, 0.3 ) +
                       Line( dNanometers, 498.0, 2.0, 0.1 );
            case RaySpectrum::LIGHT_MERCURY:
                return Lines( dNanometers, s_aoMercury, (int)( sizeof( s_aoMercury ) / sizeof( s_aoMercury[ 0 ] ) ), 1.0 );
            case RaySpectrum::LIGHT_FLUORESCENT:
                return Line( dNanometers, 480.0, 40.0, 0.45 ) + Line( dNanometers, 580.0, 55.0, 1.0 ) +
                       ( 3.0 * Lines( dNanometers, s_aoMercury, (int)( sizeof( s_aoMercury ) / sizeof( s_aoMercury[ 0 ] ) ), 1.0 ) );
            case RaySpectrum::LIGHT_LED:
                return Line( dNanometers, 452.0, 10.0, 1.0 ) + Line( dNanometers, 565.0, 55.0, 0.6 );
            case RaySpectrum::LIGHT_NEON:
                return Lines( dNanometers, s_aoNeon, (int)( sizeof( s_aoNeon ) / sizeof( s_aoNeon[ 0 ] ) ), 1.0 );
            case RaySpectrum::LIGHT_ARGON_MERCURY:
                return Lines( dNanometers, s_aoMercury, (int)( sizeof( s_aoMercury ) / sizeof( s_aoMercury[ 0 ] ) ), 1.0 ) +
                       Line( dNanometers, 696.54, 1.0, 0.1 ) + Line( dNanometers, 706.72, 1.0, 0.1 ) +
                       Line( dNanometers, 420.07, 1.0, 0.05 );
            default:
                return 0.0;
        }
    }

        // The smooth bands colors are made of: blue up to about 500 nm, red
        // from about 590, green between.
    double Smooth( double dX, double dLow, double dHigh )
    {
        double dT = ( dX - dLow ) / ( dHigh - dLow );

        if ( dT <= 0.0 )
            return 0.0;
        if ( dT >= 1.0 )
            return 1.0;
        return dT * dT * ( 3.0 - ( 2.0 * dT ) );
    }

    void RawBands( double dNanometers, double adBand[ 3 ] )
    {
        adBand[ 0 ] = 1.0 - Smooth( dNanometers, 480.0, 520.0 );
        adBand[ 2 ] = Smooth( dNanometers, 570.0, 610.0 );
        adBand[ 1 ] = 1.0 - adBand[ 0 ] - adBand[ 2 ];
    }

        // Worked out once: D65's average (to scale it to 1), its average
        // weighted power in each channel, and the mix of the bands that
        // gives each color back.
    struct SBalance
    {
        double  dD65Average;
        double  adWhite[ 3 ];
        double  aadMix[ 3 ][ 3 ];       // band k's share of basis j: [k][j]

        SBalance( void )
        {
            double aadSeen[ 3 ][ 3 ] = { { 0.0 } };     // [channel i][band j]

            dD65Average = 0.0;
            for ( int nStep = 0; nStep < RaySpectrum::STEPS; nStep++ )
                dD65Average += RawD65( (double)RaySpectrum::StepWavelength( nStep ) );
            dD65Average /= RaySpectrum::STEPS;
            adWhite[ 0 ] = adWhite[ 1 ] = adWhite[ 2 ] = 0.0;
            for ( int nStep = 0; nStep < RaySpectrum::STEPS; nStep++ )
            {
                double  dNanometers = (double)RaySpectrum::StepWavelength( nStep );
                FLT     anWeight[ 3 ];
                double  dWhite = RawD65( dNanometers ) / dD65Average;
                double  adBand[ 3 ];

                RaySpectrum::Weights( (FLT)dNanometers, anWeight );
                RawBands( dNanometers, adBand );
                for ( int nChannel = 0; nChannel < 3; nChannel++ )
                {
                    adWhite[ nChannel ] += (double)anWeight[ nChannel ] * dWhite;
                    for ( int nBand = 0; nBand < 3; nBand++ )
                        aadSeen[ nChannel ][ nBand ] += (double)anWeight[ nChannel ] * dWhite * adBand[ nBand ];
                }
            }
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                adWhite[ nChannel ] /= RaySpectrum::STEPS;
                for ( int nBand = 0; nBand < 3; nBand++ )
                    aadSeen[ nChannel ][ nBand ] /= ( RaySpectrum::STEPS * adWhite[ nChannel ] );
            }

                // The mix is the inverse of what each band is seen as.
            double (*m)[ 3 ] = aadSeen;
            double dDeterminant = ( m[ 0 ][ 0 ] * ( ( m[ 1 ][ 1 ] * m[ 2 ][ 2 ] ) - ( m[ 1 ][ 2 ] * m[ 2 ][ 1 ] ) ) ) -
                                  ( m[ 0 ][ 1 ] * ( ( m[ 1 ][ 0 ] * m[ 2 ][ 2 ] ) - ( m[ 1 ][ 2 ] * m[ 2 ][ 0 ] ) ) ) +
                                  ( m[ 0 ][ 2 ] * ( ( m[ 1 ][ 0 ] * m[ 2 ][ 1 ] ) - ( m[ 1 ][ 1 ] * m[ 2 ][ 0 ] ) ) );

            for ( int nRow = 0; nRow < 3; nRow++ )
            {
                for ( int nColumn = 0; nColumn < 3; nColumn++ )
                {
                    int r0 = ( nColumn + 1 ) % 3, r1 = ( nColumn + 2 ) % 3;
                    int c0 = ( nRow + 1 ) % 3, c1 = ( nRow + 2 ) % 3;

                    aadMix[ nRow ][ nColumn ] = ( ( m[ r0 ][ c0 ] * m[ r1 ][ c1 ] ) - ( m[ r0 ][ c1 ] * m[ r1 ][ c0 ] ) ) / dDeterminant;
                }
            }
        }
    };

    const SBalance &Balance( void )
    {
        static const SBalance oBalance;

        return oBalance;
    }
}

const char *RaySpectrum::LightName( int nLight )
{
    return ( nLight >= 0 && nLight < LIGHT_COUNT ) ? s_aoLights[ nLight ].strName : NULL;
}

const char *RaySpectrum::LightNote( int nLight )
{
    return ( nLight >= 0 && nLight < LIGHT_COUNT ) ? s_aoLights[ nLight ].strNote : NULL;
}

int RaySpectrum::LightByName( const std::string &strName )
{
    for ( int nLight = 0; nLight < LIGHT_COUNT; nLight++ )
    {
        if ( strName == s_aoLights[ nLight ].strName )
            return nLight;
    }
    return -1;
}

FLT RaySpectrum::LightPower( int nLight, FLT nKelvin, FLT nNanometers )
{
    return (FLT)RawLight( nLight, (double)nKelvin, (double)nNanometers );
}

FLT RaySpectrum::Blackbody( FLT nKelvin, FLT nNanometers )
{
    return (FLT)RawBlackbody( (double)nKelvin, (double)nNanometers );
}

FLT RaySpectrum::D65( FLT nNanometers )
{
    return (FLT)( RawD65( (double)nNanometers ) / Balance().dD65Average );
}

void RaySpectrum::BalancedWeights( FLT nNanometers, FLT anRGB[ 3 ] )
{
    const SBalance &oBalance = Balance();

    Weights( nNanometers, anRGB );
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anRGB[ nChannel ] = (FLT)( (double)anRGB[ nChannel ] / oBalance.adWhite[ nChannel ] );
}

void RaySpectrum::Basis( FLT nNanometers, FLT anBasis[ 3 ] )
{
    const SBalance &oBalance = Balance();
    double          adBand[ 3 ];

    RawBands( (double)nNanometers, adBand );
    for ( int nColumn = 0; nColumn < 3; nColumn++ )
    {
        double dSum = 0.0;

        for ( int nBand = 0; nBand < 3; nBand++ )
            dSum += adBand[ nBand ] * oBalance.aadMix[ nBand ][ nColumn ];
        anBasis[ nColumn ] = (FLT)dSum;
    }
}

void RaySpectrum::LightColor( int nLight, FLT nKelvin, FLT anRGB[ 3 ] )
{
        // Lines are a nanometer wide: sum finely enough to catch them.
    const int   FINE = STEPS * 4;
    double      adSum[ 3 ] = { 0.0, 0.0, 0.0 };
    double      adWhite[ 3 ] = { 0.0, 0.0, 0.0 };

    for ( int nStep = 0; nStep < FINE; nStep++ )
    {
        double  dNanometers = (double)SHORTEST + ( ( ( nStep + 0.5 ) / FINE ) * ( (double)LONGEST - (double)SHORTEST ) );
        FLT     anWeight[ 3 ];
        double  dPower = RawLight( nLight, (double)nKelvin, dNanometers );
        double  dWhite = RawD65( dNanometers );

        Weights( (FLT)dNanometers, anWeight );
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
        {
            adSum[ nChannel ] += (double)anWeight[ nChannel ] * dPower;
            adWhite[ nChannel ] += (double)anWeight[ nChannel ] * dWhite;
        }
    }

    double adColor[ 3 ];

        // A spectrum purer than sRGB can show (sodium's lines) comes out
        // below 0 in a channel: show it as the nearest color sRGB has.
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
    {
        adColor[ nChannel ] = adSum[ nChannel ] / adWhite[ nChannel ];
        if ( adColor[ nChannel ] < 0.0 )
            adColor[ nChannel ] = 0.0;
    }

    double dLuminance = (double)Luminance( (FLT)adColor[ 0 ], (FLT)adColor[ 1 ], (FLT)adColor[ 2 ] );

    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anRGB[ nChannel ] = ( dLuminance > 0.0 ) ? (FLT)( adColor[ nChannel ] / dLuminance ) : 0.0;
}

namespace
{
        // A response that is flat up to nEdge and falls off past it as a
        // Gaussian of width nWidth.
    double Shoulder( double dNanometers, double dEdge, double dWidth )
    {
        if ( dNanometers <= dEdge )
            return 1.0;

        double dX = ( dNanometers - dEdge ) / dWidth;

        return exp( -dX * dX );
    }

    double Bump( double dNanometers, double dPeak, double dWidth )
    {
        double dX = ( dNanometers - dPeak ) / dWidth;

        return exp( -dX * dX );
    }
}

FLT RaySpectrum::Sensitivity( int nSensitivity, FLT nNanometers )
{
        // Shapes from the published curves (Mees, The Theory of the
        // Photographic Process; RCA and Philips tube data), smoothed: the
        // edges are where each falls to a few percent.
    double dL = (double)nNanometers;

    switch ( nSensitivity )
    {
        case SENSITIVITY_IODIDE:
            return (FLT)Shoulder( dL, 415.0, 30.0 );
        case SENSITIVITY_COLLODION:
            return (FLT)Shoulder( dL, 430.0, 38.0 );
        case SENSITIVITY_BLUE:
            return (FLT)Shoulder( dL, 445.0, 38.0 );
        case SENSITIVITY_ORTHO:
        {
                // The native blue, and a dye's green band from about 480 to
                // 590 nm.
            double dRise = ( dL <= 470.0 ) ? 0.0 : ( ( dL >= 510.0 ) ? 1.0 : ( dL - 470.0 ) / 40.0 );

            return (FLT)( Shoulder( dL, 445.0, 38.0 ) + 0.75 * dRise * dRise * ( 3.0 - 2.0 * dRise ) * Shoulder( dL, 575.0, 16.0 ) );
        }
        case SENSITIVITY_PAN:
        {
            double dSensitized = 0.8 * Shoulder( dL, 640.0, 22.0 ) * ( 1.0 - 0.35 * Bump( dL, 500.0, 18.0 ) );

            return (FLT)( 0.4 * Shoulder( dL, 445.0, 38.0 ) + dSensitized );
        }
        case SENSITIVITY_COLOR_BLUE:
            return (FLT)Bump( dL, 445.0, 32.0 );
        case SENSITIVITY_COLOR_GREEN:
            return (FLT)Bump( dL, 545.0, 32.0 );
        case SENSITIVITY_COLOR_RED:
            return (FLT)Bump( dL, 645.0, 28.0 );
        case SENSITIVITY_IMAGE_ORTHICON:
            return (FLT)( Bump( dL, 450.0, 110.0 ) * Shoulder( dL, 600.0, 45.0 ) );
        case SENSITIVITY_VIDICON:
            return (FLT)( 0.6 + 0.4 * Bump( dL, 600.0, 90.0 ) );
        case SENSITIVITY_PLUMBICON:
            return (FLT)( Bump( dL, 500.0, 75.0 ) * Shoulder( dL, 600.0, 30.0 ) );
        default:
            return 1.0;
    }
}

void RaySpectrum::SensitivityWeights( int nSensitivity, FLT anRGB[ 3 ] )
{
    double adSum[ 3 ] = { 0.0, 0.0, 0.0 };

    for ( int nStep = 0; nStep < STEPS; nStep++ )
    {
        FLT     nNanometers = StepWavelength( nStep );
        FLT     anBasis[ 3 ];
        double  dSeen = (double)Sensitivity( nSensitivity, nNanometers ) * (double)D65( nNanometers );

        Basis( nNanometers, anBasis );
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            adSum[ nChannel ] += dSeen * (double)anBasis[ nChannel ];
    }

    double dTotal = adSum[ 0 ] + adSum[ 1 ] + adSum[ 2 ];

    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anRGB[ nChannel ] = (FLT)( ( dTotal > 0.0 ) ? adSum[ nChannel ] / dTotal : 1.0 / 3.0 );
}
