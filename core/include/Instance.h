/*************************************************************************
*   CInstance                                                            *
*                                                                        *
*   Another copy of a mesh: "of" names a mesh in the scene (in its       *
*   objects, or in its "prototypes", which are never drawn themselves),  *
*   and the instance draws that mesh's geometry again, scaled by         *
*   "scale" (a number, or [x, y, z] along the mesh's own axes), turned   *
*   by "rotation" (degrees about x, then y,                              *
*   then z) and moved to "position", without copying it: a thousand      *
*   rocks cost one rock's faces and tree. Its faces wear the mesh's      *
*   materials (its materialMap's too) unless it gives "materials" (and   *
*   a "bump") of its own, which every face then wears. The mesh's        *
*   textures stay where they were on it, so they move with each copy.    *
*                                                                        *
*   A ray is turned into the mesh's own frame and tested against the     *
*   shared tree there; a face it hits is shaded in the scene's frame,    *
*   through a stand-in placed where the copy is, so a copy shades,       *
*   shadows and glows exactly as a mesh standing there would. An         *
*   instance goes in the scene's objects (not inside a csg or a moving   *
*   group), and the scene finds its mesh when it is read; one whose mesh *
*   is gone draws nothing.                                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __INSTANCE_H__
#define __INSTANCE_H__

#include "Mesh.h"

#include <string>

class CInstance : public CMesh
{
    protected:
        std::string             m_strOf;
        CVector                 m_oInstanceScale;   // along the mesh's own x, y and z
        CVector                 m_oInstanceRotation;
        CVector                 m_oPosition;

    public:
                                DYNAMIC_OBJECTS( CInstance );

                                CInstance( void );
        virtual                ~CInstance( void );

            /// The name of the mesh it copies.
        const std::string      &GetOf( void ) const { return m_strOf; }
            /// Sets what it copies and where (for building one in code); it
            /// takes effect at the next Resolve.
        void                    Set( const std::string &strOf, FLT nScale, const CVector &oRotation, const CVector &oPosition );
        void                    Set( const std::string &strOf, const CVector &oScale, const CVector &oRotation, const CVector &oPosition );
            /// Draws pSource (a mesh, not an instance) placed by this
            /// instance's scale, rotation and position; NULL draws nothing.
        void                    Resolve( CMesh *pSource );
        BOOL                    HasOwnMaterials( void ) const { return m_bOwnMaterials; }
            /// The mesh it draws, or NULL before it is resolved.
        CMesh                  *GetSource( void ) const { return m_pPlace ? m_pFaceSource : NULL; }
            /// Moves the copy by oPlace on top of where it is (motion blur
            /// and animation); FALSE if it isn't resolved.
        virtual BOOL            Place( const SPlacement &oPlace );
            /// A new instance drawing pFrom (a mesh, or a resolved
            /// instance, whose placement and materials it keeps) moved by
            /// oPlace; NULL if pFrom is an instance not yet resolved.
        static CInstance       *PlacedCopy( CMesh *pFrom, const SPlacement &oPlace );

    private:
                                CInstance( const CInstance & );
        CInstance              &operator =( const CInstance & );
};

#endif // __INSTANCE_H__
