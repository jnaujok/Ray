/*************************************************************************
*   RayJson                                                              *
*                                                                        *
*   Helpers for reading and writing scenes as JSON with IASLib's JSON    *
*   trees: typed field access with clear error messages, vectors and     *
*   colors as [x, y, z] arrays, angles in degrees, and a file writer     *
*   that keeps short arrays on one line and rounds numbers to six        *
*   decimal places.                                                      *
*                                                                        *
*   Reading functions return FALSE on a bad value and record why; use    *
*   CWhere to say where in the file the reader is, so the message can    *
*   name the place ("objects[2].materials[0]: radius must be a number"). *
*   A field that is missing is an error only when it is required;        *
*   otherwise the value is left as it was, so it keeps its default.      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SCENEJSON_H__
#define __SCENEJSON_H__

#include "Globals.h"

#include "JSON/JsonNode.h"
#include "JSON/ObjectNode.h"
#include "JSON/ArrayNode.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <cstdint>

class CVector;

namespace IASLib
{
    class CResourceFile;
}
class CColor;

namespace RayJson
{
        /// Names a place in the file while it is read, such as "camera" or
        /// "objects[2]". They nest, and unwind when they go out of scope.
    class CWhere
    {
        public:
            explicit    CWhere( const char *strName );
                        CWhere( const char *strName, int nIndex );
                       ~CWhere( void );
        private:
                        CWhere( const CWhere & );
            CWhere     &operator =( const CWhere & );
    };

        /// While one exists (on this thread), scenes written as JSON carry
        /// the data of the files they use, such as texture images, so a copy
        /// sent to a task needs no files. Scene files leave them out.
    class CEmbedData
    {
        public:
                        CEmbedData( void );
                       ~CEmbedData( void );
        private:
                        CEmbedData( const CEmbedData & );
            CEmbedData &operator =( const CEmbedData & );
    };
    BOOL            EmbeddingData( void );

        /// The bytes a text node holds in base64 (a file carried in a copy
        /// of the scene), as CJsonNode::binaryValue gives them, or the file
        /// it names by its key (DataKey) in the current CDataSource. Every thread
        /// reading the same copy of a scene decodes the same files, so the
        /// last few decoded are kept and shared: the rest only check that
        /// the text is the same.
    bool            BinaryValue( const IASLib::CJsonNode &oNode, std::vector<unsigned char> &anData );
        /// Two 64-bit hashes of some bytes, for caches keyed by contents.
    void            HashBytes( const char *pBytes, size_t nSize, uint64_t anHash[ 2 ] );

        /// Files carried beside a copy of a scene rather than inside its
        /// JSON, by their keys (DataKey). A copy sent to a task (an engine,
        /// or another thread) puts large files' bytes in one, sent apart from
        /// the JSON, which names each by its key: no base64 or SJSON
        /// encoding of them, and a file an engine already has isn't sent
        /// again.
    typedef std::map< std::string, std::shared_ptr<const std::string> > SDataSet;
        /// The key a file is named by in a copy of a scene: "ray-data:", two
        /// 64-bit hashes of its bytes in hex, ':' and its size. Base64 has
        /// no ':', so it can't be taken for a file's bytes.
    std::string     DataKey( const std::string &strData );
        /// Files at least this large go beside the JSON; smaller ones stay in it.
    const size_t    SIDE_DATA_MIN = 4096;
        /// While one exists (on this thread, with a CEmbedData), the large
        /// files a scene's JSON would carry go into oData instead, and the
        /// JSON names them by their keys.
    class CDataCollector
    {
        public:
            explicit    CDataCollector( SDataSet &oData );
                       ~CDataCollector( void );
        private:
            SDataSet   *m_pPrevious;
                        CDataCollector( const CDataCollector & );
            CDataCollector &operator =( const CDataCollector & );
    };
        /// While one exists (on this thread), a file a scene's JSON names by
        /// its key is read from oData.
    class CDataSource
    {
        public:
            explicit    CDataSource( const SDataSet &oData );
                       ~CDataSource( void );
        private:
            const SDataSet *m_pPrevious;
                        CDataSource( const CDataSource & );
            CDataSource &operator =( const CDataSource & );
    };
        /// Puts a file's bytes in a copy of a scene: into the data collector,
        /// named by its key, if one is collecting and the file is large;
        /// else in the JSON itself (base64). Read back with BinaryValue.
    void            PutBinary( IASLib::CObjectNode &oNode, const char *strKey, const std::shared_ptr<const std::string> &pData );
    void            PutBinary( IASLib::CObjectNode &oNode, const char *strKey, const std::vector<unsigned char> &anData );

        /// While one exists, relative file names in a scene being read are
        /// taken from this directory (the scene file's).
    class CBaseDirectory
    {
        public:
            explicit    CBaseDirectory( const std::string &strDirectory );
                       ~CBaseDirectory( void );
        private:
            std::string m_strPrevious;
                        CBaseDirectory( const CBaseDirectory & );
            CBaseDirectory &operator =( const CBaseDirectory & );
    };
        /// While one exists, the files a scene names are kept in (and read
        /// from) an archive under this folder: an included scene's files sit
        /// beside it, as they do on disk, so extracting the archive puts
        /// them where the included scene looks. Folders nest; bReset starts
        /// again from the top (reading a scene inside its own archive).
    class CArchiveFolder
    {
        public:
                        CArchiveFolder( const std::string &strFolder, BOOL bReset = FALSE );
                       ~CArchiveFolder( void );
                /// A file's name in the archive.
            static std::string Name( const std::string &strName );
                /// The folder an included scene's files go in, from its name
                /// (empty for one in the same folder, or one outside it).
            static std::string FolderOf( const std::string &strName );
        private:
            std::string m_strPrevious;
                        CArchiveFolder( const CArchiveFolder & );
            CArchiveFolder &operator =( const CArchiveFolder & );
    };
        /// A file name from a scene, relative to the scene file's
        /// directory, as an absolute path.
    std::string     ResolvePath( const std::string &strPath );

        /// While one exists, file names written into a scene are made
        /// relative to this directory (the one the scene is being saved to).
    class CSaveDirectory
    {
        public:
            explicit    CSaveDirectory( const std::string &strDirectory );
                       ~CSaveDirectory( void );
        private:
            std::string m_strPrevious;
                        CSaveDirectory( const CSaveDirectory & );
            CSaveDirectory &operator =( const CSaveDirectory & );
    };
        /// How to write an absolute path into the scene being saved: relative
        /// to its directory, or strFallback when no scene is being saved.
    std::string     PathForSave( const std::string &strAbsolute, const std::string &strFallback );

        /// While one exists, files a scene names are looked for in this
        /// archive (by name) before the disk.
    class CArchiveSource
    {
        public:
            explicit    CArchiveSource( IASLib::CResourceFile &oArchive );
                       ~CArchiveSource( void );
        private:
            IASLib::CResourceFile *m_pPrevious;
                        CArchiveSource( const CArchiveSource & );
            CArchiveSource &operator =( const CArchiveSource & );
    };

        /// Reads a file a scene names: from the archive being read, if it has
        /// one by that name, else from the disk (relative to the scene file).
        /// strPath is where on the disk it came from (empty: the archive).
    BOOL            ReadSceneFile( const std::string &strName, std::string &strData, std::string &strPath, std::string &strError );
        /// Whether ReadSceneFile may open files on this machine's disk (it may
        /// unless told otherwise). A standing engine turns it off, so a scene
        /// a stranger sends can't have it read the machine's files: every
        /// file a scene uses comes with it.
    void            AllowDiskFiles( bool bAllow );

        /// While one exists, files a scene names are collected as it is
        /// written, to go into an archive (or out beside a JSON file).
    class CFileCollector
    {
        public:
                        CFileCollector( void );
                       ~CFileCollector( void );
                /// The files, name and data, in the order they were named.
            const std::vector< std::pair< std::string, std::shared_ptr<const std::string> > > &Files( void ) const { return m_aoFiles; }
                /// Adds a file; returns the name to write in the scene, which
                /// is strName unless another file already has it.
            std::string Add( const std::string &strName, const std::shared_ptr<const std::string> &pData );
        private:
            std::vector< std::pair< std::string, std::shared_ptr<const std::string> > > m_aoFiles;
            CFileCollector *m_pPrevious;
                        CFileCollector( const CFileCollector & );
            CFileCollector &operator =( const CFileCollector & );
    };

        /// The name to write in a scene for a file it uses: with a collector,
        /// the file goes in with it (pData; strName is its name); otherwise a
        /// path relative to where the scene is saved (from strAbsolute).
    std::string     SceneFileName( const std::string &strName, const std::string &strAbsolute,
                                   const std::shared_ptr<const std::string> &pData );

        /// What reading a scene depends on, on this thread: the place being
        /// read, the scene's directory and archive folder, and the archive
        /// and side data it reads files from. Made on the thread reading a
        /// scene and put in place on another (CUseReadContext), so that
        /// thread can read a part of the scene as this one would.
    class CReadContext
    {
        public:
                        CReadContext( void );
        private:
            friend class CUseReadContext;
            std::vector<std::string>    m_astrWhere;
            std::string                 m_strBaseDirectory;
            std::string                 m_strArchiveFolder;
            IASLib::CResourceFile      *m_pArchive;
            const SDataSet             *m_pDataSource;
    };
        /// While one exists, this thread reads as the one that made oContext
        /// did (with its own errors), and afterwards as it did before.
    class CUseReadContext
    {
        public:
            explicit    CUseReadContext( const CReadContext &oContext );
                       ~CUseReadContext( void );
        private:
            std::vector<std::string>    m_astrWhere;
            std::string                 m_strBaseDirectory;
            std::string                 m_strArchiveFolder;
            IASLib::CResourceFile      *m_pArchive;
            const SDataSet             *m_pDataSource;
            std::string                 m_strError;
                        CUseReadContext( const CUseReadContext & );
            CUseReadContext &operator =( const CUseReadContext & );
    };

        /// Records an error at the current place and returns FALSE.
    BOOL            Fail( const std::string &strMessage );
        /// Records an error that already names its place (one another
        /// thread found, from its GetError), unless one is recorded already,
        /// and returns FALSE.
    BOOL            KeepError( const std::string &strError );
        /// The last error recorded, with its place.
    const std::string &GetError( void );
    void            ClearError( void );

        /// The JSON object field strKey, or NULL if it is missing. Fails (and
        /// returns NULL) if oNode is not an object.
    const IASLib::CJsonNode *Field( const IASLib::CJsonNode &oNode, const char *strKey, BOOL bRequired );

        /// Fails if oNode has a field not in astrFields (a NULL-terminated
        /// list; "type" is always allowed), so typos are reported.
    BOOL            OnlyFields( const IASLib::CJsonNode &oNode, const char *const *astrFields );
        /// The "type" of a JSON object, or of a plain string ("corners" for
        /// { "type": "corners" }). Fails if there is none.
    BOOL            GetType( const IASLib::CJsonNode &oNode, std::string &strType );

    BOOL            GetNumber( const IASLib::CJsonNode &oNode, const char *strKey, FLT &nValue, BOOL bRequired );
    BOOL            GetInt( const IASLib::CJsonNode &oNode, const char *strKey, int &nValue, int nMin, int nMax, BOOL bRequired );
    BOOL            GetBool( const IASLib::CJsonNode &oNode, const char *strKey, BOOL &bValue, BOOL bRequired );
    BOOL            GetString( const IASLib::CJsonNode &oNode, const char *strKey, std::string &strValue, BOOL bRequired );
    BOOL            GetVector( const IASLib::CJsonNode &oNode, const char *strKey, CVector &oValue, BOOL bRequired );
    BOOL            GetColor( const IASLib::CJsonNode &oNode, const char *strKey, CColor &oValue, BOOL bRequired );
        /// An angle, given in degrees.
    BOOL            GetAngle( const IASLib::CJsonNode &oNode, const char *strKey, FLT &nRadians, BOOL bRequired );
        /// A vector given as a JSON [x, y, z] array.
    BOOL            ToVector( const IASLib::CJsonNode &oNode, CVector &oValue );

        /// A number rounded as scene files write it: to six decimal places.
    double          Rounded( double dValue );

    void            PutNumber( IASLib::CObjectNode &oNode, const char *strKey, FLT nValue );
    void            PutBool( IASLib::CObjectNode &oNode, const char *strKey, BOOL bValue );
    void            PutVector( IASLib::CObjectNode &oNode, const char *strKey, const CVector &oValue );
    void            PutColor( IASLib::CObjectNode &oNode, const char *strKey, const CColor &oValue );
        /// Adds an [x, y, z] array to an array.
    void            AddVector( IASLib::CArrayNode &oArray, const CVector &oValue );
        /// Writes an angle in degrees.
    void            PutAngle( IASLib::CObjectNode &oNode, const char *strKey, FLT nRadians );

        /// JSON text for a scene file: indented by four spaces, arrays of
        /// numbers kept on one line, and floating-point numbers rounded to
        /// six decimal places. (Compact text for the network is not rounded.)
    std::string     Write( const IASLib::CJsonNode &oNode );
        /// Parses JSON text. Returns NULL (and records why) if it is not
        /// valid JSON. The caller owns the tree.
    IASLib::CJsonNode *Parse( const std::string &strText );
}

#endif // __SCENEJSON_H__
