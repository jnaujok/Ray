/*************************************************************************
*   RayWind                                                              *
*                                                                        *
*   The eddies of a gusting wind, for what is worked out in it when a    *
*   scene loads: cloth and moving fur.                                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __WIND_NOISE_H__
#define __WIND_NOISE_H__

#include <cmath>
#include <cstdint>

namespace RayWind
{
        // Smooth noise from -1 to 1 (gradient noise on a lattice of hashed
        // directions), the same on every machine.
    inline uint32_t Hash( int32_t nX, int32_t nY, int32_t nZ, uint32_t nSeed )
    {
        uint32_t n = (uint32_t)nX * 0x8da6b343u ^ (uint32_t)nY * 0xd8163841u ^ (uint32_t)nZ * 0xcb1ab31fu ^ nSeed * 0x9e3779b9u;

        n ^= n >> 15;
        n *= 0x2c1b3c6du;
        n ^= n >> 12;
        n *= 0x297a2d39u;
        n ^= n >> 15;
        return n;
    }

    inline double Gradient( uint32_t nHash, double nX, double nY, double nZ )
    {
            // One of the twelve edge directions of a cube.
        switch ( nHash % 12u )
        {
            case 0:  return  nX + nY;
            case 1:  return -nX + nY;
            case 2:  return  nX - nY;
            case 3:  return -nX - nY;
            case 4:  return  nX + nZ;
            case 5:  return -nX + nZ;
            case 6:  return  nX - nZ;
            case 7:  return -nX - nZ;
            case 8:  return  nY + nZ;
            case 9:  return -nY + nZ;
            case 10: return  nY - nZ;
            default: return -nY - nZ;
        }
    }

    inline double Fade( double t ) { return t * t * t * ( t * ( t * 6.0 - 15.0 ) + 10.0 ); }

    inline double Noise( double nX, double nY, double nZ, uint32_t nSeed )
    {
        double  nFloorX = std::floor( nX ), nFloorY = std::floor( nY ), nFloorZ = std::floor( nZ );
        int32_t nCellX = (int32_t)nFloorX, nCellY = (int32_t)nFloorY, nCellZ = (int32_t)nFloorZ;
        double  fx = nX - nFloorX, fy = nY - nFloorY, fz = nZ - nFloorZ;
        double  u = Fade( fx ), v = Fade( fy ), w = Fade( fz );
        double  anCorner[ 8 ];

        for ( int n = 0; n < 8; n++ )
        {
            int dx = n & 1, dy = ( n >> 1 ) & 1, dz = ( n >> 2 ) & 1;

            anCorner[ n ] = Gradient( Hash( nCellX + dx, nCellY + dy, nCellZ + dz, nSeed ), fx - dx, fy - dy, fz - dz );
        }

        double x00 = anCorner[ 0 ] + u * ( anCorner[ 1 ] - anCorner[ 0 ] );
        double x10 = anCorner[ 2 ] + u * ( anCorner[ 3 ] - anCorner[ 2 ] );
        double x01 = anCorner[ 4 ] + u * ( anCorner[ 5 ] - anCorner[ 4 ] );
        double x11 = anCorner[ 6 ] + u * ( anCorner[ 7 ] - anCorner[ 6 ] );
        double y0 = x00 + v * ( x10 - x00 );
        double y1 = x01 + v * ( x11 - x01 );

        return y0 + w * ( y1 - y0 );
    }
}

#endif // __WIND_NOISE_H__
