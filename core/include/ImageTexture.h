/*************************************************************************
*   CImageTexture                                                        *
*                                                                        *
*   An image laid over the surface by its surface coordinates: (0, 0) is *
*   the image's bottom left corner and (1, 1) its top right, repeated    *
*   beyond (or with the edge pixels stretched, without "repeat").        *
*   Pixels are blended bilinearly. When the scene filters textures, a    *
*   footprint wider than a pixel is looked up in the image's mipmaps     *
*   (halved again and again, in linear color), between the two levels   *
*   nearest its width.                                                   *
*                                                                        *
*   Images are PNG files (any kind: see PngImage.h), binary PPM (P6) or  *
*   plain PPM (P3) files, as raythrower --ppm writes, or Ray's own raw   *
*   images. A pixel's bytes are taken as the color directly (byte /      *
*   255), matching the default color model; with "srgb" they are         *
*   decoded from the sRGB curve first.                                   *
*                                                                        *
*   A scene names the image file; a saved scene archive carries the file *
*   inside it, and a JSON scene names it relative to the scene file. A   *
*   copy of the scene sent to a task carries the pixels instead (see     *
*   RayJson::CEmbedData), so engines need no files.                      *
*                                                                        *
*   JSON settings: "file" (required, unless "pixels" are given), "scale" *
*   ([u, v] repeats; default [1, 1]), "offset" ([u, v]; default [0, 0]), *
*   "repeat" (default true), "srgb" (default false).                     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __IMAGETEXTURE_H__
#define __IMAGETEXTURE_H__

#include "Texture.h"

#include <memory>
#include <string>
#include <vector>

class CImageTexture : public CTexture
{
    public:
        struct SImage
        {
            int                         nWidth;
            int                         nHeight;
            std::vector<unsigned char>  anPixels;   // RGB, top row first
            std::vector<unsigned char>  anAlpha;    // a byte a pixel (PNG alpha or tRNS), or empty: opaque
            std::vector<unsigned short> anDeep;     // a 16-bit gray PNG's pixels, for heights, or empty
        };

            /// The channels an alpha cut-out (a mesh's "cutout") can read.
        enum EChannel { CHANNEL_ALPHA, CHANNEL_LUMINANCE, CHANNEL_RED, CHANNEL_GREEN, CHANNEL_BLUE, CHANNEL_COUNT };
        static const char      *ChannelName( int nChannel );
        static int              ChannelByName( const std::string &strName );     // -1 for a name it doesn't know
            /// One channel of an image, 0 to 1, blended bilinearly at (nU,
            /// nV) (v = 0 the bottom row), repeated beyond the image or with
            /// its edge pixels stretched. Alpha is 1 in an image without it;
            /// luminance is Rec. 709's, of the bytes as they are.
        static FLT              SampleChannel( const SImage &oImage, FLT nU, FLT nV, int nChannel, BOOL bRepeat );

            /// The image halved again and again, in linear color (after the
            /// sRGB curve, for an sRGB texture): level 1 is half the size of
            /// the image, the last one pixel. Made the first time a filtered
            /// lookup needs it and shared by every texture using the image.
        struct SMips
        {
            struct SLevel
            {
                int                     nWidth;
                int                     nHeight;
                std::vector<float>      anPixels;   // RGB, top row first
            };

            std::shared_ptr<const SImage>   pImage;
            BOOL                            bSrgb;
            std::vector<SLevel>             aoLevels;   // [ 0 ] is level 1
        };

    protected:
        std::string                     m_strFile;  // as the scene gave it
        std::string                     m_strPath;  // where it was read from, absolute (empty: an archive)
        std::shared_ptr<const std::string> m_pFileData;    // the file as read, to save with the scene
        std::shared_ptr<const SImage>   m_pImage;   // shared by copies
        FLT                             m_anScale[ 2 ];
        FLT                             m_anOffset[ 2 ];
        BOOL                            m_bRepeat;
        BOOL                            m_bSrgb;

        mutable std::shared_ptr<const SMips> m_pMips;  // read and set atomically

        CColor                  Pixel( int nX, int nY ) const;
            // The image as heights: blended over four pixels each way, so
            // its slopes have no creases where one pixel meets the next.
        CColor                  HeightAt( FLT nU, FLT nV ) const;
            // The image (level 0) or a mipmap level, blended bilinearly at
            // (nU, nV), after scale and offset.
        CColor                  Bilinear( const SMips *pMips, int nLevel, FLT nU, FLT nV ) const;
        CColor                  LevelPixel( const SMips::SLevel &oLevel, int nX, int nY ) const;
        std::shared_ptr<const SMips> Mips( void ) const;

    public:
                                CImageTexture( void );

        virtual CTexture       *Clone( void ) const { return new CImageTexture( *this ); }
        virtual const char     *GetName( void ) const { return "image"; }

            /// Decodes a PNG, JPEG, WebP, PPM or Ray raw image from a file's
            /// contents (strName names it in messages); FALSE, with why in
            /// strError, if it can't be read.
        static BOOL             ParseImage( const std::string &strData, const std::string &strName, SImage &oImage, std::string &strError );
            /// The same, shared: every caller decoding the same bytes (each
            /// copy of a scene, each object using one picture, the images in
            /// glTF models) gets one decoded image, kept while any uses it.
            /// Empty, with why in strError, if it can't be read.
        static std::shared_ptr<const SImage> SharedImage( const std::string &strData, const std::string &strName, std::string &strError );

        virtual CColor          ColorAt( const STexturePoint &oAt ) const;
        virtual BOOL            Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const;
            /// One channel at surface coordinates (u, v), after the
            /// texture's scale and offset, from the full-size image (never a
            /// mipmap, so a cut-out doesn't depend on how wide a ray is).
        FLT                     ChannelAt( FLT nU, FLT nV, int nChannel ) const;
        const SImage           *GetImage( void ) const { return m_pImage.get(); }
        BOOL                    HasAlpha( void ) const { return m_pImage && ! m_pImage->anAlpha.empty(); }
        FLT                     GetScale( int nAxis ) const { return m_anScale[ nAxis ]; }
        FLT                     GetOffset( int nAxis ) const { return m_anOffset[ nAxis ]; }
        BOOL                    GetRepeat( void ) const { return m_bRepeat; }
        virtual void            ToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            FromJson( const IASLib::CJsonNode &oNode );
};

#endif // __IMAGETEXTURE_H__
