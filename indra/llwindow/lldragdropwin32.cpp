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

// State shared by the window thread, which receives the OS drag callbacks,
// and the main thread, which passes them on to the viewer. The window thread
// never waits for the main thread: it only appends to mRequests.
struct LLDragDropWin32State
{
    struct Request
    {
        LLWindowCallbacks::DragNDropAction mAction;
        POINT mPoint; // client coordinates
        std::string mUrl;
        unsigned mSession;
    };

    LLMutex mMutex; // held briefly, never while the viewer runs
    std::deque<Request> mRequests;
    // drag number in the high half, last effect answered by the viewer in the low half
    std::atomic<uint64_t> mAnswer{ 0 };

    static constexpr DWORD ANSWERED = 0x100; // not a DROPEFFECT bit
    static constexpr DWORD ALLOWED = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK;

    unsigned session() const { return unsigned( mAnswer >> 32 ); }

    // reply for the source: copy until the viewer has answered this drag, then its answer
    DWORD reply( DWORD offered ) const
    {
        const uint64_t current = mAnswer;
        return ( ( current & ANSWERED ) ? DWORD( current & ALLOWED ) : DROPEFFECT_COPY ) & offered;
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
                // the viewer decides; this reply is only for the source
                postRequest( pt, LLWindowCallbacks::DNDA_DROPPED );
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
    private:
        // Called on the window thread. Nothing is ever dropped or waited for:
        // the main thread picks the requests up on its next frame.
        void postRequest( POINTL pt, LLWindowCallbacks::DragNDropAction action )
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

            requests.push_back( { action, pt_client, mDropUrl, session } );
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

        MASK mask = gKeyboard->currentMask( true );
        LLWindowCallbacks::DragNDropResult result =
            window->completeDragNDropRequest( gl_coord, mask, request.mAction, request.mUrl );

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
    }
}

#endif // LL_OS_DRAGDROP_ENABLED

#endif // LL_WINDOWS

