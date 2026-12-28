/*************************************************************************
*   ControlGroup                                                         *
*                                                                        *
*   What a Linux control group lets this process have of the machine. A  *
*   container (Docker, Kubernetes) or a systemd service can be held to   *
*   part of the CPUs and memory, while everything else the system says   *
*   is about the whole machine: a program that starts a thread for each  *
*   of its CPUs is then stopped and started all the time, and one that   *
*   counts on its free memory is killed.                                 *
*                                                                        *
*   Version 2 of control groups, which every current system uses. With   *
*   version 1, and on other systems, there is no limit to be found.      *
*                                                                        *
*************************************************************************/
#ifndef __CONTROLGROUP_H__
#define __CONTROLGROUP_H__

#include <string>

namespace ControlGroup
{
    struct SLimits
    {
        double      dCpus = 0.0;            // how many CPUs' time it may use; 0: all of them
        long long   nMemoryLeft = -1;       // bytes it may still take; -1: all the machine has
    };

        /// This process's limits, as they are now.
    SLimits     Own( void );
        /// Those of group strGroup ("/a/b") where strMount is the root of the
        /// groups: the tightest of its own and of each group it is in.
    SLimits     Read( const std::string &strMount, const std::string &strGroup );
}

#endif
