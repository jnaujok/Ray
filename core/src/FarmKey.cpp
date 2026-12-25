#include "FarmKey.h"
#include "Globals.h"
#include "WireProtocol.h"

#include "Encryption/Sha256.h"
#include "Sockets/Socket.h"

#include <filesystem>
#include <random>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined( _WIN32 )
#include <sddl.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
    std::string Setting( const char *strName )
    {
        const char *strValue = getenv( strName );

        return strValue ? strValue : "";
    }

        // The first line of a file, at most a little over the longest key.
        // False, with errno, if it can't be read.
    bool FirstLine( const std::string &strFile, std::string &strLine )
    {
        FILE   *pFile = fopen( strFile.c_str(), "rb" );
        char    achText[ RAY_FARM_KEY_MOST + 8 ];
        size_t  nRead;
        bool    bRead;

        if ( pFile == NULL )
            return false;
        nRead = fread( achText, 1, sizeof( achText ), pFile );
        bRead = ( ferror( pFile ) == 0 );
        fclose( pFile );
        strLine.assign( achText, nRead );
        strLine = strLine.substr( 0, strLine.find_first_of( "\r\n" ) );
            // Spaces around it, easily pasted with it, aren't part of it.
        strLine.erase( strLine.find_last_not_of( " \t" ) + 1 );
        strLine.erase( 0, strLine.find_first_not_of( " \t" ) );
        return bRead;
    }

    bool IsThere( const std::string &strFile )
    {
        std::error_code oError;

            // One in a directory that can't be looked into counts as not there.
        return ! strFile.empty() && std::filesystem::exists( strFile, oError ) && ! oError;
    }

    std::string TrimAddress( const char *strAddress )
    {
        std::string strText = strAddress ? strAddress : "";

            // IPv4 through an IPv6 socket.
        return ( strText.compare( 0, 7, "::ffff:" ) == 0 ) ? strText.substr( 7 ) : strText;
    }
}

bool CFarmKey::Read( const std::string &strFile, std::string &strError )
{
    std::string strLine;

    m_strKey.clear();
    m_strFile.clear();
#if ! defined( _WIN32 )
    struct stat stIs;

    if ( stat( strFile.c_str(), &stIs ) == 0 && ( stIs.st_mode & ( S_IROTH | S_IWOTH ) ) != 0 )
    {
        strError = "the farm key " + strFile + " can be read or changed by every user here: run chmod o= " + strFile;
        return false;
    }
#endif
    if ( ! FirstLine( strFile, strLine ) )
    {
        strError = "can't read the farm key " + strFile + ": " + strerror( errno );
        return false;
    }
    if ( strLine.size() < RAY_FARM_KEY_LEAST || strLine.size() > RAY_FARM_KEY_MOST )
    {
        strError = strFile + " isn't a farm key: its first line must be " + std::to_string( RAY_FARM_KEY_LEAST ) + " to " +
                   std::to_string( RAY_FARM_KEY_MOST ) + " characters (rayengine --make-key makes one)";
        return false;
    }
    m_strKey = strLine;
    m_strFile = strFile;
    return true;
}

bool CFarmKey::Find( std::string &strNote, std::string &strError )
{
    const char *strSetting = getenv( RAY_FARM_KEY_SETTING );
    std::string strMachine = MachineFile();

    m_strKey.clear();
    m_strFile.clear();
    strNote.clear();
    if ( strSetting )
        return *strSetting == '\0' || Read( strSetting, strError );
    if ( IsThere( UserFile() ) )
        return Read( UserFile(), strError );
    if ( ! IsThere( strMachine ) )
        return true;

    std::string strLine;

        // The machine's own is for its service, so a user is expected not to
        // be able to read it.
    if ( ! FirstLine( strMachine, strLine ) )
    {
        strNote = "this machine's farm key, " + strMachine + ", can't be read by this user: a copy of it goes in " + UserFile();
        return true;
    }
    return Read( strMachine, strError );
}

std::string CFarmKey::UserFile( void )
{
#if defined( _WIN32 )
    std::string strBase = Setting( "APPDATA" );

    return strBase.empty() ? strBase : strBase + "\\Ray\\farm.key";
#elif defined( __APPLE__ )
    std::string strBase = Setting( "HOME" );

    return strBase.empty() ? strBase : strBase + "/Library/Application Support/Ray/farm.key";
#else
    std::string strBase = Setting( "XDG_CONFIG_HOME" );

    if ( strBase.empty() && ! Setting( "HOME" ).empty() )
        strBase = Setting( "HOME" ) + "/.config";
    return strBase.empty() ? strBase : strBase + "/ray/farm.key";
#endif
}

std::string CFarmKey::MachineFile( void )
{
#if defined( _WIN32 )
    std::string strBase = Setting( "ProgramData" );

    return strBase.empty() ? strBase : strBase + "\\Ray\\farm.key";
#elif defined( __APPLE__ )
    return "/Library/Application Support/Ray/farm.key";
#else
    return "/etc/ray/farm.key";
#endif
}

bool CFarmKey::Write( const std::string &strFile, std::string &strError )
{
    std::error_code         oError;
    std::filesystem::path   oFile( strFile );
    std::string             strText;
    bool                    bWritten = false;

    for ( unsigned char chByte : Nonce() )
    {
        char achHex[ 3 ];

        snprintf( achHex, sizeof( achHex ), "%02x", (unsigned)chByte );
        strText += achHex;
    }
    strText += '\n';
    if ( oFile.has_parent_path() )
        std::filesystem::create_directories( oFile.parent_path(), oError );

        // Its owner's alone from the start, not once it is written.
#if defined( _WIN32 )
    SECURITY_ATTRIBUTES stOwnerOnly = { sizeof( stOwnerOnly ), NULL, FALSE };

        // The system, administrators and its owner, and nothing inherited.
    if ( ! ConvertStringSecurityDescriptorToSecurityDescriptorA( "D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FA;;;OW)", SDDL_REVISION_1,
                                                                 &stOwnerOnly.lpSecurityDescriptor, NULL ) )
    {
        strError = "can't make " + strFile + ": error " + std::to_string( (unsigned long)GetLastError() );
        return false;
    }

    HANDLE  hFile = CreateFileA( strFile.c_str(), GENERIC_WRITE, 0, &stOwnerOnly, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL );
    DWORD   nError = GetLastError();
    DWORD   nWritten = 0;

    LocalFree( stOwnerOnly.lpSecurityDescriptor );
    if ( hFile == INVALID_HANDLE_VALUE )
    {
        strError = ( nError == ERROR_FILE_EXISTS ) ? strFile + " is there already, and is left as it is"
                                                   : "can't make " + strFile + ": error " + std::to_string( (unsigned long)nError );
        return false;
    }
    bWritten = WriteFile( hFile, strText.data(), (DWORD)strText.size(), &nWritten, NULL ) && nWritten == (DWORD)strText.size();
    bWritten = CloseHandle( hFile ) && bWritten;
#else
    int nFile = open( strFile.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600 );

    if ( nFile < 0 )
    {
        strError = ( errno == EEXIST ) ? strFile + " is there already, and is left as it is"
                                       : "can't make " + strFile + ": " + strerror( errno );
        return false;
    }
    bWritten = ( write( nFile, strText.data(), strText.size() ) == (ssize_t)strText.size() );
    bWritten = ( close( nFile ) == 0 ) && bWritten;
#endif
    if ( ! bWritten )
    {
        std::filesystem::remove( oFile, oError );
        strError = "can't write " + strFile;
    }
    return bWritten;
}

std::string CFarmKey::Nonce( void )
{
        // The system's own generator, on every one Ray runs on.
    std::random_device  oRandom;
    std::string         strBytes;

    while ( strBytes.size() < RAY_FARM_NONCE_SIZE )
    {
        unsigned nBits = oRandom();

        for ( int nByte = 0; nByte < 4; nByte++ )
            strBytes += (char)( ( nBits >> ( 8 * nByte ) ) & 0xFF );
    }
    return strBytes;
}

std::string CFarmKey::Hmac( const std::string &strKey, const std::string &strData )
{
    const size_t            BLOCK = 64;
    std::string             strBlock = strKey;
    std::string             strInner, strOuter;
    IASLib::CSha256Digest   oDigest;

    if ( strBlock.size() > BLOCK )
    {
        oDigest = IASLib::CSHA256::Digest( strBlock );
        strBlock.assign( (const char *)oDigest.data(), oDigest.size() );
    }
    strBlock.resize( BLOCK, '\0' );
    for ( char chByte : strBlock )
    {
        strInner += (char)( chByte ^ 0x36 );
        strOuter += (char)( chByte ^ 0x5C );
    }
    oDigest = IASLib::CSHA256::Digest( strInner + strData );
    strOuter.append( (const char *)oDigest.data(), oDigest.size() );
    oDigest = IASLib::CSHA256::Digest( strOuter );
    return std::string( (const char *)oDigest.data(), oDigest.size() );
}

std::string CFarmKey::Prove( ESide eSide, const std::string &strEngineNonce, const std::string &strMasterNonce,
                             const std::string &strWith ) const
{
        // Each side's proof starts with its own name, so neither can be sent
        // back as the other's. The two numbers have one length.
    std::string strData = ( eSide == MASTER ) ? "ray farm master " : "ray farm engine ";

    strData += std::to_string( RAY_WIRE_VERSION ) + "\n" + strEngineNonce + strMasterNonce + strWith;
    return Hmac( m_strKey, strData );
}

bool CFarmKey::Check( const std::string &strProof, ESide eSide, const std::string &strEngineNonce, const std::string &strMasterNonce,
                      const std::string &strWith ) const
{
    std::string     strGood = Prove( eSide, strEngineNonce, strMasterNonce, strWith );
    unsigned char   chDiffers = 0;

    if ( ! IsSet() || strProof.size() != strGood.size() || strEngineNonce.size() != RAY_FARM_NONCE_SIZE ||
         strMasterNonce.size() != RAY_FARM_NONCE_SIZE )
        return false;
    for ( size_t nByte = 0; nByte < strGood.size(); nByte++ )
        chDiffers = (unsigned char)( chDiffers | (unsigned char)( strGood[ nByte ] ^ strProof[ nByte ] ) );
    return chDiffers == 0;
}

bool CFarmKey::IsOwnMachine( IASLib::CSocket &oSocket )
{
    std::string strFar = TrimAddress( oSocket.GetAddressString( true, false ) );
    std::string strNear = TrimAddress( oSocket.GetAddressString( false, false ) );

    if ( strFar.empty() || strFar == "0.0.0.0" || strFar == "::" )
        return false;       // unknown
    return strFar.compare( 0, 4, "127." ) == 0 || strFar == "::1" || strFar == strNear;
}
