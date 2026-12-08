/*************************************************************************
*   TPerThread                                                           *
*                                                                        *
*   A value an object keeps for each thread that uses it. The tasks      *
*   tracing an image share one copy of the scene, so whatever an object  *
*   remembers while a ray is traced (what its last Intersect hit, for    *
*   Shade; a stand-in for the face being shaded; a cache of the last     *
*   point it looked up) can't live in the object itself: each thread     *
*   keeps its own, here.                                                 *
*                                                                        *
*   Each TPerThread<T> has a slot, and each thread an array of values    *
*   by slot, made as the thread first asks for them. A thread's value    *
*   starts as T(); a slot taken over from an object that has gone starts *
*   again from T() too. Values stay where they are once made, so a       *
*   reference to one stays good while other slots are made.              *
*                                                                        *
*   Copying an object gives the copy a slot (and values) of its own.     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __PERTHREAD_H__
#define __PERTHREAD_H__

#include <atomic>
#include <memory>
#include <mutex>
#include <stddef.h>
#include <stdint.h>
#include <vector>

template <class T>
class TPerThread
{
    private:
        enum { CHUNK = 64 };

        struct SEntry
        {
            uint64_t    nOwner = 0;     // which object's value this is (m_nOwner); 0: none yet
            T           oValue = T();
        };

        struct SRegistry
        {
            std::mutex              oLock;
            std::vector<size_t>     anFree;
            size_t                  nNext = 0;
            std::atomic<uint64_t>   nOwners{ 1 };
        };

            // Never destroyed, so objects that outlive main's statics can
            // still give their slots back.
        static SRegistry &Registry( void )
        {
            static SRegistry *s_pRegistry = new SRegistry;

            return *s_pRegistry;
        }

            // This thread's values, in chunks that never move.
        static std::vector< std::unique_ptr<SEntry[]> > &Chunks( void )
        {
            thread_local std::vector< std::unique_ptr<SEntry[]> > t_apChunks;

            return t_apChunks;
        }

        size_t      m_nSlot;
        uint64_t    m_nOwner;

        void Take( void )
        {
            SRegistry &oRegistry = Registry();

            m_nOwner = oRegistry.nOwners++;

            std::lock_guard<std::mutex> oHold( oRegistry.oLock );

            if ( oRegistry.anFree.empty() )
                m_nSlot = oRegistry.nNext++;
            else
            {
                m_nSlot = oRegistry.anFree.back();
                oRegistry.anFree.pop_back();
            }
        }

    public:
        TPerThread( void ) { Take(); }
        TPerThread( const TPerThread & ) { Take(); }
            // An object assigned another keeps its own slot and values.
        TPerThread &operator =( const TPerThread & ) { return *this; }

        ~TPerThread( void )
        {
            SRegistry                  &oRegistry = Registry();
            std::lock_guard<std::mutex> oHold( oRegistry.oLock );

            oRegistry.anFree.push_back( m_nSlot );
        }

            /// This thread's value.
        T &Get( void ) const
        {
            std::vector< std::unique_ptr<SEntry[]> > &apChunks = Chunks();
            size_t                                    nChunk = m_nSlot / CHUNK;

            while ( apChunks.size() <= nChunk )
                apChunks.emplace_back( new SEntry[ CHUNK ] );

            SEntry &oEntry = apChunks[ nChunk ][ m_nSlot % CHUNK ];

            if ( oEntry.nOwner != m_nOwner )
            {
                oEntry.oValue = T();
                oEntry.nOwner = m_nOwner;
            }
            return oEntry.oValue;
        }

        T *operator ->( void ) const { return &Get(); }

            /// Starts every thread's value again from T(), as each next asks
            /// for it: for a change to the object, made while nothing traces it.
        void Reset( void ) { m_nOwner = Registry().nOwners++; }
};

#endif // __PERTHREAD_H__
