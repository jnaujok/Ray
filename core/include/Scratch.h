// Scratch.h: working lists that tracing fills over and over, kept by each
// thread instead of being allocated for every ray (1.1.5).
//

#ifndef _SCRATCH_H_INCLUDED__
#define _SCRATCH_H_INCLUDED__

#include <algorithm>
#include <memory>
#include <vector>

    // Lends an empty std::vector<T> that keeps the room it grew to last time.
    // Shading traces rays that shade in turn, so a thread keeps as many as are
    // held at once, and each holder has its own:
    //
    //     TScratch<int>       oHeld;
    //     std::vector<int>   &anNearby = *oHeld;
    // (TScratchOf lends anything with a clear().)
template <class LIST> class TScratchOf
{
    protected:
        std::unique_ptr<LIST>  m_pList;

        static std::vector<std::unique_ptr<LIST>> &Spare( void )
        {
            static thread_local std::vector<std::unique_ptr<LIST>> s_apSpare;

            return s_apSpare;
        }
    public:
        TScratchOf( void )
        {
            std::vector<std::unique_ptr<LIST>> &apSpare = Spare();

            if ( apSpare.empty() )
                m_pList.reset( new LIST );
            else
            {
                m_pList = std::move( apSpare.back() );
                apSpare.pop_back();
            }
        }
        ~TScratchOf( void )
        {
            m_pList->clear();
            Spare().push_back( std::move( m_pList ) );
        }
        TScratchOf( const TScratchOf & ) = delete;
        TScratchOf &operator=( const TScratchOf & ) = delete;

        LIST &operator*( void ) { return *m_pList; }
};

template <class T> using TScratch = TScratchOf<std::vector<T>>;

namespace RayScratch
{
        // std::stable_sort, which allocates a buffer each time, for lists that
        // are nearly always short: those are sorted in place, to the same order.
    template <class T, class LESS> void StableSort( std::vector<T> &aoItems, LESS Less )
    {
        if ( aoItems.size() > 24 )
        {
            std::stable_sort( aoItems.begin(), aoItems.end(), Less );
            return;
        }
        for ( size_t nItem = 1; nItem < aoItems.size(); nItem++ )
        {
            if ( ! Less( aoItems[ nItem ], aoItems[ nItem - 1 ] ) )
                continue;

            T       oItem( aoItems[ nItem ] );
            size_t  nAt = nItem;

            while ( nAt > 0 && Less( oItem, aoItems[ nAt - 1 ] ) )
            {
                aoItems[ nAt ] = aoItems[ nAt - 1 ];
                nAt--;
            }
            aoItems[ nAt ] = oItem;
        }
    }
}

#endif // _SCRATCH_H_INCLUDED__
