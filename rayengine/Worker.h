/*************************************************************************
*   Worker                                                               *
*                                                                        *
*   The process a standing engine (rayengine --serve) starts for each    *
*   render. It is given the master's connection, traces for that master, *
*   and ends with the render, so nothing the render brought stays in     *
*   memory: the system takes it all back, whatever the tracer did. An    *
*   animation is one render, so its frames share what the engine keeps.  *
*                                                                        *
*   It tells the service how it goes in lines on its standard output:    *
*                                                                        *
*       M <bytes> <working>     the memory it holds, and whether it has  *
*                               work (1) or waits for its master (0):    *
*                               first once it has the connection, then   *
*                               every second or so, and when that changes *
*       T <tiles> <rays> <ok>   the end: what it traced, and whether the *
*                               master stopped it (1) or was lost (0)    *
*                                                                        *
*   and the service tells it, in lines on its standard input:            *
*                                                                        *
*       S <threads>             how many of its threads may trace now,   *
*                               beside the engine's other renders        *
*                                                                        *
*   When either closes, the service is gone, and so it ends.             *
*                                                                        *
*************************************************************************/
#ifndef __RAYENGINE_WORKER_H__
#define __RAYENGINE_WORKER_H__

#include <string>

struct SWorkerOptions
{
    int                 nSocket = 0;        // the master's connection, inherited; on Windows, what it is opened from comes first on standard input
    int                 nThreads = 1;
    int                 nShare = 1;         // how many of them may trace, to begin with
    bool                bLockMemory = false;
    std::string         strScratch;         // the render's own directory
};

    /// The worker process's main.
int RunWorker( const SWorkerOptions &oOptions );

#endif
