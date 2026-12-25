#include "Globals.h"

#include "Scene.h"
#include "ImageFile.h"
#include "ImageWriter.h"
#include "ColorModel.h"
#include "ImageFile.h"
#include "TaskMaster.h"
#include "LensFlare.h"
#include "Passes.h"
#include "Color.h"
#include "Threading/Thread.h"
#include "WireProtocol.h"
#include "MsgTag.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <functional>

CTaskMaster::CTaskMaster( void ) :
    m_nTasks( 0 ),
    m_nTileSize( RAY_DEFAULT_TILE_SIZE ),
    m_bTracing( false ),
    m_bStop( false ),
    m_nStatus( 0 ),
    m_nRaysTraced( 0 ),
    m_nTrace( 0 ),
    m_nStopAfter( 0 ),
    m_nResumedPixels( 0 ),
    m_nTileLimitMs( 0 ),
    m_nTilesTimedOut( 0 ),
    m_bFrameStep( FALSE ),
    m_nFrame( 0.0 ),
    m_nStatusMs( 0 ),
    m_nProgressive( 0 )
{
}

void CTaskMaster::SetProgressive( int nCoarsest )
{
    int nStep = 0;

        // The power of two at or below it, 2 to 64.
    if ( nCoarsest >= 2 )
    {
        nStep = 2;
        while ( nStep * 2 <= nCoarsest && nStep < 64 )
            nStep *= 2;
    }
    m_nProgressive = nStep;
}

CTaskMaster::SEngineStats &CTaskMaster::EngineFor( int nTask )
{
    int nEngine = EngineOf( nTask );

    if ( nEngine < 0 )
        nEngine = 0;
    if ( (size_t)nEngine >= m_aoEngines.size() )
        m_aoEngines.resize( (size_t)nEngine + 1 );

    SEngineStats &oEngine = m_aoEngines[ (size_t)nEngine ];

    if ( oEngine.strName.empty() )
    {
        oEngine.strName = EngineName( nEngine );
        oEngine.nTasks = EngineTasks( nEngine );
    }
    return oEngine;
}

std::vector<CTaskMaster::SEngineStats> CTaskMaster::GetEngineStats( void ) const
{
    std::vector<SEngineStats>   aoEngines;
    long long                   nNow = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::steady_clock::now().time_since_epoch() ).count();

    for ( size_t nEngine = 0; nEngine < m_aoEngines.size(); nEngine++ )
    {
        SEngineStats oEngine = m_aoEngines[ nEngine ];

        if ( oEngine.strName.empty() )
            continue;       // a number no engine has
            // The trace going on counts up to now.
        if ( m_bTracing && oEngine.nTraceFirstMs >= 0 )
            oEngine.dActiveSeconds += (double)( nNow - oEngine.nTraceFirstMs ) / 1000.0;
        oEngine.bLive = FALSE;
        oEngine.nShare = (std::min)( EngineShare( (int)nEngine ), oEngine.nTasks );
        for ( size_t nTask = 0; nTask < m_abLive.size(); nTask++ )
        {
            if ( m_abLive[ nTask ] && EngineOf( (int)nTask ) == (int)nEngine )
                oEngine.bLive = TRUE;
        }
        aoEngines.push_back( oEngine );
    }
    return aoEngines;
}

void CTaskMaster::TaskStarted( int nTask )
{
    if ( nTask < 0 )
        return;
    if ( (size_t)nTask >= m_abLive.size() )
    {
        m_abLive.resize( (size_t)nTask + 1, 0 );
        m_anSceneTrace.resize( (size_t)nTask + 1, 0 );
    }
    m_abLive[ (size_t)nTask ] = 1;
    m_anSceneTrace[ (size_t)nTask ] = 0;
    if ( nTask >= m_nTasks )
        m_nTasks = nTask + 1;
}

void CTaskMaster::ForgetTasks( void )
{
    SEvent oEvent;

    m_abLive.clear();
    m_anSceneTrace.clear();
    m_nTasks = 0;
    while ( m_oEvents.TryPop( oEvent ) )
        ;
}

int CTaskMaster::GetTaskCount( void ) const
{
    return (int)std::count( m_abLive.begin(), m_abLive.end(), (char)1 );
}

void CTaskMaster::RequestStop( void )
{
    SEvent  oWake;

    m_bStop = true;
    oWake.nKind = SEvent::EVENT_WAKE;
    PostEvent( std::move( oWake ) );
}

BOOL CTaskMaster::EndTrace( void )
{
    int     nCount = 0;

    RequestStop();

    while ( ( m_bTracing ) && ( nCount < 100 ) )
    {
        nCount++;
        IASLib::CThread::Millisleep( 100 );
    }
    EndTasks();
    m_bTracing = false;
    return ( nCount < 100 );
}

namespace
{
        // A checkpoint file: this header, then each tile that came in, framed
        // as on the wire (MESSAGE_PIXELS, a 4-byte big-endian length, the
        // pixels message).
    const char      CHECKPOINT_MAGIC[ 8 ] = { 'R', 'A', 'Y', 'C', 'K', 'P', 'T', '1' };
    const size_t    CHECKPOINT_HEADER = 8 + 8 + 4 + 4;

        // A tile handed out to a task.
    struct SOut
    {
        STile       oTile;
        long long   nGivenMs = 0;
        BOOL        bTimedOut = FALSE;     // since given to another
    };

    long long NowMs( void )
    {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch() ).count();
    }

    struct SSaved
    {
        STile               oTile;
        CRayCounts          oCounts;
        std::vector<double> anColors;
    };

        // 64-bit FNV-1a, of the scene's compact JSON.
    uint64_t SceneKey( const std::string &strJson )
    {
        uint64_t nHash = 14695981039346656037ull;

        for ( unsigned char nByte : strJson )
        {
            nHash ^= nByte;
            nHash *= 1099511628211ull;
        }
        return nHash;
    }

    void PutBig( std::string &strOut, uint64_t nValue, int nBytes )
    {
        for ( int nByte = nBytes - 1; nByte >= 0; nByte-- )
            strOut.push_back( (char)( ( nValue >> ( nByte * 8 ) ) & 0xFF ) );
    }

    uint64_t GetBig( const unsigned char *pBytes, int nBytes )
    {
        uint64_t nValue = 0;

        for ( int nByte = 0; nByte < nBytes; nByte++ )
            nValue = ( nValue << 8 ) | pBytes[ nByte ];
        return nValue;
    }

    std::string CheckpointHeader( uint64_t nKey, int nWidth, int nHeight )
    {
        std::string strHeader( CHECKPOINT_MAGIC, sizeof( CHECKPOINT_MAGIC ) );

        PutBig( strHeader, nKey, 8 );
        PutBig( strHeader, (uint32_t)nWidth, 4 );
        PutBig( strHeader, (uint32_t)nHeight, 4 );
        return strHeader;
    }

    std::string CheckpointFrame( const std::string &strPayload )
    {
        std::string strFrame( 1, (char)MESSAGE_PIXELS );

        PutBig( strFrame, (uint32_t)strPayload.size(), 4 );
        return strFrame + strPayload;
    }

        // Reads a checkpoint's tiles. A missing or empty file has none; one
        // cut short (a crash while writing) has those before the cut. FALSE
        // if the file is of another scene or size, or isn't a checkpoint.
    BOOL ReadCheckpoint( const std::string &strFile, const std::string &strHeader, std::vector<SSaved> &aoSaved,
                         std::string &strError )
    {
        FILE *pFile = fopen( strFile.c_str(), "rb" );

        aoSaved.clear();
        if ( pFile == NULL )
            return TRUE;

        std::string     strData;
        char            achBuffer[ 65536 ];
        size_t          nRead;

        while ( ( nRead = fread( achBuffer, 1, sizeof( achBuffer ), pFile ) ) > 0 )
            strData.append( achBuffer, nRead );
        fclose( pFile );
        if ( strData.empty() )
            return TRUE;
        if ( strData.size() < CHECKPOINT_HEADER || memcmp( strData.data(), CHECKPOINT_MAGIC, sizeof( CHECKPOINT_MAGIC ) ) != 0 )
        {
            strError = strFile + " isn't a checkpoint file";
            return FALSE;
        }
        if ( strData.compare( 0, CHECKPOINT_HEADER, strHeader ) != 0 )
        {
            strError = strFile + " is a checkpoint of another scene or image size; delete it to start afresh";
            return FALSE;
        }

        size_t nAt = CHECKPOINT_HEADER;

        while ( nAt + 5 <= strData.size() )
        {
            const unsigned char *pBytes = (const unsigned char *)strData.data() + nAt;
            size_t               nLength = (size_t)GetBig( pBytes + 1, 4 );
            SSaved               oSaved;
            uint32_t             nTrace;

            if ( pBytes[ 0 ] != MESSAGE_PIXELS || nAt + 5 + nLength > strData.size() ||
                 ! RayWire::DecodePixels( strData.substr( nAt + 5, nLength ), nTrace, oSaved.oTile, oSaved.oCounts, oSaved.anColors ) )
                break;      // cut short
            aoSaved.push_back( std::move( oSaved ) );
            nAt += 5 + nLength;
        }
        return TRUE;
    }
}

BOOL CTaskMaster::TraceScene( CScene &oScene, CImageFile &oImageFile )
{
    CSettings                       &oSettings = oScene.GetSettings();
    int                             nWidth = oSettings.GetImageWidth();
    int                             nHeight = oSettings.GetImageHeight();
    CImageWriter                    oWriter( oImageFile, oScene.GetCamera().GetColorModel(), oScene.GetCamera().GetExposure() );
    std::deque<STile>               aoTiles;            // not handed out yet
    std::vector<std::vector<SOut>>  aaoOut;             // handed out, by task
    std::deque<int>                 anIdle;             // tasks waiting for a tile
    long long                       nPixelsLeft = (long long)nWidth * (long long)nHeight;
    long long                       nPixels = nPixelsLeft;
    uint32_t                        nTrace = ++m_nTrace;
    int                             nNewTiles = 0;
    double                          nSlowestMsPerPixel = 0.0;   // the slowest tile so far
    long long                       nStatusDueMs = -1;          // when the status is next due
    FILE                           *pCheckpoint = NULL;
    BOOL                            bRetVal = TRUE;

    m_nRaysTraced = 0;
    m_nResumedPixels = 0;
    m_nTilesTimedOut = 0;
    m_nTilesTakenOver = 0;
    m_oRayCounts.Clear();
    m_strLastError.clear();
        // A color model that works on the whole image (film) needs every
        // pixel's linear color.
    if ( oScene.GetCamera().GetColorModel().NeedsWholeImage() && ! oImageFile.KeepsLinear() )
        oImageFile.KeepLinear();
        // Bloom spreads light over the whole image once it is in, and the
        // denoiser blurs it, guided by the passes: every pixel's color (and
        // its passes) is kept until then.
    const CBloom                    &oBloom = oScene.GetCamera().GetBloom();
    const CDenoise                  &oDenoise = oScene.GetCamera().GetDenoise();
    std::vector<FLT>                anWhole;
    std::vector<double>             anPasses;

    if ( oDenoise.IsOn() )
        oSettings.SetPasses( TRUE );
    const CFilters                  &oFilters = oScene.GetCamera().GetFilters();

    const CLens                    *pFlareLens = oScene.GetCamera().GetLens();
    BOOL                            bFlare = ( pFlareLens && pFlareLens->GetFlare().bOn && ! oScene.GetCamera().IsPanorama() ) ? TRUE : FALSE;

    m_oFlareReport = CLensFlare::SReport();
    if ( ( oBloom.IsOn() || oDenoise.IsOn() || oFilters.NeedsWholeImage() || bFlare ) && nWidth > 0 && nHeight > 0 )
        anWhole.assign( (size_t)nWidth * (size_t)nHeight * 3, 0.0 );
    if ( oDenoise.IsOn() && nWidth > 0 && nHeight > 0 )
        anPasses.assign( (size_t)nWidth * (size_t)nHeight * RayPasses::VALUES, 0.0 );
    if ( ( GetTaskCount() <= 0 ) || ( nWidth <= 0 ) || ( nHeight <= 0 ) )
    {
        m_strLastError = ( GetTaskCount() <= 0 ) ? "There are no tasks to trace with" : "The image has no pixels";
        return FALSE;
    }

        // What a checkpoint holds: those pixels are done.
    std::vector<SSaved>             aoSaved;
    std::vector<char>               abDone;
    std::string                     strHeader;

        // Which pixels are in, so a tile that comes in twice (one that was
        // late, and given to another) counts once.
    abDone.assign( (size_t)nWidth * (size_t)nHeight, 0 );

        // A progressive trace's passes (SetProgressive): each pixel's pass
        // is the coarsest step both its x and y are multiples of; how many
        // pixels each pass has to go; and, by pixel, the step of the block
        // whose color it shows (255: none yet, 0: its own).
    int                             nProgressive = m_nProgressive;
    std::vector<long long>          anPassLeft;
    std::vector<unsigned char>      abShown;
    int                             nPassesDone = 0;     // passes called back, coarsest first

    auto PassOf = [ & ]( int nX, int nY )
    {
        int nStep = 1;

        while ( nStep < nProgressive && ( nX % ( nStep * 2 ) ) == 0 && ( nY % ( nStep * 2 ) ) == 0 )
            nStep *= 2;
        return nStep;
    };
        // Passes numbered from the coarsest, 0.
    auto PassIndex = [ & ]( int nStep )
    {
        int nIndex = 0;

        for ( int nAt = nProgressive; nAt > nStep; nAt /= 2 )
            nIndex++;
        return nIndex;
    };
    if ( nProgressive > 0 )
    {
        int nPasses = PassIndex( 1 ) + 1;

        anPassLeft.assign( (size_t)nPasses, 0 );
        for ( int nStep = nProgressive; nStep >= 1; nStep /= 2 )
        {
            STile oAll;

            oAll.nWidth = nWidth;
            oAll.nHeight = nHeight;
            oAll.nStep = nStep;
            oAll.nSkip = ( nStep < nProgressive ) ? 1 : 0;
            anPassLeft[ (size_t)PassIndex( nStep ) ] = oAll.Pixels();
        }
        abShown.assign( (size_t)nWidth * (size_t)nHeight, 255 );
    }
        // Calls back each pass that is in (but the last, which waits for
        // the finished image), coarsest first.
    auto PassesDone = [ & ]( void )
    {
        while ( nProgressive > 0 && nPassesDone + 1 < (int)anPassLeft.size() && anPassLeft[ (size_t)nPassesDone ] <= 0 )
        {
            int nStep = nProgressive >> nPassesDone;

            nPassesDone++;
            if ( m_fnPass )
                m_fnPass( *this, nStep );
        }
    };
    if ( ! m_strCheckpoint.empty() )
    {
        strHeader = CheckpointHeader( SceneKey( oScene.ToJson( TRUE ) ), nWidth, nHeight );
        if ( ! ReadCheckpoint( m_strCheckpoint, strHeader, aoSaved, m_strLastError ) )
            return FALSE;

            // Written afresh, without any cut-short tile at its end.
        pCheckpoint = fopen( m_strCheckpoint.c_str(), "wb" );
        if ( pCheckpoint == NULL )
        {
            m_strLastError = "Couldn't write the checkpoint " + m_strCheckpoint;
            return FALSE;
        }
        fwrite( strHeader.data(), 1, strHeader.size(), pCheckpoint );
    }

        // A tile's pixels are in: into the image (and anything kept for
        // the whole image).
    auto Accept = [ & ]( const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors, BOOL bPasses )
    {
        size_t      nTilePixels = (size_t)oTile.Pixels();
        size_t      nAt = 0;
        long long   nNew = 0;       // pixels not done before

        oTile.ForEach( [ & ]( int nX, int nY )
        {
            size_t  nPixel = ( (size_t)nY * (size_t)nWidth ) + (size_t)nX;
            CColor  oColor( (FLT)anColors[ nAt ], (FLT)anColors[ nAt + 1 ], (FLT)anColors[ nAt + 2 ] );

            oWriter.PutPixel( nX, nY, oColor );
            if ( ! anWhole.empty() )
            {
                anWhole[ nPixel * 3 ] = (FLT)anColors[ nAt ];
                anWhole[ nPixel * 3 + 1 ] = (FLT)anColors[ nAt + 1 ];
                anWhole[ nPixel * 3 + 2 ] = (FLT)anColors[ nAt + 2 ];
            }
            if ( ! abDone[ nPixel ] )
            {
                nNew++;
                abDone[ nPixel ] = 1;
                if ( nProgressive > 0 )
                {
                        // Its pass has one pixel fewer to go, and the
                        // block it stands for shows its color where
                        // nothing finer has come in yet.
                    int nStep = PassOf( nX, nY );

                    anPassLeft[ (size_t)PassIndex( nStep ) ]--;
                    abShown[ nPixel ] = 0;
                    for ( int nFillY = nY; nFillY < (std::min)( nY + nStep, nHeight ); nFillY++ )
                    {
                        for ( int nFillX = nX; nFillX < (std::min)( nX + nStep, nWidth ); nFillX++ )
                        {
                            size_t nFill = ( (size_t)nFillY * (size_t)nWidth ) + (size_t)nFillX;

                            if ( abShown[ nFill ] > nStep )
                            {
                                abShown[ nFill ] = (unsigned char)nStep;
                                oWriter.PutPixel( nFillX, nFillY, oColor );
                            }
                        }
                    }
                }
            }
            nAt += 3;
        } );
        if ( bPasses )
        {
                // The passes follow the tile's colors.
            size_t nPixel = 0;

            oTile.ForEach( [ & ]( int nX, int nY )
            {
                const double *pPasses = &anColors[ ( nTilePixels * 3 ) + ( nPixel * RayPasses::VALUES ) ];

                oImageFile.PutPasses( nX, nY, pPasses );
                if ( ! anPasses.empty() )
                {
                    size_t nAtImage = ( (size_t)nY * (size_t)nWidth ) + (size_t)nX;

                    std::copy( pPasses, pPasses + RayPasses::VALUES, &anPasses[ nAtImage * RayPasses::VALUES ] );
                }
                nPixel++;
            } );
        }
        nPixelsLeft -= nNew;
        m_nRaysTraced += (long long)oCounts.anCounts[ CRayCounts::CAMERA ];
        m_oRayCounts.Add( oCounts );
        m_nStatus = (int)( ( ( nPixels - nPixelsLeft ) * 10000 ) / nPixels );
    };

        // Whether a tile's pixels are a whole tile of colors (and passes).
    auto Fits = [ & ]( const STile &oTile, const std::vector<double> &anColors, BOOL &bPasses )
    {
        size_t nTilePixels = (size_t)oTile.Pixels();

        bPasses = ( anColors.size() == nTilePixels * ( 3 + RayPasses::VALUES ) ) ? TRUE : FALSE;
        return bPasses || anColors.size() == nTilePixels * 3;
    };

        // The checkpoint's tiles go in first, and back into the file.
    for ( const SSaved &oSaved : aoSaved )
    {
        const STile &oTile = oSaved.oTile;
        BOOL         bPasses;

        if ( oTile.nLeft < 0 || oTile.nTop < 0 || oTile.nWidth <= 0 || oTile.nHeight <= 0 ||
             oTile.nLeft + oTile.nWidth > nWidth || oTile.nTop + oTile.nHeight > nHeight ||
             ! Fits( oTile, oSaved.anColors, bPasses ) || bPasses != oSettings.GetPasses() )
            continue;

        BOOL bAlready = FALSE;

        oTile.ForEach( [ & ]( int nX, int nY )
        {
            if ( abDone[ ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ] )
                bAlready = TRUE;
        } );
        if ( bAlready )
            continue;
        Accept( oTile, oSaved.oCounts, oSaved.anColors, bPasses );
        m_nResumedPixels += oTile.Pixels();

        std::string strFrame = CheckpointFrame( RayWire::EncodePixels( 0, oTile, oSaved.oCounts, oSaved.anColors ) );

        fwrite( strFrame.data(), 1, strFrame.size(), pCheckpoint );
    }
    aoSaved.clear();
    PassesDone();
    if ( pCheckpoint )
        fflush( pCheckpoint );

        // How much of a tile is done already: 0 none, 1 some, 2 all.
    auto DoneIn = [ & ]( const STile &oTile )
    {
        long long nDone = 0;

        if ( abDone.empty() )
            return 0;
        oTile.ForEach( [ & ]( int nX, int nY )
        {
            nDone += abDone[ ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ];
        } );
        return ( nDone == 0 ) ? 0 : ( nDone == oTile.Pixels() ) ? 2 : 1;
    };

        // Whether a tile is big enough to split: a side more than 8 of its
        // pixels across.
    auto Splits = [ & ]( const STile &oTile )
    {
        return oTile.nWidth > 8 * oTile.nStep || oTile.nHeight > 8 * oTile.nStep;
    };

        // Splits a tile into quarters (halving each side bigger than 8 of
        // its pixels), in reading order, as the end of a trace does; a part
        // with none of a sparse tile's pixels is left out.
    auto Quarters = [ & ]( const STile &oBig, std::vector<STile> &aoParts )
    {
        int     nW1 = ( oBig.nWidth > 8 * oBig.nStep ) ? oBig.nWidth / 2 : oBig.nWidth;
        int     nH1 = ( oBig.nHeight > 8 * oBig.nStep ) ? oBig.nHeight / 2 : oBig.nHeight;
        STile   oPart = oBig;

        aoParts.clear();
        auto Add = [ & ]( int nLeft, int nTop, int nW, int nH )
        {
            oPart.nLeft = nLeft;
            oPart.nTop = nTop;
            oPart.nWidth = nW;
            oPart.nHeight = nH;
            if ( oPart.Pixels() > 0 )
                aoParts.push_back( oPart );
        };
        Add( oBig.nLeft, oBig.nTop, nW1, nH1 );
        if ( oBig.nWidth > nW1 )
            Add( oBig.nLeft + nW1, oBig.nTop, oBig.nWidth - nW1, nH1 );
        if ( oBig.nHeight > nH1 )
            Add( oBig.nLeft, oBig.nTop + nH1, nW1, oBig.nHeight - nH1 );
        if ( oBig.nHeight > nH1 && oBig.nWidth > nW1 )
            Add( oBig.nLeft + nW1, oBig.nTop + nH1, oBig.nWidth - nW1, oBig.nHeight - nH1 );
    };

        // Queues what of a tile isn't done: the tiles a checkpoint holds
        // were whole tiles or such quarters of them.
    std::function<void( const STile & )> Queue = [ & ]( const STile &oTile )
    {
        int nDone = DoneIn( oTile );

        if ( nDone == 2 || oTile.Pixels() == 0 )
            return;
        if ( nDone == 1 && Splits( oTile ) )
        {
            std::vector<STile> aoParts;

            Quarters( oTile, aoParts );
            for ( const STile &oPart : aoParts )
                Queue( oPart );
            return;
        }
        aoTiles.push_back( oTile );
    };

        // GPU and CPU tasks both (2026-alpha-0.38.5.1): the tiles are queued
        // at the GPU's size, and a CPU task splits the one it takes down to
        // the tile size, the rest going back where it was. A pixel comes out
        // the same in any tile.
    bool bMixed = false;

    {
        int nGpu = 0;

        for ( int nTask = 0; nTask < (int)m_abLive.size(); nTask++ )
        {
            if ( m_abLive[ (size_t)nTask ] && TaskOnGpu( nTask ) )
                nGpu++;
        }
        bMixed = ( nGpu > 0 && nGpu < GetTaskCount() );
    }

        // Tiles in reading order, so the image fills from the top; or,
        // progressive, a pass at a time, coarse to fine, each pass's tiles
        // in reading order and about as many pixels as a whole tile.
    for ( int nStep = ( nProgressive > 0 ) ? nProgressive : 1; nStep >= 1; nStep /= 2 )
    {
        long long nSide = (long long)( ( bMixed && m_nGpuTileSize > m_nTileSize ) ? m_nGpuTileSize : m_nTileSize ) * (long long)nStep;
        int       nTileSide = (int)(std::min)( nSide, (long long)4096 );

        for ( int nTop = 0; nTop < nHeight; nTop += nTileSide )
        {
            for ( int nLeft = 0; nLeft < nWidth; nLeft += nTileSide )
            {
                STile oTile;

                oTile.nLeft = nLeft;
                oTile.nTop = nTop;
                oTile.nWidth = (std::min)( nTileSide, nWidth - nLeft );
                oTile.nHeight = (std::min)( nTileSide, nHeight - nTop );
                oTile.nStep = nStep;
                oTile.nSkip = ( nProgressive > 0 && nStep < nProgressive ) ? 1 : 0;
                Queue( oTile );
            }
        }
    }
        // A progressive trace paints most pixels several times (a block,
        // then finer ones, then its own): a file's pixels are kept in
        // memory meanwhile, and written once at the end.
    if ( nProgressive > 0 )
        oImageFile.HoldInMemory( TRUE );
    m_bTracing = true;
    m_bStop = false;
    if ( m_nResumedPixels == 0 )
        m_nStatus = 0;

    auto Grow = [ & ]( int nTask )
    {
        if ( nTask >= 0 && (size_t)nTask >= aaoOut.size() )
            aaoOut.resize( (size_t)nTask + 1 );
    };

        // A task is gone: its unfinished tiles go back at the front.
    auto Lose = [ & ]( int nTask )
    {
        if ( nTask < 0 || (size_t)nTask >= m_abLive.size() || ! m_abLive[ (size_t)nTask ] )
            return;
        Grow( nTask );
        m_abLive[ (size_t)nTask ] = 0;
        std::vector<SOut> &aoOut = aaoOut[ (size_t)nTask ];
        for ( size_t nIndex = aoOut.size(); nIndex > 0; nIndex-- )
        {
                // A tile that timed out is in the queue already.
            if ( ! aoOut[ nIndex - 1 ].bTimedOut && DoneIn( aoOut[ nIndex - 1 ].oTile ) != 2 )
                aoTiles.push_front( aoOut[ nIndex - 1 ].oTile );
        }
        aoOut.clear();
        anIdle.erase( std::remove( anIdle.begin(), anIdle.end(), nTask ), anIdle.end() );
    };

        // Progressive, a pass's tiles go out only once the pass two before it
        // is in, so the picture sharpens pass by pass rather than the fast
        // tasks running ahead to fine passes at the top while the coarse one
        // is still out; the pass between keeps every task busy meanwhile.
    auto MayGive = [ & ]( const STile &oTile )
    {
        return nProgressive <= 0 || PassIndex( oTile.nStep ) <= nPassesDone + 1;
    };

        // Gives a task the next tile, or lets it wait for one. FALSE if it
        // waits.
    auto Give = [ & ]( int nTask )
    {
        if ( nTask < 0 || (size_t)nTask >= m_abLive.size() || ! m_abLive[ (size_t)nTask ] )
            return TRUE;
            // A tile that timed out may have come in since.
        while ( ! aoTiles.empty() && DoneIn( aoTiles.front() ) == 2 )
            aoTiles.pop_front();
            // A thread with nothing left takes over the tile the GPU is at
            // (1.2): the tile goes out again, in the threads' pieces, and
            // whichever traces a pixel first has it. The GPU cannot be told
            // how long a tile will take it, and takes as long over a tile
            // as over its slowest pixel.
        if ( bMixed && ! TaskOnGpu( nTask ) && ( aoTiles.empty() || ! MayGive( aoTiles.front() ) ) )
        {
            for ( int nOther = 0; nOther < (int)aaoOut.size(); nOther++ )
            {
                if ( ! TaskOnGpu( nOther ) )
                    continue;
                for ( SOut &oOut : aaoOut[ (size_t)nOther ] )
                {
                    if ( ! oOut.bTimedOut && DoneIn( oOut.oTile ) != 2 )
                    {
                        oOut.bTimedOut = TRUE;
                        aoTiles.push_front( oOut.oTile );
                        m_nTilesTakenOver++;
                    }
                }
            }
        }
        if ( aoTiles.empty() || ! MayGive( aoTiles.front() ) )
        {
            anIdle.push_back( nTask );
            return FALSE;
        }

            // Near the end (of the trace, or of the passes that may go out
            // yet), the last big tiles would leave tasks idle while one or
            // two finish, so the tiles still waiting are split into
            // quarters (down to 8 pixels) as they're handed out. A pixel
            // comes out the same in any tile, so the image doesn't change.
        int nLive = (int)std::count( m_abLive.begin(), m_abLive.end(), (char)1 );
        int nWaiting = ( nProgressive > 0 ) ? (int)std::count_if( aoTiles.begin(), aoTiles.end(), MayGive ) : (int)aoTiles.size();

            // Beside the GPU the tiles wait at its size, each as many of the
            // CPU's as it will be split into.
        if ( bMixed )
        {
            long long nUnits = 0;

            for ( const STile &oAt : aoTiles )
            {
                if ( MayGive( oAt ) )
                    nUnits += (long long)( ( oAt.nWidth + m_nTileSize * oAt.nStep - 1 ) / ( m_nTileSize * oAt.nStep ) ) *
                              (long long)( ( oAt.nHeight + m_nTileSize * oAt.nStep - 1 ) / ( m_nTileSize * oAt.nStep ) );
            }
            nWaiting = (int)(std::min)( nUnits, (long long)1000000 );
        }

            // One task alone has nobody to leave idle, and the GPU takes as
            // long over a small tile as over its slowest pixel (1.2).
        while ( nLive > 1 && ! aoTiles.empty() && nWaiting < 2 * nLive && Splits( aoTiles.front() ) )
        {
            std::vector<STile> aoParts;

            Quarters( aoTiles.front(), aoParts );
            aoTiles.pop_front();
            for ( size_t nIndex = aoParts.size(); nIndex > 0; nIndex-- )
                aoTiles.push_front( aoParts[ nIndex - 1 ] );
            nWaiting += (int)aoParts.size() - 1;
        }

        size_t nPick = 0;

        if ( bMixed )
        {
                // The GPU takes the biggest tile with no patch surface (the
                // last of them: the threads cut into the first), else the
                // biggest (1.2): a tile takes it as long as its slowest
                // pixel, however small, so the pieces the threads leave are
                // its last choice. A CPU task takes the first tile with a
                // patch surface, else the first.
            bool   bGpu = TaskOnGpu( nTask ) ? true : false;
            size_t nWhole = (size_t)-1;
            size_t nWholePatch = (size_t)-1;
            size_t nPatch = (size_t)-1;

            for ( size_t nAt = 0; nAt < aoTiles.size() && MayGive( aoTiles[ nAt ] ); nAt++ )
            {
                const STile &oAt = aoTiles[ nAt ];

                if ( DoneIn( oAt ) == 2 )
                    continue;

                bool bPatches = TileHasPatches( oAt ) ? true : false;

                if ( bPatches && nPatch == (size_t)-1 )
                    nPatch = nAt;
                size_t &nBig = bPatches ? nWholePatch : nWhole;

                if ( nBig == (size_t)-1 || oAt.Pixels() >= aoTiles[ nBig ].Pixels() )
                    nBig = nAt;
                if ( ! bGpu && nPatch != (size_t)-1 )
                    break;
            }
            if ( bGpu )
            {
                size_t nTake = ( nWhole != (size_t)-1 ) ? nWhole : nWholePatch;

                if ( nTake == (size_t)-1 && nLive > 1 )
                {
                    anIdle.push_back( nTask );
                    return FALSE;
                }
                nPick = ( nTake != (size_t)-1 ) ? nTake : 0;
            }
            else
                nPick = ( nPatch != (size_t)-1 ) ? nPatch : 0;
            if ( ! bGpu )
            {
                    // Split to the CPU's size: the first quarter, again, the
                    // others back in its place.
                while ( ( aoTiles[ nPick ].nWidth > m_nTileSize * aoTiles[ nPick ].nStep ||
                          aoTiles[ nPick ].nHeight > m_nTileSize * aoTiles[ nPick ].nStep ) && Splits( aoTiles[ nPick ] ) )
                {
                    std::vector<STile> aoParts;

                    Quarters( aoTiles[ nPick ], aoParts );
                    aoTiles.erase( aoTiles.begin() + (std::ptrdiff_t)nPick );
                    aoTiles.insert( aoTiles.begin() + (std::ptrdiff_t)nPick, aoParts.begin(), aoParts.end() );
                }
            }
        }

        STile oTile = aoTiles[ nPick ];

        aoTiles.erase( aoTiles.begin() + (std::ptrdiff_t)nPick );
        Grow( nTask );
        SOut oOut;

        oOut.oTile = oTile;
        oOut.nGivenMs = NowMs();
        aaoOut[ (size_t)nTask ].push_back( oOut );

        SEngineStats &oEngine = EngineFor( nTask );

        if ( oEngine.nTraceFirstMs < 0 )
            oEngine.nTraceFirstMs = oOut.nGivenMs;
        if ( ! TileToTask( nTask, nTrace, oTile ) )
            Lose( nTask );
        return TRUE;
    };

    BOOL bFrameStep = m_bFrameStep;

    m_bFrameStep = FALSE;

    auto SendScene = [ & ]( int nTask )
    {
        if ( m_anSceneTrace[ (size_t)nTask ] == nTrace )
            return;
            // A task with the last trace's scene steps it to the frame.
        if ( bFrameStep && nTrace > 1 && m_anSceneTrace[ (size_t)nTask ] == nTrace - 1 && FrameToTask( nTask, m_nFrame ) )
        {
            m_anSceneTrace[ (size_t)nTask ] = nTrace;
            return;
        }
        if ( SceneToTask( nTask, oScene ) )
            m_anSceneTrace[ (size_t)nTask ] = nTrace;
        else
            Lose( nTask );
    };

    if ( nPixelsLeft > 0 )
    {
        for ( int nTask = 0; nTask < (int)m_abLive.size(); nTask++ )
        {
            if ( m_abLive[ (size_t)nTask ] )
                SendScene( nTask );
        }
    }

    while ( nPixelsLeft > 0 )
    {
        if ( m_bStop )
        {
            m_strLastError = "The trace was stopped";
            bRetVal = FALSE;
            break;
        }
        if ( GetTaskCount() == 0 && JoinWaitMs() <= 0 )
        {
            m_strLastError = "Every task was lost";
            bRetVal = FALSE;
            break;
        }

            // Each waiting task once: one that gets none waits again (the
            // tiles left wait for a pass to come in, or are not the GPU's).
        for ( size_t nAsk = anIdle.size(); nAsk > 0; nAsk-- )
        {
            int nTask = anIdle.front();

            anIdle.pop_front();
            Give( nTask );
        }

        SEvent oEvent;

            // With tile limits, the soonest a tile handed out runs out of
            // time.
        long long nDeadline = -1;

        if ( m_nTileLimitMs > 0 )
        {
            for ( const std::vector<SOut> &aoOut : aaoOut )
            {
                for ( const SOut &oOut : aoOut )
                {
                    if ( oOut.bTimedOut )
                        continue;

                    double    nPixelsIn = (double)oOut.oTile.Pixels();
                    long long nLimit = (std::max)( (long long)m_nTileLimitMs,
                                                   (long long)( RAY_TILE_LIMIT_MULTIPLE * nSlowestMsPerPixel * nPixelsIn ) );

                    if ( nDeadline < 0 || oOut.nGivenMs + nLimit < nDeadline )
                        nDeadline = oOut.nGivenMs + nLimit;
                }
            }
        }

            // The status is due too.
        if ( m_nStatusMs > 0 && m_fnStatus )
        {
            if ( nStatusDueMs < 0 )
                nStatusDueMs = NowMs() + m_nStatusMs;
            else if ( NowMs() >= nStatusDueMs )
            {
                m_fnStatus( *this );
                nStatusDueMs = NowMs() + m_nStatusMs;
            }
            if ( nDeadline < 0 || nStatusDueMs < nDeadline )
                nDeadline = nStatusDueMs;
        }

        if ( GetTaskCount() > 0 && nDeadline >= 0 )
        {
            long long nWait = nDeadline - NowMs();

            if ( nWait < 0 )
                nWait = 0;
            if ( ! m_oEvents.PopFor( oEvent, (int)(std::min)( nWait + 1, (long long)3600000 ) ) )
            {
                    // Tiles out of time go to other tasks, from the front.
                long long nNow = NowMs();

                for ( std::vector<SOut> &aoOut : aaoOut )
                {
                    for ( SOut &oOut : aoOut )
                    {
                        double    nPixelsIn = (double)oOut.oTile.Pixels();
                        long long nLimit = (std::max)( (long long)m_nTileLimitMs,
                                                       (long long)( RAY_TILE_LIMIT_MULTIPLE * nSlowestMsPerPixel * nPixelsIn ) );

                        if ( m_nTileLimitMs > 0 && ! oOut.bTimedOut && nNow >= oOut.nGivenMs + nLimit && DoneIn( oOut.oTile ) != 2 )
                        {
                            oOut.bTimedOut = TRUE;
                            aoTiles.push_front( oOut.oTile );
                            m_nTilesTimedOut++;
                        }
                    }
                }
                continue;
            }
        }
        else if ( GetTaskCount() > 0 )
            oEvent = m_oEvents.Pop();
        else if ( ! m_oEvents.PopFor( oEvent, JoinWaitMs() ) )
        {
            m_strLastError = "Every task was lost, and none joined in time";
            bRetVal = FALSE;
            break;
        }

        switch ( oEvent.nKind )
        {
            case SEvent::EVENT_REQUEST:
                Give( oEvent.nTask );
                break;

            case SEvent::EVENT_PIXELS:
            {
                if ( oEvent.nTrace != nTrace || oEvent.nTask < 0 || (size_t)oEvent.nTask >= aaoOut.size() )
                    break;      // from a stopped trace

                std::vector<SOut> &aoOut = aaoOut[ (size_t)oEvent.nTask ];
                auto itTile = std::find_if( aoOut.begin(), aoOut.end(), [ & ]( const SOut &oOut )
                {
                    return oOut.oTile.Same( oEvent.oTile );
                } );
                BOOL bPasses;

                if ( itTile == aoOut.end() || ! Fits( oEvent.oTile, oEvent.anColors, bPasses ) )
                    break;

                    // How long tiles take, for their time limits.
                double nTookPerPixel = (double)( NowMs() - itTile->nGivenMs ) / (double)oEvent.oTile.Pixels();

                if ( nTookPerPixel > nSlowestMsPerPixel )
                    nSlowestMsPerPixel = nTookPerPixel;

                long long nGivenMs = itTile->nGivenMs;

                aoOut.erase( itTile );
                if ( DoneIn( oEvent.oTile ) == 2 )
                    break;      // late, and another task's came first
                {
                    SEngineStats &oEngine = EngineFor( oEvent.nTask );
                    long long     nNow = NowMs();

                    oEngine.nTiles++;
                    oEngine.nPixels += oEvent.oTile.Pixels();
                    oEngine.nRays += (unsigned long long)oEvent.oCounts.Total();
                    oEngine.dBusySeconds += (double)( nNow - nGivenMs ) / 1000.0;
                    oEngine.nTraceLastMs = nNow;
                }
                Accept( oEvent.oTile, oEvent.oCounts, oEvent.anColors, bPasses );
                PassesDone();
                if ( pCheckpoint )
                {
                    std::string strFrame = CheckpointFrame( RayWire::EncodePixels( 0, oEvent.oTile, oEvent.oCounts, oEvent.anColors ) );

                    fwrite( strFrame.data(), 1, strFrame.size(), pCheckpoint );
                    fflush( pCheckpoint );
                }
                nNewTiles++;
                if ( m_nStopAfter > 0 && nNewTiles >= m_nStopAfter && nPixelsLeft > 0 )
                    m_bStop = true;
                break;
            }

            case SEvent::EVENT_LOST:
                Lose( oEvent.nTask );
                break;

            case SEvent::EVENT_JOINED:
                TaskStarted( oEvent.nTask );
                Grow( oEvent.nTask );
                SendScene( oEvent.nTask );
                break;

            default:
                break;
        }
    }

    m_bTracing = false;
    for ( SEngineStats &oEngine : m_aoEngines )
    {
        if ( oEngine.nTraceFirstMs >= 0 && oEngine.nTraceLastMs >= oEngine.nTraceFirstMs )
            oEngine.dActiveSeconds += (double)( oEngine.nTraceLastMs - oEngine.nTraceFirstMs ) / 1000.0;
        oEngine.nTraceFirstMs = -1;
        oEngine.nTraceLastMs = -1;
    }
    if ( pCheckpoint )
        fclose( pCheckpoint );
    if ( bRetVal && ! anWhole.empty() )
    {
            // Denoise, then spread the bright light, then write every pixel
            // again.
        if ( oDenoise.IsOn() )
            oDenoise.Apply( anWhole, anPasses, nWidth, nHeight, oScene.GetCamera().GetExposure() );
            // The lens's flare, traced from the lights onto the whole image.
        if ( bFlare )
            CLensFlare::Add( oScene, nWidth, nHeight, anWhole, &m_oFlareReport );
            // Filters over the lens spread the light first, then the lens
            // and film's own glow.
        oFilters.Apply( anWhole, nWidth, nHeight );
        if ( oBloom.IsOn() )
            oBloom.Apply( anWhole, nWidth, nHeight );
        for ( int nY = 0; nY < nHeight; nY++ )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
            {
                size_t nPixel = ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3;

                oWriter.PutPixel( nX, nY, CColor( anWhole[ nPixel ], anWhole[ nPixel + 1 ], anWhole[ nPixel + 2 ] ) );
            }
        }
    }
    if ( bRetVal && oScene.GetCamera().GetColorModel().NeedsWholeImage() )
        oScene.GetCamera().GetColorModel().Finish( oImageFile );
        // The last pass is the finished image.
    if ( bRetVal && nProgressive > 0 && m_fnPass )
        m_fnPass( *this, 1 );
    if ( nProgressive > 0 )
        oImageFile.HoldInMemory( FALSE );
    return bRetVal;
}
