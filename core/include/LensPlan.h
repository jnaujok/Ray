/**
 *  LensPlan.h
 *
 *  A lens's surfaces as plain numbers, in the order a ray from the film
 *  meets them, for the lane kernels (core/src/simd/LensKernel.inl) that
 *  trace several rays through a lens at once (2026-alpha-0.37.1). CLens
 *  fills it from its surfaces for one channel; each number is the one
 *  CLens::Step would work out, so a lane traces exactly as Step does.
 *
 *  Plain data only: the kernels are compiled for their own instruction sets
 *  and must share no inline code with the rest of Ray.
 */

#ifndef RAY_LENS_PLAN_H
#define RAY_LENS_PLAN_H

namespace RayLensPlan
{
    enum EKind
    {
        KIND_FLAT = 0,
        KIND_SPHERE = 1,
        KIND_CYLINDER_X = 2,    // curved in x-z (CYLINDER_X)
        KIND_CYLINDER_Y = 3     // curved in y-z
    };

    struct SSurface
    {
        int     nKind;
        double  nVertex;        // the vertex's z
        double  nRadius;
        double  nCenterZ;       // nVertex + nRadius
        double  nRadius2;       // nRadius * nRadius
        double  nLimit2;        // the aperture (or the stop's radius), squared
        double  nEta;           // Snell's ratio for a ray from the film: after / before
    };

    struct SPlan
    {
        int             nSurfaces;
        const SSurface *pSurfaces;  // in the order the ray meets them
    };

        // The smallest distance a lens ray goes to its next surface
        // (Lens.cpp's LENS_EPSILON).
    const double EPSILON = 1e-9;
}

    // Traces nRays rays (origins and directions as structures of arrays,
    // changed in place) through the plan, setting abPassed[ i ] to 1 for
    // each that gets out and 0 for each that is blocked, misses or is
    // totally reflected. One per lane width.
namespace RayLensSse2   { void TraceMany( const RayLensPlan::SPlan &oPlan, int nRays, double *anOX, double *anOY, double *anOZ,
                                          double *anDX, double *anDY, double *anDZ, unsigned char *abPassed ); }
namespace RayLensAvx2   { void TraceMany( const RayLensPlan::SPlan &oPlan, int nRays, double *anOX, double *anOY, double *anOZ,
                                          double *anDX, double *anDY, double *anDZ, unsigned char *abPassed ); }
namespace RayLensAvx512 { void TraceMany( const RayLensPlan::SPlan &oPlan, int nRays, double *anOX, double *anOY, double *anOZ,
                                          double *anDX, double *anDY, double *anDZ, unsigned char *abPassed ); }

#endif
