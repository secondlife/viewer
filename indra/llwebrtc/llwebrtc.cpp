/**
 * @file llwebrtc.cpp
 * @brief WebRTC interface implementation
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

#include "llwebrtc_impl.h"
#include <algorithm>
#include <chrono>
#include <future>
#include <thread>
#include <string.h>
#include "api/audio/create_audio_device_module.h"
#include "api/audio_codecs/audio_decoder_factory.h"
#include "api/audio_codecs/audio_encoder_factory.h"
#include "api/audio_codecs/builtin_audio_decoder_factory.h"
#include "api/audio_codecs/builtin_audio_encoder_factory.h"
#include "api/audio/builtin_audio_processing_builder.h"
#include "api/media_stream_interface.h"
#include "api/media_stream_track.h"
#include "modules/audio_processing/audio_buffer.h"
#include "modules/audio_mixer/audio_mixer_impl.h"
#include "api/environment/environment_factory.h"

namespace llwebrtc
{
#if WEBRTC_WIN
static int16_t PLAYOUT_DEVICE_DEFAULT = webrtc::AudioDeviceModule::kDefaultDevice;
static int16_t RECORD_DEVICE_DEFAULT  = webrtc::AudioDeviceModule::kDefaultDevice;
#else
static int16_t PLAYOUT_DEVICE_DEFAULT = 0;
static int16_t RECORD_DEVICE_DEFAULT  = 0;
#endif

constexpr int32_t MIC_CAPTURE_STOP_DELAY_MS = 40;


//
// LLWebRTCAudioTransport implementation
//

LLWebRTCAudioTransport::LLWebRTCAudioTransport() : mMicrophoneEnergy(0.0)
{
    memset(mSumVector, 0, sizeof(mSumVector));
}

void LLWebRTCAudioTransport::SetEngineTransport(webrtc::AudioTransport* t)
{
    engine_.store(t, std::memory_order_release);
}

int32_t LLWebRTCAudioTransport::RecordedDataIsAvailable(const void* audio_data,
                                                        size_t      number_of_frames,
                                                        size_t      bytes_per_frame,
                                                        size_t      number_of_channels,
                                                        uint32_t    samples_per_sec,
                                                        uint32_t    total_delay_ms,
                                                        int32_t     clock_drift,
                                                        uint32_t    current_mic_level,
                                                        bool        key_pressed,
                                                        uint32_t&   new_mic_level)
{
    auto* engine = engine_.load(std::memory_order_acquire);

    // 1) Deliver to engine (authoritative).
    int32_t ret = 0;
    if (engine)
    {
        ret = engine->RecordedDataIsAvailable(audio_data,
                                              number_of_frames,
                                              bytes_per_frame,
                                              number_of_channels,
                                              samples_per_sec,
                                              total_delay_ms,
                                              clock_drift,
                                              current_mic_level,
                                              key_pressed,
                                              new_mic_level);
    }

    // 2) Calculate energy for microphone level monitoring
    // calculate the energy
    float        energy  = 0;
    const short *samples = (const short *) audio_data;

    for (size_t index = 0; index < number_of_frames * number_of_channels; index++)
    {
        float sample = (static_cast<float>(samples[index]) / (float) 32767);
        energy += sample * sample;
    }
    float gain = mGain.load(std::memory_order_relaxed);
    energy     = energy * gain * gain;
    // smooth it.
    size_t buffer_size = sizeof(mSumVector) / sizeof(mSumVector[0]);
    float  totalSum    = 0;
    int    i;
    for (i = 0; i < (buffer_size - 1); i++)
    {
        mSumVector[i] = mSumVector[i + 1];
        totalSum += mSumVector[i];
    }
    mSumVector[i] = energy;
    totalSum += energy;
    mMicrophoneEnergy = std::sqrt(totalSum / (number_of_frames * number_of_channels * buffer_size));

    return ret;
}

int32_t LLWebRTCAudioTransport::NeedMorePlayData(size_t   number_of_frames,
                                                 size_t   bytes_per_frame,
                                                 size_t   number_of_channels,
                                                 uint32_t samples_per_sec,
                                                 void*    audio_data,
                                                 size_t&  number_of_samples_out,
                                                 int64_t* elapsed_time_ms,
                                                 int64_t* ntp_time_ms)
{
    auto* engine = engine_.load(std::memory_order_acquire);
    if (!engine)
    {
        // No engine sink; output silence to be safe.
        // bytes_per_frame already accounts for all channels, so do not multiply
        // by number_of_channels again (that would overrun the playout buffer).
        const size_t bytes = number_of_frames * bytes_per_frame;
        memset(audio_data, 0, bytes);
        number_of_samples_out = bytes_per_frame;
        return 0;
    }

    // Only the engine should fill the buffer.
    return engine->NeedMorePlayData(number_of_frames,
                                    bytes_per_frame,
                                    number_of_channels,
                                    samples_per_sec,
                                    audio_data,
                                    number_of_samples_out,
                                    elapsed_time_ms,
                                    ntp_time_ms);
}

void LLWebRTCAudioTransport::PullRenderData(int      bits_per_sample,
                                            int      sample_rate,
                                            size_t   number_of_channels,
                                            size_t   number_of_frames,
                                            void*    audio_data,
                                            int64_t* elapsed_time_ms,
                                            int64_t* ntp_time_ms)
{
    auto* engine = engine_.load(std::memory_order_acquire);

    if (engine)
    {
        engine
            ->PullRenderData(bits_per_sample, sample_rate, number_of_channels, number_of_frames, audio_data, elapsed_time_ms, ntp_time_ms);
    }
}

LLCustomProcessor::LLCustomProcessor(LLCustomProcessorStatePtr state) : mSampleRateHz(0), mNumChannels(0), mState(state)
{
    memset(mSumVector, 0, sizeof(mSumVector));
}

void LLCustomProcessor::Initialize(int sample_rate_hz, int num_channels)
{
    mSampleRateHz = sample_rate_hz;
    mNumChannels  = num_channels;
    memset(mSumVector, 0, sizeof(mSumVector));
}

void LLCustomProcessor::Process(webrtc::AudioBuffer *audio)
{
    if (audio->num_channels() < 1 || audio->num_frames() < 480)
    {
        return;
    }

    // calculate the energy

    float desired_gain = mState->getGain();
    if (mState->getDirty())
    {
        // We'll delay ramping by 30ms in order to clear out buffers that may
        // have had content before muting.  And for the last 20ms, we'll ramp
        // down or up smoothly.
        mRampFrames = 5;

        // we've changed our desired gain, so set the incremental
        // gain change so that we smoothly step over 20ms
        mGainStep = (desired_gain - mCurrentGain) / (mSampleRateHz / 50);
    }

    if (mRampFrames)
    {
        if (mRampFrames-- > 2)
        {
            // don't change the gain if we're still in the 'don't move' phase
            mGainStep = 0.0f;
        }
    }
    else
    {
        // We've ramped all the way down, so don't step the gain any more and
        // just maintaint he current gain.
        mGainStep = 0.0f;
        mCurrentGain = desired_gain;
    }

    float energy       = 0;

    auto chans = audio->channels();
    for (size_t ch = 0; ch < audio->num_channels(); ch++)
    {
        float* frame_samples = chans[ch];
        float  gain          = mCurrentGain;
        for (size_t index = 0; index < audio->num_frames(); index++)
        {
            float sample         = frame_samples[index];
            sample               = sample * gain;    // apply gain
            frame_samples[index] = sample;        // write processed sample back to buffer.
            energy += sample * sample;
            gain += mGainStep;
        }
    }
    mCurrentGain += audio->num_frames() * mGainStep;

    // smooth it.
    size_t buffer_size = sizeof(mSumVector) / sizeof(mSumVector[0]);
    float  totalSum    = 0;
    int    i;
    for (i = 0; i < (buffer_size - 1); i++)
    {
        mSumVector[i] = mSumVector[i + 1];
        totalSum += mSumVector[i];
    }
    mSumVector[i] = energy;
    totalSum += energy;
    mState->setMicrophoneEnergy(std::sqrt(totalSum / (audio->num_channels() * audio->num_frames() * buffer_size)));
}


//
// LLWebRTCImpl implementation
//

void LLWebRTCAudioDeviceModule::SetTuning(bool tuning, bool mute, AudioCategory category)
{
    tuning_ = tuning;
    if (tuning)
    {
        // Ensure capture is running so the mic-level meter works, and stop rendering
        // the call while tuning.  The recording calls are no-ops if capture is already
        // active (it may not be, with "stop capture while muted" enabled), in which
        // case it keeps its existing category; setTuningMode reconciles on exit.
        inner_->InitMicrophone();
        InitRecordingAs(category);
        inner_->StartRecording();
        inner_->StopPlayout();
    }
    // On exit, capture is left running here; with "stop capture while muted" the
    // caller (setTuningMode) stops it again if we're muted or have no connection.
    // Playout is restored by the caller via workerOpenPlayout(), keeping it gated
    // on there being a connection to render.
}

//
// LLWebRTCImpl implementation
//

LLWebRTCImpl::LLWebRTCImpl(LLWebRTCLogCallback* logCallback) :
    mEnv(webrtc::CreateEnvironment(webrtc::CreateDefaultTaskQueueFactory())),
    mLogSink(new LLWebRTCLogSink(logCallback)),
    mPeerCustomProcessor(nullptr),
    mMute(true),
    mVoiceEnabled(false),
    mTuningMode(false),
    mDevicesDeploying(0),
    mTerminating(false),
    mGain(0.0f),
    mBuiltinNS(false),
    mBuiltinAGC(false),
    mBuiltinAEC(false)
{
}

void LLWebRTCImpl::init()
{
    webrtc::InitializeSSL();

    // Normal logging is rather spammy, so turn it off.
    webrtc::LogMessage::LogToDebug(webrtc::LS_NONE);
    webrtc::LogMessage::SetLogToStderr(true);
    webrtc::LogMessage::AddLogToStream(mLogSink, webrtc::LS_VERBOSE);

    // Create the native threads.
    mNetworkThread = webrtc::Thread::CreateWithSocketServer();
    mNetworkThread->SetName("WebRTCNetworkThread", nullptr);
    mNetworkThread->Start();
    mWorkerThread = webrtc::Thread::Create();
    mWorkerThread->SetName("WebRTCWorkerThread", nullptr);
    mWorkerThread->Start();
    mSignalingThread = webrtc::Thread::Create();
    mSignalingThread->SetName("WebRTCSignalingThread", nullptr);
    mSignalingThread->Start();

    mWorkerThread->BlockingCall(
        [this]()
        {
            webrtc::scoped_refptr<webrtc::AudioDeviceModule> realADM =
                webrtc::CreateAudioDeviceModule(mEnv, webrtc::AudioDeviceModule::AudioLayer::kPlatformDefaultAudio);
            if (!realADM || realADM->Init() != 0)
            {
                // No usable audio system (on Linux, no PulseAudio or ALSA
                // device).  webrtc treats an ADM that won't initialize as
                // fatal when it builds the voice engine, so carry on with
                // no audio devices rather than crashing.
                RTC_LOG(LS_WARNING) << "Failed to initialize the platform audio device module; continuing without audio devices";
                realADM = webrtc::CreateAudioDeviceModule(mEnv, webrtc::AudioDeviceModule::AudioLayer::kDummyAudio);
            }
            mDeviceModule = webrtc::make_ref_counted<LLWebRTCAudioDeviceModule>(realADM);
            mDeviceModule->SetObserver(this);
            mDeviceModule->Init();

            mBuiltinNS = mDeviceModule->BuiltInNSIsAvailable();
            mBuiltinAEC = mDeviceModule->BuiltInAECIsAvailable();
            mBuiltinAGC = mDeviceModule->BuiltInAGCIsAvailable();
            // All audio processing is done by WebRTC's software APM (configured
            // below); make sure the hardware processors stay off.
            workerDisableBuiltInAudioProcessing();
        });

    // The custom processor allows us to retrieve audio data (and levels)
    // from after other audio processing such as AEC, AGC, etc.
    mPeerCustomProcessor = std::make_shared<LLCustomProcessorState>();
    webrtc::BuiltinAudioProcessingBuilder apb;
    apb.SetCapturePostProcessing(std::make_unique<LLCustomProcessor>(mPeerCustomProcessor));
    mAudioProcessingModule = apb.Build(webrtc::CreateEnvironment());

    // Initial software-APM state, matching setAudioConfig() so there's no
    // window where processing differs before the viewer's first config call.
    // All processing is done here in software (the hardware AEC/AGC/NS is kept
    // disabled), so enable echo cancellation from the very first frame.
    webrtc::AudioProcessing::Config apm_config;
    apm_config.echo_canceller.enabled                    = true;
    apm_config.echo_canceller.mobile_mode                = false;
    apm_config.gain_controller1.enabled                  = false;
    apm_config.gain_controller2.enabled                  = true;
    apm_config.gain_controller2.adaptive_digital.enabled = true; // auto-level speech
    apm_config.high_pass_filter.enabled                  = true;
    apm_config.noise_suppression.enabled                 = true;
    apm_config.noise_suppression.level                   = webrtc::AudioProcessing::Config::NoiseSuppression::kVeryHigh;
    apm_config.transient_suppression.enabled             = true;
    apm_config.pipeline.multi_channel_render             = true;
    apm_config.pipeline.multi_channel_capture            = true;

    mAudioProcessingModule->ApplyConfig(apm_config);

    webrtc::ProcessingConfig processing_config;

    processing_config.input_stream().set_num_channels(2);
    processing_config.input_stream().set_sample_rate_hz(48000);
    processing_config.output_stream().set_num_channels(2);
    processing_config.output_stream().set_sample_rate_hz(48000);
    processing_config.reverse_input_stream().set_num_channels(2);
    processing_config.reverse_input_stream().set_sample_rate_hz(48000);
    processing_config.reverse_output_stream().set_num_channels(2);
    processing_config.reverse_output_stream().set_sample_rate_hz(48000);

    mAudioProcessingModule->Initialize(processing_config);

    mPeerConnectionFactory = webrtc::CreatePeerConnectionFactory(mNetworkThread.get(),
                                                                 mWorkerThread.get(),
                                                                 mSignalingThread.get(),
                                                                 mDeviceModule,
                                                                 webrtc::CreateBuiltinAudioEncoderFactory(),
                                                                 webrtc::CreateBuiltinAudioDecoderFactory(),
                                                                 nullptr /* video_encoder_factory */,
                                                                 nullptr /* video_decoder_factory */,
                                                                 nullptr /* audio_mixer */,
                                                                 mAudioProcessingModule);
    mWorkerThread->PostTask(
        [this]()
        {
            if (mDeviceModule)
            {
                updateDevices();
            }
        });

}

bool LLWebRTCImpl::terminate()
{
    // Run all blocking WebRTC shutdown calls on a separate thread so that a
    // hung BlockingCall cannot block the viewer shutdown indefinitely.
    // Webrtc is not mission critical, we need to save personal data.
    auto done_promise = std::make_shared<std::promise<void> >();
    std::future<void> done_future = done_promise->get_future();

    // Prevents device-deploy code from queuing more work on mWorkerThread/mDeviceModule,
    // avoiding races when those members are moved to the shutdown thread below. See #6452.
    mTerminating = true;

    // Hand ownership of the connections to the shutdown thread.  Nothing on
    // this thread may touch them afterwards -- in the timeout case below the
    // shutdown thread is detached and may still be working through them.
    std::vector<webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl>> connections;
    connections.swap(mPeerConnections);

    // Every BlockingCall into the webrtc threads must happen on shutdown_thread,
    // under the timeout below, never directly on this thread. The worker thread
    // can be stuck inside the platform audio API for a long time (e.g. on macOS,
    // stopping/terminating a Bluetooth device that vanished because Bluetooth was
    // switched off blocks in CoreAudio, see #6684) and a BlockingCall from here would
    // hang the viewer on exit.
    std::thread shutdown_thread(
        [this,
        connections = std::move(connections),
        done_promise]() mutable
    {
        // Explicitly unregister the CoreAudio/ADM observer and the viewer's
        // device observers on the worker thread, where updateDevices() uses
        // them. This also flushes worker tasks queued before it.
        mWorkerThread->BlockingCall([this]()
        {
            if (mDeviceModule)
            {
                mDeviceModule->SetObserver(nullptr);
            }
            mVoiceDevicesObserverList.clear();
        });

        // Signaling thread may still run workerDeployDevices() that reposts to
        // mWorkerThread, so drain it, then drain anything it reposted.
        mSignalingThread->BlockingCall([]() {});
        mWorkerThread->BlockingCall([]() {});

        auto networkThread = std::move(mNetworkThread);
        auto workerThread = std::move(mWorkerThread);
        auto signalingThread = std::move(mSignalingThread);
        auto deviceModule = std::move(mDeviceModule);
        auto factory = std::move(mPeerConnectionFactory);

        // Stop the capture/render devices alongside the connection teardown
        // below rather than ahead of it.  Both of these calls end in a
        // WaitForSingleObject on a WASAPI thread with a 2s timeout apiece
        // (AudioDeviceWindowsCore::StopRecording / StopPlayout), so blocking on
        // them here can spend most of the shutdown budget before the
        // connections have been touched at all -- and after an OS sleep they
        // tend to hit the full timeout.
        //
        // This work has to stay on the worker thread: the device module was
        // created there and its AudioDeviceBuffer is guarded by a sequence
        // checker bound to that thread.  Posting instead of blocking lets the
        // signaling close below get on with its network-thread work (data
        // channel close, transport teardown) while the device stop is still
        // waiting on WASAPI.
        //
        // No explicit join is needed: Thread's task queue is FIFO and
        // BlockingCall posts through it, so the ForceTerminate call at the end
        // of this lambda can't run until this task has finished.  Any
        // worker-thread work the signaling close does is likewise ordered
        // after it, so nothing sees the device module half torn down.
        workerThread->PostTask(
            [&deviceModule]()
        {
            if (deviceModule)
            {
                deviceModule->ForceStopRecording();
                deviceModule->StopPlayout();
            }
        });

        // Close the connections inline on the signaling thread.  This can't be
        // connection->terminate(), which only *posts* the close: that queues the
        // real work behind everything below, so the connections would be closed
        // after the factory and the device module are gone -- or not at all, if
        // the thread is destroyed with the task still queued.
        //
        // It matters that the close completes here because closing a peer
        // connection flushes any in-flight GetStats request and runs its
        // callback inline, and that callback calls back into the viewer's
        // signaling observers.  Those observers are only valid until
        // llwebrtc::terminate() returns.
        signalingThread->BlockingCall(
            [&connections]()
            {
                for (auto& connection : connections)
                {
                    connection->closeOnSignalingThread(true);
                }
                // Destroy the connections here, on the signaling thread, while
                // it's still running.
                connections.clear();
            });

        // Drain anything the closes posted before dropping the factory.
        signalingThread->BlockingCall([]() {});

        signalingThread->BlockingCall([&factory]() {
            factory = nullptr;
        });

        workerThread->BlockingCall(
            [&deviceModule]()
        {
            if (deviceModule)
            {
                deviceModule->ForceTerminate();
            }
            deviceModule = nullptr;
        });

        // Explicitly clean WebRTC threads in dependency order before signalling completion.
        // The connections were closed and destroyed on the signaling thread, so it's safe
        // to clean.
        signalingThread.reset();
        workerThread.reset();
        networkThread.reset();

        done_promise->set_value();
    });

    constexpr auto WEBRTC_TERMINATE_TIMEOUT = std::chrono::seconds(10);
    if (done_future.wait_for(WEBRTC_TERMINATE_TIMEOUT) == std::future_status::timeout)
    {
        RTC_LOG(LS_WARNING) << __FUNCTION__
            << ": timed out waiting for WebRTC thread shutdown."
            " Detaching — some WebRTC resources will be leaked.";
        shutdown_thread.detach();

        // Leave every member exactly as it is.  The detached thread is still
        // running the lambda above, which reads mSignalingThread, mWorkerThread,
        // mDeviceModule and mPeerConnectionFactory through `this` -- clearing or
        // releasing them here would pull them out from under it mid-shutdown
        // (a null mSignalingThread is an immediate segfault at the next
        // BlockingCall).  Instead we report the failure so the caller leaks this
        // object rather than deleting it; the process is exiting anyway and our
        // priority is saving cache and personal data.
        //
        // mPeerConnections is already empty -- the detached thread owns the
        // connections now and must be left to finish with them.
        //
        // The log sink is unhooked here (and deliberately not deleted, since the
        // detached thread may still log) because the viewer-side log callback
        // behind it doesn't outlive this call.
        webrtc::LogMessage::RemoveLogToStream(mLogSink);
        return false;
    }

    shutdown_thread.join();

    webrtc::LogMessage::RemoveLogToStream(mLogSink);
    return true;
}


void LLWebRTCImpl::setAudioConfig(LLWebRTCDeviceInterface::AudioConfig config)
{
    // All audio processing is handled by WebRTC's software APM here.  The
    // platform/hardware AEC/AGC/NS is always disabled (see
    // workerDisableBuiltInAudioProcessing), so these are enabled purely on the
    // requested config without deferring to any built-in processor.
    webrtc::AudioProcessing::Config apm_config;
    apm_config.echo_canceller.enabled                    = config.mEchoCancellation;
    apm_config.echo_canceller.mobile_mode                = false;
    apm_config.gain_controller1.enabled                  = false;
    apm_config.gain_controller2.enabled                  = config.mAGC;
    apm_config.gain_controller2.adaptive_digital.enabled = true; // auto-level speech
    apm_config.high_pass_filter.enabled                  = true;
    apm_config.transient_suppression.enabled             = true;
    apm_config.pipeline.multi_channel_render             = true;
    apm_config.pipeline.multi_channel_capture            = true;

    switch (config.mNoiseSuppressionLevel)
    {
        case LLWebRTCDeviceInterface::AudioConfig::NOISE_SUPPRESSION_LEVEL_NONE:
            apm_config.noise_suppression.enabled = false;
            apm_config.noise_suppression.level   = webrtc::AudioProcessing::Config::NoiseSuppression::kLow;
            break;
        case LLWebRTCDeviceInterface::AudioConfig::NOISE_SUPPRESSION_LEVEL_LOW:
            apm_config.noise_suppression.enabled = true;
            apm_config.noise_suppression.level   = webrtc::AudioProcessing::Config::NoiseSuppression::kLow;
            break;
        case LLWebRTCDeviceInterface::AudioConfig::NOISE_SUPPRESSION_LEVEL_MODERATE:
            apm_config.noise_suppression.enabled = true;
            apm_config.noise_suppression.level   = webrtc::AudioProcessing::Config::NoiseSuppression::kModerate;
            break;
        case LLWebRTCDeviceInterface::AudioConfig::NOISE_SUPPRESSION_LEVEL_HIGH:
            apm_config.noise_suppression.enabled = true;
            apm_config.noise_suppression.level   = webrtc::AudioProcessing::Config::NoiseSuppression::kHigh;
            break;
        case LLWebRTCDeviceInterface::AudioConfig::NOISE_SUPPRESSION_LEVEL_VERY_HIGH:
            apm_config.noise_suppression.enabled = true;
            apm_config.noise_suppression.level   = webrtc::AudioProcessing::Config::NoiseSuppression::kVeryHigh;
            break;
        default:
            apm_config.noise_suppression.enabled = false;
            apm_config.noise_suppression.level   = webrtc::AudioProcessing::Config::NoiseSuppression::kLow;
    }
    mAudioProcessingModule->ApplyConfig(apm_config);

    // Keep the hardware processors off; the APM above is the only processing.
    PostWorkerTask([this]() { workerDisableBuiltInAudioProcessing(); });
}

void LLWebRTCImpl::workerDisableBuiltInAudioProcessing()
{
    if (!mDeviceModule)
    {
        return;
    }

    // We always use WebRTC's internal (software APM) audio processing.  Running
    // the platform/hardware AEC, AGC, or NS alongside it causes the two to
    // fight -- pumping levels, double noise suppression, and mismatched AEC
    // references -- so disable any that the device exposes.
    if (mBuiltinNS)
    {
        mDeviceModule->EnableBuiltInNS(false);
    }
    if (mBuiltinAGC)
    {
        mDeviceModule->EnableBuiltInAGC(false);
    }
    if (mBuiltinAEC)
    {
        mDeviceModule->EnableBuiltInAEC(false);
    }
}

void LLWebRTCImpl::refreshDevices()
{
    mWorkerThread->PostTask([this]() { updateDevices(); });
}

void LLWebRTCImpl::setDevicesObserver(LLWebRTCDevicesObserver *observer) { mVoiceDevicesObserverList.emplace_back(observer); }

void LLWebRTCImpl::unsetDevicesObserver(LLWebRTCDevicesObserver *observer)
{
    std::vector<LLWebRTCDevicesObserver *>::iterator it =
        std::find(mVoiceDevicesObserverList.begin(), mVoiceDevicesObserverList.end(), observer);
    if (it != mVoiceDevicesObserverList.end())
    {
        mVoiceDevicesObserverList.erase(it);
    }
}

// must be run in the worker thread.  Selects the configured capture device and
// starts recording.  By default capture only runs while unmuted and once a
// connection's audio is established.  With "stop capture while muted" disabled,
// capture runs the whole time voice is enabled (never stopped for mute or between
// calls, so the AEC never cold-starts -- no hiss on unmute), so this is a no-op
// when already recording with the policy's capture category (it restarts
// capture if the category doesn't match).  Device changes go through workerDeployDevices(), which stops
// recording first to force a clean re-select; voice off goes through setVoiceEnabled(false).
void LLWebRTCImpl::workerStartRecording()
{
    // Only run capture while voice is enabled or tuning (which measures the
    // mic even with voice disabled), and never cold-start it when it's already
    // running (that would cause the unmute hiss).  With "stop capture while
    // muted", also hold it off while muted or with no connection's audio
    // established, unless tuning.
    // (Not before the device module's initialized: with voice disabled it's
    // terminated, and tuning's flag is set before its worker task initializes
    // it, so device work queued earlier can get here first.)
    if (!mDeviceModule || !workerCaptureWanted() || !mDeviceModule->Initialized())
    {
        return;
    }
    if (mDeviceModule->Recording())
    {
        if (workerCaptureMatchesPolicy())
        {
            return;
        }
        // Running with the wrong category (the policy changed): restart it.
        auto current = mDeviceModule->RecordingCategory();
        RTC_LOG(LS_INFO) << "workerStartRecording: restarting capture to change category from "
                         << (current ? audioCategoryName(*current) : "unknown") << " to "
                         << audioCategoryName(captureCategory());
        mDeviceModule->ForceStopRecording();
    }
    else if (mDeviceModule->RecordingIsInitialized())
    {
        // Initialized but not started (e.g. an earlier start failed).
        // InitRecording is a no-op on an initialized stream, so de-initialize
        // first or the stale category would be kept.
        mDeviceModule->ForceStopRecording();
    }

    workerSelectRecordingDevice();
    // With "stop capture while muted", capture as media; otherwise as communications.
    int32_t result = mDeviceModule->ForceInitRecording(captureCategory());
    if (result != 0)
    {
        RTC_LOG(LS_WARNING) << "workerStartRecording: InitRecording(" << audioCategoryName(captureCategory())
                            << ") failed " << result;
    }
    result = mDeviceModule->ForceStartRecording();
    if (result != 0)
    {
        RTC_LOG(LS_WARNING) << "workerStartRecording: StartRecording failed " << result;
    }
}

// must be run in the worker thread.
void LLWebRTCImpl::workerSelectRecordingDevice()
{
    const std::string device_id = recordingDeviceId();
    int16_t recordingDevice = RECORD_DEVICE_DEFAULT;
    if (device_id != "Default")
    {
        for (int16_t i = 0; i < mRecordingDeviceList.size(); i++)
        {
            if (mRecordingDeviceList[i].mID == device_id)
            {
                recordingDevice = i;
#if !WEBRTC_WIN
                // linux and mac devices range from 1 to the end of the list, with the index 0 being the
                // 'default' device.  Windows has a special 'default' device and other devices are indexed
                // from 0
                recordingDevice++;
#endif
                break;
            }
        }
    }

    int32_t result = 0;
#if WEBRTC_WIN
    if (recordingDevice < 0)
    {
        result = mDeviceModule->SetRecordingDevice((webrtc::AudioDeviceModule::WindowsDeviceType)recordingDevice);
    }
    else
    {
        result = mDeviceModule->SetRecordingDevice(recordingDevice);
    }
#else
    result = mDeviceModule->SetRecordingDevice(recordingDevice);
#endif
    if (result != 0)
    {
        RTC_LOG(LS_WARNING) << "workerSelectRecordingDevice: SetRecordingDevice(" << recordingDevice << ") failed " << result;
    }

    result = mDeviceModule->InitMicrophone();
    if (result != 0)
    {
        RTC_LOG(LS_WARNING) << "workerSelectRecordingDevice: InitMicrophone failed " << result;
    }

    mDeviceModule->SetStereoRecording(false);
    // A newly-selected capture device may default its hardware AEC/AGC/NS on;
    // disable before InitRecording so the recording stream is configured to
    // use only WebRTC's software APM.
    workerDisableBuiltInAudioProcessing();
}

bool LLWebRTCImpl::workerCaptureWanted() const
{
    return (mVoiceEnabled || mTuningMode) &&
           (!mStopCaptureOnMute.load() || mTuningMode || (!mMute && mAudioEstablished));
}

const char* LLWebRTCImpl::audioCategoryName(webrtc::AudioDeviceModule::AudioCategory category)
{
    switch (category)
    {
        case webrtc::AudioDeviceModule::AudioCategory::kMedia:
            return "kMedia";
        case webrtc::AudioDeviceModule::AudioCategory::kCommunications:
            return "kCommunications";
        default:
            return "other";
    }
}

webrtc::AudioDeviceModule::AudioCategory LLWebRTCImpl::captureCategory() const
{
    // With voice disabled, capture only runs for tuning, and there's no call:
    // use kMedia, since kCommunications can make Windows duck other apps'
    // audio and switch Bluetooth headsets to their hands-free profile.
    if (!mVoiceEnabled || mStopCaptureOnMute.load())
    {
        return webrtc::AudioDeviceModule::AudioCategory::kMedia;
    }
    return webrtc::AudioDeviceModule::AudioCategory::kCommunications;
}

bool LLWebRTCImpl::workerCaptureMatchesPolicy() const
{
    return mDeviceModule && mDeviceModule->Recording() &&
           mDeviceModule->RecordingCategory() == captureCategory();
}

// must be run in the worker thread.  Selects the configured playout device and
// starts playout.  Playout only runs while there's a connection to render
// (running the output device with no engine data is heard as a buzz), so this
// is a no-op when there are no connections or when already playing.  Device
// changes go through workerDeployDevices(), which stops playout first.
void LLWebRTCImpl::workerStartPlayout()
{
    // Only run playout while voice is enabled and there's a connection to
    // render (running the output device otherwise is heard as a buzz).
    if (!mDeviceModule || !mVoiceEnabled || mTuningMode || mPeerConnections.empty())
    {
        return;
    }

    const std::string device_id = playoutDeviceId();
    int16_t playoutDevice = PLAYOUT_DEVICE_DEFAULT;
    if (device_id != "Default")
    {
        for (int16_t i = 0; i < mPlayoutDeviceList.size(); i++)
        {
            if (mPlayoutDeviceList[i].mID == device_id)
            {
                playoutDevice = i;
#if !WEBRTC_WIN
                // linux and mac devices range from 1 to the end of the list, with the index 0 being the
                // 'default' device.  Windows has a special 'default' device and other devices are indexed
                // from 0
                playoutDevice++;
#endif
                break;
            }
        }
    }

    if (mDeviceModule->Playing())
    {
        if (mDeviceModule->GetPlayoutDevice() == playoutDevice)
        {
            return;
        }

        mDeviceModule->StopPlayout();
    }

#if WEBRTC_WIN
    if (playoutDevice < 0)
    {
        mDeviceModule->SetPlayoutDevice((webrtc::AudioDeviceModule::WindowsDeviceType)playoutDevice);
    }
    else
    {
        mDeviceModule->SetPlayoutDevice(playoutDevice);
    }
#else
    mDeviceModule->SetPlayoutDevice(playoutDevice);
#endif
    mDeviceModule->InitSpeaker();
    mDeviceModule->SetStereoPlayout(true);
    mDeviceModule->InitPlayout();
    mDeviceModule->StartPlayout();
}

// must be run in the worker thread.  Used for device changes and tuning: forces
// a clean re-select of both devices, then re-applies per-connection mute/track
// state.  To merely bring playout up when a connection is established (without
// disturbing the connection's own mute/track management) call
// workerOpenPlayout() directly -- see startPlayout().
void LLWebRTCImpl::workerDeployDevices(bool reset_module)
{
    if (!mDeviceModule)
    {
        return;
    }

    // Stop first so the start helpers (which no-op when already running) will
    // re-select the now-current device.
    if (mDeviceModule->Playing())
    {
        mDeviceModule->StopPlayout();
    }
    if (mDeviceModule->Recording())
    {
        mDeviceModule->ForceStopRecording();
    }
    if (reset_module && (mDeviceModule->RecordingIsInitialized() || mDeviceModule->PlayoutIsInitialized()))
    {
        int32_t result = mDeviceModule->ForceTerminate();
        if (result != 0)
        {
            RTC_LOG(LS_WARNING) << "workerDeployDevices: ForceTerminate failed: " << result;
        }
        result = mDeviceModule->Init();
        if (result != 0)
        {
            RTC_LOG(LS_WARNING) << "workerDeployDevices: Init failed: " << result;
        }
    }

    workerStartRecording();
    workerStartPlayout();

    mSignalingThread->PostTask(
        [this]
        {
            for (auto& connection : mPeerConnections)
            {
                if (mTuningMode)
                {
                    connection->enableSenderTracks(false);
                }
                else
                {
                    connection->resetMute();
                }
                connection->enableReceiverTracks(!mTuningMode);
            }
            if (1 < mDevicesDeploying.fetch_sub(1, std::memory_order_relaxed) && !mTerminating)
            {
                mWorkerThread->PostTask([this]
                {
                    bool reset = mDevicesDeployingNeedsReset.exchange(false, std::memory_order_relaxed);
                    workerDeployDevices(reset);
                });
            }
        });
}

void LLWebRTCImpl::setCaptureDevice(const std::string &id)
{
    {
        std::lock_guard<std::mutex> lock(mDeviceIdMutex);
        if (mRecordingDevice == id)
        {
            return;
        }
        mRecordingDevice = id;
    }
    deployDevices(false);
}

void LLWebRTCImpl::setRenderDevice(const std::string &id)
{
    {
        std::lock_guard<std::mutex> lock(mDeviceIdMutex);
        if (mPlayoutDevice == id)
        {
            return;
        }
        mPlayoutDevice = id;
    }
    deployDevices(false);
}

void LLWebRTCImpl::setVoiceEnabled(bool enable)
{
    mVoiceEnabled = enable;
    mWorkerThread->PostTask(
        [this, enable]()
        {
            if (!mDeviceModule)
            {
                return;
            }
            if (enable)
            {
                // Voice on: start the capture device (with "stop capture while muted" disabled
                // it then stays running across calls and mute/unmute), and start playout if
                // there's already a connection to render.
                mDeviceModule->Init();
                // Voice owns the device module now, so tuning mustn't
                // terminate it when it ends.
                mTuningInitializedDevice = false;
                workerDeployDevices(false);
            }
            else if (mTuningMode)
            {
                // Voice off while tuning: there's no call to render, but
                // tuning is still measuring the mic.  workerStartRecording
                // restarts capture as kMedia (captureCategory() with voice
                // off), and tuning releases the device module when it ends.
                mDeviceModule->StopPlayout();
                mTuningInitializedDevice = true;
                workerStartRecording();
            }
            else
            {
                // Voice off: release both devices so the OS mic/speaker aren't
                // held open.
                mDeviceModule->ForceStopRecording();
                mDeviceModule->StopPlayout();
                mDeviceModule->ForceTerminate();
            }
        });
}

void LLWebRTCImpl::setStopCaptureOnMute(bool stop)
{
    if (mStopCaptureOnMute.exchange(stop) == stop)
    {
        return;
    }

    mWorkerThread->PostTask([this, stop]
    {
        if (!mVoiceEnabled || !mDeviceModule || mTuningMode)
        {
            return;
        }
        // On the worker thread, so use setCaptureRunning rather than
        // intSetMute: the mute gain is owned by the main thread.
        if (stop && (mMute || !mAudioEstablished))
        {
            setCaptureRunning(false, MIC_CAPTURE_STOP_DELAY_MS);
        }
        else
        {
            // Capture should be running: make sure it is, with the new policy's
            // category (kCommunications for always-record, kMedia otherwise).
            // It's restarted only if the category doesn't match.
            setCaptureRunning(true, 0);
        }
    });
}

// updateDevices needs to happen on the worker thread.
void LLWebRTCImpl::updateDevices()
{
    // During shutdown the viewer's device observers may already be gone (if
    // terminate() timed out waiting for this thread), so don't touch them.
    if (!mDeviceModule || mTerminating)
    {
        return;
    }

    // Snapshot the previous lists so we can diff them against the freshly
    // enumerated ones below -- both to detect whether the currently-selected
    // playout/recording device disappeared (which forces a module reset)
    // and to report any devices that are newly present (for diagnostics).
    LLWebRTCVoiceDeviceList previousPlayoutDeviceList = mPlayoutDeviceList;
    LLWebRTCVoiceDeviceList previousRecordingDeviceList = mRecordingDeviceList;

    auto deviceStillPresent = [](const LLWebRTCVoiceDeviceList& list, const std::string& id) -> bool
    {
        if (id.empty() || id == "Default")
        {
            return true;
        }
        return std::any_of(list.begin(), list.end(),
            [&id](const LLWebRTCVoiceDevice& device) { return device.mID == id; });
    };

    // Logs any device present in newList that wasn't present in oldList.
    auto logNewlyAddedDevices = [](const LLWebRTCVoiceDeviceList& oldList,
        const LLWebRTCVoiceDeviceList& newList,
        const char* label)
    {
        for (const auto& device : newList)
        {
            bool wasPresent = std::any_of(oldList.begin(), oldList.end(),
                [&device](const LLWebRTCVoiceDevice& old_device) { return old_device.mID == device.mID; });
            if (!wasPresent)
            {
                RTC_LOG(LS_INFO) << "updateDevices: " << label << " device added: name='" << device.mDisplayName
                    << "' id='" << device.mID << "'";
            }
        }
    };

    const std::string playout_id   = playoutDeviceId();
    const std::string recording_id = recordingDeviceId();
    bool hadPlayoutDevice = deviceStillPresent(mPlayoutDeviceList, playout_id);
    bool hadRecordingDevice = deviceStillPresent(mRecordingDeviceList, recording_id);

    int16_t renderDeviceCount  = mDeviceModule->PlayoutDevices();

    mPlayoutDeviceList.clear();
    std::string newDefaultPlayoutDeviceGuid;
#if WEBRTC_WIN
    int16_t index = 0;
#else
    // index zero is always "Default" for darwin/linux,
    // which is a special case, so skip it.
    int16_t index = 1;
    {
        char name[webrtc::kAdmMaxDeviceNameSize];
        char guid[webrtc::kAdmMaxGuidSize];
        if (renderDeviceCount > 0 && mDeviceModule->PlayoutDeviceName(0, name, guid) == 0)
        {
            newDefaultPlayoutDeviceGuid = guid;
        }
    }
#endif
    for (; index < renderDeviceCount; index++)
    {
        char name[webrtc::kAdmMaxDeviceNameSize];
        char guid[webrtc::kAdmMaxGuidSize];
        mDeviceModule->PlayoutDeviceName(index, name, guid);
        RTC_LOG(LS_VERBOSE) << "updateDevices: playout device [" << index << "] name='" << name << "' guid='" << guid << "'";
        mPlayoutDeviceList.emplace_back(name, guid);
    }

    int16_t captureDeviceCount        = mDeviceModule->RecordingDevices();

    mRecordingDeviceList.clear();
    std::string newDefaultRecordingDeviceGuid;
#if WEBRTC_WIN
    index = 0;
#else
    // index zero is always "Default" for darwin/linux,
    // which is a special case, so skip it.
    index = 1;
    {
        char name[webrtc::kAdmMaxDeviceNameSize];
        char guid[webrtc::kAdmMaxGuidSize];
        if (captureDeviceCount > 0 && mDeviceModule->RecordingDeviceName(0, name, guid) == 0)
        {
            newDefaultRecordingDeviceGuid = guid;
        }
    }
#endif
    for (; index < captureDeviceCount; index++)
    {
        char name[webrtc::kAdmMaxDeviceNameSize];
        char guid[webrtc::kAdmMaxGuidSize];
        mDeviceModule->RecordingDeviceName(index, name, guid);
        RTC_LOG(LS_VERBOSE) << "updateDevices: recording device [" << index << "] name='" << name << "' guid='" << guid << "'";
        mRecordingDeviceList.emplace_back(name, guid);
    }

    RTC_LOG(LS_INFO) << "updateDevices, playout count: " << renderDeviceCount << "; capture count: " << captureDeviceCount;

    logNewlyAddedDevices(previousPlayoutDeviceList, mPlayoutDeviceList, "playout");
    logNewlyAddedDevices(previousRecordingDeviceList, mRecordingDeviceList, "recording");

    // Enumeration above can block in the platform audio API; re-check.
    if (mTerminating)
    {
        return;
    }

    for (auto &observer : mVoiceDevicesObserverList)
    {
        observer->OnDevicesChanged(mPlayoutDeviceList, mRecordingDeviceList);
    }

    // Force a reinit if a device in use disappeared from the list.
    bool lostPlayoutDevice = hadPlayoutDevice && !deviceStillPresent(mPlayoutDeviceList, playout_id);
    bool lostRecordingDevice = hadRecordingDevice && !deviceStillPresent(mRecordingDeviceList, recording_id);

    // Force a reinit if the OS-resolved default device changed
    // On windows this is going to be unused.
    bool defaultPlayoutChanged = playout_id == "Default"
        && mHaveDefaultPlayoutDeviceGuid
        && !newDefaultPlayoutDeviceGuid.empty()
        && mDefaultPlayoutDeviceGuid != newDefaultPlayoutDeviceGuid;
    bool defaultRecordingChanged = recording_id == "Default"
        && mHaveDefaultRecordingDeviceGuid
        && !newDefaultRecordingDeviceGuid.empty()
        && mDefaultRecordingDeviceGuid != newDefaultRecordingDeviceGuid;

    if (defaultPlayoutChanged)
    {
        RTC_LOG(LS_INFO) << "updateDevices: default playout device changed";
    }
    if (defaultRecordingChanged)
    {
        RTC_LOG(LS_INFO) << "updateDevices: default recording device changed";
    }

    mDefaultPlayoutDeviceGuid = newDefaultPlayoutDeviceGuid;
    mDefaultRecordingDeviceGuid = newDefaultRecordingDeviceGuid;
    mHaveDefaultPlayoutDeviceGuid = true;
    mHaveDefaultRecordingDeviceGuid = true;

    bool reset_module = lostPlayoutDevice || lostRecordingDevice || defaultPlayoutChanged || defaultRecordingChanged;

    deployDevices(reset_module);
}

void LLWebRTCImpl::OnDevicesUpdated()
{
    // OnDevicesUpdated() is called on macOS CoreAudio's device-change callback
    // thread.  Calling updateDevices() on that thread causes a deadlock.
    // It can also fire at any time, including during shutdown.
    if (mTerminating)
    {
        return;
    }
    mWorkerThread->PostTask([this] { updateDevices(); });
}


void LLWebRTCImpl::setTuningMode(bool enable)
{
    mTuningMode = enable;
    if (!mTuningMode
        && !mMute
        && mPeerCustomProcessor
        && mPeerCustomProcessor->getGain() != mGain)
    {
        mPeerCustomProcessor->setGain(mGain);
    }
    mWorkerThread->PostTask(
        [this]
        {
            // Null once terminate() has run on the worker thread.
            if (!mDeviceModule)
            {
                return;
            }
            if (mTuningMode)
            {
                if (!mDeviceModule->Initialized())
                {
                    // Voice is disabled, which terminates the device module;
                    // tuning needs it to measure the mic.
                    if (mDeviceModule->Init() == 0)
                    {
                        mTuningInitializedDevice = true;
                    }
                    else
                    {
                        RTC_LOG(LS_WARNING) << "setTuningMode: device module Init failed";
                    }
                }
                if (!mDeviceModule->Recording())
                {
                    // Tuning will start capture itself, so measure the mic the
                    // user selected, set up as it would be for a call.  (The
                    // selection can't be applied to an initialized stream.)
                    if (mDeviceModule->RecordingIsInitialized())
                    {
                        mDeviceModule->ForceStopRecording();
                    }
                    workerSelectRecordingDevice();
                }
            }
            // (With voice disabled, captureCategory() is kMedia, and capture
            // is stopped again when tuning ends.)
            mDeviceModule->SetTuning(mTuningMode, mMute, captureCategory());
            if (!mTuningMode)
            {
                // On the worker thread, so use setCaptureRunning rather than
                // intSetMute: the mute gain is owned by the main thread (and
                // was restored by setTuningMode above).
                if (!mVoiceEnabled)
                {
                    // Tuning starts capture even with voice disabled, and
                    // setCaptureRunning does nothing then, so release the mic here.
                    mDeviceModule->ForceStopRecording();
                    if (mTuningInitializedDevice)
                    {
                        // Back to how voice-disabled left it.
                        mDeviceModule->ForceTerminate();
                    }
                }
                else if (mStopCaptureOnMute.load() && (mMute || !mAudioEstablished))
                {
                    setCaptureRunning(false, MIC_CAPTURE_STOP_DELAY_MS);
                }
                else
                {
                    // Capture stays running.  Tuning may have started it, or the
                    // policy may have changed while tuning (setStopCaptureOnMute
                    // defers to us then), so make sure its category matches.
                    setCaptureRunning(true, 0);
                }

                mTuningInitializedDevice = false;

                // Restore playout after tuning, gated on there being a
                // connection to render (so the output device isn't left
                // spinning with no engine data).
                workerStartPlayout();
            }
            mSignalingThread->PostTask(
                [this]
                {
                    for (auto& connection : mPeerConnections)
                    {
                        if (mTuningMode)
                        {
                            connection->enableSenderTracks(false);
                        }
                        else
                        {
                            connection->resetMute();
                        }
                        connection->enableReceiverTracks(!mTuningMode);
                    }
                });
        });
}

bool LLWebRTCImpl::getAudioDeviceState(LLWebRTCAudioDeviceState& state)
{
    // Device work is posted to the worker thread, and a deploy can queue
    // another through the signaling thread, so go worker -> signaling ->
    // worker to read the state after all of it.  (Not BlockingCall: a test
    // mustn't hang if a thread is stuck.)
    auto result = std::make_shared<std::promise<LLWebRTCAudioDeviceState>>();
    std::future<LLWebRTCAudioDeviceState> future = result->get_future();
    mWorkerThread->PostTask(
        [this, result]
        {
            mSignalingThread->PostTask(
                [this, result]
                {
                    mWorkerThread->PostTask(
                        [this, result]
                        {
                            LLWebRTCAudioDeviceState device_state;
                            if (mDeviceModule)
                            {
                                device_state.mInitialized = mDeviceModule->Initialized();
                                device_state.mRecording   = mDeviceModule->Recording();
                                device_state.mPlaying     = mDeviceModule->Playing();
                                auto category             = mDeviceModule->RecordingCategory();
                                if (category == webrtc::AudioDeviceModule::AudioCategory::kMedia)
                                {
                                    device_state.mCaptureCategory = LLWebRTCAudioDeviceState::CAPTURE_MEDIA;
                                }
                                else if (category == webrtc::AudioDeviceModule::AudioCategory::kCommunications)
                                {
                                    device_state.mCaptureCategory = LLWebRTCAudioDeviceState::CAPTURE_COMMUNICATIONS;
                                }
                            }
                            result->set_value(device_state);
                        });
                });
        });
    if (future.wait_for(std::chrono::seconds(10)) != std::future_status::ready)
    {
        return false;
    }
    try
    {
        state = future.get();
    }
    catch (const std::future_error&)
    {
        // A thread dropped the task (shutting down) without running it.
        return false;
    }
    return true;
}

void LLWebRTCImpl::deployDevices(bool reset_module)
{
    // Don't queue new work once shutdown has started
    if (mTerminating)
    {
        return;
    }
    if (0 < mDevicesDeploying.fetch_add(1, std::memory_order_relaxed))
    {
        if (reset_module)
        {
            mDevicesDeployingNeedsReset.store(true, std::memory_order_relaxed);
        }
        return;
    }
    mWorkerThread->PostTask(
        [this, reset_module] {

            bool reset = mDevicesDeployingNeedsReset.exchange(false, std::memory_order_relaxed);
            reset |= reset_module;
            workerDeployDevices(reset);
        });
}

float LLWebRTCImpl::getTuningAudioLevel()
{
    return mDeviceModule ? -20 * log10f(mDeviceModule->GetMicrophoneEnergy()) : std::numeric_limits<float>::infinity();
}

void LLWebRTCImpl::setTuningMicGain(float gain)
{
    if (mTuningMode && mDeviceModule)
    {
        mDeviceModule->SetTuningMicGain(gain);
    }
}

float LLWebRTCImpl::getPeerConnectionAudioLevel()
{
    return mTuningMode ? std::numeric_limits<float>::infinity()
                       : (mPeerCustomProcessor ? -20 * log10f(mPeerCustomProcessor->getMicrophoneEnergy())
                                               : std::numeric_limits<float>::infinity());
}

void LLWebRTCImpl::setMicGain(float gain)
{
    mGain = gain;
    if (!mTuningMode && mPeerCustomProcessor)
    {
        mPeerCustomProcessor->setGain(gain);
    }
}

void LLWebRTCImpl::setMute(bool mute, int delay_ms)
{
    if (mMute != mute)
    {
        mMute = mute;
        intSetMute(mute, delay_ms);
    }
}

void LLWebRTCImpl::intSetMute(bool mute, int delay_ms)
{
    // Mute by zeroing the captured (post-APM) gain; the sender track is also
    // disabled per connection (see LLWebRTCPeerConnectionImpl::setMute). By
    // default the capture device stops after the mute delay and restarts on
    // unmute. With "stop capture while muted" disabled, it stays running for
    // the whole session, so muting/unmuting never stops or starts it -- that's
    // what avoids the AEC cold-start hiss on unmute.
    if (mPeerCustomProcessor)
    {
        mPeerCustomProcessor->setGain(mMute ? 0.0f : mGain);
    }

    setCaptureRunning(!mute, delay_ms);
}

void LLWebRTCImpl::setCaptureRunning(bool run, int delay_ms)
{
    if (!run && !mStopCaptureOnMute.load())
    {
        return;
    }

    // Prevent a delayed stop from an earlier mute from stopping a newly restarted recording after a rapid mute/unmute.
    static std::atomic<uint32_t> mute_sequence(0);
    uint32_t current_sequence = ++mute_sequence;

    auto setRecording = [this, current_sequence](bool start)
    {
        if (!mDeviceModule || !mVoiceEnabled || mTuningMode ||
            current_sequence != mute_sequence.load())
        {
            return;
        }

        // Requests can come from either thread, from state read when they were
        // queued, and each one cancels any still pending.  So act on what's
        // wanted now, not on what was asked: an out-of-date request mustn't
        // stop capture someone has since unmuted, or leave it running when
        // they've since muted.
        bool wanted = workerCaptureWanted();
        if (wanted)
        {
            // Unmuting with capture already running (always-record mode, or a
            // rapid mute/unmute that cancelled the delayed stop): it's left alone
            // if its category matches the current policy, since stopping and
            // restarting the device is audible and makes Bluetooth headsets
            // renegotiate their profile.  Otherwise it's restarted.  The category
            // is checked here, when the task runs, rather than when it's queued,
            // so a policy change is still applied if this request superseded
            // the one queued for it.  workerStartRecording does the full
            // start -- selected device, built-in processing off -- and the
            // category check.
            workerStartRecording();
        }
        else if (start)
        {
            // Asked to start, but capture should be off by now: stop it after
            // the usual delay, as the request this one cancelled would have.
            setCaptureRunning(false, MIC_CAPTURE_STOP_DELAY_MS);
        }
        else
        {
            // (Only reached with "stop capture while muted": otherwise capture
            // is always wanted while voice is enabled, and the early return
            // covers voice disabled.)
            mDeviceModule->ForceStopRecording();
        }
    };

    if (!run)
    {
        mWorkerThread->PostDelayedTask([setRecording]
        {
            setRecording(false);
        }, webrtc::TimeDelta::Millis(delay_ms));
    }
    else
    {
        mWorkerThread->PostTask([setRecording] { setRecording(true); });
    }
}

//
// Peer Connection Helpers
//

LLWebRTCPeerConnectionInterface *LLWebRTCImpl::newPeerConnection()
{
    webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl> peerConnection = webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl>(new webrtc::RefCountedObject<LLWebRTCPeerConnectionImpl>(mEnv));
    peerConnection->init(this);
    bool first_connection = mPeerConnections.empty();
    mPeerConnections.emplace_back(peerConnection);
    if (first_connection)
    {
        intSetMute(mMute);
    }

    // Playout is intentionally NOT started here.  This runs when the connection
    // is created/connecting; starting the output device now leaves it spinning
    // with no decoded audio during the handshake, which is heard as a buzz.
    // Playout is started from OnConnectionChange(kConnected) instead, once audio
    // is actually established (see startPlayout()).  Capture isn't started here
    // either: with "stop capture while muted" it waits for audio to be
    // established, and the first connection's intSetMute() above may only stop it.

    peerConnection->enableSenderTracks(false);
    peerConnection->resetMute();
    return peerConnection.get();
}

void LLWebRTCImpl::freePeerConnection(LLWebRTCPeerConnectionInterface* peer_connection)
{
    std::vector<webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl>>::iterator it =
    std::find(mPeerConnections.begin(), mPeerConnections.end(), peer_connection);
    if (it != mPeerConnections.end())
    {
        // Close the connection and release its factory reference on the
        // signaling thread.  Posted, so it runs after any work the connection
        // has already queued there (which may still use the factory), and
        // terminate() drains the signaling thread before it takes the factory
        // down.  The task holds the connection alive until then.
        webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl> connection = *it;
        PostSignalingTask([connection]() { connection->closeOnSignalingThreadForFree(); });

        // Todo: make sure conection had no jobs in workers
        mPeerConnections.erase(it);
        if (mPeerConnections.empty())
        {
            mAudioEstablished = false;
            intSetMute(true);
            // Last connection gone: stop playout (there's nothing to render).
            // Capture stays running while voice is enabled so it's ready -- with no
            // cold-start hiss -- when the next call comes up, unless "stop capture while
            // muted" is on (intSetMute(true) above stops it).  But if voice
            // has been disabled, stop capture now: setVoiceEnabled(false) tried
            // to, but the engine's send stream was still active then (and the
            // engine's own StopRecording is intentionally a no-op), so the stop
            // only sticks once the connection -- and its stream -- is gone.
            // Don't post once shutdown has started.
            if (!mTerminating)
            {
                mWorkerThread->PostTask(
                    [this]()
                    {
                        if (mDeviceModule)
                        {
                            if (mDeviceModule->Playing())
                            {
                                mDeviceModule->StopPlayout();
                            }
                            // (Unless tuning, which keeps measuring the mic.)
                            if (!mVoiceEnabled && !mTuningMode)
                            {
                                mDeviceModule->ForceStopRecording();
                            }
                        }
                    });
            }
        }
    }
}

void LLWebRTCImpl::startPlayout()
{
    // Called when a connection's audio is established.  Playout is started here:
    // it's gated on there being a connection to render, because running the
    // output device with no engine data is heard as a buzz.
    // Capture normally follows voice-enabled state (setVoiceEnabled), so it's
    // already running if voice is on. The exception is "stop capture while
    // muted", where it's held off until unmuted and audio is established.
    // workerStartRecording() is gated on mVoiceEnabled (or tuning), so this
    // can't re-open the mic during voice-disable teardown.
    if (mTerminating)
    {
        return;
    }
    mWorkerThread->PostTask(
        [this]()
        {
            if (mPeerConnections.empty())
            {
                return;
            }
            mAudioEstablished = true;
            workerStartPlayout();
            if (mStopCaptureOnMute.load())
            {
                workerStartRecording();
            }
        });
}


//
// LLWebRTCPeerConnectionImpl implementation.
//
// Most peer connection (signaling) happens on
// the signaling thread.

LLWebRTCPeerConnectionImpl::LLWebRTCPeerConnectionImpl(const webrtc::Environment& env) :
    mEnv(env),
    mWebRTCImpl(nullptr),
    mPeerConnection(nullptr),
    mMute(MUTE_INITIAL),
    mAnswerReceived(false),
    mPeerConnectionState(webrtc::PeerConnectionInterface::PeerConnectionState::kNew),
    mDisconnectCount(0),
    mStatsRequestPending(false),
    mShuttingDown(false),
    mPendingJobs(0)
{
}

LLWebRTCPeerConnectionImpl::~LLWebRTCPeerConnectionImpl()
{
    mSignalingObserverList.clear();
    mDataObserverList.clear();
    if (mPeerConnectionFactory)
    {
        // releaseFactory() should already have run, on the signaling thread:
        // either from freePeerConnection() or from terminate()'s close.  This
        // destructor can run on any thread, possibly after the signaling
        // thread is gone, and if this were the last reference, dropping it
        // here would destroy the factory there (#4777).  So leak the
        // reference instead: release() gives up the pointer without dropping
        // the reference.
        RTC_LOG(LS_WARNING) << __FUNCTION__ << " Connection still holds the peer connection factory; leaking it";
        mPeerConnectionFactory.release();
    }
    if (mPendingJobs > 0)
    {
        RTC_LOG(LS_ERROR) << __FUNCTION__ << "Destroying a connection that has " << std::to_string(mPendingJobs) << " unfinished jobs that might cause workers to crash";
    }
}

//
// LLWebRTCPeerConnection interface
//

void LLWebRTCPeerConnectionImpl::init(LLWebRTCImpl * webrtc_impl)
{
    mWebRTCImpl = webrtc_impl;
    mPeerConnectionFactory = mWebRTCImpl->getPeerConnectionFactory();
}

void LLWebRTCPeerConnectionImpl::terminate()
{
    mPendingJobs++;
    webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl> self(this);
    mWebRTCImpl->PostSignalingTask(
        [self]()
        {
            self->closeOnSignalingThread(false);
            self->mPendingJobs--;
        });
}

// Signaling thread only.
void LLWebRTCPeerConnectionImpl::closeOnSignalingThread(bool webrtc_terminate)
{
    // Stop issuing stats requests; one may already be in flight, and
    // Close() below will flush it.
    mShuttingDown = true;

    if (mPeerConnection)
    {
        if (mDataChannel)
        {
            mDataChannel->Close();
            mDataChannel = nullptr;
        }

        // to remove 'Secondlife is recording' icon from taskbar
        // if user was speaking
        auto senders = mPeerConnection->GetSenders();
        for (auto& sender : senders)
        {
            auto track = sender->track();
            if (track)
            {
                track->set_enabled(false);
            }
        }

        // NOTE: Close() delivers any pending GetStats report inline, before it
        // returns, so the observer list below must still be valid here.
        mPeerConnection->Close();
        if (mLocalStream)
        {
            auto tracks = mLocalStream->GetAudioTracks();
            for (auto& track : tracks)
            {
                mLocalStream->RemoveTrack(track);
            }
            mLocalStream = nullptr;
        }
        mPeerConnection = nullptr;
    }

    // Notify unconditionally, even if there was no peer connection to close --
    // a connection can be shut down before it ever finished initializing, and
    // the caller is still waiting to hear that the close is done.  Withholding
    // this leaves the viewer's connection state machine parked in
    // VOICE_STATE_WAIT_FOR_CLOSE, which has no timeout of its own.
    for (auto &observer : mSignalingObserverList)
    {
        observer->OnPeerConnectionClosed();
    }

    if (webrtc_terminate)
    {
        // Nothing may call back into the viewer past this point.  Connections
        // closed while the viewer is still running unset themselves as observers
        // when they're destroyed, but any that are left for llwebrtc::terminate()
        // to close deliberately don't -- they're torn down as soon as it returns,
        // so a late callback would be reaching into freed memory.
        mSignalingObserverList.clear();
        mDataObserverList.clear();

        // Not reused after a terminate() close.
        releaseFactory();
    }
}

// Signaling thread only.
void LLWebRTCPeerConnectionImpl::closeOnSignalingThreadForFree()
{
    // Clear the observers first so the close below doesn't report
    // OnPeerConnectionClosed() to a viewer that has already let go of this
    // connection -- for one that was shut down normally it's already been
    // reported once.  With the lists empty, closeOnSignalingThread() only does
    // the webrtc teardown (a no-op if the peer connection is already closed)
    // and releases the factory.
    mSignalingObserverList.clear();
    mDataObserverList.clear();
    closeOnSignalingThread(true);
}

// Signaling thread only.
void LLWebRTCPeerConnectionImpl::releaseFactory()
{
    mPeerConnectionFactory = nullptr;
}

void LLWebRTCPeerConnectionImpl::setSignalingObserver(LLWebRTCSignalingObserver *observer) { mSignalingObserverList.emplace_back(observer); }

void LLWebRTCPeerConnectionImpl::unsetSignalingObserver(LLWebRTCSignalingObserver *observer)
{
    std::vector<LLWebRTCSignalingObserver *>::iterator it =
    std::find(mSignalingObserverList.begin(), mSignalingObserverList.end(), observer);
    if (it != mSignalingObserverList.end())
    {
        mSignalingObserverList.erase(it);
    }
}


bool LLWebRTCPeerConnectionImpl::initializeConnection(const LLWebRTCPeerConnectionInterface::InitOptions& options)
{
    RTC_DCHECK(!mPeerConnection);
    mAnswerReceived = false;

    mPendingJobs++;
    webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl> self(this);
    mWebRTCImpl->PostSignalingTask(
        [self,options]()
        {
            webrtc::PeerConnectionInterface::RTCConfiguration config;
            for (auto server : options.mServers)
            {
                webrtc::PeerConnectionInterface::IceServer ice_server;
                for (auto url : server.mUrls)
                {
                    ice_server.urls.push_back(url);
                }
                ice_server.username = server.mUserName;
                ice_server.password = server.mPassword;
                config.servers.push_back(ice_server);
            }
            config.sdp_semantics = webrtc::SdpSemantics::kUnifiedPlan;

            config.set_min_port(60000);
            config.set_max_port(60100);

            webrtc::PeerConnectionDependencies pc_dependencies(self.get());
            // Other thread manages mPeerConnectionFactory's lifetime and it can be reset
            // at any momment, create own scoped_refptr (atomic).
            webrtc::scoped_refptr<webrtc::PeerConnectionFactoryInterface> peer_connection_factory = self->mPeerConnectionFactory;
            if (peer_connection_factory == nullptr)
            {
                RTC_LOG(LS_ERROR) << __FUNCTION__ << "Error creating peer connection, factory doesn't exist";
                // Too early?
                self->mPendingJobs--;
                return;
            }
            auto error_or_peer_connection = peer_connection_factory->CreatePeerConnectionOrError(config, std::move(pc_dependencies));
            if (error_or_peer_connection.ok())
            {
                self->mPeerConnection = std::move(error_or_peer_connection.value());
            }
            else
            {
                RTC_LOG(LS_ERROR) << __FUNCTION__ << "Error creating peer connection: " << error_or_peer_connection.error().message();
                for (auto &observer : self->mSignalingObserverList)
                {
                    observer->OnRenegotiationNeeded();
                }
                self->mPendingJobs--;
                return;
            }

            webrtc::DataChannelInit init;
            init.ordered = true;

            auto data_channel_or_error = self->mPeerConnection->CreateDataChannelOrError("SLData", &init);
            if (data_channel_or_error.ok())
            {
                self->mDataChannel = std::move(data_channel_or_error.value());

                self->mDataChannel->RegisterObserver(self.get());
            }

            webrtc::AudioOptions audioOptions;
            audioOptions.auto_gain_control = true;
            audioOptions.echo_cancellation = true;
            audioOptions.noise_suppression = true;
            audioOptions.init_recording_on_send = false;

            self->mLocalStream = peer_connection_factory->CreateLocalMediaStream("SLStream");

            webrtc::scoped_refptr<webrtc::AudioTrackInterface> audio_track(
                peer_connection_factory->CreateAudioTrack("SLAudio", peer_connection_factory->CreateAudioSource(audioOptions).get()));
            audio_track->set_enabled(false);
            self->mLocalStream->AddTrack(audio_track);

            self->mPeerConnection->AddTrack(audio_track, {"SLStream"});

            auto senders = self->mPeerConnection->GetSenders();

            for (auto &sender : senders)
            {
                webrtc::RtpParameters      params;
                webrtc::RtpCodecParameters codecparam;
                codecparam.name                       = "opus";
                codecparam.kind                       = webrtc::MediaType::AUDIO;
                codecparam.clock_rate                 = 48000;
                codecparam.num_channels               = 2;
                codecparam.parameters["stereo"]       = "1";
                codecparam.parameters["sprop-stereo"] = "1";
                params.codecs.push_back(codecparam);
                sender->SetParameters(params);
            }

            auto receivers = self->mPeerConnection->GetReceivers();
            for (auto &receiver : receivers)
            {
                webrtc::RtpParameters      params;
                webrtc::RtpCodecParameters codecparam;
                codecparam.name                       = "opus";
                codecparam.kind                       = webrtc::MediaType::AUDIO;
                codecparam.clock_rate                 = 48000;
                codecparam.num_channels               = 2;
                codecparam.parameters["stereo"]       = "1";
                codecparam.parameters["sprop-stereo"] = "1";
                params.codecs.push_back(codecparam);
                receiver->SetParameters(params);
            }

            webrtc::PeerConnectionInterface::RTCOfferAnswerOptions offerOptions;
            self->AddRef(); // CreateOffer will deref this when it's done.  Without this, the callbacks never get called.
            self->mPeerConnection->CreateOffer(self.get(), offerOptions);
            self->mPendingJobs--;
        });

    return true;
}

bool LLWebRTCPeerConnectionImpl::shutdownConnection()
{
    terminate();
    return true;
}

void LLWebRTCPeerConnectionImpl::enableSenderTracks(bool enable)
{
    // set_enabled shouldn't be done on the worker thread.
    if (mPeerConnection)
    {
        auto senders = mPeerConnection->GetSenders();
        for (auto &sender : senders)
        {
            sender->track()->set_enabled(enable);
        }
    }
}

void LLWebRTCPeerConnectionImpl::enableReceiverTracks(bool enable)
{
    // set_enabled shouldn't be done on the worker thread
    if (mPeerConnection)
    {
        auto receivers = mPeerConnection->GetReceivers();
        for (auto &receiver : receivers)
        {
            receiver->track()->set_enabled(enable);
        }
    }
}

// Tell the peer connection that we've received a SDP answer from the sim.
void LLWebRTCPeerConnectionImpl::AnswerAvailable(const std::string &sdp)
{
    RTC_LOG(LS_INFO) << __FUNCTION__ << " Remote SDP: " << sdp;

    mPendingJobs++;
    mWebRTCImpl->PostSignalingTask(
                               [this, sdp]()
                               {
                                   if (mPeerConnection)
                                   {
                                       RTC_LOG(LS_INFO) << __FUNCTION__ << " " << mPeerConnection->peer_connection_state();
                                       mPeerConnection->SetRemoteDescription(webrtc::CreateSessionDescription(webrtc::SdpType::kAnswer, sdp),
                                                                             webrtc::scoped_refptr<webrtc::SetRemoteDescriptionObserverInterface>(this));
                                   }
                                   mPendingJobs--;
                               });
}


//
// LLWebRTCAudioInterface implementation
//

void LLWebRTCPeerConnectionImpl::setMute(bool mute)
{
    EMicMuteState new_state = mute ? MUTE_MUTED : MUTE_UNMUTED;

    // even if mute hasn't changed, we still need to update the mute
    // state on the connections to handle cases where the 'Default' device
    // has changed in the OS (unplugged headset, etc.) which messes
    // with the mute state.

    bool force_reset = mMute == MUTE_INITIAL && mute;
    bool enable = !mute;
    mMute = new_state;


    mPendingJobs++;
    webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl> self(this);
    mWebRTCImpl->PostSignalingTask(
        [self, force_reset, enable]()
        {
        if (self->mPeerConnection)
        {
            auto senders = self->mPeerConnection->GetSenders();

            RTC_LOG(LS_INFO) << __FUNCTION__ << (self->mMute ? "disabling" : "enabling") << " streams count " << senders.size();
            for (auto &sender : senders)
            {
                auto track = sender->track();
                if (track)
                {
                    if (force_reset)
                    {
                        // Force notify observers
                        // Was it disabled too early?
                        // Without this microphone icon in Win's taskbar will stay
                        track->set_enabled(true);
                    }
                    track->set_enabled(enable);
                }
            }
            self->mPendingJobs--;
        }
    });
}

void LLWebRTCPeerConnectionImpl::resetMute()
{
    switch(mMute)
    {
    case MUTE_MUTED:
         setMute(true);
         break;
    case MUTE_UNMUTED:
         setMute(false);
         break;
    default:
        break;
    }
}

void LLWebRTCPeerConnectionImpl::setReceiveVolume(float volume)
{
    mPendingJobs++;
    mWebRTCImpl->PostSignalingTask(
        [this, volume]()
        {
            if (mPeerConnection)
            {
                auto receivers = mPeerConnection->GetReceivers();

                for (auto &receiver : receivers)
                {
                    for (auto &stream : receiver->streams())
                    {
                        for (auto &track : stream->GetAudioTracks())
                        {
                            track->GetSource()->SetVolume(volume);
                        }
                    }
                }
            }
            mPendingJobs--;
        });
}

void LLWebRTCPeerConnectionImpl::setSendVolume(float volume)
{
    mPendingJobs++;
    mWebRTCImpl->PostSignalingTask(
        [this, volume]()
        {
            if (mLocalStream)
            {
                for (auto &track : mLocalStream->GetAudioTracks())
                {
                    track->GetSource()->SetVolume(volume*5.0);
                }
            }
            mPendingJobs--;
        });
}

//
// PeerConnectionObserver implementation.
//

void LLWebRTCPeerConnectionImpl::OnAddTrack(webrtc::scoped_refptr<webrtc::RtpReceiverInterface>                     receiver,
                                            const std::vector<webrtc::scoped_refptr<webrtc::MediaStreamInterface>> &streams)
{
    RTC_LOG(LS_INFO) << __FUNCTION__ << " " << receiver->id();
    webrtc::RtpParameters      params;
    webrtc::RtpCodecParameters codecparam;
    codecparam.name                       = "opus";
    codecparam.kind                       = webrtc::MediaType::AUDIO;
    codecparam.clock_rate                 = 48000;
    codecparam.num_channels               = 2;
    codecparam.parameters["stereo"]       = "1";
    codecparam.parameters["sprop-stereo"] = "1";
    params.codecs.push_back(codecparam);
    receiver->SetParameters(params);
}

void LLWebRTCPeerConnectionImpl::OnRemoveTrack(webrtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver)
{
    RTC_LOG(LS_INFO) << __FUNCTION__ << " " << receiver->id();
}

void LLWebRTCPeerConnectionImpl::OnDataChannel(webrtc::scoped_refptr<webrtc::DataChannelInterface> channel)
{
    if (mDataChannel)
    {
        mDataChannel->UnregisterObserver();
    }
    mDataChannel = channel;
    channel->RegisterObserver(this);
}

void LLWebRTCPeerConnectionImpl::OnIceGatheringChange(webrtc::PeerConnectionInterface::IceGatheringState new_state)
{
    LLWebRTCSignalingObserver::EIceGatheringState webrtc_new_state = LLWebRTCSignalingObserver::EIceGatheringState::ICE_GATHERING_NEW;
    switch (new_state)
    {
        case webrtc::PeerConnectionInterface::IceGatheringState::kIceGatheringNew:
            webrtc_new_state = LLWebRTCSignalingObserver::EIceGatheringState::ICE_GATHERING_NEW;
            break;
        case webrtc::PeerConnectionInterface::IceGatheringState::kIceGatheringGathering:
            webrtc_new_state = LLWebRTCSignalingObserver::EIceGatheringState::ICE_GATHERING_GATHERING;
            break;
        case webrtc::PeerConnectionInterface::IceGatheringState::kIceGatheringComplete:
            webrtc_new_state = LLWebRTCSignalingObserver::EIceGatheringState::ICE_GATHERING_COMPLETE;
            break;
        default:
            RTC_LOG(LS_ERROR) << __FUNCTION__ << " Bad Ice Gathering State" << new_state;
            webrtc_new_state = LLWebRTCSignalingObserver::EIceGatheringState::ICE_GATHERING_NEW;
            return;
    }

    if (mAnswerReceived)
    {
        for (auto &observer : mSignalingObserverList)
        {
            observer->OnIceGatheringState(webrtc_new_state);
        }
    }
}

static const webrtc::TimeDelta DISCONNECT_RENEGOTIATE_DELAY = webrtc::TimeDelta::Millis(10000);

// Called any time the PeerConnectionState changes.
void LLWebRTCPeerConnectionImpl::OnConnectionChange(webrtc::PeerConnectionInterface::PeerConnectionState new_state)
{
    RTC_LOG(LS_ERROR) << __FUNCTION__ << " Peer Connection State Change " << new_state;

    mPeerConnectionState = new_state;

    switch (new_state)
    {
        case webrtc::PeerConnectionInterface::PeerConnectionState::kConnected:
        {
            // Audio is established now -- start playout for this connection.
            // (Capture normally follows voice-enabled state, so it's already running;
            // startPlayout() starts it only for "stop capture while muted".)
            // Doing playout here rather than at connection creation
            // avoids running the output device with no decoded audio
            // during the handshake (heard as a buzz).
            mWebRTCImpl->startPlayout();
            mPendingJobs++;
            webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl> self(this);
            if (!mWebRTCImpl->PostWorkerTask([self]()
            {
                for (auto &observer : self->mSignalingObserverList)
                {
                    observer->OnAudioEstablished(self.get());
                }
                self->mPendingJobs--;
            }))
            {
                // llwebrtc is terminating; this connection is about to be closed.
                mPendingJobs--;
            }
            break;
        }

        case webrtc::PeerConnectionInterface::PeerConnectionState::kFailed:
        {
            for (auto &observer : mSignalingObserverList)
            {
                observer->OnRenegotiationNeeded();
            }
            break;
        }
        case webrtc::PeerConnectionInterface::PeerConnectionState::kDisconnected:
        {
            // Wait 10 seconds before renegotiating in case the connection recovers on its own.
            // Use a sequence count so that only the most recent disconnect transition can trigger
            // a renegotiation, avoiding stale delayed tasks from earlier disconnect/reconnect cycles.
            uint32_t disconnect_count = ++mDisconnectCount;
            mWebRTCImpl->PostDelayedSignalingTask(
                [this, disconnect_count]()
                {
                    if (disconnect_count == mDisconnectCount
                        && mPeerConnectionState == webrtc::PeerConnectionInterface::PeerConnectionState::kDisconnected)
                    {
                        for (auto &observer : mSignalingObserverList)
                        {
                            observer->OnRenegotiationNeeded();
                        }
                    }
                },
                DISCONNECT_RENEGOTIATE_DELAY);
            break;
        }
        default:
        {
            break;
        }
    }
}

// Convert an ICE candidate into a string appropriate for trickling
// to the Secondlife WebRTC server via the sim.
static std::string iceCandidateToTrickleString(const webrtc::IceCandidateInterface *candidate)
{
    std::ostringstream candidate_stream;

    candidate_stream <<
    candidate->candidate().foundation() << " " <<
    std::to_string(candidate->candidate().component()) << " " <<
    candidate->candidate().protocol() << " " <<
    std::to_string(candidate->candidate().priority()) << " " <<
    candidate->candidate().address().ipaddr().ToString() << " " <<
    candidate->candidate().address().PortAsString() << " typ ";

    if (candidate->candidate().type() == webrtc::IceCandidateType::kHost)
    {
        candidate_stream << "host";
    }
    else if (candidate->candidate().type() == webrtc::IceCandidateType::kSrflx)
    {
        candidate_stream << "srflx " <<
        "raddr " << candidate->candidate().related_address().ipaddr().ToString() << " " <<
        "rport " << candidate->candidate().related_address().PortAsString();
    }
    else if (candidate->candidate().type() == webrtc::IceCandidateType::kRelay)
    {
        candidate_stream << "relay " <<
        "raddr " << candidate->candidate().related_address().ipaddr().ToString() << " " <<
        "rport " << candidate->candidate().related_address().PortAsString();
    }
    else if (candidate->candidate().type() == webrtc::IceCandidateType::kPrflx)
    {
        candidate_stream << "prflx " <<
        "raddr " << candidate->candidate().related_address().ipaddr().ToString() << " " <<
        "rport " << candidate->candidate().related_address().PortAsString();
    }
    else {
        RTC_LOG(LS_ERROR) << __FUNCTION__ << " Unknown candidate type " << candidate->candidate().type();
    }
    if (candidate->candidate().protocol() == "tcp")
    {
        candidate_stream << " tcptype " << candidate->candidate().tcptype();
    }

    return candidate_stream.str();
}

// The webrtc library has a new ice candidate.
void LLWebRTCPeerConnectionImpl::OnIceCandidate(const webrtc::IceCandidateInterface *candidate)
{
    RTC_LOG(LS_INFO) << __FUNCTION__ << " " << candidate->sdp_mline_index();

    if (!candidate)
    {
        RTC_LOG(LS_ERROR) << __FUNCTION__ << " No Ice Candidate Given";
        return;
    }
    if (mAnswerReceived)
    {
        // We've already received an answer SDP from the Secondlife WebRTC server
        // so simply tell observers about our new ice candidate.
        for (auto &observer : mSignalingObserverList)
        {
            LLWebRTCIceCandidate ice_candidate;
            ice_candidate.mCandidate  = iceCandidateToTrickleString(candidate);
            ice_candidate.mMLineIndex = candidate->sdp_mline_index();
            ice_candidate.mSdpMid     = candidate->sdp_mid();
            observer->OnIceCandidate(ice_candidate);
        }
    }
    else
    {
        // As we've not yet received our answer, cache the candidate.
        mCachedIceCandidates.push_back(
            webrtc::CreateIceCandidate(candidate->sdp_mid(),
                                       candidate->sdp_mline_index(),
                                       candidate->candidate()));
    }
}

//
// CreateSessionDescriptionObserver implementation.
//
void LLWebRTCPeerConnectionImpl::OnSuccess(webrtc::SessionDescriptionInterface *desc)
{
    std::string sdp;
    desc->ToString(&sdp);
    RTC_LOG(LS_INFO) << sdp;
    ;
    // mangle the sdp as this is the only way currently to bump up
    // the send audio rate to 48k
    std::istringstream sdp_stream(sdp);
    std::ostringstream sdp_mangled_stream;
    std::string        sdp_line;
    std::string opus_payload;
    while (std::getline(sdp_stream, sdp_line))
    {
        int bandwidth  = 0;
        int payload_id = 0;
        // force mono down, stereo up
        if (std::sscanf(sdp_line.c_str(), "a=rtpmap:%i opus/%i/2", &payload_id, &bandwidth) == 2)
        {
            opus_payload = std::to_string(payload_id);
            sdp_mangled_stream << "a=rtpmap:" << opus_payload << " opus/48000/2" << "\n";
        }
        else if (sdp_line.find("a=fmtp:" + opus_payload) == 0)
        {
            sdp_mangled_stream << sdp_line << "a=fmtp:" << opus_payload
            << " minptime=10;useinbandfec=1;stereo=1;sprop-stereo=1;maxplaybackrate=48000;sprop-maxplaybackrate=48000;sprop-maxcapturerate=48000\n";
        }
        else
        {
            sdp_mangled_stream << sdp_line << "\n";
        }
    }

    RTC_LOG(LS_INFO) << __FUNCTION__ << " Local SDP: " << sdp_mangled_stream.str();
    std::string mangled_sdp = sdp_mangled_stream.str();
    for (auto &observer : mSignalingObserverList)
    {
        observer->OnOfferAvailable(mangled_sdp);
    }

   mPeerConnection->SetLocalDescription(std::unique_ptr<webrtc::SessionDescriptionInterface>(
                                                     webrtc::CreateSessionDescription(webrtc::SdpType::kOffer, mangled_sdp)),
                                                 webrtc::scoped_refptr<webrtc::SetLocalDescriptionObserverInterface>(this));

}

void LLWebRTCPeerConnectionImpl::OnFailure(webrtc::RTCError error)
{
    RTC_LOG(LS_ERROR) << ToString(error.type()) << ": " << error.message();
    for (auto &observer : mSignalingObserverList)
    {
        observer->OnRenegotiationNeeded();
    }
}

//
// SetRemoteDescriptionObserverInterface implementation.
//
void LLWebRTCPeerConnectionImpl::OnSetRemoteDescriptionComplete(webrtc::RTCError error)
{
    // we've received an answer SDP from the sim.

    RTC_LOG(LS_INFO) << __FUNCTION__ << " " << mPeerConnection->signaling_state();
    if (!error.ok())
    {
        RTC_LOG(LS_ERROR) << ToString(error.type()) << ": " << error.message();
        for (auto &observer : mSignalingObserverList)
        {
            observer->OnRenegotiationNeeded();
        }
        return;
    }
    mAnswerReceived = true;

    // tell the observers about any cached ICE candidates.
    for (auto &observer : mSignalingObserverList)
    {
        for (auto &candidate : mCachedIceCandidates)
        {
            LLWebRTCIceCandidate ice_candidate;
            ice_candidate.mCandidate  = iceCandidateToTrickleString(candidate.get());
            ice_candidate.mMLineIndex = candidate->sdp_mline_index();
            ice_candidate.mSdpMid     = candidate->sdp_mid();
            observer->OnIceCandidate(ice_candidate);
        }
    }
    mCachedIceCandidates.clear();
    if (mPeerConnection)
    {
        OnIceGatheringChange(mPeerConnection->ice_gathering_state());
    }

}

//
// SetLocalDescriptionObserverInterface implementation.
//
void LLWebRTCPeerConnectionImpl::OnSetLocalDescriptionComplete(webrtc::RTCError error)
{
}

//
// DataChannelObserver implementation
//

void LLWebRTCPeerConnectionImpl::OnStateChange()
{
    if (!mDataChannel)
    {
        return;
    }
    RTC_LOG(LS_INFO) << __FUNCTION__ << " Data Channel State: " << webrtc::DataChannelInterface::DataStateString(mDataChannel->state());
    switch (mDataChannel->state())
    {
        case webrtc::DataChannelInterface::kOpen:
            RTC_LOG(LS_VERBOSE) << __FUNCTION__ << " Data Channel State Open";
            for (auto &observer : mSignalingObserverList)
            {
                observer->OnDataChannelReady(this);
            }
            break;
        case webrtc::DataChannelInterface::kConnecting:
            RTC_LOG(LS_VERBOSE) << __FUNCTION__ << " Data Channel State Connecting";
            break;
        case webrtc::DataChannelInterface::kClosing:
            RTC_LOG(LS_VERBOSE) << __FUNCTION__ << " Data Channel State closing";
            break;
        case webrtc::DataChannelInterface::kClosed:
            RTC_LOG(LS_VERBOSE) << __FUNCTION__ << " Data Channel State closed";
            break;
        default:
            break;
    }
}

void LLWebRTCPeerConnectionImpl::OnMessage(const webrtc::DataBuffer& buffer)
{
    std::string data((const char*)buffer.data.cdata(), buffer.size());
    for (auto &observer : mDataObserverList)
    {
        observer->OnDataReceived(data, buffer.binary);
    }
}

//
// LLWebRTCDataInterface
//

void LLWebRTCPeerConnectionImpl::sendData(const std::string& data, bool binary)
{
    if (mDataChannel)
    {
        webrtc::CopyOnWriteBuffer cowBuffer(data.data(), data.length());
        webrtc::DataBuffer     buffer(cowBuffer, binary);
        mPendingJobs++;
        if (!mWebRTCImpl->PostNetworkTask([this, buffer]() {
                if (mDataChannel)
                {
                    mDataChannel->Send(buffer);
                }
                mPendingJobs--;
            }))
        {
            mPendingJobs--;
        }
    }
}

void LLWebRTCPeerConnectionImpl::setDataObserver(LLWebRTCDataObserver* observer)
{
    mDataObserverList.emplace_back(observer);
}

void LLWebRTCPeerConnectionImpl::unsetDataObserver(LLWebRTCDataObserver* observer)
{
    std::vector<LLWebRTCDataObserver *>::iterator it =
    std::find(mDataObserverList.begin(), mDataObserverList.end(), observer);
    if (it != mDataObserverList.end())
    {
        mDataObserverList.erase(it);
    }
}

class LLStatsCollectorCallback : public webrtc::RTCStatsCollectorCallback
{
public:
    typedef std::function<void(const LLWebRTCStatsMap&)> StatsCallback;

    LLStatsCollectorCallback(StatsCallback callback) : callback_(callback) {}

    void OnStatsDelivered(const webrtc::scoped_refptr<const webrtc::RTCStatsReport>& report) override
    {
        if (callback_)
        {
            // Transform RTCStatsReport stats to simple map
            LLWebRTCStatsMap stats_map;
            for (const auto& stats : *report)
            {
                std::map<std::string, std::string> stat_attributes;

                // Convert each attribute to string format
                for (const auto& attribute : stats.Attributes())
                {
                    stat_attributes[attribute.name()] = attribute.ToString();
                }
                stats_map[stats.id()] = stat_attributes;
            }
            callback_(stats_map);
        }
    }

private:
    StatsCallback callback_;
};

void LLWebRTCPeerConnectionImpl::gatherConnectionStats()
{
    if (!mPeerConnection)
    {
        return;
    }

    webrtc::scoped_refptr<LLWebRTCPeerConnectionImpl> self(this);
    mWebRTCImpl->PostSignalingTask(
        [self]()
    {
        if (!self->mPeerConnection
            || self->mShuttingDown
            || self->mPeerConnectionState != webrtc::PeerConnectionInterface::PeerConnectionState::kConnected
            || self->mStatsRequestPending) // signaling thread only
        {
            return;
        }

        self->mStatsRequestPending = true;

        auto stats_callback = webrtc::make_ref_counted<LLStatsCollectorCallback>(
            [self](const LLWebRTCStatsMap& generic_stats)
        {
            self->mStatsRequestPending = false;

            // This can be delivered inline from PeerConnection::Close(), which
            // flushes pending stats requests as it tears down.  Don't call out
            // to the observers in that case -- we're on our way out.
            if (!self->mPeerConnection || self->mShuttingDown)
            {
                return;
            }

            for (auto& observer : self->mSignalingObserverList)
            {
                observer->OnStatsDelivered(generic_stats);
            }
        });

        self->mPeerConnection->GetStats(stats_callback.get());
    });
}

LLWebRTCImpl * gWebRTCImpl = nullptr;
LLWebRTCDeviceInterface * getDeviceInterface()
{
    return gWebRTCImpl;
}

bool getAudioDeviceStateForTesting(LLWebRTCAudioDeviceState& state)
{
    return gWebRTCImpl && gWebRTCImpl->getAudioDeviceState(state);
}

LLWebRTCPeerConnectionInterface* newPeerConnection()
{
    if (!gWebRTCImpl)
    {
        return nullptr;
    }
    return gWebRTCImpl->newPeerConnection();
}

void freePeerConnection(LLWebRTCPeerConnectionInterface* peer_connection)
{
    // After terminate() the connection has already been destroyed, so the
    // pointer must not be touched.
    if (!gWebRTCImpl)
    {
        return;
    }
    gWebRTCImpl->freePeerConnection(peer_connection);
}


void init(LLWebRTCLogCallback* logCallback)
{
    if (gWebRTCImpl)
    {
        return;
    }
    gWebRTCImpl = new LLWebRTCImpl(logCallback);
    gWebRTCImpl->init();
}

void terminate()
{
    if (gWebRTCImpl)
    {
        if (gWebRTCImpl->terminate())
        {
            delete gWebRTCImpl;
        }
        // Otherwise shutdown timed out and was left to a detached thread that is
        // still using this object -- and the webrtc threads it owns -- so it's
        // intentionally leaked.  Deleting it would hand that thread a freed
        // object to finish shutting down with.
        gWebRTCImpl = nullptr;
    }
}

}  // namespace llwebrtc
