/*************************************************************************
*   CNeon                                                                *
*                                                                        *
*   A neon tube ("type": "neon"): a glowing tube bent along a path, as   *
*   a sign maker bends glass, that lights the scene. It is a sweep (see  *
*   Sweep.h: "path", "smooth", "closed", "radius", "segments", "steps",  *
*   "capped") wearing a glow material of its "color" and "intensity"     *
*   (default 1), whose light reaches the scene through "samples" shadow  *
*   rays (default 8; 0: it glows but lights nothing directly), aimed     *
*   along the tube as a line of light. "edge" (default 0.5) dims it      *
*   toward its sides, as the gas inside is seen through less of itself   *
*   there. In haze that scatters light (Haze.h) it glows into the air    *
*   round it.                                                            *
*                                                                        *
*   For a glowing tube with other materials too, use a sweep with a      *
*   glow material.                                                       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __NEON_H__
#define __NEON_H__

#include "Sweep.h"

class CGlowMaterial;

class CNeon : public CSweep
{
    protected:
        CGlowMaterial          *m_pGlow;            // its one material, which the object owns

    public:
                                DYNAMIC_OBJECTS( CNeon );

                                CNeon( void );
        virtual                ~CNeon( void );
};

#endif // __NEON_H__
