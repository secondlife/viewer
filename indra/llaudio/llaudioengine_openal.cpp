/**
 * @file audioengine_openal.cpp
 * @brief implementation of audio engine using OpenAL
 * support as a OpenAL 3D implementation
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

#include "linden_common.h"
#include "lldir.h"

#include "llaudioengine_openal.h"
#include "lllistener_openal.h"

#include <algorithm>
#include <cstring>
#include <thread>


const float LLAudioEngine_OpenAL::WIND_BUFFER_SIZE_SEC = 0.05f;

LLAudioEngine_OpenAL::LLAudioEngine_OpenAL()
    :
    mWindGen(NULL),
    mWindBuf(NULL),
    mWindBufFreq(0),
    mWindBufSamples(0),
    mWindBufBytes(0),
    mWindSource(AL_NONE),
    mNumEmptyWindALBuffers(MAX_NUM_WIND_BUFFERS),
    mALDevice(NULL),
    mHasReopenExt(false),
    mReopenDeviceSOFT(NULL),
    mHasSystemEventsExt(false),
    mEventControlSOFT(NULL),
    mEventCallbackSOFT(NULL),
    mDefaultDeviceChanged(false),
    mHasCallbackBufferExt(false),
    mBufferCallbackSOFT(NULL)
{
}

// virtual
LLAudioEngine_OpenAL::~LLAudioEngine_OpenAL()
{
}

// virtual
bool LLAudioEngine_OpenAL::init(void* userdata, const std::string &app_title)
{
    mWindGen = NULL;
    LLAudioEngine::init(userdata, app_title);

    if(!alutInit(NULL, NULL))
    {
        LL_WARNS() << "LLAudioEngine_OpenAL::init() ALUT initialization failed: " << alutGetErrorString (alutGetError ()) << LL_ENDL;
        return false;
    }

    LL_INFOS() << "LLAudioEngine_OpenAL::init() OpenAL successfully initialized" << LL_ENDL;

    LL_INFOS() << "OpenAL version: "
        << ll_safe_string(alGetString(AL_VERSION)) << LL_ENDL;
    LL_INFOS() << "OpenAL vendor: "
        << ll_safe_string(alGetString(AL_VENDOR)) << LL_ENDL;
    LL_INFOS() << "OpenAL renderer: "
        << ll_safe_string(alGetString(AL_RENDERER)) << LL_ENDL;

    ALint major = alutGetMajorVersion ();
    ALint minor = alutGetMinorVersion ();
    LL_INFOS() << "ALUT version: " << major << "." << minor << LL_ENDL;

    ALCdevice *device = alcGetContextsDevice(alcGetCurrentContext());

    alcGetIntegerv(device, ALC_MAJOR_VERSION, 1, &major);
    alcGetIntegerv(device, ALC_MINOR_VERSION, 1, &minor);
    LL_INFOS() << "ALC version: " << major << "." << minor << LL_ENDL;

    LL_INFOS() << "ALC default device: "
        << ll_safe_string(alcGetString(device,
                           ALC_DEFAULT_DEVICE_SPECIFIER))
        << LL_ENDL;

    mALDevice = device;

    mHasReopenExt = alcIsExtensionPresent(mALDevice, "ALC_SOFT_reopen_device");
    if (mHasReopenExt)
    {
        mReopenDeviceSOFT = (LPALCREOPENDEVICESOFT)alcGetProcAddress(mALDevice, "alcReopenDeviceSOFT");
        mHasReopenExt = (mReopenDeviceSOFT != NULL);
    }
    LL_INFOS() << "ALC_SOFT_reopen_device " << (mHasReopenExt ? "supported" : "NOT supported") << LL_ENDL;

    mHasSystemEventsExt = alcIsExtensionPresent(mALDevice, "ALC_SOFT_system_events");
    if (mHasSystemEventsExt)
    {
        mEventControlSOFT = (LPALCEVENTCONTROLSOFT)alcGetProcAddress(mALDevice, "alcEventControlSOFT");
        mEventCallbackSOFT = (LPALCEVENTCALLBACKSOFT)alcGetProcAddress(mALDevice, "alcEventCallbackSOFT");
        mHasSystemEventsExt = (mEventControlSOFT != NULL && mEventCallbackSOFT != NULL);
    }
    LL_INFOS() << "ALC_SOFT_system_events " << (mHasSystemEventsExt ? "supported" : "NOT supported") << LL_ENDL;

    if (mHasReopenExt && mHasSystemEventsExt)
    {
        mEventCallbackSOFT(&LLAudioEngine_OpenAL::onDeviceEventSOFT, this);
        ALCenum events[] = { ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT };
        mEventControlSOFT(1, events, ALC_TRUE);
        LL_INFOS() << "Registered for ALC default-device-change notifications" << LL_ENDL;
    }
    else
    {
        LL_INFOS() << "Dynamic OS default output device following is not available; "
            << "a viewer restart will be needed to pick up default device changes" << LL_ENDL;
    }

    mHasCallbackBufferExt = alIsExtensionPresent("AL_SOFT_callback_buffer") && alIsExtensionPresent("AL_EXT_FLOAT32");
    if (mHasCallbackBufferExt)
    {
        mBufferCallbackSOFT = (LPALBUFFERCALLBACKSOFT)alGetProcAddress("alBufferCallbackSOFT");
        mHasCallbackBufferExt = (mBufferCallbackSOFT != NULL);
    }
    LL_INFOS() << "AL_SOFT_callback_buffer " << (mHasCallbackBufferExt ? "supported" : "NOT supported")
        << " (needed for viewer-side embedded browser audio)" << LL_ENDL;

    return true;
}

// virtual
std::string LLAudioEngine_OpenAL::getDriverName(bool verbose)
{
    ALCdevice *device = alcGetContextsDevice(alcGetCurrentContext());
    std::ostringstream version;

    version <<
        "OpenAL";

    if (verbose)
    {
        version <<
            ", version " <<
            ll_safe_string(alGetString(AL_VERSION)) <<
            " / " <<
            ll_safe_string(alGetString(AL_VENDOR)) <<
            " / " <<
            ll_safe_string(alGetString(AL_RENDERER));

        if (device)
            version <<
                ": " <<
                ll_safe_string(alcGetString(device,
                    ALC_DEFAULT_DEVICE_SPECIFIER));
    }

    return version.str();
}

// virtual
void LLAudioEngine_OpenAL::allocateListener()
{
    mListenerp = (LLListener *) new LLListener_OpenAL();
    if(!mListenerp)
    {
        LL_WARNS() << "LLAudioEngine_OpenAL::allocateListener() Listener creation failed" << LL_ENDL;
    }
}

// virtual
void LLAudioEngine_OpenAL::idle()
{
    LLAudioEngine::idle();

    updateStreamedSources();

    if (mDefaultDeviceChanged)
    {
        mDefaultDeviceChanged = false;
        reopenOnDefaultDevice();
    }
}

// static
void ALC_APIENTRY LLAudioEngine_OpenAL::onDeviceEventSOFT(ALCenum eventType, ALCenum /*deviceType*/,
                                                            ALCdevice* /*device*/, ALCsizei /*length*/,
                                                            const ALCchar* /*message*/, void* userParam) noexcept
{
    // This may run on OpenAL's internal thread, so just flip the mDefaultDeviceChanged flag
    // and handle device change in idle().
    if (eventType == ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT)
    {
        LLAudioEngine_OpenAL* self = static_cast<LLAudioEngine_OpenAL*>(userParam);
        if (self)
        {
            self->mDefaultDeviceChanged = true;
        }
    }
}

void LLAudioEngine_OpenAL::reopenOnDefaultDevice()
{
    std::lock_guard<std::mutex> lock(mALDeviceMutex);
    if (!mHasReopenExt || !mReopenDeviceSOFT || !mALDevice)
    {
        return;
    }

    std::string old_name = ll_safe_string(alcGetString(mALDevice, ALC_DEVICE_SPECIFIER));
    LL_INFOS() << "OS default audio device changed; reopening OpenAL device (was: "
        << old_name << ")" << LL_ENDL;

    // Clear any prior device error state so failures below report accurately.
    (void)alcGetError(mALDevice);

    if (mReopenDeviceSOFT(mALDevice, NULL, NULL))
    {
        LL_INFOS() << "OpenAL device reopened successfully, now on: "
            << ll_safe_string(alcGetString(mALDevice, ALC_DEVICE_SPECIFIER)) << LL_ENDL;
    }
    else
    {
        ALCenum error = alcGetError(mALDevice);
        LL_WARNS() << "alcReopenDeviceSOFT() failed: alc error " << error << LL_ENDL;
    }
}

// virtual
void LLAudioEngine_OpenAL::shutdown()
{
    LL_INFOS() << "About to LLAudioEngine::shutdown()" << LL_ENDL;


    {
        // Make sure any in-flight reopenOnDefaultDevice() has finished
        // before teardown.
        std::lock_guard<std::mutex> lock(mALDeviceMutex);

        if (mHasReopenExt && mHasSystemEventsExt && mEventControlSOFT && mEventCallbackSOFT)
        {
            ALCenum events[] = { ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT };
            mEventControlSOFT(1, events, ALC_FALSE);
            mEventCallbackSOFT(NULL, NULL);
        }
        mALDevice = NULL;
    }

    // Callers may still hold streamed sources; their AL objects must go before the
    // context does. The objects themselves stay valid (and silent) until released.
    for (auto& weak_source : mStreamedSources)
    {
        if (auto source = weak_source.lock())
        {
            source->releaseAL();
        }
    }
    mStreamedSources.clear();

    LLAudioEngine::shutdown();

    // If a subsequent error occurs while there is still an error recorded
    // internally, the second error will simply be ignored.
    // Clear previous error to make sure we will captuare a valid failure reason
    ALenum error = alutGetError();
    if (error != ALUT_ERROR_NO_ERROR)
    {
        LL_WARNS() << "Uncleared error state prior to shutdown: "
            << alutGetErrorString(error) << LL_ENDL;
    }

    // Mac OS' alutExit can trip over stale error state. Drain it.
    if (alcGetCurrentContext() != NULL)
    {
        // Avoid potential infinite loops.
        for (int i = 0; i < 16; ++i)
        {
            if (alGetError() == AL_NO_ERROR)
            {
                break;
            }
        }
        ALenum error = alGetError();
        if (error != AL_NO_ERROR)
        {
             LL_WARNS() << "Uncleared error state prior to shutdown: " << error << LL_ENDL;
        }
    }

    LL_INFOS() << "About to alutExit()" << LL_ENDL;
    if(!alutExit())
    {
        LL_WARNS() << "LLAudioEngine_OpenAL::shutdown() ALUT shutdown failed: " << alutGetErrorString (alutGetError ()) << LL_ENDL;
    }

    LL_INFOS() << "LLAudioEngine_OpenAL::shutdown() OpenAL successfully shut down" << LL_ENDL;

    delete mListenerp;
    mListenerp = NULL;
}

LLAudioBuffer *LLAudioEngine_OpenAL::createBuffer()
{
    return new LLAudioBufferOpenAL();
}

LLAudioChannel *LLAudioEngine_OpenAL::createChannel()
{
    return new LLAudioChannelOpenAL();
}

void LLAudioEngine_OpenAL::setInternalGain(F32 gain)
{
    //LL_INFOS() << "LLAudioEngine_OpenAL::setInternalGain() Gain: " << gain << LL_ENDL;
    alListenerf(AL_GAIN, gain);
}

LLAudioChannelOpenAL::LLAudioChannelOpenAL()
    :
    mALSource(AL_NONE),
    mLastSamplePos(0)
{
    alGenSources(1, &mALSource);
}

LLAudioChannelOpenAL::~LLAudioChannelOpenAL()
{
    cleanup();
    alDeleteSources(1, &mALSource);
}

void LLAudioChannelOpenAL::cleanup()
{
    alSourceStop(mALSource);
    alSourcei(mALSource, AL_BUFFER, AL_NONE);

    mCurrentBufferp = NULL;
}

void LLAudioChannelOpenAL::play()
{
    if (mALSource == AL_NONE)
    {
        LL_WARNS() << "Playing without a mALSource, aborting" << LL_ENDL;
        return;
    }

    if(!isPlaying())
    {
        alSourcePlay(mALSource);
        getSource()->setPlayedOnce(true);
    }
}

void LLAudioChannelOpenAL::playSynced(LLAudioChannel *channelp)
{
    if (channelp)
    {
        LLAudioChannelOpenAL *masterchannelp =
            (LLAudioChannelOpenAL*)channelp;
        if (mALSource != AL_NONE &&
            masterchannelp->mALSource != AL_NONE)
        {
            // we have channels allocated to master and slave
            ALfloat master_offset;
            alGetSourcef(masterchannelp->mALSource, AL_SEC_OFFSET,
                     &master_offset);

            LL_INFOS() << "Syncing with master at " << master_offset
                << "sec" << LL_ENDL;
            // *TODO: detect when this fails, maybe use AL_SAMPLE_
            alSourcef(mALSource, AL_SEC_OFFSET, master_offset);
        }
    }
    play();
}

bool LLAudioChannelOpenAL::isPlaying()
{
    if (mALSource != AL_NONE)
    {
        ALint state;
        alGetSourcei(mALSource, AL_SOURCE_STATE, &state);
        if(state == AL_PLAYING)
        {
            return true;
        }
    }

    return false;
}

bool LLAudioChannelOpenAL::updateBuffer()
{
    if (!mCurrentSourcep)
    {
        // This channel isn't associated with any source, nothing
        // to be updated
        return false;
    }

    if (LLAudioChannel::updateBuffer())
    {
        // Base class update returned true, which means that we need to actually
        // set up the source for a different buffer.
        LLAudioBufferOpenAL *bufferp = (LLAudioBufferOpenAL *)mCurrentSourcep->getCurrentBuffer();
        ALuint buffer = bufferp->getBuffer();
        alSourcei(mALSource, AL_BUFFER, buffer);
        mLastSamplePos = 0;
    }

    if (mCurrentSourcep)
    {
        alSourcef(mALSource, AL_GAIN,
              mCurrentSourcep->getGain() * getSecondaryGain());
        alSourcei(mALSource, AL_LOOPING,
              mCurrentSourcep->isLoop() ? AL_TRUE : AL_FALSE);
        alSourcef(mALSource, AL_ROLLOFF_FACTOR,
              gAudiop->mListenerp->getRolloffFactor());
    }

    return true;
}


void LLAudioChannelOpenAL::updateLoop()
{
    if (mALSource == AL_NONE)
    {
        return;
    }

    // Hack:  We keep track of whether we looped or not by seeing when the
    // sample position looks like it's going backwards.  Not reliable; may
    // yield false negatives.
    //
    ALint cur_pos;
    alGetSourcei(mALSource, AL_SAMPLE_OFFSET, &cur_pos);
    if (cur_pos < mLastSamplePos)
    {
        mLoopedThisFrame = true;
    }
    mLastSamplePos = cur_pos;
}


void LLAudioChannelOpenAL::update3DPosition()
{
    if(!mCurrentSourcep)
    {
        return;
    }
    if (mCurrentSourcep->isForcedPriority())
    {
        alSource3f(mALSource, AL_POSITION, 0.0, 0.0, 0.0);
        alSource3f(mALSource, AL_VELOCITY, 0.0, 0.0, 0.0);
        alSourcei (mALSource, AL_SOURCE_RELATIVE, AL_TRUE);
    } else {
        LLVector3 float_pos;
        float_pos.setVec(mCurrentSourcep->getPositionGlobal());
        alSourcefv(mALSource, AL_POSITION, float_pos.mV);
        alSourcefv(mALSource, AL_VELOCITY, mCurrentSourcep->getVelocity().mV);
        alSourcei (mALSource, AL_SOURCE_RELATIVE, AL_FALSE);
    }

    alSourcef(mALSource, AL_GAIN, mCurrentSourcep->getGain() * getSecondaryGain());
}

LLAudioBufferOpenAL::LLAudioBufferOpenAL()
{
    mALBuffer = AL_NONE;
}

LLAudioBufferOpenAL::~LLAudioBufferOpenAL()
{
    cleanup();
}

void LLAudioBufferOpenAL::cleanup()
{
    if(mALBuffer != AL_NONE)
    {
        alDeleteBuffers(1, &mALBuffer);
        mALBuffer = AL_NONE;
    }
}

bool LLAudioBufferOpenAL::loadWAV(const std::string& filename)
{
    cleanup();
    mALBuffer = alutCreateBufferFromFile(filename.c_str());
    if(mALBuffer == AL_NONE)
    {
        ALenum error = alutGetError();
        if (gDirUtilp->fileExists(filename))
        {
            LL_WARNS() <<
                "LLAudioBufferOpenAL::loadWAV() Error loading "
                << filename
                << " " << alutGetErrorString(error) << LL_ENDL;
        }
        else
        {
            // It's common for the file to not actually exist.
            LL_DEBUGS() <<
                "LLAudioBufferOpenAL::loadWAV() Error loading "
                 << filename
                 << " " << alutGetErrorString(error) << LL_ENDL;
        }
        return false;
    }

    return true;
}

bool LLAudioBufferOpenAL::loadWAV(const std::vector<U8>& wav_data)
{
    cleanup();
    mALBuffer = alutCreateBufferFromFileImage(wav_data.data(), (ALsizei)wav_data.size());
    if (mALBuffer == AL_NONE)
    {
        ALenum error = alutGetError();
        LL_WARNS() << "LLAudioBufferOpenAL::loadWAV() Error loading from memory: "
            << alutGetErrorString(error) << LL_ENDL;
        return false;
    }
    return true;
}

U32 LLAudioBufferOpenAL::getLength()
{
    if(mALBuffer == AL_NONE)
    {
        return 0;
    }
    ALint length;
    alGetBufferi(mALBuffer, AL_SIZE, &length);
    return length / 2; // convert size in bytes to size in (16-bit) samples
}

// ------------

bool LLAudioEngine_OpenAL::initWind()
{
    ALenum error;
    LL_INFOS() << "LLAudioEngine_OpenAL::initWind() start" << LL_ENDL;

    mNumEmptyWindALBuffers = MAX_NUM_WIND_BUFFERS;

    alGetError(); /* clear error */

    alGenSources(1,&mWindSource);

    if((error=alGetError()) != AL_NO_ERROR)
    {
        LL_WARNS() << "LLAudioEngine_OpenAL::initWind() Error creating wind sources: "<<error<<LL_ENDL;
    }

    mWindGen = new LLWindGen<WIND_SAMPLE_T>;

    mWindBufFreq = mWindGen->getInputSamplingRate();
    mWindBufSamples = llceil(mWindBufFreq * WIND_BUFFER_SIZE_SEC);
    mWindBufBytes = mWindBufSamples * 2 /*stereo*/ * sizeof(WIND_SAMPLE_T);

    mWindBuf = new WIND_SAMPLE_T [mWindBufSamples * 2 /*stereo*/];

    if(mWindBuf==NULL)
    {
        LL_ERRS() << "LLAudioEngine_OpenAL::initWind() Error creating wind memory buffer" << LL_ENDL;
        return false;
    }

    LL_INFOS() << "LLAudioEngine_OpenAL::initWind() done" << LL_ENDL;

    return true;
}

void LLAudioEngine_OpenAL::cleanupWind()
{
    LL_INFOS() << "LLAudioEngine_OpenAL::cleanupWind()" << LL_ENDL;

    if (mWindSource != AL_NONE)
    {
        // detach and delete all outstanding buffers on the wind source
        alSourceStop(mWindSource);
        ALint processed;
        alGetSourcei(mWindSource, AL_BUFFERS_PROCESSED, &processed);
        while (processed--)
        {
            ALuint buffer = AL_NONE;
            alSourceUnqueueBuffers(mWindSource, 1, &buffer);
            alDeleteBuffers(1, &buffer);
        }

        // delete the wind source itself
        alDeleteSources(1, &mWindSource);

        mWindSource = AL_NONE;
    }

    delete[] mWindBuf;
    mWindBuf = NULL;

    delete mWindGen;
    mWindGen = NULL;
}

void LLAudioEngine_OpenAL::updateWind(LLVector3 wind_vec, F32 camera_altitude)
{
    LLVector3 wind_pos;
    F64 pitch;
    F64 center_freq;
    ALenum error;

    if (!mEnableWind)
        return;

    if(!mWindBuf)
        return;

    if (mWindUpdateTimer.checkExpirationAndReset(LL_WIND_UPDATE_INTERVAL))
    {

        // wind comes in as Linden coordinate (+X = forward, +Y = left, +Z = up)
        // need to convert this to the conventional orientation DS3D and OpenAL use
        // where +X = right, +Y = up, +Z = backwards

        wind_vec.setVec(-wind_vec.mV[1], wind_vec.mV[2], -wind_vec.mV[0]);

        pitch = 1.0 + mapWindVecToPitch(wind_vec);
        center_freq = 80.0 * pow(pitch,2.5*(mapWindVecToGain(wind_vec)+1.0));

        mWindGen->mTargetFreq = (F32)center_freq;
        mWindGen->mTargetGain = (F32)mapWindVecToGain(wind_vec) * mMaxWindGain;
        mWindGen->mTargetPanGainR = (F32)mapWindVecToPan(wind_vec);

        alSourcei(mWindSource, AL_LOOPING, AL_FALSE);
        alSource3f(mWindSource, AL_POSITION, 0.0, 0.0, 0.0);
        alSource3f(mWindSource, AL_VELOCITY, 0.0, 0.0, 0.0);
        alSourcef(mWindSource, AL_ROLLOFF_FACTOR, 0.0);
        alSourcei(mWindSource, AL_SOURCE_RELATIVE, AL_TRUE);
    }

    // ok lets make a wind buffer now

    ALint processed, queued, unprocessed;
    alGetSourcei(mWindSource, AL_BUFFERS_PROCESSED, &processed);
    alGetSourcei(mWindSource, AL_BUFFERS_QUEUED, &queued);
    unprocessed = queued - processed;

    // ensure that there are always at least 3x as many filled buffers
    // queued as we managed to empty since last time.
    mNumEmptyWindALBuffers = llmin(mNumEmptyWindALBuffers + processed * 3 - unprocessed, MAX_NUM_WIND_BUFFERS-unprocessed);
    mNumEmptyWindALBuffers = llmax(mNumEmptyWindALBuffers, 0);

    //LL_INFOS() << "mNumEmptyWindALBuffers: " << mNumEmptyWindALBuffers    <<" (" << unprocessed << ":" << processed << ")" << LL_ENDL;

    while(processed--) // unqueue old buffers
    {
        ALuint buffer;
        ALenum error;
        alGetError(); /* clear error */
        alSourceUnqueueBuffers(mWindSource, 1, &buffer);
        error = alGetError();
        if(error != AL_NO_ERROR)
        {
            LL_WARNS() << "LLAudioEngine_OpenAL::updateWind() error swapping (unqueuing) buffers" << LL_ENDL;
        }
        else
        {
            alDeleteBuffers(1, &buffer);
        }
    }

    unprocessed += mNumEmptyWindALBuffers;
    while (mNumEmptyWindALBuffers > 0) // fill+queue new buffers
    {
        ALuint buffer;
        alGetError(); /* clear error */
        alGenBuffers(1,&buffer);
        if((error=alGetError()) != AL_NO_ERROR)
        {
            LL_WARNS() << "LLAudioEngine_OpenAL::updateWind() Error creating wind buffer: " << error << LL_ENDL;
            break;
        }

        alBufferData(buffer,
                 AL_FORMAT_STEREO_FLOAT32,
                 mWindGen->windGenerate(mWindBuf,
                            mWindBufSamples),
                 mWindBufBytes,
                 mWindBufFreq);
        error = alGetError();
        if(error != AL_NO_ERROR)
        {
            LL_WARNS() << "LLAudioEngine_OpenAL::updateWind() error swapping (bufferdata) buffers" << LL_ENDL;
        }

        alSourceQueueBuffers(mWindSource, 1, &buffer);
        error = alGetError();
        if(error != AL_NO_ERROR)
        {
            LL_WARNS() << "LLAudioEngine_OpenAL::updateWind() error swapping (queuing) buffers" << LL_ENDL;
        }

        --mNumEmptyWindALBuffers;
    }

    ALint playing;
    alGetSourcei(mWindSource, AL_SOURCE_STATE, &playing);
    if(playing != AL_PLAYING)
    {
        alSourcePlay(mWindSource);

        LL_DEBUGS() << "Wind had stopped - probably ran out of buffers - restarting: " << (unprocessed+mNumEmptyWindALBuffers) << " now queued." << LL_ENDL;
    }
}

// ------------

std::shared_ptr<LLStreamedAudioSource> LLAudioEngine_OpenAL::createStreamedSource(U32 prebuffer_ms, bool spatial)
{
    if (!mHasCallbackBufferExt)
    {
        return nullptr;
    }

    auto source = std::make_shared<LLStreamedAudioSourceOpenAL>(prebuffer_ms, spatial);
    if (!source->initAL(mBufferCallbackSOFT))
    {
        return nullptr;
    }

    mStreamedSources.erase(std::remove_if(mStreamedSources.begin(), mStreamedSources.end(),
                                          [](const std::weak_ptr<LLStreamedAudioSourceOpenAL>& w) { return w.expired(); }),
                           mStreamedSources.end());
    mStreamedSources.push_back(source);
    return source;
}

void LLAudioEngine_OpenAL::updateStreamedSources()
{
    for (auto& weak_source : mStreamedSources)
    {
        if (auto source = weak_source.lock())
        {
            source->updateAL();
        }
    }
}

LLStreamedAudioSourceOpenAL::LLStreamedAudioSourceOpenAL(U32 prebuffer_ms, bool spatial)
    : mSpatial(spatial),
      mChannels(spatial ? 1 : 2),
      mRing(RING_FRAMES * mChannels, 0.f),
      mPrebufferMs(llclamp(prebuffer_ms, 10U, MAX_LATENCY_MS / 2))
{
}

LLStreamedAudioSourceOpenAL::~LLStreamedAudioSourceOpenAL()
{
    releaseAL();
}

bool LLStreamedAudioSourceOpenAL::initAL(LPALBUFFERCALLBACKSOFT buffer_callback_fn)
{
    alGetError(); // clear

    alGenBuffers(1, &mALBuffer);
    alGenSources(1, &mALSource);
    if (alGetError() != AL_NO_ERROR)
    {
        LL_WARNS() << "Failed to allocate streamed audio source" << LL_ENDL;
        releaseAL();
        return false;
    }

    mBufferCallbackFn = buffer_callback_fn;
    specifyBuffer(DEFAULT_SAMPLE_RATE);

    // Starts pinned to the listener (a spatial source moves into the world on its first
    // setPositionGlobal()). Never distance-attenuated by OpenAL, either way: the caller's
    // own gain carries distance falloff, so it keeps its existing curve and settings
    // (MediaRollOff*) rather than switching to OpenAL's distance model. No Doppler
    // either -- it would pitch-shift a live stream and skew its buffer fill level; see
    // setPositionGlobal() for how that's kept true once the source is in the world.
    alSourcei(mALSource, AL_SOURCE_RELATIVE, AL_TRUE);
    alSource3f(mALSource, AL_POSITION, 0.f, 0.f, 0.f);
    alSource3f(mALSource, AL_VELOCITY, 0.f, 0.f, 0.f);
    alSourcef(mALSource, AL_ROLLOFF_FACTOR, 0.f);
    alSourcef(mALSource, AL_GAIN, 0.f); // silent until the caller's first setGain()

    // Plays continuously from here on: fill() hands back silence whenever there's nothing
    // to play, so the source never runs dry and stops on its own.
    alSourcePlay(mALSource);

    ALenum error = alGetError();
    if (error != AL_NO_ERROR)
    {
        LL_WARNS() << "Failed to start streamed audio source: AL error " << error << LL_ENDL;
        releaseAL();
        return false;
    }
    return true;
}

void LLStreamedAudioSourceOpenAL::specifyBuffer(U32 sample_rate)
{
    mBufferCallbackFn(mALBuffer, mSpatial ? AL_FORMAT_MONO_FLOAT32 : AL_FORMAT_STEREO_FLOAT32, sample_rate,
                      &LLStreamedAudioSourceOpenAL::bufferCallback, this);
    alSourcei(mALSource, AL_BUFFER, mALBuffer);
    mPlayRate.store(sample_rate, std::memory_order_relaxed);
}

void LLStreamedAudioSourceOpenAL::updateAL()
{
    const U32 stream_rate = mStreamRate.load(std::memory_order_relaxed);
    if (mALSource == AL_NONE || stream_rate == 0 || stream_rate == mPlayRate.load(std::memory_order_relaxed))
    {
        return;
    }

    // A callback buffer can only be re-specified while nothing is using it -- stopped, and
    // with no fill() call still in flight (see fenceCallback()). Every other source
    // property (gain, position, ...) survives this untouched.
    alGetError();
    alSourceStop(mALSource);
    fenceCallback();
    alSourcei(mALSource, AL_BUFFER, AL_NONE);
    specifyBuffer(stream_rate);
    mCallbackEnabled.store(true, std::memory_order_seq_cst);
    alSourcePlay(mALSource);

    ALenum error = alGetError();
    if (error != AL_NO_ERROR)
    {
        LL_WARNS() << "Failed to switch streamed audio source to " << stream_rate << "Hz: AL error " << error << LL_ENDL;
    }
}

void LLStreamedAudioSourceOpenAL::releaseAL()
{
    // Order matters: once the source is stopped and the buffer detached and deleted,
    // OpenAL Soft makes no further bufferCallback() calls, so `this` may then be freed.
    // fenceCallback() makes sure none is still running, too, rather than trusting
    // alSourceStop() to have waited for it. Left disabled: nothing plays after this.
    if (mALSource != AL_NONE)
    {
        alSourceStop(mALSource);
        fenceCallback();
        alSourcei(mALSource, AL_BUFFER, AL_NONE);
        alDeleteSources(1, &mALSource);
        mALSource = AL_NONE;
    }
    if (mALBuffer != AL_NONE)
    {
        alDeleteBuffers(1, &mALBuffer);
        mALBuffer = AL_NONE;
    }
}

void LLStreamedAudioSourceOpenAL::setPositionGlobal(const LLVector3d& pos_global)
{
    if (!mSpatial || mALSource == AL_NONE)
    {
        return;
    }
    if (mHeadRelative)
    {
        mHeadRelative = false;
        alSourcei(mALSource, AL_SOURCE_RELATIVE, AL_FALSE);
    }
    // Same single-precision global frame LLAudioChannelOpenAL::update3DPosition() and the
    // listener (see audio_update_listener()) already use.
    LLVector3 float_pos;
    float_pos.setVec(pos_global);
    alSourcefv(mALSource, AL_POSITION, float_pos.mV);

    // Doppler comes from the source's velocity relative to the listener's, and the
    // listener moves with the avatar (see audio_update_listener()) -- so a zero source
    // velocity still pitch-shifts the stream whenever the avatar walks or flies, and makes
    // the mixer pull from the ring faster or slower than it's fed. Matching the listener's
    // velocity cancels it out; refreshed every frame, since the caller sets the position
    // every frame. A head-relative source needs none of this (see clearPosition()).
    ALfloat listener_velocity[3] = { 0.f, 0.f, 0.f };
    alGetListenerfv(AL_VELOCITY, listener_velocity);
    alSourcefv(mALSource, AL_VELOCITY, listener_velocity);
}

void LLStreamedAudioSourceOpenAL::clearPosition()
{
    if (!mSpatial || mALSource == AL_NONE || mHeadRelative)
    {
        return;
    }
    mHeadRelative = true;
    alSourcei(mALSource, AL_SOURCE_RELATIVE, AL_TRUE);
    alSource3f(mALSource, AL_POSITION, 0.f, 0.f, 0.f);
    alSource3f(mALSource, AL_VELOCITY, 0.f, 0.f, 0.f); // relative to the listener now
}

void LLStreamedAudioSourceOpenAL::pushPCM(const F32* interleaved, U32 frames, U32 sample_rate, U32 channels)
{
    if (sample_rate < MIN_SAMPLE_RATE || sample_rate > MAX_SAMPLE_RATE || channels == 0)
    {
        mFormatDrops.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    // Picked up by updateAL() on the main thread. Anything already in the ring at the old
    // rate plays at the new one -- at most a fraction of a second's pitch glitch, on what is
    // in practice a once-per-stream event.
    if (mStreamRate.load(std::memory_order_relaxed) != sample_rate)
    {
        mStreamRate.store(sample_rate, std::memory_order_relaxed);
    }

    const U64 write_pos = mWritePos.load(std::memory_order_relaxed);
    const U64 read_pos = mReadPos.load(std::memory_order_acquire);
    const U64 free_frames = RING_FRAMES - (write_pos - read_pos);
    if (frames > free_frames)
    {
        // The mixer isn't keeping up at all (it pulls latency back down itself long before
        // this fills under normal drift) -- drop the newest audio rather than block.
        mOverruns.fetch_add(frames, std::memory_order_relaxed);
        return;
    }

    for (U32 f = 0; f < frames; ++f)
    {
        const F32* src = interleaved + (size_t)f * channels;
        F32* dst = &mRing[(size_t)((write_pos + f) & (RING_FRAMES - 1)) * mChannels];
        // Anything beyond stereo: only front left/right are kept.
        const F32 left = src[0];
        const F32 right = (channels == 1) ? src[0] : src[1];
        if (mChannels == 1)
        {
            // Averaged rather than summed, so a full-scale stereo signal can't clip --
            // and content that's identical in both channels comes through unchanged.
            dst[0] = 0.5f * (left + right);
        }
        else
        {
            dst[0] = left;
            dst[1] = right;
        }
    }

    mStreamStopped.store(false, std::memory_order_relaxed);
    mWritePos.store(write_pos + frames, std::memory_order_release);
}

void LLStreamedAudioSourceOpenAL::streamStopped()
{
    mStreamStopped.store(true, std::memory_order_relaxed);
}

void LLStreamedAudioSourceOpenAL::setGain(F32 gain)
{
    if (mALSource != AL_NONE)
    {
        alSourcef(mALSource, AL_GAIN, llclamp(gain, 0.f, 1.f));
    }
}

LLStreamedAudioSource::Stats LLStreamedAudioSourceOpenAL::getStats() const
{
    Stats stats;
    stats.mUnderruns = mUnderruns.load(std::memory_order_relaxed);
    stats.mOverruns = mOverruns.load(std::memory_order_relaxed);
    stats.mSkippedFrames = mSkippedFrames.load(std::memory_order_relaxed);
    stats.mFormatDrops = mFormatDrops.load(std::memory_order_relaxed);
    const U64 read_pos = mReadPos.load(std::memory_order_acquire);
    const U64 buffered = mWritePos.load(std::memory_order_acquire) - read_pos;
    stats.mSampleRate = mPlayRate.load(std::memory_order_relaxed);
    stats.mBufferedMs = (U32)(buffered * 1000 / stats.mSampleRate);
    stats.mFramesPlayed = read_pos;
    if (mALSource != AL_NONE)
    {
        ALint state = AL_STOPPED;
        alGetSourcei(mALSource, AL_SOURCE_STATE, &state);
        stats.mEnginePlaying = (state == AL_PLAYING);
        alGetSourcef(mALSource, AL_GAIN, &stats.mEngineGain);
        alGetListenerf(AL_GAIN, &stats.mListenerGain);
    }
    return stats;
}

// static
ALsizei AL_APIENTRY LLStreamedAudioSourceOpenAL::bufferCallback(ALvoid* userptr, ALvoid* sampledata, ALsizei numbytes) noexcept
{
    // Always fill the whole request: returning fewer bytes tells OpenAL the stream has
    // ended, which would stop the source for good.
    auto* self = static_cast<LLStreamedAudioSourceOpenAL*>(userptr);
    self->mCallbacksInFlight.fetch_add(1, std::memory_order_seq_cst);
    if (self->mCallbackEnabled.load(std::memory_order_seq_cst))
    {
        self->fill(static_cast<F32*>(sampledata), (U32)numbytes / (self->mChannels * sizeof(F32)));
    }
    else
    {
        std::memset(sampledata, 0, (size_t)numbytes); // being fenced out -- see fenceCallback()
    }
    self->mCallbacksInFlight.fetch_sub(1, std::memory_order_release);
    return numbytes;
}

void LLStreamedAudioSourceOpenAL::fenceCallback()
{
    mCallbackEnabled.store(false, std::memory_order_seq_cst);
    // Bounded by one fill() call -- a few microseconds of copying -- and normally not
    // entered at all, since alSourceStop() has already waited out the mixer on OpenAL Soft.
    while (mCallbacksInFlight.load(std::memory_order_seq_cst) != 0)
    {
        std::this_thread::yield();
    }
}

void LLStreamedAudioSourceOpenAL::fill(F32* out, U32 frames) noexcept
{
    const U64 write_pos = mWritePos.load(std::memory_order_acquire);
    U64 read_pos = mReadPos.load(std::memory_order_relaxed);
    U64 available = write_pos - read_pos;

    const U32 rate = mPlayRate.load(std::memory_order_relaxed);

    // pushPCM() has started feeding a different rate than mALBuffer is specified at, and
    // updateAL() hasn't rebound it yet -- that waits for the main thread, which can stall
    // for longer than the prebuffer (a teleport, a heavy frame). Playing on would run the
    // new samples at the old rate (e.g. CEF's 44.1kHz ~9% fast on the default 48kHz) and
    // judge prebuffer/latency in the wrong units, so hold silent instead, consuming
    // nothing; once rebound, the latency cap below drops whatever backlog built up. Read
    // after mWritePos's acquire, so it's at least as new as the samples counted above.
    const U32 stream_rate = mStreamRate.load(std::memory_order_relaxed);
    if (stream_rate != 0 && stream_rate != rate)
    {
        std::fill(out, out + (size_t)frames * mChannels, 0.f);
        return;
    }
    const U64 prebuffer_frames = (U64)mPrebufferMs * rate / 1000;
    const U64 max_latency_frames = (U64)MAX_LATENCY_MS * rate / 1000;

    if (!mPlaying)
    {
        if (available == 0 || (available < prebuffer_frames && !mStreamStopped.load(std::memory_order_relaxed)))
        {
            std::fill(out, out + (size_t)frames * mChannels, 0.f);
            return;
        }
        mPlaying = true;
    }

    if (available > max_latency_frames)
    {
        // The feeder's clock is running ahead of the device's, or a stall let a backlog
        // build up -- skip back to the prebuffer target instead of carrying that latency.
        const U64 skip = available - prebuffer_frames;
        read_pos += skip;
        available -= skip;
        mSkippedFrames.fetch_add(skip, std::memory_order_relaxed);
    }

    const U32 count = (U32)llmin<U64>(available, frames);
    for (U32 f = 0; f < count; ++f)
    {
        const F32* src = &mRing[(size_t)((read_pos + f) & (RING_FRAMES - 1)) * mChannels];
        for (U32 ch = 0; ch < mChannels; ++ch)
        {
            out[f * mChannels + ch] = src[ch];
        }
    }
    mReadPos.store(read_pos + count, std::memory_order_release);

    if (count < frames)
    {
        std::fill(out + (size_t)count * mChannels, out + (size_t)frames * mChannels, 0.f);
        mPlaying = false; // prebuffer again before resuming, rather than stuttering
        if (!mStreamStopped.load(std::memory_order_relaxed))
        {
            mUnderruns.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

