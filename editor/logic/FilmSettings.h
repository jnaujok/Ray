/*************************************************************************
*   RayEditor film settings                                              *
*                                                                        *
*   What ray-editor's Film dialog edits on the scene's camera: its film  *
*   stock, a color print's layers (2026-alpha-0.38.4.22.1) and the lab's *
*   processes (2026-alpha-0.38.4.22.2), read from and written into the   *
*   camera's JSON without a window toolkit, so editor_test checks it.    *
*   A setting at its default is left out of the scene.                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __FILMSETTINGS_H__
#define __FILMSETTINGS_H__

#include <string>
#include <vector>

namespace RayEditor
{
    struct SFilmSetting
    {
        const char     *strName;        // the film color model's JSON field
        const char     *strLabel;
        const char     *strGroup;       // "Print layers" or "Lab"
        double          nLow;
        double          nHigh;
        double          nDefault;
        const char     *strHelp;
    };

        /// The settings the dialog shows, in order.
    const std::vector<SFilmSetting>    &FilmSettings( void );
        /// The film stocks by name, and their descriptions.
    void                                FilmStocks( std::vector<std::string> &astrNames, std::vector<std::string> &astrDescriptions );

    struct SFilm
    {
        bool                    bFilm;          // the camera uses film
        std::string             strStock;
        std::vector<double>     anValues;       // FilmSettings()' order
    };

        /// Reads a camera's film (its stock and settings, defaults where it
        /// gives none); bFilm is false if its color model isn't film.
    bool    ReadFilm( const std::string &strCamera, SFilm &oFilm, std::string &strError );
        /// Writes oFilm into a camera's JSON (a new film color model if it
        /// had none, keeping its exposure and other fields), checked as the
        /// tracer reads it; false, with why, if it is bad.
    bool    WriteFilm( const std::string &strCamera, const SFilm &oFilm, std::string &strOut, std::string &strError );
}

#endif // __FILMSETTINGS_H__
