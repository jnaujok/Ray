#include "Globals.h"

#include "Scene.h"
#include "TaskSlave.h"

#include <stdio.h>


BOOL CTaskSlave::RunEngine( void )
{
    std::shared_ptr<CScene> pScene;
    std::unique_ptr<IRenderBackend> pBackend( MakeBackend() );
    BOOL                    bPrepared = FALSE;
    std::vector<double>     anColors;
    STile                   oTile;
    uint32_t                nTrace;

    for ( ;; )
    {
        switch ( FromMaster( pScene, oTile, nTrace ) )
        {
            case FROM_MASTER_SCENE:
                pBackend->Forget();
                bPrepared = FALSE;
                if ( ! RequestWork() )
                    return FALSE;
                break;

            case FROM_MASTER_TILE:
            {
                if ( ! pScene )
                    return FALSE;       // a tile before any scene

                if ( ! bPrepared )
                {
                    std::string strError;

                    if ( ! pBackend->Prepare( *pScene, strError ) )
                    {
                        fprintf( stderr, "The %s backend couldn't take the scene: %s\n", pBackend->Name(), strError.c_str() );
                        return FALSE;
                    }
                    bPrepared = TRUE;
                }

                CRayCounts oCounts;
                long long  nRays = pBackend->TraceTile( *pScene, oTile, anColors, &oCounts );

                    // A backend that failed the tile (the GPU ran out of
                    // memory for it) gives up its task, as a lost engine
                    // does: the tile goes to another, or the trace fails.
                if ( nRays < 0 )
                    return FALSE;

                m_nTilesTraced++;
                m_nRaysTraced += nRays;
                if ( ! PixelsToMaster( nTrace, oTile, oCounts, anColors ) || ! RequestWork() )
                    return FALSE;
                break;
            }

            case FROM_MASTER_FRAME:
                if ( ! pScene || ! m_pGate || ! m_pGate->Pass( *pScene, m_nFrame ) )
                    return FALSE;
                m_pGate.reset();
                pBackend->Forget();
                bPrepared = FALSE;
                if ( ! RequestWork() )
                    return FALSE;
                break;

            case FROM_MASTER_STOP:
                return TRUE;

            default:
                return FALSE;
        }
    }
}

BOOL CFrameGate::Pass( CScene &oScene, FLT nFrame )
{
    BOOL bLast;

    {
        IASLib::CMutexLock oLock( m_mutex );

        m_nArrived++;
        bLast = ( m_nArrived >= m_nExpected ) ? TRUE : FALSE;
    }
    if ( bLast )
    {
            // The others are all waiting here: none traces.
        m_bStepped = oScene.SetFrame( nFrame );
        if ( m_bStepped )
            oScene.PrepareToTrace();
        for ( int nOther = 1; nOther < m_nExpected; nOther++ )
            m_semStepped.Post();
    }
    else
        m_semStepped.Wait();

    IASLib::CMutexLock oLock( m_mutex );

    return m_bStepped;
}
