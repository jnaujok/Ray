/*************************************************************************
*   SharedLens                                                           *
*                                                                        *
*   A real lens's camera rays, shared by the CPU and the GPU (2026-      *
*   alpha-0.38.4.19): where a ray meets a surface (a sphere, an          *
*   asphere, a cylinder or a flat), the aperture stop's blades, the      *
*   bend at the glass, the film's curve and the lens's movements, the    *
*   lens point a pixel's ray is aimed at, the hashed points a blocked    *
*   ray tries next, and the exit pupils' weights. Each is the operation  *
*   CLens and CCamera made, in their order, in double: CLens calls them, *
*   so the CPU's images stay byte for byte.                              *
*                                                                        *
*   Below them, LensCameraRay puts them together for a backend that has  *
*   no CLens (the GPU): a whole camera ray from a lens record, the       *
*   lens's surfaces, pupils and pass tables in plain lists, traced one   *
*   try after another as CLens::RayFor does.                             *
*                                                                        *
*   A surface comes as any struct with CLens::SSurface's numbers         *
*   (nRadius, nAperture, bStop, nConic, anAspheric[ 5 ], nCylinder).     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_LENS_H
#define RAY_SHARED_LENS_H

#include "RayShared.h"

#if !defined( __CUDACC__ )
#include <string.h>
#endif

namespace RayShared
{
    enum
    {
        LENS_CYLINDER_NONE = 0,
        LENS_CYLINDER_X = 1,
        LENS_CYLINDER_Y = 2,
        LENS_PUPIL_RINGS = 64,      // Lens.cpp's PUPIL_RINGS, PUPIL_CELLS and PUPIL_TRIES
        LENS_PUPIL_CELLS = 24,
        LENS_PUPIL_TRIES = 64
    };

        // The smallest distance a lens ray goes to its next surface.
    RAY_HD_INLINE double LensEpsilon( void ) { return 1e-9; }

        /// A double's bits.
    RAY_HD_INLINE uint64_t LensBits( double nValue )
    {
#if defined( __CUDA_ARCH__ )
        return (uint64_t)__double_as_longlong( nValue );
#else
        uint64_t nBits;

        memcpy( &nBits, &nValue, sizeof( nBits ) );
        return nBits;
#endif
    }

        /// SplitMix64's finalizer (Camera.cpp's LensMix), and a number from
        /// 0 up to 1 from its top bits (LensUnit).
    RAY_HD_INLINE uint64_t LensMix( uint64_t nValue )
    {
        nValue += 0x9E3779B97F4A7C15ULL;
        nValue = ( nValue ^ ( nValue >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
        nValue = ( nValue ^ ( nValue >> 27 ) ) * 0x94D049BB133111EBULL;
        return nValue ^ ( nValue >> 31 );
    }

    RAY_HD_INLINE double LensUnit( uint64_t nValue )
    {
        return (double)( nValue >> 11 ) * ( 1.0 / 9007199254740992.0 );
    }

        /// The lens point a ray through (nImageX, nImageY) is aimed at
        /// (CCamera::LensPoint): where it falls in its pixel, shifted by a
        /// hash of the pixel. nBase is the lens's seed, mixed and seeded.
    RAY_HD_INLINE void LensPoint( uint64_t nBase, double nImageX, double nImageY, double &nLensU, double &nLensV )
    {
        double   nPixelX = floor( nImageX );
        double   nPixelY = floor( nImageY );
        uint64_t nHash = LensMix( LensMix( nBase ^ (uint64_t)(int64_t)nPixelX ) ^ (uint64_t)(int64_t)nPixelY );

        nLensU = ( nImageX - nPixelX ) + LensUnit( nHash );
        nLensV = ( nImageY - nPixelY ) + LensUnit( LensMix( nHash ) );
        nLensU -= floor( nLensU );
        nLensV -= floor( nLensV );
    }

        /// The point a blocked ray tries next (Lens.cpp's RetryPoint): a hash
        /// of its lens point and the try.
    RAY_HD_INLINE void LensRetryPoint( double nU, double nV, int nTry, double &nNextU, double &nNextV )
    {
        uint64_t nKey = LensBits( nU ) ^ ( LensBits( nV ) * 0x9E3779B97F4A7C15ull ) ^ ( (uint64_t)nTry << 56 );

        for ( int nRound = 0; nRound < 2; nRound++ )
        {
            nKey += 0x9E3779B97F4A7C15ull;

            uint64_t nMix = nKey;

            nMix = ( nMix ^ ( nMix >> 30 ) ) * 0xBF58476D1CE4E5B9ull;
            nMix = ( nMix ^ ( nMix >> 27 ) ) * 0x94D049BB133111EBull;
            nMix ^= nMix >> 31;
            ( nRound == 0 ? nNextU : nNextV ) = (double)( nMix >> 11 ) / 9007199254740992.0;
        }
    }

        // Newton's step small enough to stop an asphere's search, and a
        // slope past any surface's, by scalar.
    template <class T> RAY_HD_INLINE T LensTolerance( void );
    template <> RAY_HD_INLINE double LensTolerance<double>( void ) { return 1e-12; }
    template <> RAY_HD_INLINE float LensTolerance<float>( void ) { return 2e-6f; }
    template <class T> RAY_HD_INLINE T LensHuge( void );
    template <> RAY_HD_INLINE double LensHuge<double>( void ) { return 1e300; }
    template <> RAY_HD_INLINE float LensHuge<float>( void ) { return 1e30f; }

        /// Shirley and Chiu's concentric map from the unit square to the unit
        /// disc, which keeps an even spread even.
    template <class T>
    RAY_HD_INLINE void LensConcentricDisc( T nU, T nV, T &nX, T &nY )
    {
        T nA = ( (T)2.0 * nU ) - (T)1.0;
        T nB = ( (T)2.0 * nV ) - (T)1.0;
        T nRadius = (T)0.0;
        T nAngle = (T)0.0;

        if ( nA != (T)0.0 || nB != (T)0.0 )
        {
            if ( ( nA * nA ) > ( nB * nB ) )
            {
                nRadius = nA;
                nAngle = ( Pi<T>() / (T)4.0 ) * ( nB / nA );
            }
            else
            {
                nRadius = nB;
                nAngle = ( Pi<T>() / (T)2.0 ) - ( ( Pi<T>() / (T)4.0 ) * ( nA / nB ) );
            }
        }
        nX = nRadius * Cos( nAngle );
        nY = nRadius * Sin( nAngle );
    }

    template <class T>
    RAY_HD_INLINE void LensNormalize( T anVector[ 3 ] )
    {
        T nLength = Sqrt( ( anVector[ 0 ] * anVector[ 0 ] ) + ( anVector[ 1 ] * anVector[ 1 ] ) + ( anVector[ 2 ] * anVector[ 2 ] ) );

        if ( nLength > (T)0.0 )
        {
            anVector[ 0 ] /= nLength;
            anVector[ 1 ] /= nLength;
            anVector[ 2 ] /= nLength;
        }
    }

        /// Whether a surface is aspheric (has a conic or polynomial term).
    template <class TSurface>
    RAY_HD_INLINE bool LensIsAspheric( const TSurface &oSurface )
    {
        if ( oSurface.nConic != 0 )
            return true;
        for ( int nTerm = 0; nTerm < 5; nTerm++ )
        {
            if ( oSurface.anAspheric[ nTerm ] != 0 )
                return true;
        }
        return false;
    }

        /// An aspheric surface's sag at r^2 from the axis, and its slope
        /// d(sag)/d(r^2) in pnSlope; false past where its conic exists.
    template <class T, class TSurface>
    RAY_HD_INLINE bool LensAsphereSag( const TSurface &oSurface, T nR2, T &nSag, T *pnSlope )
    {
        T nC = ( oSurface.nRadius != (T)0.0 ) ? (T)1.0 / oSurface.nRadius : (T)0.0;
        T nK = (T)1.0 + oSurface.nConic;
        T nUnder = (T)1.0 - ( nK * nC * nC * nR2 );

        if ( nUnder < (T)0.0 )
            return false;

        T nRoot = Sqrt( nUnder );
        T nPower = nR2;                    // r^4 for A4, then r^6, ...
        T nSlope = (T)0.0;

            // The conic: c r^2 / ( 1 + root ), whose slope in r^2 is
            // c / ( 2 root ) (the same for every k, as the derivative shows).
        nSag = ( nC * nR2 ) / ( (T)1.0 + nRoot );
        if ( pnSlope )
            nSlope = ( nRoot > (T)0.0 ) ? nC / ( (T)2.0 * nRoot ) : LensHuge<T>();
        for ( int nTerm = 0; nTerm < 5; nTerm++ )
        {
                // A_(2m+4) r^(2m+4) = A (r^2)^(m+2); slope (m+2) A (r^2)^(m+1).
            nSlope += (T)( nTerm + 2 ) * oSurface.anAspheric[ nTerm ] * nPower;
            nPower *= nR2;
            nSag += oSurface.anAspheric[ nTerm ] * nPower;
        }
        if ( pnSlope )
            *pnSlope = nSlope;
        return true;
    }

        /// Where a ray meets a surface whose vertex is at nVertex on the axis
        /// (its sphere, asphere, cylinder or plane, whatever its aperture),
        /// and the normal there (toward the scene at the vertex). False if
        /// it misses.
    template <class T, class TSurface>
    RAY_HD_INLINE bool LensMeet( const TSurface &oSurface, T nVertex, const T anOrigin[ 3 ], const T anDirection[ 3 ],
                                 T anHit[ 3 ], T anNormal[ 3 ] )
    {
        if ( LensIsAspheric( oSurface ) )
        {
                // An asphere: Newton's method on where the ray's depth
                // behind the vertex plane equals the surface's sag, from
                // where it meets the vertex plane.
            if ( anDirection[ 2 ] == (T)0.0 )
                return false;

            T nT = ( nVertex - anOrigin[ 2 ] ) / anDirection[ 2 ];
            bool   bFound = false;

            for ( int nStep = 0; nStep < 40; nStep++ )
            {
                T nX = anOrigin[ 0 ] + ( nT * anDirection[ 0 ] );
                T nY = anOrigin[ 1 ] + ( nT * anDirection[ 1 ] );
                T nZ = anOrigin[ 2 ] + ( nT * anDirection[ 2 ] ) - nVertex;
                T nSag, nSlope;

                if ( ! LensAsphereSag<T>( oSurface, ( nX * nX ) + ( nY * nY ), nSag, &nSlope ) )
                    return false;

                T nMiss = nZ - nSag;
                T nRate = anDirection[ 2 ] - ( nSlope * (T)2.0 * ( ( nX * anDirection[ 0 ] ) + ( nY * anDirection[ 1 ] ) ) );

                if ( nRate == (T)0.0 )
                    return false;

                T nStepT = nMiss / nRate;

                nT -= nStepT;
                if ( Abs( nStepT ) < LensTolerance<T>() * ( (T)1.0 + Abs( nT ) ) )
                {
                    bFound = true;
                    break;
                }
            }
            if ( ! bFound || nT <= (T)LensEpsilon() )
                return false;
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );

            T nSag, nSlope;

            if ( ! LensAsphereSag<T>( oSurface, ( anHit[ 0 ] * anHit[ 0 ] ) + ( anHit[ 1 ] * anHit[ 1 ] ), nSag, &nSlope ) )
                return false;
                // The surface is z = vertex + sag( x^2 + y^2 ); its normal,
                // toward the scene at the vertex, is ( 2 x s', 2 y s', -1 ).
            anNormal[ 0 ] = (T)2.0 * anHit[ 0 ] * nSlope;
            anNormal[ 1 ] = (T)2.0 * anHit[ 1 ] * nSlope;
            anNormal[ 2 ] = -(T)1.0;
            LensNormalize( anNormal );
        }
        else if ( oSurface.nRadius == (T)0.0 )
        {
                // A flat surface.
            if ( anDirection[ 2 ] == (T)0.0 )
                return false;

            T nT = ( nVertex - anOrigin[ 2 ] ) / anDirection[ 2 ];

            if ( nT <= (T)LensEpsilon() )
                return false;
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );
            anNormal[ 0 ] = (T)0.0;
            anNormal[ 1 ] = (T)0.0;
            anNormal[ 2 ] = -(T)1.0;
        }
        else if ( oSurface.nCylinder != LENS_CYLINDER_NONE )
        {
                // A cylinder whose axis runs across the lens (along y for one
                // curved in x-z, along x for one curved in y-z): the circle of
                // its section, met in that plane.
            int    nAcross = ( oSurface.nCylinder == LENS_CYLINDER_X ) ? 0 : 1;
            T nCenterZ = nVertex + oSurface.nRadius;
            T nFromU = anOrigin[ nAcross ];
            T nFromZ = anOrigin[ 2 ] - nCenterZ;
            T nA = ( anDirection[ nAcross ] * anDirection[ nAcross ] ) + ( anDirection[ 2 ] * anDirection[ 2 ] );
            T nB = ( nFromU * anDirection[ nAcross ] ) + ( nFromZ * anDirection[ 2 ] );
            T nC = ( nFromU * nFromU ) + ( nFromZ * nFromZ ) - ( oSurface.nRadius * oSurface.nRadius );
            T nDiscriminant = ( nB * nB ) - ( nA * nC );
            bool   bFound = false;

            if ( nA <= (T)0.0 || nDiscriminant < (T)0.0 )
                return false;

            T anRoots[ 2 ] = { ( -nB - Sqrt( nDiscriminant ) ) / nA, ( -nB + Sqrt( nDiscriminant ) ) / nA };

            for ( int nRoot = 0; nRoot < 2 && ! bFound; nRoot++ )
            {
                T nT = anRoots[ nRoot ];

                if ( nT <= (T)LensEpsilon() )
                    continue;
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );
                if ( ( anHit[ 2 ] - nCenterZ ) * oSurface.nRadius < (T)0.0 )
                    bFound = true;
            }
            if ( ! bFound )
                return false;
            anNormal[ 0 ] = anNormal[ 1 ] = (T)0.0;
            anNormal[ nAcross ] = anHit[ nAcross ] / oSurface.nRadius;
            anNormal[ 2 ] = ( anHit[ 2 ] - nCenterZ ) / oSurface.nRadius;
        }
        else
        {
                // A sphere centered on the axis. Of the two places the ray
                // meets it, the surface is the one on the vertex's side of
                // the center.
            T anCenter[ 3 ] = { (T)0.0, (T)0.0, nVertex + oSurface.nRadius };
            T anFromCenter[ 3 ] = { anOrigin[ 0 ] - anCenter[ 0 ], anOrigin[ 1 ] - anCenter[ 1 ], anOrigin[ 2 ] - anCenter[ 2 ] };
            T nB = ( anFromCenter[ 0 ] * anDirection[ 0 ] ) + ( anFromCenter[ 1 ] * anDirection[ 1 ] ) + ( anFromCenter[ 2 ] * anDirection[ 2 ] );
            T nC = ( anFromCenter[ 0 ] * anFromCenter[ 0 ] ) + ( anFromCenter[ 1 ] * anFromCenter[ 1 ] ) +
                        ( anFromCenter[ 2 ] * anFromCenter[ 2 ] ) - ( oSurface.nRadius * oSurface.nRadius );
            T nDiscriminant = ( nB * nB ) - nC;
            bool   bFound = false;

            if ( nDiscriminant < (T)0.0 )
                return false;

            T anRoots[ 2 ] = { -nB - Sqrt( nDiscriminant ), -nB + Sqrt( nDiscriminant ) };

            for ( int nRoot = 0; nRoot < 2 && ! bFound; nRoot++ )
            {
                T nT = anRoots[ nRoot ];

                if ( nT <= (T)LensEpsilon() )
                    continue;
                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    anHit[ nAxis ] = anOrigin[ nAxis ] + ( nT * anDirection[ nAxis ] );
                if ( ( anHit[ 2 ] - anCenter[ 2 ] ) * oSurface.nRadius < (T)0.0 )
                    bFound = true;
            }
            if ( ! bFound )
                return false;

                // Points toward the scene at the vertex, whatever the sign
                // of the radius.
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anNormal[ nAxis ] = ( anHit[ nAxis ] - anCenter[ nAxis ] ) / oSurface.nRadius;
        }
        return true;
    }

        /// The aperture stop's edge at an angle round the axis (CLens::
        /// StopEdge): its circle, or nBlades' polygon of the circle's area,
        /// its edges bowed toward the circle by nRounding.
    template <class T>
    RAY_HD_INLINE T LensStopEdge( int nBlades, T nRotation, T nRounding, T nAngle, T nStopRadius )
    {
        if ( nBlades < 3 )
            return nStopRadius;

        T nSector = (T)2.0 * Pi<T>() / (T)nBlades;
        T nCorner = nStopRadius * Sqrt( nSector / Sin( nSector ) );
        T nTurned = nAngle - ( nRotation * Pi<T>() / (T)180.0 );
        T nWithin = nTurned - ( nSector * Floor( nTurned / nSector ) ) - ( (T)0.5 * nSector );
        T nEdge = nCorner * Cos( (T)0.5 * nSector ) / Cos( nWithin );

        return nEdge + ( nRounding * ( nStopRadius - nEdge ) );
    }

    template <class T>
    RAY_HD_INLINE bool LensInsideStop( int nBlades, T nRotation, T nRounding, T nX, T nY, T nStopRadius )
    {
        T nSquare = ( nX * nX ) + ( nY * nY );

        if ( nSquare == (T)0.0 )
            return true;

        T nEdge = LensStopEdge<T>( nBlades, nRotation, nRounding, Atan2( nY, nX ), nStopRadius );

        return ( nSquare <= nEdge * nEdge ) ? true : false;
    }

        /// The ray bent at a surface it met at anHit (CLens::Step after the
        /// stop): reflected (a ghost), or refracted with Snell's ratio nEta,
        /// the normal turned against it. False if it is totally reflected
        /// inside the glass.
    template <class T>
    RAY_HD_INLINE bool LensBend( const T anHit[ 3 ], T anNormal[ 3 ], T anOrigin[ 3 ], T anDirection[ 3 ], bool bReflect,
                                 T nEta )
    {
        T nCosIn = -( ( anNormal[ 0 ] * anDirection[ 0 ] ) + ( anNormal[ 1 ] * anDirection[ 1 ] ) + ( anNormal[ 2 ] * anDirection[ 2 ] ) );

        if ( nCosIn < (T)0.0 )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                anNormal[ nAxis ] = -anNormal[ nAxis ];
            nCosIn = -nCosIn;
        }
        if ( bReflect )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                anDirection[ nAxis ] += (T)2.0 * nCosIn * anNormal[ nAxis ];
                anOrigin[ nAxis ] = anHit[ nAxis ];
            }
            LensNormalize( anDirection );
            return true;
        }

        T nSin2Out = nEta * nEta * ( (T)1.0 - ( nCosIn * nCosIn ) );

        if ( nSin2Out > (T)1.0 )
            return false;

        T nCosOut = Sqrt( (T)1.0 - nSin2Out );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anDirection[ nAxis ] = ( nEta * anDirection[ nAxis ] ) + ( ( ( nEta * nCosIn ) - nCosOut ) * anNormal[ nAxis ] );
            anOrigin[ nAxis ] = anHit[ nAxis ];
        }
        LensNormalize( anDirection );
        return true;
    }

        // A lens's film and movements, for LensFilmPoint and LensToCamera.
    template <class T>
    struct TLensFilm
    {
        T  nFilmRadius;        // a curved film's radius (0: flat)
        T  nSensorZ;
        int     bMoved;             // a view camera's movements
        T  anBackTurn[ 9 ];
        T  anFrontTurn[ 9 ];
        T  nShift;
        T  nRise;
        T  nPivotZ;
    };

        /// How far toward the lens curved film is at nRadius mm from its center.
    template <class T>
    RAY_HD_INLINE T LensFilmSag( T nFilmRadius, T nRadius )
    {
        if ( nFilmRadius == (T)0.0 )
            return (T)0.0;

        T nR = Abs( nFilmRadius );
        T nSag = nR - Sqrt( ( nR * nR ) - ( nRadius * nRadius ) );

        return ( nFilmRadius > (T)0.0 ) ? nSag : -nSag;
    }

        /// The film's point for a place on it (x, y in mm, before any
        /// movement) in the lens frame (CLens::FilmPoint).
    template <class T>
    RAY_HD_INLINE void LensFilmPoint( const TLensFilm<T> &oFilm, T nX, T nY, T anPoint[ 3 ] )
    {
        T nZ = ( oFilm.nFilmRadius != (T)0.0 ) ? -LensFilmSag<T>( oFilm.nFilmRadius, Sqrt( ( nX * nX ) + ( nY * nY ) ) ) : (T)0.0;

        if ( ! oFilm.bMoved )
        {
            anPoint[ 0 ] = nX;
            anPoint[ 1 ] = nY;
            anPoint[ 2 ] = ( oFilm.nFilmRadius != (T)0.0 ) ? oFilm.nSensorZ + nZ : oFilm.nSensorZ;
            return;
        }

            // On the back, turned round the film's center; then seen from the
            // lens, which is raised, shifted and turned round its stop.
        T anBody[ 3 ];

        for ( int nRow = 0; nRow < 3; nRow++ )
            anBody[ nRow ] = ( oFilm.anBackTurn[ nRow * 3 ] * nX ) + ( oFilm.anBackTurn[ ( nRow * 3 ) + 1 ] * nY ) +
                             ( oFilm.anBackTurn[ ( nRow * 3 ) + 2 ] * nZ );
        anBody[ 0 ] -= oFilm.nShift;
        anBody[ 1 ] -= oFilm.nRise;
        anBody[ 2 ] += oFilm.nSensorZ - oFilm.nPivotZ;
        for ( int nRow = 0; nRow < 3; nRow++ )
            anPoint[ nRow ] = ( oFilm.anFrontTurn[ nRow ] * anBody[ 0 ] ) + ( oFilm.anFrontTurn[ 3 + nRow ] * anBody[ 1 ] ) +
                              ( oFilm.anFrontTurn[ 6 + nRow ] * anBody[ 2 ] );
        anPoint[ 2 ] += oFilm.nPivotZ;
    }

        /// A ray from the lens frame to the camera's, for a moved lens
        /// (CLens::ToCameraFrame).
    template <class T>
    RAY_HD_INLINE void LensToCamera( const TLensFilm<T> &oFilm, T anOrigin[ 3 ], T anDirection[ 3 ] )
    {
        if ( oFilm.bMoved )
        {
            T anAt[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] - oFilm.nPivotZ };
            T anWay[ 3 ] = { anDirection[ 0 ], anDirection[ 1 ], anDirection[ 2 ] };

            for ( int nRow = 0; nRow < 3; nRow++ )
            {
                anOrigin[ nRow ] = ( oFilm.anFrontTurn[ nRow * 3 ] * anAt[ 0 ] ) + ( oFilm.anFrontTurn[ ( nRow * 3 ) + 1 ] * anAt[ 1 ] ) +
                                   ( oFilm.anFrontTurn[ ( nRow * 3 ) + 2 ] * anAt[ 2 ] );
                anDirection[ nRow ] = ( oFilm.anFrontTurn[ nRow * 3 ] * anWay[ 0 ] ) + ( oFilm.anFrontTurn[ ( nRow * 3 ) + 1 ] * anWay[ 1 ] ) +
                                      ( oFilm.anFrontTurn[ ( nRow * 3 ) + 2 ] * anWay[ 2 ] );
            }
            anOrigin[ 0 ] += oFilm.nShift;
            anOrigin[ 1 ] += oFilm.nRise;
            anOrigin[ 2 ] += oFilm.nPivotZ;
        }
    }

        /// The share of a ring's (or an anamorphic's cell's) rays that get
        /// through, between its edges (CLens::PassWeight): anPass the slot's
        /// table, nPass its length (0: not traced, so 1).
    template <class T>
    RAY_HD_INLINE T LensPassWeight( const T *anPass, int nPass, bool bAnamorphic, T nPupilReach, int nRing, T nFromCenter,
                                         int nRow, int nColumn, T nAcrossX, T nAcrossY, T nShare )
    {
        T nWeight;
        T nAcross = ( ( nFromCenter / nPupilReach ) * LENS_PUPIL_RINGS ) - nRing;

        if ( nPass <= 0 )
            nWeight = (T)1.0;
        else if ( bAnamorphic )
        {
            int nCorner = ( nRow * ( LENS_PUPIL_CELLS + 1 ) ) + nColumn;
            int nAbove = nCorner + LENS_PUPIL_CELLS + 1;

            nWeight = ( ( ( anPass[ nCorner ] * ( (T)1.0 - nAcrossX ) ) + ( anPass[ nCorner + 1 ] * nAcrossX ) ) * ( (T)1.0 - nAcrossY ) ) +
                      ( ( ( anPass[ nAbove ] * ( (T)1.0 - nAcrossX ) ) + ( anPass[ nAbove + 1 ] * nAcrossX ) ) * nAcrossY );
        }
        else
            nWeight = ( anPass[ nRing ] * ( (T)1.0 - nAcross ) ) + ( anPass[ nRing + 1 ] * nAcross );
        if ( nShare != (T)1.0 )
            nWeight *= nShare;
        return nWeight;
    }

    typedef TLensFilm<double> SLensFilm;

    // ---------------------------------------------------------------------
    // A whole camera ray, for a backend without a CLens: in T, double on the
    // host (the CPU's own numbers), float on the GPU.

        // A surface as a backend keeps it: CLens::SSurface's numbers, its
        // vertex, and Snell's ratio for a ray from the film in each of the
        // four channels (all at the d line, red, green, blue).
    template <class T>
    struct TLensSurface
    {
        T       nRadius;
        T       nAperture;
        int     bStop;
        T       nConic;
        T       anAspheric[ 5 ];
        int     nCylinder;
        T       nVertex;
        T       anEta[ 4 ];
    };

    template <class T>
    struct TLensPupil
    {
        T       nCenterX;
        T       nCenterY;
        T       nHalfX;
        T       nHalfY;
        int     bOpen;
    };

        // A lens and its camera: everything CCamera::PrimaryRay works from.
        // Its surfaces, pupils and pass tables are in the backend's lists.
    template <class T>
    struct TLensRecord
    {
        int             nSurfaces;
        int             nAim;           // the surface rays are aimed at (CLens::AimIndex)
        T               nStopRadius;
        int             bBladed;
        int             nBlades;
        T               nBladeRotation;
        T               nBladeRounding;
        int             bAnamorphic;
        T               nSqueeze;
        T               nSensorWidth;
        T               nPupilReach;
        int             nRings;         // its pupils (0: none, or not of the lens's kind)
        int             anPass[ 4 ];    // each channel's pass table's length (0: not traced)
        TLensFilm<T>    oFilm;
        uint64_t        nSeedBase;      // the lens's seed, mixed and seeded (LensPoint)
        int             bMirror;        // a direct positive
        int             bReseau;        // a Reseau plate's crosses
        int             nReseauCount;
        T               nReseauSpacing;
        T               nReseauSize;
        T               nReseauLine;
        T               nScale;         // scene units a millimeter
        T               anPosition[ 3 ];
        T               anRight[ 3 ];
        T               anTop[ 3 ];
        T               anForward[ 3 ];
    };

    typedef TLensSurface<double> SLensSurface;
    typedef TLensPupil<double>   SLensPupil;
    typedef TLensRecord<double>  SLensRecord;

        // A lens record with its lists.
    template <class T>
    struct TLensView
    {
        const TLensRecord<T>   *pLens;
        const TLensSurface<T>  *pSurfaces;
        const TLensPupil<T>    *pPupils;
        const T                *apPass[ 4 ];
    };

        /// The same lens in another scalar (the GPU's float copy).
    template <class T, class TFrom>
    RAY_HD_INLINE TLensFilm<T> LensFilmAs( const TLensFilm<TFrom> &oFrom )
    {
        TLensFilm<T> oTo;

        oTo.nFilmRadius = (T)oFrom.nFilmRadius;
        oTo.nSensorZ = (T)oFrom.nSensorZ;
        oTo.bMoved = oFrom.bMoved;
        for ( int n = 0; n < 9; n++ )
        {
            oTo.anBackTurn[ n ] = (T)oFrom.anBackTurn[ n ];
            oTo.anFrontTurn[ n ] = (T)oFrom.anFrontTurn[ n ];
        }
        oTo.nShift = (T)oFrom.nShift;
        oTo.nRise = (T)oFrom.nRise;
        oTo.nPivotZ = (T)oFrom.nPivotZ;
        return oTo;
    }

    template <class T, class TFrom>
    RAY_HD_INLINE TLensSurface<T> LensSurfaceAs( const TLensSurface<TFrom> &oFrom )
    {
        TLensSurface<T> oTo;

        oTo.nRadius = (T)oFrom.nRadius;
        oTo.nAperture = (T)oFrom.nAperture;
        oTo.bStop = oFrom.bStop;
        oTo.nConic = (T)oFrom.nConic;
        for ( int n = 0; n < 5; n++ )
            oTo.anAspheric[ n ] = (T)oFrom.anAspheric[ n ];
        oTo.nCylinder = oFrom.nCylinder;
        oTo.nVertex = (T)oFrom.nVertex;
        for ( int n = 0; n < 4; n++ )
            oTo.anEta[ n ] = (T)oFrom.anEta[ n ];
        return oTo;
    }

    template <class T, class TFrom>
    RAY_HD_INLINE TLensPupil<T> LensPupilAs( const TLensPupil<TFrom> &oFrom )
    {
        TLensPupil<T> oTo;

        oTo.nCenterX = (T)oFrom.nCenterX;
        oTo.nCenterY = (T)oFrom.nCenterY;
        oTo.nHalfX = (T)oFrom.nHalfX;
        oTo.nHalfY = (T)oFrom.nHalfY;
        oTo.bOpen = oFrom.bOpen;
        return oTo;
    }

    template <class T, class TFrom>
    RAY_HD_INLINE TLensRecord<T> LensRecordAs( const TLensRecord<TFrom> &oFrom )
    {
        TLensRecord<T> oTo;

        oTo.nSurfaces = oFrom.nSurfaces;
        oTo.nAim = oFrom.nAim;
        oTo.nStopRadius = (T)oFrom.nStopRadius;
        oTo.bBladed = oFrom.bBladed;
        oTo.nBlades = oFrom.nBlades;
        oTo.nBladeRotation = (T)oFrom.nBladeRotation;
        oTo.nBladeRounding = (T)oFrom.nBladeRounding;
        oTo.bAnamorphic = oFrom.bAnamorphic;
        oTo.nSqueeze = (T)oFrom.nSqueeze;
        oTo.nSensorWidth = (T)oFrom.nSensorWidth;
        oTo.nPupilReach = (T)oFrom.nPupilReach;
        oTo.nRings = oFrom.nRings;
        for ( int n = 0; n < 4; n++ )
            oTo.anPass[ n ] = oFrom.anPass[ n ];
        oTo.oFilm = LensFilmAs<T>( oFrom.oFilm );
        oTo.nSeedBase = oFrom.nSeedBase;
        oTo.bMirror = oFrom.bMirror;
        oTo.bReseau = oFrom.bReseau;
        oTo.nReseauCount = oFrom.nReseauCount;
        oTo.nReseauSpacing = (T)oFrom.nReseauSpacing;
        oTo.nReseauSize = (T)oFrom.nReseauSize;
        oTo.nReseauLine = (T)oFrom.nReseauLine;
        oTo.nScale = (T)oFrom.nScale;
        for ( int n = 0; n < 3; n++ )
        {
            oTo.anPosition[ n ] = (T)oFrom.anPosition[ n ];
            oTo.anRight[ n ] = (T)oFrom.anRight[ n ];
            oTo.anTop[ n ] = (T)oFrom.anTop[ n ];
            oTo.anForward[ n ] = (T)oFrom.anForward[ n ];
        }
        return oTo;
    }

        /// Whether a film point lies under a Reseau cross (CCamera::OnReseau).
    template <class T>
    RAY_HD_INLINE bool LensOnReseau( const TLensRecord<T> &oLens, T nX, T nY )
    {
        if ( ! oLens.bReseau || oLens.nReseauCount <= 0 )
            return false;

        T   nFirst = (T)-0.5 * (T)( oLens.nReseauCount - 1 ) * oLens.nReseauSpacing;
        T   nArm = (T)0.5 * oLens.nReseauSize;
        T   nLine = (T)0.5 * oLens.nReseauLine;
        int nColumn = (int)Floor( ( ( nX - nFirst ) / oLens.nReseauSpacing ) + (T)0.5 );
        int nRow = (int)Floor( ( ( nY - nFirst ) / oLens.nReseauSpacing ) + (T)0.5 );

        if ( nColumn < 0 || nColumn >= oLens.nReseauCount || nRow < 0 || nRow >= oLens.nReseauCount )
            return false;

        T nDX = Abs( nX - ( nFirst + (T)nColumn * oLens.nReseauSpacing ) );
        T nDY = Abs( nY - ( nFirst + (T)nRow * oLens.nReseauSpacing ) );

        return ( ( nDX <= nArm && nDY <= nLine ) || ( nDY <= nArm && nDX <= nLine ) ) ? true : false;
    }

        /// A ray from the film out through every surface (CLens::Trace,
        /// backward), in channel slot nSlot.
    template <class T>
    RAY_HD_INLINE bool LensTraceOut( const TLensView<T> &oView, T anOrigin[ 3 ], T anDirection[ 3 ], int nSlot )
    {
        const TLensRecord<T> &oLens = *oView.pLens;

        for ( int nIndex = oLens.nSurfaces - 1; nIndex >= 0; nIndex-- )
        {
            const TLensSurface<T> &oSurface = oView.pSurfaces[ nIndex ];
            T                      anHit[ 3 ], anNormal[ 3 ];

            if ( ! LensMeet<T>( oSurface, oSurface.nVertex, anOrigin, anDirection, anHit, anNormal ) )
                return false;
            if ( oSurface.bStop && oLens.bBladed )
            {
                if ( ! LensInsideStop<T>( oLens.nBlades, oLens.nBladeRotation, oLens.nBladeRounding, anHit[ 0 ], anHit[ 1 ], oLens.nStopRadius ) )
                    return false;
            }
            else
            {
                T nLimit = oSurface.bStop ? oLens.nStopRadius : oSurface.nAperture;

                if ( ( ( anHit[ 0 ] * anHit[ 0 ] ) + ( anHit[ 1 ] * anHit[ 1 ] ) ) > ( nLimit * nLimit ) )
                    return false;
            }
            if ( ! LensBend<T>( anHit, anNormal, anOrigin, anDirection, false, oSurface.anEta[ nSlot ] ) )
                return false;
        }
        return true;
    }

        /// CLens::RayFrom for a lens without ghosts: from a film point, aimed
        /// through its ring's exit pupil (tries one after another until one
        /// gets through) or anywhere on the rear element. The lens point
        /// (nLensU, nLensV) stays in double, as the CPU hashes it.
    template <class T>
    RAY_HD_INLINE bool LensRayFrom( const TLensView<T> &oView, const T anFilm[ 3 ], double nLensU, double nLensV, T anOrigin[ 3 ], T anDirection[ 3 ],
                                    int nSlot, T &nWeight )
    {
        const TLensRecord<T>  &oLens = *oView.pLens;
        const TLensSurface<T> &oAim = oView.pSurfaces[ oLens.nAim ];
        T                      nRear = oAim.nAperture;
        T                      nX = (T)0.0;
        T                      nY = (T)0.0;

        anOrigin[ 0 ] = anFilm[ 0 ];
        anOrigin[ 1 ] = anFilm[ 1 ];
        anOrigin[ 2 ] = anFilm[ 2 ];

        T   nFromCenter = Sqrt( ( anOrigin[ 0 ] * anOrigin[ 0 ] ) + ( anOrigin[ 1 ] * anOrigin[ 1 ] ) );
        int nRing = ( oLens.nPupilReach > (T)0.0 ) ? (int)( ( nFromCenter / oLens.nPupilReach ) * (T)LENS_PUPIL_RINGS ) : (int)LENS_PUPIL_RINGS;
        T   nAcrossX = (T)0.0;
        T   nAcrossY = (T)0.0;
        int nColumn = 0;
        int nRow = 0;

        if ( oLens.bAnamorphic )
        {
            T nCellX = ( oLens.nPupilReach > (T)0.0 ) ? ( Abs( anOrigin[ 0 ] ) / oLens.nPupilReach ) * (T)LENS_PUPIL_CELLS : (T)LENS_PUPIL_CELLS;
            T nCellY = ( oLens.nPupilReach > (T)0.0 ) ? ( Abs( anOrigin[ 1 ] ) / oLens.nPupilReach ) * (T)LENS_PUPIL_CELLS : (T)LENS_PUPIL_CELLS;

            nColumn = (int)nCellX;
            nRow = (int)nCellY;
            nAcrossX = nCellX - (T)nColumn;
            nAcrossY = nCellY - (T)nRow;
            nRing = ( nColumn >= LENS_PUPIL_CELLS || nRow >= LENS_PUPIL_CELLS ) ? -1 : ( nRow * LENS_PUPIL_CELLS ) + nColumn;
        }
        if ( nRing < 0 || nRing >= oLens.nRings )
        {
            LensConcentricDisc<T>( (T)nLensU, (T)nLensV, nX, nY );
            nX *= nRear;
            nY *= nRear;
            anDirection[ 0 ] = nX - anOrigin[ 0 ];
            anDirection[ 1 ] = nY - anOrigin[ 1 ];
            anDirection[ 2 ] = oAim.nVertex - anOrigin[ 2 ];
            LensNormalize<T>( anDirection );
            nWeight = (T)1.0;
            return LensTraceOut<T>( oView, anOrigin, anDirection, nSlot );
        }

        const TLensPupil<T> &oPupil = oView.pPupils[ nRing ];

        if ( ! oPupil.bOpen )
            return false;

        T      nCos = ( nFromCenter > (T)0.0 ) ? anOrigin[ 0 ] / nFromCenter : (T)1.0;
        T      nSin = ( nFromCenter > (T)0.0 ) ? anOrigin[ 1 ] / nFromCenter : (T)0.0;
        T      nMirrorX = ( anOrigin[ 0 ] < (T)0.0 ) ? (T)-1.0 : (T)1.0;
        T      nMirrorY = ( anOrigin[ 1 ] < (T)0.0 ) ? (T)-1.0 : (T)1.0;
        double nU = nLensU;
        double nV = nLensV;
        T      anStart[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };

        for ( int nTry = 0; nTry < LENS_PUPIL_TRIES; nTry++ )
        {
            T nDiscX, nDiscY;

            if ( nTry > 0 )
                LensRetryPoint( nLensU, nLensV, nTry, nU, nV );
            LensConcentricDisc<T>( (T)nU, (T)nV, nDiscX, nDiscY );

            T nPupilX = oPupil.nCenterX + ( nDiscX * oPupil.nHalfX );
            T nPupilY = oPupil.nCenterY + ( nDiscY * oPupil.nHalfY );

            if ( oLens.bAnamorphic )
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
                continue;
            anOrigin[ 0 ] = anStart[ 0 ];
            anOrigin[ 1 ] = anStart[ 1 ];
            anOrigin[ 2 ] = anStart[ 2 ];
            anDirection[ 0 ] = nX - anOrigin[ 0 ];
            anDirection[ 1 ] = nY - anOrigin[ 1 ];
            anDirection[ 2 ] = oAim.nVertex - anOrigin[ 2 ];
            LensNormalize<T>( anDirection );
            if ( LensTraceOut<T>( oView, anOrigin, anDirection, nSlot ) )
            {
                nWeight = LensPassWeight<T>( oView.apPass[ nSlot ], oLens.anPass[ nSlot ], oLens.bAnamorphic != 0, oLens.nPupilReach, nRing,
                                             nFromCenter, nRow, nColumn, nAcrossX, nAcrossY, (T)1.0 );
                return true;
            }
        }
        return false;       // nothing got through: black
    }

        /// The camera's ray through image point (nImageX, nImageY) of an
        /// nWidth by nHeight image (CCamera::PrimaryRay through a lens), in
        /// the scene: false (and the camera's place and forward) for one the
        /// lens or a Reseau cross blocks; nWeight what it counts for.
    template <class T>
    RAY_HD_INLINE bool LensCameraRay( const TLensView<T> &oView, double nImageX, double nImageY, double nWidth, double nHeight, int nSlot,
                                      T anOrigin[ 3 ], T anDirection[ 3 ], T &nWeight )
    {
        const TLensRecord<T> &oLens = *oView.pLens;
        T                     nScreenX = (T)( ( ( nImageX * 2.0 ) / nWidth ) - 1.0 );
        T                     nScreenY = (T)( 1.0 - ( ( nImageY * 2.0 ) / nHeight ) );
        T                     nAspect = (T)( nWidth / nHeight );
        double                nLensU, nLensV;
        T                     anAt[ 3 ], anWay[ 3 ];

        nWeight = (T)1.0;
        if ( oLens.bMirror )
            nScreenX = -nScreenX;
        LensPoint( oLens.nSeedBase, nImageX, nImageY, nLensU, nLensV );

        bool bMade = true;

        if ( oLens.bReseau )
        {
            T nHalf = oLens.nSensorWidth * (T)0.5;

            if ( LensOnReseau<T>( oLens, nScreenX * nHalf, nScreenY * nHalf / nAspect ) )
                bMade = false;
        }
        if ( bMade )
        {
            T nHalfWidth = oLens.nSensorWidth / (T)2.0;
            T nHalfHeight = nHalfWidth * oLens.nSqueeze / nAspect;
            T anFilm[ 3 ];

            LensFilmPoint<T>( oLens.oFilm, -nScreenX * nHalfWidth, -nScreenY * nHalfHeight, anFilm );
            bMade = LensRayFrom<T>( oView, anFilm, nLensU, nLensV, anAt, anWay, nSlot, nWeight );
            if ( bMade )
                LensToCamera<T>( oLens.oFilm, anAt, anWay );
        }
        if ( ! bMade )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                anOrigin[ nAxis ] = oLens.anPosition[ nAxis ];
                anDirection[ nAxis ] = oLens.anForward[ nAxis ];
            }
            return false;
        }

            // From the lens frame (mm, light toward +z) to the scene: +z is
            // backward, x right and y up.
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anOrigin[ nAxis ] = oLens.anPosition[ nAxis ] + ( oLens.anRight[ nAxis ] * ( anAt[ 0 ] * oLens.nScale ) );
            anOrigin[ nAxis ] = anOrigin[ nAxis ] + ( oLens.anTop[ nAxis ] * ( anAt[ 1 ] * oLens.nScale ) );
            anOrigin[ nAxis ] = anOrigin[ nAxis ] + ( oLens.anForward[ nAxis ] * ( -anAt[ 2 ] * oLens.nScale ) );
            anDirection[ nAxis ] = ( oLens.anRight[ nAxis ] * anWay[ 0 ] ) + ( oLens.anTop[ nAxis ] * anWay[ 1 ] );
            anDirection[ nAxis ] = anDirection[ nAxis ] + ( oLens.anForward[ nAxis ] * -anWay[ 2 ] );
        }
        LensNormalize<T>( anDirection );
        return true;
    }
}

#endif // RAY_SHARED_LENS_H
