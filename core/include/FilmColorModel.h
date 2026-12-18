/*************************************************************************
*   CFilmColorModel                                                      *
*                                                                        *
*   Photographic film: turns the linear colors a sampler worked out into *
*   what a slide or print of a real film stock shows. A stock has a      *
*   characteristic curve (density against the logarithm of exposure), a  *
*   spectral sensitivity for each of its layers (one for black and white *
*   film, three for color), grain, and a spread of light in the emulsion *
*   (irradiation, the scatter between the silver grains, and halation,   *
*   the light reflected back from the film base).                        *
*                                                                        *
*   Exposure comes from the film speed, the shutter time and the f-stop: *
*   a linear value v gets exposure v * 256 * shutter * ISO / fStop^2, so *
*   by the "sunny 16" rule (f/16 at 1 / ISO seconds) a value of 0.18     *
*   lands on the stock's mid gray. Ray's lenses keep an image as bright  *
*   as a pinhole whatever their stop, so the film's own fStop sets it.   *
*                                                                        *
*   Grain and the spread need the whole image, so they are applied once  *
*   it is finished (Finish), by whatever made the image: the master for  *
*   threads and networked engines alike. Until then each pixel is shown  *
*   through the curve alone.                                             *
*                                                                        *
*   The stocks are approximations of the Kodak films flown on Apollo,    *
*   from their published speeds and kinds; their curves, grain and       *
*   spread are representative values, not measured data. The renderer's *
*   colors are red, green and blue, so a layer's spectral sensitivity is *
*   a mix of them.                                                       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __FILMCOLORMODEL_H__
#define __FILMCOLORMODEL_H__

#include "ColorModel.h"

#include <string>
#include <vector>

class CFilmColorModel : public CColorModel
{
    public:
            // An instant film's print (2026-alpha-0.29.10): Polaroid's peel-apart
            // and integral films develop in a layer of reagent spread by the
            // camera's rollers, so the picture carries the marks of it, and
            // sits in a frame on the print. Distances are in mm on the print;
            // the image the camera makes covers the whole print, frame and all.
        struct SInstant
        {
            FLT             anMargin[ 4 ];      // the frame round the picture: left, right, top, bottom
            FLT             anFrame[ 3 ];       // the frame's color (linear)
            FLT             anBase[ 3 ];        // the print's white, where no dye lies (linear)
            FLT             anDye[ 3 ];         // a scale on each layer's dye (a color stock's cast)
            int             nPod;               // the edge the reagent is spread from: 0 left, 1 right, 2 top, 3 bottom
            FLT             nUneven;            // the RMS share by which development varies over the picture
            FLT             nStreaks;           // the strength of the rollers' streaks along the spread
            FLT             nMarks;             // how much the reagent's thin edge, opposite the pod, leaves undeveloped
            FLT             nMarkWidth;         // how far in from that edge the marks reach
            FLT             nRagged;            // how far the picture's edge wanders where the reagent stopped
            FLT             anFade[ 3 ];        // each layer's dye lost per decade of age (a share)
            FLT             nStain;             // the yellow stain the print gains per decade (blue density)
        };

            // A film stock.
        struct SStock
        {
            const char     *strName;
            const char     *strDescription;
            BOOL            bColor;             // three layers; FALSE: black and white
            FLT             nIso;
            FLT             anSensitivity[ 3 ][ 3 ];// each layer's response to red, green, blue
            FLT             anGamma[ 3 ];       // each layer's contrast: density per decade of exposure
            FLT             nMinDensity;        // the clear film base (shows as white)
            FLT             nMaxDensity;
            FLT             nMidDensity;        // the density mid gray (0.18) comes out at
            FLT             nGrain;             // RMS density at density 1 through a 48 um aperture
            FLT             nIrradiation;       // the share of light scattered in the emulsion
            FLT             nIrradiationRadius; // its spread (a Gaussian's sigma), in mm
            FLT             nHalation;          // the share reflected back from the base
            FLT             nHalationRadius;    // in mm
            FLT             anHalationTint[ 3 ];// halation's strength in each layer (red, green, blue)
                // Later stocks are exposed through spectral curves instead of
                // anSensitivity (RaySpectrum::ESensitivity; a color stock's
                // layers then take the three color-layer curves).
            int             nSensitivity;
            int             nTone;              // how a black and white image is shown (ETone)
            FLT             nReciprocityTime;   // exposures longer than this (s) lose speed...
            FLT             nSchwarzschild;     // ...as time to this power (Schwarzschild's p)
            const char     *strYear;            // when it came out, for the documentation
            const SInstant *pInstant;           // an instant film's print, or NULL
                // A dye-transfer print's key: a faint neutral silver image
                // (from the green record) under the dyes, deepening shadows
                // and edges, as early Technicolor prints had (0: none).
            FLT             nKey;
        };

            // How a black and white image is shown: a print's toning, or a
            // direct positive's own look (each a color for black and for
            // the clear base, mixed by how much light the image passes).
        enum ETone { TONE_NEUTRAL = 0, TONE_WARM, TONE_SEPIA, TONE_SELENIUM, TONE_PLATINUM, TONE_CYANOTYPE,
                     TONE_ALBUMEN, TONE_DAGUERREOTYPE, TONE_AMBROTYPE, TONE_TINTYPE, TONE_COUNT };
        struct STone
        {
            const char     *strName;
            const char     *strDescription;
            FLT             anDark[ 3 ];        // linear red, green and blue
            FLT             anLight[ 3 ];
        };
        static const STone     *GetTones( int &nCount );

    protected:
        std::string         m_strStock;
        const SStock       *m_pStock;
        FLT                 m_nIso;             // 0: the stock's
        FLT                 m_nShutter;         // seconds
        FLT                 m_nFStop;
        BOOL                m_bLensStop;        // expose at the camera lens's working stop ("fStop": "lens")
        FLT                 m_nWorkingStop;     // that stop, set by the camera
        FLT                 m_nWidth;           // the image's width on the film, in mm
        FLT                 m_nGrain;           // scale on the stock's grain
        FLT                 m_nSpread;          // scale on the stock's irradiation and halation
        int                 m_nSeed;
        int                 m_nTone;            // -1: the stock's
        FLT                 m_nDevelopment;     // scale on the stock's contrast (push or pull)
        BOOL                m_bReciprocity;     // long exposures lose speed
        FLT                 m_aanSensitivity[ 3 ][ 3 ];// each layer's weights on red, green and blue
        FLT                 m_nAge;             // an instant print's age, years
        BOOL                m_bFrame;           // an instant print's frame is drawn
        FLT                 m_nProcessing;      // a scale on an instant print's development marks
            // A remix of a color print's layers (2026-alpha-0.38.4.22.1): a
            // scale on each dye's density over the base (cyan, from the red
            // record; magenta, green; yellow, blue) and on a dye-transfer
            // print's silver key. 1 is the stock's own; 0 leaves a layer out.
        FLT                 m_anDyes[ 3 ];
        FLT                 m_nKeyScale;
            // The lab's processes (2026-alpha-0.38.4.22.2), each off at 0
            // (printer lights at 25, the lab's neutral).
        FLT                 m_nFlash;           // pre-flashing: a uniform exposure, as a share of mid gray's
        FLT                 m_anPrinterLights[ 3 ];// printer lights (red, green, blue), in points (0.025 log exposure each)
        FLT                 m_nBleachBypass;    // silver left in the print, over every density (skip bleach)
        FLT                 m_nEnr;             // silver left in the print's shadows (Technicolor's ENR)
        FLT                 m_nCross;           // cross-processing: a slide film developed as a negative

            /// The lab setting at nIndex (FilmColorModel.cpp's s_aoLab order).
        FLT                *LabSetting( int nIndex );
        FLT                 LabValue( int nIndex ) const;
            /// The exposure factor: 256 * shutter * ISO / fStop^2.
        FLT                 ExposureFactor( void ) const;
            /// Each layer's exposure for a linear color.
        void                LayerExposures( const CColor &oColor, FLT anExposure[ 3 ] ) const;
            /// The bytes for a pixel from its layers' densities.
        void                DensitiesToRGB( const FLT anDensity[ 3 ], BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const;
            /// The linear color a pixel shows from its layers' densities.
        void                DensitiesToLinear( const FLT anDensity[ 3 ], FLT anShown[ 3 ] ) const;
            /// An instant print's densities after its dyes' cast, development
            /// (nDevelop: 1 where it went evenly) and age.
        void                InstantDensities( FLT anDensity[ 3 ], FLT nDevelop ) const;
            /// The share of development an instant print's picture got at a
            /// point (mm from its top left), from the spread of the reagent.
        FLT                 Development( FLT nX, FLT nY, FLT nWidth, FLT nHeight ) const;
            /// Whether a point on the print (mm) lies in the picture, inside
            /// the frame (whose edge the reagent leaves ragged).
        BOOL                InPicture( FLT nX, FLT nY, FLT nWidth, FLT nHeight ) const;

    public:
                            CFilmColorModel( void );

        virtual CColorModel    *Clone( void ) const { return new CFilmColorModel( *this ); }
        virtual const char     *GetName( void ) const { return "film"; }

        virtual void            ToRGB( const CColor &oColor, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const;
        virtual CColor          ToLinear( const CColor &oColor ) const;
        virtual BOOL            NeedsWholeImage( void ) const { return TRUE; }
        virtual void            Finish( CImageFile &oImage ) const;

        virtual void            ToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            FromJson( const IASLib::CJsonNode &oNode );

            /// Uses a stock by name; FALSE if there is none.
        BOOL                    SetStock( const char *strName );
        void                    SetTone( int nTone ) { m_nTone = nTone; }
            /// The tone used: the scene's, or the stock's.
        int                     GetTone( void ) const { return ( m_nTone >= 0 ) ? m_nTone : m_pStock->nTone; }
            /// What reciprocity failure leaves of an exposure (1 if none).
        FLT                     ReciprocityFactor( void ) const;
        const FLT              *GetSensitivity( int nLayer ) const { return m_aanSensitivity[ nLayer ]; }
        const SStock           &GetStock( void ) const { return *m_pStock; }
        void                    SetExposure( FLT nShutter, FLT nFStop ) { m_nShutter = nShutter; m_nFStop = nFStop; }
        void                    SetWidth( FLT nMillimeters ) { m_nWidth = nMillimeters; }
        void                    SetAge( FLT nYears ) { m_nAge = nYears; }
        void                    SetFrame( BOOL bFrame ) { m_bFrame = bFrame; }
        void                    SetProcessing( FLT nScale ) { m_nProcessing = nScale; }
            /// Scales a color print's cyan, magenta and yellow dyes (layers 0 to 2) and its silver key (layer 3).
        void                    SetPrintLayer( int nLayer, FLT nScale ) { if ( nLayer >= 0 && nLayer < 3 ) m_anDyes[ nLayer ] = nScale; else if ( nLayer == 3 ) m_nKeyScale = nScale; }
        FLT                     GetPrintLayer( int nLayer ) const { return ( nLayer >= 0 && nLayer < 3 ) ? m_anDyes[ nLayer ] : m_nKeyScale; }
            /// The lab's processes: pre-flash, printer lights (points, 25
            /// neutral), bleach bypass, ENR and cross-processing.
        void                    SetFlash( FLT nShare ) { m_nFlash = nShare; }
        void                    SetPrinterLight( int nLayer, FLT nPoints ) { if ( nLayer >= 0 && nLayer < 3 ) m_anPrinterLights[ nLayer ] = nPoints; }
        void                    SetBleachBypass( FLT nAmount ) { m_nBleachBypass = nAmount; }
        void                    SetEnr( FLT nAmount ) { m_nEnr = nAmount; }
        void                    SetCross( FLT nAmount ) { m_nCross = nAmount; }
            /// Smooth noise from 0 to 1 over cells of nCell mm (pass nY 0
            /// for noise along a line), the same on every run.
        static FLT              ValueNoise( int nSeed, int nSalt, FLT nX, FLT nY, FLT nCell );
            /// Exposed at the lens's working stop (the T-stop times the
            /// bellows factor), which the camera sets, not a stop of its own.
        virtual BOOL            UsesLensStop( void ) const { return m_bLensStop; }
        void                    SetLensStop( BOOL bLensStop ) { m_bLensStop = bLensStop; }
        virtual void            SetWorkingStop( FLT nStop ) { m_nWorkingStop = nStop; }
            /// A normal deviate for a pixel and layer from a hash: the same
            /// on every run, on every machine.
        static double           Deviate( int nSeed, int nX, int nY, int nLayer );

            /// A layer's density at exposure nExposure (its characteristic curve).
        FLT                     Density( int nLayer, FLT nExposure ) const;
            /// What a density shows, from 0 (black) to 1 (the clear base), linear.
        FLT                     Transmission( FLT nDensity ) const;
            /// The normalized Gaussian kernel for a spread of nSigma pixels
            /// (one side, center first), as Finish uses it.
        static std::vector<FLT> Kernel( FLT nSigma );
            /// Spreads one layer of exposures in place: (1 - a - b) of it
            /// stays, a goes into a Gaussian of nSigmaA pixels and b into one
            /// of nSigmaB. The total is kept.
        static void             Spread( std::vector<FLT> &anLayer, int nWidth, int nHeight,
                                        FLT nShareA, FLT nSigmaA, FLT nShareB, FLT nSigmaB );

        static const SStock    *GetStocks( int &nCount );
};

#endif // __FILMCOLORMODEL_H__
