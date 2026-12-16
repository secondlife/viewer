/**
 *
 * @file llcefproducer.cpp
 * @brief SLCefProducer: hosts real CEF browser instances on demand for the viewer's own
 *        llembeddedbrowser consumer, over llshmframe. CEF only -- see indra/llvlcproducer/
 *        llvlcproducer.cpp for the separate LibVLC-only producer this was split from
 *        2026-09-30, for licensing reasons (the vendored libvlc package is GPL v2, this
 *        project is LGPL v2.1).
 *
 * $LicenseInfo:firstyear=2023&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2023, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only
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

// llcefproducer.cpp
//
// Adapted directly from llcefshm-example's own src/cefshm_producer.cpp --
// same control-channel + on-demand-allocate + idle-teardown skeleton, same
// wire protocol (cefshm_protocol.h, kept in lockstep by hand across all
// four copies: this one, the viewer's llembeddedbrowser one, the separate
// LibVLC-only llvlcproducer's own, and llcefshm-example's own). What's
// different here is the entry point (this process is launched/monitored/
// killed by the Viewer itself via LLProcess, not double-clicked by hand)
// and the optional runtime debug console -- everything else, including the
// main loop's cadence and shutdown sequence, is unchanged from the
// reference implementation.
//
// Channel names: llcefshm_view_0 .. llcefshm_view_<slot_count - 1>.

#include <shmframe/llshmframe.h>
#include <llCefBrowserJavaScriptBridge.h>
#include <llCefBrowserLib.h>
#include <llCefBrowserManager.h>
#include <llCefBrowserVersion.h>
#include "cefshm_protocol.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h> // GetModuleFileNameA, AllocConsole, WinMain
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h> // CFRunLoopRunInMode -- see the 2026-12-16 pump-stats diagnostic
#include <climits>       // PATH_MAX
#include <mach-o/dyld.h> // _NSGetExecutablePath
#include <unistd.h>      // isatty
#else // Linux
#include <climits>  // PATH_MAX
#include <unistd.h> // readlink, isatty
#endif

#if defined(_WIN32)
#include <timeapi.h> // timeBeginPeriod; WIN32_LEAN_AND_MEAN leaves mmsystem.h out of windows.h

#ifndef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
#define PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION 0x4 // Windows SDK 10.0.22000+
#endif

namespace
{
// Asks Windows for a 1 ms timer resolution while the main loop runs. Without it this
// process runs on the default ~15.6 ms timer tick: the loop's 1 ms sleep_for() really
// lasts about 15.6 ms, and timed work (begin frames, heartbeats, audio pumping) lands on
// that coarse grid, so frames reach the Viewer at uneven intervals. The Viewer's own
// timeBeginPeriod() call (LLWindowWin32Thread::run()) no longer helps here: since
// Windows 10 2004 the setting is per process. Windows 11 may also ignore the request for
// a process it considers invisible, which this one (no window) is, unless it opts out
// of that throttling first.
class ScopedTimerResolution
{
public:
    ScopedTimerResolution()
    {
        PROCESS_POWER_THROTTLING_STATE throttling{};
        throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
        throttling.ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
        throttling.StateMask = 0; // keep honouring this process's timer resolution
        // Looked up at run time: the build's _WIN32_WINNT hides SetProcessInformation().
        using SetProcessInformationFn = BOOL(WINAPI*)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);
        if (HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll"))
        {
            if (auto set_process_information = reinterpret_cast<SetProcessInformationFn>(
                    reinterpret_cast<void*>(GetProcAddress(kernel32, "SetProcessInformation"))))
            {
                set_process_information(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
            }
        }

        TIMECAPS caps{};
        if (timeGetDevCaps(&caps, sizeof(caps)) == TIMERR_NOERROR)
        {
            mPeriod = std::clamp<UINT>(1, caps.wPeriodMin, caps.wPeriodMax);
            mActive = (timeBeginPeriod(mPeriod) == TIMERR_NOERROR);
        }
    }
    ~ScopedTimerResolution()
    {
        if (mActive)
        {
            timeEndPeriod(mPeriod);
        }
    }
    ScopedTimerResolution(const ScopedTimerResolution&) = delete;
    ScopedTimerResolution& operator=(const ScopedTimerResolution&) = delete;

private:
    UINT mPeriod = 0;
    bool mActive = false;
};
} // namespace
#elif defined(__APPLE__)
#include <pthread/qos.h>

namespace
{
// Darwin has no equivalent of Windows' global timer-tick resolution; its scheduler
// is QoS-based instead, and a plain std::thread/pthread's default QoS class is
// still subject to real timer coalescing -- nanosleep()/sleep_for() calls get
// bucketed onto a coarser wake-up grid the lower a thread's QoS is, the same
// symptom as Windows' default ~15.6ms tick. Raising this (main loop) thread's own
// QoS to QOS_CLASS_USER_INTERACTIVE -- the same class AppKit gives the main thread
// of a foreground, actively-used app -- asks the kernel for its tightest timer-
// coalescing window and least scheduling latency, without the stricter real-time
// guarantees (and risk of being demoted hard if a deadline's missed) of a full
// thread_policy_set(THREAD_TIME_CONSTRAINT_POLICY) real-time thread -- that's meant
// for audio-callback-style threads with a fixed, known period, and this one also
// does variable IPC/paint work, not just sleep-wake. Not yet confirmed effective
// live -- see the 2026-12-15 QA frame-consistency investigation.
class ScopedTimerResolution
{
public:
    ScopedTimerResolution() { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); }
    ScopedTimerResolution(const ScopedTimerResolution&) = delete;
    ScopedTimerResolution& operator=(const ScopedTimerResolution&) = delete;
};
} // namespace
#endif

using namespace cefshm_demo;

namespace {

volatile std::sig_atomic_t g_run = 1;
void on_signal(int) { g_run = 0; }

// Guards each Slot's pub/audioPub pointer *value* (not what it points to)
// against the race between the main thread writing it (allocate_slot()'s
// initial assignment, free_slot()'s s = Slot{} reset) and the heartbeat
// thread reading it (see heartbeat_thread_fn()). The main thread's own many
// other reads of s.pub/s.audioPub throughout the rest of this file need no
// locking: they only ever run on the main thread, which is already
// self-consistent with its own writes by ordinary program order -- the only
// cross-thread access is this one pointer field, read concurrently by a
// second thread.
std::mutex g_slot_pub_mutex;

// Set once a console is actually attached (see show_debug_console()) --
// gates whether log_*() below emit ANSI color codes at all, so output
// stays plain if it's ever redirected somewhere colors don't make sense
// (a log file, say) rather than filling it with raw escape sequences.
bool g_console_enabled = false;

// Plain-text file for these same messages -- std::cout alone goes nowhere unless
// --console is also on (a windowless process's stdio has no console to write to by
// default), so without this, slot connects/disconnects/etc. would only ever be
// visible during a session where a console happened to be up. Opened once in
// run_producer(), right after exe_dir is known. Kept separate from CEF's own much
// larger, much more verbose cefshm_producer_log.txt so this stays easy to skim.
std::ofstream g_log_file;

#if defined(_WIN32)
// The Windows console screen buffer for an optionally-attached debug console (see
// show_debug_console() below). Kept as its own handle, separate from stdout/stderr,
// so that attaching a console never disturbs the pipe LLProcess already wired those
// to -- see log_line()'s own comment on why that pipe must stay intact regardless.
// INVALID_HANDLE_VALUE until a console is actually attached.
HANDLE g_console_out = INVALID_HANDLE_VALUE;
#endif

// A small, deliberately ad hoc set of colored loggers -- info/connect/
// disconnect today, more as needed later. Not a general logging
// framework; just enough structure that adding another call site is a
// one-line thing rather than reinventing formatting each time.
void log_line([[maybe_unused]] const char* color, const std::string& msg)
{
    // Always plain text, always to std::cout: this is the pipe LLProcess wired back
    // to the Viewer (see llembeddedbrowser.cpp's drainProducerLogPipe(), which feeds
    // LLFloaterMediaMonitor's log panel on all 3 platforms). It must never carry ANSI
    // color codes, and must never be retargeted away from that pipe just because a
    // debug console is also attached -- show_debug_console() used to freopen stdout/
    // stderr onto the new console, which silently cut this pipe off entirely the
    // moment --console was used, and the Viewer's log panel went dead past its very
    // first line as a result.
    std::cout << msg << "\n";
#if defined(_WIN32)
    // The optional debug console (--console / EmbeddedBrowserProducerConsole) gets
    // its own colored copy via the dedicated screen-buffer handle above instead, so
    // it can keep its colors without the pipe above ever seeing them.
    if (g_console_enabled && g_console_out != INVALID_HANDLE_VALUE)
    {
        const std::string colored = std::string(color) + msg + "\x1b[0m\r\n";
        DWORD written = 0;
        WriteFile(g_console_out, colored.data(), static_cast<DWORD>(colored.size()), &written, nullptr);
    }
#endif
    if (g_log_file) g_log_file << msg << std::endl;
}
void log_info(const std::string& msg)       { log_line("\x1b[38;5;103m", msg); } // blue
void log_connect(const std::string& msg)    { log_line("\x1b[38;5;120m", msg); } // green
void log_disconnect(const std::string& msg) { log_line("\x1b[38;5;221m", msg); } // amber
void log_error(const std::string& msg)      { log_line("\x1b[38;5;124m", msg); } // red
void log_priority(const std::string& msg)   { log_line("\x1b[38;5;141m", msg); } // purple -- distance/priority render-rate changes (kSetRenderRate)

// How long a slot may sit with nobody attached before its browser is
// destroyed and the index freed for reuse. Deliberately longer, and a
// separate concern, from LLPublisher::command_owner_stale()'s ~2s window:
// that one is "the previous owner almost certainly crashed," this one is
// "nobody wants this right now" -- a slot whose owner crashed is reclaimed
// immediately (see the main loop) rather than waiting out this grace period.
constexpr auto kIdleGracePeriod = std::chrono::seconds(5);

// A slot this producer itself just freed can still briefly look
// "already exists" to a fresh create() for the same name: on Windows, a
// named segment only actually disappears once every process's handle to
// it is released (see LLSegment::unlink()'s own comment in llshmframe) --
// if the departing consumer's own mapping hasn't quite let go yet, this
// producer's own create()/reclaim (which already correctly sees the
// clean-shutdown marker it wrote) can still lose the race against that
// lingering handle. Retried at the kRequestSlot handler's level (one full
// pass over every free index per attempt), not per-index inside
// allocate_slot() itself: a per-index retry loop pays its own wait cost
// for every stuck index encountered along the way even when some other
// index is actually free right now, which can itself add up past a
// caller's own patience (e.g. LLViewerMediaImpl's disconnect-alert grace
// period) when more than one index happens to be stuck at once.
constexpr int kAllocateSlotRetries = 10;
constexpr auto kAllocateSlotRetryInterval = std::chrono::milliseconds(10);

// The default 512-byte LLConfig::max_command_bytes was sized for llshmframe's
// own demo's 3-5 byte color-name tokens; a real URL needs more headroom.
// send()/send_text() silently returns false on overflow rather than
// truncating, so this must be generous rather than exact.
constexpr std::uint32_t kMaxCommandBytes = 4096;

// How much captured CEF audio may queue up between main-loop ticks before the oldest is
// dropped -- only ever reached if this loop stalls (e.g. a long CEF UI-thread task), since
// it drains every tick.
constexpr std::uint32_t kCefAudioMaxQueuedMs = 500;

// One OnAudioStreamPacket's worth of captured CEF audio, already interleaved.
struct CefAudioChunk
{
    std::vector<float> samples; // frames * channels
    std::uint32_t      frames = 0;
    std::uint32_t      sampleRate = 0;
    std::uint8_t       channels = 0;
    std::int64_t       ptsMs = 0;
};

// Hands captured CEF audio from llCefBrowser's callbacks to the main loop. Needed because
// OnAudioStreamPacket fires on CEF's own audio-capture thread, while this slot's audio
// channel must only ever be written from the main loop (llshmframe's rings are single-
// writer, and heartbeat() runs there too). Shared-owned by the callbacks, so one still in
// flight when the slot is freed finds `closed` set rather than a dangling Slot.
struct CefAudioQueue
{
    std::mutex                mutex;
    bool                      closed = false;
    std::deque<CefAudioChunk> chunks;
    std::uint64_t             queuedFrames = 0;
    std::uint64_t             droppedFrames = 0; // oldest audio discarded by the kCefAudioMaxQueuedMs cap
    bool                      stopped = false;   // a kAudioStreamStopped is pending
    std::vector<std::string>  errors;            // logged from the main loop -- may arrive on the audio thread
    // From OnAudioStreamStarted (UI thread), read by OnAudioStreamPacket (audio thread).
    std::atomic<int>          sampleRate{0};
};

struct Slot
{
    std::unique_ptr<LLPublisher> pub; // null <=> this index is free
    llCefBrowserHandle           cefHandle;
    std::vector<std::uint8_t>    frameBuf; // reused across ticks -- CopyLatestFrame leaves it untouched when there's nothing new
    std::uint32_t                width  = kDefaultWidth;
    std::uint32_t                height = kDefaultHeight;
    // The actual ceiling this slot's shared-memory segment was sized to (see
    // kRequestSlot's own comment) -- may be smaller than kMaxWidth/kMaxHeight if
    // the consumer's own EmbeddedBrowserMaxWidth/Height was lower. kResize must
    // clamp against these, not the global constants, or a resize request bigger
    // than what this slot's segment actually holds would write past its end.
    std::uint32_t                max_width  = kMaxWidth;
    std::uint32_t                max_height = kMaxHeight;
    bool                          had_subscriber = false; // edge-detects a new consumer claiming this slot

    // Seeded when the slot is allocated and refreshed every tick a
    // subscriber is attached; drives kIdleGracePeriod teardown. Deliberately
    // NOT edge-based -- a slot that is allocated but never actually attached
    // to (the requesting consumer crashed, or gave up after a reply
    // timeout) has no true->false edge to time from, but does have an
    // allocation time to time from.
    std::chrono::steady_clock::time_point last_active;

    // Distance/priority-based render throttle -- see kSetRenderRate's own
    // comment in cefshm_protocol.h. Only gates how often an optional extra
    // on-demand repaint is requested (see the RequestRepaint() call site
    // below's own KNOWN GAP note -- this no longer actually reduces a
    // throttled slot's real CEF paint rate the way it did under external-
    // begin-frame mode). last_repaint_request default-constructs to the
    // epoch, so a freshly throttled slot's very first check always finds
    // itself due rather than waiting a full interval first.
    std::uint32_t                 target_fps = 0;
    std::chrono::steady_clock::time_point last_repaint_request;
    // Last kSetHidden state applied to this slot's browser (see llCefBrowserManager::
    // SetHidden()) -- only for logging the change once.
    bool                          hidden = false;

    // The dirty rect last sent with kEventFrameDirtyRect for a frame that then failed to
    // publish -- see send_frame_dirty_rect(). The next frame gets the same frame id, so its
    // rect must also cover this one's.
    bool                          dirty_pending = false;
    llCefRect                     dirty_rect{};
    int                           dirty_width  = 0;
    int                           dirty_height = 0;
    // Size of the last frame published -- a frame of another size always counts as
    // changed whole.
    int                           published_width  = 0;
    int                           published_height = 0;

    // This slot's audio channel (see kAudioChannelPrefix) -- null unless the consumer asked
    // for audio capture and this producer granted it. Only ever sent on from the main loop,
    // which keeps its command ring single-writer as llshmframe requires.
    std::unique_ptr<LLPublisher> audioPub;
    // Where this slot's captured CEF audio is queued (see pump_cef_audio()) -- set exactly
    // when audioPub is.
    std::shared_ptr<CefAudioQueue> cefAudio;
    // True while the consumer holds audioPub's claim -- and so while CEF's capture callbacks
    // are registered (see update_cef_audio_route()). Until the claim lands, or if it never
    // does, CEF plays this slot's audio itself as for any other slot.
    bool                         audio_claimed = false;
    std::vector<std::uint8_t>    audioBuf;      // one packed kAudioPacket, reused across sends
    std::uint32_t                audio_seq = 0;
    std::uint64_t                audio_dropped = 0; // packets lost to a full ring
};

// How many slots are currently allocated (pub != null), out of the fixed
// total -- appended to every connect/disconnect log line so a human watching
// the console doesn't have to count colored lines by eye to see how close
// this producer is to its concurrent-instance ceiling.
std::string active_slot_suffix(const std::vector<Slot>& slots)
{
    int active = 0;
    for (const auto& s : slots)
    {
        if (s.pub) ++active;
    }
    return " (" + std::to_string(active) + "/" + std::to_string(slots.size()) + " active)";
}

// Keeps every already-connected slot's heartbeat fresh during a control-
// channel command batch that might otherwise run long (e.g. several
// CreateBrowser() calls back to back -- confirmed ~54-91ms each via direct
// timing). Without this, a burst of several kRequestSlot commands in the
// same tick (several new pieces of media coming into view/range at once, or
// a priority re-evaluation that triggers a wave of reconnects) can blow past
// LLSubscriber::producer_responsive()'s staleness window (3000ms as of
// 2026-11-11, see llsubscriber.cpp's own comment) for every OTHER already-
// connected slot, which disconnects them, which makes them immediately
// reconnect -- adding MORE CreateBrowser() calls to the very next batch and
// compounding into a self-sustaining churn avalanche. This does not fix
// whatever triggers the first one or two slow allocations, but it breaks
// the compounding mechanism: called after processing each individual
// command in the drain loop below, so no already-connected slot's heartbeat
// can go stale by more than roughly one allocation's worth of time, however
// large the batch turns out to be. Also called on a fixed cadence from a
// dedicated thread (see heartbeat_thread_fn() below) for the same reason,
// covering the much larger and hardware-dependent cost inside
// DoMessageLoopWork()/Tick() itself (CEF's own OnPaint handling), not just
// this control-channel batching.
//
// Takes g_slot_pub_mutex itself: reads s.pub/s.audioPub, which the main
// thread can concurrently reassign (allocate_slot()/free_slot()) when this
// is called from heartbeat_thread_fn() on a separate thread. The main
// thread's own call sites below don't strictly need the lock for their own
// correctness (same-thread program order already orders them against their
// own writes), but it's taken unconditionally here anyway for one simple,
// uniform rule rather than a case-by-case exception, and so callers never
// need to remember to take it themselves.
void heartbeat_active_slots(std::vector<Slot>& slots)
{
    std::lock_guard<std::mutex> lock(g_slot_pub_mutex);
    for (auto& s : slots)
    {
        if (s.pub) s.pub->heartbeat();
        if (s.audioPub) s.audioPub->heartbeat();
    }
}

// Keeps every active slot's heartbeat fresh on a fixed cadence, independent
// of how long the main loop's DoMessageLoopWork()/Tick() call takes.
//
// Why this exists (2026-11-11): a CEF trace capture found CefRenderWidget
// HostViewOSR::OnPaint -- which runs synchronously on the main loop's own
// thread for every live browser -- can cost tens to hundreds of ms per call
// once several browsers are alive at once, real work scaling with live
// browser count and host CPU speed, not a hang. Relying on the main loop's
// own pace to also carry every slot's heartbeat (as it did before this)
// means a single slow-but-healthy iteration can starve every slot's
// heartbeat simultaneously -- tripping LLSubscriber::producer_responsive()
// for all of them at once, which looks exactly like a dead producer to the
// consumer and triggers a mass disconnect/reconnect. Those reconnects add
// MORE CreateBrowser() load right when the producer was already behind,
// which can cascade into a self-sustaining avalanche (this was the real
// cause of the "churn" bug chased through 2026-11-11 -- see the Viewer-side
// investigation notes). Widening the staleness window (see llsubscriber.cpp)
// helps, but only shifts the threshold -- it doesn't remove the dependency
// on host speed. This does: the liveness signal no longer depends on render
// throughput at all, on any hardware, at any live browser count.
void heartbeat_thread_fn(std::vector<Slot>& slots)
{
    while (g_run)
    {
        heartbeat_active_slots(slots); // takes g_slot_pub_mutex itself
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

// Labels for kSetRenderRate's priorityTier byte -- purely for log_priority()'s
// own output, see cefshm_protocol.h's own comment on kSetRenderRate.
std::string priority_tier_label(std::uint8_t tier)
{
    switch (tier) {
        case 1:  return "LOW";
        case 2:  return "SLIDESHOW";
        case 3:  return "HIDDEN";
        default: return "NORMAL";
    }
}

// Bridges window.cefQuery() calls (from any CEF-backed slot's page JS) back to the
// consumer over kEventJSQuery -- see that opcode's own comment in cefshm_protocol.h.
// llCefBrowserLib::SetJavaScriptBridge() registers exactly one of these, process-wide
// (there's no per-handle registration for the full bridge, unlike the simpler
// observation-only SetOnQueryCallback()), so OnQuery() has to find which slot a given
// query actually arrived on itself, via its own `handle` parameter.
class JsBridge : public llCefBrowserJavaScriptBridge
{
public:
    explicit JsBridge(std::vector<Slot>& slots) : mSlots(slots) {}

    bool OnQuery(llCefBrowserHandle handle, std::int64_t queryId, const std::string& request, bool persistent) override
    {
        Slot* slot = find_slot(handle);
        // No connected consumer to forward this to -- return false so CEF reports
        // failure straight back to the page immediately, rather than leaving its
        // onSuccess/onFailure hanging forever waiting for a response that can never
        // arrive.
        if (!slot || !slot->pub) return false;

        std::vector<std::uint8_t> payload(9 + request.size());
        const std::uint32_t n = pack_js_query(payload.data(), queryId, persistent, request);
        slot->pub->send(kEventJSQuery, payload.data(), n);
        return true;
    }

private:
    // Linear scan: this fires rarely compared to painting/input, and slot_count tops
    // out in the dozens, so there's no need for a real handle->slot index.
    Slot* find_slot(llCefBrowserHandle handle)
    {
        for (auto& s : mSlots)
        {
            if (s.pub && s.cefHandle == handle) return &s;
        }
        return nullptr;
    }

    std::vector<Slot>& mSlots;
};

// Creates this slot's audio channel (see kAudioChannelPrefix). Returns null on failure --
// the caller then just declines audio capture for this slot rather than failing it outright.
std::unique_ptr<LLPublisher> create_audio_publisher(int index)
{
    LLConfig cfg;
    cfg.name              = kAudioChannelPrefix + std::to_string(index);
    cfg.max_width         = 1; // never publishes a frame, only exchanges commands
    cfg.max_height        = 1;
    cfg.command_slots     = kAudioCommandSlots;
    cfg.max_command_bytes = kAudioMaxCommandBytes;
    // See control_cfg's own comment (run_producer()) for why this is cut down from
    // LLConfig's 2000ms default.
    cfg.stale_producer_ms = kProducerSegmentStaleMs;

    LLStatus st{};
    auto pub = LLPublisher::create(cfg, &st);
    if (!pub) {
        log_error("slot " + std::to_string(index) + " (" + cfg.name + "): " + to_string(st) +
                  " -- declining audio capture");
        return pub;
    }

    // The kSlotAssigned reply goes out right after this, and the consumer opens this
    // segment immediately on receiving it -- often before the main loop's next audio
    // heartbeat. Unlike the per-view segment (which has already sent kEventVersionInfo by
    // then), this one would otherwise have shown no sign of life at all yet, and a
    // subscriber attaching that early was observed failing to connect/claim it.
    pub->heartbeat();
    return pub;
}

// Sends interleaved audio as however many kAudioPackets it takes to stay within
// kAudioMaxCommandBytes -- CEF's own buffer size isn't ours to choose.
void send_audio(Slot& s, const float* interleaved, std::uint32_t frames, std::uint32_t sampleRate,
                std::uint8_t channels, std::int64_t ptsUs)
{
    const std::uint32_t max_frames = std::min<std::uint32_t>(
        (kAudioMaxCommandBytes - kAudioPacketHeaderBytes) / (std::uint32_t(channels) * sizeof(float)), 0xFFFFu);

    for (std::uint32_t offset = 0; offset < frames;) {
        const std::uint32_t n = std::min(frames - offset, max_frames);
        s.audioBuf.resize(kAudioPacketHeaderBytes + std::size_t(n) * channels * sizeof(float));
        const std::uint32_t bytes = pack_audio_packet(s.audioBuf.data(), s.audio_seq,
                                                      ptsUs + std::int64_t(offset) * 1000000 / sampleRate,
                                                      sampleRate, channels, std::uint16_t(n),
                                                      interleaved + std::size_t(offset) * channels);
        if (!s.audioPub->send(kAudioPacket, s.audioBuf.data(), bytes)) {
            ++s.audio_dropped; // ring full -- the consumer is behind; seq still advances
        }
        ++s.audio_seq;
        offset += n;
    }
}

// Real CEF audio for a captured slot: forwards whatever llCefBrowser's callbacks have
// queued since the last tick (see CefAudioQueue) onto this slot's audio channel, from the
// main loop. Called once per tick.
void pump_cef_audio(Slot& s, int index)
{
    std::deque<CefAudioChunk> chunks;
    std::vector<std::string> errors;
    bool stopped = false;
    {
        std::lock_guard<std::mutex> lock(s.cefAudio->mutex);
        chunks.swap(s.cefAudio->chunks);
        s.cefAudio->queuedFrames = 0;
        errors.swap(s.cefAudio->errors);
        stopped = s.cefAudio->stopped;
        s.cefAudio->stopped = false;
    }

    for (const std::string& error : errors) {
        log_error("slot " + std::to_string(index) + ": audio stream error: " + error);
    }
    if (stopped) {
        // Paired with the "audio stream started" line, so the log shows which slots are
        // capturing concurrently rather than just which ever started.
        log_info("slot " + std::to_string(index) + ": audio stream stopped (" + std::to_string(s.audio_seq) +
                 " packets sent on this slot so far)");
    }

    // Nobody to hear it any more -- only reachable for a stream that was already being
    // captured when the claim dropped (see clear_cef_audio_callbacks()). Not worth filling
    // the ring, nor counting the inevitable drops as if a real consumer were falling behind.
    if (!s.audio_claimed) {
        return;
    }

    for (const CefAudioChunk& chunk : chunks) {
        send_audio(s, chunk.samples.data(), chunk.frames, chunk.sampleRate, chunk.channels, chunk.ptsMs * 1000);
    }
    if (stopped) {
        s.audioPub->send(kAudioStreamStopped);
    }
}

// Tells the consumer which part of the frame about to be published changed (see
// kEventFrameDirtyRect in cefshm_protocol.h). Called right before publish(); the frame gets
// id frames_published() + 1. The rect is clamped to the frame, and a frame of a new size
// counts as changed whole. Returns false, sending nothing, when no pixels changed (an empty
// rect) and nothing is pending: that frame doesn't need publishing at all.
bool send_frame_dirty_rect(Slot& s, int width, int height, llCefRect rect)
{
    const int x0 = std::clamp(rect.x, 0, width);
    const int y0 = std::clamp(rect.y, 0, height);
    const int x1 = std::clamp(rect.x + rect.width, 0, width);
    const int y1 = std::clamp(rect.y + rect.height, 0, height);
    const bool empty = (x1 <= x0 || y1 <= y0);
    const bool pending = s.dirty_pending && s.dirty_width == width && s.dirty_height == height;
    if (width != s.published_width || height != s.published_height) {
        rect = { 0, 0, width, height };
    } else if (empty) {
        if (!pending) {
            return false;
        }
        rect = s.dirty_rect;
    } else {
        rect = { x0, y0, x1 - x0, y1 - y0 };
        if (pending) {
            const int ux0 = std::min(rect.x, s.dirty_rect.x);
            const int uy0 = std::min(rect.y, s.dirty_rect.y);
            const int ux1 = std::max(rect.x + rect.width, s.dirty_rect.x + s.dirty_rect.width);
            const int uy1 = std::max(rect.y + rect.height, s.dirty_rect.y + s.dirty_rect.height);
            rect = { ux0, uy0, ux1 - ux0, uy1 - uy0 };
        }
    }
    s.dirty_pending = true;
    s.dirty_rect    = rect;
    s.dirty_width   = width;
    s.dirty_height  = height;

    // A dropped command (full ring) costs the consumer a whole-frame copy, nothing worse --
    // it copies whole whenever a frame's rect is missing.
    std::uint8_t payload[24];
    const std::uint32_t n = pack_frame_dirty_rect(payload, std::int64_t(s.pub->frames_published() + 1),
                                                   std::uint32_t(rect.x), std::uint32_t(rect.y),
                                                   std::uint32_t(rect.width), std::uint32_t(rect.height));
    s.pub->send(kEventFrameDirtyRect, payload, n);
    return true;
}

void register_cef_audio_callbacks(Slot& s, int index, llCefBrowserManager& manager);
void clear_cef_audio_callbacks(Slot& s, llCefBrowserManager& manager);

// Turns CEF audio capture on for a granted slot only while the consumer holds the claim on
// its audio channel. Called once per tick, before pump_cef_audio(). Not done up front at
// grant time: the consumer claims asynchronously (with retries, and no guarantee of
// success), and capture *redirects* CEF's audio -- once llCefBrowser::GetAudioParameters()
// accepts a stream, Chromium sends it to the capture callbacks instead of the speakers, and
// no SetAudioMuted() brings it back. Capturing before the claim landed therefore meant a
// silent gap after every capture start and producer relaunch, and silence for good if the
// claim never landed.
//
// CEF only asks GetAudioParameters() when the page starts making sound (and again only once
// it has been quiet for 2s), so either change takes effect from the next audio stream, not
// mid-stream: a claim that lands while the page is already playing leaves that stream
// playing through CEF itself until it ends -- audible, just not through the consumer -- and
// a claim lost mid-stream leaves that stream redirected, and silent, until it ends. The
// claim normally lands long before the page makes any sound, so in practice capture starts
// with the first stream. CEF's own output is never muted on the claim's account: while a
// stream is captured it doesn't reach the speakers anyway, so kSetMuted/kSetVolume stay in
// effect throughout.
void update_cef_audio_route(Slot& s, int index, llCefBrowserManager& manager)
{
    const bool claimed = s.audioPub->has_subscriber();
    if (claimed == s.audio_claimed) {
        return;
    }

    s.audio_claimed = claimed;
    if (claimed) {
        register_cef_audio_callbacks(s, index, manager);
    } else {
        clear_cef_audio_callbacks(s, manager);
    }
    log_info("slot " + std::to_string(index) +
             (claimed ? ": audio channel claimed -- audio streams from here on go to the consumer"
                      : ": audio channel unclaimed -- audio streams from here on play through CEF itself"));
}

// Registers llCefBrowser's capture callbacks for a slot, feeding s.cefAudio -- which is what
// actually turns capture on for this browser (see llCefBrowser::GetAudioParameters()), from
// its next audio stream. See update_cef_audio_route().
void register_cef_audio_callbacks(Slot& s, int index, llCefBrowserManager& manager)
{
    const std::shared_ptr<CefAudioQueue> queue = s.cefAudio;
    const llCefBrowserHandle handle = s.cefHandle;

    // UI thread (this loop's own, via DoMessageLoopWork()).
    manager.SetOnAudioStreamStartedCallback(handle, [queue, index](int sampleRate, int framesPerBuffer, int channels) {
        queue->sampleRate.store(sampleRate);
        log_info("slot " + std::to_string(index) + ": audio stream started, " + std::to_string(sampleRate) + "Hz, " +
                 std::to_string(channels) + " channel(s), " + std::to_string(framesPerBuffer) + " frames/buffer");
    });

    // CEF's own audio-capture thread -- interleave here, outside the lock, and only queue.
    manager.SetOnAudioStreamPacketCallback(handle, [queue](const float* const* data, int frames, std::int64_t pts, int channels) {
        const int sample_rate = queue->sampleRate.load();
        if (frames <= 0 || channels <= 0 || channels > 255 || sample_rate <= 0) {
            return;
        }

        CefAudioChunk chunk;
        chunk.frames     = std::uint32_t(frames);
        chunk.sampleRate = std::uint32_t(sample_rate);
        chunk.channels   = std::uint8_t(channels);
        chunk.ptsMs      = pts;
        chunk.samples.resize(std::size_t(frames) * channels);
        for (int ch = 0; ch < channels; ++ch) {
            const float* src = data[ch];
            for (int f = 0; f < frames; ++f) {
                chunk.samples[std::size_t(f) * channels + ch] = src[f];
            }
        }

        std::lock_guard<std::mutex> lock(queue->mutex);
        if (queue->closed) {
            return;
        }
        queue->queuedFrames += chunk.frames;
        queue->chunks.push_back(std::move(chunk));
        const std::uint64_t max_frames = std::uint64_t(sample_rate) * kCefAudioMaxQueuedMs / 1000;
        while (queue->queuedFrames > max_frames && queue->chunks.size() > 1) {
            queue->queuedFrames  -= queue->chunks.front().frames;
            queue->droppedFrames += queue->chunks.front().frames;
            queue->chunks.pop_front();
        }
    });

    // UI thread.
    manager.SetOnAudioStreamStoppedCallback(handle, [queue]() {
        std::lock_guard<std::mutex> lock(queue->mutex);
        queue->stopped = true;
    });

    // UI thread during setup, the audio-capture thread during capture.
    manager.SetOnAudioStreamErrorCallback(handle, [queue](const std::string& message) {
        std::lock_guard<std::mutex> lock(queue->mutex);
        queue->errors.push_back(message);
    });
}

// The reverse of register_cef_audio_callbacks(): with none registered, GetAudioParameters()
// declines the next audio stream, so CEF plays it itself. A stream already being captured
// stays captured until it ends (see update_cef_audio_route()); anything it still queues is
// dropped by pump_cef_audio(), since the slot is unclaimed by then.
void clear_cef_audio_callbacks(Slot& s, llCefBrowserManager& manager)
{
    manager.SetOnAudioStreamStartedCallback(s.cefHandle, nullptr);
    manager.SetOnAudioStreamPacketCallback(s.cefHandle, nullptr);
    manager.SetOnAudioStreamStoppedCallback(s.cefHandle, nullptr);
    manager.SetOnAudioStreamErrorCallback(s.cefHandle, nullptr);
}

// Matches how the Viewer's own About-box embedded-browser block reads (see
// llappviewer.cpp). Build-time constants only -- safe to call before any browser or
// even llCefBrowserLib::Initialize() exists. Used both for kEventVersionInfo (sent
// once per slot, right after allocation, below) and kRequestVersion (the
// control-channel, slot-independent equivalent of the same information -- see
// cefshm_protocol.h and run_producer()'s own control-channel dispatch loop).
std::string cef_version_string()
{
    return std::to_string(LLCEFBROWSER_VERSION_MAJOR) + "." + std::to_string(LLCEFBROWSER_VERSION_MINOR) +
           " (" + LLCEFBROWSER_VERSION_GITHASH + ")\n"
           "  CEF: " + std::to_string(CEF_VERSION_MAJOR) + "." + std::to_string(CEF_VERSION_MINOR) + "." +
           std::to_string(CEF_VERSION_PATCH) + "\n"
           "  Chromium: " + std::to_string(CHROME_VERSION_MAJOR) + "." + std::to_string(CHROME_VERSION_MINOR) + "." +
           std::to_string(CHROME_VERSION_BUILD) + "." + std::to_string(CHROME_VERSION_PATCH);
}

// Spins up this slot's real instance: a CEF browser plus its llshmframe
// segment. Leaves s untouched on failure, cleaning up whichever half of the
// pair already succeeded.
bool allocate_slot(Slot& s, int index, LLConfig cfg, llCefBrowserManager& manager,
                    std::chrono::steady_clock::time_point now,
                    bool isUI, bool audioCapture, const std::vector<Slot>& slots)
{
    cfg.name              = kChannelPrefix + std::to_string(index);
    cfg.max_command_bytes = kMaxCommandBytes;

    LLStatus st{};
    auto pub = LLPublisher::create(cfg, &st);
    if (!pub) {
        log_error("slot " + std::to_string(index) + " (" + cfg.name + "): " + to_string(st));
        return false;
    }

    // Empty, not "about:blank" -- an explicit initial navigation (even to
    // about:blank) is still a real navigation as far as Chromium's
    // NavigationController is concerned, so it would consume the "initial
    // entry" slot itself (see llCefBrowser::OnAfterCreated()'s own comment),
    // leaving the real first page (sent moments later via kSetUrl ->
    // Navigate()) to be the entry that replaces it rather than the one that
    // appends after it -- back button stays disabled for one extra
    // navigation. An empty initial url performs no navigation at all (CEF's
    // own default background color already renders a blank canvas either
    // way, see backgroundColor in llCefBrowserLibInitOptions), leaving the
    // real first page as the genuinely first, non-initial entry.
    llCefBrowserHandle handle = manager.CreateBrowser("", int(kDefaultWidth), int(kDefaultHeight), isUI);
    if (!handle.IsValid()) {
        log_error("slot " + std::to_string(index) + ": CreateBrowser failed");
        return false; // pub destructs here, cleanly unlinking the segment we just made
    }

    {
        std::lock_guard<std::mutex> lock(g_slot_pub_mutex);
        s.pub = std::move(pub);
    }
    s.cefHandle      = handle;
    s.width          = kDefaultWidth;
    s.height         = kDefaultHeight;
    s.max_width      = cfg.max_width;
    s.max_height     = cfg.max_height;
    s.had_subscriber = false;
    s.last_active    = now;

    // Granted whenever asked for and the audio channel could be created -- declining just
    // leaves CEF playing this slot's audio itself, exactly as for a consumer that never asked.
    // Capture itself only starts once the consumer claims the channel (see
    // update_cef_audio_route()).
    if (audioCapture) {
        {
            std::lock_guard<std::mutex> lock(g_slot_pub_mutex);
            s.audioPub = create_audio_publisher(index);
        }
        if (s.audioPub) {
            s.cefAudio = std::make_shared<CefAudioQueue>();
        }
    }

    log_connect("slot " + std::to_string(index) + " connected, ceiling " + std::to_string(cfg.max_width) +
                "x" + std::to_string(cfg.max_height) +
                (s.cefAudio ? ", audio capture" : "") +
                active_slot_suffix(slots));

    // One-shot, sent before any frames: lets the consumer show which
    // llCefBrowser/CEF/Chromium build is actually in play without needing to
    // link llcefbrowser itself just to read its version header. Formatted to
    // match how the Viewer's own About-box embedded-browser block reads
    // (see llappviewer.cpp).
    {
        s.pub->send_text(kEventVersionInfo, cef_version_string());
    }

    // Forward a subset of llCefBrowserManager's own event callbacks to this
    // slot's consumer as kEvent* commands. `slot` is a stable pointer into
    // the (never-resized) slots vector in run_producer() -- it outlives any
    // async callback still in flight during teardown -- but s.pub itself
    // goes null the instant free_slot() runs, so every callback re-checks it
    // rather than capturing the LLPublisher directly.
    Slot* slot = &s;
    manager.SetOnLoadStartCallback(handle, [slot]() {
        if (slot->pub) slot->pub->send(kEventLoadStart);
    });
    manager.SetOnLoadEndCallback(handle, [slot](int httpStatusCode) {
        if (slot->pub) {
            std::uint8_t payload[4];
            pack_u32(payload, std::uint32_t(httpStatusCode));
            slot->pub->send(kEventLoadEnd, payload, 4);
        }
    });
    // Trust OnLoadingStateChange's own canGoBack/canGoForward parameters rather
    // than separately querying manager.CanGoBack()/CanGoForward() reactively from
    // inside the load-start/load-end callbacks above -- see this callback's own
    // comment in llCefBrowser.cpp for why that read the state one step too early.
    manager.SetOnLoadingStateChangeCallback(handle, [slot](bool /*isLoading*/, bool canGoBack, bool canGoForward) {
        if (slot->pub) {
            std::uint8_t payload[2] = { canGoBack    ? std::uint8_t(1) : std::uint8_t(0),
                                         canGoForward ? std::uint8_t(1) : std::uint8_t(0) };
            slot->pub->send(kEventNavStateChanged, payload, 2);
        }
    });
    manager.SetOnTitleChangeCallback(handle, [slot](const std::string& title) {
        if (slot->pub) slot->pub->send_text(kEventTitleChanged, title);
    });
    manager.SetOnAddressChangeCallback(handle, [slot](const std::string& url) {
        if (slot->pub) slot->pub->send_text(kEventAddressChanged, url);
    });
    manager.SetOnStatusMessageCallback(handle, [slot](const std::string& value) {
        if (slot->pub) slot->pub->send_text(kEventStatusTextChanged, value);
    });
    manager.SetOnConsoleMessageCallback(handle, [slot](const std::string& message, const std::string& source, int line) {
        if (slot->pub) {
            std::vector<std::uint8_t> payload(8 + message.size() + source.size());
            const std::uint32_t n = pack_console_message(payload.data(), message, source, line);
            slot->pub->send(kEventConsoleMessage, payload.data(), n);
        }
    });
    manager.SetOnCursorChangedCallback(handle, [slot](llCefCursorType cursorType) {
        if (slot->pub) {
            std::uint8_t payload[4];
            pack_u32(payload, static_cast<std::uint32_t>(cursorType));
            slot->pub->send(kEventCursorChanged, payload, 4);
        }
    });
    manager.SetOnOpenPopupCallback(handle, [slot](const std::string& targetUrl, const std::string& targetFrameName) {
        if (slot->pub) {
            std::vector<std::uint8_t> payload(4 + targetUrl.size() + targetFrameName.size());
            const std::uint32_t n = pack_click_href(payload.data(), targetUrl, targetFrameName);
            slot->pub->send(kEventClickLinkHref, payload.data(), n);
        }
    });
    manager.SetOnCustomSchemeURLCallback(handle, [slot](const std::string& url, bool userGesture, bool isRedirect) {
        if (slot->pub) {
            std::vector<std::uint8_t> payload(1 + url.size());
            const std::uint32_t n = pack_click_nofollow(payload.data(), url, userGesture, isRedirect);
            slot->pub->send(kEventClickLinkNoFollow, payload.data(), n);
        }
    });
    // llcefbrowser reloads a page whose renderer died by itself -- this only makes it
    // visible, in this log and the consumer's (see kEventRenderProcessTerminated).
    manager.SetOnRenderProcessTerminatedCallback(handle, [slot, index](int status, int errorCode) {
        log_error("slot " + std::to_string(index) + ": renderer process terminated (status " +
                  std::to_string(status) + ", error " + std::to_string(errorCode) + ")");
        if (slot->pub) {
            std::uint8_t payload[8];
            const std::uint32_t n = pack_render_process_terminated(payload, std::int32_t(status), std::int32_t(errorCode));
            slot->pub->send(kEventRenderProcessTerminated, payload, n);
        }
    });
    manager.SetOnBeforeBrowseCallback(handle, [slot](const std::string& url, bool userGesture, bool isRedirect) {
        if (slot->pub) {
            std::vector<std::uint8_t> payload(1 + url.size());
            const std::uint32_t n = pack_click_nofollow(payload.data(), url, userGesture, isRedirect);
            slot->pub->send(kEventBeforeBrowse, payload.data(), n);
        }
    });
    manager.SetOnLoadErrorCallback(handle, [slot](int errorCode, const std::string& /*errorText*/, const std::string& failedUrl) {
        if (slot->pub) {
            std::vector<std::uint8_t> payload(4 + failedUrl.size());
            const std::uint32_t n = pack_load_error(payload.data(), std::uint32_t(errorCode), failedUrl);
            slot->pub->send(kEventLoadError, payload.data(), n);
        }
    });
    manager.SetOnFileDialogCallback(handle, [slot](std::int64_t dialogId, llCefFileDialogMode mode,
                                                    const std::string& /*title*/, const std::string& defaultFilePath,
                                                    const std::vector<std::string>& /*acceptFilters*/) {
        if (slot->pub) {
            std::vector<std::uint8_t> payload(12 + defaultFilePath.size());
            const std::uint32_t n = pack_file_dialog_request(payload.data(), dialogId,
                                                              static_cast<std::uint32_t>(mode), defaultFilePath);
            slot->pub->send(kEventFileDialogRequest, payload.data(), n);
        }
    });
    manager.SetOnAuthRequestCallback(handle, [slot](std::int64_t requestId, const std::string& /*originUrl*/,
                                                     const std::string& host, int /*port*/, const std::string& realm,
                                                     const std::string& /*scheme*/, bool isProxy) {
        if (slot->pub) {
            std::vector<std::uint8_t> payload(13 + host.size() + realm.size());
            const std::uint32_t n = pack_auth_request(payload.data(), requestId, host, realm, isProxy);
            slot->pub->send(kEventAuthRequest, payload.data(), n);
        }
    });

    // JS alert()/confirm()/prompt() and onbeforeunload dialogs are a griefing vector
    // (a scripted page can pop these at will) and are never shown, matching the
    // legacy media plugin's own unconditional suppression. Without a handler
    // registered at all, llCefBrowser::OnJSDialog() falls through to CEF's own
    // built-in default dialog, which behaves inconsistently for a windowless/OSR
    // browser with no real top-level window to anchor a dialog to -- confirmed via
    // a real cross-platform repro: silently dropped on Windows, but still rendered
    // (anchored to some other window) on macOS. Explicitly suppressing here is the
    // documented, platform-independent way to veto these dialogs, rather than
    // relying on each platform's undefined no-handler fallback.
    manager.SetOnJSDialogCallback(handle, [](const std::string& /*originUrl*/, llCefJSDialogType /*dialogType*/,
                                              const std::string& /*messageText*/, const std::string& /*defaultPromptText*/) {
        return true;
    });
    manager.SetOnBeforeUnloadCallback(handle, [](const std::string& /*messageText*/, bool /*isReload*/) {
        return true;
    });

    return true;
}

// Tears down this slot's real instance: the CEF browser first (DestroyBrowser
// is async -- RequestClose() now, actual close completes on a later
// DoMessageLoopWork() pump -- but safe to call and move on from immediately),
// then discards the Slot, which is what actually releases the llshmframe
// segment. Not the other order: clearing the Slot first would lose the
// handle needed to destroy the browser at all.
void free_slot(Slot& s, int index, llCefBrowserManager& manager,
                const std::string& reason, std::vector<Slot>& slots)
{
    manager.DestroyBrowser(s.cefHandle);
    std::string audio_stats;
    if (s.audioPub) {
        audio_stats = ", " + std::to_string(s.audio_seq) + " audio packets, " + std::to_string(s.audio_dropped) + " dropped";
    }
    if (s.cefAudio) {
        // DestroyBrowser() is asynchronous -- a capture callback may still fire after this.
        std::lock_guard<std::mutex> lock(s.cefAudio->mutex);
        s.cefAudio->closed = true;
        s.cefAudio->chunks.clear();
        if (s.cefAudio->droppedFrames) {
            audio_stats += " (+" + std::to_string(s.cefAudio->droppedFrames) + " frames dropped in a stall)";
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_slot_pub_mutex);
        s = Slot{};
    }
    // Logged after clearing s (which is slots[index]) so the count already
    // reflects this slot's release, matching allocate_slot()'s own log.
    log_disconnect("slot " + std::to_string(index) + " disconnected (" + reason + audio_stats + ")" +
                   active_slot_suffix(slots));
}

// action == GLFW_RELEASE (0) means button-up; anything else (GLFW_PRESS=1,
// GLFW_REPEAT=2) means button-down, matching how the consumer's own input
// packing sends GLFW's raw values straight through.
bool cef_mouse_up(std::uint8_t action) { return action == 0; }

// GLFW's own numbering: GLFW_MOUSE_BUTTON_LEFT=0, RIGHT=1, MIDDLE=2.
bool map_mouse_button(std::uint8_t glfw_button, llCefMouseButton& out)
{
    switch (glfw_button) {
        case 0: out = llCefMouseButton::Left;   return true;
        case 1: out = llCefMouseButton::Right;  return true;
        case 2: out = llCefMouseButton::Middle; return true;
        default: return false;
    }
}

#if defined(_WIN32)
// Attaches a new console to this (normally windowless) process so its colored
// diagnostics (see log_line()) become visible there too. Deliberately does NOT
// freopen stdout/stderr onto it -- that was this function's original approach, and
// it broke the Viewer's own pipe capture of this process's output (see
// llembeddedbrowser.cpp's drainProducerLogPipe()) the moment a debug console was
// also attached, since freopen severs the CRT stream from whatever it pointed at
// before, including the pipe LLProcess set up at launch. Opt-in only -- see
// run_producer()'s --console handling.
void show_debug_console()
{
    AllocConsole();

    // A freshly allocated Windows console does not interpret ANSI escape
    // codes by default, even on a VT100-capable build of Windows -- has to
    // be turned on explicitly per console.
    //
    // Can't use GetStdHandle(STD_OUTPUT_HANDLE) here: this process is
    // launched by the Viewer via LLProcess with stdout/stderr explicitly
    // redirected to a pipe (STARTF_USESTDHANDLES), and AllocConsole() does
    // not retarget an explicitly-provided standard handle to the new
    // console -- it stays pointing at that pipe, so GetConsoleMode on it
    // fails with ERROR_ACCESS_DENIED. Open the console device by name
    // instead, and keep this handle open afterwards (see g_console_out) so
    // log_line() can write the colored duplicate straight to it, rather
    // than ever touching stdout/stderr themselves.
    g_console_out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                 OPEN_EXISTING, 0, nullptr);
    DWORD mode = 0;
    if (g_console_out != INVALID_HANDLE_VALUE && GetConsoleMode(g_console_out, &mode))
    {
        SetConsoleMode(g_console_out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }

    g_console_enabled = true;
}
#else
// POSIX has no equivalent to a GUI-subsystem process starting with no
// console at all -- this process's stdio always goes wherever LLProcess
// wired it (a pipe, same as Windows' own default case), with no separate
// "attach a console" step needed. --console still means what it always
// meant: turn on ANSI color codes for a human actually watching this run
// interactively (see log_line()), just without the Windows-specific
// ceremony above to get there.
void show_debug_console()
{
    g_console_enabled = true;
}
#endif

#if defined(_WIN32)
std::filesystem::path get_exe_path()
{
    char buf[MAX_PATH + 1];
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf);
}
#elif defined(__APPLE__)
std::filesystem::path get_exe_path()
{
    char buf[PATH_MAX];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0) return {};
    // _NSGetExecutablePath itself may return a symlink (e.g. via a launcher
    // script) -- resolve it the same way GetModuleFileNameA's own result is
    // already a real, resolved path.
    std::error_code ec;
    const auto resolved = std::filesystem::canonical(buf, ec);
    return ec ? std::filesystem::path(buf) : resolved;
}
#else // Linux
std::filesystem::path get_exe_path()
{
    char buf[PATH_MAX];
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return {};
    buf[n] = '\0';
    return std::filesystem::path(buf);
}
#endif

} // namespace

// The real entry point, taking real argc/argv regardless of which OS entry
// point below actually got called -- llCefBrowserLib::ExecuteSubProcess()
// needs them to recognize CEF's own re-exec'd helper (renderer/GPU/utility)
// subprocesses.
int run_producer(int argc, char** argv)
{
    // Unbuffered, before a single byte can be logged: stdout isn't a tty here (see
    // FileParam("pipe") in llembeddedbrowser.cpp's launchProducer()), so the CRT
    // defaults to fully buffering it -- without this, log_line()'s writes would sit
    // in this process's own buffer, invisible to the Viewer's Media Monitor log panel,
    // until that buffer happened to fill or this process exited, rather than showing
    // up as each line is actually logged.
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    // Must be first, before ExecuteSubProcess() or anything else in
    // llCefBrowserLib -- a no-op on Windows/Linux, but mandatory on macOS
    // (see LoadCefLibrary()'s own comment). Missed here originally because this
    // file had never actually been run on macOS until now; the same fix was
    // already in place for llcefbrowser's own example apps and for
    // llCefBrowserHost.cpp (the macOS helper sub-process entry point).
    if (! llCefBrowserLib::LoadCefLibrary())
    {
        return 1;
    }

    int slot_count = kSlotCount;
    bool show_console = false;
    bool disable_javascript = false;
    bool disable_cookies = false;
    std::string cache_dir_arg;
    std::string proxy_server_arg;
    std::string user_agent_tag_arg;
    std::vector<std::string> chromium_switches;
    int remote_debugging_port = 0;
    const std::string kCacheDirPrefix = "--cache-dir=";
    const std::string kRemoteDebuggingPortPrefix = "--remote-debugging-port=";
    const std::string kProxyServerPrefix = "--proxy-server=";
    const std::string kUserAgentTagPrefix = "--user-agent-tag=";
    // One extra Chromium switch each, "name" or "name=value" -- see the Viewer's
    // EmbeddedBrowserExtraSwitches setting.
    const std::string kChromiumSwitchPrefix = "--chromium-switch=";
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--console") { show_console = true; continue; }
        if (arg == "--disable-javascript") { disable_javascript = true; continue; }
        if (arg == "--disable-cookies") { disable_cookies = true; continue; }
        if (arg.rfind(kCacheDirPrefix, 0) == 0) { cache_dir_arg = arg.substr(kCacheDirPrefix.size()); continue; }
        if (arg.rfind(kRemoteDebuggingPortPrefix, 0) == 0) { remote_debugging_port = std::atoi(arg.c_str() + kRemoteDebuggingPortPrefix.size()); continue; }
        if (arg.rfind(kProxyServerPrefix, 0) == 0) { proxy_server_arg = arg.substr(kProxyServerPrefix.size()); continue; }
        if (arg.rfind(kUserAgentTagPrefix, 0) == 0) { user_agent_tag_arg = arg.substr(kUserAgentTagPrefix.size()); continue; }
        if (arg.rfind(kChromiumSwitchPrefix, 0) == 0)
        {
            const std::string chromium_switch = arg.substr(kChromiumSwitchPrefix.size());
            if (!chromium_switch.empty()) chromium_switches.push_back(chromium_switch);
            continue;
        }
        slot_count = std::atoi(argv[i]);
    }
    if (slot_count <= 0) slot_count = 1;

    // Must be first: CEF re-execs this same binary for its helper
    // (renderer/GPU/utility) subprocesses, distinguished by command-line
    // flags this call recognizes. A non-negative return means this process
    // IS one of those helpers -- return immediately, do not fall through to
    // any of the producer logic below (including the console/signal setup
    // just below, which a helper subprocess has no use for).
    const int subprocess_exit = llCefBrowserLib::ExecuteSubProcess(argc, argv);
    if (subprocess_exit >= 0) return subprocess_exit;

    if (show_console) show_debug_console();

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    const std::filesystem::path exe_dir = get_exe_path().parent_path();

    // Truncates on each launch rather than appending -- this producer runs for the
    // whole Viewer session, so one run's worth of slot connects/disconnects is already
    // plenty; nobody wants this growing unbounded across every session forever.
    g_log_file.open(exe_dir / "slcefproducer_log.txt", std::ios::trunc);

    // The Viewer passes --cache-dir (see LLEmbeddedBrowser::launchProducer()) pointing
    // at the same per-user cache location the legacy CEF plugin uses, since this
    // process has no gDirUtilp of its own to compute that itself. Falls back to the
    // old exe-relative location only for a manual/dev launch with no such argument.
    const std::filesystem::path cache_dir = cache_dir_arg.empty() ? (exe_dir / "cef_profile")
                                                                   : std::filesystem::path(cache_dir_arg);

    llCefBrowserLibInitOptions init_options;
    init_options.rootCachePath       = cache_dir.string();
    init_options.logFile             = (exe_dir / "cefshm_producer_log.txt").string();

    // Matches the legacy CEF plugin's own user agent shape (see media_plugin_cef.cpp's
    // use of Dullahan's makeCompatibleUserAgentString()) -- some web properties,
    // Linden Lab's own and third-party, parse the UA string to tell desktop-Viewer-
    // embedded content apart from a standalone browser and act accordingly (e.g.
    // whether to redirect to a login page), so backward compatibility with that
    // substring's shape matters more than inventing something cleaner from scratch.
    // CefSettings.user_agent_product replaces the trailing "Chrome/<version>" token
    // Chromium's own default UA builder would otherwise use (confirmed live: the
    // previous flat "SLCefProducer/1.0" value here silently dropped that token
    // entirely, which some Chromium-sniffing sites key off). Re-including
    // "Chrome/<GetChromiumVersion()>" ourselves, after our own parenthetical tag,
    // keeps that token while still identifying this producer -- the real SL
    // version/channel/skin portion (user_agent_tag_arg) comes from the Viewer via
    // --user-agent-tag, computed the same way LLViewerMedia::getCurrentUserAgent()
    // already does for the legacy path, since this standalone process has no
    // LLVersionInfo/gSavedSettings access of its own.
    if (user_agent_tag_arg.empty())
    {
        init_options.userAgentProduct = "SLCefProducer/1.0"; // manual/dev launch with no --user-agent-tag given
    }
    else
    {
        // GetVersion() returns e.g. "1.68 (2316981)" (version + git commit hash) --
        // only the version number itself belongs in the user agent; drop the hash.
        std::string producer_version = llCefBrowserLib::GetVersion();
        const auto space_pos = producer_version.find(' ');
        if (space_pos != std::string::npos)
        {
            producer_version = producer_version.substr(0, space_pos);
        }
        init_options.userAgentProduct = "(Dullahan/SLCefProducer:" + producer_version + " - " +
            user_agent_tag_arg + ") Chrome/" + llCefBrowserLib::GetChromiumVersion();
    }

    init_options.remoteDebuggingPort = remote_debugging_port;
    // A/B TESTED AND REFUTED (2026-11-11): re-enabling this to test whether the
    // DoMessageLoopWork()/Tick() scaling-with-live-browser-count stall (up to
    // ~500ms-1s per call once ~10 instances are alive) was a consequence of
    // switching EBF off on 2026-11-10 -- it was not. With EBF back on (Maps
    // click/hover confirmed broken again, proving the toggle took effect), the
    // exact same stall pattern and magnitude still occurred at the same ~10-
    // instance threshold. The real cause is something more fundamental than
    // the repaint-driving mechanism -- see llcefproducer.cpp's phase-timing
    // instrumentation and the memory file for this investigation. Left false
    // (the shipped default) since this bought nothing and cost the Maps fix.
    if (disable_javascript)
    {
        init_options.javascript = llCefFeatureState::Disabled;
    }
    if (disable_cookies)
    {
        // Empty cookieableSchemesList (the default) + exclude-defaults means no
        // scheme is cookieable at all -- see llCefBrowserLibInitOptions.h's own
        // comment on these two fields.
        init_options.cookieableSchemesExcludeDefaults = true;
    }
    // llCefBrowserLibInitOptions::noProxyServer defaults to true (forces direct
    // connections via the "no-proxy-server" switch, ignoring even the OS/system
    // proxy config) -- left at that default, nothing here ever overrode it, so
    // this producer could never use any proxy at all, regardless of Viewer
    // settings. The legacy CEF plugin's own default behavior (an unset
    // proxy_host_port) deferred to the system proxy, not "no proxy ever" -- match
    // that here: only force no-proxy-server when BrowserProxyEnabled is
    // explicitly on with no address resolved into proxy_server_arg below (i.e.
    // never, in practice, since llembeddedbrowser.cpp only ever sends
    // --proxy-server with a real address) -- otherwise let CEF fall through to
    // the OS/system proxy by default, same as the legacy plugin did.
    init_options.noProxyServer = false;
    if (!proxy_server_arg.empty())
    {
        init_options.proxyServer = proxy_server_arg;
    }
    if (!chromium_switches.empty())
    {
        std::string joined;
        for (const std::string& chromium_switch : chromium_switches)
        {
            joined += " " + chromium_switch;
        }
        log_info("SLCefProducer: extra Chromium switches:" + joined);
        init_options.extraCommandLineSwitches = chromium_switches;
    }
#if defined(__APPLE__)
    // SLCefProducer isn't a real .app bundle (see viewer_manifest.py's own
    // comment on this) -- CEF's bundle-relative auto-detection for
    // resources/framework/sub-process path doesn't apply, so these are set
    // explicitly, same as llcefbrowser's own example apps do. Deploy layout
    // (see Darwin_x86_64_Manifest.package_finish() in viewer_manifest.py):
    //   Contents/Resources/SLCefProducer/SLCefProducer   (exe_dir, this file)
    //   Contents/Resources/Frameworks/Chromium Embedded Framework.framework
    const std::filesystem::path framework_dir =
        exe_dir.parent_path() / "Frameworks" / "Chromium Embedded Framework.framework";
    init_options.frameworkDirPath      = framework_dir.string();
    // The framework bundle ships its own resources.pak/icudtl.dat/locales
    // under Resources -- nothing loose gets deployed alongside SLCefProducer
    // itself (see viewer_manifest.py's own comment on this).
    init_options.resourcesDirPath      = (framework_dir / "Resources").string();
    init_options.mainBundlePath        = exe_dir.string();
    // Empty means "look for a bundled Helper.app" on macOS specifically
    // (unlike Windows/Linux, where empty already means "re-exec myself") --
    // SLCefProducer isn't bundled that way, so every CEF sub-process
    // (GPU/renderer/network) fails to launch at all without this set.
    init_options.browserSubprocessPath = get_exe_path().string();
#endif
    if (!llCefBrowserLib::Initialize(init_options)) {
        std::cerr << "llCefBrowserLib::Initialize failed\n";
        return 1;
    }

    if (remote_debugging_port > 0)
    {
        // Deliberately not an in-process DevTools popup (CefBrowserHost::ShowDevTools) --
        // that opens a real, GPU-composited native window, which on at least one real
        // machine tested reliably crashed/hung the renderer as soon as anything (e.g. a
        // mouse move) needed the CEF UI thread to resolve its state, taking the whole
        // producer down with it. Chrome's remote-debugging protocol serves the exact
        // same DevTools UI over HTTP instead, with no native window in this process at
        // all -- open the URL below in any desktop browser.
        log_info("SLCefProducer: remote debugging on http://localhost:" + std::to_string(remote_debugging_port));
    }

    log_info("SLCefProducer: llCefBrowser " + llCefBrowserLib::GetVersion() +
             ", CEF " + llCefBrowserLib::GetCefVersion() +
             ", Chromium " + llCefBrowserLib::GetChromiumVersion());

    // One shared browser-context cache for every browser this process
    // creates -- a subdirectory of rootCachePath, matching llCefBrowser's
    // own examples. A unique_ptr, not a plain stack object: it must be
    // explicitly destroyed (see the shutdown sequence below) strictly
    // before llCefBrowserLib::Shutdown() runs, not merely by the time
    // run_producer() returns -- a plain local's destructor would run too
    // late, after Shutdown() rather than before it.
    // Two separate cache/cookie contexts -- "Default" for 2D floater/UI media, "Prim"
    // for in-world/prim media -- so a cookie set on one (see kSetOpenIDCookie) is never
    // visible to the other. See llCefBrowserManager::CreateBrowser()'s own isUI param.
    auto manager = std::make_unique<llCefBrowserManager>((cache_dir / "Default").string(),
                                                          (cache_dir / "Prim").string());

    LLConfig view_cfg; // template for whichever index gets allocated on demand
    view_cfg.max_width  = kMaxWidth;
    view_cfg.max_height = kMaxHeight;
    // See control_cfg's own comment below for why this is cut down from LLConfig's
    // 2000ms default.
    view_cfg.stale_producer_ms = kProducerSegmentStaleMs;
    const std::uint64_t worst_case_bytes = segment_bytes(view_cfg) * std::uint64_t(slot_count);

    std::vector<Slot> slots(static_cast<std::size_t>(slot_count)); // all start unallocated (pub == nullptr)

    // See heartbeat_thread_fn()'s own comment. Never resizes/reallocates
    // `slots` after this point (fixed-size for the whole run), which is what
    // makes it safe for this thread to hold a plain reference to it for as
    // long as the process runs.
    std::thread heartbeat_thread(heartbeat_thread_fn, std::ref(slots));

    // See JsBridge's own comment. Registered once, process-wide, for the whole
    // lifetime of the producer -- unregistered explicitly before Shutdown() below.
    JsBridge jsBridge(slots);
    llCefBrowserLib::SetJavaScriptBridge(&jsBridge);

    LLConfig control_cfg;
    control_cfg.name       = kControlChannelName;
    control_cfg.max_width  = 1; // never publishes a frame, only exchanges commands
    control_cfg.max_height = 1;
    // See kProducerSegmentStaleMs's own comment (cefshm_protocol.h) -- without this, a
    // relaunch landing within LLConfig's 2000ms default of this process being killed
    // finds this segment's last heartbeat looking too fresh to reclaim and refuses to
    // start at all, confirmed live as the reason a producer's first relaunch attempt
    // after a kill routinely exits immediately.
    control_cfg.stale_producer_ms = kProducerSegmentStaleMs;

    LLStatus st{};
    auto control = LLPublisher::create(control_cfg, &st);
    if (!control) {
        std::cerr << "control channel (" << control_cfg.name << "): " << to_string(st) << "\n";
        return 1;
    }

    {
        std::ostringstream banner;
        banner << "SLCefProducer: control channel ready, up to " << slot_count
               << " concurrent view(s) (" << kChannelPrefix << "0.." << (slot_count - 1) << "), "
               << (worst_case_bytes / (1024 * 1024)) << " MiB ceiling if all " << slot_count
               << " were active at once at " << kMaxWidth << "x" << kMaxHeight << " each -- "
               << "0 committed until requested";
        log_info(banner.str());
    }

#if defined(_WIN32) || defined(__APPLE__)
    // Only for the main loop below -- not for CEF's own sub-processes, which have
    // already returned by now. See ScopedTimerResolution (Linux has no equivalent
    // mechanism yet -- not investigated).
    ScopedTimerResolution timer_resolution;
#endif

#if defined(__APPLE__)
    // TEMPORARY DIAGNOSTIC, added 2026-12-16 for the same QA frame-consistency
    // investigation -- strip this back out once resolved either way, alongside the
    // pump/tick/loop/repaint-stats logging below. pump-stats showed the ~12ms/call
    // DoMessageLoopWork() cost flat regardless of live instance count (1 vs 2) --
    // not the November OnPaint-scales-with-instances issue, something structural to
    // macOS instead. CEF's own DoMessageLoopWork() is a plain base::RunLoop::
    // RunUntilIdle() into Chromium's CFRunLoop-based UI-thread pump (Chromium's
    // base/message_loop/message_pump_mac.mm; very different from Windows' PeekMessage-
    // based pump, which is cheap to drain from any thread with no setup). This process's
    // main loop never runs an actual CFRunLoop/NSRunLoop of its own -- it's a plain
    // sleep_for(1ms) C++ loop -- and CEF's own sample apps instead drive their external
    // pump via a CFRunLoopTimer registered on a real run loop (see
    // main_message_loop_external_pump_mac.mm in CEF's own shared test code). Draining a
    // CFRunLoop-based pump from a thread with no run loop of its own may force an
    // expensive per-call fallback instead of injecting into an already-running one.
    // This one-time, do-nothing call (timeout 0, returnAfterSourceHandled true) just
    // establishes a run loop context on this thread before the main loop starts, to
    // test that theory cheaply -- if pump-stats drops substantially with this in place,
    // it confirms the theory before committing to the bigger architectural change
    // (external_message_pump=true driven by a real CFRunLoopTimer) that would require.
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true);
#endif

    LLShmCommand cmd;

    // TEMPORARY DIAGNOSTIC, added 2026-12-15 for the QA frame-rate-consistency
    // investigation -- strip this back out once that's resolved either way. Same
    // style/purpose as the 2026-11-11 phase-timing instrumentation (stripped after
    // that investigation concluded -- see project_embedded_browser_ebf_hittest_bug_
    // 2026_11_09.md), which already confirmed DoMessageLoopWork()/Tick()'s own cost
    // scales badly with live-instance count under heavy load (50ms-1000ms+ at ~9-10
    // instances). This logs a periodic summary (not a per-call line -- at normal,
    // non-churning instance counts the per-call cost is small enough that logging
    // every single one would be mostly noise) so a QA session's frame-consistency
    // tool run can be correlated, by wall-clock time, against whether tick cost and
    // its variance track live instance count even well short of the churn threshold.
    //
    // 2026-12-15 update: a first QA run at live=1-2 showed Tick() itself consistently
    // under ~5ms (mean well under 1ms) -- nowhere near the November find, which only
    // showed up at ~9-10 live instances. So at the instance counts QA actually tested,
    // Tick()'s own cost is not the bottleneck. Added two more measurements to find
    // what is: the main loop's own iteration period (tests whether sleep_for(1ms)'s
    // own cadence is jittery even with ScopedTimerResolution's 1ms timer resolution
    // applied), and the actual call-to-call interval of RequestRepaint() per slot (the
    // closest proxy to what a page-side requestAnimationFrame-based frame-consistency
    // tool actually measures -- a slot can have a cheap Tick() and STILL get an uneven
    // repaint cadence if the loop's own iteration period is jittery, or if the
    // repaint_due threshold check itself introduces beat/quantization effects).
    //
    // A follow-up run with both these measurements in place showed exactly that: Tick()
    // stayed sub-ms, but RequestRepaint()'s own interval ran ~1-1.2ms over the nominal
    // 16.667ms (60fps) target, consistently, every window -- the repaint_due check only
    // fires once per ~2ms loop iteration, so whenever the threshold is crossed, the
    // repaint doesn't fire until the next iteration notices it. A second developer
    // (Trish) found and fixed a real, independent contributor to this same symptom
    // around the same time -- see ScopedTimerResolution below, and the frame-snapshot-
    // reuse fix in llviewermedia.cpp/llembeddedbrowser.cpp -- both cherry-picked in
    // alongside this diagnostic. Re-measure with those in place before chasing the
    // repaint_due quantization effect itself any further.
    std::uint64_t  tick_log_count       = 0;
    double         tick_log_sum_ms      = 0.0;
    double         tick_log_sum_sq_ms   = 0.0;
    double         tick_log_max_ms      = 0.0;
    // 2026-12-16 addition: split tick_log's combined DoMessageLoopWork()+Tick()
    // timing into its two halves -- a macOS QA test showed tick_log itself
    // costing ~12ms/call even at live=1-2 (Windows: sub-ms at the same count),
    // and the external_message_pump 10ms-cap/autorelease-pool hypothesis this
    // was first suspected to be was ruled out by reading CEF's own source
    // (we never set that flag, so CefDoMessageLoopWork() is a plain
    // base::RunLoop::RunUntilIdle() with no such cap). This tells us which of
    // the two calls the cost is actually in before reaching for a profiler.
    std::uint64_t  pump_log_count       = 0;
    double         pump_log_sum_ms      = 0.0;
    double         pump_log_sum_sq_ms   = 0.0;
    double         pump_log_max_ms      = 0.0;
    std::uint64_t  cef_tick_log_count     = 0;
    double         cef_tick_log_sum_ms    = 0.0;
    double         cef_tick_log_sum_sq_ms = 0.0;
    double         cef_tick_log_max_ms    = 0.0;
    std::uint64_t  loop_log_count       = 0;
    double         loop_log_sum_ms      = 0.0;
    double         loop_log_sum_sq_ms   = 0.0;
    double         loop_log_max_ms      = 0.0;
    bool           loop_log_have_prev   = false;
    auto           loop_log_prev_now    = std::chrono::steady_clock::now();
    auto           tick_log_window_start = std::chrono::steady_clock::now();
    const std::chrono::milliseconds kTickLogWindow{1000};

    struct RepaintIntervalStat
    {
        bool first = true; // skip the first-ever interval for a slot: no real prior request to diff against
        std::uint64_t count = 0;
        double sum_ms = 0.0;
        double sum_sq_ms = 0.0;
        double max_ms = 0.0;
    };
    std::vector<RepaintIntervalStat> repaint_log(slots.size());

    while (g_run)
    {
        const auto now = std::chrono::steady_clock::now();

        // TEMPORARY DIAGNOSTIC (see its declaration's own comment above).
        if (loop_log_have_prev)
        {
            const double iter_ms = std::chrono::duration<double, std::milli>(now - loop_log_prev_now).count();
            ++loop_log_count;
            loop_log_sum_ms    += iter_ms;
            loop_log_sum_sq_ms += iter_ms * iter_ms;
            loop_log_max_ms    = std::max(loop_log_max_ms, iter_ms);
        }
        loop_log_have_prev = true;
        loop_log_prev_now = now;

        // Service slot requests first so a freshly-allocated slot gets a
        // chance to paint/publish within this same tick.
        while (control->receive(cmd))
        {
            if (cmd.type == kShutdownProducer) { g_run = 0; continue; }
            if (cmd.type == kSetOpenIDCookie)
            {
                std::string url, name, value, domain, path;
                bool httpOnly, secure, alsoPrimContext;
                if (unpack_openid_cookie(cmd.data.data(), cmd.data.size(), url, name, value, domain, path,
                                         httpOnly, secure, alsoPrimContext))
                {
                    manager->SetCookie(url, name, value, domain, path, httpOnly, secure, nullptr, alsoPrimContext);
                }
                continue;
            }
            if (cmd.type == kClearBrowsingData)
            {
                // Preferences > Privacy > Clear History. UI cookie store only, same
                // scope SetCookie/kSetOpenIDCookie above already use.
                manager->DeleteAllCookies(nullptr);
                continue;
            }
            if (cmd.type == kDeleteCookiesForUrl)
            {
                std::string url;
                bool alsoPrimContext;
                if (unpack_delete_cookies_for_url(cmd.data.data(), cmd.data.size(), url, alsoPrimContext))
                {
                    // Reduce url ("https://secondlife.com/") to a bare domain suffix
                    // ("secondlife.com") to sweep against below.
                    std::string domain_suffix = url;
                    auto scheme_pos = domain_suffix.find("://");
                    if (scheme_pos != std::string::npos) domain_suffix = domain_suffix.substr(scheme_pos + 3);
                    auto slash_pos = domain_suffix.find('/');
                    if (slash_pos != std::string::npos) domain_suffix = domain_suffix.substr(0, slash_pos);

                    log_info("kDeleteCookiesForUrl: sweeping cookies under *." + domain_suffix +
                             " (alsoPrimContext=" + (alsoPrimContext ? "true" : "false") + ")");

                    // DeleteCookiesForUrl(url, name="") matches cookies by exact request-host
                    // (confirmed live: a cookie stored as domain="marketplace.secondlife.com"
                    // -- no leading dot -- is deleted correctly by url="https://marketplace.
                    // secondlife.com/", but a cookie stored as domain=".secondlife.com" or
                    // ".id.secondlife.com" -- WITH a leading dot, which is how a site
                    // establishing an SSO identity across its own subdomains normally sets
                    // cookies -- is NOT matched by url="https://secondlife.com/" or
                    // "https://id.secondlife.com/", even though a real browser would send
                    // that cookie on a request to that exact host. Confirmed via a live
                    // GetCookies() dump: marketplace.secondlife.com's own "_slm_session"
                    // session cookie got deleted, but ".id.secondlife.com"'s
                    // "agni_sl_session_id" (the real cross-site SSO cookie) didn't -- so the
                    // very next marketplace page load silently re-authenticated through that
                    // still-alive SSO cookie, recreating a fresh _slm_session for the
                    // previous account before the fresh OpenID cookie (sent right after this)
                    // ever got a chance to establish the new one. Fix: enumerate every cookie
                    // and delete each one precisely by its own reported domain (stripped of
                    // any leading dot) -- sidesteps whatever matching quirk this is entirely,
                    // and this single call now also naturally covers every other
                    // *.secondlife.com subdomain (my./search./join./id.) that carries its own
                    // identity-bearing cookie, not just the handful this opcode used to be
                    // sent for individually.
                    // Raw pointer, not manager itself -- it's a unique_ptr (move-only), and
                    // this lambda outlives the current scope only asynchronously within the
                    // same producer process/lifetime, which the manager itself also spans.
                    llCefBrowserManager* manager_ptr = manager.get();
                    manager->GetCookies([manager_ptr, domain_suffix, alsoPrimContext](const std::vector<llCefCookie>& cookies)
                    {
                        for (const auto& c : cookies)
                        {
                            std::string cookie_domain = c.domain;
                            if (!cookie_domain.empty() && cookie_domain[0] == '.')
                            {
                                cookie_domain.erase(0, 1);
                            }
                            const bool exact_match = (cookie_domain == domain_suffix);
                            const bool subdomain_match = (cookie_domain.size() > domain_suffix.size()) &&
                                (cookie_domain.compare(cookie_domain.size() - domain_suffix.size(),
                                                        domain_suffix.size(), domain_suffix) == 0) &&
                                (cookie_domain[cookie_domain.size() - domain_suffix.size() - 1] == '.');
                            if (!exact_match && !subdomain_match)
                            {
                                continue;
                            }
                            const std::string precise_url =
                                (c.secure ? "https://" : "http://") + cookie_domain + c.path;
                            const std::string cookie_name = c.name;
                            manager_ptr->DeleteCookiesForUrl(precise_url, alsoPrimContext, [cookie_name, precise_url](int numDeleted)
                            {
                                log_info("kDeleteCookiesForUrl: " + cookie_name + "@" + precise_url + " -> deleted " +
                                         std::to_string(numDeleted) + " cookie(s) from UI store");
                            });
                        }
                    });
                }
                else
                {
                    log_error("kDeleteCookiesForUrl: failed to unpack payload");
                }
                continue;
            }
            if (cmd.type == kRequestVersion)
            {
                // Slot-independent equivalent of kEventVersionInfo above -- see
                // cef_version_string()'s own comment and cefshm_protocol.h.
                control->send_text(kVersionInfo, cef_version_string(), cmd.id);
                continue;
            }
            if (cmd.type != kRequestSlot) continue;

            // Defaults match the old, isUI-only payload's fallback (see
            // unpack_request_slot's own comment) -- untouched if the consumer sent
            // a short/old-format payload, or clamp-adjusted below if it sent a real
            // ceiling. Clamped to this producer's own absolute maximum (never more)
            // and its default browser size (never less -- CreateBrowser() below
            // always starts a fresh view at kDefaultWidth/kDefaultHeight regardless
            // of what was requested, so a segment smaller than that would never fit
            // even the first frame).
            bool isUI = true;
            std::uint32_t requested_max_width = kMaxWidth;
            std::uint32_t requested_max_height = kMaxHeight;
            // The payload's trailing backend and audioOnly bytes are both vestigial here
            // since the 2026-09-30 producer split -- this producer only ever talks to
            // CEF-backed consumers (see kRequestSlot's own comment in cefshm_protocol.h),
            // so both are unpacked and then ignored, not validated. CEF has no audio-only
            // slot concept at all (that's SLVlcProducer-only, see
            // llstreamingaudio_libvlc.cpp). The slot's real use is trusted as sent, not
            // re-validated against whatever URL kSetUrl later brings, since this producer
            // already extends the identical trust to kSetUrl itself (navigates to
            // whatever string arrives, zero validation).
            std::uint8_t backend_byte = 0;
            bool audio_only = false;
            bool audio_capture = false;
            unpack_request_slot(cmd.data.data(), cmd.data.size(), isUI, requested_max_width,
                                 requested_max_height, backend_byte, audio_only, audio_capture);
            LLConfig slot_cfg = view_cfg;
            slot_cfg.max_width  = std::clamp(requested_max_width,  kDefaultWidth,  kMaxWidth);
            slot_cfg.max_height = std::clamp(requested_max_height, kDefaultHeight, kMaxHeight);

            // Try every currently-free index, not just the lowest one: allocate_slot()
            // can fail for a specific index (e.g. its just-reclaimed segment hasn't
            // actually released its OS-level handle yet) without any other free index
            // being similarly stuck. Only trying the lowest free index and giving up
            // would let one bad slot jam every subsequent request in the whole
            // producer, not just requests that happen to land on that exact index.
            //
            // One full pass over every free index per attempt, not a per-index retry
            // loop: a stuck index should cost nothing beyond moving on to the next one
            // within the same pass. Only retry the whole pass, with a brief wait, if
            // every free index failed on it -- kAllocateSlotRetries/RetryInterval's own
            // comment explains why this is at this level rather than inside
            // allocate_slot() itself.
            int free_index = -1;
            for (int outer = 0; outer < kAllocateSlotRetries && free_index < 0; ++outer)
            {
                bool any_free = false;
                for (int i = 0; i < slot_count; ++i)
                {
                    if (slots[std::size_t(i)].pub) continue; // not free
                    any_free = true;
                    if (allocate_slot(slots[std::size_t(i)], i, slot_cfg, *manager, now, isUI, audio_capture, slots))
                    {
                        free_index = i;
                        break;
                    }
                }
                if (free_index < 0)
                {
                    if (!any_free) break; // no free index at all right now -- retrying won't help
                    std::this_thread::sleep_for(kAllocateSlotRetryInterval);
                }
            }

            // Right after the expensive part of this command (CreateBrowser(),
            // inside allocate_slot() above) -- see heartbeat_active_slots()'s own
            // comment for why this can't wait until the whole batch drains.
            heartbeat_active_slots(slots);

            if (free_index < 0)
            {
                control->send(kSlotUnavailable, nullptr, 0, cmd.id);
                continue;
            }

            // Reply only now that the segment and the browser both
            // demonstrably exist: this process is single-threaded, so this
            // command's own release store (below, inside send()) is
            // ordered after every write allocate_slot() just made,
            // including the new segment's own "release the magic last"
            // store -- the requesting consumer's acquire-load of this
            // reply therefore guarantees it will see a fully-initialised
            // header once it opens that segment by name.
            // The flags byte is what tells the consumer whether audio capture is actually
            // on -- it may have asked and been declined (see allocate_slot()).
            std::uint8_t payload[kSlotAssignedBytes];
            const std::uint8_t flags = slots[std::size_t(free_index)].audioPub ? kSlotFlagAudioCapture : 0;
            const std::uint32_t payload_len = pack_slot_assigned(payload, std::uint32_t(free_index), flags);
            control->send(kSlotAssigned, payload, payload_len, cmd.id);
        }

        // Unlike the per-view/per-audio publishers above, the control channel never
        // commits a frame, so without this it only ever gets ONE heartbeat -- the one
        // LLPublisher::create() stamps at creation (see llpublisher.cpp). Past
        // stale_ns (3000ms by default, see llsubscriber.cpp) past launch, LLSubscriber::producer_responsive()
        // on this channel would then read as false forever, even while this producer
        // is fully healthy and actively serving every other slot -- confirmed as the
        // cause of a regression where connectToProducer()'s switch to
        // producer_responsive() (see that function's own comment) made every tab's
        // very first connection attempt fail permanently, well past any reasonable
        // startup grace period.
        control->heartbeat();

#if defined(_WIN32)
        // CefDoMessageLoopWork() below only pumps CEF's own internal scheduled work -
        // it does NOT service the native Win32 message queue for any real (non-
        // offscreen) window CEF creates, e.g. ShowDevTools()'s popup. Every one of our
        // own browsers is windowless/OSR, so this was never needed until DevTools
        // existed: without it, that popup's queued messages (WM_PAINT, WM_MOUSEMOVE,
        // etc.) are never dispatched, and CEF's own window-creation/compositor
        // bookkeeping for it can end up waiting on state that never arrives - which
        // wedges the single CEF UI thread the next time anything else needs it (e.g.
        // dispatching a mouse-move to a completely unrelated browser), stalling this
        // whole loop, including the shm heartbeat, long enough for the consumer to
        // conclude the connection died. Windows-only: DevTools ships as Chrome
        // remote-debugging instead now (see run_producer()'s own comment on
        // --remote-debugging-port), so no real window is ever actually created any
        // more in practice, on any platform -- this is defensive scaffolding for a
        // feature this process doesn't currently use, not a live requirement. Not
        // worth inventing a Cocoa/X11 equivalent (a fundamentally different native
        // event-loop model on each) for a code path nothing exercises today.
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
#endif

        // Pumps every live browser and the resize-confirmation watchdog.
        const auto tick_start = std::chrono::steady_clock::now();
        llCefBrowserLib::DoMessageLoopWork();
        const auto pump_end = std::chrono::steady_clock::now();
        manager->Tick();
        const auto tick_end = std::chrono::steady_clock::now();
        const double pump_ms = std::chrono::duration<double, std::milli>(pump_end - tick_start).count();
        const double cef_tick_ms = std::chrono::duration<double, std::milli>(tick_end - pump_end).count();
        const double tick_ms = pump_ms + cef_tick_ms;

        ++tick_log_count;
        tick_log_sum_ms    += tick_ms;
        tick_log_sum_sq_ms += tick_ms * tick_ms;
        tick_log_max_ms    = std::max(tick_log_max_ms, tick_ms);

        ++pump_log_count;
        pump_log_sum_ms    += pump_ms;
        pump_log_sum_sq_ms += pump_ms * pump_ms;
        pump_log_max_ms    = std::max(pump_log_max_ms, pump_ms);

        ++cef_tick_log_count;
        cef_tick_log_sum_ms    += cef_tick_ms;
        cef_tick_log_sum_sq_ms += cef_tick_ms * cef_tick_ms;
        cef_tick_log_max_ms    = std::max(cef_tick_log_max_ms, cef_tick_ms);

        for (std::size_t i = 0; i < slots.size(); ++i)
        {
            Slot& s = slots[i];
            if (!s.pub) continue;

            const bool has_sub = s.pub->has_subscriber();

            if (has_sub && s.pub->command_owner_stale())
            {
                // Almost certainly a crashed consumer, not a merely-idle
                // one: reclaim now rather than waiting out the softer idle
                // grace period below.
                free_slot(s, int(i), *manager, "crashed consumer", slots);
                continue;
            }

            if (has_sub)
            {
                s.had_subscriber = true;
                s.last_active    = now;
            }
            else
            {
                if (s.had_subscriber)
                {
                    // Edge-triggered, logged the moment the viewer's own subscriber
                    // cleanly detaches -- separate from (and well before) the actual
                    // teardown below, which deliberately waits out kIdleGracePeriod
                    // in case the same consumer reconnects shortly (closing and
                    // reopening the same floater quickly reuses this browser instead
                    // of forcing a fresh navigate/reload).
                    log_disconnect("slot " + std::to_string(i) + " viewer detached (grace period running)" + active_slot_suffix(slots));
                    s.had_subscriber = false;
                }

                if (now - s.last_active >= kIdleGracePeriod)
                {
                    free_slot(s, int(i), *manager, "idle timeout", slots);
                    continue;
                }
            }

            while (s.pub->receive(cmd))
            {
                if (cmd.type == kSetRenderRate)
                {
                    // Same opcode SLVlcProducer also honours for its own slots (see
                    // cefshm_protocol.h) -- just sets Slot's own target_fps field here,
                    // read back by the repaint-request gating below. With
                    // external_begin_frame_enabled back on (2026-11-12), that gating is
                    // the real throttle again -- no direct CefBrowserHost::
                    // SetWindowlessFrameRate() call needed (that approach was tried
                    // twice while EBF was off and reverted both times, see
                    // llCefBrowserLibInitOptions::externalBeginFrameEnabled's own
                    // comment for the full history; the API itself has since been
                    // removed from llcefbrowser).
                    std::uint32_t fps;
                    std::uint8_t tier;
                    std::string url;
                    if (unpack_render_rate(cmd.data.data(), cmd.data.size(), fps, tier, url)) {
                        s.target_fps = fps;
                        // The library's begin-frame loop is what actually paints, at its own
                        // per-browser rate once started (see the RequestRepaint() call site
                        // below) -- this is what lowers it. 0 means the library's default.
                        manager->SetRepaintRate(s.cefHandle, int(fps));
                        log_priority("slot " + std::to_string(i) + " render rate: " + priority_tier_label(tier) +
                                     " (" + (fps == 0 ? std::string("unthrottled") : (std::to_string(fps) + "fps")) +
                                     ") - " + url + active_slot_suffix(slots));
                    }
                    continue;
                }

                switch (cmd.type)
                {
                case kSetUrl: {
                    const std::string url(cmd.text());
                    log_connect("slot " + std::to_string(i) + " -> " + url + active_slot_suffix(slots));
                    manager->Navigate(s.cefHandle, url);
                    break;
                }

                case kExecuteJavaScript:
                    manager->ExecuteJavaScript(s.cefHandle, std::string(cmd.text()));
                    break;


                case kMouseMove: {
                    std::int32_t x, y;
                    if (unpack_i32x2(cmd.data.data(), cmd.data.size(), x, y))
                        manager->SendMouseMoveEvent(s.cefHandle, int(x), int(y));
                    break;
                }
                case kMouseButton: {
                    std::int32_t x, y; std::uint8_t button, action, click_count;
                    llCefMouseButton mapped;
                    if (unpack_mouse_button(cmd.data.data(), cmd.data.size(), x, y, button, action, click_count) &&
                        map_mouse_button(button, mapped))
                        manager->SendMouseClickEvent(s.cefHandle, int(x), int(y), mapped, cef_mouse_up(action), int(click_count));
                    break;
                }
                case kResize: {
                    std::uint32_t w, h;
                    if (unpack_size(cmd.data.data(), cmd.data.size(), w, h) && w && h) {
                        // s.max_width/max_height, not kMaxWidth/kMaxHeight -- this slot's own
                        // segment may have been sized smaller (see kRequestSlot's own comment);
                        // clamping against the global constants here would let a resize request
                        // write past the end of what was actually allocated for it.
                        w = std::min(w, s.max_width);
                        h = std::min(h, s.max_height);
                        if (w != s.width || h != s.height) {
                            s.width  = w;
                            s.height = h;
                            manager->ResizeBrowser(s.cefHandle, int(w), int(h));
                            // Same reasoning as the CreateBrowser() call site above --
                            // see heartbeat_active_slots()'s own comment. A burst of
                            // resizes across many slots in the same pass (e.g. a window
                            // size change cascading to several UI panels at once) is
                            // just as capable of starving every other slot's heartbeat.
                            heartbeat_active_slots(slots);
                        }
                    }
                    break;
                }
                case kScrollWheel: {
                    std::int32_t x, y, deltaY;
                    if (unpack_scroll(cmd.data.data(), cmd.data.size(), x, y, deltaY)) {
                        manager->SendMouseWheelEvent(s.cefHandle, int(x), int(y), int(deltaY));
                    }
                    break;
                }
                case kKeyEvent: {
                    KeyEventType type;
                    std::uint32_t modifiers, character, unmodified_character;
                    std::int32_t windows_key_code, native_key_code;
                    bool is_system_key;
                    if (unpack_key_event(cmd.data.data(), cmd.data.size(), type, modifiers, windows_key_code,
                                          native_key_code, character, unmodified_character, is_system_key))
                    {
                        // type/modifiers are value-compatible with llCefKeyEventType/
                        // llCefKeyModifier by convention (see cefshm_protocol.h's own
                        // KeyEventType/KeyEventModifier comment) -- no per-bit translation
                        // needed here, only CEF's own enums (inside SendKeyEvent itself)
                        // ever need to change if a future CEF version renumbers them.
                        manager->SendKeyEvent(s.cefHandle, static_cast<llCefKeyEventType>(type), modifiers,
                                              windows_key_code, native_key_code, character,
                                              unmodified_character, is_system_key);
                    }
                    break;
                }
                case kSetFocus: {
                    if (!cmd.data.empty()) {
                        manager->SetFocus(s.cefHandle, cmd.data[0] != 0);
                    }
                    break;
                }
                case kSetMuted: {
                    // Applied even to a captured slot: a captured stream doesn't reach the
                    // speakers anyway (see update_cef_audio_route()), and any stream that
                    // isn't captured must still follow it.
                    if (!cmd.data.empty()) {
                        manager->SetAudioMuted(s.cefHandle, cmd.data[0] != 0);
                    }
                    break;
                }
                case kSetVolume: {
                    // Collapsed to CEF's existing binary capability -- see kSetVolume's
                    // own comment in cefshm_protocol.h. Continuous volume for CEF
                    // (JS-injection) is separate, not-yet-scoped work. Applied like
                    // kSetMuted above.
                    if (!cmd.data.empty()) {
                        manager->SetAudioMuted(s.cefHandle, cmd.data[0] == 0);
                    }
                    break;
                }
                case kSetHidden: {
                    // See kSetHidden's own comment in cefshm_protocol.h -- painting stops,
                    // audio keeps playing.
                    if (!cmd.data.empty()) {
                        const bool hidden = cmd.data[0] != 0;
                        manager->SetHidden(s.cefHandle, hidden);
                        if (hidden != s.hidden) {
                            s.hidden = hidden;
                            log_priority("slot " + std::to_string(i) + (hidden ? " hidden" : " shown") +
                                         active_slot_suffix(slots));
                        }
                    }
                    break;
                }
                case kSetPageZoom: {
                    float zoom;
                    if (unpack_f32(cmd.data.data(), cmd.data.size(), zoom)) {
                        manager->SetPageZoom(s.cefHandle, zoom);
                    }
                    break;
                }
                case kCut:
                    manager->Cut(s.cefHandle);
                    break;
                case kCopy:
                    manager->Copy(s.cefHandle);
                    break;
                case kPaste:
                    manager->Paste(s.cefHandle);
                    break;
                case kSelectAll:
                    manager->SelectAll(s.cefHandle);
                    break;
                case kGoBack:
                    manager->GoBack(s.cefHandle);
                    break;
                case kGoForward:
                    manager->GoForward(s.cefHandle);
                    break;
                case kStopLoad:
                    manager->StopLoad(s.cefHandle);
                    break;
                case kReload: {
                    if (!cmd.data.empty()) {
                        manager->Reload(s.cefHandle, cmd.data[0] != 0);
                    }
                    break;
                }
                case kSetPlaybackAction: {
                    // CEF has no native global play/pause/stop the way a LibVLC player
                    // does (see this opcode's own comment in cefshm_protocol.h and
                    // LLViewerMediaImpl::play()'s "no separate play step" comment) -- the
                    // closest equivalent for a page that's already autoplaying is muting
                    // it and pausing/resuming any <video>/<audio> elements via the same
                    // JS-injection approach already used for volume (see
                    // update_cef_audio_route() and the 2026-09-03 CEF-JS-volume work).
                    // Stop and Pause do the same thing here -- there's no separate
                    // "reset to the start" primitive worth adding for this.
                    if (!cmd.data.empty()) {
                        switch (cmd.data[0]) {
                        case 0: // Play
                            manager->SetAudioMuted(s.cefHandle, false);
                            manager->ExecuteJavaScript(s.cefHandle,
                                "document.querySelectorAll('video,audio').forEach(function(e){e.play().catch(function(){});});");
                            break;
                        case 1: // Pause
                        case 2: // Stop
                            manager->SetAudioMuted(s.cefHandle, true);
                            manager->ExecuteJavaScript(s.cefHandle,
                                "document.querySelectorAll('video,audio').forEach(function(e){e.pause();});");
                            break;
                        default: break;
                        }
                    }
                    break;
                }
                case kFileDialogResponse: {
                    std::int64_t dialogId;
                    std::vector<std::string> filePaths;
                    if (unpack_file_dialog_response(cmd.data.data(), cmd.data.size(), dialogId, filePaths)) {
                        manager->RespondToFileDialog(s.cefHandle, dialogId, filePaths);
                    }
                    break;
                }
                case kAuthResponse: {
                    std::int64_t requestId;
                    bool proceed;
                    std::string username, password;
                    if (unpack_auth_response(cmd.data.data(), cmd.data.size(), requestId, proceed, username, password)) {
                        manager->RespondToAuthRequest(s.cefHandle, requestId, proceed, username, password);
                    }
                    break;
                }
                case kRespondToQuery: {
                    std::int64_t queryId; bool success; std::int32_t errorCode; std::string response;
                    if (unpack_query_response(cmd.data.data(), cmd.data.size(), queryId, success, errorCode, response)) {
                        llCefBrowserLib::RespondToQuery(queryId, success, response, errorCode);
                    }
                    break;
                }
                default:
                    break;
                }
            }

            // Requests a fresh composite via RequestRepaint() (CefBrowserHost::
            // SendExternalBeginFrame(), since external_begin_frame_enabled is back
            // on as of 2026-11-12 -- see that field's own comment in
            // llCefBrowserLibInitOptions.h for the full history). With that mode
            // on, this call is what starts the library's begin-frame loop, which
            // then keeps repainting at the browser's own rate (see the
            // SetRepaintRate() call in the kSetRenderRate handler above, the
            // per-tier CPU/GPU-saving throttle) however often this is called.
            static constexpr std::uint32_t kUnthrottledRepaintFps = 60;
            const std::uint32_t effective_fps = (s.target_fps == 0) ? kUnthrottledRepaintFps : s.target_fps;
            const bool repaint_due =
                (now - s.last_repaint_request >= std::chrono::duration<double>(1.0 / effective_fps));
            if (repaint_due) {
                // TEMPORARY DIAGNOSTIC (see its declaration's own comment above) -- the
                // actual call-to-call interval, measured BEFORE last_repaint_request is
                // overwritten below.
                RepaintIntervalStat& rs = repaint_log[i];
                if (!rs.first)
                {
                    const double interval_ms = std::chrono::duration<double, std::milli>(now - s.last_repaint_request).count();
                    ++rs.count;
                    rs.sum_ms += interval_ms;
                    rs.sum_sq_ms += interval_ms * interval_ms;
                    rs.max_ms = std::max(rs.max_ms, interval_ms);
                }
                rs.first = false;

                s.last_repaint_request = now;
                manager->RequestRepaint(s.cefHandle);
            }

            int fw = 0, fh = 0;
            llCefRect dirty{};
            if (manager->CopyLatestFrame(s.cefHandle, s.frameBuf, fw, fh, &dirty)) {
                // The rect goes first, so it is in the consumer's ring by the time the frame
                // is visible to it -- see kEventFrameDirtyRect.
                if (!send_frame_dirty_rect(s, fw, fh, dirty)) {
                    s.pub->heartbeat(); // frames were produced, but no pixels changed
                } else if (s.pub->publish(s.frameBuf.data(), std::uint32_t(fw), std::uint32_t(fh))) {
                    s.dirty_pending    = false;
                    s.published_width  = fw;
                    s.published_height = fh;
                }
            } else {
                // publish() itself keeps the heartbeat fresh as a side effect (see
                // LLPublisher::publish()), but a mostly-static page can go several
                // seconds between real repaints -- heartbeat() is the independent signal
                // llshmframe actually intends for exactly that case, so a subscriber's
                // LLSubscriber::poll()/producer_responsive() check doesn't mistake "the
                // page just isn't repainting right now" for "the producer process died."
                s.pub->heartbeat();
            }

            if (s.audioPub) {
                s.audioPub->heartbeat(); // never commits a frame, so this is its only liveness signal
                update_cef_audio_route(s, int(i), *manager);
                pump_cef_audio(s, int(i));
            }
        }

        // TEMPORARY DIAGNOSTIC (see the tick/loop/repaint_log declarations' own
        // comment, further up) -- one consolidated periodic summary, covering the
        // whole iteration (including this iteration's own repaint_due pass above),
        // rather than three separately-timed windows.
        if (now - tick_log_window_start >= kTickLogWindow)
        {
            std::size_t live_count = 0;
            for (const Slot& s : slots) if (s.pub) ++live_count;

            const double tick_mean = tick_log_sum_ms / double(std::max<std::uint64_t>(tick_log_count, 1));
            const double tick_variance = tick_log_sum_sq_ms / double(std::max<std::uint64_t>(tick_log_count, 1)) - tick_mean * tick_mean;
            std::ostringstream tick_stats;
            tick_stats << "[tick-stats] n=" << tick_log_count << " live=" << live_count
                       << " mean=" << tick_mean << "ms stddev=" << std::sqrt(std::max(tick_variance, 0.0))
                       << "ms max=" << tick_log_max_ms << "ms";
            log_info(tick_stats.str());

            const double pump_mean = pump_log_sum_ms / double(std::max<std::uint64_t>(pump_log_count, 1));
            const double pump_variance = pump_log_sum_sq_ms / double(std::max<std::uint64_t>(pump_log_count, 1)) - pump_mean * pump_mean;
            std::ostringstream pump_stats;
            pump_stats << "[pump-stats] n=" << pump_log_count
                       << " mean=" << pump_mean << "ms stddev=" << std::sqrt(std::max(pump_variance, 0.0))
                       << "ms max=" << pump_log_max_ms << "ms";
            log_info(pump_stats.str());

            const double cef_tick_mean = cef_tick_log_sum_ms / double(std::max<std::uint64_t>(cef_tick_log_count, 1));
            const double cef_tick_variance = cef_tick_log_sum_sq_ms / double(std::max<std::uint64_t>(cef_tick_log_count, 1)) - cef_tick_mean * cef_tick_mean;
            std::ostringstream cef_tick_stats;
            cef_tick_stats << "[cef-tick-stats] n=" << cef_tick_log_count
                       << " mean=" << cef_tick_mean << "ms stddev=" << std::sqrt(std::max(cef_tick_variance, 0.0))
                       << "ms max=" << cef_tick_log_max_ms << "ms";
            log_info(cef_tick_stats.str());

            const double loop_mean = loop_log_sum_ms / double(std::max<std::uint64_t>(loop_log_count, 1));
            const double loop_variance = loop_log_sum_sq_ms / double(std::max<std::uint64_t>(loop_log_count, 1)) - loop_mean * loop_mean;
            std::ostringstream loop_stats;
            loop_stats << "[loop-stats] n=" << loop_log_count
                       << " mean=" << loop_mean << "ms stddev=" << std::sqrt(std::max(loop_variance, 0.0))
                       << "ms max=" << loop_log_max_ms << "ms";
            log_info(loop_stats.str());

            for (std::size_t i = 0; i < repaint_log.size(); ++i)
            {
                RepaintIntervalStat& rs = repaint_log[i];
                if (rs.count == 0) continue; // slot never live, or live with no repaint yet this window

                const double repaint_mean = rs.sum_ms / double(rs.count);
                const double repaint_variance = rs.sum_sq_ms / double(rs.count) - repaint_mean * repaint_mean;
                std::ostringstream repaint_stats;
                repaint_stats << "[repaint-stats] slot=" << i << " n=" << rs.count
                              << " mean=" << repaint_mean << "ms stddev=" << std::sqrt(std::max(repaint_variance, 0.0))
                              << "ms max=" << rs.max_ms << "ms";
                log_info(repaint_stats.str());

                rs.count = 0;
                rs.sum_ms = 0.0;
                rs.sum_sq_ms = 0.0;
                rs.max_ms = 0.0;
                // rs.first left alone: a slot's very next repaint after this reset still has
                // a legitimate previous request to diff against (last_repaint_request itself
                // isn't touched by this reset), unlike a slot's actual first-ever repaint.
            }

            tick_log_count = 0;
            tick_log_sum_ms = 0.0;
            tick_log_sum_sq_ms = 0.0;
            tick_log_max_ms = 0.0;
            pump_log_count = 0;
            pump_log_sum_ms = 0.0;
            pump_log_sum_sq_ms = 0.0;
            pump_log_max_ms = 0.0;
            cef_tick_log_count = 0;
            cef_tick_log_sum_ms = 0.0;
            cef_tick_log_sum_sq_ms = 0.0;
            cef_tick_log_max_ms = 0.0;
            loop_log_count = 0;
            loop_log_sum_ms = 0.0;
            loop_log_sum_sq_ms = 0.0;
            loop_log_max_ms = 0.0;
            tick_log_window_start = now;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // g_run is already false here, so heartbeat_thread_fn()'s own loop exits
    // on its own within one sleep_for(100ms) -- this just waits for that.
    heartbeat_thread.join();

    log_info("SLCefProducer: shutting down");

    manager->DestroyAll();
    // Pump a few more turns so each async close handshake finishes before
    // the manager (and its shared CefRequestContext reference) is
    // destroyed, matching llCefBrowser's own examples.
    for (int i = 0; i < 30; ++i)
        llCefBrowserLib::DoMessageLoopWork();

    manager.reset(); // must be destroyed before Shutdown(), not merely by the time run_producer() returns
    llCefBrowserLib::SetJavaScriptBridge(nullptr); // jsBridge is about to go out of scope
    llCefBrowserLib::Shutdown();
    return 0;
}

#if defined(_WIN32)
// Windowless by default (this process is launched/killed automatically by
// the Viewer every session -- a flashing console for it would be a
// regression from the legacy Dullahan/SLPlugin path, which is windowless
// too), unlike llcefshm-example's own console-mode main(). WinMain's own
// lpCmdLine is a single unsplit ANSI string missing argv[0], so instead
// forward the MSVC CRT's __argc/__argv (declared by <cstdlib>, already
// included above) -- these are populated identically to what a console
// main() would receive, regardless of which entry point the linker
// actually used, since they come from the same CRT startup code either
// way. This also means every CEF-spawned helper subprocess (which
// re-execs this exact binary on Windows/Linux) inherits the same
// windowless subsystem for free, since that's a static property of the PE
// file, not something set per-process. On macOS, CEF's sub-process model
// is different (a separate, real .app bundle per sub-process type -- see
// llcefbrowser's own src/host/llCefBrowserHost.cpp) -- this same
// executable IS the browser process there, always, and never gets
// re-exec'd for anything, so there's no windowless-subsystem concept to
// preserve at all; a plain main() below already has no console of its own
// unless one is already attached (e.g. launched from a terminal).
int APIENTRY WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    return run_producer(__argc, __argv);
}
#else
int main(int argc, char** argv)
{
    return run_producer(argc, argv);
}
#endif
