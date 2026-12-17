
/**
 * @file llembeddedbrowser.cpp
 * @brief Implementation of LLEmbeddedBrowser class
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

#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

#include "linden_common.h"

#include "llembeddedbrowser.h"

#include "llthread.h"

#include <shmframe/llshmframe.h>
#include <shmframe/llShmFrameVersion.h>
#include "cefshm_protocol.h"

#include "llapp.h"
#include "llcontrol.h"
#include "lldir.h"
#include "llevents.h"
#include "llprocess.h"

// llembeddedbrowser sits below newview in the link graph, so gSavedSettings
// (defined in llviewercontrol.cpp) is only reachable via extern -- resolved
// at final-link time, matching the same pattern llplugin/llpluginclassmedia.cpp
// already uses for the same reason.
extern LLControlGroup gSavedSettings;

using namespace cefshm_demo;

namespace {
    // Matches llcefshm-example's own CefShmConsumer::connectToProducer() timings --
    // long enough to outlast a losing control-channel race against another consumer
    // (that library steals a crashed claimant's channel after ~2s) or a producer
    // that just hasn't started yet.
    constexpr auto kControlClaimRetryInterval = std::chrono::milliseconds(50);
    constexpr auto kControlClaimTimeout       = std::chrono::seconds(3);
    constexpr auto kSlotRequestTimeout        = std::chrono::seconds(2);
    constexpr auto kSlotReplyPollInterval     = std::chrono::milliseconds(5);

    // LLEmbeddedBrowser::requestProducerVersion()'s own claim timeout -- deliberately
    // much longer than kControlClaimTimeout above. That one is fine at 3s because its
    // only caller (LLEmbeddedBrowserTab::connectToProducer()) is retried every tick on
    // failure, so a slow producer just costs a few more ticks, not a lost attempt.
    // requestProducerVersion() runs exactly once per backend per session, on its own
    // background thread -- it costs nothing to let it wait out a producer whose control
    // channel doesn't exist yet because it's still mid-startup (e.g. SLVlcProducer's
    // libvlc_new(), which runs to completion before that producer even creates its
    // control-channel publisher -- see run_producer() there), but a failed one-shot
    // attempt means Help > About's version field silently stays empty until a real tab
    // happens to connect, with no second chance.
    constexpr auto kVersionProbeClaimTimeout = std::chrono::seconds(20);

    // How long a one-shot, best-effort control-channel broadcast (kShutdownProducer,
    // kSetOpenIDCookie) will retry claiming the channel before giving up silently.
    constexpr auto kControlBroadcastTimeout = std::chrono::milliseconds(500);

    // How long LLEmbeddedBrowser::reset() waits for a graceful kShutdownProducer
    // request to actually exit the producer before giving up and falling back to
    // LLProcess::kill() (a hard TerminateProcess() on Windows, no cleanup at all).
    constexpr auto kShutdownGracePeriod  = std::chrono::seconds(2);
    constexpr auto kShutdownPollInterval = std::chrono::milliseconds(50);

    // Bounds how aggressively LLEmbeddedBrowser::maybeRelaunchProducer() will
    // respawn a producer (SLCefProducer or SLVlcProducer -- each backend has its own
    // independent attempt budget): multiple tabs' background threads can all notice
    // "not running" within milliseconds of each other (debounced by the backoff
    // below), and a second concurrent Viewer instance racing for the same
    // control-channel name would otherwise tight-loop respawning a process that
    // dies almost immediately every time (its own control-channel LLPublisher::
    // create() fails against the first instance's live one) -- capping total
    // attempts bounds that worst case at a few wasted process launches rather
    // than an unbounded spin.
    constexpr int  kMaxRelaunchAttempts = 3;
    constexpr auto kRelaunchBackoff     = std::chrono::seconds(5);

    // Caps LLEmbeddedBrowser::ProducerHandle::logLines -- enough scrollback for
    // LLFloaterMediaMonitor's log panel to be useful without the deque growing
    // unbounded if a producer gets chatty (or stays open across a long session).
    constexpr std::size_t kMaxLogLines = 1000;

    // Retry cadence for claiming a just-granted audio channel (see pumpAudio()), and how
    // long that can keep failing before it's worth a warning.
    constexpr auto kAudioClaimRetryInterval = std::chrono::milliseconds(100);
    constexpr auto kAudioClaimWarnAfter     = std::chrono::seconds(3);

    // Splits the EmbeddedBrowserExtraSwitches setting into Chromium switches, each "name"
    // or "name=value": separated by spaces, or by commas before a value ("a,b=c,d" is a and
    // b=c,d), leading dashes optional.
    std::vector<std::string> splitExtraSwitches(const std::string& switches)
    {
        std::vector<std::string> result;
        std::string current;
        for (size_t i = 0; i <= switches.size(); ++i)
        {
            const char c = (i < switches.size()) ? switches[i] : ' ';
            const bool separator = c == ' ' || c == '\t' || c == '\r' || c == '\n'
                || (c == ',' && current.find('=') == std::string::npos);
            if (!separator)
            {
                current += c;
                continue;
            }
            const size_t start = current.find_first_not_of('-');
            if (start != std::string::npos && current[start] != '=')
            {
                result.push_back(current.substr(start));
            }
            current.clear();
        }
        return result;
    }
}

LLEmbeddedBrowserTab::LLEmbeddedBrowserTab(LLEmbeddedBrowser* browser, unsigned int id, const std::string& url, unsigned int width, unsigned int height, bool isUI, LLEmbeddedBrowserBackend backend, unsigned int maxWidth, unsigned int maxHeight, bool audioCapture, std::shared_ptr<LLEmbeddedBrowserAudioSink> audioSink) :
    mAudioCapture(audioCapture),
    mIsUI(isUI),
    mBackend(backend),
    mWidth(width),
    mHeight(height),
    mRequestedWidth(width),
    mRequestedHeight(height),
    mMaxWidth(maxWidth),
    mMaxHeight(maxHeight),
    mCurrentUrl(url)
{
    mAudioSink = std::move(audioSink);

    // Zero-initialized: this shows as black until connectToProducer() succeeds and the
    // first real frame arrives, rather than whatever garbage new[] handed back -- the
    // handshake with cefshm_producer can take up to a few seconds, unlike the
    // checkerboard placeholder this replaces, which painted its first frame instantly.
    mPixels = new unsigned char[(size_t)mWidth * mHeight * mDepth]();

    mUpdateThread = std::make_unique<LLEmbeddedBrowserUpdateThread>(browser, id);
    mUpdateThread->start();
}

void LLEmbeddedBrowserTab::stopUpdateThread()
{
    if (!mUpdateThread) return;

    mUpdateThread->shutdown();

    // Diagnostic only -- see isInsideRunLoop()'s own comment. If this ever fires,
    // it proves shutdown() concluded the thread was done while its detached OS
    // thread was still genuinely inside run()'s loop body. Confirmed to fire in
    // practice (2026-08-19) for exactly the self-referential-destruction case
    // LLEmbeddedBrowser::destroy()'s own call to this method now prevents --
    // safe to remove once that fix has had a real soak test.
    if (mUpdateThread->isInsideRunLoop())
    {
        LL_ERRS("EmbeddedBrowser") << "LLEmbeddedBrowserTab::stopUpdateThread(): "
            "shutdown() returned but the update thread is still inside its run() loop "
            "body -- this proves the thread-lifecycle race, not corrupted memory "
            "contents after the fact." << LL_ENDL;
    }
}

LLEmbeddedBrowserTab::~LLEmbeddedBrowserTab()
{
    stopUpdateThread();
    mUpdateThread.reset();

    // delete[] must happen under the same lock copyPixels()/getPixels() use --
    // a mutex only serializes callers that actually acquire it, so freeing
    // mPixels outside the lock (as this used to do) gave no protection at all
    // against a concurrent, properly-locked copyPixels() call (every frame,
    // via preMediaTexUpdate()) already mid-copy from this same buffer: a real
    // use-after-free, racing the free against an in-progress
    // out_pixels.assign(mPixels, ...) read. Confirmed the hard way: this
    // corrupted a later, completely unrelated heap allocation (an
    // std::vector<uint8_t> inside a toolbar LLCommand's LLSD member),
    // manifesting as a many-seconds-long "hang" destroying it at
    // LLSingletonBase::deleteAll() time during final Viewer shutdown.
    // (That symptom's real cause turned out to be unrelated to this fix --
    // see the LLCommand/LLShmCommand ODR-violation fix, 2026-09-17.)
    LLMutexLock lock(&mPixelMutex);
    mSub.reset(); // clean detach -- lets cefshm_producer free this slot right away
    mAudioSub.reset();
    delete[] mPixels;
    mPixels = nullptr;
}

bool LLEmbeddedBrowserTab::connectToProducer()
{
    // Claim the control channel. A losing race must destroy this LLSubscriber and
    // open() a fresh one to retry -- poll() on an already-connected instance can never
    // re-attempt the claim, it only re-validates the session it already has.
    // Since the 2026-09-30 SLCefProducer/SLVlcProducer split, each backend has its own
    // control channel (and per-view channel prefix, used below) -- this tab talks only
    // to whichever one its own mBackend fixes it to.
    const char* control_channel_name = (mBackend == LLEmbeddedBrowserBackend::LibVlc)
        ? kVlcControlChannelName : kControlChannelName;

    std::unique_ptr<LLSubscriber> ctrl;
    const auto claim_deadline = std::chrono::steady_clock::now() + kControlClaimTimeout;
    for (;;)
    {
        ctrl = LLSubscriber::open(control_channel_name);
        if (!ctrl->producer_responsive())
        {
            // The one failure branch in this method that means "no producer
            // process at all," as opposed to one that's merely busy/racing
            // -- see LLEmbeddedBrowser::maybeRelaunchProducer().
            //
            // Deliberately producer_responsive() (heartbeat-fresh), not the
            // weaker connected() (merely "a segment mapped") -- on a platform
            // whose named shared memory isn't refcounted by live process
            // handles (POSIX shm_open/shm_unlink, unlike Windows' named file
            // mappings), a producer killed without a clean shutdown leaves its
            // segment mapped and discoverable indefinitely. connected() would
            // see that stale segment and call this tab "connected" forever,
            // so maybeRelaunchProducer() below would never fire -- confirmed
            // via a real repro: killing SLCefProducer never triggered a
            // relaunch on macOS, though the same kill correctly did on
            // Windows, where the OS destroys the mapping once the producer's
            // own handle closes. producer_responsive() already exists
            // specifically for this (see its own header comment and poll()'s
            // use of it below for the already-connected case) -- this is the
            // same staleness check, just also applied to the initial connect.
            LLEmbeddedBrowser::instance().maybeRelaunchProducer(mBackend);
            return false; // no producer reachable right now
        }
        if (ctrl->owns_command_channel()) break;

        if (std::chrono::steady_clock::now() >= claim_deadline)
        {
            return false;
        }
        ctrl.reset();
        std::this_thread::sleep_for(kControlClaimRetryInterval);
    }

    std::uint64_t req_id = 0;
    std::uint8_t request_payload[kRequestSlotBytes];
    // audioOnly is always false here -- a browser tab always has a visual surface (a
    // floater or prim face); only LLStreamingAudio_LibVLC's own parcel-audio IPC client
    // (llstreamingaudio_libvlc.cpp) ever requests an audio-only slot.
    const std::uint32_t request_len = pack_request_slot(request_payload, mIsUI, mMaxWidth, mMaxHeight,
                                                          static_cast<std::uint8_t>(mBackend), false,
                                                          mAudioCapture);
    if (!ctrl->send(kRequestSlot, request_payload, request_len, 0, &req_id))
    {
        return false;
    }

    LLShmCommand reply;
    bool got_reply = false;
    const auto reply_deadline = std::chrono::steady_clock::now() + kSlotRequestTimeout;
    while (std::chrono::steady_clock::now() < reply_deadline)
    {
        if (ctrl->receive(reply) && reply.reply_to == req_id) { got_reply = true; break; }
        std::this_thread::sleep_for(kSlotReplyPollInterval);
    }
    if (!got_reply)
    {
        return false;
    }

    std::uint32_t index = 0;
    std::uint8_t slot_flags = 0;
    if (reply.type != kSlotAssigned || !unpack_slot_assigned(reply.data.data(), reply.data.size(), index, slot_flags))
    {
        return false; // producer has no free slot right now
    }

    ctrl.reset(); // release the control claim for the next requester

    const bool is_vlc = (mBackend == LLEmbeddedBrowserBackend::LibVlc);
    const std::string channel_prefix = is_vlc ? kVlcChannelPrefix : kChannelPrefix;
    auto sub = LLSubscriber::open(channel_prefix + std::to_string(index));
    if (!sub->connected() || !sub->owns_command_channel())
    {
        return false;
    }

    // Only trust the grant, not our own request -- an older producer (or one that
    // declined) replies without the flag and keeps playing this tab's audio itself. The
    // producer creates the audio segment before replying, same as the view segment above,
    // but it may not be claimable the instant we get here -- pumpAudio() keeps retrying
    // the claim rather than this tab giving up on audio for its whole lifetime.
    mAudioSub.reset();
    mAudioChannelName.clear();
    mAudioDeclined.store(false); // a fresh connection gets a fresh attempt -- see declineAudioCapture()
    if (mAudioCapture && (slot_flags & kSlotFlagAudioCapture))
    {
        const std::string audio_prefix = is_vlc ? kVlcAudioChannelPrefix : kAudioChannelPrefix;
        mAudioChannelName = audio_prefix + std::to_string(index);
        mAudioSub = LLSubscriber::open(mAudioChannelName);
        mAudioClaimLogged = false;
        mAudioClaimWarned = false;
        mAudioClaimDeadline = std::chrono::steady_clock::now() + kAudioClaimWarnAfter;
        mNextAudioClaimAttempt = std::chrono::steady_clock::now() + kAudioClaimRetryInterval;
    }
    mAudioClaimed.store(false);

    LLMutexLock lock(&mPixelMutex);
    mSub = std::move(sub);
    mSlotIndex = index;
    mHasSlotIndex = true;
    // The producer always starts a fresh view at its own default (960x540), regardless
    // of what this tab's create()/resize() actually asked for -- ask it to match right
    // away, and BEFORE the initial navigate below, rather than sitting at the wrong size
    // until some later, unrelated resize(). Sending kSetUrl first (as this used to) let
    // the real page start loading/laying itself out at 960x540 -- if the page decides its
    // responsive layout via its own JS rather than pure CSS media queries, that wrong-size
    // decision can stick even once the buffer is resized correctly a moment later, which
    // is exactly what an intermittently mis-sized login page looks like. Uses
    // mRequestedWidth/mRequestedHeight, not mWidth/mHeight: this handshake can take up to
    // a few seconds (see mUpdateThread's own comment), and a resize() requested by the
    // caller anytime during that window only ever updates the former (see resize()).
    // Temporary diagnostic, see resize()'s matching log call -- the initial size
    // requested as part of the connect handshake, same meaning as a later resize().
    LL_INFOS("EmbeddedZoom") << "tab=" << this << " connect-resize requested="
        << mRequestedWidth << "x" << mRequestedHeight << LL_ENDL;
    std::uint8_t payload[8];
    pack_size(payload, mRequestedWidth, mRequestedHeight);
    mSub->send(kResize, payload, 8);

    // Replay the current gain BEFORE kSetUrl, for the same reason kResize goes before
    // it: on a LibVLC-backed slot kSetUrl starts playback immediately (the stream
    // equivalent of CEF navigating and painting -- there's no separate "play" step), so
    // sending the level only afterward would let an out-of-rolloff-range stream play at
    // the producer's default volume for the first fraction of a second. Sent
    // unconditionally rather than only for LibVLC slots -- a CEF-backed producer just
    // collapses it to its existing mute/unmute capability (see kSetVolume's own comment
    // in cefshm_protocol.h), so this tab never has to reason about which backend it got.
    std::uint8_t vol_payload[1];
    vol_payload[0] = static_cast<std::uint8_t>(llclamp(mVolume, 0.0f, 1.0f) * 100.0f + 0.5f);
    mSub->send(kSetVolume, vol_payload, 1);

    // After kSetVolume, not before: on a CEF slot kSetVolume itself collapses to a
    // mute/unmute, which would otherwise undo this. Only replayed when muted -- an
    // explicit unmute here would reset a LibVLC slot's volume to 100 (see kSetMuted),
    // and kSetVolume above has already left an unmuted slot audible.
    if (mMuted)
    {
        std::uint8_t mute_payload[1] = { 1 };
        mSub->send(kSetMuted, mute_payload, 1);
    }

    // Page zoom and render rate are per-browser state too, and a fresh slot starts at
    // 1.0 and unthrottled -- replay whatever the caller asked for so far.
    if (mPageZoom != 1.0f)
    {
        // Temporary diagnostic for the QA-reported login-page giant-zoom bug, see the
        // matching log calls in llmediactrl.cpp/llviewermedia.cpp -- tagged
        // "EmbeddedZoom" so it's easy to grep out of secondlife.log. Confirms what value
        // actually gets sent at connect time, and that it happens before kSetUrl.
        LL_INFOS("EmbeddedZoom") << "tab=" << this << " connect-replay zoom=" << mPageZoom << LL_ENDL;
        std::uint8_t zoom_payload[4];
        pack_f32(zoom_payload, mPageZoom);
        mSub->send(kSetPageZoom, zoom_payload, 4);
    }
    if (mRenderScale != 1.0f)
    {
        std::uint8_t scale_payload[4];
        pack_f32(scale_payload, mRenderScale);
        mSub->send(kSetRenderScale, scale_payload, 4);
    }
    if (mRenderRateFps != 0 || mRenderRateTier != 0)
    {
        std::vector<std::uint8_t> rate_payload(5 + mRenderRateUrl.size());
        const std::uint32_t n = pack_render_rate(rate_payload.data(), std::uint32_t(mRenderRateFps),
                                                  std::uint8_t(mRenderRateTier), mRenderRateUrl);
        mSub->send(kSetRenderRate, rate_payload.data(), n);
    }
    if (mHidden)
    {
        std::uint8_t hidden_payload[1] = { 1 };
        mSub->send(kSetHidden, hidden_payload, 1);
    }

    if (!mCurrentUrl.empty())
    {
        mSub->send_text(kSetUrl, mCurrentUrl);
    }

    if (mHadDisconnected)
    {
        mHadDisconnected = false;
        LLEmbeddedBrowserEvent event;
        event.type = LLEmbeddedBrowserEventType::ProducerReconnected;
        mEvents.push_back(event);
    }

    // A real connection just succeeded, so any earlier relaunch attempts
    // (this episode or a prior one) are no longer relevant -- give a later,
    // unrelated crash its own fresh attempt budget.
    LLEmbeddedBrowser::instance().resetRelaunchAttempts(mBackend);

    return true;
}

void LLEmbeddedBrowserTab::drainCommands()
{
    LLShmCommand cmd;
    while (mSub->receive(cmd))
    {
        LLEmbeddedBrowserEvent event;
        switch (cmd.type)
        {
            case kEventLoadStart:
                event.type = LLEmbeddedBrowserEventType::LoadStart;
                break;
            case kEventLoadEnd:
                event.type = LLEmbeddedBrowserEventType::LoadEnd;
                unpack_u32(cmd.data.data(), cmd.data.size(), event.mValue);
                break;
            case kEventTitleChanged:
                event.type = LLEmbeddedBrowserEventType::TitleChanged;
                event.mText = std::string(cmd.text());
                break;
            case kEventAddressChanged:
                event.type = LLEmbeddedBrowserEventType::AddressChanged;
                event.mText = std::string(cmd.text());
                // Keep mCurrentUrl honest against the real displayed page, not just
                // navigate()'s own idea of it -- goBack()/goForward() (and any other
                // navigation that changes the address without going through
                // navigate(), e.g. a clicked link) never touched it otherwise, so a
                // same-URL re-navigate (see navigate()'s own dedup guard) could wrongly
                // no-op against a stale value: Home after Back landed on the Home URL's
                // *address bar text* with the previous page's content still showing,
                // since navigate("home_url") silently did nothing.
                {
                    LLMutexLock lock(&mPixelMutex);
                    mCurrentUrl = event.mText;
                }
                break;
            case kEventCursorChanged:
                event.type = LLEmbeddedBrowserEventType::CursorChanged;
                unpack_u32(cmd.data.data(), cmd.data.size(), event.mValue);
                break;
            case kEventClickLinkHref:
                event.type = LLEmbeddedBrowserEventType::ClickLinkHref;
                unpack_click_href(cmd.data.data(), cmd.data.size(), event.mText, event.mTarget);
                break;
            case kEventClickLinkNoFollow:
                event.type = LLEmbeddedBrowserEventType::ClickLinkNoFollow;
                unpack_click_nofollow(cmd.data.data(), cmd.data.size(), event.mText,
                                      event.mUserGesture, event.mIsRedirect);
                break;
            case kEventRenderProcessTerminated: {
                event.type = LLEmbeddedBrowserEventType::RenderProcessTerminated;
                std::int32_t status = 0, error_code = 0;
                unpack_render_process_terminated(cmd.data.data(), cmd.data.size(), status, error_code);
                event.mValue = static_cast<unsigned int>(status);
                event.mErrorCode = error_code;
                break;
            }
            case kEventBeforeBrowse:
                event.type = LLEmbeddedBrowserEventType::BeforeBrowse;
                unpack_click_nofollow(cmd.data.data(), cmd.data.size(), event.mText,
                                      event.mUserGesture, event.mIsRedirect);
                break;
            case kEventLoadError:
                event.type = LLEmbeddedBrowserEventType::LoadError;
                unpack_load_error(cmd.data.data(), cmd.data.size(), event.mValue, event.mText);
                break;
            case kEventFileDialogRequest: {
                event.type = LLEmbeddedBrowserEventType::FileDialogRequest;
                std::int64_t dialogId = 0;
                unpack_file_dialog_request(cmd.data.data(), cmd.data.size(), dialogId, event.mValue, event.mText);
                event.mDialogId = dialogId;
                break;
            }
            case kEventJSQuery: {
                event.type = LLEmbeddedBrowserEventType::JSQuery;
                std::int64_t queryId = 0;
                unpack_js_query(cmd.data.data(), cmd.data.size(), queryId, event.mPersistent, event.mText);
                event.mDialogId = queryId;
                break;
            }
            case kEventAuthRequest: {
                event.type = LLEmbeddedBrowserEventType::AuthRequest;
                std::int64_t requestId = 0;
                bool isProxy = false; // not surfaced -- see the event type's own comment
                unpack_auth_request(cmd.data.data(), cmd.data.size(), requestId, event.mText, event.mTarget, isProxy);
                event.mDialogId = requestId;
                break;
            }
            case kEventStatusTextChanged:
                event.type = LLEmbeddedBrowserEventType::StatusTextChanged;
                event.mText = std::string(cmd.text());
                break;
            case kEventConsoleMessage: {
                event.type = LLEmbeddedBrowserEventType::ConsoleMessage;
                std::int32_t line = 0;
                unpack_console_message(cmd.data.data(), cmd.data.size(), event.mText, event.mTarget, line);
                event.mValue = static_cast<unsigned int>(line);
                break;
            }
            case kEventVersionInfo:
                // Global info about whatever producer is connected, not a per-tab UI
                // event -- doesn't go through mEvents. Routed by this tab's own fixed
                // backend rather than assuming CEF, since a LibVLC-backed prim-media
                // tab (RTSP/RTMP) reports its version over this exact same opcode too
                // (see LLEmbeddedBrowserBackend).
                if (mBackend == LLEmbeddedBrowserBackend::LibVlc)
                {
                    LLEmbeddedBrowser::instance().setVlcProducerVersion(std::string(cmd.text()));
                }
                else
                {
                    LLEmbeddedBrowser::instance().setCefBrowserVersion(std::string(cmd.text()));
                }
                continue;
            case kEventNavStateChanged:
                // Cached state, polled every frame via canGoBack()/canGoForward() (to
                // enable/disable a back/forward button) -- not a discrete occurrence,
                // so doesn't go through mEvents either.
                if (cmd.data.size() >= 2)
                {
                    LLMutexLock lock(&mPixelMutex);
                    mCanGoBack    = cmd.data[0] != 0;
                    mCanGoForward = cmd.data[1] != 0;
                }
                continue;
            case kEventPlaybackStateChanged:
                // Cached state, polled every frame via isPlaying() (to pick which of
                // LLPanelPrimMediaControls' Play/Pause buttons to show) -- not a discrete
                // occurrence, so doesn't go through mEvents either. See that opcode's own
                // comment in cefshm_protocol.h.
                if (!cmd.data.empty())
                {
                    LLMutexLock lock(&mPixelMutex);
                    mIsPlaying = cmd.data[0] != 0;
                }
                continue;
            case kEventFrameDirtyRect: {
                // Not an event either: kept until the frame it belongs to is read -- see
                // update() and kEventFrameDirtyRect's own comment in cefshm_protocol.h.
                std::int64_t frame_id = 0;
                std::uint32_t x = 0, y = 0, width = 0, height = 0;
                if (unpack_frame_dirty_rect(cmd.data.data(), cmd.data.size(), frame_id, x, y, width, height) &&
                    frame_id > 0)
                {
                    DirtyRect rect{ x, y, x + width, y + height };
                    auto found = mFrameDirtyRects.find((std::uint64_t)frame_id);
                    if (found != mFrameDirtyRects.end() && (rect.mX1 <= rect.mX0 || rect.mY1 <= rect.mY0))
                    {
                        rect = found->second; // an empty rect adds nothing
                    }
                    else if (found != mFrameDirtyRects.end() && found->second.mX1 > found->second.mX0 &&
                             found->second.mY1 > found->second.mY0)
                    {
                        // A frame whose publish failed was re-sent under the same id.
                        rect.mX0 = llmin(rect.mX0, found->second.mX0);
                        rect.mY0 = llmin(rect.mY0, found->second.mY0);
                        rect.mX1 = llmax(rect.mX1, found->second.mX1);
                        rect.mY1 = llmax(rect.mY1, found->second.mY1);
                    }
                    mFrameDirtyRects[(std::uint64_t)frame_id] = rect;
                    while (mFrameDirtyRects.size() > kMaxFrameDirtyRects)
                    {
                        // Only ever reached if frames stop being read -- forgetting the
                        // oldest just means that frame gets copied whole.
                        mFrameDirtyRects.erase(mFrameDirtyRects.begin());
                    }
                }
                continue;
            }
            default:
                continue; // not an event opcode this tab understands
        }

        LLMutexLock lock(&mPixelMutex);
        mEvents.push_back(event);
    }
}

bool LLEmbeddedBrowserTab::getFrameDirtyRect(std::uint64_t frame_id, DirtyRect& out_rect) const
{
    // Every frame since the last one copied needs its rect: a missing one means the
    // change it describes is unknown.
    if (mLastFrameId == 0 || frame_id <= mLastFrameId || frame_id - mLastFrameId > kMaxFrameDirtyRects)
    {
        return false;
    }
    bool any = false;
    for (std::uint64_t id = mLastFrameId + 1; id <= frame_id; ++id)
    {
        auto found = mFrameDirtyRects.find(id);
        if (found == mFrameDirtyRects.end())
        {
            return false;
        }
        if (found->second.mX1 <= found->second.mX0 || found->second.mY1 <= found->second.mY0)
        {
            continue; // nothing changed in that frame
        }
        if (!any)
        {
            out_rect = found->second;
            any = true;
        }
        else
        {
            out_rect.mX0 = llmin(out_rect.mX0, found->second.mX0);
            out_rect.mY0 = llmin(out_rect.mY0, found->second.mY0);
            out_rect.mX1 = llmax(out_rect.mX1, found->second.mX1);
            out_rect.mY1 = llmax(out_rect.mY1, found->second.mY1);
        }
    }
    if (!any)
    {
        out_rect = DirtyRect{}; // known, and empty
    }
    return true;
}

void LLEmbeddedBrowserTab::update()
{
    if (!mSub)
    {
        connectToProducer(); // best-effort; failure just leaves the current buffer and retries next tick
        return;
    }

    drainCommands();

    pumpAudio();

    // The frame is read into a buffer kept across calls. The vector overload of
    // read_latest() resizes its buffer to the producer's maximum frame size before it
    // even looks for a new frame, and a fresh vector here meant allocating, zero-filling
    // (touching every page) and freeing that much memory on every tick of every tab,
    // even with no new frame: about 70% of a core per tab at 60 ticks a second. This
    // buffer is left uninitialised and grows to the size of the frames actually sent.
    LLFrameInfo info{};
    LLReadResult result = mSub->read_latest(mFrameBuf.get(), mFrameBufSize, info);
    // Capped so a size read from a segment that is being torn down (see reset()) can't
    // ask for an absurd allocation: 64 MB is a 4096x4096 BGRA frame.
    constexpr std::uint64_t kMaxFrameBytes = 4096ull * 4096ull * 4ull;
    if (result == LLReadResult::BufferTooSmall && info.payload_bytes > mFrameBufSize &&
        info.payload_bytes <= kMaxFrameBytes)
    {
        mFrameBufSize = (size_t)info.payload_bytes;
        mFrameBuf.reset(new unsigned char[mFrameBufSize]);
        result = mSub->read_latest(mFrameBuf.get(), mFrameBufSize, info);
    }

    if (result == LLReadResult::Disconnected)
    {
        LLMutexLock lock(&mPixelMutex);
        mSub.reset(); // producer went away -- connectToProducer() retries on a later tick
        mAudioSub.reset(); // the reconnect negotiates capture afresh
        mAudioClaimed.store(false);
        mHasSlotIndex = false; // stale once disconnected -- a reconnect may land on a different slot
        mLastFrameId = 0; // a reconnect starts from a whole frame -- see getFrameDirtyRect()
        mFrameDirtyRects.clear();
        if (!mHadDisconnected)
        {
            mHadDisconnected = true;
            LLEmbeddedBrowserEvent event;
            event.type = LLEmbeddedBrowserEventType::ProducerDisconnected;
            mEvents.push_back(event);
        }
        return;
    }

    if (result != LLReadResult::Ok || info.width == 0 || info.height == 0)
    {
        return; // NoNewFrame/Contended/Throttled/BufferTooSmall -- nothing to display yet
    }

    // Which part of this frame changed since the last one copied (top-down, as the
    // producer reports it). The producer sends each frame's rect before publishing the
    // frame, so a rect not drained above can only have arrived since -- drain once more
    // before giving up and copying the whole frame.
    DirtyRect dirty{ 0, 0, info.width, info.height };
    bool partial = getFrameDirtyRect(info.frame_id, dirty);
    if (!partial && mLastFrameId != 0 && info.frame_id > mLastFrameId)
    {
        drainCommands();
        partial = getFrameDirtyRect(info.frame_id, dirty);
    }
    mLastFrameId = info.frame_id;
    mFrameDirtyRects.erase(mFrameDirtyRects.begin(), mFrameDirtyRects.upper_bound(info.frame_id));

    LLMutexLock lock(&mPixelMutex);
    if (info.width != mWidth || info.height != mHeight)
    {
        // Temporary diagnostic, see resize()'s/connectToProducer()'s matching log calls
        // -- what the producer actually published a frame at, vs. what was requested.
        // A mismatch here (producer publishing a different size than asked for) would
        // explain an on-screen zoom effect independent of the page-zoom value itself.
        LL_INFOS("EmbeddedZoom") << "tab=" << this << " frame published=" << info.width << "x" << info.height
            << " requested=" << mRequestedWidth << "x" << mRequestedHeight << LL_ENDL;
        delete[] mPixels;
        mWidth = info.width;
        mHeight = info.height;
        mPixels = new unsigned char[(size_t)mWidth * mHeight * mDepth];
        partial = false; // a new buffer has nothing in it to keep
    }

    if (partial)
    {
        dirty.mX0 = llmin(dirty.mX0, mWidth);
        dirty.mX1 = llmin(dirty.mX1, mWidth);
        dirty.mY0 = llmin(dirty.mY0, mHeight);
        dirty.mY1 = llmin(dirty.mY1, mHeight);
        if (dirty.mX1 <= dirty.mX0 || dirty.mY1 <= dirty.mY0)
        {
            return; // nothing changed
        }
    }
    else
    {
        dirty = DirtyRect{ 0, 0, mWidth, mHeight };
    }

    // CEF's OnPaint (and this whole shm pipeline) hands back top-down rows, but prim-face
    // rendering has no orientation compensation of its own anywhere (unlike LLMediaCtrl's
    // floater quad, which picks its UV winding based on the media source's self-reported
    // coordinate convention) -- it just trusts mPixels' row order to already match what
    // the CEF media plugin has always supplied for prim faces (bottom-up), so this flips
    // on the way in rather than leaving that to a UV fix that doesn't exist for prims.
    // Only the changed rows and columns are copied.
    const size_t row_bytes = (size_t)mWidth * mDepth;
    const size_t x_offset = (size_t)dirty.mX0 * mDepth;
    const size_t copy_bytes = (size_t)(dirty.mX1 - dirty.mX0) * mDepth;
    const unsigned char* src = mFrameBuf.get();
    for (unsigned int y = dirty.mY0; y < dirty.mY1; ++y)
    {
        memcpy(mPixels + (size_t)(mHeight - 1 - y) * row_bytes + x_offset, src + (size_t)y * row_bytes + x_offset, copy_bytes);
    }

    // What copyNewPixels() reports, in mPixels' own bottom-up rows, accumulated until it
    // is next called.
    const DirtyRect flipped{ dirty.mX0, mHeight - dirty.mY1, dirty.mX1, mHeight - dirty.mY0 };
    if (mHasNewFrame)
    {
        mNewFrameDirty.mX0 = llmin(mNewFrameDirty.mX0, flipped.mX0);
        mNewFrameDirty.mY0 = llmin(mNewFrameDirty.mY0, flipped.mY0);
        mNewFrameDirty.mX1 = llmax(mNewFrameDirty.mX1, flipped.mX1);
        mNewFrameDirty.mY1 = llmax(mNewFrameDirty.mY1, flipped.mY1);
    }
    else
    {
        mNewFrameDirty = flipped;
        mHasNewFrame = true;
    }
}

void LLEmbeddedBrowserTab::pumpAudio()
{
    if (mAudioSub && mAudioDeclined.load())
    {
        // Releasing the claim is what tells the producer to play this tab's audio itself.
        LL_INFOS("EmbeddedBrowser") << "Giving up audio capture on " << mAudioChannelName
            << " -- the producer plays this tab's audio itself" << LL_ENDL;
        mAudioSub.reset();
    }
    if (!mAudioSub)
    {
        mAudioClaimed.store(false);
        return;
    }

    // A command-only subscriber has to poll() itself -- read_latest() does it for mSub,
    // but nothing ever reads frames from this one.
    mAudioSub->poll();

    if (!mAudioSub->owns_command_channel())
    {
        // Not claimed yet (see connectToProducer()). poll() can't re-attempt a claim on an
        // instance that's already attached, so retry with a fresh open() on a short timer.
        const auto now = std::chrono::steady_clock::now();
        if (now >= mNextAudioClaimAttempt)
        {
            mAudioSub = LLSubscriber::open(mAudioChannelName);
            mNextAudioClaimAttempt = now + kAudioClaimRetryInterval;
        }
        if (!mAudioSub->owns_command_channel())
        {
            if (!mAudioClaimWarned && now >= mAudioClaimDeadline)
            {
                mAudioClaimWarned = true;
                LL_WARNS("EmbeddedBrowser") << "Audio capture granted on " << mAudioChannelName
                    << " but the channel still can't be claimed (connected="
                    << (mAudioSub->connected() ? "yes" : "no") << ") -- still retrying" << LL_ENDL;
            }
            mAudioClaimed.store(false);
            return;
        }
    }
    mAudioClaimed.store(true);

    if (!mAudioClaimLogged)
    {
        mAudioClaimLogged = true;
        LL_INFOS("EmbeddedBrowser") << "Audio capture granted on " << mAudioChannelName
            << (mAudioClaimWarned ? " (claimed after retrying)" : "")
            << " -- this tab's audio now plays through the Viewer" << LL_ENDL;
    }

    LLShmCommand cmd;
    while (mAudioSub->receive(cmd))
    {
        if (cmd.type == kAudioStreamStopped)
        {
            LLMutexLock lock(&mAudioSinkMutex);
            if (mAudioSink)
            {
                mAudioSink->onAudioStreamStopped();
            }
            continue;
        }
        if (cmd.type != kAudioPacket)
        {
            continue;
        }

        std::uint32_t seq = 0, sample_rate = 0;
        std::int64_t pts_us = 0;
        std::uint8_t channels = 0;
        std::uint16_t frames = 0;
        const std::uint8_t* samples = nullptr;
        if (!unpack_audio_packet(cmd.data.data(), cmd.data.size(), seq, pts_us, sample_rate, channels, frames, samples))
        {
            continue;
        }

        // The sample bytes sit at an arbitrary offset in cmd.data -- copy them out rather
        // than hand the sink a misaligned float pointer.
        mAudioScratch.resize((size_t)frames * channels);
        memcpy(mAudioScratch.data(), samples, mAudioScratch.size() * sizeof(float));

        LLMutexLock lock(&mAudioSinkMutex);
        if (mAudioSink)
        {
            mAudioSink->onAudioPacket(mAudioScratch.data(), frames, sample_rate, channels);
        }
    }
}

void LLEmbeddedBrowserTab::setAudioSink(std::shared_ptr<LLEmbeddedBrowserAudioSink> sink)
{
    std::shared_ptr<LLEmbeddedBrowserAudioSink> old_sink;
    {
        LLMutexLock lock(&mAudioSinkMutex);
        old_sink.swap(mAudioSink);
        mAudioSink = std::move(sink);
    }
    // old_sink released here, outside the lock -- by now pumpAudio() can't be inside it.
}

bool LLEmbeddedBrowserTab::isAudioClaimed() const
{
    // A decline counts at once, not only once the update thread has actually let go.
    return mAudioClaimed.load() && !mAudioDeclined.load();
}

void LLEmbeddedBrowserTab::declineAudioCapture()
{
    mAudioDeclined.store(true);
}

const unsigned char* LLEmbeddedBrowserTab::getPixels()
{
    LLMutexLock lock(&mPixelMutex);

    return mPixels;
}

bool LLEmbeddedBrowserTab::copyPixels(std::vector<unsigned char>& out_pixels, unsigned int& out_width, unsigned int& out_height)
{
    LLMutexLock lock(&mPixelMutex);

    out_width = mWidth;
    out_height = mHeight;
    out_pixels.assign(mPixels, mPixels + (size_t)mWidth * mHeight * mDepth);
    return true;
}

bool LLEmbeddedBrowserTab::copyNewPixels(std::vector<unsigned char>& out_pixels, unsigned int& out_width,
                                         unsigned int& out_height, unsigned int& out_dirty_x, unsigned int& out_dirty_y,
                                         unsigned int& out_dirty_width, unsigned int& out_dirty_height, bool force, bool out_pixels_current)
{
    LLMutexLock lock(&mPixelMutex);

    if (!mHasNewFrame && !force)
    {
        return false;
    }

    out_width = mWidth;
    out_height = mHeight;

    DirtyRect dirty{ 0, 0, mWidth, mHeight };
    if (mHasNewFrame && !force)
    {
        dirty.mX0 = llmin(mNewFrameDirty.mX0, mWidth);
        dirty.mY0 = llmin(mNewFrameDirty.mY0, mHeight);
        dirty.mX1 = llmin(mNewFrameDirty.mX1, mWidth);
        dirty.mY1 = llmin(mNewFrameDirty.mY1, mHeight);
    }

    const size_t row_bytes = (size_t)mWidth * mDepth;
    const size_t total_bytes = row_bytes * mHeight;
    if (out_pixels_current && !force && out_pixels.size() == total_bytes)
    {
        // out_pixels already holds this tab's pixels as of the last call, so only the part
        // that changed since then is copied, into its existing storage: no allocation, and
        // no copy of the parts of the page that didn't change.
        if (dirty.mX1 > dirty.mX0 && dirty.mY1 > dirty.mY0)
        {
            const size_t x_offset = (size_t)dirty.mX0 * mDepth;
            const size_t copy_bytes = (size_t)(dirty.mX1 - dirty.mX0) * mDepth;
            for (unsigned int y = dirty.mY0; y < dirty.mY1; ++y)
            {
                const size_t offset = (size_t)y * row_bytes + x_offset;
                memcpy(out_pixels.data() + offset, mPixels + offset, copy_bytes);
            }
        }
    }
    else
    {
        // assign() keeps out_pixels' storage when it is already big enough.
        out_pixels.assign(mPixels, mPixels + total_bytes);
    }

    out_dirty_x = dirty.mX0;
    out_dirty_y = dirty.mY0;
    out_dirty_width = (dirty.mX1 > dirty.mX0) ? dirty.mX1 - dirty.mX0 : 0;
    out_dirty_height = (dirty.mY1 > dirty.mY0) ? dirty.mY1 - dirty.mY0 : 0;
    mHasNewFrame = false;
    return true;
}

void LLEmbeddedBrowserTab::navigate(const std::string& url)
{
    LLMutexLock lock(&mPixelMutex);

    // A no-op re-navigate to the already-current URL is never useful on its own --
    // there's a dedicated Reload opcode/button for that -- and at least one caller
    // (LLFloaterWebContent::onEnterAddress(), confirmed via direct Viewer-log
    // tracing) fires its commit callback twice for a single Enter keypress,
    // sending the identical URL here twice back to back. Two near-simultaneous
    // Navigate() calls to the same URL race CEF's own NavigationController: the
    // second one can abort/restart the first's still-pending commit, delaying (or
    // occasionally dropping) the CanGoBack()-flipping-true update a tester expects
    // right after navigating. LLFloaterMarketplace::openMarketplace() already
    // guards against exactly this same-URL-recommit pattern at its own call site;
    // doing it here too covers every caller, not just that one.
    if (url == mCurrentUrl)
    {
        return;
    }

    mCurrentUrl = url;
    if (mSub)
    {
        mSub->send_text(kSetUrl, url);
    }
}

void LLEmbeddedBrowserTab::executeJavaScript(const std::string& code)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send_text(kExecuteJavaScript, code);
    }
}

void LLEmbeddedBrowserTab::resize(unsigned int width, unsigned int height)
{
    LLMutexLock lock(&mPixelMutex);

    if (width == mRequestedWidth && height == mRequestedHeight)
    {
        return;
    }
    mRequestedWidth = width;
    mRequestedHeight = height;

    // Temporary diagnostic for the QA-reported login-page giant-zoom bug, see the
    // matching log calls elsewhere in this file -- tagged "EmbeddedZoom" so it's easy to
    // grep out of secondlife.log. The zoom VALUE itself is already confirmed correct
    // (see setPageZoom()'s own log) -- this instead checks whether the requested buffer
    // size the producer is asked to render at ever disagrees with what it actually
    // publishes (see update()'s matching log call).
    LL_INFOS("EmbeddedZoom") << "tab=" << this << " resize requested=" << width << "x" << height << LL_ENDL;

    // Just a hint to the producer -- the local buffer is reconciled in update() once a
    // frame published at the new size actually arrives, same as llcefshm-example's own
    // consumer does, rather than resizing mPixels ahead of that round trip. If mSub isn't
    // connected yet, mRequestedWidth/mRequestedHeight above is what connectToProducer()
    // sends as its own initial resize once it does connect -- this call itself is a
    // no-op rather than lost, unlike relying on mWidth/mHeight (which don't advance until
    // a frame actually arrives at the new size).
    if (mSub)
    {
        std::uint8_t payload[8];
        pack_size(payload, width, height);
        mSub->send(kResize, payload, 8);
    }
}

void LLEmbeddedBrowserTab::setPageZoom(float zoom)
{
    LLMutexLock lock(&mPixelMutex);
    // Recorded unconditionally and replayed by connectToProducer(), like mVolume: the
    // caller sets the zoom once, usually right after create(), long before this tab is
    // connected. See mPageZoom.
    mPageZoom = zoom;
    // Temporary diagnostic, see connectToProducer()'s matching log call -- shows whether
    // this tab was already connected (mSub set) when each zoom value was set, or whether
    // it's relying on the connect-time replay instead.
    LL_INFOS("EmbeddedZoom") << "tab=" << this << " setPageZoom zoom=" << zoom
        << " connected=" << (mSub != nullptr) << LL_ENDL;
    if (mSub)
    {
        std::uint8_t payload[4];
        pack_f32(payload, zoom);
        mSub->send(kSetPageZoom, payload, 4);
    }
}

void LLEmbeddedBrowserTab::setRenderScale(float scale)
{
    LLMutexLock lock(&mPixelMutex);
    if (scale == mRenderScale)
    {
        return;
    }
    // Recorded unconditionally and replayed by connectToProducer(), same as mPageZoom.
    mRenderScale = scale;
    if (mSub)
    {
        std::uint8_t payload[4];
        pack_f32(payload, scale);
        mSub->send(kSetRenderScale, payload, 4);
    }
}

void LLEmbeddedBrowserTab::mouseMove(int x, int y)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[8];
        pack_i32x2(payload, x, y);
        mSub->send(kMouseMove, payload, 8);
    }
}

void LLEmbeddedBrowserTab::mouseButton(int x, int y, unsigned char button, bool is_down, unsigned char click_count)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        // action: 0 = up, 1 = down, matching cef_mouse_up()'s convention in cefshm_producer.cpp.
        std::uint8_t payload[11];
        const std::uint32_t n = pack_mouse_button(payload, x, y, button, is_down ? 1 : 0, click_count);
        mSub->send(kMouseButton, payload, n);
    }
}

void LLEmbeddedBrowserTab::scrollWheel(int x, int y, int deltaY)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[12];
        const std::uint32_t n = pack_scroll(payload, x, y, deltaY);
        mSub->send(kScrollWheel, payload, n);
    }
}

void LLEmbeddedBrowserTab::keyEvent(LLEmbeddedBrowserKeyEventType type, unsigned int modifiers,
                                    int windows_key_code, int native_key_code,
                                    unsigned int character, unsigned int unmodified_character,
                                    bool is_system_key)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[22];
        const std::uint32_t n = pack_key_event(payload, static_cast<KeyEventType>(type), modifiers,
                                                windows_key_code, native_key_code,
                                                character, unmodified_character, is_system_key);
        mSub->send(kKeyEvent, payload, n);
    }
}

void LLEmbeddedBrowserTab::setFocus(bool focus)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[1] = { focus ? std::uint8_t(1) : std::uint8_t(0) };
        mSub->send(kSetFocus, payload, 1);
    }
}

void LLEmbeddedBrowserTab::setMuted(bool muted)
{
    LLMutexLock lock(&mPixelMutex);
    // Recorded unconditionally, like mVolume, and for the same reason: callers only send
    // a mute when their own decision flips (see LLViewerMediaImpl::updateVolume()), so a
    // slot that comes back after a producer crash/relaunch would otherwise stay unmuted
    // until the next flip. See mMuted.
    mMuted = muted;
    if (mSub)
    {
        std::uint8_t payload[1] = { muted ? std::uint8_t(1) : std::uint8_t(0) };
        mSub->send(kSetMuted, payload, 1);
    }
}

void LLEmbeddedBrowserTab::setVolume(float volume)
{
    LLMutexLock lock(&mPixelMutex);
    // Recorded unconditionally, outside the mSub check below -- unlike mouseButton()/
    // scrollWheel()/setMuted(), a dropped input event has nothing useful to hit anyway,
    // but a dropped volume level is sticky state that would otherwise leave this tab
    // stuck at the producer's default forever. See mVolume.
    mVolume = llclamp(volume, 0.0f, 1.0f);
    if (mSub)
    {
        std::uint8_t payload[1];
        payload[0] = static_cast<std::uint8_t>(mVolume * 100.0f + 0.5f);
        mSub->send(kSetVolume, payload, 1);
    }
}

void LLEmbeddedBrowserTab::play()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[1] = { 0 };
        mSub->send(kSetPlaybackAction, payload, 1);
    }
}

void LLEmbeddedBrowserTab::pause()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[1] = { 1 };
        mSub->send(kSetPlaybackAction, payload, 1);
    }
}

void LLEmbeddedBrowserTab::stop()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[1] = { 2 };
        mSub->send(kSetPlaybackAction, payload, 1);
    }
}

bool LLEmbeddedBrowserTab::isPlaying() const
{
    LLMutexLock lock(&mPixelMutex);
    return mIsPlaying;
}

void LLEmbeddedBrowserTab::setRenderRate(unsigned int targetFps, unsigned int priorityTier, const std::string& url)
{
    LLMutexLock lock(&mPixelMutex);
    // Recorded and replayed by connectToProducer(), like mPageZoom -- the caller only
    // sends a rate when its tier changes, so one set while this tab was still connecting
    // (or before a producer relaunch) would otherwise never reach the producer.
    mRenderRateFps = targetFps;
    mRenderRateTier = priorityTier;
    mRenderRateUrl = url;
    if (mSub)
    {
        std::vector<std::uint8_t> payload(5 + url.size());
        const std::uint32_t n = pack_render_rate(payload.data(), std::uint32_t(targetFps),
                                                  std::uint8_t(priorityTier), url);
        mSub->send(kSetRenderRate, payload.data(), n);
    }
}

void LLEmbeddedBrowserTab::setHidden(bool hidden)
{
    LLMutexLock lock(&mPixelMutex);
    mHidden = hidden; // replayed by connectToProducer(), like mRenderRateFps
    if (mSub)
    {
        std::uint8_t payload[1] = { hidden ? std::uint8_t(1) : std::uint8_t(0) };
        mSub->send(kSetHidden, payload, 1);
    }
}

bool LLEmbeddedBrowserTab::getSlotIndex(unsigned int& out_index) const
{
    LLMutexLock lock(&mPixelMutex);
    if (mHasSlotIndex)
    {
        out_index = mSlotIndex;
    }
    return mHasSlotIndex;
}

void LLEmbeddedBrowserTab::cut()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send(kCut);
    }
}

void LLEmbeddedBrowserTab::copy()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send(kCopy);
    }
}

void LLEmbeddedBrowserTab::paste()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send(kPaste);
    }
}

void LLEmbeddedBrowserTab::selectAll()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send(kSelectAll);
    }
}

void LLEmbeddedBrowserTab::goBack()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send(kGoBack);
    }
}

void LLEmbeddedBrowserTab::goForward()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send(kGoForward);
    }
}

void LLEmbeddedBrowserTab::stopLoad()
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        mSub->send(kStopLoad);
    }
}

void LLEmbeddedBrowserTab::reload(bool ignoreCache)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::uint8_t payload[1] = { ignoreCache ? std::uint8_t(1) : std::uint8_t(0) };
        mSub->send(kReload, payload, 1);
    }
}

bool LLEmbeddedBrowserTab::canGoBack() const
{
    LLMutexLock lock(&mPixelMutex);
    return mCanGoBack;
}

bool LLEmbeddedBrowserTab::canGoForward() const
{
    LLMutexLock lock(&mPixelMutex);
    return mCanGoForward;
}

void LLEmbeddedBrowserTab::respondToFileDialog(long long dialogId, const std::vector<std::string>& filePaths)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::size_t size = 12;
        for (const auto& path : filePaths)
        {
            size += 4 + path.size();
        }
        std::vector<std::uint8_t> payload(size);
        const std::uint32_t n = pack_file_dialog_response(payload.data(), dialogId, filePaths);
        mSub->send(kFileDialogResponse, payload.data(), n);
    }
}

void LLEmbeddedBrowserTab::respondToAuthRequest(long long requestId, bool proceed, const std::string& username,
                                                const std::string& password)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::vector<std::uint8_t> payload(13 + username.size() + password.size());
        const std::uint32_t n = pack_auth_response(payload.data(), requestId, proceed, username, password);
        mSub->send(kAuthResponse, payload.data(), n);
    }
}

void LLEmbeddedBrowserTab::respondToQuery(long long queryId, bool success, const std::string& response, int errorCode)
{
    LLMutexLock lock(&mPixelMutex);
    if (mSub)
    {
        std::vector<std::uint8_t> payload(13 + response.size());
        const std::uint32_t n = pack_query_response(payload.data(), queryId, success,
                                                     std::int32_t(errorCode), response);
        mSub->send(kRespondToQuery, payload.data(), n);
    }
}

bool LLEmbeddedBrowserTab::popEvent(LLEmbeddedBrowserEvent& out_event)
{
    LLMutexLock lock(&mPixelMutex);
    if (mEvents.empty())
    {
        return false;
    }
    out_event = mEvents.front();
    mEvents.pop_front();
    return true;
}

unsigned int LLEmbeddedBrowserTab::getWidth() const
{
    LLMutexLock lock(&mPixelMutex);
    return mWidth;
}

unsigned int LLEmbeddedBrowserTab::getHeight() const
{
    LLMutexLock lock(&mPixelMutex);
    return mHeight;
}

namespace {
    // Claims the control channel for a single fire-and-forget broadcast, retrying for
    // up to timeout. Returns a connected, owning LLSubscriber, or nullptr if no
    // producer is reachable right now or the channel couldn't be claimed in time --
    // both are silently-fine outcomes for every caller below (a best-effort broadcast
    // to a producer that isn't running, or isn't running yet, has nothing to reach).
    // control_channel_name selects which producer (SLCefProducer/SLVlcProducer, since
    // the 2026-09-30 split) this claims -- see kControlChannelName/kVlcControlChannelName.
    std::unique_ptr<LLSubscriber> claimControlChannel(const std::string& control_channel_name,
                                                       std::chrono::milliseconds timeout)
    {
        const auto claim_deadline = std::chrono::steady_clock::now() + timeout;
        for (;;)
        {
            auto ctrl = LLSubscriber::open(control_channel_name);
            if (!ctrl->connected())
            {
                return nullptr;
            }
            if (ctrl->owns_command_channel())
            {
                return ctrl;
            }
            if (std::chrono::steady_clock::now() >= claim_deadline)
            {
                return nullptr;
            }
            std::this_thread::sleep_for(kControlClaimRetryInterval);
        }
    }

    // Asks a running producer to shut down gracefully (kShutdownProducer) rather than
    // being killed outright -- see that opcode's own comment in cefshm_protocol.h.
    // Does not itself wait for the producer to actually exit; the caller does that.
    void requestGracefulShutdown(const std::string& control_channel_name)
    {
        if (auto ctrl = claimControlChannel(control_channel_name, kControlBroadcastTimeout))
        {
            ctrl->send(kShutdownProducer);
        }
    }

    // See LLEmbeddedBrowser::setOpenIDCookie()'s own comment. CEF's control channel
    // only -- LibVLC has no cookie-store concept at all (SetCookie only ever existed on
    // llCefBrowserManager), so there's nothing to broadcast to SLVlcProducer.
    void broadcastOpenIDCookie(const std::string& url, const std::string& name, const std::string& value,
                               const std::string& domain, const std::string& path, bool httpOnly, bool secure,
                               bool alsoPrimContext)
    {
        auto ctrl = claimControlChannel(kControlChannelName, kControlBroadcastTimeout);
        if (!ctrl)
        {
            return;
        }

        std::vector<std::uint8_t> payload(url.size() + name.size() + value.size() + domain.size() +
                                           path.size() + 5 * 4 + 3);
        const std::uint32_t n = pack_openid_cookie(payload.data(), url, name, value, domain, path, httpOnly, secure,
                                                    alsoPrimContext);
        ctrl->send(kSetOpenIDCookie, payload.data(), n);
    }

    // See LLEmbeddedBrowser::clearBrowsingData()'s own comment. CEF's control channel
    // only, same reasoning as broadcastOpenIDCookie() above.
    void broadcastClearBrowsingData()
    {
        auto ctrl = claimControlChannel(kControlChannelName, kControlBroadcastTimeout);
        if (!ctrl)
        {
            return;
        }
        ctrl->send(kClearBrowsingData);
    }

    // See LLEmbeddedBrowser::deleteCookiesForUrl()'s own comment. CEF's control
    // channel only, same reasoning as broadcastOpenIDCookie() above.
    void broadcastDeleteCookiesForUrl(const std::string& url, bool alsoPrimContext)
    {
        auto ctrl = claimControlChannel(kControlChannelName, kControlBroadcastTimeout);
        if (!ctrl)
        {
            // TEMPORARY diagnostic -- remove once the cross-account cookie-bleed fix
            // is confirmed working live.
            LL_WARNS() << "broadcastDeleteCookiesForUrl(" << url << "): couldn't claim control channel" << LL_ENDL;
            return;
        }
        std::vector<std::uint8_t> payload(url.size() + 4 + 1);
        const std::uint32_t n = pack_delete_cookies_for_url(payload.data(), url, alsoPrimContext);
        ctrl->send(kDeleteCookiesForUrl, payload.data(), n);
    }
}

LLEmbeddedBrowser::LLEmbeddedBrowser()
{
    //std::cout << "LLEmbeddedBrowser created" << std::endl;
}

LLEmbeddedBrowser::~LLEmbeddedBrowser()
{
    //std::cout << "LLEmbeddedBrowser destroyed" << std::endl;
    mAliveCanary = kDeadCanary;
    mTrailingCanary = kDeadCanary;
}

void LLEmbeddedBrowser::init(const std::string& user_agent_tag)
{
    //std::cout << "Initializing LLEmbeddedBrowser" << std::endl;

    mUserAgentTagCached = user_agent_tag;

    // Cached here, on the main thread, before anything else -- see
    // mUseEmbeddedBrowserCached's own comment for why maybeRelaunchProducer() and
    // launchProducer() read these cached copies instead of calling gSavedSettings
    // directly.
    mUseEmbeddedBrowserCached    = gSavedSettings.getBOOL("UseEmbeddedBrowser");
    mProducerConsoleCached       = gSavedSettings.getBOOL("EmbeddedBrowserProducerConsole");
    mDebuggingCached             = gSavedSettings.getBOOL("EmbeddedBrowserDebugging");
    mRemoteDebuggingPortCached   = gSavedSettings.getU32("EmbeddedBrowserRemoteDebuggingPort");
    mJavascriptEnabledCached     = gSavedSettings.getBOOL("BrowserJavascriptEnabled");
    mCookiesEnabledCached        = gSavedSettings.getBOOL("CookiesEnabled");
    mProxyEnabledCached          = gSavedSettings.getBOOL("BrowserProxyEnabled");
    mProxyAddressCached          = gSavedSettings.getString("BrowserProxyAddress");
    mProxyPortCached             = gSavedSettings.getS32("BrowserProxyPort");
    mExtraSwitchesCached         = gSavedSettings.getString("EmbeddedBrowserExtraSwitches");

    if (!mUseEmbeddedBrowserCached)
    {
        return; // nothing to launch -- the legacy plugin path handles all media instead
    }

    LLMutexLock lock(&mProducerMutex);
    // Both launched eagerly here, matching the pre-2026-09-30-split behavior exactly for
    // each individual producer -- lazily launching SLVlcProducer only once a LibVlc-
    // backed tab is actually created would be a separate, behavior-changing decision
    // deserving its own review, not bundled into this split. launchProducer() already
    // logged the specific reason (missing exe, LLProcess::create() failure, etc.) on
    // failure -- these are the loud, session-level consequences: every embedded-browser
    // media instance of that backend created from here on will silently fail to connect
    // to a producer that was never launched, with no further warning, unless this is
    // visible in the log.
    if (!launchProducer(LLEmbeddedBrowserBackend::Cef))
    {
        LL_WARNS() << "SLCefProducer failed to launch -- CEF-backed embedded-browser "
                      "media will not work this session (see the warning above for why)" << LL_ENDL;
    }
    else
    {
        requestProducerVersion(LLEmbeddedBrowserBackend::Cef);
    }
    if (!launchProducer(LLEmbeddedBrowserBackend::LibVlc))
    {
        LL_WARNS() << "SLVlcProducer failed to launch -- LibVLC-backed embedded-browser "
                      "media (RTSP/RTMP, etc.) will not work this session (see the "
                      "warning above for why)" << LL_ENDL;
    }
    else
    {
        requestProducerVersion(LLEmbeddedBrowserBackend::LibVlc);
    }
}

void LLEmbeddedBrowser::reset()
{
    // Stop every tab's update thread BEFORE touching the producer process at
    // all -- each one's background thread calls mSub->read_latest() against
    // the producer's own shared-memory segment, and killing/shutting down
    // the producer first (as this used to do) leaves that segment being torn
    // down (gracefully, by the producer's own exit sequence, or abruptly on
    // the hard-kill fallback below) while those threads may still be mid-read
    // for the entire grace-period wait. A real race, not just a theoretical
    // one: the vector-based read_latest() resizes its buffer to whatever the
    // *remote* (producer-reported) max payload size currently reads as, so a
    // segment that becomes invalid mid-read can hand back a garbage size --
    // manifesting later as a corrupted-looking std::vector<uint8_t>, in a
    // completely unrelated object next to it on the heap by the time anything
    // actually inspects it (e.g. at final LLSingletonBase::deleteAll() time).
    //
    // Same deadlock hazard as destroy() above (see its own comment): extract
    // every tab under the lock, then let their actual destruction -- each
    // one's blocking mUpdateThread->shutdown() join -- happen after
    // releasing mTabsMutex, so each tab's own background thread can still
    // reach findTab() to notice it should quit. Holding the lock across
    // clear() here would deadlock on exit the same way destroy() used to on
    // an individual floater close, just for every still-open tab at once.
    std::map<unsigned int, std::shared_ptr<LLEmbeddedBrowserTab>> tabs;
    {
        LLMutexLock lock(&mTabsMutex);
        tabs.swap(mTabs);
    }

    // Same reasoning as destroy()'s own call to this: stop every update thread
    // explicitly, here, before any of these shared_ptr copies can go out of
    // scope below -- a concurrent findTab() on one of these tabs' own update
    // threads could otherwise end up holding the last reference to it, running
    // that tab's destructor (and its own shutdown() call) on its own thread.
    for (auto& [id, tab] : tabs)
    {
        if (tab) tab->stopUpdateThread();
    }
    // tabs' destructors run here, unlocked -- safe now regardless of which
    // thread ends up holding each one's last reference. Every consumer-side
    // reader of the producer's shared memory is now guaranteed stopped, so
    // it's safe to tear the producer down.

    LLMutexLock lock(&mProducerMutex);
    auto& cef_producer = mProducers[static_cast<std::size_t>(LLEmbeddedBrowserBackend::Cef)];
    auto& vlc_producer = mProducers[static_cast<std::size_t>(LLEmbeddedBrowserBackend::LibVlc)];

    // Join first, before anything else below -- these threads call back into this
    // object's own setCefBrowserVersion()/setVlcProducerVersion(), so they must not
    // still be running once this method returns (see requestProducerVersion()'s own
    // comment). In the overwhelmingly common case this session has been running for
    // more than a few seconds, so both already finished (one way or the other) long
    // ago and this returns immediately; only a near-instant quit right after launch
    // can actually block here, bounded by that function's own claim/reply timeouts.
    if (cef_producer.versionRequestThread.joinable()) cef_producer.versionRequestThread.join();
    if (vlc_producer.versionRequestThread.joinable()) vlc_producer.versionRequestThread.join();

    // Ask both nicely first, before waiting on either: LLProcess::kill() is a hard
    // TerminateProcess() on Windows (see its own implementation -- apr_proc_kill() with
    // sig = -1), which gives a producer's on-disk cookie/history/etc. stores no chance
    // to flush whatever they haven't yet committed. Since the 2026-09-30
    // SLCefProducer/SLVlcProducer split these are two fully independent OS processes
    // with no ordering constraint between them, so both requests go out immediately and
    // share one wait below, rather than paying each one's grace period serially --
    // which would double total shutdown latency for no benefit. The hard kill below
    // still runs unconditionally as a safety net for each (a hung/unresponsive
    // producer, or one that never got the request at all, must not block Viewer
    // shutdown).
    if (LLProcess::isRunning(cef_producer.process))
    {
        requestGracefulShutdown(kControlChannelName);
    }
    if (LLProcess::isRunning(vlc_producer.process))
    {
        requestGracefulShutdown(kVlcControlChannelName);
    }

    const auto deadline = std::chrono::steady_clock::now() + kShutdownGracePeriod;
    while ((LLProcess::isRunning(cef_producer.process) || LLProcess::isRunning(vlc_producer.process)) &&
           std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(kShutdownPollInterval);
    }

    LLProcess::kill(cef_producer.process); // null-safe -- also a no-op if it already exited above
    cef_producer.process.reset();
    LLProcess::kill(vlc_producer.process);
    vlc_producer.process.reset();
}

bool LLEmbeddedBrowser::launchProducer(LLEmbeddedBrowserBackend backend)
{
    const bool is_cef = (backend == LLEmbeddedBrowserBackend::Cef);
    const char* producer_name = is_cef ? "SLCefProducer" : "SLVlcProducer";
    // Derived from exe_path itself, not a second independent call to whatever
    // getSLCefProducerLauncher()/getSLVlcProducerLauncher() builds its path from -- that
    // stayed in sync with getLLPluginDir() by convention only, and drifted out of sync
    // (still pointing at llplugin/ instead of the producer's own directory) the moment
    // viewer_manifest.py moved where these exes actually get deployed.
    const std::string exe_path = is_cef ? gDirUtilp->getSLCefProducerLauncher()
                                         : gDirUtilp->getSLVlcProducerLauncher();
    if (exe_path.empty())
    {
        LL_WARNS() << producer_name << " is not available on this platform" << LL_ENDL;
        return false;
    }

    LLProcess::Params params;
    params.executable = exe_path;
    params.cwd        = gDirUtilp->getDirName(exe_path);
    if (mProducerConsoleCached)
    {
        params.args.add("--console");
    }
    if (is_cef && mDebuggingCached)
    {
        // No in-process DevTools popup (CefBrowserHost::ShowDevTools) -- that opens a
        // real, GPU-composited native window, which reliably crashed/hung the renderer
        // on at least one real machine tested (see git history for the investigation).
        // Chrome's remote-debugging protocol serves the same DevTools UI over HTTP
        // instead, with no native window in this process at all -- open
        // http://localhost:<port> (see the producer's own log line) in any desktop
        // browser. 0 (the setting's own default) means disabled, matching CEF's own
        // remote_debugging_port convention. CEF-only -- SLVlcProducer has no DevTools
        // (or any other remote-debugging) concept at all.
        const unsigned int remote_debugging_port = mRemoteDebuggingPortCached;
        if (remote_debugging_port > 0)
        {
            params.args.add("--remote-debugging-port=" + std::to_string(remote_debugging_port));
        }
    }
    if (is_cef)
    {
        // SLCefProducer.exe is a standalone process with no gDirUtilp of its own, so it
        // can't compute the per-user cache location itself -- pass it explicitly, under
        // the same parent directory the legacy CEF plugin uses for its own cache
        // (gDirUtilp->getCacheDir(false), see LLViewerMediaImpl::newSourceFromMediaType()'s
        // "cef_cache" -- see media_plugin_cef.cpp's set_user_data_path handler), rather
        // than under the application/install folder.
        //
        // Deliberately a SIBLING of "cef_cache", not nested inside it: unlike the legacy
        // plugin's own per-process-id throwaway caches, this producer's profile is a single
        // persistent one for the whole Viewer session/across sessions (cookies, local
        // storage, login state, not just disposable cache), and LLAppViewer::
        // purgeCefStaleCaches() unconditionally wipes "cef_cache" and everything under it
        // on every single startup -- nesting our persistent profile inside it would get it
        // deleted every time the Viewer launches. CEF-only -- SLVlcProducer has no
        // browser-context cache/cookie-store concept at all, so there's nothing for it to
        // be told where to put.
        //
        // Further scoped to a per-SL-account subfolder (mCefAccountSubfolderCached,
        // empty/unset until restartCefProducerForAccount() runs at login) once an
        // account name is known -- otherwise a prior resident's own real cookies (not
        // just secondlife.com's -- any site visited through prim/UI media) stay valid
        // and visible to whichever different SL account next logs in on the same
        // machine. The producer nests "Default"/"Prim" under whatever path this is
        // (see llcefproducer.cpp's run_producer()), so this one subfolder covers both
        // the UI and prim cookie contexts together.
        std::string cache_dir = gDirUtilp->add(gDirUtilp->getCacheDir(false), "cef_profile");
        if (!mCefAccountSubfolderCached.empty())
        {
            cache_dir = gDirUtilp->add(cache_dir, mCefAccountSubfolderCached);
        }
        params.args.add("--cache-dir=" + cache_dir);

        // Passed through verbatim to be spliced into the producer's own user agent
        // string (see run_producer()'s own comment) -- matches the legacy CEF
        // plugin's user agent shape for backward compatibility with web properties
        // that parse it. A CefSettings-level, process-wide value fixed at
        // CefInitialize() time, same launch-time-only shape as the other args here
        // -- see mUserAgentTagCached's own comment for why there's no live-update
        // path for this one either.
        if (!mUserAgentTagCached.empty())
        {
            params.args.add("--user-agent-tag=" + mUserAgentTagCached);
        }

        // Mirrors the legacy CEF plugin's own BrowserJavascriptEnabled handling
        // (see LLViewerMediaImpl::createMediaSource()'s now-dead legacy branch) --
        // this is a CefBrowserSettings-level, process-wide toggle applied once at
        // producer launch (see llCefBrowserLibInitOptions.h's own comment on why),
        // so changing the preference takes effect on the next producer
        // launch/relaunch rather than live, same as --cache-dir above.
        if (!mJavascriptEnabledCached)
        {
            params.args.add("--disable-javascript");
        }

        // CookiesEnabled: same process-wide, launch-time-only shape as the JS
        // toggle above -- maps onto CefSettings.cookieable_schemes_exclude_defaults
        // with an empty cookieable_schemes_list, which means no scheme is
        // cookieable at all (see llCefBrowserLibInitOptions.h's own comment on
        // these two fields).
        if (!mCookiesEnabledCached)
        {
            params.args.add("--disable-cookies");
        }

        // Mirrors the legacy CEF plugin's own BrowserProxyEnabled/Address/Port
        // handling (see LLViewerMediaImpl::createMediaSource()'s now-dead legacy
        // branch, and LLViewerMedia::setProxyConfig() -- both still legacy-
        // plugin-only). Same process-wide, launch-time-only shape as the JS/
        // Cookies toggles above. Only passed when explicitly enabled with a
        // real address -- when not enabled, the producer defaults to the OS/
        // system proxy configuration (see llcefproducer.cpp's own comment on
        // why that needs its own explicit fix too, not just this flag).
        if (mProxyEnabledCached)
        {
            const std::string& proxy_address = mProxyAddressCached;
            if (!proxy_address.empty())
            {
                params.args.add("--proxy-server=" + proxy_address + ":" +
                                 std::to_string(mProxyPortCached));
            }
        }

        // EmbeddedBrowserExtraSwitches -- extra Chromium switches for testing browser
        // process options, one --chromium-switch=name[=value] each. Launch-time only, like
        // the toggles above.
        for (const std::string& chromium_switch : splitExtraSwitches(mExtraSwitchesCached))
        {
            params.args.add("--chromium-switch=" + chromium_switch);
        }
    }

    // stdin stays inherited/unused; stdout+stderr are piped back so
    // LLFloaterMediaMonitor can show live producer diagnostics in-app on all 3
    // platforms (see drainProducerLogPipe() below). This is independent of
    // EmbeddedBrowserProducerConsole/--console above, which only attaches a Windows-
    // only AllocConsole() window -- the producer already writes every log line to
    // plain stdout unconditionally (see log_line() in llcefproducer.cpp/
    // llvlcproducer.cpp), this just captures it instead of letting it vanish.
    params.files.add(LLProcess::FileParam());
    params.files.add(LLProcess::FileParam("pipe"));
    params.files.add(LLProcess::FileParam("pipe"));

    LLProcessPtr proc = LLProcess::create(params);
    if (!proc)
    {
        LL_WARNS() << "Failed to launch " << producer_name << " (" << exe_path << ")" << LL_ENDL;
        return false;
    }

    LL_INFOS() << "Launched " << producer_name << ", pid " << proc->getProcessID() << LL_ENDL;

    auto& handle = mProducers[static_cast<std::size_t>(backend)];
    handle.process = proc;
    handle.logLines.push_back("[launched, pid " + std::to_string(proc->getProcessID()) + "]");

    // Captures proc by value so each listener's own lifetime (and the pipe it reads)
    // matches the specific LLProcess it was registered against. A later relaunch
    // reassigns handle.stdoutListener/stderrListener below, which disconnects these
    // (via LLTempBoundListener's destructor) before the new listeners are wired up.
    handle.stdoutListener = proc->getReadPipe(LLProcess::STDOUT).getPump().listen(
        producer_name,
        [this, backend, proc](const LLSD&)
        {
            drainProducerLogPipe(backend, proc, static_cast<int>(LLProcess::STDOUT), "");
            return false;
        });
    handle.stderrListener = proc->getReadPipe(LLProcess::STDERR).getPump().listen(
        producer_name,
        [this, backend, proc](const LLSD&)
        {
            drainProducerLogPipe(backend, proc, static_cast<int>(LLProcess::STDERR), "[stderr] ");
            return false;
        });

    return true;
}

void LLEmbeddedBrowser::requestProducerVersion(LLEmbeddedBrowserBackend backend)
{
    const bool is_vlc = (backend == LLEmbeddedBrowserBackend::LibVlc);
    const std::string control_channel_name = is_vlc ? kVlcControlChannelName : kControlChannelName;
    auto& handle = mProducers[static_cast<std::size_t>(backend)];

    // Every caller (init(), and now restartCefProducerForAccount()) holds
    // mProducerMutex and calls this right after that backend's own launchProducer()
    // succeeds, and must have already joined any previous versionRequestThread for
    // this handle first -- move-assigning a new std::thread over one that's still
    // joinable calls std::terminate(). init()'s handle starts default-constructed
    // (never joinable), so it has nothing to join; restartCefProducerForAccount()
    // does its own join before reaching here, since it's reusing a handle that may
    // already have one assigned from an earlier launch.
    handle.versionRequestThread = std::thread([this, is_vlc, control_channel_name]()
    {
        const char* producer_name = is_vlc ? "SLVlcProducer" : "SLCefProducer";

        // Deliberately NOT claimControlChannel() -- that helper returns failure
        // immediately (no retry at all) the moment LLSubscriber::open() reports
        // !connected(), which is the right behavior for its other callers (a
        // shutdown/cookie/clear-browsing-data broadcast, all fired well after a
        // producer is already known to be running -- "not connected" there genuinely
        // means "no producer at all," not "wait for it"). This call happens the
        // instant launchProducer() returns, i.e. before the just-spawned child
        // process has had any chance to start, let alone create its control-channel
        // publisher -- claimControlChannel() would bail out on the very first
        // check, making any timeout passed to it meaningless (confirmed live: the
        // launch and the old "never claimed within 20s" warning shared the same
        // timestamp to the second). This loop retries across BOTH failure shapes --
        // not yet connected, and connected but owned by someone else -- same as
        // LLEmbeddedBrowserTab::connectToProducer()'s own claim loop, just without
        // that method's "no producer at all" early-out, since here that outcome is
        // expected and transient, not a signal to give up.
        std::unique_ptr<LLSubscriber> ctrl;
        const auto claim_deadline = std::chrono::steady_clock::now() + kVersionProbeClaimTimeout;
        for (;;)
        {
            ctrl = LLSubscriber::open(control_channel_name);
            if (ctrl->connected() && ctrl->owns_command_channel()) break;
            if (std::chrono::steady_clock::now() >= claim_deadline)
            {
                ctrl.reset();
                break;
            }
            ctrl.reset(); // close before retrying -- same as claimControlChannel()'s own loop
            std::this_thread::sleep_for(kControlClaimRetryInterval);
        }
        if (!ctrl)
        {
            LL_WARNS() << producer_name << ": requestProducerVersion() never claimed the "
                          "control channel within " << kVersionProbeClaimTimeout.count() <<
                          "s -- Help > About's version field will stay empty until a real "
                          "tab connects" << LL_ENDL;
            return;
        }

        std::uint64_t req_id = 0;
        if (!ctrl->send(kRequestVersion, nullptr, 0, 0, &req_id))
        {
            LL_WARNS() << producer_name << ": requestProducerVersion() claimed the control "
                          "channel but failed to send kRequestVersion" << LL_ENDL;
            return;
        }

        LLShmCommand reply;
        const auto reply_deadline = std::chrono::steady_clock::now() + kSlotRequestTimeout;
        while (std::chrono::steady_clock::now() < reply_deadline)
        {
            if (ctrl->receive(reply) && reply.reply_to == req_id)
            {
                if (reply.type == kVersionInfo)
                {
                    LL_INFOS() << producer_name << ": requestProducerVersion() got \"" <<
                                  reply.text() << "\"" << LL_ENDL;
                    if (is_vlc)
                    {
                        setVlcProducerVersion(std::string(reply.text()));
                    }
                    else
                    {
                        setCefBrowserVersion(std::string(reply.text()));
                    }
                }
                return;
            }
            std::this_thread::sleep_for(kSlotReplyPollInterval);
        }
        LL_WARNS() << producer_name << ": requestProducerVersion() claimed the control "
                      "channel but got no kVersionInfo reply within " << kSlotRequestTimeout.count() <<
                      "s" << LL_ENDL;
    });
}

void LLEmbeddedBrowser::drainProducerLogPipe(LLEmbeddedBrowserBackend backend, const std::shared_ptr<LLProcess>& proc,
                                              int slot, const char* line_prefix)
{
    LLProcess::ReadPipe& pipe = proc->getReadPipe(static_cast<LLProcess::FILESLOT>(slot));

    LLMutexLock lock(&mProducerMutex);
    auto& lines = mProducers[static_cast<std::size_t>(backend)].logLines;
    while (pipe.contains('\n'))
    {
        std::string line = pipe.getline();

        // stderr only, not stdout -- a producer's stdout is routine/verbose (CEF's own
        // INFO-level chatter, slot/frame bookkeeping), but anything on stderr is worth
        // having in the real Viewer log, not just LLFloaterMediaMonitor's own panel
        // (mProducers[...].logLines above), which is easy to not have open at the one
        // moment it would have mattered -- confirmed live (macOS, 2026-11-06): a
        // producer that dies seconds after a relaunch, immediately after being spawned,
        // left absolutely no trace of why in SecondLife.log, only (if the floater had
        // happened to be open) here.
        if (slot == static_cast<int>(LLProcess::STDERR))
        {
            const char* producer_name = (backend == LLEmbeddedBrowserBackend::LibVlc) ? "SLVlcProducer" : "SLCefProducer";
            LL_WARNS() << producer_name << ": " << line << LL_ENDL;
        }

        lines.push_back(line_prefix + line);
    }
    while (lines.size() > kMaxLogLines)
    {
        lines.pop_front();
    }
}

std::vector<std::string> LLEmbeddedBrowser::getProducerLogLines(LLEmbeddedBrowserBackend backend) const
{
    LLMutexLock lock(&mProducerMutex);
    const auto& lines = mProducers[static_cast<std::size_t>(backend)].logLines;
    return std::vector<std::string>(lines.begin(), lines.end());
}

void LLEmbeddedBrowser::maybeRelaunchProducer(LLEmbeddedBrowserBackend backend)
{
    // mUseEmbeddedBrowserCached, not gSavedSettings.getBOOL() -- see that member's own
    // comment. This runs on each tab's own background update thread, and LLControlGroup
    // isn't safe to read concurrently with the main thread.
    if (!mUseEmbeddedBrowserCached)
    {
        return;
    }

    if (LLApp::isExiting())
    {
        // reset() (called from LLAppViewer::cleanup()) kills both producers and
        // only *afterwards* stops every tab's update thread -- see its own
        // comment. A tab thread that's still alive in that window can notice
        // its own producer is gone and land here, right as the Viewer is on its
        // way out. Relaunching a brand new producer process at that point
        // just races reset()'s own teardown: this is exactly what produced a
        // second, orphaned-looking producer process observed right as the
        // Viewer exits.
        return;
    }

    LLMutexLock lock(&mProducerMutex);
    auto& p = mProducers[static_cast<std::size_t>(backend)];

    if (p.process && LLProcess::isRunning(p.process))
    {
        return; // still alive -- this was a transient shm hiccup, not a real crash
    }

    if (p.relaunchAttempts >= kMaxRelaunchAttempts)
    {
        return; // gave up already this episode -- see the constant's own comment
    }

    const auto now = std::chrono::steady_clock::now();
    if (p.relaunchAttempts > 0 && now - p.lastRelaunchAttempt < kRelaunchBackoff)
    {
        return; // debounce: another tab's thread likely just tried this
    }

    p.lastRelaunchAttempt = now;
    ++p.relaunchAttempts;

    const char* producer_name = (backend == LLEmbeddedBrowserBackend::Cef) ? "SLCefProducer" : "SLVlcProducer";
    LL_WARNS() << producer_name << " is not running (relaunch attempt " << p.relaunchAttempts
               << "/" << kMaxRelaunchAttempts << ")" << LL_ENDL;
    launchProducer(backend);
}

void LLEmbeddedBrowser::resetRelaunchAttempts(LLEmbeddedBrowserBackend backend)
{
    LLMutexLock lock(&mProducerMutex);
    mProducers[static_cast<std::size_t>(backend)].relaunchAttempts = 0;
}

void LLEmbeddedBrowser::restartCefProducerForAccount(const std::string& account_name)
{
    if (account_name.empty() || account_name == mCefAccountSubfolderCached)
    {
        return; // no account name yet, or the CEF producer is already running under it
    }
    mCefAccountSubfolderCached = account_name;

    if (!mUseEmbeddedBrowserCached)
    {
        return; // nothing running to restart -- the next (and, in that configuration,
                // only) launchProducer() call would pick this up anyway, but
                // UseEmbeddedBrowser being off means that call never happens
    }

    {
        LLMutexLock lock(&mProducerMutex);
        auto& p = mProducers[static_cast<std::size_t>(LLEmbeddedBrowserBackend::Cef)];
        // Must join before launchProducer()/requestProducerVersion() below reuse this
        // handle -- requestProducerVersion() unconditionally assigns a new std::thread
        // into versionRequestThread, and move-assigning over one that's still joinable
        // calls std::terminate() (confirmed live the first time this restart mechanism
        // shipped). Same join reset() already does before its own teardown, for the
        // same reason.
        if (p.versionRequestThread.joinable())
        {
            p.versionRequestThread.join();
        }

        // Graceful-shutdown-then-poll-then-hard-kill, same sequence and same
        // constants as reset()'s own teardown just above in this file -- an
        // immediate LLProcess::kill() followed straight by launchProducer(), with no
        // wait at all, raced the old process's own control-channel SHM segment
        // teardown: the new producer's "llcefshm_control" publisher creation found
        // the old one still registered ("a publisher already owns this name"), which
        // crashed the new producer outright (exit code -1073740791) -- confirmed live
        // via SecondLife.log the first time this restart mechanism shipped. A hard
        // kill alone also denies the old producer any chance to flush its own
        // (admittedly throwaway, pre-restart) cookie/history store.
        if (LLProcess::isRunning(p.process))
        {
            requestGracefulShutdown(kControlChannelName);
        }
        const auto deadline = std::chrono::steady_clock::now() + kShutdownGracePeriod;
        while (LLProcess::isRunning(p.process) && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for(kShutdownPollInterval);
        }
        LLProcess::kill(p.process); // null-safe -- also a no-op if it already exited above
        p.process.reset();
        p.relaunchAttempts = 0; // fresh budget -- this is a deliberate restart, not a crash
        if (!launchProducer(LLEmbeddedBrowserBackend::Cef))
        {
            return; // nothing launched -- nothing to wait for below
        }
        requestProducerVersion(LLEmbeddedBrowserBackend::Cef);
    }

    // Block (bounded) here for the just-relaunched producer's control channel to
    // become reachable, released again immediately -- a pure readiness probe, not
    // held for any other purpose. Called from STATE_LOGIN_CLEANUP, right as the
    // login progress screen appears, so the wait is not noticeable the way it would
    // be mid-session.
    //
    // Without this: login's own OpenID-cookie delivery (LLViewerMedia::openIDSetup(),
    // fired from process_login_success_response() moments later once the login HTTP
    // round trip completes) can race a producer that's still mid-startup --
    // broadcastOpenIDCookie() uses a short 500ms claim timeout, sized for "a producer
    // that's already known to be running" (true for every other caller, but no
    // longer true for the producer this restart just launched), and silently drops
    // the cookie with no retry if the control channel isn't claimable yet. Confirmed
    // live as "visited a fresh prim, not logged in" the first time this restart
    // mechanism shipped. claimControlChannel()'s own retry loop already tolerates a
    // producer that's still starting up -- reusing its longer
    // kVersionProbeClaimTimeout window here (the same one requestProducerVersion()
    // relies on, just above) fixes the race at its source instead of touching
    // broadcastOpenIDCookie() itself, which stays unchanged for its other callers
    // (kShutdownProducer, kClearBrowsingData).
    claimControlChannel(kControlChannelName, kVersionProbeClaimTimeout);
}

std::shared_ptr<LLEmbeddedBrowserTab> LLEmbeddedBrowser::findTab(unsigned int id)
{
    if (mAliveCanary != kAliveCanary || mTrailingCanary != kAliveCanary)
    {
        LL_ERRS("EmbeddedBrowser") << "LLEmbeddedBrowser::findTab(" << id << ") called on a singleton whose "
            "memory doesn't match what its own constructor left it as (leading canary = 0x"
            << std::hex << mAliveCanary << (mAliveCanary == kDeadCanary ? " [destructed]" : "")
            << ", trailing canary = 0x" << mTrailingCanary << (mTrailingCanary == kDeadCanary ? " [destructed]" : "")
            << ", expected 0x" << kAliveCanary << " for both" << std::dec
            << ") -- this points at heap corruption or a stale/dangling pointer, not a logic bug in this "
            "function itself." << LL_ENDL;
    }

    LLMutexLock lock(&mTabsMutex);
    auto it = mTabs.find(id);
    return (it != mTabs.end()) ? it->second : nullptr;
}

unsigned int LLEmbeddedBrowser::create(const std::string& url, unsigned int width, unsigned int height, bool isUI,
                                       LLEmbeddedBrowserBackend backend, bool audioCapture,
                                       std::shared_ptr<LLEmbeddedBrowserAudioSink> audioSink)
{
    width = llmin(width, mMaxWidth);
    height = llmin(height, mMaxHeight);

    LLMutexLock lock(&mTabsMutex);
    unsigned int id = mNextTabId++;
    mTabs[id] = std::make_shared<LLEmbeddedBrowserTab>(this, id, url, width, height, isUI, backend, mMaxWidth, mMaxHeight,
                                                       audioCapture, std::move(audioSink));
    return id;
}

void LLEmbeddedBrowser::setOpenIDCookie(const std::string& url, const std::string& name, const std::string& value,
                                        const std::string& domain, const std::string& path, bool httpOnly, bool secure,
                                        bool alsoPrimContext)
{
    broadcastOpenIDCookie(url, name, value, domain, path, httpOnly, secure, alsoPrimContext);
}

void LLEmbeddedBrowser::clearBrowsingData()
{
    broadcastClearBrowsingData();
}

void LLEmbeddedBrowser::deleteCookiesForUrl(const std::string& url, bool alsoPrimContext)
{
    broadcastDeleteCookiesForUrl(url, alsoPrimContext);
}

void LLEmbeddedBrowser::setMaxDimensions(unsigned int max_width, unsigned int max_height)
{
    mMaxWidth = max_width;
    mMaxHeight = max_height;
}

/*static*/
std::string LLEmbeddedBrowser::getShmFrameVersion()
{
    return std::to_string(LLSHMFRAME_VERSION_MAJOR) + "." +
           std::to_string(LLSHMFRAME_VERSION_MINOR) + " (" + LLSHMFRAME_VERSION_GITHASH + ")";
}

std::string LLEmbeddedBrowser::getCefBrowserVersion() const
{
    std::lock_guard<std::mutex> lock(mCefVersionMutex);
    return mCefBrowserVersion;
}

void LLEmbeddedBrowser::setCefBrowserVersion(const std::string& version)
{
    std::lock_guard<std::mutex> lock(mCefVersionMutex);
    mCefBrowserVersion = version;
}

std::string LLEmbeddedBrowser::getVlcProducerVersion() const
{
    std::lock_guard<std::mutex> lock(mVlcVersionMutex);
    return mVlcProducerVersion;
}

void LLEmbeddedBrowser::setVlcProducerVersion(const std::string& version)
{
    std::lock_guard<std::mutex> lock(mVlcVersionMutex);
    mVlcProducerVersion = version;
}

void LLEmbeddedBrowser::destroy(unsigned int id)
{
    // Extract the tab and erase it from the map under the lock, but let its
    // actual destruction happen after releasing mTabsMutex. ~LLEmbeddedBrowserTab()
    // blocks on mUpdateThread->shutdown(), which waits for that tab's own
    // background thread to notice isQuitting() -- but that thread can only get
    // there via LLEmbeddedBrowser::update(id), which itself needs mTabsMutex
    // (through findTab()). Holding the lock across the blocking join here would
    // deadlock the background thread against itself: it could never re-acquire
    // the mutex to reach the point where it checks isQuitting(), so shutdown()
    // would never see isStopped() until its own 60s force-kill fallback.
    std::shared_ptr<LLEmbeddedBrowserTab> tab;
    {
        LLMutexLock lock(&mTabsMutex);
        auto it = mTabs.find(id);
        if (it != mTabs.end())
        {
            tab = it->second;
            mTabs.erase(it);
        }
    }

    if (tab)
    {
        // Stop this tab's own update thread here, explicitly, on the calling
        // (main) thread, BEFORE letting our local `tab` shared_ptr go out of
        // scope below. This is not redundant with ~LLEmbeddedBrowserTab()'s own
        // shutdown() call: findTab() (called from that same background thread's
        // own LLEmbeddedBrowser::update(id)) can race this erase() above and end
        // up holding the very last reference to this tab -- meaning the tab's
        // destructor, and the shutdown() call inside it, can otherwise run *on
        // that tab's own update thread*, which then blocks waiting for itself to
        // stop and eventually self-terminates via LLThread::shutdown()'s 60s
        // force-kill fallback, corrupting the process heap on the way out (this
        // is the actual, confirmed cause of a run of hard-to-diagnose crashes --
        // see LLEmbeddedBrowserUpdateThread::isInsideRunLoop()'s own comment).
        // Stopping the thread here first guarantees it has already, genuinely
        // exited run() by the time anyone's shared_ptr copy can possibly trigger
        // the destructor, regardless of which thread ends up holding that last
        // reference.
        tab->stopUpdateThread();
    }
    // tab's destructor (if this was the last reference) runs here, unlocked --
    // safe now no matter which thread it happens to run on.
}

void LLEmbeddedBrowser::resize(unsigned int id, unsigned int width, unsigned int height)
{
    width = llmin(width, mMaxWidth);
    height = llmin(height, mMaxHeight);

    if (auto tab = findTab(id))
    {
        tab->resize(width, height);
    }
}

void LLEmbeddedBrowser::setPageZoom(unsigned int id, float zoom)
{
    if (auto tab = findTab(id))
    {
        tab->setPageZoom(zoom);
    }
}

void LLEmbeddedBrowser::setRenderScale(unsigned int id, float scale)
{
    if (auto tab = findTab(id))
    {
        tab->setRenderScale(scale);
    }
}

void LLEmbeddedBrowser::update(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->update();
    }
}

void LLEmbeddedBrowser::updateAll()
{
    std::vector<std::shared_ptr<LLEmbeddedBrowserTab>> tabs;
    {
        LLMutexLock lock(&mTabsMutex);
        tabs.reserve(mTabs.size());
        for (auto& entry : mTabs)
        {
            tabs.push_back(entry.second);
        }
    }
    for (auto& tab : tabs)
    {
        tab->update();
    }
}

const unsigned char* LLEmbeddedBrowser::getPixels(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        return tab->getPixels();
    }
    return nullptr;
}

bool LLEmbeddedBrowser::copyNewPixels(unsigned int id, std::vector<unsigned char>& out_pixels, unsigned int& out_width,
                                      unsigned int& out_height, unsigned int& out_dirty_x, unsigned int& out_dirty_y,
                                      unsigned int& out_dirty_width, unsigned int& out_dirty_height, bool force,
                                      bool out_pixels_current)
{
    if (auto tab = findTab(id))
    {
        return tab->copyNewPixels(out_pixels, out_width, out_height, out_dirty_x, out_dirty_y,
                                  out_dirty_width, out_dirty_height, force, out_pixels_current);
    }
    return false;
}

bool LLEmbeddedBrowser::copyPixels(unsigned int id, std::vector<unsigned char>& out_pixels, unsigned int& out_width, unsigned int& out_height)
{
    if (auto tab = findTab(id))
    {
        return tab->copyPixels(out_pixels, out_width, out_height);
    }
    return false;
}

unsigned int LLEmbeddedBrowser::getWidth(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        return tab->getWidth();
    }
    return 0;
}

unsigned int LLEmbeddedBrowser::getHeight(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        return tab->getHeight();
    }
    return 0;
}

void LLEmbeddedBrowser::navigate(unsigned int id, const std::string& url)
{
    if (auto tab = findTab(id))
    {
        tab->navigate(url);
    }
}

void LLEmbeddedBrowser::goBack(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->goBack();
    }
}

void LLEmbeddedBrowser::goForward(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->goForward();
    }
}

void LLEmbeddedBrowser::stopLoad(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->stopLoad();
    }
}

void LLEmbeddedBrowser::reload(unsigned int id, bool ignoreCache)
{
    if (auto tab = findTab(id))
    {
        tab->reload(ignoreCache);
    }
}

bool LLEmbeddedBrowser::canGoBack(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        return tab->canGoBack();
    }
    return false;
}

bool LLEmbeddedBrowser::canGoForward(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        return tab->canGoForward();
    }
    return false;
}

void LLEmbeddedBrowser::executeJavaScript(unsigned int id, const std::string& code)
{
    if (auto tab = findTab(id))
    {
        tab->executeJavaScript(code);
    }
}

void LLEmbeddedBrowser::mouseMove(unsigned int id, int x, int y)
{
    if (auto tab = findTab(id))
    {
        tab->mouseMove(x, y);
    }
}

void LLEmbeddedBrowser::mouseButton(unsigned int id, int x, int y, unsigned char button, bool is_down, unsigned char click_count)
{
    if (auto tab = findTab(id))
    {
        tab->mouseButton(x, y, button, is_down, click_count);
    }
}

void LLEmbeddedBrowser::scrollWheel(unsigned int id, int x, int y, int deltaY)
{
    if (auto tab = findTab(id))
    {
        tab->scrollWheel(x, y, deltaY);
    }
}

void LLEmbeddedBrowser::keyEvent(unsigned int id, LLEmbeddedBrowserKeyEventType type, unsigned int modifiers,
                                  int windows_key_code, int native_key_code,
                                  unsigned int character, unsigned int unmodified_character,
                                  bool is_system_key)
{
    if (auto tab = findTab(id))
    {
        tab->keyEvent(type, modifiers, windows_key_code, native_key_code,
                       character, unmodified_character, is_system_key);
    }
}

void LLEmbeddedBrowser::setFocus(unsigned int id, bool focus)
{
    if (auto tab = findTab(id))
    {
        tab->setFocus(focus);
    }
}

void LLEmbeddedBrowser::setMuted(unsigned int id, bool muted)
{
    if (auto tab = findTab(id))
    {
        tab->setMuted(muted);
    }
}

void LLEmbeddedBrowser::setVolume(unsigned int id, float volume)
{
    if (auto tab = findTab(id))
    {
        tab->setVolume(volume);
    }
}

void LLEmbeddedBrowser::setAudioSink(unsigned int id, std::shared_ptr<LLEmbeddedBrowserAudioSink> sink)
{
    if (auto tab = findTab(id))
    {
        tab->setAudioSink(std::move(sink));
    }
}

bool LLEmbeddedBrowser::isAudioClaimed(unsigned int id)
{
    auto tab = findTab(id);
    return tab && tab->isAudioClaimed();
}

void LLEmbeddedBrowser::declineAudioCapture(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->declineAudioCapture();
    }
}

void LLEmbeddedBrowser::play(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->play();
    }
}

void LLEmbeddedBrowser::pause(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->pause();
    }
}

void LLEmbeddedBrowser::stop(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->stop();
    }
}

bool LLEmbeddedBrowser::isPlaying(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        return tab->isPlaying();
    }
    return true;
}

void LLEmbeddedBrowser::setRenderRate(unsigned int id, unsigned int targetFps, unsigned int priorityTier,
                                       const std::string& url)
{
    if (auto tab = findTab(id))
    {
        tab->setRenderRate(targetFps, priorityTier, url);
    }
}

void LLEmbeddedBrowser::setHidden(unsigned int id, bool hidden)
{
    if (auto tab = findTab(id))
    {
        tab->setHidden(hidden);
    }
}

bool LLEmbeddedBrowser::getSlotIndex(unsigned int id, unsigned int& out_index)
{
    if (auto tab = findTab(id))
    {
        return tab->getSlotIndex(out_index);
    }
    return false;
}

void LLEmbeddedBrowser::cut(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->cut();
    }
}

void LLEmbeddedBrowser::copy(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->copy();
    }
}

void LLEmbeddedBrowser::paste(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->paste();
    }
}

void LLEmbeddedBrowser::selectAll(unsigned int id)
{
    if (auto tab = findTab(id))
    {
        tab->selectAll();
    }
}

void LLEmbeddedBrowser::respondToFileDialog(unsigned int id, long long dialogId, const std::vector<std::string>& filePaths)
{
    if (auto tab = findTab(id))
    {
        tab->respondToFileDialog(dialogId, filePaths);
    }
}

void LLEmbeddedBrowser::respondToQuery(unsigned int id, long long queryId, bool success, const std::string& response, int errorCode)
{
    if (auto tab = findTab(id))
    {
        tab->respondToQuery(queryId, success, response, errorCode);
    }
}

void LLEmbeddedBrowser::respondToAuthRequest(unsigned int id, long long requestId, bool proceed,
                                              const std::string& username, const std::string& password)
{
    if (auto tab = findTab(id))
    {
        tab->respondToAuthRequest(requestId, proceed, username, password);
    }
}

bool LLEmbeddedBrowser::popEvent(unsigned int id, LLEmbeddedBrowserEvent& out_event)
{
    if (auto tab = findTab(id))
    {
        return tab->popEvent(out_event);
    }
    return false;
}

void LLEmbeddedBrowserUpdateThread::run()
{
    // Scale the update rate down for large tabs so the per-frame full-buffer fill/lock
    // cost stays roughly bounded regardless of tab size: tabs up to 1280x720 run at
    // max_fps, and the rate falls off as pixel count grows, floored at min_fps.
    //
    // These numbers were originally tuned for the checkerboard-placeholder generator
    // (bounding the CPU cost of *painting* a synthetic pattern); now that this pulls
    // real CEF frames, the same throttle governs input-to-display latency too -- the
    // budget below was raised (2026-08-13) after real interactive testing showed the
    // old 512x512-at-60fps / 10fps-floor numbers made mouse-move feedback feel sluggish
    // on anything larger than a small thumbnail. Revisit downward again if this proves
    // too costly on low-end hardware -- see the memory-comparison work elsewhere in this
    // project for why that tradeoff matters here.
    const unsigned int max_fps = 60;
    const unsigned int min_fps = 30;
    const unsigned long long budget_pixels_per_sec = 1280ull * 720ull * max_fps;

    while (! isQuitting())
    {
        mInsideRunLoop.store(true);

        mBrowser->update(mBrowserId);

        unsigned long long pixels = (unsigned long long)mBrowser->getWidth(mBrowserId) * (unsigned long long)mBrowser->getHeight(mBrowserId);

        unsigned int fps = max_fps;
        if (pixels > 0)
        {
            unsigned long long computed_fps = llclamp(budget_pixels_per_sec / pixels, (unsigned long long)min_fps, (unsigned long long)max_fps);
            fps = (unsigned int)computed_fps;
        }

        mInsideRunLoop.store(false);

        ms_sleep(1000 / fps);
    }
}
