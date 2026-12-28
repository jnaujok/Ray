/**********************************************************************
*   Parallel.cpp                                                       *
*                                                                     *
*   Independent jobs on every core (see Parallel.h).                   *
**********************************************************************/
#include "Globals.h"

#include "ControlGroup.h"
#include "Parallel.h"
#include "Threading/Thread.h"

#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

namespace
{
        // A thread that takes jobs by number until there are none left.
    class CJobWorker : public IASLib::CThread
    {
        protected:
            std::atomic<int>                   &m_nNext;
            int                                 m_nJobs;
            const std::function<void( int )>   &m_fnJob;

        public:
            CJobWorker( std::atomic<int> &nNext, int nJobs, const std::function<void( int )> &fnJob ) :
                IASLib::CThread( "scene build", true, false, true ),
                m_nNext( nNext ),
                m_nJobs( nJobs ),
                m_fnJob( fnJob )
            {
                Resume();
            }

            virtual void *Run( void )
            {
                for ( int nJob = m_nNext++; nJob < m_nJobs; nJob = m_nNext++ )
                    m_fnJob( nJob );
                return NULL;
            }
    };
}

namespace RayParallel
{
    int Cores( void )
    {
        static const int s_nCores = []()
        {
            int    nCores = (int)std::thread::hardware_concurrency();
            double dMost = ControlGroup::Own().dCpus;

            if ( dMost > 0.0 && dMost < (double)nCores )
                nCores = (int)std::ceil( dMost );
            return ( nCores < 1 ) ? 1 : nCores;
        }();

        return s_nCores;
    }

    void For( int nJobs, const std::function<void( int )> &fnJob, int nThreads )
    {
        if ( nJobs <= 0 )
            return;
        if ( nThreads <= 0 )
            nThreads = Cores();
        if ( nThreads > nJobs )
            nThreads = nJobs;
        if ( nThreads <= 1 )
        {
            for ( int nJob = 0; nJob < nJobs; nJob++ )
                fnJob( nJob );
            return;
        }

        std::atomic<int>            nNext( 0 );
        std::vector<CJobWorker *>   apWorkers;

            // This thread is one of them.
        for ( int nThread = 1; nThread < nThreads; nThread++ )
            apWorkers.push_back( new CJobWorker( nNext, nJobs, fnJob ) );
        for ( int nJob = nNext++; nJob < nJobs; nJob = nNext++ )
            fnJob( nJob );
        for ( size_t nThread = 0; nThread < apWorkers.size(); nThread++ )
        {
            apWorkers[ nThread ]->Join();
            delete apWorkers[ nThread ];
        }
    }
}
