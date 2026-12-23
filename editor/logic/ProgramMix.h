/*************************************************************************
*   ProgramMix                                                           *
*                                                                        *
*   What kinds of things a scene is made of, as text (1.1.4). The GPU's  *
*   program is compiled for the kinds of shapes, materials, lights and   *
*   textures a scene has and the features it uses, so ray-editor         *
*   compiles it in the background when an edit changes this text, and    *
*   not when an object only moves or changes color.                      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __PROGRAMMIX_H__
#define __PROGRAMMIX_H__

#include <string>

namespace RayEditor
{
        /// Every setting in a scene's JSON text once, by its name and those
        /// it is under, with its words and switches but, of a number, only
        /// whether it is zero, and nothing of lists of numbers (places and
        /// colors). It may change when the program needn't; compiling is
        /// then quick, since the driver has it. Empty if the text isn't JSON.
    std::string     ProgramMix( const std::string &strScene );
}

#endif // __PROGRAMMIX_H__
