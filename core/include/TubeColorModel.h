/*************************************************************************
*   CTubeColorModel                                                      *
*                                                                        *
*   A television camera tube of the 1950s and 60s, seen on a monochrome  *
*   picture tube: the image orthicon, the vidicon and the Plumbicon.     *
*   Each takes in light through its photosurface's spectral sensitivity  *
*   and turns it into a signal by its own transfer curve: the image      *
*   orthicon's knee, which squeezes the highlights, with the dark halo   *
*   that its target's redistributed electrons leave round them and its   *
*   noisy blacks (its return beam is strongest where the picture is      *
*   darkest); the vidicon's gamma of about 0.65; the Plumbicon's nearly  *
*   straight line. The picture is then scanned in lines (405, 525, 625   *
*   or 819: their active lines, each the average of the image across     *
*   it), each line passed through the system's video bandwidth (a low    *
*   pass that softens and smears noise along it), sharpened by aperture  *
*   correction as studio chains were, and drawn on the screen by a       *
*   Gaussian spot that leaves the lines visible when they are at least   *
*   two pixels apart, in the faintly blue white of a P4 phosphor, with   *
*   the overall gamma of about 1.3 that a studio chain left on screen.   *
*                                                                        *
*   Exposure is a film's: a linear value v gives a signal v * 256 *      *
*   shutter * iso / fStop^2, so 0.18 lit by the sun at f/16 and 1 / iso  *
*   seconds gives 0.18, and peak white is 1. The tubes' speeds are       *
*   their usual equivalents, not measured data.                          *
*                                                                        *
*   The two interlaced fields of a frame differ only for things that     *
*   move between them, and the vidicon's lag and the Plumbicon's comet   *
*   tails only for things that move: none of these is drawn.             *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __TUBECOLORMODEL_H__
#define __TUBECOLORMODEL_H__

#include "ColorModel.h"

#include <string>
#include <vector>

class CTubeColorModel : public CColorModel
{
    public:
        struct STube
        {
            const char *strName;
            const char *strDescription;
            int         nSensitivity;       // RaySpectrum::ESensitivity
            FLT         nIso;               // its usual equivalent speed
            FLT         nGamma;             // signal against light below the knee
            FLT         nKnee;              // where the highlights start to be squeezed (1: none)
            FLT         nHalo;              // the dark halo's strength
            FLT         nHaloRadius;        // its spread, a share of the picture's width
            FLT         nNoise;             // the noise's RMS, a share of peak white
            BOOL        bDarkNoise;         // the noise is greatest in the blacks
            const char *strYear;
        };
        struct SStandard
        {
            int         nLines;             // the system's total lines
            int         nActive;            // the lines that carry the picture
            FLT         nBandwidth;         // video bandwidth, MHz
            FLT         nActiveTime;        // the part of a line that carries the picture, microseconds
            FLT         nField;             // a field's time, seconds
            const char *strWhere;
        };

    protected:
        std::string         m_strTube;
        const STube        *m_pTube;
        int                 m_nLines;
        FLT                 m_nBandwidth;       // 0: the standard's
        FLT                 m_nApertureCorrection;
        FLT                 m_nIso;             // 0: the tube's
        FLT                 m_nShutter;         // 0: the standard's field time
        FLT                 m_nFStop;
        BOOL                m_bLensStop;
        FLT                 m_nWorkingStop;
        FLT                 m_nNoise;           // scale on the tube's noise
        FLT                 m_nHalo;            // scale on its halo
        int                 m_nSeed;
        FLT                 m_anWeights[ 3 ];   // the photosurface's weights on red, green and blue

        const SStandard    &Standard( void ) const;
        FLT                 ExposureFactor( void ) const;
            /// The signal for a linear color before the knee.
        FLT                 Light( const CColor &oColor ) const;
            /// The tube's transfer from light to signal.
        FLT                 Transfer( FLT nLight ) const;
            /// The bytes for a signal, shown on a P4 phosphor.
        void                Show( FLT nSignal, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const;

    public:
                            CTubeColorModel( void );

        virtual CColorModel    *Clone( void ) const { return new CTubeColorModel( *this ); }
        virtual const char     *GetName( void ) const { return "tube"; }

        virtual void            ToRGB( const CColor &oColor, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const;
        virtual BOOL            NeedsWholeImage( void ) const { return TRUE; }
        virtual void            Finish( CImageFile &oImage ) const;
        virtual BOOL            UsesLensStop( void ) const { return m_bLensStop; }
        virtual void            SetWorkingStop( FLT nStop ) { m_nWorkingStop = nStop; }

        virtual void            ToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            FromJson( const IASLib::CJsonNode &oNode );

        BOOL                    SetTube( const char *strName );
        const STube            &GetTube( void ) const { return *m_pTube; }
        void                    SetExposure( FLT nShutter, FLT nFStop ) { m_nShutter = nShutter; m_nFStop = nFStop; }
        void                    SetLines( int nLines ) { m_nLines = nLines; }

            /// The signal a light level gives (the tube's curve and knee).
        FLT                     Signal( FLT nLight ) const { return Transfer( nLight ); }
            /// Scans a picture of signals into nActive lines and draws them
            /// back at nWidth by nHeight: the bandwidth's low pass (its
            /// Gaussian's sigma in pixels along a line), aperture correction
            /// and the spot. Public for the tests.
        static void             Scan( std::vector<FLT> &anSignal, int nWidth, int nHeight, int nActive,
                                      FLT nSigma, FLT nCorrection );

        static const STube     *GetTubes( int &nCount );
        static const SStandard *GetStandards( int &nCount );
};

#endif // __TUBECOLORMODEL_H__
