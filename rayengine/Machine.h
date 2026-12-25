/*************************************************************************
*   Machine                                                              *
*                                                                        *
*   What a standing engine asks the machine it runs on: how busy others  *
*   keep its CPUs, and a few process settings that keep a render's data  *
*   off the disk.                                                        *
*                                                                        *
*************************************************************************/
#ifndef __RAYENGINE_MACHINE_H__
#define __RAYENGINE_MACHINE_H__

#include <string>

namespace Machine
{
        /// Measures how much of the machine's CPU time other processes use.
    class CLoad
    {
        protected:
            bool        m_bFirst;
            double      m_dBusy;        // of every CPU together, seconds
            double      m_dTotal;
            double      m_dOwn;         // this process's, and its renders'
            double      m_dPercent;

        public:
                        CLoad( void );
                /// Others' share of the CPU since the last call, 0 to 100 (of
                /// every CPU together); 0 the first time, or if the system
                /// won't say. dRenders is what the engine's other processes
                /// have used so far, in seconds.
            double      Others( double dRenders );
    };

        /// The CPU time a process has used, in seconds; -1 if it is gone or
        /// the system won't say. hProcess is its number or (on Windows) its
        /// handle.
#if defined( _WIN32 )
    double      ProcessSeconds( void *hProcess );
#else
    double      ProcessSeconds( int hProcess );
#endif
        /// This program's own file, to run again.
    std::string OwnPath( void );
        /// Keeps this process from leaving a core dump, or (where the system
        /// has a say in it) being read by another process.
    void        ForbidDumps( void );
        /// Keeps this process's memory out of the swap file, from now on.
        /// False, with why, if the system doesn't allow it.
    bool        LockMemory( std::string &strError );
        /// Ends this process now, running nothing on the way out.
    void        ExitNow( int nCode );
}

#endif
