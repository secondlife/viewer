/**
 *
 * @file llvlcproducer.cpp
 * @brief SLVlcProducer: hosts real LibVLC media players on demand for two different
 *        viewer-side consumers over llshmframe -- llembeddedbrowser's own RTSP/RTMP/MMS
 *        prim media (schemes CEF cannot play at all; a normal, visual slot), and
 *        LLStreamingAudio_LibVLC's parcel/streaming-music audio (a frame-less,
 *        audio-only slot -- see Slot::isAudioOnly below). A standalone process, separate
 *        from SLCefProducer, split from the former combined SLMediaProducer 2026-09-30 for
 *        licensing reasons: the vendored libvlc package is declared GPL v2 in its own
 *        package metadata, while this project is LGPL v2.1 -- confining every use of
 *        libvlc to this one small process, reached only via IPC, keeps it out of both
 *        the main Viewer binary and any process that also links CEF.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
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

// llvlcproducer.cpp
//
// Same control-channel + on-demand-allocate + idle-teardown skeleton as the sibling
// SLCefProducer (indra/llcefproducer/llcefproducer.cpp, itself adapted from
// llcefshm-example's own src/cefshm_producer.cpp), same wire protocol (cefshm_protocol.h,
// kept in lockstep by hand across all four copies: this one, llcefproducer's own, the
// viewer's llembeddedbrowser one, and llcefshm-example's own) -- but LibVLC only, no CEF
// at all. Much simpler than SLCefProducer in one real way: libvlc needs no process-wide
// Initialize()/Shutdown() dance, no subprocess re-exec model, no native message pump --
// LibVlcTabManager's own constructor/destructor already own the one shared
// libvlc_instance_t's whole lifetime.
//
// Channel names: llvlcshm_view_0 .. llvlcshm_view_<slot_count - 1>, plus
// llvlcshm_audio_<N> for any slot granted audio capture (see kSlotFlagAudioCapture).

#include <shmframe/llshmframe.h>
#include "cefshm_protocol.h"
#include "libvlctabmanager.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h> // GetModuleFileNameA, AllocConsole, WinMain
#elif defined(__APPLE__)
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

// Set once a console is actually attached (see show_debug_console()) --
// gates whether log_*() below emit ANSI color codes at all, so output
// stays plain if it's ever redirected somewhere colors don't make sense
// (a log file, say) rather than filling it with raw escape sequences.
bool g_console_enabled = false;

// Plain-text file for these same messages -- std::cout alone goes nowhere unless
// --console is also on (a windowless process's stdio has no console to write to by
// default), so without this, slot connects/disconnects/etc. would only ever be
// visible during a session where a console happened to be up. Opened once in
// run_producer(), right after exe_dir is known. Kept separate from libvlc's own much
// more verbose internal network/demux/decode log (see LibVlcTabManager's own
// log_file_path constructor argument) so this stays easy to skim.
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

// How long a slot may sit with nobody attached before its player is
// destroyed and the index freed for reuse. Deliberately longer, and a
// separate concern, from LLPublisher::command_owner_stale()'s ~2s window:
// that one is "the previous owner almost certainly crashed," this one is
// "nobody wants this right now" -- a slot whose owner crashed is reclaimed
// immediately (see the main loop) rather than waiting out this grace period.
constexpr auto kIdleGracePeriod = std::chrono::seconds(5);

// How long a slot granted audio capture waits for the consumer to claim its audio channel
// before libvlc goes back to playing the audio itself -- see update_vlc_audio_route().
// Matches the point at which the Viewer itself starts warning that its claim is stuck.
constexpr auto kAudioClaimGrace = std::chrono::seconds(3);

// A slot this producer itself just freed can still briefly look
// "already exists" to a fresh create() for the same name: on Windows, a
// named segment only actually disappears once every process's handle to
// it is released (see LLSegment::unlink()'s own comment in llshmframe) --
// if the departing consumer's own mapping hasn't quite let go yet, this
// producer's own create()/reclaim (which already correctly sees the
// clean-shutdown marker it wrote) can still lose the race against that
// lingering handle. Retried at the kRequestSlot handler's level (one full
// pass over every free index per attempt), not per-index inside
// allocate_slot() itself -- see the sibling SLCefProducer's own identical
// comment on this same pattern for the full reasoning.
constexpr int kAllocateSlotRetries = 10;
constexpr auto kAllocateSlotRetryInterval = std::chrono::milliseconds(10);

// The default 512-byte LLConfig::max_command_bytes was sized for llshmframe's
// own demo's 3-5 byte color-name tokens; a real URL needs more headroom.
// send()/send_text() silently returns false on overflow rather than
// truncating, so this must be generous rather than exact.
constexpr std::uint32_t kMaxCommandBytes = 4096;

struct Slot
{
    std::unique_ptr<LLPublisher> pub; // null <=> this index is free
    VlcTabHandle                 vlcHandle;
    // True for a parcel/streaming-music audio slot (LLStreamingAudio_LibVLC's own IPC
    // client -- see llstreamingaudio_libvlc.cpp), false for a normal RTSP/RTMP video
    // tab. Set once at allocate_slot() time, never changes afterwards (same lifetime
    // rule as a tab's isUI/backend on the viewer side). Gates kResize (a no-op) and the
    // per-tick publish tail (always heartbeat(), never CopyLatestFrame()/publish()) --
    // see their own comments below.
    bool                          isAudioOnly = false;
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

    // Distance/priority-based publish throttle -- see kSetRenderRate's own
    // comment in cefshm_protocol.h. 0 = unthrottled. Unlike SLCefProducer,
    // there's nothing to "ask" libvlc to render on demand -- it decodes and
    // calls its own display callback on its own clock (see
    // libvlctabmanager.cpp); this just gates how often an already-decoded
    // frame gets drained and published, not decode itself. last_publish
    // default-constructs to the epoch, so a freshly throttled slot's very
    // first check always finds itself due rather than waiting a full
    // interval first.
    std::uint32_t                 target_fps = 0;
    std::chrono::steady_clock::time_point last_publish;

    // This slot's audio channel (see kAudioChannelPrefix) -- null unless the consumer asked
    // for audio capture and this producer granted it, in which case libvlc hands this
    // slot's decoded audio to LibVlcTabManager::PopAudio() instead of playing it, for as
    // long as the consumer holds (or may still be about to take) the channel's claim -- see
    // update_vlc_audio_route(). Only ever sent on from the main loop, keeping its command
    // ring single-writer as llshmframe requires.
    std::unique_ptr<LLPublisher> audioPub;
    bool                         audio_claimed = false;   // the consumer holds audioPub's claim
    bool                         audio_capturing = false; // libvlc is handing over audio, not playing it
    std::chrono::steady_clock::time_point audio_claim_deadline; // see kAudioClaimGrace
    std::vector<std::uint8_t>    audioBuf;     // one packed kAudioPacket, reused across sends
    std::vector<float>           audioSamples; // one popped block, reused across ticks
    std::uint32_t                audio_seq = 0;
    std::uint64_t                audio_dropped = 0; // packets lost to a full ring
    bool                         audio_streaming = false; // between a first packet and the next stop, for logging
};

// Creates a slot's audio channel (see kAudioChannelPrefix). Returns null on failure -- the
// caller then just declines audio capture for that slot rather than failing it outright.
std::unique_ptr<LLPublisher> create_audio_publisher(int index)
{
    LLConfig cfg;
    cfg.name              = kAudioChannelPrefix + std::to_string(index);
    cfg.max_width         = 1; // never publishes a frame, only exchanges commands
    cfg.max_height        = 1;
    cfg.command_slots     = kAudioCommandSlots;
    cfg.max_command_bytes = kAudioMaxCommandBytes;
    // See kProducerSegmentStaleMs's own comment (cefshm_protocol.h) for why this is cut
    // down from LLConfig's 2000ms default.
    cfg.stale_producer_ms = kProducerSegmentStaleMs;

    LLStatus st{};
    auto pub = LLPublisher::create(cfg, &st);
    if (!pub) {
        log_error("slot " + std::to_string(index) + " (" + cfg.name + "): " + to_string(st) +
                  " -- declining audio capture");
        return pub;
    }

    // The consumer opens this the moment kSlotAssigned arrives, often before the main
    // loop's next heartbeat -- see SLCefProducer's identical create_audio_publisher() for
    // why it must already look alive by then.
    pub->heartbeat();
    return pub;
}

// Sends interleaved audio as however many kAudioPackets it takes to stay within
// kAudioMaxCommandBytes -- libvlc hands over blocks of whatever size it decoded.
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

// Decides, as the consumer's claim on a captured slot's audio channel comes and goes,
// whether libvlc hands the audio over or plays it itself. Called once per tick, before
// pump_vlc_audio(). Capture is kept from grant time -- the claim normally lands within
// milliseconds, well before libvlc has buffered enough of a stream to produce any audio --
// but not unconditionally: the consumer claims asynchronously, with retries and no
// guarantee of success, and a claim that never landed used to leave the slot silent for
// good. Switching costs a reopen of the player (see LibVlcTabManager::SetAudioCapture()),
// so this only falls back once kAudioClaimGrace has run out, and never while the per-view
// channel has no subscriber either -- nobody is listening then, so it isn't worth
// reconnecting a stream over.
void update_vlc_audio_route(Slot& s, int index, LibVlcTabManager& vlcMgr,
                            std::chrono::steady_clock::time_point now)
{
    const bool claimed = s.audioPub->has_subscriber();
    if (claimed != s.audio_claimed) {
        s.audio_claimed = claimed;
        if (!claimed) {
            // A fresh grace period, as at grant time -- a briefly lost claim shouldn't cost
            // two player reopens (out to libvlc's own output and straight back).
            s.audio_claim_deadline = now + kAudioClaimGrace;
        }
        log_info("slot " + std::to_string(index) +
                 (claimed ? ": audio channel claimed" : ": audio channel unclaimed"));
    }

    bool capture = s.audio_capturing;
    if (claimed) {
        capture = true;
    } else if (s.pub->has_subscriber()) {
        capture = now < s.audio_claim_deadline;
    } else {
        // Nobody attached at all: the grace period starts over from whenever someone is,
        // so a consumer re-attaching to this slot gets the full window to claim again.
        s.audio_claim_deadline = now + kAudioClaimGrace;
    }
    if (capture == s.audio_capturing) {
        return;
    }

    s.audio_capturing = capture;
    vlcMgr.SetAudioCapture(s.vlcHandle, capture);
    log_info("slot " + std::to_string(index) +
             (capture ? ": the consumer plays this slot's audio now"
                      : ": audio channel not claimed -- libvlc plays this slot's audio itself"));
}

// Forwards whatever captured audio libvlc has made due since the last tick (see
// LibVlcTabManager::PopAudio()) onto this slot's audio channel. Called once per tick.
void pump_vlc_audio(Slot& s, int index, LibVlcTabManager& vlcMgr)
{
    const bool subscribed = s.audio_claimed;

    std::uint32_t frames = 0;
    std::int64_t pts_us = 0;
    while (vlcMgr.PopAudio(s.vlcHandle, s.audioSamples, frames, pts_us)) {
        if (!s.audio_streaming) {
            s.audio_streaming = true;
            log_info("slot " + std::to_string(index) + ": audio stream started, " +
                     std::to_string(LibVlcTabManager::kCaptureSampleRate) + "Hz, " +
                     std::to_string(LibVlcTabManager::kCaptureChannels) + " channel(s)");
        }
        // Still drained with nobody attached, so audio never piles up -- just not sent.
        if (subscribed) {
            send_audio(s, s.audioSamples.data(), frames, LibVlcTabManager::kCaptureSampleRate,
                       std::uint8_t(LibVlcTabManager::kCaptureChannels), pts_us);
        }
    }

    if (vlcMgr.ConsumeAudioStopped(s.vlcHandle)) {
        if (s.audio_streaming) {
            s.audio_streaming = false;
            log_info("slot " + std::to_string(index) + ": audio stream stopped (" + std::to_string(s.audio_seq) +
                     " packets sent on this slot so far)");
        }
        if (subscribed) {
            s.audioPub->send(kAudioStreamStopped);
        }
    }
}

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

// Spins up this slot's real instance: a LibVLC tab plus its llshmframe
// segment. Leaves s untouched on failure, cleaning up whichever half of the
// pair already succeeded. No media/URL yet -- the slot exists and has a
// sized frame buffer immediately, playback only starts once kSetUrl arrives
// (see the per-slot dispatch loop).
bool allocate_slot(Slot& s, int index, LLConfig cfg, LibVlcTabManager& vlcMgr,
                    std::chrono::steady_clock::time_point now, const std::vector<Slot>& slots,
                    bool audio_only, bool audio_capture)
{
    cfg.name              = kChannelPrefix + std::to_string(index);
    cfg.max_command_bytes = kMaxCommandBytes;
    if (audio_only)
    {
        // Never publishes a frame -- same 1x1 geometry the control channel itself
        // already uses (see its own "never publishes a frame, only exchanges commands"
        // comment below), so no multi-MB shared-memory segment is ever committed for a
        // pure audio stream.
        cfg.max_width  = 1;
        cfg.max_height = 1;
    }

    LLStatus st{};
    auto pub = LLPublisher::create(cfg, &st);
    if (!pub) {
        log_error("slot " + std::to_string(index) + " (" + cfg.name + "): " + to_string(st));
        return false;
    }

    // Granted whenever asked for and the audio channel could be created -- declining just
    // leaves libvlc playing this slot's audio itself, exactly as for a consumer that never
    // asked.
    std::unique_ptr<LLPublisher> audio_pub;
    if (audio_capture) {
        audio_pub = create_audio_publisher(index);
    }
    const bool capturing = (audio_pub != nullptr);

    VlcTabHandle vlcHandle = audio_only
        ? vlcMgr.CreateAudioTrack(capturing)
        : vlcMgr.CreateTab(int(kDefaultWidth), int(kDefaultHeight), int(cfg.max_width), int(cfg.max_height), capturing);
    if (!vlcHandle.IsValid()) {
        log_error("slot " + std::to_string(index) + ": LibVlcTabManager::" +
                  (audio_only ? "CreateAudioTrack" : "CreateTab") + " failed");
        return false; // pub destructs here, cleanly unlinking the segment we just made
    }

    s.pub            = std::move(pub);
    s.vlcHandle      = vlcHandle;
    s.isAudioOnly    = audio_only;
    s.width          = kDefaultWidth;
    s.height         = kDefaultHeight;
    s.max_width      = cfg.max_width;
    s.max_height     = cfg.max_height;
    s.had_subscriber = false;
    s.last_active    = now;
    s.audioPub       = std::move(audio_pub);
    s.audio_capturing = capturing;
    s.audio_claim_deadline = now + kAudioClaimGrace;

    log_connect("slot " + std::to_string(index) + " connected" + (audio_only ? " (audio-only)" : "") +
                ", ceiling " + std::to_string(cfg.max_width) + "x" + std::to_string(cfg.max_height) +
                (s.audioPub ? ", audio capture" : "") + active_slot_suffix(slots));

    // One-shot, sent before any frames: lets the consumer show which libvlc build is
    // actually in play without needing to link libvlc itself just to read its version
    // header -- mirrors SLCefProducer's own identical kEventVersionInfo send in
    // allocate_slot(). Covers both regular tabs and audio-only slots (parcel audio),
    // since both come through here.
    s.pub->send_text(kEventVersionInfo, vlcMgr.GetVersion());

    return true;
}

// Tears down this slot's real instance: the player first, then discards the
// Slot, which is what actually releases the llshmframe segment. Unlike
// SLCefProducer's own free_slot(), there's no async close handshake to wait
// out -- libvlc_media_player_stop() (inside DestroyTab()) is synchronous.
void free_slot(Slot& s, int index, LibVlcTabManager& vlcMgr,
                const std::string& reason, std::vector<Slot>& slots)
{
    std::string audio_stats;
    if (s.audioPub) {
        audio_stats = ", " + std::to_string(s.audio_seq) + " audio packets, " + std::to_string(s.audio_dropped) + " dropped";
        if (const std::uint64_t stalled = vlcMgr.GetAudioDroppedFrames(s.vlcHandle)) {
            audio_stats += " (+" + std::to_string(stalled) + " frames dropped in a stall)";
        }
    }
    vlcMgr.DestroyTab(s.vlcHandle);
    s = Slot{};
    // Logged after clearing s (which is slots[index]) so the count already
    // reflects this slot's release, matching allocate_slot()'s own log.
    log_disconnect("slot " + std::to_string(index) + " disconnected (" + reason + audio_stats + ")" +
                   active_slot_suffix(slots));
}

// action == GLFW_RELEASE (0) means button-up; anything else (GLFW_PRESS=1,
// GLFW_REPEAT=2) means button-down, matching how the consumer's own input
// packing sends GLFW's raw values straight through.
bool is_mouse_up(std::uint8_t action) { return action == 0; }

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
// point below actually got called.
int run_producer(int argc, char** argv)
{
    // Unbuffered, before a single byte can be logged: stdout isn't a tty here (see
    // FileParam("pipe") in llembeddedbrowser.cpp's launchProducer()), so the CRT
    // defaults to fully buffering it -- without this, log_line()'s writes would sit
    // in this process's own buffer, invisible to the Viewer's Media Monitor log panel,
    // until that buffer happened to fill or this process exited, rather than showing
    // up as each line is actually logged.
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    int slot_count = kSlotCount;
    bool show_console = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--console") { show_console = true; continue; }
        slot_count = std::atoi(argv[i]);
    }
    if (slot_count <= 0) slot_count = 1;

    if (show_console) show_debug_console();

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    const std::filesystem::path exe_dir = get_exe_path().parent_path();

    // Truncates on each launch rather than appending -- this producer runs for the
    // whole Viewer session, so one run's worth of slot connects/disconnects is already
    // plenty; nobody wants this growing unbounded across every session forever.
    g_log_file.open(exe_dir / "slvlcproducer_log.txt", std::ios::trunc);

    log_info("SLVlcProducer: starting");

#if defined(__APPLE__)
    // Windows' libvlc.dll auto-discovers its own sibling "plugins\" folder via the
    // OS's standard DLL search-path convention (the directory a DLL loaded from is
    // searched first) -- confirmed working there with no extra configuration. The
    // vendored libvlc.dylib/libvlccore.dylib we bundle for macOS makes no such
    // assumption on its own: without VLC_PLUGIN_PATH set, libvlc_new() can't locate
    // any of its plugins/*.dylib modules at all, which silently cripples it entirely
    // (no demux/access/logger module ever loads -- confirmed via real testing,
    // 2026-10-02: even a minimal, argument-safe libvlc_new() call with no custom
    // options at all still failed outright on macOS). Must be set before libvlc_new()
    // is ever called -- see LibVlcTabManager's own constructor just below. Not needed
    // on Linux: that platform links the SYSTEM's own installed libvlc (no bundled
    // copy, no plugins/ directory sitting next to this executable at all -- see
    // viewer_manifest.py's own Linux SLVlcProducer block), which already has its own
    // correct default plugin path compiled in; pointing VLC_PLUGIN_PATH at a
    // nonexistent local directory there would make things worse, not better.
    setenv("VLC_PLUGIN_PATH", (exe_dir / "plugins").string().c_str(), 1);
#endif

    // Owns the one shared libvlc_instance_t for the whole process (created in its
    // constructor, released in its destructor) -- no separate process-wide
    // Initialize()/Shutdown() dance the way CEF needs, and no subprocess re-exec model
    // either (libvlc has no equivalent concept). Its own log file, separate from
    // slvlcproducer_log.txt above, captures libvlc's own internal network/demux/decode
    // diagnostics -- the actual detail behind "why didn't this play," which nothing
    // else here surfaces.
    //
    // libvlc's own "logger" module opens --logfile= in append mode (confirmed via
    // real testing: this file kept growing across repeated launches within the same
    // install, never reset on its own) -- unlike slvlcproducer_log.txt above, nothing
    // here was truncating it. Delete any prior run's file first so each SLVlcProducer
    // launch starts from an empty log, same lifetime as slvlcproducer_log.txt, while
    // keeping this session's own --verbose=2 detail intact (that level was chosen
    // deliberately, see LibVlcTabManager::Impl's constructor comment -- not touched
    // here).
    const std::filesystem::path libvlc_log_path = exe_dir / "libvlc_log.txt";
    std::error_code ec;
    std::filesystem::remove(libvlc_log_path, ec); // ok if it doesn't exist yet
    LibVlcTabManager vlcMgr(libvlc_log_path.string());
    if (vlcMgr.IsReady())
    {
        // Matches llcefproducer.cpp's own startup banner, which already includes
        // its own library version -- this one never did.
        log_info("SLVlcProducer: libvlc ready, version " + vlcMgr.GetVersion());
    }
    else
    {
        // Every CreateTab()/CreateAudioTrack() call will keep silently failing for this
        // process's entire lifetime if this prints -- no RTSP/RTMP prim media and no
        // parcel audio will ever play, regardless of what the rest of this banner says.
        // See LibVlcTabManager's own constructor comment for a real case this caught.
        log_error("SLVlcProducer: libvlc_new() failed -- no LibVLC media of any kind will work this session");
    }

    LLConfig view_cfg; // template for whichever index gets allocated on demand
    view_cfg.max_width  = kMaxWidth;
    view_cfg.max_height = kMaxHeight;
    // See kProducerSegmentStaleMs's own comment (cefshm_protocol.h) for why this is cut
    // down from LLConfig's 2000ms default.
    view_cfg.stale_producer_ms = kProducerSegmentStaleMs;
    const std::uint64_t worst_case_bytes = segment_bytes(view_cfg) * std::uint64_t(slot_count);

    std::vector<Slot> slots(static_cast<std::size_t>(slot_count)); // all start unallocated (pub == nullptr)

    LLConfig control_cfg;
    control_cfg.name       = kControlChannelName;
    control_cfg.max_width  = 1; // never publishes a frame, only exchanges commands
    control_cfg.max_height = 1;
    // See kProducerSegmentStaleMs's own comment (cefshm_protocol.h) -- without this, a
    // relaunch landing within LLConfig's 2000ms default of this process being killed
    // finds this segment's last heartbeat looking too fresh to reclaim and refuses to
    // start at all, confirmed live (on SLCefProducer, same architecture) as the reason a
    // producer's first relaunch attempt after a kill routinely exits immediately.
    control_cfg.stale_producer_ms = kProducerSegmentStaleMs;

    LLStatus st{};
    auto control = LLPublisher::create(control_cfg, &st);
    if (!control) {
        std::cerr << "control channel (" << control_cfg.name << "): " << to_string(st) << "\n";
        return 1;
    }

    {
        std::ostringstream banner;
        banner << "SLVlcProducer: control channel ready, up to " << slot_count
               << " concurrent view(s) (" << kChannelPrefix << "0.." << (slot_count - 1) << "), "
               << (worst_case_bytes / (1024 * 1024)) << " MiB ceiling if all " << slot_count
               << " were active at once at " << kMaxWidth << "x" << kMaxHeight << " each -- "
               << "0 committed until requested";
        log_info(banner.str());
    }

#if defined(_WIN32) || defined(__APPLE__)
    // For the main loop below. See ScopedTimerResolution (Linux has no equivalent
    // mechanism yet -- not investigated).
    ScopedTimerResolution timer_resolution;
#endif

    LLShmCommand cmd;

    while (g_run)
    {
        const auto now = std::chrono::steady_clock::now();

        // Service slot requests first so a freshly-allocated slot gets a
        // chance to publish within this same tick.
        while (control->receive(cmd))
        {
            if (cmd.type == kShutdownProducer) { g_run = 0; continue; }
            if (cmd.type == kRequestVersion)
            {
                // Slot-independent equivalent of kEventVersionInfo's own libvlc_get_version()
                // string (see allocate_slot()'s own comment and cefshm_protocol.h) -- this is
                // the one that actually matters for this producer (see kRequestVersion's own
                // comment there): unlike SLCefProducer's login-screen slot, nothing creates a
                // LibVLC slot automatically at startup. No reply at all if libvlc itself never
                // came up -- same as a producer too old to know this opcode, it just leaves the
                // Viewer's request to time out and fall back to the per-slot path, which will
                // keep failing too in that case anyway.
                if (vlcMgr.IsReady())
                {
                    control->send_text(kVersionInfo, vlcMgr.GetVersion(), cmd.id);
                }
                continue;
            }
            if (cmd.type != kRequestSlot) continue;

            // Defaults match the old, isUI-only payload's fallback (see
            // unpack_request_slot's own comment) -- untouched if the consumer sent
            // a short/old-format payload, or clamp-adjusted below if it sent a real
            // ceiling. Clamped to this producer's own absolute maximum (never more)
            // and its default player size (never less -- CreateTab() below always
            // starts a fresh tab at kDefaultWidth/kDefaultHeight regardless of what
            // was requested, so a segment smaller than that would never fit even the
            // first frame). isUI and the trailing backend byte are both unpacked
            // (the wire format is shared with SLCefProducer) but unused here -- isUI
            // only ever selected between CEF's two CefRequestContexts, which libvlc
            // has no equivalent of at all; backend is vestigial since the 2026-09-30
            // producer split (see kRequestSlot's own comment in cefshm_protocol.h).
            bool isUI = true;
            std::uint32_t requested_max_width = kMaxWidth;
            std::uint32_t requested_max_height = kMaxHeight;
            std::uint8_t backend_byte = 0;
            bool audio_only = false;
            bool audio_capture = false;
            unpack_request_slot(cmd.data.data(), cmd.data.size(), isUI, requested_max_width,
                                 requested_max_height, backend_byte, audio_only, audio_capture);
            // An audio-only request's max_width/max_height are irrelevant -- allocate_slot()
            // always overrides them to 1x1 for that case -- so skip the clamp entirely rather
            // than clamping numbers that are about to be thrown away anyway.
            LLConfig slot_cfg = view_cfg;
            if (!audio_only)
            {
                slot_cfg.max_width  = std::clamp(requested_max_width,  kDefaultWidth,  kMaxWidth);
                slot_cfg.max_height = std::clamp(requested_max_height, kDefaultHeight, kMaxHeight);
            }

            // Try every currently-free index, not just the lowest one -- see the
            // sibling SLCefProducer's own identical comment on this same pattern for
            // the full reasoning.
            int free_index = -1;
            for (int outer = 0; outer < kAllocateSlotRetries && free_index < 0; ++outer)
            {
                bool any_free = false;
                for (int i = 0; i < slot_count; ++i)
                {
                    if (slots[std::size_t(i)].pub) continue; // not free
                    any_free = true;
                    if (allocate_slot(slots[std::size_t(i)], i, slot_cfg, vlcMgr, now, slots, audio_only, audio_capture))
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

            if (free_index < 0)
            {
                control->send(kSlotUnavailable, nullptr, 0, cmd.id);
                continue;
            }

            // Reply only now that the segment and the player both demonstrably
            // exist -- see the sibling SLCefProducer's own identical comment on the
            // memory-ordering reasoning for why this is safe without an explicit
            // fence.
            // The flags byte is what tells the consumer whether audio capture is actually
            // on -- it may have asked and been declined (see allocate_slot()).
            std::uint8_t payload[kSlotAssignedBytes];
            const std::uint8_t flags = slots[std::size_t(free_index)].audioPub ? kSlotFlagAudioCapture : 0;
            const std::uint32_t payload_len = pack_slot_assigned(payload, std::uint32_t(free_index), flags);
            control->send(kSlotAssigned, payload, payload_len, cmd.id);
        }

        // Unlike the per-view/per-audio publishers below, the control channel never
        // commits a frame, so without this it only ever gets ONE heartbeat -- the one
        // LLPublisher::create() stamps at creation (see llpublisher.cpp). Past
        // stale_ns (500ms by default) past launch, LLSubscriber::producer_responsive()
        // on this channel would then read as false forever, even while this producer
        // is fully healthy and actively serving every other slot -- confirmed as the
        // cause of a regression where connectToProducer()'s switch to
        // producer_responsive() (see that function's own comment in
        // llembeddedbrowser.cpp) made every tab's very first connection attempt fail
        // permanently, well past any reasonable startup grace period.
        control->heartbeat();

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
                free_slot(s, int(i), vlcMgr, "crashed consumer", slots);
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
                    // in case the same consumer reconnects shortly.
                    log_disconnect("slot " + std::to_string(i) + " viewer detached (grace period running)" + active_slot_suffix(slots));
                    s.had_subscriber = false;
                }

                if (now - s.last_active >= kIdleGracePeriod)
                {
                    free_slot(s, int(i), vlcMgr, "idle timeout", slots);
                    continue;
                }
            }

            while (s.pub->receive(cmd))
            {
                if (cmd.type == kSetRenderRate)
                {
                    // Same opcode SLCefProducer also honours for its own slots (see
                    // cefshm_protocol.h) -- just sets Slot's own target_fps field here,
                    // read back by the publish tail below.
                    std::uint32_t fps;
                    std::uint8_t tier;
                    std::string url;
                    if (unpack_render_rate(cmd.data.data(), cmd.data.size(), fps, tier, url)) {
                        s.target_fps = fps;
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
                    vlcMgr.Open(s.vlcHandle, url);
                    break;
                }
                case kResize: {
                    if (s.isAudioOnly) break; // no video geometry -- never sent by the audio client, defensive no-op if it ever is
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
                            vlcMgr.Resize(s.vlcHandle, int(w), int(h));
                        }
                    }
                    break;
                }
                case kSetVolume: {
                    // Always recorded -- LibVlcTabManager only applies it while libvlc is
                    // playing the audio itself; a capturing player stays at 100%, since the
                    // consumer's own gain is the volume control (see kSlotFlagAudioCapture).
                    if (!cmd.data.empty()) vlcMgr.SetVolume(s.vlcHandle, int(cmd.data[0]));
                    break;
                }
                case kSetMuted: {
                    // Maps to volume 0/100 -- see kSetMuted's own comment in
                    // cefshm_protocol.h on why this is honoured here too. Recorded/applied
                    // like kSetVolume above.
                    if (!cmd.data.empty()) vlcMgr.SetVolume(s.vlcHandle, cmd.data[0] != 0 ? 0 : 100);
                    break;
                }
                case kMouseButton: {
                    // Click-to-pause/resume: the consumer sends this uniformly regardless of
                    // backend (see LLViewerMediaImpl::mouseDown/mouseUp), so this just picks
                    // out the one gesture that's meaningful here -- a completed left-button
                    // click -- and ignores the rest (move/drag, other buttons).
                    std::int32_t x, y; std::uint8_t button, action, click_count;
                    if (unpack_mouse_button(cmd.data.data(), cmd.data.size(), x, y, button, action, click_count) &&
                        button == 0 && is_mouse_up(action))
                    {
                        vlcMgr.TogglePlayPause(s.vlcHandle);
                    }
                    break;
                }
                case kSetPlaybackAction: {
                    // Explicit Play/Pause/Stop from LLPanelPrimMediaControls' own buttons --
                    // see kSetPlaybackAction's own comment in cefshm_protocol.h for why this
                    // is separate from kMouseButton's click-to-pause toggle above.
                    if (!cmd.data.empty()) {
                        switch (cmd.data[0]) {
                        case 0: vlcMgr.Play(s.vlcHandle); break;
                        case 1: vlcMgr.Pause(s.vlcHandle); break;
                        case 2: vlcMgr.Stop(s.vlcHandle); break;
                        default: break;
                        }
                    }
                    break;
                }
                default:
                    // No LibVLC equivalent: kExecuteJavaScript, kMouseMove, kScrollWheel,
                    // kKeyEvent, kSetFocus, kCut/Copy/Paste, kGoBack/Forward, kStopLoad,
                    // kReload, kSetPageZoom, kFileDialogResponse -- silent no-op, not an
                    // error, since a caller may send these uniformly regardless of backend.
                    break;
                }
            }

            // No SendExternalBeginFrame equivalent -- nothing to "ask" libvlc to render
            // on demand, it decodes and calls its own display callback on its own clock
            // (see libvlctabmanager.cpp). The throttle point is "how often do we bother
            // draining and publishing whatever's already been decoded" -- decode itself
            // is unthrottled on libvlc's own thread either way, an explicit, accepted
            // tradeoff (CPU cost of decoding isn't reduced, only shm-publish/network cost
            // is). A throttled slot naturally drops undelivered intermediate frames
            // rather than queuing them, since the display callback just overwrites the
            // one dirty-flag/buffer.
            if (s.isAudioOnly) {
                // Never publishes a frame -- same pattern the control channel itself
                // already uses (see its own 1x1 config above) -- just keep the
                // heartbeat alive so this slot isn't mistaken for idle/crashed.
                s.pub->heartbeat();
            } else {
                const bool publish_due = (s.target_fps == 0) ||
                    (now - s.last_publish >= std::chrono::duration<double>(1.0 / s.target_fps));
                if (publish_due) {
                    s.last_publish = now;
                    int fw = 0, fh = 0;
                    if (vlcMgr.CopyLatestFrame(s.vlcHandle, s.frameBuf, fw, fh)) {
                        s.pub->publish(s.frameBuf.data(), std::uint32_t(fw), std::uint32_t(fh));
                    } else {
                        s.pub->heartbeat();
                    }
                } else {
                    s.pub->heartbeat();
                }
            }

            // Mirrors kEventLoadStart/kEventLoadEnd's own CEF call sites in the sibling
            // SLCefProducer -- both opcodes already exist and already work, reused as-is
            // here rather than inventing new wire surface. Drained once per tick rather
            // than pushed synchronously from libvlc's own event-manager thread -- see
            // libvlctabmanager.h's own comment on why.
            if (vlcMgr.ConsumeLoadStart(s.vlcHandle)) {
                s.pub->send(kEventLoadStart);
            }
            int load_end_status = 0;
            if (vlcMgr.ConsumeLoadEnd(s.vlcHandle, load_end_status)) {
                std::uint8_t payload[4];
                pack_u32(payload, std::uint32_t(load_end_status));
                s.pub->send(kEventLoadEnd, payload, 4);
            }
            bool now_playing = false;
            if (vlcMgr.ConsumePlaybackStateChange(s.vlcHandle, now_playing)) {
                std::uint8_t payload[1] = { now_playing ? std::uint8_t(1) : std::uint8_t(0) };
                s.pub->send(kEventPlaybackStateChanged, payload, 1);
            }

            if (s.audioPub) {
                s.audioPub->heartbeat(); // never commits a frame, so this is its only liveness signal
                update_vlc_audio_route(s, int(i), vlcMgr, now);
                pump_vlc_audio(s, int(i), vlcMgr);
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    log_info("SLVlcProducer: shutting down");
    vlcMgr.DestroyAll();
    return 0;
}

#if defined(_WIN32)
// Windowless by default (this process is launched/killed automatically by the Viewer
// every session), matching the sibling SLCefProducer's own identical convention.
// WinMain's own lpCmdLine is a single unsplit ANSI string missing argv[0], so instead
// forward the MSVC CRT's __argc/__argv (declared by <cstdlib>, already included above)
// -- these are populated identically to what a console main() would receive, regardless
// of which entry point the linker actually used, since they come from the same CRT
// startup code either way.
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
