/*************************************************************************
*   CSensorColorModel                                                    *
*                                                                        *
*   A digital camera's sensor: a CCD or a CMOS chip behind a Bayer       *
*   filter. Each pixel of the image is one photosite that sees only red, *
*   green or blue (the filter's dyes overlap, so each takes in some of   *
*   the others), collects electrons with the photon noise their number   *
*   brings and the readout's own noise, and holds no more than its full  *
*   well. On a CCD the charge that overflows a full well runs up and     *
*   down its column (blooming, the vertical streaks from bright lights), *
*   and light falling while the charge is shifted out smears faintly     *
*   along the whole column; a CMOS sensor drains its overflow and reads  *
*   each site in place. The mosaic is then demosaiced (each missing      *
*   color from its neighbors, so fine detail picks up false color), the  *
*   dyes' overlap undone by a color matrix, and the result sRGB encoded. *
*                                                                        *
*   Exposure is a film's: a linear value v gives v * 256 * shutter *     *
*   iso / fStop^2, so 0.18 in sunlight at f/16 and 1 / iso seconds gives *
*   0.18, and 1 fills the image's white. Above the sensor's base speed   *
*   the same picture is made from fewer electrons, so it is noisier.     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SENSORCOLORMODEL_H__
#define __SENSORCOLORMODEL_H__

#include "ColorModel.h"

#include <string>
#include <vector>

class CSensorColorModel : public CColorModel
{
    public:
        struct SSensor
        {
            const char *strName;
            const char *strDescription;
            FLT         nBaseIso;
            FLT         nFullWell;          // electrons
            FLT         nReadNoise;         // electrons, RMS
            BOOL        bBlooming;          // overflow runs along the column
            FLT         nSmear;             // the share of a column's light smeared along it
            const char *strYear;
        };

    protected:
        std::string         m_strSensor;
        const SSensor      *m_pSensor;
        std::string         m_strPattern;       // the Bayer filter's top-left 2 x 2, as "rggb"
        int                 m_anPattern[ 4 ];   // its channels (0 red, 1 green, 2 blue)
        FLT                 m_nIso;             // 0: the sensor's base
        FLT                 m_nShutter;
        FLT                 m_nFStop;
        BOOL                m_bLensStop;
        FLT                 m_nWorkingStop;
        FLT                 m_nFullWell;        // 0: the sensor's
        FLT                 m_nReadNoise;       // < 0: the sensor's
        int                 m_nBlooming;        // -1: the sensor's, 0 off, 1 on
        int                 m_nSeed;

        FLT                 ExposureFactor( void ) const;
        BOOL                SetPattern( const std::string &strPattern );

    public:
                            CSensorColorModel( void );

        virtual CColorModel    *Clone( void ) const { return new CSensorColorModel( *this ); }
        virtual const char     *GetName( void ) const { return "sensor"; }

        virtual void            ToRGB( const CColor &oColor, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const;
        virtual BOOL            NeedsWholeImage( void ) const { return TRUE; }
        virtual void            Finish( CImageFile &oImage ) const;
        virtual BOOL            UsesLensStop( void ) const { return m_bLensStop; }
        virtual void            SetWorkingStop( FLT nStop ) { m_nWorkingStop = nStop; }

        virtual void            ToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            FromJson( const IASLib::CJsonNode &oNode );

        BOOL                    SetSensor( const char *strName );
        const SSensor          &GetSensor( void ) const { return *m_pSensor; }
        void                    SetExposure( FLT nShutter, FLT nFStop ) { m_nShutter = nShutter; m_nFStop = nFStop; }
            /// The channel a photosite sees (0 red, 1 green, 2 blue).
        int                     SiteChannel( int nX, int nY ) const { return m_anPattern[ ( ( nY & 1 ) * 2 ) + ( nX & 1 ) ]; }

            /// The Bayer dyes' overlap: what each site takes in of red, green
            /// and blue, and the color matrix that undoes it.
        static const FLT        s_aanDyes[ 3 ][ 3 ];
        static void             ColorMatrix( FLT aanMatrix[ 3 ][ 3 ] );
            /// Runs the charge over a full well along each column, half up
            /// and half down, into the sites that still have room; what
            /// leaves the image is lost. The total is otherwise kept.
        static void             Bloom( std::vector<FLT> &anCharge, int nWidth, int nHeight, FLT nFullWell );

        static const SSensor   *GetSensors( int &nCount );
};

#endif // __SENSORCOLORMODEL_H__
