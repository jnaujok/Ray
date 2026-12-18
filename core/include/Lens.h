/*************************************************************************
*   CLens                                                                *
*                                                                        *
*   A real camera lens: a series of spherical glass surfaces, traced     *
*   one after another from the sensor out to the scene. Rays that hit    *
*   the barrel or the aperture stop are blocked, which gives natural     *
*   vignetting and depth of field, and the spherical surfaces give the   *
*   lens's own aberrations and distortion.                               *
*                                                                        *
*   A surface can also be aspheric: a conic and even polynomial terms    *
*   on top of its radius (sag = c r^2 / (1 + sqrt(1 - (1 + k) c^2 r^2))  *
*   + A4 r^4 + ... + A12 r^12), met by Newton's method from the sphere.  *
*                                                                        *
*   Or cylindrical: curved across x only (or y only) and straight along *
*   the other, as anamorphic lenses are. A lens with a cylinder squeezes *
*   the picture one way; the image is stretched back on output (its      *
*   pixels are as tall as the squeeze), and the exit pupil is found for  *
*   a grid of the sensor rather than rings round its center.             *
*                                                                        *
*   An afocal attachment (a built-in one: an anamorphic, or a wide-angle *
*   adapter) can go in front of the lens, a gap in front of its first    *
*   surface. An anamorphic attachment focuses with the lens: the gap in  *
*   it that its focus ring moves is set so both its planes are sharp at  *
*   the focus distance.                                                  *
*                                                                        *
*   A lens prescription lists the surfaces from the front (the scene     *
*   side) to the back, as lens patents do. Each surface has:             *
*                                                                        *
*       radius      of curvature in mm; positive when the center of      *
*                   curvature is behind the surface (toward the sensor); *
*                   0 for a flat surface                                 *
*       thickness   distance along the axis to the next surface, in mm   *
*                   (the last surface's is ignored: the sensor's place   *
*                   is worked out by focusing)                           *
*       ior         index of refraction of what follows the surface      *
*                   (1 for air)                                          *
*       aperture    the surface's semi-aperture: its radius in mm, past  *
*                   which a ray hits the barrel                          *
*       stop        whether this is the aperture stop (flat); its        *
*                   opening follows the f-number                         *
*       abbe        the Abbe number of the glass that follows (0: no     *
*                   dispersion)                                          *
*       glass       or a crystal or glass by name, traced with its own   *
*                   Sellmeier formula: fused silica, calcium fluoride or *
*                   one of a set of Schott glasses (which keep their     *
*                   real partial dispersions, as apochromats need)       *
*                                                                        *
*   Chromatic aberration: glass bends short wavelengths more than long   *
*   ones. With Abbe numbers, each glass's index is fitted to a Cauchy    *
*   curve, n = A + B / wavelength^2, through its index at the d line and *
*   its Abbe number, and the red, green and blue channels are traced at  *
*   the C (656.3 nm), d (587.6 nm) and F (486.1 nm) lines. Green is the  *
*   index as given, so focus and exposure are worked out for it.         *
*                                                                        *
*   In the lens's own frame, in millimeters, the front surface is at     *
*   z = 0 and light travels toward +z, to the sensor. The camera puts    *
*   the front surface at its position, looking at its look-at point.     *
*                                                                        *
*   Each ray goes from a point on the sensor (the image is upside down   *
*   and mirrored there, as in a real camera) to a point on the rear      *
*   element. The camera picks that point from where the ray falls in its *
*   pixel, shifted by a hash of the pixel and the seed, so a sampler     *
*   that spreads its rays evenly over each pixel spreads them evenly     *
*   over the lens too, and the same scene always gives the same image.   *
*   One ray a pixel is grainy: use a sampler that traces many, evenly    *
*   weighted ("stratified").                                             *
*                                                                        *
*   Exposure is set so the center of the image is as bright as it would  *
*   be through a pinhole: the share of rays the lens lets through at the *
*   center of the sensor is worked out when the lens is prepared, and    *
*   pixels are scaled by its inverse.                                    *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __LENS_H__
#define __LENS_H__

#include "Globals.h"
#include "LensPlan.h"
#include "SharedLens.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CLens
{
        friend class CFlarePass;
        friend class CLensFlare;
    public:
            // Coatings: none (the lens is ideal: nothing reflects, the
            // default, as before), uncoated glass (Fresnel's 4 to 6%), a
            // single quarter-wave layer of magnesium fluoride (tuned to 550
            // nm, so it reflects violet and red more: the purple ghosts of
            // 1950s lenses), and a modern multicoat (0.3%).
        enum ECoating { COATING_NONE = 0, COATING_UNCOATED = 1, COATING_SINGLE = 2, COATING_MULTI = 3 };
        static const char      *CoatingName( int nCoating );
            // A surface's shape: turned about the axis (the default), or a
            // cylinder curved in the x-z plane only (straight along y) or in
            // the y-z plane only.
        enum ECylinder { CYLINDER_NONE = 0, CYLINDER_X = 1, CYLINDER_Y = 2 };

        struct SSurface
        {
            FLT                 nRadius;
            FLT                 nThickness;
            FLT                 nIor;
            FLT                 nAperture;
            BOOL                bStop;
            FLT                 nAbbe;          // 0: the glass doesn't disperse
            int                 nGlass;         // a Sellmeier glass (GLASS_*), or 0 for nIor and nAbbe
                // An aspheric surface: its conic constant and the even
                // polynomial terms A4, A6, A8, A10, A12 on top of the conic.
                // All 0: the sphere of nRadius.
            FLT                 nConic;
            FLT                 anAspheric[ 5 ];
            int                 nCylinder;      // ECylinder
        };
            /// Whether a surface is aspheric (has a conic or polynomial term).
        static BOOL             IsAspheric( const SSurface &oSurface );
            /// An aspheric surface's sag (its depth behind the vertex plane)
            /// at r^2 from the axis, and its slope d(sag)/d(r^2) in pnSlope;
            /// FALSE past where its conic exists.
        static BOOL             AsphereSag( const SSurface &oSurface, FLT nR2, FLT &nSag, FLT *pnSlope = NULL );

            // Glasses traced with their Sellmeier formulas.
            // The crystals, then the Schott glasses of the table in Lens.cpp
            // (GlassByName finds them by name: "n-bk7", "f2", ...).
        enum EGlass { GLASS_NONE = 0, GLASS_FUSED_SILICA = 1, GLASS_CALCIUM_FLUORIDE = 2 };
            /// How many named glasses there are (numbered from 1).
        static int              GlassCount( void );
            /// What a glass is ("borosilicate crown 517/642"), or NULL.
        static const char      *GlassNote( int nGlass );

            /// A Sellmeier glass's index at a wavelength in micrometers.
        static FLT              SellmeierIndex( int nGlass, FLT nMicrometers );
            /// A glass's name in scene files ("fused-silica"), or NULL.
        static const char      *GlassName( int nGlass );
            /// The glass of that name, or GLASS_NONE.
        static int              GlassByName( const std::string &strName );

            // An exit pupil: an ellipse on the rear element (in mm, for a
            // point of the sensor on the +x axis) around everywhere rays get
            // through.
        struct SPupil
        {
            FLT                 nCenterX;
            FLT                 nCenterY;
            FLT                 nHalfX;             // the ellipse's half widths
            FLT                 nHalfY;
            BOOL                bOpen;              // FALSE: no light gets through at all
        };

            // The channel a ray is traced in: every channel at the d line, or
            // one of red, green and blue at its own wavelength, or (with
            // spectral dispersion) a single wavelength: CHANNEL_SPECTRAL plus
            // the wavelength in hundredths of a nanometer.
        enum EChannel { CHANNEL_ALL = 0, CHANNEL_RED = 1, CHANNEL_GREEN = 2, CHANNEL_BLUE = 3, CHANNEL_SPECTRAL = 0x10000 };

            /// The channel for a single wavelength, in nanometers.
        static int              WavelengthChannel( FLT nNanometers );
            /// Whether a channel is a single wavelength.
        static BOOL             IsSpectral( int nChannel ) { return ( nChannel >= CHANNEL_SPECTRAL ) ? TRUE : FALSE; }
            /// A single-wavelength channel's wavelength, in nanometers.
        static FLT              ChannelWavelength( int nChannel ) { return ( nChannel - CHANNEL_SPECTRAL ) / 100.0; }
            /// The index at a wavelength (in micrometers) of a glass with
            /// index nIor at the d line and Abbe number nAbbe, from the Cauchy
            /// curve through both.
        static FLT              IndexAt( FLT nIor, FLT nAbbe, FLT nMicrometers );

            // One entry of the table of lenses that can be named in a scene.
        struct SPrescription
        {
            const char         *strName;
            const char         *strDescription;
            const SSurface     *aoSurfaces;
            int                 nSurfaces;
        };
            // One entry of the table of afocal attachments: the surfaces
            // (the last one's thickness is the gap the lens gives), and the
            // surface whose thickness its focus ring changes (-1: none).
        struct SAttachment
        {
            const char         *strName;
            const char         *strDescription;
            const SSurface     *aoSurfaces;
            int                 nSurfaces;
            int                 nFocusSurface;
        };
            // One entry of the table of zoom lenses: a prescription whose
            // surface nGap's thickness (the air between its groups) moves
            // with the focal length, from nShortest to nLongest mm. The
            // prescription's own thickness is where it rests without one.
        struct SZoom
        {
            const char         *strPrescription;
            int                 nGap;
            FLT                 nShortest;
            FLT                 nLongest;
        };

            // A view camera's movements (see m_oMovements).
        struct SMovements
        {
            FLT                 nRise = 0.0;
            FLT                 nShift = 0.0;
            FLT                 nTilt = 0.0;
            FLT                 nSwing = 0.0;
            FLT                 nBackTilt = 0.0;
            FLT                 nBackSwing = 0.0;
            BOOL                Any( void ) const
            {
                return ( nRise != 0.0 || nShift != 0.0 || nTilt != 0.0 || nSwing != 0.0 ||
                         nBackTilt != 0.0 || nBackSwing != 0.0 ) ? TRUE : FALSE;
            }
        };

            // Lens flare traced from the lights (see LensFlare.h): the most
            // rays a side of each ghost's grid, wavelengths traced, photons for the
            // veil from each light (0: none), the barrel's black (its
            // diffuse reflectance) and its gloss (the share of the paint's
            // Fresnel reflection kept), and how many points of an area
            // light, the sun's disc or a glowing object are traced.
        struct SFlare
        {
            BOOL                bOn = FALSE;
            BOOL                bGhosts = TRUE;
            int                 nGrid = 0;          // 0: as fine as the image needs, up to 512
            int                 nWavelengths = 12;
            int                 nStray = 200000;
            FLT                 nBarrel = 0.04;
            FLT                 nSheen = 0.0;       // the share of the paint's own Fresnel reflection kept (0: flocked)
            int                 nSamples = 4;
        };
    protected:
        std::string             m_strPrescription;  // the built-in lens's name, or empty
        std::vector<SSurface>   m_aoPrime;          // the lens's own surfaces
        std::string             m_strAttachment;    // the attachment in front, or empty
        FLT                     m_nAttachmentGap;   // mm from it to the lens's front surface
        int                     m_nAttachmentSurfaces;
        int                     m_nFocusSurface;    // the surface whose thickness focuses an anamorphic (-1: none)
        const SZoom            *m_pZoom;            // the prescription's zoom entry, or NULL
        FLT                     m_nZoomFocal;       // the focal length a zoom is set to, mm (0: as prescribed)
        FLT                     m_nFocusShift;      // what Prepare adds to that thickness, mm
        std::vector<SSurface>   m_aoSurfaces;       // the attachment's, then the lens's
        BOOL                    m_bAnamorphic;      // some surface is a cylinder
        FLT                     m_nSqueeze;         // the y focal length over the x one (after Prepare)
        FLT                     m_nFNumber;         // 0: wide open
        FLT                     m_nFocusDistance;   // in scene units from the front surface; 0: the look-at point
        FLT                     m_nSensorWidth;     // mm
        FLT                     m_nMillimetersPerUnit;
        int                     m_nSeed;
        BOOL                    m_bChromatic;       // trace the channels apart, if any glass disperses
            // The iris: how many blades close the stop (0: a round opening),
            // how far their edges bow out toward a circle (0 straight, 1
            // round) and how far the polygon is turned (degrees).
        int                     m_nBlades;
        FLT                     m_nBladeRounding;
        FLT                     m_nBladeRotation;
        BOOL                    m_bBladed;          // the blades shape the opening (stopped down; set by Prepare)
            // The coating on every glass surface (ECoating), and the share
            // of rays traced as ghosts (0: none).
        int                     m_nCoating;
        FLT                     m_nGhosts;
        SFlare                  m_oFlare;
            // The surfaces that reflect, each pair of which makes a ghost
            // (worked out by Prepare), and the transmission of every surface
            // together at the d line (the T-stop is f / sqrt of it).
        std::vector<int>        m_anReflecting;
        FLT                     m_nTransmission;
            // Movements, as on a view camera: the front standard (the lens)
            // raised and shifted (mm), tilted forward and swung right
            // (degrees), and the back (the film) tilted and swung (degrees);
            // the bellows drawn out a set distance past infinity focus (mm,
            // with m_bExtension), and film curved toward the lens (its
            // radius, mm; 0 flat).
        SMovements              m_oMovements;
        BOOL                    m_bExtension;
        FLT                     m_nExtension;
        FLT                     m_nFilmRadius;
            // A filter behind the lens: a plate of glass (or gelatin) this
            // thick (mm; 0: none), this far behind the rear element.
        FLT                     m_nPlateThickness;
        FLT                     m_nPlateGap;
        std::string             m_strPlateGlass;
        int                     m_nPlateSurfaces;   // 2 if the plate is in m_aoSurfaces
            // Worked out by Prepare from them: whether the film or lens is
            // moved off the plain layout, each standard's turn (row by row),
            // the point the lens turns round, how far film points stray
            // from the film plane along the axis, and the bellows factor.
        BOOL                    m_bMoved;
        FLT                     m_anFrontTurn[ 9 ];
        FLT                     m_anBackTurn[ 9 ];
        FLT                     m_nPivotZ;
        FLT                     m_nFilmSpread;
        FLT                     m_nBellows;
        FLT                     m_nImageCircle;     // mm across where light stops reaching the film (0: past the tables' reach)

            // Worked out by Prepare().
        std::vector<FLT>        m_anVertexZ;        // each surface's place on the axis
            // What follows each surface (from -1, the air in front) in each
            // channel, worked out once by Prepare: IorAt is in every step of
            // every ray through the lens.
        std::vector<FLT>        m_anIorTable[ 4 ];
        FLT                     m_nFocalLength;
        FLT                     m_nWideOpen;        // the smallest f-number
        FLT                     m_nStopRadius;      // the stop's opening at the f-number
        FLT                     m_nSensorZ;
        FLT                     m_nFocusedAt;       // the focus distance used, in scene units
        FLT                     m_nExposure;
        BOOL                    m_bPrepared;

            // The exit pupil: for sensor points in each ring out from the
            // center, an ellipse on the rear element (in mm, for a point on
            // the +x axis) around everywhere rays get through. Rays are aimed
            // only inside it.
            // The exit pupil for each ring of the sensor, and the share of
            // rays aimed at the rear element that get through at each ring's
            // edges in each channel traced. Prepare works them out (on every
            // core) unless the scene file brought them for the same lens
            // setup; they go into the scene, so tasks never work them out.
        struct STables
        {
                // Rings out from the center, or for an anamorphic lens a grid
                // of cells over a quarter of the sensor (x and y from 0),
                // PUPIL_CELLS a side, row by row; the shares are then at the
                // cells' corners.
            std::vector<SPupil> aoRings;
            std::vector<FLT>    anPass[ 4 ];        // by channel; empty if not traced
        };
        std::shared_ptr<const STables> m_pTables;
        std::string             m_strTablesKey;     // what m_pTables were worked out for
        std::shared_ptr<const STables> m_pLoadedTables; // from the scene file, until Prepare checks them
        std::string             m_strLoadedKey;
        FLT                     m_nPupilReach;      // the sensor radius the rings cover, in mm

            /// What the tables depend on (the surfaces, stop, sensor and
            /// channels), as a short fingerprint.
        std::string             TablesKey( void ) const;
            /// Works out the tables on every core.
        void                    BuildTables( void );
            /// Works out one ring's exit pupil (or one cell's, by its number).
        void                    FindPupil( int nRing, SPupil &oPupil ) const;
            /// The share of rays aimed anywhere on the rear element from a
            /// point nKnot rings out on the sensor (or at grid corner nKnot)
            /// that get through.
        FLT                     FindPass( int nKnot, int nChannel ) const;
            /// The share of the rear element's area that rays from a point
            /// of the film get through: found on a coarse grid, measured on
            /// a fine one over where they do.
        FLT                     PassShare( FLT nSensorX, FLT nSensorY, FLT nSensorZ, int nChannel ) const;
            /// Puts the attachment's surfaces in front of the lens's.
        void                    Combine( void );
            /// Where each surface's vertex is, with the focus shift.
        void                    PlaceVertices( void );

            // The surface rays from the sensor are aimed at: the last
            // curved one or the stop, so a flat plate in front of the film
            // (a Reseau plate) is traced through but not aimed at.
        size_t                  AimIndex( void ) const
        {
            for ( size_t nIndex = m_aoSurfaces.size(); nIndex > 0; nIndex-- )
            {
                if ( m_aoSurfaces[ nIndex - 1 ].nRadius != 0.0 || m_aoSurfaces[ nIndex - 1 ].bStop )
                    return nIndex - 1;
            }
            return m_aoSurfaces.empty() ? 0 : m_aoSurfaces.size() - 1;
        }

            // Takes a ray across surface nIndex, travelling toward the sensor
            // (bForward) or away from it: refracted, or with bReflect
            // reflected (a ghost). FALSE if it misses, is blocked or is
            // totally reflected inside the glass.
            /// The film's point for a place on it (x, y in mm on the film,
            /// before any movement) in the lens frame: curved, turned with
            /// the back and placed against the moved lens.
        void                    FilmPoint( FLT nX, FLT nY, FLT anPoint[ 3 ] ) const;
            /// How far toward the lens curved film is at nRadius mm from its center.
        FLT                     FilmSag( FLT nRadius ) const;
            /// The film and movements as the shared code takes them.
        RayShared::SLensFilm    Film( void ) const;
            // What RayFromStart found for a ray's first try.
        enum EAim { AIM_BLOCKED = -1, AIM_ALONE = 0, AIM_TRACE = 1 };
        struct SAim
        {
            BOOL    bPupil = FALSE;     // aimed through a ring's (or cell's) pupil, else anywhere on the rear element
            int     nRing = 0;
            FLT     nFromCenter = 0.0;
            int     nRow = 0;
            int     nColumn = 0;
            FLT     nAcrossX = 0.0;
            FLT     nAcrossY = 0.0;
            FLT     nShare = 1.0;
        };
            /// RayFrom up to its first trace: the ray aimed (AIM_TRACE), or
            /// AIM_BLOCKED (nothing gets through) or AIM_ALONE (a ghost, or a
            /// first try off the rear element: trace it with RayFrom).
        int                     RayFromStart( const FLT anFilm[ 3 ], FLT nLensU, FLT nLensV, FLT anOrigin[ 3 ], FLT anDirection[ 3 ],
                                              SAim &oAim ) const;
            /// RayFrom's weight for a ray through a ring's pupil.
        FLT                     PassWeight( int nChannel, int nRing, FLT nFromCenter, int nRow, int nColumn, FLT nAcrossX, FLT nAcrossY,
                                            FLT nShare ) const;
            /// A ray from the lens frame to the camera's, for a moved lens.
        void                    ToCameraFrame( FLT anOrigin[ 3 ], FLT anDirection[ 3 ] ) const;
            /// RayFor, from a point in the lens frame.
        BOOL                    RayFrom( const FLT anFilm[ 3 ], FLT nLensU, FLT nLensV, FLT anOrigin[ 3 ], FLT anDirection[ 3 ],
                                         int nChannel, FLT *pnWeight ) const;
            /// Where a ray meets surface nIndex (its sphere, asphere,
            /// cylinder or plane, whatever its aperture), and the normal
            /// there (toward the scene at the vertex). FALSE if it misses.
        BOOL                    Meet( int nIndex, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT anHit[ 3 ],
                                      FLT anNormal[ 3 ] ) const;
        BOOL                    Step( int nIndex, FLT anOrigin[ 3 ], FLT anDirection[ 3 ], BOOL bForward, BOOL bReflect,
                                      FLT nStopRadius, int nChannel, std::vector<FLT> *panPath = NULL ) const;
            // Traces a ghost from the sensor: out to surface nFirst, back off
            // it toward the sensor, off surface nSecond (behind it) toward
            // the scene again, and out. FALSE if it doesn't get out.
        BOOL                    TraceGhost( FLT anOrigin[ 3 ], FLT anDirection[ 3 ], int nFirst, int nSecond, int nChannel ) const;
            // Traces a ray through the surfaces, forward (toward the
            // sensor) or backward. The ray is changed in place; FALSE if it
            // is blocked or totally internally reflected.
        BOOL                    Trace( FLT anOrigin[ 3 ], FLT anDirection[ 3 ], BOOL bForward, FLT nStopRadius,
                                       int nChannel = CHANNEL_ALL, std::vector<FLT> *panPath = NULL ) const;
            // The lens's surfaces for the lane kernels, in the order a ray from
            // the film meets them, for one channel: FALSE if the kernels can't
            // trace it (an aspheric surface, or the blades shaping the stop).
        BOOL                    LanePlan( int nChannel, std::vector<RayLensPlan::SSurface> &aoPlan ) const;
            // Whether a point on the stop's plane (mm from the axis) is inside
            // its opening of radius nStopRadius: a circle, or the blades'
            // polygon of the same area when the lens is stopped down.
        BOOL                    InsideStop( FLT nX, FLT nY, FLT nStopRadius ) const;
            // The index of what follows surface nIndex (or air, for -1) in a channel.
        FLT                     IorAt( int nIndex, int nChannel ) const;
        FLT                     WorkOutIor( int nIndex, int nChannel ) const;
            // Where a paraxial ray from an on-axis point nObjectZ (or from
            // infinity, if bInfinity) crosses the axis behind the lens.
            // In the y-z plane, or with nAxis 0 the x-z plane (they differ
            // through cylinders).
        BOOL                    ImageZ( FLT nObjectZ, BOOL bInfinity, FLT &nImageZ, int nChannel = CHANNEL_ALL, int nAxis = 1 ) const;
            // The focal length in the y-z plane, or with nAxis 0 the x-z
            // plane; 0 if the lens doesn't converge there.
        FLT                     PlaneFocalLength( int nAxis, int nChannel = CHANNEL_ALL ) const;

    public:
                                CLens( void );

        CLens                  *Clone( void ) const { return new CLens( *this ); }

            /// Uses a built-in prescription; FALSE if there is none by that name.
        BOOL                    SetPrescription( const char *strName );
        void                    SetSurfaces( const std::vector<SSurface> &aoSurfaces );
            /// Puts a built-in afocal attachment in front of the lens, nGap mm
            /// in front of its first surface (empty: none). FALSE if there
            /// is none by that name.
        BOOL                    SetAttachment( const char *strName, FLT nGap = 10.0 );
        const std::string      &GetAttachment( void ) const { return m_strAttachment; }
            /// How many of the surfaces are the attachment's (the first ones).
        int                     GetAttachmentSurfaces( void ) const { return m_nAttachmentSurfaces; }
            /// The built-in attachments.
        static const SAttachment *GetAttachments( int &nCount );
            /// The built-in zoom lenses.
        static const SZoom     *GetZooms( int &nCount );
            /// A zoom lens's focal length (mm; 0: as prescribed). Prepare
            /// moves its groups to it.
        const SZoom            *GetZoom( void ) const { return m_pZoom; }
        void                    SetZoomFocalLength( FLT nMillimeters ) { m_nZoomFocal = nMillimeters; m_bPrepared = FALSE; }
        FLT                     GetZoomFocalLength( void ) const { return m_nZoomFocal; }
            /// Whether a surface is a cylinder, and the anamorphic squeeze:
            /// the y focal length over the x one (1 for a round lens; after
            /// Prepare). The picture's pixels are that much taller than wide
            /// on the sensor, so it comes out unsqueezed.
        BOOL                    IsAnamorphic( void ) const { return m_bAnamorphic; }
        FLT                     GetSqueeze( void ) const { return m_nSqueeze; }
        void                    SetFNumber( FLT nFNumber ) { m_nFNumber = nFNumber; m_bPrepared = FALSE; }
        void                    SetFocusDistance( FLT nDistance ) { m_nFocusDistance = nDistance; m_bPrepared = FALSE; }
        void                    SetSensorWidth( FLT nMillimeters ) { m_nSensorWidth = nMillimeters; m_bPrepared = FALSE; }
        FLT                     GetSensorWidth( void ) const { return m_nSensorWidth; }
            /// Movements, bellows extension past infinity focus (mm; it takes
            /// the place of the focus distance) and curved film (radius, mm).
        void                    SetMovements( const SMovements &oMovements ) { m_oMovements = oMovements; m_bPrepared = FALSE; }
        const SMovements       &GetMovements( void ) const { return m_oMovements; }
        void                    SetExtension( FLT nMillimeters ) { m_bExtension = TRUE; m_nExtension = nMillimeters; m_bPrepared = FALSE; }
        void                    SetFilmRadius( FLT nMillimeters ) { m_nFilmRadius = nMillimeters; m_bPrepared = FALSE; }
        FLT                     GetFilmRadius( void ) const { return m_nFilmRadius; }
            /// A filter behind the lens (a camera's rear filter): a flat
            /// plate nThickness mm thick (0: none), nGap mm behind the rear
            /// element, of a named glass or (empty) gelatin, traced as the
            /// last two surfaces.
        void                    SetRearPlate( FLT nThickness, FLT nGap, const std::string &strGlass );
        BOOL                    HasRearPlate( void ) const { return ( m_nPlateSurfaces > 0 ) ? TRUE : FALSE; }
            /// The bellows factor (image distance over focal length; after
            /// Prepare), and the working stop exposure goes by: the T-stop
            /// (the f-number over the root of the coatings' transmission)
            /// times the bellows factor.
        FLT                     GetBellowsFactor( void ) const { return m_nBellows; }
        FLT                     GetWorkingStop( void ) const;
            /// The image circle's diameter in mm, where light stops reaching
            /// the film (0: wider than the tables reach; after Prepare).
        FLT                     GetImageCircle( void ) const { return m_nImageCircle; }
            /// The iris: nBlades straight-edged blades (0 or fewer than 3: a
            /// round opening), their edges bowed by nRounding (0 to 1, 1 a
            /// circle) and the polygon turned by nRotation degrees. The
            /// blades shape the opening only when the lens is stopped down
            /// below its widest f-number; wide open it is round.
            /// The coating on every surface between glass and air (cemented
            /// surfaces reflect by their own small index step), and the
            /// share of camera rays (0 to 0.5) traced as ghosts: light that
            /// reflects off one surface back toward the scene and off an
            /// earlier one toward the film again, as flare round bright
            /// lights. 0 traces none.
        void                    SetCoating( int nCoating, FLT nGhosts = 0.0 )
                                { m_nCoating = nCoating; m_nGhosts = nGhosts; m_bPrepared = FALSE; }
            /// The flare traced from the lights (LensFlare.h); off unless
            /// turned on.
        void                    SetFlare( const SFlare &oFlare ) { m_oFlare = oFlare; }
        const SFlare           &GetFlare( void ) const { return m_oFlare; }
        int                     GetCoating( void ) const { return m_nCoating; }
        FLT                     GetGhosts( void ) const { return m_nGhosts; }
            /// What share of the light surface nIndex reflects, at the
            /// normal, in a channel (by its coating; 0 with none).
        FLT                     Reflectance( int nIndex, int nChannel ) const;
            /// The light the surfaces let through together, at the d line
            /// (after Prepare): the T-stop is the f-number over its root.
        FLT                     GetTransmission( void ) const { return m_nTransmission; }
        void                    SetBlades( int nBlades, FLT nRounding = 0.0, FLT nRotation = 0.0 )
                                { m_nBlades = nBlades; m_nBladeRounding = nRounding; m_nBladeRotation = nRotation; m_bPrepared = FALSE; }
        int                     GetBlades( void ) const { return m_nBlades; }
        FLT                     GetBladeRounding( void ) const { return m_nBladeRounding; }
        FLT                     GetBladeRotation( void ) const { return m_nBladeRotation; }
            /// Whether the blades shape the opening at the f-number (after Prepare).
        BOOL                    IsBladed( void ) const { return m_bBladed; }
            /// The distance from the axis to the stop's edge along the angle
            /// (radians) at a nominal opening nStopRadius, for drawing it.
        FLT                     StopEdge( FLT nAngle, FLT nStopRadius ) const;

            /// Works out the lens's focal length, widest f-number, where the
            /// sensor goes to focus at the focus distance (nDefaultFocus, in
            /// scene units, if none was given), and the exposure. FALSE, with
            /// a reason in strError, if the lens can't be used so.
        BOOL                    Prepare( FLT nDefaultFocus, std::string &strError );
            /// The prepared lens as the shared code traces it (SharedLens.h):
            /// its record (the lens's own numbers), surfaces, exit pupils and
            /// pass tables. FALSE for one it can't (not prepared, or with
            /// ghosts).
        BOOL                    Snapshot( RayShared::SLensRecord &oRecord, std::vector<RayShared::SLensSurface> &aoSurfaces,
                                          std::vector<RayShared::SLensPupil> &aoPupils, std::vector<double> aanPass[ 4 ] ) const;

            /// The ray for a point on the image (nScreenX from -1 at the left
            /// to 1 at the right, nScreenY from -1 at the bottom to 1 at the
            /// top; nAspect is width over height), in the lens frame and in
            /// millimeters, leaving the front of the lens toward the scene.
            /// nLensU and nLensV, from 0 to 1, pick the point on the rear
            /// element: an even spread of them covers, evenly, the part of it
            /// light gets through to that point of the sensor (the exit
            /// pupil). pnWeight, if given, gets the factor the ray's color
            /// counts for: the share of the rear element that part is, so the
            /// image is as bright as sampling all of it. FALSE if the lens
            /// blocks the ray.
            /// RayFor for nRays rays of one channel, their first tries traced
            /// together in SIMD lanes (2026-alpha-0.37.2): each comes out bit
            /// for bit as RayFor makes it (origins and directions three to a
            /// ray; abMade[ i ] what RayFor returns).
        void                    RayForMany( int nRays, const FLT *anScreenX, const FLT *anScreenY, FLT nAspect, const FLT *anLensU,
                                            const FLT *anLensV, int nChannel, FLT *anOrigins, FLT *anDirections, FLT *anWeights,
                                            unsigned char *abMade ) const;
        BOOL                    RayFor( FLT nScreenX, FLT nScreenY, FLT nAspect, FLT nLensU, FLT nLensV,
                                        FLT anOrigin[ 3 ], FLT anDirection[ 3 ], int nChannel = CHANNEL_ALL,
                                        FLT *pnWeight = NULL ) const;
            /// Whether the channels are traced apart: some glass has an Abbe
            /// number, and chromatic aberration isn't turned off.
        BOOL                    IsChromatic( void ) const;
            /// The focal length for a channel's wavelength (after Prepare).
        FLT                     FocalLengthIn( int nChannel ) const;
            /// The index, in a channel, of a glass with index nIor at the d
            /// line and Abbe number nAbbe (0: it doesn't disperse), from a
            /// Cauchy curve through both: red at the C line, green at the d
            /// line (nIor itself), blue at the F line, or a single-wavelength
            /// channel at its own. Dispersive transparent materials use it too.
        static FLT              DispersedIndex( FLT nIor, FLT nAbbe, int nChannel );
        int                     GetSeed( void ) const { return m_nSeed; }

        FLT                     GetFocalLength( void ) const { return m_nFocalLength; }
        FLT                     GetWideOpen( void ) const { return m_nWideOpen; }
        FLT                     GetFNumber( void ) const { return ( m_nFNumber > 0.0 ) ? m_nFNumber : m_nWideOpen; }
        FLT                     GetFocusedAt( void ) const { return m_nFocusedAt; }
            /// From the rear surface to the sensor, in mm.
        FLT                     GetFilmDistance( void ) const;
        FLT                     GetExposure( void ) const { return m_nExposure; }
            /// Whether the exit pupil tables are worked out (after Prepare).
        BOOL                    HasTables( void ) const { return m_pTables ? TRUE : FALSE; }
        FLT                     GetMillimetersPerUnit( void ) const { return m_nMillimetersPerUnit; }
        int                     GetSurfaceCount( void ) const { return (int)m_aoSurfaces.size(); }
            /// A line describing the prepared lens, for raythrower.
        std::string             Describe( void ) const;

        void                    ToJson( IASLib::CObjectNode &oNode ) const;
            /// Reads the lens. With bHasLens (a camera body gave one), the
            /// prescription and surfaces may be left out to keep it.
        BOOL                    FromJson( const IASLib::CJsonNode &oNode, BOOL bHasLens = FALSE );

            /// The built-in lenses.
        static const SPrescription *GetPrescriptions( int &nCount );

            /// The surfaces, as given or from the prescription.
        const std::vector<SSurface> &GetSurfaces( void ) const { return m_aoSurfaces; }
            // Traces nRays rays from the film out through the lens (as Trace
            // does with bForward FALSE and the stop's own radius), their
            // origins and directions in arrays, changed in place; abPassed[ i ]
            // is 1 for each that gets out. Several at once in SIMD lanes
            // (RaySimd::Active), each exactly as Trace would trace it.
        void                    TraceMany( int nRays, FLT *anOX, FLT *anOY, FLT *anOZ, FLT *anDX, FLT *anDY, FLT *anDZ,
                                           int nChannel, unsigned char *abPassed ) const;
            // Traces nRays rays from points across the film to points across
            // the rear element (and a few odd ones: along the axis, at the
            // rear element's very edge, with no direction) at each SIMD
            // level this CPU runs and one at a time, and counts the rays
            // whose results differ in any bit; nPassed is how many got out.
            // For the tests: every level must trace exactly as Trace does.
        int                     CheckLanes( int nRays, int nChannel, int &nPassed ) const;
            // Prints where a ray's lane trace first parts from Step's (CheckLanes).
        void                    LaneDiagnosis( const void *pRays, int nRay, int nChannel ) const;
            /// Where surface nIndex's vertex is on the axis, in mm from the
            /// front vertex (after Prepare).
        FLT                     GetVertexZ( int nIndex ) const { return m_anVertexZ[ (size_t)nIndex ]; }
            /// Where the sensor is on the axis, in mm (after Prepare).
        FLT                     GetSensorZ( void ) const { return m_nSensorZ; }
            /// The stop's opening at the f-number, in mm (after Prepare).
        FLT                     GetStopRadius( void ) const { return m_nStopRadius; }
            /// The index of what follows surface nIndex (-1: the air in
            /// front) at the d line, and its Abbe number (0 for air), for
            /// building the lens's glass (after Prepare).
        void                    GlassAfter( int nIndex, FLT &nIndexD, FLT &nAbbe ) const;
            /// Traces a ray from in front of the lens to the sensor plane
            /// (after Prepare), in the lens frame and in mm, at the f-number,
            /// in a channel (CHANNEL_ALL, a color, or a spectral one). The
            /// point where it meets each surface, then the sensor plane, go
            /// into anPoints as x, y, z. FALSE if the lens blocks it.
        BOOL                    TracePath( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], int nChannel,
                                           std::vector<FLT> &anPoints ) const;
};

#endif // __LENS_H__
