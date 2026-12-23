/*************************************************************************
*   CRay                                                                 *
*                                                                        *
*       This class defines a single ray to be cast into the scene. A ray *
* consists of a direction (the i, j, k values) and a starting point (the *
* x, y, z values). It also has the time of closest intersection stored   *
* in it to make the depth queueing of rays much simpler since we are     *
* only ever worried about the closest intersection with the ray.         *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __RAYS_H__
#define __RAYS_H__

#include <stdint.h>

class CScene;
class CVector;
class CObjects;

    // What an object found where a ray hit it, kept on the ray for shading
    // that ray (CRay::RecordHit): the part it hit (a csg's shape, a moving
    // object's copy, a lens cutaway's part), the mesh face or patch, whether
    // the part's normal is turned inside out, the part being shaded now (set
    // while the object shades), and a few numbers of its own (a patch's u, v
    // and the point).
struct SRayHit
{
    const CObjects *pObject;    // whose record it is
    CObjects       *pPart;
    CObjects       *pShade;
    int             nIndex;
    int             bFlip;
    double          anValue[ 5 ];
    SRayHit        *pNext;      // the record before it on the ray (NULL: the oldest)
};

class CRay
{
    protected:
        FLT             m_nI;
        FLT             m_nJ;
        FLT             m_nK;
        FLT             m_nX;
        FLT             m_nY;
        FLT             m_nZ;
        FLT             m_nT;
        FLT             m_nInfluence;
            // What a primary ray's color counts for: a lens sampling only
            // part of its rear element scales by the share it samples.
        FLT             m_nWeight;
        long            m_nPixelX;
        long            m_nPixelY;
        long            m_nDepth;
            // Where on the image a primary ray was made for (not sent to
            // engines; the master uses it to remake the ray per channel).
        FLT             m_nImageX;
        FLT             m_nImageY;
            // The transparent object the ray is travelling through, or NULL
            // (outside everything). Set where a ray goes into or out of
            // glass, so the far side knows how far it went inside.
        const CObjects *m_pInside;
            // Where the primary ray fell in its pixel (each 0 up to 1), and a
            // key made from the pixel and the bounces since: rough surfaces
            // and area lights pick their directions and points from these
            // (SamplePoint), so rays spread evenly over a pixel spread evenly
            // over them too.
        FLT             m_nSampleU;
        FLT             m_nSampleV;
        uint64_t        m_nSampleKey;
            // Which of its pixel's samples the primary ray was (0 up to
            // m_nSampleCount), when the sampler says (SetSampleIndex); a count
            // of 0 means it didn't. Spectral dispersion spreads a pixel's
            // wavelengths over the range by it (WavelengthOffset).
        uint32_t        m_nSampleIndex;
        uint32_t        m_nSampleCount;
            // The wavelength the ray is traced at (CLens::EChannel): 0, every
            // channel at once, or one of red, green and blue. A chromatic
            // lens makes rays in one channel; dispersive glass splits a ray
            // in every channel into three. Rays made from it keep it.
        int             m_nChannel;
            // How many diffuse bounces of gathered light (CObjects::
            // IndirectShade) the ray is from the camera, and whether it is
            // one of those gathering rays: a surface it hits sends back only
            // the light it scatters diffusely, not its reflections.
        int             m_nBounce;
        BOOL            m_bGather;
            // Whether the ray only asks what the surface it meets glows (a
            // shadow ray toward a glowing object): it is shaded with the
            // glowing materials alone, unlit.
        BOOL            m_bGlowOnly;
            // The ray's footprint, a cone for texture filtering: how wide it
            // is where it starts, and how much wider it grows for each unit
            // it travels. A primary ray starts at a point and spreads by one
            // pixel's angle; a ray made from it at a surface (InheritSample)
            // starts as wide as its parent had grown by then. 0 and 0, no
            // footprint, for any other ray.
        FLT             m_nConeWidth;
        FLT             m_nConeSpread;
            // Whether any hit will do (a shadow ray), not the nearest: an
            // object made of pieces may stop at the first it finds.
        BOOL            m_bAnyHit;
            // Whether the ray left a matte surface on a path (the path
            // integrator, CObjects::PathBounce): that surface was already lit
            // by the lights and glowing objects directly, so what it meets of
            // them doesn't count again.
        BOOL            m_bPathDiffuse;
            // The hit records: a stack, the newest on top, each record
            // pointing at the one before it. The records are blocks of this
            // thread's fixed-size heap, so a ray with none carries only a
            // NULL pointer, and pushing or freeing one is a few instructions.
        SRayHit        *m_pHits;
        void            FreeHits( void );

            // Copies every field but the hit records.
        void            CopyRay( const CRay &oSource );

    public:
            /// Replaces the ray's hit records with copies of oSource's.
        void            CopyHits( const CRay &oSource );
            /// Keeps what pObject found where it hit the ray, on top of the
            /// stack. An object records only a hit it reports (nearer than
            /// any the ray met before, since each hit shortens the ray), so
            /// the nearest hit's records are always on top and a later miss
            /// changes nothing. Objects inside others record theirs first, the
            /// outer object last.
        void            RecordHit( const SRayHit &oHit );
            /// pObject's newest record, or NULL.
        SRayHit        *HitOf( const CObjects *pObject );
        const SRayHit  *HitOf( const CObjects *pObject ) const;
            /// The newest record (the top of the stack), or NULL; each
            /// record's pNext is the one before it.
        const SRayHit  *Hits( void ) const { return m_pHits; }
            /// Moves oFrom's records on top of this ray's (a part tested with a
            /// ray of its own, which won): they are relinked, not copied, and
            /// oFrom is left with none.
        void            TakeHits( CRay &oFrom );
            /// Frees every record.
        void            ClearHits( void ) { if ( m_pHits != NULL ) FreeHits(); }
            /// Makes this ray a copy of oSource without its hit records (a ray
            /// to test a part on, which records its own).
        void            SetFrom( const CRay &oSource ) { CopyRay( oSource ); ClearHits(); }
        BOOL            IsAnyHit( void ) const { return m_bAnyHit; }
        void            SetAnyHit( BOOL bAnyHit ) { m_bAnyHit = bAnyHit; }
            /// The ray the scene is shading on this thread (CShadingRay sets
            /// it), or NULL: an object asked about its surface while it is
            /// shaded (its surface coordinates for a texture) finds its hit
            /// record there.
        static CRay    *Shading( void );
        static void     SetShading( CRay *pRay );
    public:
        FLT             GetConeWidth( void ) const { return m_nConeWidth; }
        FLT             GetConeSpread( void ) const { return m_nConeSpread; }
            /// How wide the ray's footprint is at a point along it.
        FLT             FootprintAt( const CVector &oPoint ) const;
        int             GetBounce( void ) const { return m_nBounce; }
        BOOL            IsGather( void ) const { return m_bGather; }
        void            SetGather( int nBounce ) { m_nBounce = nBounce; m_bGather = TRUE; }
        BOOL            IsGlowOnly( void ) const { return m_bGlowOnly; }
        void            SetGlowOnly( BOOL bGlowOnly ) { m_bGlowOnly = bGlowOnly; }
        BOOL            IsPathDiffuse( void ) const { return m_bPathDiffuse; }
        void            SetPathDiffuse( int nBounce ) { m_nBounce = nBounce; m_bPathDiffuse = TRUE; }
        void            EndPathDiffuse( void ) { m_bPathDiffuse = FALSE; }
                        CRay( void );
                        CRay( const CRay &oSource );
               ~CRay( void );
        void            CreateRay( CScene &oScene, int nX, int nY, FLT nInfluence = 1.0 );
        void            CreateRayAt( CScene &oScene, FLT nImageX, FLT nImageY, int nTagX, int nTagY, FLT nInfluence = 1.0,
                                     int nChannel = 0 );
        FLT             GetImageX( void ) const { return m_nImageX; }
        FLT             GetImageY( void ) const { return m_nImageY; }
        void            CreateRay( CVector &oVector, CVector &oOrigin, FLT nInfluence, int nX, int nY );


        CRay           &operator =( const CRay &oSource );
        FLT             GetI(void) {return m_nI;}
        FLT             GetJ(void) {return m_nJ;}
        FLT             GetK(void) {return m_nK;}
        FLT             GetX(void) {return m_nX;}
        FLT             GetY(void) {return m_nY;}
        FLT             GetZ(void) {return m_nZ;}
        FLT             GetT(void) {return m_nT;}
        FLT             GetInfluence( void ) { return m_nInfluence; }
        void            SetInfluence( FLT nInfluence ) { m_nInfluence = nInfluence; }
            /// The factor a primary ray's traced color is multiplied by (1
            /// unless a lens sampled only part of its rear element).
        FLT             GetWeight( void ) const { return m_nWeight; }
        void            SetT( FLT nNewT ) { m_nT = nNewT; }
            // Sets every field (as the wire protocol carries them), with a
            // depth of 0.
        void            Set( FLT nX, FLT nY, FLT nZ, FLT nI, FLT nJ, FLT nK, FLT nT, FLT nInfluence, int nPixelX, int nPixelY );
        int             GetPixelX( void ) { return m_nPixelX; }
        int             GetPixelY( void ) { return m_nPixelY; }
        void            Increment( void ) { m_nDepth++; }
        int             GetDepth( void ) { return m_nDepth; }
        void            SetDepth( int nDepth ) { m_nDepth = nDepth; }
        const CObjects *GetInside( void ) const { return m_pInside; }
        void            SetInside( const CObjects *pInside ) { m_pInside = pInside; }
        int             GetChannel( void ) const { return m_nChannel; }
        void            SetChannel( int nChannel ) { m_nChannel = nChannel; }
            /// A ray made from another at a surface (reflected or refracted)
            /// takes a sample point hashed from its parent's (independent of
            /// it) and a key for the branch.
        void            InheritSample( const CRay &oParent, uint64_t nBranch );
            /// The point of the unit square this ray uses for nPurpose
            /// (RaySampling::EPurpose): its sample point, shifted (wrapping
            /// round) and turned by a hash of its key, its depth and the
            /// purpose. Over a pixel's rays the points stay as evenly spread
            /// as the sampler made them.
        void            SamplePoint( uint64_t nPurpose, FLT &nU, FLT &nV ) const;
            /// Tells the ray which of its pixel's nCount samples it is
            /// (samplers call this after CreateRayAt). Rays made from it
            /// keep it.
        void            SetSampleIndex( int nIndex, int nCount );
        int             GetSampleIndex( void ) const { return (int)m_nSampleIndex; }
        int             GetSampleCount( void ) const { return (int)m_nSampleCount; }
        void            CopySampleIndex( const CRay &oFrom ) { m_nSampleIndex = oFrom.m_nSampleIndex; m_nSampleCount = oFrom.m_nSampleCount; }
            /// Where in each part of the spectrum this ray's wavelengths fall
            /// (0 up to 1; see Spectrum.h). With a sample index, a pixel's
            /// samples take one each of as many equal strata, in an order
            /// shuffled by a hash of the pixel, so the wavelengths spread
            /// evenly over the range and have nothing to do with where in the
            /// pixel each sample falls. Without one, a hash of its sample
            /// point. Always the same for the same ray.
        FLT             WavelengthOffset( void ) const;
            /// When in the shutter a primary ray is traced, for motion blur
            /// (0 when it opens, up to 1): spread over a pixel's samples as
            /// WavelengthOffset spreads wavelengths, in strata of their own
            /// shuffle, so a sample's time has nothing to do with where it
            /// falls in its pixel or its wavelength.
        FLT             ShutterTime( void ) const;
            /// Moves where the ray starts by oMove * nTime (as CreateRayAt
            /// does for a moving camera).
        void            MoveOrigin( const CVector &oMove, FLT nTime );

};

    // Makes a ray the one being shaded for as long as it lives, then puts
    // back the one before (a ray traced while shading another is shaded in
    // turn).
class CShadingRay
{
    private:
        CRay   *m_pBefore;
    public:
        explicit        CShadingRay( CRay &oRay ) : m_pBefore( CRay::Shading() ) { CRay::SetShading( &oRay ); }
                        ~CShadingRay( void ) { CRay::SetShading( m_pBefore ); }
                        CShadingRay( const CShadingRay & ) = delete;
        CShadingRay    &operator =( const CShadingRay & ) = delete;
};

#endif // __RAYS_H__


