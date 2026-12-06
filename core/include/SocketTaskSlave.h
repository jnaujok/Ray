/*************************************************************************
*   CSocketTaskSlave                                                     *
*                                                                        *
*   The engine end of the TCP protocol: connects to a CSocketTaskMaster, *
*   then traces what it is sent. Used by rayengine.                      *
*                                                                        *
*   A thread of its own sends the master a heartbeat whenever nothing    *
*   else has gone for the master's heartbeat interval, even while a      *
*   tile is being traced, so a busy engine is never taken for a lost     *
*   one; and while the engine waits for work, a master silent for six    *
*   intervals is given up on (the connection is closed, so the engine    *
*   stops instead of waiting forever).                                   *
*                                                                        *
*************************************************************************/
#ifndef __SOCKETTASKSLAVE_H__
#define __SOCKETTASKSLAVE_H__

#include "TaskSlave.h"
#include "WireProtocol.h"

#include "Threading/Mutex.h"

#include <atomic>
#include <stdint.h>
#include <string>

namespace IASLib
{
    class CSocket;
    class CSocketStream;
}

class CSocketTaskSlave : public CTaskSlave
{
    public:
        class CHeartbeat;

    protected:
        IASLib::CSocketStream  *m_pStream;      // for sending; owns the socket
        IASLib::CSocketStream  *m_pIn;          // for reading, on the engine's thread; shares it
        IASLib::CSocket        *m_pSocket;      // the stream's, for closing under a blocked read
        IASLib::CMutex          m_mutexSend;    // m_pStream, for sending, and closing
        CHeartbeat             *m_pHeartbeat;
        std::atomic<long long>  m_nLastSentMs;
        std::atomic<long long>  m_nLastHeardMs;
        std::atomic<int>        m_nIntervalMs;  // the master's heartbeat interval
        std::atomic<bool>       m_bWaiting;     // in FromMaster
        RayWire::CDecoder       m_oDecoder;     // the scene from the master
        RayJson::SDataSet       m_oData;        // the files the master has sent, by key, for its scenes
        IASLib::CString         m_strLastError;

    public:
                            CSocketTaskSlave( void );
        virtual            ~CSocketTaskSlave( void );

            /// Connects to the master and says hello. With nRetrySeconds,
            /// keeps trying that long for the master to start listening.
        BOOL                Connect( const char *strHost, int nPort, int nRetrySeconds = 0 );

        virtual EMessage    FromMaster( std::unique_ptr<CScene> &pScene, STile &oTile, uint32_t &nTrace );
        virtual BOOL        RequestWork( void );
        virtual BOOL        PixelsToMaster( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors );

        const char         *GetLastError( void ) const { return (const char *)m_strLastError; }

            /// Stops sending heartbeats, as a hung engine would (for tests).
        void                StopHeartbeat( void );
            /// Closes the connection.
        void                Disconnect( void );

            /// For the heartbeat thread: sends one if the line has been quiet,
            /// and closes the connection if the master has been silent too
            /// long while this waits for it. FALSE once it should stop.
        BOOL                Beat( void );

    private:
        BOOL                Send( uint8_t nTag, const std::string &strPayload );

                            CSocketTaskSlave( const CSocketTaskSlave & );
        CSocketTaskSlave   &operator =( const CSocketTaskSlave & );
};

#endif
