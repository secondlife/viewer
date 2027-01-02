/**
 * @file lldragdrop32.cpp
 * @brief Handler for Windows specific drag and drop (OS to client) code
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#if LL_WINDOWS

#if LL_OS_DRAGDROP_ENABLED

#include "linden_common.h"

#include "llwindowwin32.h"
#include "llkeyboardwin32.h"
#include "llwindowcallbacks.h"
#include "lldragdropwin32.h"
#include "llmutex.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>

// Longest Drop() waits for the viewer to take the drop, and then again for it to finish
static constexpr DWORD DROP_TIMEOUT_MS = 5000;

// One drop, shared by Drop() on the window thread and the main thread
struct LLDragDropWin32Drop
{
    enum EStatus { PENDING, CLAIMED, CANCELLED };

    std::atomic<EStatus> mStatus{ PENDING };
    std::atomic<DWORD> mEffect{ DROPEFFECT_NONE };
    const HANDLE mDone{ CreateEvent( NULL, TRUE, FALSE, NULL ) };

    ~LLDragDropWin32Drop() { if ( mDone ) CloseHandle( mDone ); }

    // the first caller to leave PENDING decides if the viewer acts
    bool take( EStatus status )
    {
        EStatus expected = PENDING;
        return mStatus.compare_exchange_strong( expected, status );
    }
};

// wait while serving sent messages, so a SendMessage() from the main thread cannot deadlock
static bool wait_serving_sent_messages( HANDLE done, HANDLE abort, DWORD timeout_ms )
{
    const HANDLE handles[] = { done, abort };
    const DWORD count = abort ? 2 : 1; // no abort event if CreateEvent() failed
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;

    for ( ULONGLONG now = GetTickCount64(); now < deadline; now = GetTickCount64() )
    {
        const DWORD result = MsgWaitForMultipleObjects( count, handles, FALSE, DWORD( deadline - now ), QS_SENDMESSAGE );
        if ( result != WAIT_OBJECT_0 + count )
        {
            break; // done, aborted, timed out or failed
        }

        // delivers sent messages only; posted ones stay queued
        MSG msg;
        PeekMessage( &msg, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE );
    }

    return WaitForSingleObject( done, 0 ) == WAIT_OBJECT_0;
}

// The effect to tell the source: the viewer's, or the closest one the source allows.
// The viewer has already acted, so never turn a copy or link into a move,
// which would make the source delete its original.
static DWORD fit_effect( DWORD viewer_effect, DWORD allowed )
{
    if ( viewer_effect & allowed )
    {
        return viewer_effect & allowed;
    }
    if ( viewer_effect == DROPEFFECT_NONE )
    {
        return DROPEFFECT_NONE;
    }
    if ( allowed & DROPEFFECT_COPY )
    {
        return DROPEFFECT_COPY;
    }
    return allowed & DROPEFFECT_LINK;
}

// State shared by the window thread, which receives the OS drag callbacks,
// and the main thread, which passes them on to the viewer. The window thread
// waits for the main thread only in Drop(), and never without a time limit.
// Calls into the drag source (QueryGetData, GetData) are not bounded.
struct LLDragDropWin32State
{
    struct Request
    {
        LLWindowCallbacks::DragNDropAction mAction;
        POINT mPoint; // client coordinates
        std::string mUrl;
        unsigned mSession;
        std::shared_ptr<LLDragDropWin32Drop> mDrop; // DNDA_DROPPED only
    };

    // set while the window is being closed or recreated, to release Drop()
    const HANDLE mAbort{ CreateEvent( NULL, TRUE, FALSE, NULL ) };

    ~LLDragDropWin32State() { if ( mAbort ) CloseHandle( mAbort ); }

    LLMutex mMutex; // held briefly, never while the viewer runs
    std::deque<Request> mRequests;
    // drag number in the high half, the viewer's last effect and the ANSWERED flag in the low half
    std::atomic<uint64_t> mAnswer{ 0 };

    static constexpr DWORD ANSWERED = 0x100; // not a DROPEFFECT bit
    static constexpr DWORD ALLOWED = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK;

    unsigned session() const { return unsigned( mAnswer >> 32 ); }

    // reply for the source: copy until the viewer has answered this drag, then its answer,
    // fitted like the reply to Drop() so the cursor matches what the drop will do
    DWORD reply( DWORD offered ) const
    {
        const uint64_t current = mAnswer;
        return fit_effect( ( current & ANSWERED ) ? DWORD( current & ALLOWED ) : DROPEFFECT_COPY, offered );
    }

    // window thread: start the next drag with no answer yet
    void newSession() { mAnswer = uint64_t( session() + 1 ) << 32; }

    // main thread: ignored if another drag has started meanwhile
    void answer( unsigned drag, DWORD value )
    {
        uint64_t current = mAnswer;
        while ( unsigned( current >> 32 ) == drag
            && !mAnswer.compare_exchange_weak( current, ( uint64_t( drag ) << 32 ) | value | ANSWERED ) )
        {
        }
    }
};

class LLDragDropWin32Target:
    public IDropTarget
{
    public:
        ////////////////////////////////////////////////////////////////////////////////
        //
        LLDragDropWin32Target( HWND  hWnd, const std::shared_ptr<LLDragDropWin32State>& state ) :
            mRefCount( 1 ),
            mAppWindowHandle( hWnd ),
            mAllowDrop(false),
            mState( state )
        {
        };

        virtual ~LLDragDropWin32Target()
        {
        };

        ////////////////////////////////////////////////////////////////////////////////
        //
        ULONG __stdcall AddRef( void )
        {
            return InterlockedIncrement( &mRefCount );
        };

        ////////////////////////////////////////////////////////////////////////////////
        //
        ULONG __stdcall Release( void )
        {
            LONG count = InterlockedDecrement( &mRefCount );

            if ( count == 0 )
            {
                delete this;
                return 0;
            }
            else
            {
                return count;
            };
        };

        ////////////////////////////////////////////////////////////////////////////////
        //
        HRESULT __stdcall QueryInterface( REFIID iid, void** ppvObject )
        {
            if ( iid == IID_IUnknown || iid == IID_IDropTarget )
            {
                AddRef();
                *ppvObject = this;
                return S_OK;
            }
            else
            {
                *ppvObject = 0;
                return E_NOINTERFACE;
            };
        };

        ////////////////////////////////////////////////////////////////////////////////
        //
        HRESULT __stdcall DragEnter( IDataObject* pDataObject, DWORD grfKeyState, POINTL pt, DWORD* pdwEffect )
        {
            FORMATETC fmtetc = { CF_TEXT, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };

            const DWORD offered = *pdwEffect;

            // answers of an earlier drag no longer count
            mState->newSession();
            mAllowDrop = false;
            mDropUrl = std::string();
            *pdwEffect = DROPEFFECT_NONE;

            // support CF_TEXT using a HGLOBAL?
            if ( S_OK == pDataObject->QueryGetData( &fmtetc ) )
            {
                STGMEDIUM stgmed;
                if( S_OK == pDataObject->GetData( &fmtetc, &stgmed ) )
                {
                    if ( stgmed.tymed == TYMED_HGLOBAL && stgmed.hGlobal )
                    {
                        // don't trust the source's NUL terminator
                        const SIZE_T size = GlobalSize( stgmed.hGlobal );
                        const char* data = static_cast<const char*>( GlobalLock( stgmed.hGlobal ) );
                        if ( data && size > 0 )
                        {
                            mDropUrl.assign( data, strnlen( data, size ) );
                            mAllowDrop = true;
                            postRequest( pt, LLWindowCallbacks::DNDA_START_TRACKING );
                            *pdwEffect = mState->reply( offered );
                        }

                        if ( data )
                        {
                            GlobalUnlock( stgmed.hGlobal );
                        }
                    }

                    ReleaseStgMedium( &stgmed );
                };
            }
            else
            {
                mAllowDrop = false;
                *pdwEffect = DROPEFFECT_NONE;
            };

            return S_OK;
        };

        ////////////////////////////////////////////////////////////////////////////////
        //
        HRESULT __stdcall DragOver( DWORD grfKeyState, POINTL pt, DWORD* pdwEffect )
        {
            if ( mAllowDrop )
            {
                postRequest( pt, LLWindowCallbacks::DNDA_TRACK );
                *pdwEffect = mState->reply( *pdwEffect );
            }
            else
            {
                *pdwEffect = DROPEFFECT_NONE;
            };

            return S_OK;
        };

        ////////////////////////////////////////////////////////////////////////////////
        //
        HRESULT __stdcall DragLeave( void )
        {
            POINTL pt = { 0, 0 };
            postRequest( pt, LLWindowCallbacks::DNDA_STOP_TRACKING );
            return S_OK;
        };

        ////////////////////////////////////////////////////////////////////////////////
        //
        HRESULT __stdcall Drop( IDataObject* pDataObject, DWORD grfKeyState, POINTL pt, DWORD* pdwEffect )
        {
            if ( mAllowDrop )
            {
                // the source acts on this effect, so it must be the viewer's answer
                *pdwEffect = fit_effect( completeDrop( pt ), *pdwEffect );
            }
            else
            {
                *pdwEffect = DROPEFFECT_NONE;
            };

            return S_OK;
        };

    ////////////////////////////////////////////////////////////////////////////////
    //
    private:
        // window thread: wait for the viewer, DROPEFFECT_NONE if it is too slow
        DWORD completeDrop( POINTL pt )
        {
            auto drop = std::make_shared<LLDragDropWin32Drop>();
            if ( !drop->mDone )
            {
                return DROPEFFECT_NONE;
            }

            postRequest( pt, LLWindowCallbacks::DNDA_DROPPED, drop );

            if ( wait_serving_sent_messages( drop->mDone, mState->mAbort, DROP_TIMEOUT_MS ) )
            {
                return drop->mEffect;
            }

            const bool closing = WaitForSingleObject( mState->mAbort, 0 ) == WAIT_OBJECT_0;

            // not started yet: make sure it never runs
            if ( drop->take( LLDragDropWin32Drop::CANCELLED ) )
            {
                LL_WARNS("Window") << ( closing ? "Drop refused, the window is closing"
                                                : "Drop refused, the viewer did not take it in time" ) << LL_ENDL;
                return DROPEFFECT_NONE;
            }

            // the viewer is running it now, give it a chance to finish
            if ( wait_serving_sent_messages( drop->mDone, mState->mAbort, DROP_TIMEOUT_MS ) )
            {
                return drop->mEffect;
            }

            LL_WARNS("Window") << ( closing ? "Drop abandoned, the window is closing"
                                            : "Timed out waiting for the result of a drop" ) << LL_ENDL;
            return DROPEFFECT_NONE;
        }

        // window thread: only queues, the main thread takes it on its next frame
        void postRequest( POINTL pt, LLWindowCallbacks::DragNDropAction action,
                          const std::shared_ptr<LLDragDropWin32Drop>& drop = nullptr )
        {
            POINT pt_client = { pt.x, pt.y };
            ScreenToClient( mAppWindowHandle, &pt_client );

            const unsigned session = mState->session();
            LLMutexLock lock( &mState->mMutex );
            std::deque<LLDragDropWin32State::Request>& requests = mState->mRequests;

            // only the latest position matters while tracking
            if ( action == LLWindowCallbacks::DNDA_TRACK && !requests.empty()
                && requests.back().mAction == LLWindowCallbacks::DNDA_TRACK
                && requests.back().mSession == session )
            {
                requests.back().mPoint = pt_client;
                return;
            }

            requests.push_back( { action, pt_client, mDropUrl, session, drop } );
        }

        LONG mRefCount;
        HWND mAppWindowHandle;
        bool mAllowDrop;
        std::string mDropUrl;
        std::shared_ptr<LLDragDropWin32State> mState;
        friend class LLWindowWin32;
};

////////////////////////////////////////////////////////////////////////////////
//
LLDragDropWin32::LLDragDropWin32() :
    mDropTarget( NULL ),
    mDropWindowHandle( NULL ),
    mState( std::make_shared<LLDragDropWin32State>() )

{
}

////////////////////////////////////////////////////////////////////////////////
//
LLDragDropWin32::~LLDragDropWin32()
{
}

////////////////////////////////////////////////////////////////////////////////
//
bool LLDragDropWin32::init( HWND hWnd )
{
    if ( mDropTarget )
    {
        reset();
    }

    {
        LLMutexLock lock( &mState->mMutex );
        mState->mRequests.clear();
    }
    mState->newSession();
    allowDrops();

    // S_FALSE only means OLE was already initialized on this thread
    HRESULT result = OleInitialize( NULL );
    if ( FAILED( result ) )
    {
        LL_WARNS("Window") << "OleInitialize failed: " << std::hex << result << LL_ENDL;
        return false;
    }

    mDropTarget = new LLDragDropWin32Target( hWnd, mState );
    if ( mDropTarget )
    {
        result = CoLockObjectExternal( mDropTarget, TRUE, FALSE );
        if ( S_OK == result )
        {
            result = RegisterDragDrop( hWnd, mDropTarget );
            if ( S_OK != result )
            {
                LL_WARNS("Window") << "RegisterDragDrop failed: " << std::hex << result << LL_ENDL;
                CoLockObjectExternal( mDropTarget, FALSE, TRUE );
                mDropTarget->Release();
                mDropTarget = NULL;
                OleUninitialize();
                return false;
            };

            // all ok
            mDropWindowHandle = hWnd;
        }
        else
        {
            LL_WARNS("Window") << "CoLockObjectExternal failed: " << std::hex << result << LL_ENDL;
            mDropTarget->Release();
            mDropTarget = NULL;
            OleUninitialize();
            return false;
        };
    };

    // success
    return true;
}

////////////////////////////////////////////////////////////////////////////////
//
void LLDragDropWin32::reset()
{
    if ( mDropTarget )
    {
        RevokeDragDrop( mDropWindowHandle );
        CoLockObjectExternal( mDropTarget, FALSE, TRUE );
        mDropTarget->Release();
        mDropTarget = NULL;
        mDropWindowHandle = NULL;
        OleUninitialize();
    };
}

////////////////////////////////////////////////////////////////////////////////
// main thread: call before blocking on the window thread, which may be in Drop()
void LLDragDropWin32::cancelDrops()
{
    SetEvent( mState->mAbort );
}

////////////////////////////////////////////////////////////////////////////////
//
void LLDragDropWin32::allowDrops()
{
    ResetEvent( mState->mAbort );
}

////////////////////////////////////////////////////////////////////////////////
// Main thread: hand the requests queued by the window thread to the viewer.
void LLDragDropWin32::processRequests( LLWindowWin32* window )
{
    std::deque<LLDragDropWin32State::Request> requests;
    {
        LLMutexLock lock( &mState->mMutex );
        requests.swap( mState->mRequests );
    }

    for ( const LLDragDropWin32State::Request& request : requests )
    {
        LLCoordGL gl_coord( 0, 0 );
        if ( request.mAction != LLWindowCallbacks::DNDA_STOP_TRACKING )
        {
            gl_coord = LLCoordWindow( request.mPoint.x, request.mPoint.y ).convert();
        }

        LLWindowCallbacks::DragNDropAction action = request.mAction;
        if ( request.mDrop && !request.mDrop->take( LLDragDropWin32Drop::CLAIMED ) )
        {
            // the source was already told no: only remove the hover highlight
            action = LLWindowCallbacks::DNDA_STOP_TRACKING;
        }

        MASK mask = gKeyboard->currentMask( true );
        LLWindowCallbacks::DragNDropResult result =
            window->completeDragNDropRequest( gl_coord, mask, action, request.mUrl );

        DWORD effect = DROPEFFECT_NONE;
        switch ( result )
        {
        case LLWindowCallbacks::DND_COPY:
            effect = DROPEFFECT_COPY;
            break;
        case LLWindowCallbacks::DND_LINK:
            effect = DROPEFFECT_LINK;
            break;
        case LLWindowCallbacks::DND_MOVE:
            effect = DROPEFFECT_MOVE;
            break;
        case LLWindowCallbacks::DND_NONE:
        default:
            break;
        }

        mState->answer( request.mSession, effect );

        if ( request.mDrop )
        {
            request.mDrop->mEffect = effect;
            SetEvent( request.mDrop->mDone );
        }
    }
}

#endif // LL_OS_DRAGDROP_ENABLED

#endif // LL_WINDOWS

