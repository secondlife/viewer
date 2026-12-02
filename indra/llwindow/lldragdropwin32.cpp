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

#include <atomic>

class LLDragDropWin32Target:
    public IDropTarget
{
    public:
        ////////////////////////////////////////////////////////////////////////////////
        //
        LLDragDropWin32Target( HWND  hWnd ) :
            mRefCount( 1 ),
            mAppWindowHandle( hWnd ),
            mAllowDrop(false),
            mEffect(DROPEFFECT_NONE),
            mPending(false)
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

            mAllowDrop = false;
            mDropUrl = std::string();
            mEffect = DROPEFFECT_NONE;
            mPending = false;
            *pdwEffect = DROPEFFECT_NONE;

            // support CF_TEXT using a HGLOBAL?
            if ( S_OK == pDataObject->QueryGetData( &fmtetc ) )
            {
                STGMEDIUM stgmed;
                if( S_OK == pDataObject->GetData( &fmtetc, &stgmed ) )
                {
                    const char* data = static_cast<const char*>( GlobalLock( stgmed.hGlobal ) );
                    if ( data )
                    {
                        mDropUrl = data;
                        mAllowDrop = true;
                        postRequest( pt, LLWindowCallbacks::DNDA_START_TRACKING );
                    }

                    GlobalUnlock( stgmed.hGlobal );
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
                // keep at most one tracking request queued
                if ( !mPending.exchange( true ) )
                {
                    postRequest( pt, LLWindowCallbacks::DNDA_TRACK );
                }
                *pdwEffect = mEffect;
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
                // answer with the effect last shown to the user
                *pdwEffect = mEffect;
                postRequest( pt, LLWindowCallbacks::DNDA_DROPPED );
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
        // Called on the window thread. The drag source waits for our answer,
        // so the viewer work is queued for the main thread instead of awaited.
        void postRequest( POINTL pt, LLWindowCallbacks::DragNDropAction action )
        {
            LLWindowWin32 *window_imp = (LLWindowWin32 *)GetWindowLongPtr( mAppWindowHandle, GWLP_USERDATA );
            if ( NULL == window_imp )
            {
                mPending = false;
                return;
            }

            POINT pt_client = { pt.x, pt.y };
            ScreenToClient( mAppWindowHandle, &pt_client );
            std::string url = mDropUrl;

            AddRef(); // stay alive until the queued function has run
            std::function<void()> func = [this, window_imp, pt_client, action, url]()
            {
                LLCoordGL gl_coord( 0, 0 );
                if ( action != LLWindowCallbacks::DNDA_STOP_TRACKING )
                {
                    gl_coord = LLCoordWindow( pt_client.x, pt_client.y ).convert();
                }

                MASK mask = gKeyboard->currentMask( true );
                switch ( window_imp->completeDragNDropRequest( gl_coord, mask, action, url ) )
                {
                case LLWindowCallbacks::DND_COPY:
                    mEffect = DROPEFFECT_COPY;
                    break;
                case LLWindowCallbacks::DND_LINK:
                    mEffect = DROPEFFECT_LINK;
                    break;
                case LLWindowCallbacks::DND_MOVE:
                    mEffect = DROPEFFECT_MOVE;
                    break;
                case LLWindowCallbacks::DND_NONE:
                default:
                    mEffect = DROPEFFECT_NONE;
                    break;
                }

                if ( action == LLWindowCallbacks::DNDA_TRACK )
                {
                    mPending = false;
                }
                Release();
            };

            // bounded wait: a plain try-push also fails while the main thread
            // briefly holds the queue lock, which would lose drops
            if ( !window_imp->mFunctionQueue.tryPushFrontFor( std::chrono::milliseconds( 20 ), func ) )
            {
                mPending = false;
                Release();
            }
        }

        LONG mRefCount;
        HWND mAppWindowHandle;
        bool mAllowDrop;
        std::string mDropUrl;
        std::atomic<DWORD> mEffect; // written by main thread, read by window thread
        std::atomic<bool> mPending;
        friend class LLWindowWin32;
};

////////////////////////////////////////////////////////////////////////////////
//
LLDragDropWin32::LLDragDropWin32() :
    mDropTarget( NULL ),
    mDropWindowHandle( NULL )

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
    if ( NOERROR != OleInitialize( NULL ) )
        return false;

    mDropTarget = new LLDragDropWin32Target( hWnd );
    if ( mDropTarget )
    {
        HRESULT result = CoLockObjectExternal( mDropTarget, TRUE, FALSE );
        if ( S_OK == result )
        {
            result = RegisterDragDrop( hWnd, mDropTarget );
            if ( S_OK != result )
            {
                // RegisterDragDrop failed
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
            // Unable to lock OLE object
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

#endif // LL_OS_DRAGDROP_ENABLED

#endif // LL_WINDOWS

