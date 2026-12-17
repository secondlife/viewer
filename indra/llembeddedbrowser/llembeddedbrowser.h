/**
 * @file llembeddedbrowser.h
 * @brief Definition of LLEmbeddedBrowser class
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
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

#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "llevents.h"
#include "llsingleton.h"
#include "llmutex.h"

class LLEmbeddedBrowser;
class LLEmbeddedBrowserTab;
class LLSubscriber;
class LLProcess;

// Mirrors a subset of cefshm_demo::Opcode's kEvent* commands -- see
// cefshm_protocol.h. Deliberately not the full LLPluginClassMediaOwner::
// EMediaEvent set; just enough for load-state and title/location/cursor
// feedback (see LLViewerMediaImpl, which translates these into that enum).
enum class LLEmbeddedBrowserEventType
{
    LoadStart,
    LoadEnd,          // mValue = HTTP status code
    TitleChanged,     // mText = new title
    AddressChanged,   // mText = new URL
    CursorChanged,    // mValue = an llCefCursorType value, opaque here
    ClickLinkHref,    // mText = url, mTarget = target frame/window name -- a link wants to
                      // open in a new window/tab (target="_blank", window.open(), etc.)
    ClickLinkNoFollow, // mText = url, mUserGesture/mIsRedirect describe how navigation to
                       // this recognized custom URL scheme (e.g. "secondlife://") was triggered
    LoadError,         // mText = the URL that failed to load, mValue = CEF/Chromium net error code.
                       // Fires for a scheme CEF's parser recognizes but has no protocol handler for
                       // (e.g. "rtsp://") -- NOT caught by ClickLinkNoFollow's custom-scheme set.
                       // CEF has already rendered its own built-in error page by the time this
                       // arrives; see LLViewerMediaImpl::updateEmbeddedBrowserEvents().
    FileDialogRequest, // mDialogId = an opaque id to echo back to respondToFileDialog(); mValue =
                       // an llCefFileDialogMode ordinal (Open=0, OpenMultiple=1, OpenFolder=2,
                       // Save=3); mText = the dialog's suggested/default file path
    StatusTextChanged,     // mText = new status-bar text (e.g. a hovered link's URL)
    ConsoleMessage,        // mText = console.log/warn/error message, mTarget = its source URL,
                           // mValue = line number
    ProducerDisconnected,  // the shm connection to cefshm_producer was lost -- fires exactly once
                           // per outage (edge-triggered on the connected->disconnected transition),
                           // never once per retry, so it's safe to notify the user from this
    ProducerReconnected,   // the connection came back after a ProducerDisconnected -- also
                           // edge-triggered, fires exactly once per recovery
    JSQuery,               // page JS called window.cefQuery({request: ..., onSuccess: ...,
                           // onFailure: ...}). mText = the request string (often JSON, but
                           // opaque to this layer -- CEF only ever hands it over as a plain
                           // string); mDialogId = the query id to echo back to
                           // respondToQuery(); mPersistent mirrors CEF's own cefQuery
                           // persistent flag (see llCefBrowserJavaScriptBridge::OnQuery).
    RenderProcessTerminated, // the page's renderer process ended abnormally: mValue = CEF's
                           // cef_termination_status_t, mErrorCode = its error code. The page is
                           // reloaded producer-side, nothing needs to be done about it.
    BeforeBrowse,          // a main-frame navigation is about to start: mText = url, mUserGesture
                           // = the page started it from a click or key press, mIsRedirect = it's
                           // a server redirect. Arrives before that navigation's AddressChanged.
    AuthRequest            // a server/proxy requested HTTP Basic/Digest/NTLM credentials.
                           // mDialogId = an opaque id to echo back to respondToAuthRequest();
                           // mText = the host; mTarget = the realm (both may be empty, but
                           // always present, same as the legacy plugin's own AuthRequest
                           // notification -- see LLViewerMediaImpl::handleMediaEvent's
                           // MEDIA_EVENT_AUTH_REQUEST case). origin/port/scheme/isProxy
                           // aren't surfaced here -- nothing on the consumer side uses them.
};

// Which producer-side implementation backs a slot. Fixed at kRequestSlot time and
// not changeable afterwards -- the producer creates either a CEF browser or a
// LibVLC player when it allocates the slot, before it has ever seen a URL (see
// kRequestSlot's own comment in cefshm_protocol.h). Values are wire values: Cef is
// deliberately 0 so that a producer or consumer predating this field defaults to
// today's behavior.
// kKeyEvent's own type/modifier tags -- deliberately mirrors cefshm_demo::KeyEventType/
// KeyEventModifier's wire values by convention (see llembeddedbrowser.cpp), not a shared
// include, so this header stays decoupled from the wire-protocol header, same as
// LLEmbeddedBrowserBackend below.
enum class LLEmbeddedBrowserKeyEventType : unsigned char
{
    RawKeyDown = 0,
    KeyUp      = 1,
    Char       = 2,
};

enum LLEmbeddedBrowserKeyModifier : unsigned int
{
    KeyModShift    = 1u << 0,
    KeyModControl  = 1u << 1,
    KeyModAlt      = 1u << 2,
    KeyModCommand  = 1u << 3, // mac Cmd; reserved for a future "meta" key elsewhere
    KeyModCapsLock = 1u << 4,
    KeyModNumLock  = 1u << 5,
    KeyModIsKeyPad = 1u << 6,
    KeyModIsLeft   = 1u << 7,
    KeyModIsRight  = 1u << 8,
};

enum class LLEmbeddedBrowserBackend : unsigned char
{
    Cef    = 0,
    LibVlc = 1
};

struct LLEmbeddedBrowserEvent
{
    LLEmbeddedBrowserEventType type;
    std::string mText;
    std::string mTarget;
    unsigned int mValue = 0;
    bool mUserGesture = false;
    bool mIsRedirect = false;
    long long mDialogId = 0;
    bool mPersistent = false; // JSQuery only -- see its own comment above
    int mErrorCode = 0;       // RenderProcessTerminated only
};

// Receives a tab's audio when the producer delivers it as PCM instead of playing it itself
// (see kSlotFlagAudioCapture in cefshm_protocol.h) -- implemented in newview, which owns the
// actual playback, since this library sits below llaudio and mustn't depend on it. Both
// methods are called on the tab's own update thread, never concurrently with each other or
// with LLEmbeddedBrowser::setAudioSink() replacing this sink.
class LLEmbeddedBrowserAudioSink
{
    public:
        virtual ~LLEmbeddedBrowserAudioSink() = default;
        // interleaved holds frames * channels float samples, valid only for this call.
        virtual void onAudioPacket(const float* interleaved, unsigned int frames,
                                   unsigned int sampleRate, unsigned int channels) = 0;
        // The producer stopped sending audio deliberately (page went quiet, media paused/ended).
        virtual void onAudioStreamStopped() = 0;
};

class LLEmbeddedBrowserUpdateThread :
    public LLThread {
    public:
        LLEmbeddedBrowserUpdateThread(LLEmbeddedBrowser* browser, unsigned int id)
            : LLThread("EmbeddedBrowserUpdate"),
              mBrowser(browser),
              mBrowserId(id)
        {}

        void run() override;

        // Diagnostic only (added 2026-08-19 to prove or disprove whether shutdown()'s
        // caller can ever conclude this thread is done while run()'s loop body is
        // still actually executing on the detached OS thread -- LLThread::start()
        // calls mThreadp->detach() immediately, so there is no real join() anywhere
        // in this lifecycle; isStopped() becoming true is the *only* signal the
        // destroying thread ever gets). true for the entire duration of each loop
        // iteration's real work, false only while sleeping between iterations or
        // after the loop has actually exited. Check this immediately after
        // shutdown() returns, before actually freeing anything -- remove once the
        // actual root cause of the LLEmbeddedBrowser::findTab() crash is confirmed.
        bool isInsideRunLoop() const { return mInsideRunLoop.load(); }

    private:
        LLEmbeddedBrowser* mBrowser;
        unsigned int mBrowserId;
        std::atomic<bool> mInsideRunLoop{false};
};

// All state for a single browser instance (one per floater or prim face
// showing media). Each tab drives its own update thread and pixel buffer
// so that N tabs don't serialize on each other.
class LLEmbeddedBrowserTab
{
    public:
        // isUI: true for 2D floater/UI media, false for in-world/prim media -- selects
        // which of the producer's two cookie-store contexts this tab's browser is
        // created in (see kRequestSlot's own comment in cefshm_protocol.h). backend
        // selects the producer-side implementation for this slot (see
        // LLEmbeddedBrowserBackend) -- fixed for this tab's whole lifetime, the same
        // property as isUI, and packed into the same kRequestSlot call. maxWidth/
        // maxHeight are LLEmbeddedBrowser's own current ceiling (EmbeddedBrowserMaxWidth/
        // Height), sent to the producer in kRequestSlot so it can size this slot's own
        // shared-memory segment to it instead of always reserving the producer's
        // absolute maximum -- see that opcode's own comment in cefshm_protocol.h.
        // audioCapture asks the producer to hand this tab's audio to the Viewer (see
        // setAudioSink()) instead of playing it -- fixed for the tab's lifetime too, since
        // it also goes in kRequestSlot. audioSink is installed before the update thread
        // starts, so it is ready before the producer can claim the audio channel.
        LLEmbeddedBrowserTab(LLEmbeddedBrowser* browser, unsigned int id, const std::string& url, unsigned int width, unsigned int height, bool isUI, LLEmbeddedBrowserBackend backend, unsigned int maxWidth, unsigned int maxHeight, bool audioCapture, std::shared_ptr<LLEmbeddedBrowserAudioSink> audioSink);
        ~LLEmbeddedBrowserTab();

        // Stops this tab's own update thread, blocking until it has genuinely exited
        // run() -- safe to call more than once (a no-op if already stopped). Exists
        // as its own method, called explicitly by LLEmbeddedBrowser::destroy() before
        // its own shared_ptr copy can possibly go out of scope, because relying solely
        // on the destructor's own call to this isn't enough: a concurrent findTab()
        // on this tab's own update thread can end up holding the very last reference,
        // meaning the destructor -- and this same shutdown -- could otherwise run *on
        // that update thread itself*, which then blocks waiting for itself to stop.
        // Calling this first, from the thread that's actually dropping the map's own
        // reference, guarantees the update thread has already exited by the time any
        // shared_ptr copy's destructor can run, regardless of which one ends up being
        // last.
        void stopUpdateThread();

        void update();
        const unsigned char* getPixels();
        // Atomically snapshots the current pixel buffer together with the width/height
        // it was produced at, all under one lock -- unlike getPixels()/getWidth()/
        // getHeight() called separately, the result can't end up mismatched by a
        // concurrent resize(), and the caller owns an independent copy that stays
        // valid even if this tab is resized or destroyed immediately afterward (e.g.
        // when handed off to an async GL upload on another thread).
        bool copyPixels(std::vector<unsigned char>& out_pixels, unsigned int& out_width, unsigned int& out_height);
        // Like copyPixels(), but only when a frame arrived since the last call (returns
        // false otherwise, leaving the outputs untouched), and also reports the part of the
        // buffer that changed since then -- in the buffer's own bottom-up rows, the same as
        // the pixels. force copies the current buffer even without a new frame and reports
        // all of it as changed (e.g. for a texture that was just recreated).
        // out_pixels_current says out_pixels still holds what the last call to this tab
        // copied into it, unchanged: then only the part that changed since is copied, into
        // its existing storage. Otherwise the whole buffer is copied.
        bool copyNewPixels(std::vector<unsigned char>& out_pixels, unsigned int& out_width, unsigned int& out_height,
                           unsigned int& out_dirty_x, unsigned int& out_dirty_y, unsigned int& out_dirty_width,
                           unsigned int& out_dirty_height, bool force, bool out_pixels_current = false);
        void navigate(const std::string& url);
        // Back/forward/stop, straight into llCefBrowserManager::GoBack()/GoForward()/
        // StopLoad(). Fire-and-forget, same as cut()/copy()/paste().
        void goBack();
        void goForward();
        void stopLoad();
        // Straight into llCefBrowserManager::Reload(). ignoreCache mirrors the legacy
        // plugin's own browse_reload(bool) -- see LLViewerMediaImpl::navigateReload().
        void reload(bool ignoreCache);
        // Cached from the producer's own kEventNavStateChanged (sent alongside every
        // load-start/load-end -- see cefshm_protocol.h), not a live round-trip query --
        // this is safe to call every frame (e.g. to enable/disable a back/forward
        // button), the same way LLPluginClassMedia::getHistoryBackAvailable() is.
        bool canGoBack() const;
        bool canGoForward() const;
        void resize(unsigned int width, unsigned int height);
        // Zooms the page's rendered content (CSS-pixel-level, like a browser's Ctrl+/Ctrl-)
        // without touching the pixel buffer size -- see LLViewerMediaImpl::setPageZoomFactor().
        void setPageZoom(float zoom);
        // Renders at a lower pixel density than resize()'s own width/height for the SAME
        // CSS/DIP viewport -- see kSetRenderScale's own comment in cefshm_protocol.h and
        // LLViewerMediaImpl::updateEmbeddedBrowserRenderScale(). 1.0 (the default) is a no-op.
        void setRenderScale(float scale);
        // Fire-and-forget, matching LLPluginClassMedia::executeJavaScript() -- no result is
        // returned to the caller.
        void executeJavaScript(const std::string& code);
        // Cut/copy/paste the current selection/clipboard, straight into
        // llCefBrowserManager::Cut()/Copy()/Paste(). Fire-and-forget, same as
        // executeJavaScript() -- no completion is reported.
        void cut();
        void copy();
        void paste();
        // Straight into llCefBrowserManager::SelectAll() (CefFrame::SelectAll()
        // on the focused frame) -- see kSelectAll's own comment in
        // cefshm_protocol.h for why this needs to be explicit rather than
        // relying on the raw Ctrl/Cmd+A keydown alone.
        void selectAll();
        unsigned int getWidth() const;
        unsigned int getHeight() const;

        // Input: fire-and-forget sends over the per-view command channel, same as
        // navigate()/resize() -- silently do nothing if not yet connected (no queueing;
        // an input event that arrives before the first frame has nothing useful to hit
        // anyway). x/y are canvas-space pixels, matching this tab's current width/height.
        void mouseMove(int x, int y);
        // button matches LLViewerMediaImpl's own convention (0 = left, the only value any
        // current caller passes); is_down false = button-up. click_count matches CEF's own
        // SendMouseClickEvent() semantics (2 for the down half of a double-click, 1 otherwise,
        // including the up half of a double-click's second press -- see LLViewerMediaImpl's
        // mPendingDoubleClickUp for why that up also needs 2, not 1).
        void mouseButton(int x, int y, unsigned char button, bool is_down, unsigned char click_count = 1);
        void scrollWheel(int x, int y, int deltaY);
        // A platform-neutral key event -- the caller (LLViewerMediaImpl) translates its
        // LLWindow subclass's own native event into these same fields CEF's own
        // CefKeyEvent already uses. See kKeyEvent's own comment in cefshm_protocol.h for
        // why windows_key_code isn't a Windows-only concept here.
        void keyEvent(LLEmbeddedBrowserKeyEventType type, unsigned int modifiers,
                      int windows_key_code, int native_key_code,
                      unsigned int character, unsigned int unmodified_character,
                      bool is_system_key);
        // Drives CEF's own caret blink and focus/blur page JS -- call with true when the
        // LLMediaCtrl hosting this tab gains keyboard focus, false when it loses it.
        void setFocus(bool focus);
        // Binary mute/unmute of this tab's audio -- see kSetMuted's own comment in
        // cefshm_protocol.h for why this can't be a continuous volume level.
        void setMuted(bool muted);
        // Continuous 0.0-1.0 linear output gain for this tab's audio, clamped. Only
        // meaningful on a LibVLC-backed slot (see LLEmbeddedBrowserBackend): libvlc
        // exposes a real per-player gain, so unlike setMuted() this can carry the
        // Viewer's full distance-rolloff curve rather than collapsing it to a
        // mute/unmute decision -- see LLViewerMediaImpl::updateVolume(). A CEF-backed
        // slot's producer collapses this to its existing binary capability instead, so
        // calling this on one is harmless, just less precise than setMuted(). Unlike
        // its sibling input methods, the requested level is recorded even when not yet
        // connected and replayed by connectToProducer() -- see mVolume.
        void setVolume(float volume);
        // Explicit, non-toggling Play/Pause/Stop -- back LLPanelPrimMediaControls' own
        // buttons for a LibVLC-backed tab (meaningless, and a no-op, on a CEF-backed one --
        // see kSetPlaybackAction's own comment in cefshm_protocol.h). Fire-and-forget, same
        // as the other input methods -- not recorded/replayed on reconnect, unlike
        // setVolume()/mVolume, since a dropped transport command has nothing useful to
        // apply once a new connection exists (the producer's own Open() already starts
        // a fresh player playing).
        void play();
        void pause();
        void stop();
        // Cached from the producer's own kEventPlaybackStateChanged -- see that opcode's
        // own comment for why this can't just be inferred from the last play()/pause()/
        // stop() call: TogglePlayPause() (the click-to-pause gesture, via mouseButton())
        // changes it independently. Only meaningful for a LibVLC-backed tab; defaults to
        // true (matching a CEF-backed tab's own always-effectively-playing-once-loaded
        // status, and a LibVLC tab's own Open()-starts-playback-immediately behavior).
        bool isPlaying() const;
        // Caps how often the producer paints this tab (0 = unthrottled/full rate) --
        // see kSetRenderRate's own comment in cefshm_protocol.h. priorityTier and url
        // are diagnostic only, echoed in the producer's own console/log output.
        void setRenderRate(unsigned int targetFps, unsigned int priorityTier, const std::string& url);
        // Stops (true) or resumes (false) the producer painting this tab, without affecting
        // its audio -- see kSetHidden's own comment in cefshm_protocol.h. Recorded and
        // replayed on reconnect like setRenderRate().
        void setHidden(bool hidden);
        // The real producer slot index this tab is connected to (see kSlotAssigned),
        // for correlating a consumer-side log line with the producer's own console
        // output -- false if not yet connected (or disconnected again).
        bool getSlotIndex(unsigned int& out_index) const;
        // Completes a pending FileDialogRequest event -- dialogId must be the value from
        // that event's mDialogId; pass an empty filePaths to indicate the user canceled.
        void respondToFileDialog(long long dialogId, const std::vector<std::string>& filePaths);
        // Completes a pending JSQuery event -- queryId must be the value from that
        // event's mDialogId. response is handed to the page's onSuccess (success=true)
        // or onFailure (success=false, response becomes the error message; errorCode is
        // only meaningful in that case). A no-op if queryId is unknown to the producer
        // any more (already responded to, or the page canceled by navigating away).
        void respondToQuery(long long queryId, bool success, const std::string& response, int errorCode = 0);
        // Completes a pending AuthRequest event -- requestId must be the value from
        // that event's mDialogId. proceed=false cancels the request (username/password
        // are then ignored).
        void respondToAuthRequest(long long requestId, bool proceed, const std::string& username,
                                   const std::string& password);

        // Where this tab's captured audio goes -- null (the default) discards it. Once this
        // returns, the previous sink is guaranteed not to be called again, so the caller may
        // tear it down immediately.
        void setAudioSink(std::shared_ptr<LLEmbeddedBrowserAudioSink> sink);
        // True while this tab actually holds the claim on the audio channel the producer
        // granted it (see kSlotFlagAudioCapture) -- the producer only hands audio over
        // (rather than playing it itself) while it does, so this is when a sink is actually
        // needed. Any thread.
        bool isAudioClaimed() const;
        // Gives up this connection's audio channel claim (on the update thread's next pass),
        // so the producer plays this tab's audio itself again -- for when there turns out to
        // be nowhere to play it after all. A reconnect asks afresh. Any thread.
        void declineAudioCapture();

        // Pops the oldest queued event (received from the producer since the last call),
        // false if none are pending. Call in a loop to drain all of them -- unlike
        // getPixels()/getWidth() this is NOT a snapshot of current state, it's a FIFO of
        // discrete occurrences (e.g. a load-start followed by a load-end in the same tick
        // both need to surface, not collapse into "latest state").
        bool popEvent(LLEmbeddedBrowserEvent& out_event);

    private:
        // Best-effort: claims the cefshm_producer control channel, requests a view,
        // and stores the resulting per-view LLSubscriber in mSub plus sends the tab's
        // current URL as that view's initial navigation. Blocks the calling thread (the
        // tab's own update thread, never called concurrently with itself) for up to a
        // few seconds while it retries the control-channel handshake, matching
        // llcefshm-example's own CefShmConsumer::connectToProducer(). Returns false if
        // no producer is reachable right now; update() just retries on a later tick.
        bool connectToProducer();

        // Drains mAudioSub into mAudioSink. Update thread only.
        void pumpAudio();

        // A rectangle of the pixel buffer, [mX0, mX1) x [mY0, mY1).
        struct DirtyRect
        {
            unsigned int mX0 = 0;
            unsigned int mY0 = 0;
            unsigned int mX1 = 0;
            unsigned int mY1 = 0;
        };

        // Drains mSub's commands into mEvents and the cached state below. Update thread only.
        void drainCommands();
        // The union of the producer's dirty rects (top-down) for every frame after
        // mLastFrameId up to frame_id -- false if any is missing, so that frame has to be
        // copied whole. Update thread only.
        bool getFrameDirtyRect(std::uint64_t frame_id, DirtyRect& out_rect) const;

        mutable LLMutex mPixelMutex;
        std::unique_ptr<LLEmbeddedBrowserUpdateThread> mUpdateThread;
        std::unique_ptr<LLSubscriber> mSub;
        // This slot's audio channel (see kAudioChannelPrefix in cefshm_protocol.h) -- only
        // opened when the producer granted capture. Touched only by the update thread
        // (and the destructor, once that thread has stopped), so needs no lock.
        std::unique_ptr<LLSubscriber> mAudioSub;
        // Update thread only, like mAudioSub -- for pumpAudio()'s claim retries.
        std::string mAudioChannelName;
        std::chrono::steady_clock::time_point mNextAudioClaimAttempt;
        std::chrono::steady_clock::time_point mAudioClaimDeadline;
        bool mAudioClaimLogged = false;
        bool mAudioClaimWarned = false; // the "still can't be claimed" warning -- separate, so a late success still logs
        const bool mAudioCapture;
        std::atomic<bool> mAudioClaimed{false}; // see isAudioClaimed() -- written by the update thread
        std::atomic<bool> mAudioDeclined{false}; // see declineAudioCapture()
        // Guards mAudioSink, and is held for the whole of each sink call -- that's what lets
        // setAudioSink() promise the old sink is finished with by the time it returns.
        LLMutex mAudioSinkMutex;
        std::shared_ptr<LLEmbeddedBrowserAudioSink> mAudioSink;
        std::vector<float> mAudioScratch; // update thread only -- aligned copy of one packet's samples
        // Set when a ProducerDisconnected event is pushed, cleared (and a matching
        // ProducerReconnected pushed) the next time connectToProducer() succeeds -- makes both
        // events edge-triggered on the connected/disconnected transition rather than firing on
        // every poll/retry.
        bool mHadDisconnected = false;
        const bool mIsUI;
        // Which backend this tab's slot was requested with -- const for the tab's whole
        // lifetime, since the producer fixes it at kRequestSlot time (see mIsUI, same
        // property). Read by connectToProducer() when packing that request.
        const LLEmbeddedBrowserBackend mBackend;
        unsigned char* mPixels = nullptr;
        unsigned int mWidth = 0;
        unsigned int mHeight = 0;
        // The most recently requested size, tracked separately from mWidth/mHeight
        // (which only advance once a frame published at that size actually arrives -
        // see update()). resize() updates this unconditionally, even before mSub is
        // connected, so a resize requested during the connection handshake (which can
        // take up to a few seconds) isn't silently dropped -- connectToProducer() uses
        // this, not mWidth/mHeight, for its own initial resize.
        unsigned int mRequestedWidth = 0;
        unsigned int mRequestedHeight = 0;
        // The most recently requested output gain, tracked the same way and for the
        // same reason as mRequestedWidth/mRequestedHeight above: setVolume() records it
        // unconditionally, even before mSub is connected, so a level requested during
        // the connection handshake isn't silently dropped -- connectToProducer() replays
        // it as part of its own initial send burst.
        float mVolume = 1.0f;
        // The most recent setMuted() -- recorded and replayed by connectToProducer() the
        // same way as mVolume, under mPixelMutex.
        bool mMuted = false;
        // The most recent setPageZoom(), setRenderScale() and setRenderRate() -- recorded
        // and replayed by connectToProducer() the same way, under mPixelMutex.
        float mPageZoom = 1.0f;
        float mRenderScale = 1.0f;
        unsigned int mRenderRateFps = 0;
        unsigned int mRenderRateTier = 0;
        std::string mRenderRateUrl;
        bool mHidden = false;
        // LLEmbeddedBrowser's own max-dimension ceiling at the moment this tab was
        // created (a snapshot, not live -- see the constructor's own comment), sent
        // to the producer via kRequestSlot so it can size this slot's shared-memory
        // segment accordingly.
        const unsigned int mMaxWidth;
        const unsigned int mMaxHeight;
        const unsigned int mDepth = 4;
        std::string mCurrentUrl;
        // Latest state reported by the producer's kEventNavStateChanged, under
        // mPixelMutex like mCurrentUrl -- see canGoBack()/canGoForward().
        bool mCanGoBack = false;
        bool mCanGoForward = false;
        // The real producer slot index from the most recent kSlotAssigned -- see
        // getSlotIndex(). Cleared back to "unknown" on disconnect (see
        // mHadDisconnected) so a stale index from a previous connection episode
        // can't be reported after this tab moves to a different slot.
        bool mHasSlotIndex = false;
        unsigned int mSlotIndex = 0;
        // Latest state reported by the producer's kEventPlaybackStateChanged, under
        // mPixelMutex like mCanGoBack/mCanGoForward -- see isPlaying().
        bool mIsPlaying = true;
        std::deque<LLEmbeddedBrowserEvent> mEvents;

        // Partial frame copies -- see kEventFrameDirtyRect in cefshm_protocol.h. The producer's
        // dirty rect per frame id not read yet, and the id of the last frame copied into
        // mPixels (0: none since connecting, so the next one is copied whole). Update thread
        // only.
        static constexpr std::size_t kMaxFrameDirtyRects = 64;
        std::map<std::uint64_t, DirtyRect> mFrameDirtyRects;
        std::uint64_t mLastFrameId = 0;

        // update()'s frame read buffer, kept across calls (see there) and only touched
        // by this tab's update thread. Grows to the largest frame the producer has sent.
        std::unique_ptr<unsigned char[]> mFrameBuf;
        size_t mFrameBufSize = 0;
        // Whether a frame arrived since the last copyNewPixels(), and the part of mPixels it
        // and any others since changed. Under mPixelMutex.
        bool mHasNewFrame = false;
        DirtyRect mNewFrameDirty;
};

class LLEmbeddedBrowser : public LLSingleton<LLEmbeddedBrowser> {
        LLSINGLETON(LLEmbeddedBrowser);

    public:
        ~LLEmbeddedBrowser();

        // user_agent_tag: the same "SecondLife/<version> (<channel>; <skin> skin)" string
        // the legacy CEF plugin path already builds (LLViewerMedia::getCurrentUserAgent())
        // -- passed in from newview rather than computed here, since this library sits
        // below newview in the link graph and can't reach LLVersionInfo (a newview-only
        // class) the way gSavedSettings is reached elsewhere here (extern declaration).
        // Cached (mUserAgentTagCached) and used by launchProducer()'s --user-agent-tag
        // launch arg -- see that use site's own comment for why the full user agent
        // string construction happens producer-side, not here.
        void init(const std::string& user_agent_tag = "");
        void reset();

        // isUI: true for 2D floater/UI media, false for in-world/prim media -- see
        // LLEmbeddedBrowserTab's own constructor comment. backend selects the
        // producer-side implementation for this slot (see LLEmbeddedBrowserBackend); it
        // defaults to Cef so this stays a drop-in for any caller that doesn't care.
        // audioCapture/audioSink: see LLEmbeddedBrowserTab's own constructor comment.
        unsigned int create(const std::string& url, unsigned int width, unsigned int height, bool isUI,
                             LLEmbeddedBrowserBackend backend = LLEmbeddedBrowserBackend::Cef,
                             bool audioCapture = false,
                             std::shared_ptr<LLEmbeddedBrowserAudioSink> audioSink = {});
        void destroy(unsigned int id);
        void update(unsigned int id);

        // Broadcasts a cookie to the (currently or eventually) running producer's UI
        // context, and -- only if alsoPrimContext is also true -- the prim context too
        // (see kSetOpenIDCookie's own comment in cefshm_protocol.h; the caller's own
        // static policy switch for this lives in LLViewerMedia::getOpenIDCookieCoro()).
        // Not tied to any particular tab: this is the embedded-browser equivalent of
        // LLPluginClassMedia::injectOpenIDCookie(), except CEF's cookie store is already
        // shared by every tab within a context (unlike the legacy plugin's one-
        // isolated-cache-per-process model), so setting it once here is sufficient for
        // every current and future tab in that context -- no per-instance injection
        // needed. Best-effort/fire-and-forget: silently does nothing if no producer is
        // reachable right now (matches the legacy plugin's own "no OpenID cookie yet"
        // no-op case, e.g. before login completes).
        void setOpenIDCookie(const std::string& url, const std::string& name, const std::string& value,
                              const std::string& domain, const std::string& path, bool httpOnly, bool secure,
                              bool alsoPrimContext);

        // Preferences > Privacy > Clear History. Same broadcast shape as
        // setOpenIDCookie() -- CEF's control channel only, fire-and-forget,
        // reaches llCefBrowserManager::DeleteAllCookies() (which already
        // exists, clearing the UI cookie store) via a new kClearBrowsingData
        // opcode. LibVLC has no cookie-store concept, so nothing is sent to
        // SLVlcProducer.
        void clearBrowsingData();

        // Same broadcast shape as setOpenIDCookie()/clearBrowsingData() -- CEF's
        // control channel only, fire-and-forget, reaches
        // llCefBrowserManager::DeleteCookiesForUrl() via kDeleteCookiesForUrl.
        // Deletes cookies matching url's host from the UI context, and the prim
        // context too if alsoPrimContext is also true. Called once per known SL
        // domain right before a fresh login's OpenID cookie is set (see
        // LLViewerMedia::getOpenIDCookieCoro()) -- see that opcode's own comment
        // in cefshm_protocol.h for why.
        void deleteCookiesForUrl(const std::string& url, bool alsoPrimContext);
        void updateAll();
        const unsigned char* getPixels(unsigned int id);
        bool copyPixels(unsigned int id, std::vector<unsigned char>& out_pixels, unsigned int& out_width, unsigned int& out_height);
        bool copyNewPixels(unsigned int id, std::vector<unsigned char>& out_pixels, unsigned int& out_width,
                           unsigned int& out_height, unsigned int& out_dirty_x, unsigned int& out_dirty_y,
                           unsigned int& out_dirty_width, unsigned int& out_dirty_height, bool force,
                           bool out_pixels_current = false);
        unsigned int getWidth(unsigned int id);
        unsigned int getHeight(unsigned int id);
        void navigate(unsigned int id, const std::string& url);
        void goBack(unsigned int id);
        void goForward(unsigned int id);
        void stopLoad(unsigned int id);
        void reload(unsigned int id, bool ignoreCache);
        bool canGoBack(unsigned int id);
        bool canGoForward(unsigned int id);
        void resize(unsigned int id, unsigned int width, unsigned int height);
        void setPageZoom(unsigned int id, float zoom);
        void setRenderScale(unsigned int id, float scale);
        void executeJavaScript(unsigned int id, const std::string& code);
        void cut(unsigned int id);
        void copy(unsigned int id);
        void paste(unsigned int id);
        void selectAll(unsigned int id);

        void mouseMove(unsigned int id, int x, int y);
        void mouseButton(unsigned int id, int x, int y, unsigned char button, bool is_down, unsigned char click_count = 1);
        void scrollWheel(unsigned int id, int x, int y, int deltaY);
        void keyEvent(unsigned int id, LLEmbeddedBrowserKeyEventType type, unsigned int modifiers,
                      int windows_key_code, int native_key_code,
                      unsigned int character, unsigned int unmodified_character,
                      bool is_system_key);
        void setFocus(unsigned int id, bool focus);
        void setMuted(unsigned int id, bool muted);
        void setVolume(unsigned int id, float volume);
        void play(unsigned int id);
        void pause(unsigned int id);
        void stop(unsigned int id);
        bool isPlaying(unsigned int id);
        void setRenderRate(unsigned int id, unsigned int targetFps, unsigned int priorityTier, const std::string& url);
        void setHidden(unsigned int id, bool hidden);
        bool getSlotIndex(unsigned int id, unsigned int& out_index);
        void respondToFileDialog(unsigned int id, long long dialogId, const std::vector<std::string>& filePaths);
        void respondToQuery(unsigned int id, long long queryId, bool success, const std::string& response, int errorCode = 0);
        void respondToAuthRequest(unsigned int id, long long requestId, bool proceed, const std::string& username,
                                   const std::string& password);
        bool popEvent(unsigned int id, LLEmbeddedBrowserEvent& out_event);
        void setAudioSink(unsigned int id, std::shared_ptr<LLEmbeddedBrowserAudioSink> sink);
        bool isAudioClaimed(unsigned int id);
        void declineAudioCapture(unsigned int id);

        // Caps requested create() dimensions -- callers (e.g. newview, which knows about
        // EmbeddedBrowserMaxWidth/Height in settings.xml) should call this once before
        // creating tabs. Defaults to 4096x4096 if never called.
        void setMaxDimensions(unsigned int max_width, unsigned int max_height);

        // The llshmframe library this Viewer was built against -- a build-time constant,
        // always available regardless of whether any producer is connected.
        static std::string getShmFrameVersion();

        // The llCefBrowser/CEF/Chromium version block the most recently connected
        // cefshm_producer reported over the wire (see kEventVersionInfo in
        // cefshm_protocol.h) -- multi-line, matching how the legacy Dullahan-based
        // plugin's own LIBCEF_VERSION is formatted. Empty until at least one tab has
        // completed its connection handshake.
        std::string getCefBrowserVersion() const;

        // Called by LLEmbeddedBrowserTab on receiving kEventVersionInfo -- not meant for
        // other callers.
        void setCefBrowserVersion(const std::string& version);

        // The libvlc version string the most recently connected SLVlcProducer slot
        // reported over the wire -- same kEventVersionInfo opcode and one-shot,
        // per-slot-connect timing as getCefBrowserVersion() above, just from the other
        // backend. Populated whichever SLVlcProducer slot connects first in a given
        // session: a prim-media RTSP/RTMP tab (via LLEmbeddedBrowserTab, same path as
        // CEF) or parcel/streaming audio (via LLStreamingAudio_LibVLC's own IPC client,
        // since that class doesn't use LLEmbeddedBrowserTab at all -- see
        // llstreamingaudio_libvlc.cpp). Empty until at least one of those has connected.
        std::string getVlcProducerVersion() const;

        // Called by LLEmbeddedBrowserTab and by LLStreamingAudio_LibVLC on receiving
        // kEventVersionInfo -- not meant for other callers.
        void setVlcProducerVersion(const std::string& version);

        // Called by LLEmbeddedBrowserTab::connectToProducer() on its one failure branch
        // that means "no producer process reachable at all" (as opposed to one that's
        // merely busy/racing another consumer, where relaunching would just kill a
        // perfectly healthy producer). A no-op if that backend's own producer is already
        // running, if UseEmbeddedBrowser is off, or if a relaunch was already attempted
        // recently or too many times this session -- see the constants in
        // llembeddedbrowser.cpp. Since the 2026-09-30 SLCefProducer/SLVlcProducer split,
        // each backend has its own fully independent process/relaunch state (see
        // mProducers below) -- killing or relaunching one never touches the other.
        void maybeRelaunchProducer(LLEmbeddedBrowserBackend backend);

        // Called by LLEmbeddedBrowserTab::connectToProducer() on every successful
        // connect -- a real connection means whatever relaunch attempts led to it (if
        // any) worked, so a later, unrelated crash should get its own fresh budget
        // rather than inheriting an already-exhausted one.
        void resetRelaunchAttempts(LLEmbeddedBrowserBackend backend);

        // Called once the resident's own SL account name becomes known at login (see
        // LLStartUp's gDirUtilp->setPerAccountChatLogsDir() call site). Restarts the
        // CEF producer so its persistent cookie/login-state profile (--cache-dir, see
        // launchProducer()) is scoped to this one account from here on, instead of the
        // single shared profile every account was using (the producer launches once,
        // eagerly, in init() -- long before login, so the account name is never known
        // the first time it's launched). Restores, for the current persistent-profile
        // architecture, the per-account cookie-store isolation the legacy CEF plugin
        // had via its own (now dead-code, Dullahan-version-bump-dropped) username-
        // keyed cache_path mechanism -- see git history on media_plugin_cef.cpp around
        // "SL-13567 Users should have separate CEF contexts" and the later Dullahan
        // 1.20.0/CEF 139 bump that silently dropped it. A no-op if embedded-browser
        // media is off, no account name is given, or the CEF producer is already
        // running under this exact account (e.g. the same resident logging in twice
        // in a row without quitting, or a failed-then-retried login attempt).
        void restartCefProducerForAccount(const std::string& account_name);

        // Snapshot of the given backend's captured producer stdout/stderr lines (see
        // ProducerHandle::logLines below) for LLFloaterMediaMonitor's log panel. Returns
        // a copy rather than a reference so the floater can read/scroll it without
        // holding mProducerMutex for the duration -- that lock is also taken from a
        // background thread (maybeRelaunchProducer()), so holding it any longer than
        // necessary from the main thread isn't worth the allocation saved.
        std::vector<std::string> getProducerLogLines(LLEmbeddedBrowserBackend backend) const;

    private:
        // Launches the given backend's own producer (SLCefProducer or SLVlcProducer) via
        // LLProcess, storing the result in mProducers[backend].process. Returns false
        // (leaving that entry untouched) if that producer isn't available on this
        // platform (see LLDir::getSLCefProducerLauncher()/getSLVlcProducerLauncher()) or
        // the launch itself failed. Caller must hold mProducerMutex.
        bool launchProducer(LLEmbeddedBrowserBackend backend);

        // Spawns ProducerHandle::versionRequestThread for the given backend, right
        // after launchProducer() succeeds for it -- asks the just-launched producer
        // for its own version over a kRequestVersion/kVersionInfo control-channel
        // round trip (see cefshm_protocol.h), the same claim/send/reply shape
        // LLEmbeddedBrowserTab::connectToProducer() already uses for kRequestSlot,
        // but without ever allocating a slot. Runs off the main thread so a slow or
        // unresponsive producer can never add to Viewer startup time; joined in
        // reset() before this object (and the version setters it calls into) can be
        // destroyed. A no-op either way if it never gets a reply in time -- the
        // existing per-slot kEventVersionInfo fallback (once a real tab connects)
        // still applies exactly as before this existed.
        void requestProducerVersion(LLEmbeddedBrowserBackend backend);

        // Drains whatever complete lines are currently available on the given backend's
        // stdout/stderr pipe into mProducers[backend].logLines (capped -- see
        // kMaxLogLines in llembeddedbrowser.cpp). Called from the LLEventPump listeners
        // launchProducer() registers on each pipe's getPump() -- see ProducerHandle's
        // stdoutListener/stderrListener below. line_prefix distinguishes stderr lines
        // ("[stderr] ") since stdout and stderr are two separate OS pipes drained
        // independently: their relative arrival order in the merged log is whatever
        // order the two listeners happened to fire in that tick, not necessarily the
        // producer's own real write order.
        void drainProducerLogPipe(LLEmbeddedBrowserBackend backend, const std::shared_ptr<LLProcess>& proc,
                                   int slot, const char* line_prefix);

        // Looks up a tab under mTabsMutex and returns a shared_ptr copy rather than a
        // reference into the map, so callers can safely call (potentially slow) methods
        // on the returned tab with mTabsMutex already released -- a concurrent destroy()
        // erasing the map entry only drops the map's reference; the tab object itself
        // stays alive until the caller's shared_ptr copy also goes out of scope. This
        // keeps mTabsMutex held only for a brief map lookup, never for the duration of a
        // tab's own (per-tab-mutex-protected) work, which is the whole point of giving
        // each tab its own thread and buffer.
        std::shared_ptr<LLEmbeddedBrowserTab> findTab(unsigned int id);

        // Diagnostic only (added 2026-08-19 while chasing a crash inside LLMutex::
        // lock(), reached via findTab() on a per-tab background update thread, under
        // heavy concurrent-media load): a crash that specific means `this` (or
        // something it points at) was invalid at the moment of the call, but static
        // code reading alone couldn't confirm whether that's a genuine use-after-free/
        // heap corruption or something else. A plain member read here can't be made
        // any safer than the mutex lock itself was if `this` is fully unmapped -- but
        // if the real cause is heap corruption or a stale pointer into a still-mapped,
        // reused block (the more likely case on Windows' default heap, which doesn't
        // unmap small freed blocks immediately), checking this turns a raw,
        // uninformative access violation into a clear, actionable diagnosis instead.
        // Remove once the actual root cause is confirmed and fixed.
        static constexpr std::uint32_t kAliveCanary = 0x8bb1a91e;
        static constexpr std::uint32_t kDeadCanary  = 0xdeadc0de;
        std::uint32_t mAliveCanary = kAliveCanary;

        // Set once, from init() on the main thread, at Viewer startup -- every one of
        // these is already documented at its launchProducer() use site as a launch-
        // time-only setting (relaunch, not live, is how a changed value ever takes
        // effect), so caching them costs nothing behaviorally. maybeRelaunchProducer()
        // and launchProducer() read these cached copies instead of calling
        // gSavedSettings directly, because both run on each tab's own background
        // update thread (see mProducerMutex's own comment below): LLControlGroup isn't
        // safe to read concurrently with whatever the main thread is doing to it at
        // the same moment, and doing so corrupted memory badly enough to crash --
        // confirmed via a real repro with a call stack rooted at exactly this kind of
        // gSavedSettings.getBOOL() call, several frames removed from any symbol that
        // actually accounts for it.
        bool mUseEmbeddedBrowserCached = false;
        bool mProducerConsoleCached = false;
        bool mDebuggingCached = false;
        unsigned int mRemoteDebuggingPortCached = 0;
        bool mJavascriptEnabledCached = true;
        bool mCookiesEnabledCached = true;
        bool mProxyEnabledCached = false;
        std::string mProxyAddressCached;
        int mProxyPortCached = 0;
        std::string mExtraSwitchesCached;

        // Set once, from init()'s own parameter -- see that method's own comment.
        // Static for the producer's whole lifetime: unlike the legacy plugin path
        // (LLViewerMedia::updateBrowserUserAgent(), reactive to e.g. a skin change),
        // CEF's user agent is a CefSettings-level, process-wide value fixed at
        // CefInitialize() time -- there's no live-update path here without a full
        // producer restart, which would disrupt every open tab just for a cosmetic
        // skin-name change. Accepted as a known limitation rather than chased further.
        std::string mUserAgentTagCached;

        // Account subfolder the CEF producer's --cache-dir is currently scoped to --
        // empty before any account name is known (the shared, pre-login default used
        // by launchProducer()). Set only from restartCefProducerForAccount(), never
        // from init() -- see that method's own comment.
        std::string mCefAccountSubfolderCached;

        mutable LLMutex mTabsMutex;
        std::map<unsigned int, std::shared_ptr<LLEmbeddedBrowserTab>> mTabs;
        unsigned int mNextTabId = 0;
        unsigned int mMaxWidth = 4096;
        unsigned int mMaxHeight = 4096;

        // A plain std::mutex, not LLMutex: this is read from LLFloaterAbout's
        // fetchServerReleaseNotesCoro coroutine (via getCefBrowserVersion(), see
        // llappviewer.cpp's getViewerInfo()) as well as from ordinary code, and
        // LLMutex asserts it is never locked from within a coroutine. A real
        // OS-level mutex is still correct here -- the actual writer is a genuine
        // background OS thread (LLEmbeddedBrowserTab's update thread), not another
        // coroutine, so there's no cooperative-scheduling deadlock risk to guard
        // against, just a short-lived std::string read/write to protect.
        mutable std::mutex mCefVersionMutex;
        std::string mCefBrowserVersion;

        // Same rationale as mCefVersionMutex above, plus one more writer:
        // LLStreamingAudio_LibVLC's own background update path, not just
        // LLEmbeddedBrowserTab's update thread.
        mutable std::mutex mVlcVersionMutex;
        std::string mVlcProducerVersion;

        // Per-backend process handle plus its own independent relaunch bookkeeping --
        // since the 2026-09-30 SLCefProducer/SLVlcProducer split, these are two wholly
        // separate OS processes with no ordering constraint between them, so each gets
        // its own entry rather than sharing one. Indexed by
        // static_cast<std::size_t>(LLEmbeddedBrowserBackend).
        struct ProducerHandle
        {
            std::shared_ptr<LLProcess> process;
            int relaunchAttempts = 0;
            std::chrono::steady_clock::time_point lastRelaunchAttempt;

            // Captured stdout/stderr lines from this producer process, for
            // LLFloaterMediaMonitor's log panel -- an in-app, all-3-platforms
            // replacement for the Windows-only --console/AllocConsole() path
            // (EmbeddedBrowserProducerConsole). Bounded (see kMaxLogLines in
            // llembeddedbrowser.cpp) so a noisy producer can't grow this unbounded;
            // oldest lines drop first. stdoutListener/stderrListener are
            // LLTempBoundListener (a scoped_connection), so reassigning them on a
            // relaunch (see launchProducer()) automatically disconnects the previous
            // producer's listeners first -- no explicit disconnect() needed.
            std::deque<std::string> logLines;
            LLTempBoundListener stdoutListener;
            LLTempBoundListener stderrListener;

            // See requestProducerVersion()'s own comment. Only ever touched from the
            // main thread (spawned in init(), joined in reset()) -- the thread body
            // itself never touches ProducerHandle at all, so this needs no extra
            // synchronization beyond what mProducerMutex already gives the rest of
            // this struct.
            std::thread versionRequestThread;
        };

        // Guards mProducers -- touched from init()/reset() on the main thread and from
        // maybeRelaunchProducer()/resetRelaunchAttempts() on any tab's own background
        // update thread.
        mutable LLMutex mProducerMutex;
        std::array<ProducerHandle, 2> mProducers;

        // Brackets the other end of the object from mAliveCanary above -- diagnostic
        // only, same removal note applies. A hit on this one but not the leading one
        // (or vice versa) narrows a stray write to one side of the object; both
        // hit together, or with very different values, suggests something broader
        // (e.g. an oversized copy) rather than a single stray pointer-sized write.
        std::uint32_t mTrailingCanary = kAliveCanary;
};
