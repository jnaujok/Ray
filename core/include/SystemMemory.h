/*************************************************************************
*   SystemMemory                                                         *
*                                                                        *
*   How much memory this process holds, and how much more the machine    *
*   has to give. A master tells a standing engine the first, for the     *
*   engine to judge by the second whether another render fits.           *
*                                                                        *
*************************************************************************/
#ifndef __SYSTEMMEMORY_H__
#define __SYSTEMMEMORY_H__

namespace SystemMemory
{
        /// The memory this process holds, in bytes; 0 if unknown.
    long long   ResidentBytes( void );
        /// What the machine could give programs without swapping, in bytes,
        /// or this process's container if that is less; -1 if unknown.
    long long   AvailableBytes( void );
}

#endif
