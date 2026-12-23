#ifndef __MATERIALLIST_H__
#define __MATERIALLIST_H__

#include "Material.h"
#include "DiffuseMaterial.h"
#include "Templates/TArray.h"

#include <memory>
#include <vector>

namespace IASLib
{
    class CArrayNode;
}

    // The materials an object is made of, each with its influence. The list
    // does not own the materials: copies share them.
    //
    // An entry of a scene's "materials" array can name a preset (see
    // Presets.h), which stands for several materials. The list remembers the
    // entry and which materials it gave, and writes the entry back in their
    // place while they still match it.
class CMaterialList
{
    protected:
        IASLib::TArray<CMaterial *> m_apoItems;
        IASLib::TArray<FLT>         m_anInfluence;
            // A texture's influence for each material (NULL: its constant).
        std::vector< std::shared_ptr<const CScalarMap> > m_apInfluenceMap;

        struct SPresetEntry
        {
            int                                         nFirst;     // the first material it gave
            int                                         nCount;     // how many
            std::shared_ptr<const IASLib::CJsonNode>    pEntry;     // the entry as the scene gave it
        };
        std::vector<SPresetEntry>   m_aoPresets;

            // Writes material nIndex into oArray.
        void            WriteMaterial( IASLib::CArrayNode &oArray, int nIndex );
            // Whether a preset entry still gives exactly the materials it did.
        BOOL            PresetMatches( const SPresetEntry &oEntry );
            // Reads one material entry (not a preset) into this list.
        BOOL            ReadMaterial( const IASLib::CJsonNode &oMaterial );

    public:
        explicit        CMaterialList( int nSize = 0 );
        virtual        ~CMaterialList( void ) {}

        int             Add( CMaterial *pObject, FLT nInfluence );
        BOOL            Delete( int nIndex );
        int             Insert( CMaterial *pObject, FLT nInfluence, int nIndex );
        CMaterial      *GetAt( int nIndex ) { return ( nIndex < 0 || nIndex >= GetSize() ) ? NULL : m_apoItems[ (size_t)nIndex ]; }
        CMaterial      *operator[] ( int nIndex ) { return GetAt( nIndex ); }
        void            RemoveAll( void ) { m_apoItems.Clear(); m_anInfluence.Clear(); m_apInfluenceMap.clear(); m_aoPresets.clear(); }
        int             GetSize( void ) const { return (int)m_apoItems.Length(); }
        FLT             GetInfluence( int nIndex );
        void            SetInfluence( int nIndex, FLT nInfluence );
            // An influence a texture drives (see Maps.h): material nIndex's
            // share then varies over the surface.
        void            SetInfluenceMap( int nIndex, const CScalarMap &oMap );
        BOOL            IsInfluenceMapped( int nIndex ) const;
            // Whether a texture drives any of them.
        BOOL            HasInfluenceMaps( void ) const;
            // Material nIndex's influence at a point: its constant, or its
            // texture there.
        FLT             InfluenceAt( int nIndex, CMapPoint &oAt );
            /// The texture driving a material's influence, or NULL for its constant.
        const CScalarMap *InfluenceMap( int nIndex ) const;

            // The materials as a JSON array of objects, each with its "type"
            // and "influence".
        void            ToJson( IASLib::CArrayNode &oArray );
            // The same, with presets written out in full.
        void            ToJsonInFull( IASLib::CArrayNode &oArray );
            // Reads the array oNode[ strKey ], if it is there. The materials it
            // replaces are deleted (the object owning the list owns them).
        BOOL            FromJson( const IASLib::CJsonNode &oNode, const char *strKey );

};

#endif // __MATERIALLIST_H__
