/*************************************************************************
*   CFarmKey                                                             *
*                                                                        *
*   The secret a render farm shares, in a file on each of its machines.  *
*   A standing engine (rayengine --serve) takes work only from a master  *
*   that proves it holds the engine's key, and a master sends a scene    *
*   only to an engine that proves the same; the key itself never crosses *
*   the network. Each proof is an HMAC-SHA-256 of numbers both sides     *
*   chose at random for this one connection, so one overheard is no use  *
*   again. What follows is not encrypted: the key says who may use the   *
*   farm, and does not hide a scene from someone who can read the        *
*   network's traffic.                                                   *
*                                                                        *
*   The file is text, its first line the key: at least 32 characters,    *
*   and 64 random hexadecimal digits as Write makes it.                  *
*                                                                        *
*************************************************************************/
#ifndef __FARMKEY_H__
#define __FARMKEY_H__

#include <stdint.h>
#include <string>

    // The bytes of a random number, and of a proof.
#define RAY_FARM_NONCE_SIZE     ((size_t)32)
    // The shortest and longest key.
#define RAY_FARM_KEY_LEAST      ((size_t)32)
#define RAY_FARM_KEY_MOST       ((size_t)1024)
    // An environment variable naming the key's file; set but empty: use none.
#define RAY_FARM_KEY_SETTING    "RAY_FARM_KEY"

namespace IASLib
{
    class CSocket;
}

class CFarmKey
{
    public:
            /// Who proves it holds the key.
        enum ESide
        {
            MASTER,
            ENGINE
        };

    protected:
        std::string     m_strKey;       // empty: none
        std::string     m_strFile;

    public:
            /// Reads a key's file. False, with why, if it can't be read, isn't
            /// a key, or (but on Windows) is one that every user of this
            /// machine may read.
        bool            Read( const std::string &strFile, std::string &strError );
            /// Reads the key this machine has for its user: the file
            /// RAY_FARM_KEY names, else the user's own (UserFile), else the
            /// machine's (MachineFile). True with no key (IsSet) if there is
            /// none; strNote then says if there is one this user may not read.
            /// False, with why, if there is one that is no good.
        bool            Find( std::string &strNote, std::string &strError );

        bool            IsSet( void ) const { return ! m_strKey.empty(); }
            /// Where it was read from.
        const std::string &GetFile( void ) const { return m_strFile; }

            /// Makes a new random key in a file only its owner can read. False,
            /// with why, if it can't, or if there is a file there already.
        static bool     Write( const std::string &strFile, std::string &strError );
            /// Where a user's key is looked for, and the machine's, which its
            /// services use. Empty if the system won't say.
        static std::string UserFile( void );
        static std::string MachineFile( void );

            /// RAY_FARM_NONCE_SIZE bytes nobody can guess.
        static std::string Nonce( void );
            /// The proof that eSide holds the key, for a connection with these
            /// two random numbers. strWith is what else it vouches for.
        std::string     Prove( ESide eSide, const std::string &strEngineNonce, const std::string &strMasterNonce,
                               const std::string &strWith = std::string() ) const;
            /// Whether strProof is that proof. Takes as long whatever is wrong
            /// with it. False without a key.
        bool            Check( const std::string &strProof, ESide eSide, const std::string &strEngineNonce,
                               const std::string &strMasterNonce, const std::string &strWith = std::string() ) const;

            /// HMAC-SHA-256 (RFC 2104), 32 bytes.
        static std::string Hmac( const std::string &strKey, const std::string &strData );
            /// Whether a connection's far end is this same machine.
        static bool     IsOwnMachine( IASLib::CSocket &oSocket );
};

#endif
