/**********************************************************************
*   Parallel.h                                                         *
*                                                                     *
*   Runs a number of independent jobs on every core, for the work of   *
*   building a scene: the meshes of a scene read at once, a large      *
*   mesh's tree built a subtree to a core.                             *
**********************************************************************/
#ifndef RAY_PARALLEL_H
#define RAY_PARALLEL_H

#include <functional>

namespace RayParallel
{
        /// Runs fnJob( 0 ) to fnJob( nJobs - 1 ), each once, on up to
        /// nThreads threads (0: one per core), and returns when all are
        /// done. The calling thread takes jobs too. Jobs must not depend on
        /// each other's order; each must leave what others read alone.
    void    For( int nJobs, const std::function<void( int )> &fnJob, int nThreads = 0 );

        /// How many threads can run at once: the number of cores, or a
        /// container's share of them if it has less; at least 1.
    int     Cores( void );
}

#endif
