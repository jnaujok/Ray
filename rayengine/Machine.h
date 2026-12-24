/*************************************************************************
*   Machine                                                              *
*                                                                        *
*   What a standing engine asks the machine it runs on: how busy others  *
*   keep its CPUs, how much memory this process holds, and a few process *
*   settings that keep a render's data off the disk.                     *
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
            double      m_dOwn;         // this process's
            double      m_dPercent;

        public:
                        CLoad( void );
                /// Others' share of the CPU since the last call, 0 to 100 (of
                /// every CPU together); 0 the first time, or if the system
                /// won't say.
            double      Others( void );
    };

        /// The memory this process holds, in bytes; 0 if unknown.
    long long   ResidentBytes( void );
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
