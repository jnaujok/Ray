/*************************************************************************
 *
 *  PlaceIndex.h -- numbers things named by three integers (1.1.9): a
 *  mesh's corners by the place they are at, a model file's by the
 *  position, coordinates and normal they name.
 *
 *************************************************************************/
#ifndef __RAY_PLACEINDEX_H__
#define __RAY_PLACEINDEX_H__

#include <cstddef>
#include <cstdint>
#include <vector>

class CPlaceIndex
{
    protected:
        struct SPlace
        {
            long long   anKey[ 3 ];
        };

        std::vector<SPlace>     m_aoPlaces;         // in the order they were first asked for
        std::vector<uint32_t>   m_anSlots;          // 1 more than a place's number; 0 for an empty slot
        size_t                  m_nMask;

        static size_t   Hash( long long nA, long long nB, long long nC )
                        {
                            uint64_t nHash = (uint64_t)nA * 0x9E3779B97F4A7C15ull;

                            nHash = ( nHash ^ ( nHash >> 32 ) ^ (uint64_t)nB ) * 0xBF58476D1CE4E5B9ull;
                            nHash = ( nHash ^ ( nHash >> 32 ) ^ (uint64_t)nC ) * 0x94D049BB133111EBull;
                            return (size_t)( nHash ^ ( nHash >> 29 ) );
                        }
        void            Resize( size_t nSlots )
                        {
                            m_anSlots.assign( nSlots, 0 );
                            m_nMask = nSlots - 1;
                            for ( size_t nPlace = 0; nPlace < m_aoPlaces.size(); nPlace++ )
                            {
                                const SPlace &oPlace = m_aoPlaces[ nPlace ];
                                size_t        nSlot = Hash( oPlace.anKey[ 0 ], oPlace.anKey[ 1 ], oPlace.anKey[ 2 ] ) & m_nMask;

                                while ( m_anSlots[ nSlot ] != 0 )
                                    nSlot = ( nSlot + 1 ) & m_nMask;
                                m_anSlots[ nSlot ] = (uint32_t)( nPlace + 1 );
                            }
                        }

    public:
                        CPlaceIndex( void ) : m_nMask( 0 ) { Resize( 1024 ); }

        size_t          Count( void ) const { return m_aoPlaces.size(); }
            // The number of a place, the next one if it is new (bNew).
        size_t          Find( long long nA, long long nB, long long nC, bool &bNew )
                        {
                            size_t nSlot = Hash( nA, nB, nC ) & m_nMask;

                            for ( ; m_anSlots[ nSlot ] != 0; nSlot = ( nSlot + 1 ) & m_nMask )
                            {
                                const SPlace &oPlace = m_aoPlaces[ m_anSlots[ nSlot ] - 1 ];

                                if ( oPlace.anKey[ 0 ] == nA && oPlace.anKey[ 1 ] == nB && oPlace.anKey[ 2 ] == nC )
                                {
                                    bNew = false;
                                    return m_anSlots[ nSlot ] - 1;
                                }
                            }

                            SPlace oPlace = { { nA, nB, nC } };

                            m_aoPlaces.push_back( oPlace );
                            m_anSlots[ nSlot ] = (uint32_t)m_aoPlaces.size();
                                // At most half full, so a search stays short.
                            if ( m_aoPlaces.size() * 2 > m_anSlots.size() )
                                Resize( m_anSlots.size() * 2 );
                            bNew = true;
                            return m_aoPlaces.size() - 1;
                        }
};

#endif // __RAY_PLACEINDEX_H__
