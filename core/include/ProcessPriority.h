/**********************************************************************
*   ProcessPriority.h                                                  *
*                                                                     *
*   Lowers the priority of the running program so a long trace leaves  *
*   the machine to everything else: raythrower and rayengine call      *
*   RayPriority::SetNice before starting any thread, and every thread  *
*   they start runs at that priority.                                  *
**********************************************************************/
#ifndef RAY_PROCESS_PRIORITY_H
#define RAY_PROCESS_PRIORITY_H

namespace RayPriority
{
        /// The nice value tracing runs at unless told otherwise.
    const int DEFAULT_NICE = 10;

        /// Runs this process at nNice: 0 (normal) to 19 (only when nothing
        /// else wants the CPU), as Unix's nice. On Windows, 1 to 14 is "below
        /// normal" and 15 to 19 "idle". Call it before starting any thread
        /// (on Linux a thread takes its priority from the one that starts it).
        /// It only lowers: a value below the current one is left as it is.
        /// Returns false if the system refused.
    bool SetNice( int nNice );

        /// Reads a --nice value, 0 to 19; false if it isn't one.
    bool ParseNice( const char *strValue, int &nNice );
}

#endif
