/**
 * @file llwebrtc_shutdown_audio_device_test.cpp
 * @brief llwebrtc::terminate() tests that open real audio devices.
 *
 * These start real capture and playout, so they need a machine with working
 * audio devices, and they grab the microphone while they run.  They are only
 * built into INTEGRATION_TEST_llwebrtc_shutdown when the build is configured with
 * LL_TESTS_AUDIO_DEVICES=ON, e.g.:
 *
 *   autobuild configure -c RelWithDebInfoOS -- -DLL_TESTS=ON -DLL_TESTS_AUDIO_DEVICES=ON
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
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

#include "llwebrtc_shutdown_test.h"

using namespace llwebrtc_shutdown_test;

TEST_F(LLWebRTCShutdownTest, TerminateWithVoiceEnabled)
{
    // Stopping capture and playout can each block for up to 2s in WASAPI on
    // Windows, and that comes out of terminate()'s budget.  Playout only
    // runs with voice enabled and a connected call, so use a live one.
    mDevices->setVoiceEnabled(true);
    ShutdownConnection connection = openLiveConnection();
    ASSERT_TRUE(mConnected);
    mDevices->setMute(false);

    // Let the devices actually start.
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    terminateAndVerify();

    EXPECT_EQ(connection.mObserver->mClosed.count(), 1);
}

TEST_F(LLWebRTCShutdownTest, TerminateInTuningMode)
{
    mDevices->setVoiceEnabled(true);
    mDevices->setTuningMode(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    terminateAndVerify();
}

// Turning voice off terminates the audio device module, so tuning has to
// initialize it again to measure the mic, and terminate it when it's done.
TEST_F(LLWebRTCShutdownTest, TuningAfterVoiceWasDisabled)
{
    mDevices->setVoiceEnabled(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    mDevices->setVoiceEnabled(false);
    for (int i = 0; i < 2; ++i)
    {
        mDevices->setTuningMode(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        mDevices->setTuningMode(false);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    mDevices->setTuningMode(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));

    terminateAndVerify();
}

namespace
{
using DeviceState = llwebrtc::LLWebRTCAudioDeviceState;

DeviceState deviceState()
{
    DeviceState state;
    EXPECT_TRUE(llwebrtc::getAudioDeviceStateForTesting(state)) << "couldn't read the audio device state";
    return state;
}

// Tuning's capture with voice disabled: running, and as media, since there's
// no call (communications capture can duck other apps' audio and switch
// Bluetooth headsets to hands-free).
void expectVoiceOffTuningCapture(const char* step)
{
    SCOPED_TRACE(step);
    DeviceState state = deviceState();
    EXPECT_TRUE(state.mInitialized);
    EXPECT_TRUE(state.mRecording);
    EXPECT_EQ(state.mCaptureCategory, DeviceState::CAPTURE_MEDIA);
    EXPECT_FALSE(state.mPlaying) << "nothing to play with voice disabled";
}

// With voice disabled and no tuning, the devices are released.
void expectDevicesReleased(const char* step)
{
    SCOPED_TRACE(step);
    DeviceState state = deviceState();
    EXPECT_FALSE(state.mRecording);
    EXPECT_FALSE(state.mPlaying);
    EXPECT_FALSE(state.mInitialized);
}
} // namespace

// With voice disabled, tuning owns the capture device: picking another mic
// redeploys the devices, and that has to restart tuning's capture instead of
// leaving it stopped.
TEST_F(LLWebRTCShutdownTest, TuningCaptureSurvivesDeviceChangesWithVoiceDisabled)
{
    GatedDevicesObserver* observer = newDevicesObserver();
    mDevices->setDevicesObserver(observer);
    mDevices->setVoiceEnabled(false);
    mDevices->refreshDevices();
    ASSERT_TRUE(observer->mCalls.waitFor(1));
    expectDevicesReleased("voice disabled");

    mDevices->setTuningMode(true);
    expectVoiceOffTuningCapture("tuning");

    llwebrtc::LLWebRTCVoiceDeviceList capture = observer->captureDevices();
    for (int i = 0; i < 4; ++i)
    {
        mDevices->setCaptureDevice(capture.empty() || i % 2 == 0 ? "Default" : capture[i % capture.size()].mID);
        expectVoiceOffTuningCapture(("capture device change " + std::to_string(i)).c_str());
    }
    mDevices->refreshDevices();
    ASSERT_TRUE(observer->mCalls.waitFor(2));
    expectVoiceOffTuningCapture("devices refreshed");

    // Ending tuning releases the device module it initialized.
    mDevices->setTuningMode(false);
    expectDevicesReleased("tuning ended");
    mDevices->setTuningMode(true);
    expectVoiceOffTuningCapture("tuning again");

    terminateAndVerify();
}

// Turning voice off while tuning keeps tuning's capture running, switched to
// media capture, and tuning then releases the device module when it ends.
TEST_F(LLWebRTCShutdownTest, VoiceDisabledWhileTuning)
{
    mDevices->setVoiceEnabled(true);
    mDevices->setTuningMode(true);
    {
        SCOPED_TRACE("tuning with voice enabled");
        DeviceState state = deviceState();
        EXPECT_TRUE(state.mInitialized);
        EXPECT_TRUE(state.mRecording);
    }

    mDevices->setVoiceEnabled(false);
    expectVoiceOffTuningCapture("voice disabled while tuning");

    mDevices->setTuningMode(false);
    expectDevicesReleased("tuning ended");

    // And back the other way: voice on during voice-off tuning takes the
    // device module over, so ending tuning mustn't terminate it.
    mDevices->setTuningMode(true);
    expectVoiceOffTuningCapture("tuning with voice disabled");
    mDevices->setVoiceEnabled(true);
    {
        SCOPED_TRACE("voice enabled while tuning");
        DeviceState state = deviceState();
        EXPECT_TRUE(state.mInitialized);
        EXPECT_TRUE(state.mRecording);
    }
    mDevices->setTuningMode(false);
    {
        SCOPED_TRACE("tuning ended with voice enabled");
        EXPECT_TRUE(deviceState().mInitialized) << "voice owns the device module now";
    }

    terminateAndVerify();
}

// Picking a capture device on the main thread while mute changes start and
// stop capture on the worker thread, which reads the selected device.
TEST_F(LLWebRTCShutdownTest, CaptureDeviceChangesDuringMuteChanges)
{
    GatedDevicesObserver* observer = newDevicesObserver();
    mDevices->setDevicesObserver(observer);
    mDevices->setVoiceEnabled(true);
    mDevices->setStopCaptureOnMute(true);
    mDevices->refreshDevices();
    ASSERT_TRUE(observer->mCalls.waitFor(1));
    ShutdownConnection connection = openLiveConnection();
    ASSERT_TRUE(mConnected);

    llwebrtc::LLWebRTCVoiceDeviceList capture = observer->captureDevices();
    for (int i = 0; i < 20; ++i)
    {
        mDevices->setMute(i % 2 == 0);
        mDevices->setCaptureDevice(capture.empty() || i % 3 == 0 ? "Default" : capture[i % capture.size()].mID);
        mDevices->setStopCaptureOnMute(i % 4 != 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));

    terminateAndVerify();
}

TEST_F(LLWebRTCShutdownTest, TerminateWhileDevicesRedeploying)
{
    // Device changes stop and restart the audio devices via the signaling
    // and worker threads; terminate() blocks new deploys and drains the
    // signaling thread, but one may already be in progress.
    GatedDevicesObserver* observer = newDevicesObserver();
    mDevices->setDevicesObserver(observer);
    mDevices->setVoiceEnabled(true);
    mDevices->refreshDevices();
    ASSERT_TRUE(observer->mCalls.waitFor(1));

    llwebrtc::LLWebRTCVoiceDeviceList capture = observer->captureDevices();
    llwebrtc::LLWebRTCVoiceDeviceList render  = observer->renderDevices();
    for (int i = 0; i < 5; ++i)
    {
        mDevices->setCaptureDevice(capture.empty() ? "Default" : capture[i % capture.size()].mID);
        mDevices->setRenderDevice(render.empty() ? "Default" : render[i % render.size()].mID);
    }

    terminateAndVerify();
}
