/*************************************************************************
*   SharedTextures                                                       *
*                                                                        *
*   The procedural textures' math as shared code (2026-alpha-0.38.3):    *
*   Perlin's improved noise over a shuffled table, turbulence, cellular  *
*   noise, the ramps the solid textures color by, and the marble, wood,  *
*   noise, cells and checker patterns. CSolidTexture and its kinds call  *
*   these with double, and the GPU backend with float. Each is the CPU's *
*   own arithmetic, in its order.                                        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_TEXTURES_H
#define RAY_SHARED_TEXTURES_H

#include "RayShared.h"

namespace RayShared
{
    template <class T> RAY_HD_INLINE T NoiseFade( T nT )
    {
        return nT * nT * nT * ( ( nT * ( ( nT * (T)6.0 ) - (T)15.0 ) ) + (T)10.0 );
    }

    template <class T> RAY_HD_INLINE T Lerp( T nT, T nA, T nB )
    {
        return nA + ( nT * ( nB - nA ) );
    }

    template <class T> RAY_HD_INLINE T Gradient( int nHash, T nX, T nY, T nZ )
    {
        int nWhich = nHash & 15;
        T   nU = ( nWhich < 8 ) ? nX : nY;
        T   nV = ( nWhich < 4 ) ? nY : ( ( nWhich == 12 || nWhich == 14 ) ? nX : nZ );

        return ( ( nWhich & 1 ) ? -nU : nU ) + ( ( nWhich & 2 ) ? -nV : nV );
    }

        /// Perlin's improved noise at a point, over the 512-entry table
        /// anPermute (its 256 shuffled values twice): -1 to 1.
    template <class T> RAY_HD_INLINE T Noise( const unsigned char *anPermute, T nX, T nY, T nZ )
    {
        T   nFloorX = Floor( nX );
        T   nFloorY = Floor( nY );
        T   nFloorZ = Floor( nZ );
        int nCellX = (int)( (long long)nFloorX & 255 );
        int nCellY = (int)( (long long)nFloorY & 255 );
        int nCellZ = (int)( (long long)nFloorZ & 255 );

        nX -= nFloorX;
        nY -= nFloorY;
        nZ -= nFloorZ;

        T   nU = NoiseFade( nX );
        T   nV = NoiseFade( nY );
        T   nW = NoiseFade( nZ );
        int nA = anPermute[ nCellX ] + nCellY;
        int nAA = anPermute[ nA ] + nCellZ;
        int nAB = anPermute[ nA + 1 ] + nCellZ;
        int nB = anPermute[ nCellX + 1 ] + nCellY;
        int nBA = anPermute[ nB ] + nCellZ;
        int nBB = anPermute[ nB + 1 ] + nCellZ;
        T   nOne = (T)1.0;

        return Lerp( nW, Lerp( nV, Lerp( nU, Gradient( anPermute[ nAA ], nX, nY, nZ ),
                                             Gradient( anPermute[ nBA ], nX - nOne, nY, nZ ) ),
                                   Lerp( nU, Gradient( anPermute[ nAB ], nX, nY - nOne, nZ ),
                                             Gradient( anPermute[ nBB ], nX - nOne, nY - nOne, nZ ) ) ),
                         Lerp( nV, Lerp( nU, Gradient( anPermute[ nAA + 1 ], nX, nY, nZ - nOne ),
                                             Gradient( anPermute[ nBA + 1 ], nX - nOne, nY, nZ - nOne ) ),
                                   Lerp( nU, Gradient( anPermute[ nAB + 1 ], nX, nY - nOne, nZ - nOne ),
                                             Gradient( anPermute[ nBB + 1 ], nX - nOne, nY - nOne, nZ - nOne ) ) ) );
    }

#if ! defined( __CUDACC__ )
        // The CPU's own Noise in double (1.1.6), the same numbers in well under
        // half the time: floor without a library call, and the gradients
        // from a table instead of by branches that guess wrong half the time.
        // format_test holds it to the formula above bit for bit.
    inline double FloorFast( double nValue )
    {
        if ( ! ( nValue > -1.0e15 && nValue < 1.0e15 ) )
            return floor( nValue );

        double nWhole = (double)(long long)nValue;

        return nWhole - ( ( nWhole > nValue ) ? 1.0 : 0.0 );
    }

    inline double GradientFast( int nHash, const double anOff[ 3 ] )
    {
        static const unsigned char anFirst[ 16 ]  = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1 };
        static const unsigned char anSecond[ 16 ] = { 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 0, 2, 0, 2 };
        static const double        anSigns[ 4 ][ 2 ] = { { 1.0, 1.0 }, { -1.0, 1.0 }, { 1.0, -1.0 }, { -1.0, -1.0 } };
        int                        nWhich = nHash & 15;

        return ( anSigns[ nWhich & 3 ][ 0 ] * anOff[ anFirst[ nWhich ] ] ) + ( anSigns[ nWhich & 3 ][ 1 ] * anOff[ anSecond[ nWhich ] ] );
    }

    template <> inline double Noise<double>( const unsigned char *anPermute, double nX, double nY, double nZ )
    {
        double nFloorX = FloorFast( nX );
        double nFloorY = FloorFast( nY );
        double nFloorZ = FloorFast( nZ );
        int    nCellX = (int)( (long long)nFloorX & 255 );
        int    nCellY = (int)( (long long)nFloorY & 255 );
        int    nCellZ = (int)( (long long)nFloorZ & 255 );

            // (At -0 floor gives -0 and FloorFast 0; adding 0 makes it no odds.)
        nX = ( nX - nFloorX ) + 0.0;
        nY = ( nY - nFloorY ) + 0.0;
        nZ = ( nZ - nFloorZ ) + 0.0;

        double nU = NoiseFade( nX );
        double nV = NoiseFade( nY );
        double nW = NoiseFade( nZ );
        int    nA = anPermute[ nCellX ] + nCellY;
        int    nAA = anPermute[ nA ] + nCellZ;
        int    nAB = anPermute[ nA + 1 ] + nCellZ;
        int    nB = anPermute[ nCellX + 1 ] + nCellY;
        int    nBA = anPermute[ nB ] + nCellZ;
        int    nBB = anPermute[ nB + 1 ] + nCellZ;
        double nX1 = nX - 1.0;
        double nY1 = nY - 1.0;
        double nZ1 = nZ - 1.0;
        double anOff[ 8 ][ 3 ] = { { nX, nY, nZ },  { nX1, nY, nZ },  { nX, nY1, nZ },  { nX1, nY1, nZ },
                                   { nX, nY, nZ1 }, { nX1, nY, nZ1 }, { nX, nY1, nZ1 }, { nX1, nY1, nZ1 } };

        return Lerp( nW, Lerp( nV, Lerp( nU, GradientFast( anPermute[ nAA ], anOff[ 0 ] ), GradientFast( anPermute[ nBA ], anOff[ 1 ] ) ),
                                   Lerp( nU, GradientFast( anPermute[ nAB ], anOff[ 2 ] ), GradientFast( anPermute[ nBB ], anOff[ 3 ] ) ) ),
                         Lerp( nV, Lerp( nU, GradientFast( anPermute[ nAA + 1 ], anOff[ 4 ] ), GradientFast( anPermute[ nBA + 1 ], anOff[ 5 ] ) ),
                                   Lerp( nU, GradientFast( anPermute[ nAB + 1 ], anOff[ 6 ] ), GradientFast( anPermute[ nBB + 1 ], anOff[ 7 ] ) ) ) );
    }
#endif

        /// The sum of nOctaves octaves of the noise's magnitude, each twice
        /// as fine and half as strong.
    template <class T> RAY_HD_INLINE T Turbulence( const unsigned char *anPermute, int nOctaves, T nX, T nY, T nZ )
    {
        T nSum = (T)0.0;
        T nSize = (T)1.0;

        for ( int nOctave = 0; nOctave < nOctaves; nOctave++ )
        {
            nSum += Abs( Noise( anPermute, nX * nSize, nY * nSize, nZ * nSize ) ) / nSize;
            nSize *= (T)2.0;
        }
        return nSum;
    }

        /// Worley's cellular noise: the distances to the nearest and next
        /// nearest of the points scattered one a unit cell, and a number for
        /// the nearest one's cell (0 to 1).
    template <class T> RAY_HD_INLINE void Cells( const unsigned char *anPermute, T nX, T nY, T nZ, T &nF1, T &nF2, T &nCell )
    {
        T nFloorX = Floor( nX );
        T nFloorY = Floor( nY );
        T nFloorZ = Floor( nZ );

        nF1 = nF2 = (T)1.0e30;
        nCell = (T)0.0;
        for ( int nI = -1; nI <= 1; nI++ )
        {
            for ( int nJ = -1; nJ <= 1; nJ++ )
            {
                for ( int nK = -1; nK <= 1; nK++ )
                {
                    T   nCellX = nFloorX + nI;
                    T   nCellY = nFloorY + nJ;
                    T   nCellZ = nFloorZ + nK;
                    int nHashX = (int)( (long long)nCellX & 255 );
                    int nHashY = (int)( (long long)nCellY & 255 );
                    int nHashZ = (int)( (long long)nCellZ & 255 );
                    int nHash = anPermute[ anPermute[ anPermute[ nHashX ] + nHashY ] + nHashZ ];
                    T   nPointX = nCellX + ( ( anPermute[ nHash ] + (T)0.5 ) / (T)256.0 );
                    T   nPointY = nCellY + ( ( anPermute[ nHash + 1 ] + (T)0.5 ) / (T)256.0 );
                    T   nPointZ = nCellZ + ( ( anPermute[ nHash + 2 ] + (T)0.5 ) / (T)256.0 );
                    T   nDX = nPointX - nX;
                    T   nDY = nPointY - nY;
                    T   nDZ = nPointZ - nZ;
                    T   nDistance = Sqrt( ( nDX * nDX ) + ( nDY * nDY ) + ( nDZ * nDZ ) );

                    if ( nDistance < nF1 )
                    {
                        nF2 = nF1;
                        nF1 = nDistance;
                        nCell = ( anPermute[ nHash + 3 ] + (T)0.5 ) / (T)256.0;
                    }
                    else if ( nDistance < nF2 )
                        nF2 = nDistance;
                }
            }
        }
    }

        /// The color nAt (0 to 1) of the way along a ramp of nColors colors
        /// (three numbers each), each step blended straight.
    template <class T> RAY_HD_INLINE TColor<T> Ramp( const T *anColors, int nColors, T nAt )
    {
        int nLast = nColors - 1;

        if ( ! ( nAt > (T)0.0 ) )
            return Color<T>( anColors[ 0 ], anColors[ 1 ], anColors[ 2 ] );
        if ( nAt >= (T)1.0 )
            return Color<T>( anColors[ nLast * 3 ], anColors[ nLast * 3 + 1 ], anColors[ nLast * 3 + 2 ] );

        T   nPlace = nAt * nLast;
        int nIndex = (int)Floor( nPlace );

        if ( nIndex >= nLast )
            return Color<T>( anColors[ nLast * 3 ], anColors[ nLast * 3 + 1 ], anColors[ nLast * 3 + 2 ] );

        T        nPart = nPlace - nIndex;
        const T *anFrom = anColors + nIndex * 3;
        const T *anTo = anFrom + 3;

        return Color<T>( Lerp( nPart, anFrom[ 0 ], anTo[ 0 ] ), Lerp( nPart, anFrom[ 1 ], anTo[ 1 ] ), Lerp( nPart, anFrom[ 2 ], anTo[ 2 ] ) );
    }

        /// The noise texture's pattern: turbulence times its strength, or
        /// the octaves' signed sum moved to 0 to 1.
    template <class T> RAY_HD_INLINE T NoisePattern( const unsigned char *anPermute, int nOctaves, T nTurbulence, T nX, T nY, T nZ )
    {
        if ( nTurbulence > (T)0.0 )
            return nTurbulence * Turbulence( anPermute, nOctaves, nX, nY, nZ );

        T nSum = (T)0.0;
        T nSize = (T)1.0;

        for ( int nOctave = 0; nOctave < nOctaves; nOctave++ )
        {
            nSum += Noise( anPermute, nX * nSize, nY * nSize, nZ * nSize ) / nSize;
            nSize *= (T)2.0;
        }
        return (T)0.5 + ( (T)0.5 * nSum );
    }

        /// Marble: bands across the axis, bent by turbulence.
    template <class T> RAY_HD_INLINE T MarblePattern( const unsigned char *anPermute, int nOctaves, T nTurbulence, const TVec3<T> &oAxis,
                                                     T nX, T nY, T nZ )
    {
        T nAlong = ( nX * oAxis.x ) + ( nY * oAxis.y ) + ( nZ * oAxis.z );

        return Abs( Sin( Pi<T>() * ( nAlong + ( nTurbulence * Turbulence( anPermute, nOctaves, nX, nY, nZ ) ) ) ) );
    }

        /// Wood: rings about the axis, wobbled by turbulence stretched along it.
    template <class T> RAY_HD_INLINE T WoodPattern( const unsigned char *anPermute, int nOctaves, T nTurbulence, const TVec3<T> &oAxis,
                                                   T nX, T nY, T nZ )
    {
        T nAlong = ( nX * oAxis.x ) + ( nY * oAxis.y ) + ( nZ * oAxis.z );
        T nAcrossX = nX - ( nAlong * oAxis.x );
        T nAcrossY = nY - ( nAlong * oAxis.y );
        T nAcrossZ = nZ - ( nAlong * oAxis.z );
        T nRing = Sqrt( ( nAcrossX * nAcrossX ) + ( nAcrossY * nAcrossY ) + ( nAcrossZ * nAcrossZ ) ) +
                  ( nTurbulence * Turbulence( anPermute, nOctaves, nX - ( (T)0.8 * nAlong * oAxis.x ), nY - ( (T)0.8 * nAlong * oAxis.y ),
                                              nZ - ( (T)0.8 * nAlong * oAxis.z ) ) );

        return nRing - Floor( nRing );
    }
        /// A printed layer's rounded bead at a fraction of the way through
        /// it (CLayersTexture::Bead): 0 at both seams, 1 in the middle.
    template <class T> RAY_HD_INLINE T LayersBead( T nFraction )
    {
        T nAcross = ( (T)2.0 * nFraction ) - (T)1.0;    // -1 at one seam, 1 at the next

        return (T)1.0 - ( nAcross * nAcross );
    }

        /// Printed layers (CLayersTexture::Pattern, 2026-alpha-0.38.4.24):
        /// the bead across each layer along oAxis, wobbled by the noise
        /// twenty layers across.
    template <class T> RAY_HD_INLINE T LayersPattern( const unsigned char *anPermute, T nTurbulence, const TVec3<T> &oAxis, T nX, T nY, T nZ )
    {
        T nAlong = ( nX * oAxis.x ) + ( nY * oAxis.y ) + ( nZ * oAxis.z );

        if ( nTurbulence != (T)0.0 )
            nAlong += nTurbulence * Noise( anPermute, nX / (T)20.0, nY / (T)20.0, nZ / (T)20.0 );
        return LayersBead<T>( nAlong - Floor( nAlong ) );
    }

        /// Cells: the point moved by three offset copies of the noise, then
        /// the nearest point's number (nMode 0), its distance (1), or the
        /// gap to the next nearest (2, the cells' edges).
    template <class T> RAY_HD_INLINE T CellsPattern( const unsigned char *anPermute, T nTurbulence, int nMode, T nX, T nY, T nZ )
    {
        if ( nTurbulence > (T)0.0 )
        {
            T nMoveX = Noise( anPermute, nX + (T)31.7, nY + (T)12.3, nZ + (T)5.9 );
            T nMoveY = Noise( anPermute, nX - (T)17.1, nY + (T)41.9, nZ - (T)23.3 );
            T nMoveZ = Noise( anPermute, nX + (T)7.7, nY - (T)29.5, nZ + (T)37.1 );

            nX += nTurbulence * nMoveX;
            nY += nTurbulence * nMoveY;
            nZ += nTurbulence * nMoveZ;
        }

        T nF1;
        T nF2;
        T nCell;

        Cells( anPermute, nX, nY, nZ, nF1, nF2, nCell );
        if ( nMode == 1 )
            return nF1;
        if ( nMode == 2 )
            return nF2 - nF1;
        return nCell;
    }
        /// The caustics texture's web (CCausticsTexture, 2026-alpha-0.38.4.21):
        /// the cells' edges, a smooth line nWidth wide, with up to two more
        /// layers turned, finer and fainter.
    template <class T> RAY_HD_INLINE T CausticLines( const unsigned char *anPermute, T nTurbulence, T nWidth, T nX, T nY, T nZ )
    {
        if ( nTurbulence > (T)0.0 )
        {
            T nMoveX = Noise( anPermute, nX + (T)31.7, nY + (T)12.3, nZ + (T)5.9 );
            T nMoveY = Noise( anPermute, nX - (T)17.1, nY + (T)41.9, nZ - (T)23.3 );
            T nMoveZ = Noise( anPermute, nX + (T)7.7, nY - (T)29.5, nZ + (T)37.1 );

            nX += nTurbulence * nMoveX;
            nY += nTurbulence * nMoveY;
            nZ += nTurbulence * nMoveZ;
        }

        T nF1;
        T nF2;
        T nCell;

        Cells( anPermute, nX, nY, nZ, nF1, nF2, nCell );

        T nGap = ( nF2 - nF1 ) / nWidth;

        if ( nGap >= (T)1.0 )
            return (T)0.0;

        T nT = (T)1.0 - nGap;

        return nT * nT * ( (T)3.0 - ( (T)2.0 * nT ) );
    }

    template <class T> RAY_HD_INLINE T CausticsPattern( const unsigned char *anPermute, T nTurbulence, T nWidth, int nLayers, T nX, T nY, T nZ )
    {
        T nValue = CausticLines( anPermute, nTurbulence, nWidth, nX, nY, nZ );

        if ( nLayers >= 2 )
        {
            T nU = ( (T)0.80 * nX ) - ( (T)0.60 * nZ ) + (T)13.1;
            T nV = nY + (T)7.3;
            T nW = ( (T)0.60 * nX ) + ( (T)0.80 * nZ ) - (T)4.9;
            T nLayer = (T)0.6 * CausticLines( anPermute, nTurbulence, nWidth, nU * (T)1.7, nV * (T)1.7, nW * (T)1.7 );

            if ( nLayer > nValue )
                nValue = nLayer;
        }
        if ( nLayers >= 3 )
        {
            T nU = ( (T)0.28 * nX ) + ( (T)0.96 * nZ ) - (T)21.7;
            T nV = nY - (T)3.1;
            T nW = ( (T)-0.96 * nX ) + ( (T)0.28 * nZ ) + (T)9.4;
            T nLayer = (T)0.35 * CausticLines( anPermute, nTurbulence, nWidth, nU * (T)2.9, nV * (T)2.9, nW * (T)2.9 );

            if ( nLayer > nValue )
                nValue = nLayer;
        }
        return nValue;
    }

        /// A checkerboard's square at a point (CCheckerTexture::ColorAt,
        /// unfiltered): 1 for the second color. Solid (or with no surface
        /// coordinates), by the point's cubes, nudged off their faces;
        /// else by the surface coordinates' squares.
    template <class T> RAY_HD_INLINE int CheckerSquare( bool bSolid, const TVec3<T> &oPoint, T nU, T nV, T nSize )
    {
        long long nSum;
            // Points on a cube's face (a box's side lying on one) are nudged
            // into the cube beyond it: by 1e-6 of a square in double, by
            // 1e-4 in float, whose rounding is larger.
        double    nShift = ( sizeof( T ) == sizeof( double ) ) ? 1e-6 : 1e-4;

        if ( bSolid )
            nSum = (long long)Floor( (double)( oPoint.x / nSize ) + nShift ) + (long long)Floor( (double)( oPoint.y / nSize ) + nShift ) +
                   (long long)Floor( (double)( oPoint.z / nSize ) + nShift );
        else
            nSum = (long long)Floor( (double)( nU / nSize ) ) + (long long)Floor( (double)( nV / nSize ) );
        return ( nSum & 1 ) ? 1 : 0;
    }
        /// A picture's byte as 0 to 1, decoded from sRGB if asked.
    template <class T> RAY_HD_INLINE T ByteValue( unsigned char nByte, bool bSrgb )
    {
        T nValue = nByte / (T)255.0;

        if ( bSrgb )
            nValue = ( nValue <= (T)0.04045 ) ? nValue / (T)12.92 : Pow( ( nValue + (T)0.055 ) / (T)1.055, (T)2.4 );
        return nValue;
    }

#if ! defined( __CUDACC__ )
        // The CPU looks the 256 answers up (1.1.7): a pixel blended from four
        // took twelve powers.
    template <> inline double ByteValue<double>( unsigned char nByte, bool bSrgb )
    {
        struct STable
        {
            double anLinear[ 256 ];

            STable( void )
            {
                for ( int nIndex = 0; nIndex < 256; nIndex++ )
                {
                    double nValue = nIndex / 255.0;

                    anLinear[ nIndex ] = ( nValue <= 0.04045 ) ? nValue / 12.92 : pow( ( nValue + 0.055 ) / 1.055, 2.4 );
                }
            }
        };
        static const STable s_oTable;

        return bSrgb ? s_oTable.anLinear[ nByte ] : nByte / 255.0;
    }
#endif

        /// An 8-bit picture's pixel (three bytes a pixel, top row first), 0
        /// to 1, repeated beyond the picture or with its edges stretched,
        /// decoded from sRGB if asked (CImageTexture::Pixel).
    template <class T> RAY_HD_INLINE TColor<T> ImageTexel( const unsigned char *anPixels, int nWidth, int nHeight, bool bRepeat, bool bSrgb,
                                                           int nX, int nY )
    {
        if ( bRepeat )
        {
            nX = ( ( nX % nWidth ) + nWidth ) % nWidth;
            nY = ( ( nY % nHeight ) + nHeight ) % nHeight;
        }
        else
        {
            nX = ( nX < 0 ) ? 0 : ( nX >= nWidth ) ? nWidth - 1 : nX;
            nY = ( nY < 0 ) ? 0 : ( nY >= nHeight ) ? nHeight - 1 : nY;
        }

        const unsigned char *pPixel = anPixels + ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3;
        T                    anChannel[ 3 ];

        for ( int nIndex = 0; nIndex < 3; nIndex++ )
            anChannel[ nIndex ] = ByteValue<T>( pPixel[ nIndex ], bSrgb );
        return Color<T>( anChannel[ 0 ], anChannel[ 1 ], anChannel[ 2 ] );
    }

        /// The channels an alpha cut-out reads (CImageTexture::EChannel).
    enum EImageChannel { IMAGE_ALPHA = 0, IMAGE_LUMINANCE = 1, IMAGE_RED = 2, IMAGE_GREEN = 3, IMAGE_BLUE = 4 };

        /// One channel of pixel (nX, nY) of an 8-bit picture, 0 to 255:
        /// anAlpha (a byte a pixel) may be NULL, an opaque picture.
    RAY_HD_INLINE int ImageChannelByte( const unsigned char *anPixels, const unsigned char *anAlpha, int nWidth, int nHeight, int nX, int nY,
                                        int nChannel, bool bRepeat )
    {
        if ( bRepeat )
        {
            nX = ( ( nX % nWidth ) + nWidth ) % nWidth;
            nY = ( ( nY % nHeight ) + nHeight ) % nHeight;
        }
        else
        {
            nX = ( nX < 0 ) ? 0 : ( nX >= nWidth ) ? nWidth - 1 : nX;
            nY = ( nY < 0 ) ? 0 : ( nY >= nHeight ) ? nHeight - 1 : nY;
        }

        size_t nAt = ( (size_t)nY * (size_t)nWidth ) + (size_t)nX;

        switch ( nChannel )
        {
            case IMAGE_ALPHA:
                return anAlpha ? anAlpha[ nAt ] : 255;
            case IMAGE_LUMINANCE:
            {
                const unsigned char *pPixel = anPixels + nAt * 3;

                    // Rec. 709 weights, in ten-thousandths, rounded: integer
                    // only, so engines match threads.
                return (int)( ( 2126u * pPixel[ 0 ] + 7152u * pPixel[ 1 ] + 722u * pPixel[ 2 ] + 5000u ) / 10000u );
            }
            case IMAGE_RED:
            case IMAGE_GREEN:
            case IMAGE_BLUE:
                return anPixels[ nAt * 3 + (size_t)( nChannel - IMAGE_RED ) ];
            default:
                return 255;
        }
    }

        /// One channel of an 8-bit picture, 0 to 1, blended bilinearly at
        /// (nU, nV) (v = 0 the bottom row), repeated or its edges stretched
        /// (CImageTexture::SampleChannel). Alpha is 1 where it has none.
    template <class T> RAY_HD_INLINE T ImageChannel( const unsigned char *anPixels, const unsigned char *anAlpha, int nWidth, int nHeight, T nU, T nV,
                                                      int nChannel, bool bRepeat )
    {
        if ( nWidth < 1 || nHeight < 1 )
            return (T)1.0;
        if ( nChannel == IMAGE_ALPHA && ! anAlpha )
            return (T)1.0;

        T nX = ( nU * nWidth ) - (T)0.5;
        T nY = ( ( (T)1.0 - nV ) * nHeight ) - (T)0.5;

            // Far outside the image (a broken coordinate): its nearest edge.
        if ( ! ( nX > (T)-1e9 && nX < (T)1e9 && nY > (T)-1e9 && nY < (T)1e9 ) )
            return (T)1.0;

        T   nX0 = Floor( nX );
        T   nY0 = Floor( nY );
        T   nFX = nX - nX0;
        T   nFY = nY - nY0;
        int nPX = (int)nX0;
        int nPY = (int)nY0;
        T   nUpper = ( ImageChannelByte( anPixels, anAlpha, nWidth, nHeight, nPX, nPY, nChannel, bRepeat ) * ( (T)1.0 - nFX ) ) +
                     ( ImageChannelByte( anPixels, anAlpha, nWidth, nHeight, nPX + 1, nPY, nChannel, bRepeat ) * nFX );
        T   nLower = ( ImageChannelByte( anPixels, anAlpha, nWidth, nHeight, nPX, nPY + 1, nChannel, bRepeat ) * ( (T)1.0 - nFX ) ) +
                     ( ImageChannelByte( anPixels, anAlpha, nWidth, nHeight, nPX + 1, nPY + 1, nChannel, bRepeat ) * nFX );

        return ( ( nUpper * ( (T)1.0 - nFY ) ) + ( nLower * nFY ) ) / (T)255.0;
    }

        /// Where a point is on a triangle, as weights of its corners (the
        /// point's projection): FALSE for a face with no area.
    template <class T> RAY_HD_INLINE bool FaceWeights( const TVec3<T> &oA, const TVec3<T> &oB, const TVec3<T> &oC, const TVec3<T> &oPoint, T &nWA,
                                                       T &nWB, T &nWC )
    {
        TVec3<T> oAB = Sub( oB, oA );
        TVec3<T> oAC = Sub( oC, oA );
        TVec3<T> oAP = Sub( oPoint, oA );
        T        d00 = Dot( oAB, oAB );
        T        d01 = Dot( oAB, oAC );
        T        d11 = Dot( oAC, oAC );
        T        d20 = Dot( oAP, oAB );
        T        d21 = Dot( oAP, oAC );
        T        nDenominator = d00 * d11 - d01 * d01;

        if ( nDenominator == (T)0.0 )
            return false;
        nWB = ( d11 * d20 - d01 * d21 ) / nDenominator;
        nWC = ( d00 * d21 - d01 * d20 ) / nDenominator;
        nWA = (T)1.0 - nWB - nWC;
        return true;
    }

        /// A model's picture (a glTF image) at (nU, nV), v = 0 its top row,
        /// wrapping as glTF's default sampler does, its four nearest pixels
        /// blended, decoded from sRGB if asked (CMeshFace::SurfaceImage).
    template <class T> RAY_HD_INLINE TColor<T> ModelImageColor( const unsigned char *anPixels, int nWidth, int nHeight, T nU, T nV, bool bSrgb )
    {
        T   nX = ( nU - Floor( nU ) ) * nWidth - (T)0.5;
        T   nY = ( nV - Floor( nV ) ) * nHeight - (T)0.5;
        T   nX0 = Floor( nX ), nY0 = Floor( nY );
        T   nFX = nX - nX0, nFY = nY - nY0;
        int anX[ 2 ] = { (int)nX0, (int)nX0 + 1 };
        int anY[ 2 ] = { (int)nY0, (int)nY0 + 1 };
        T   anSum[ 3 ] = { (T)0.0, (T)0.0, (T)0.0 };

        for ( int nCorner = 0; nCorner < 4; nCorner++ )
        {
            int                  nPX = ( ( anX[ nCorner & 1 ] % nWidth ) + nWidth ) % nWidth;
            int                  nPY = ( ( anY[ nCorner >> 1 ] % nHeight ) + nHeight ) % nHeight;
            T                    nWeight = ( ( nCorner & 1 ) ? nFX : (T)1.0 - nFX ) * ( ( nCorner >> 1 ) ? nFY : (T)1.0 - nFY );
            const unsigned char *pPixel = anPixels + ( (size_t)nPY * (size_t)nWidth + (size_t)nPX ) * 3;

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                anSum[ nChannel ] += nWeight * ByteValue<T>( pPixel[ nChannel ], bSrgb );
        }
        return Color<T>( anSum[ 0 ], anSum[ 1 ], anSum[ 2 ] );
    }

        /// An 8-bit picture at (nU, nV), v = 0 its bottom row, its four
        /// nearest pixels blended (CImageTexture::Bilinear, unfiltered).
    template <class T> RAY_HD_INLINE TColor<T> ImageBilinear( const unsigned char *anPixels, int nWidth, int nHeight, bool bRepeat, bool bSrgb,
                                                              T nU, T nV )
    {
        T   nX = ( nU * nWidth ) - (T)0.5;
        T   nY = ( ( (T)1.0 - nV ) * nHeight ) - (T)0.5;
        T   nX0 = Floor( nX );
        T   nY0 = Floor( nY );
        T   nFX = nX - nX0;
        T   nFY = nY - nY0;
        int nPX = (int)nX0;
        int nPY = (int)nY0;

        TColor<T> oTop = Scale( ImageTexel<T>( anPixels, nWidth, nHeight, bRepeat, bSrgb, nPX, nPY ), (T)1.0 - nFX );
        TColor<T> oTopRight = Scale( ImageTexel<T>( anPixels, nWidth, nHeight, bRepeat, bSrgb, nPX + 1, nPY ), nFX );
        TColor<T> oBottom = Scale( ImageTexel<T>( anPixels, nWidth, nHeight, bRepeat, bSrgb, nPX, nPY + 1 ), (T)1.0 - nFX );
        TColor<T> oBottomRight = Scale( ImageTexel<T>( anPixels, nWidth, nHeight, bRepeat, bSrgb, nPX + 1, nPY + 1 ), nFX );
        TColor<T> oUpper = Add( oTop, oTopRight );
        TColor<T> oLower = Add( oBottom, oBottomRight );

        return Add( Scale( oUpper, (T)1.0 - nFY ), Scale( oLower, nFY ) );
    }
}

#endif // RAY_SHARED_TEXTURES_H
