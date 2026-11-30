/**
 * @file llviewerjoystick.h
 * @brief Viewer joystick / NDOF device functionality.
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

#ifndef LL_LLVIEWERJOYSTICK_H
#define LL_LLVIEWERJOYSTICK_H

#include "stdtypes.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#if LIB_NDOF
#if LL_DARWIN
#define TARGET_OS_MAC 1
#endif
#include "ndofdev_external.h"
#else
#define NDOF_Device void
#define NDOF_HotPlugResult S32
#endif

#if LL_WINDOWS && !LL_MESA_HEADLESS
struct DIDEVICEINSTANCEW; // <dinput.h>, with UNICODE: DIDEVICEINSTANCE
#endif

typedef enum e_joystick_driver_state
{
    JDS_UNINITIALIZED,
    JDS_INITIALIZED,
    JDS_INITIALIZING
} EJoystickDriverState;

// Values of the JoystickReenableOnConnect setting.  The default is
// JROC_UNKNOWN so that settings saved by a viewer that predates the setting
// can be told apart: only non-default values are saved, and the viewer moves
// to one of the other two values as soon as it learns anything.
enum EJoystickReenableOnConnect
{
    JROC_UNKNOWN = -1,      // never set (upgraded from an older viewer): restore like it did
    JROC_NO = 0,            // don't turn the joystick on when a device shows up
    JROC_YES = 1            // JoystickEnabled was switched off only because no device was connected
};

class LLViewerJoystick : public LLSingleton<LLViewerJoystick>
{
    LLSINGLETON(LLViewerJoystick);
    virtual ~LLViewerJoystick();
    LOG_CLASS(LLViewerJoystick);

public:
    // hotplug: called because a device was plugged in (Windows WM_DEVICECHANGE);
    // see finishDeviceSetup()
    void init(bool autoenable, bool hotplug = false);
    void initDevice(LLSD &guid);
    // is_3dconnexion: caller already identified the device as 3Dconnexion
    // (e.g. by USB vendor id), so don't reject it based on its product name.
    bool initDevice(void * preffered_device /*LPDIRECTINPUTDEVICE8*/, bool is_3dconnexion = false);
    bool initDevice(void * preffered_device /*LPDIRECTINPUTDEVICE8*/, const std::string &name, const LLSD &guid, bool is_3dconnexion = false);
    void terminate();

    void updateStatus();
    void scanJoystick();
    // Main thread, every frame: handle the devices libndofdev's hotplug thread
    // reported plugged in or removed (see HotPlugAddCallback()).
    void processHotplugEvents();
    void moveObjects(bool reset = false);
    void moveAvatar(bool reset = false);
    void moveFlycam(bool reset = false);
    F32 getJoystickAxis(U32 axis) const;
    U32 getJoystickButton(U32 button) const;
    bool isJoystickInitialized() const {return (mDriverState==JDS_INITIALIZED);}
    bool isLikeSpaceNavigator() const;
    void setNeedsReset(bool reset = true) { mResetFlag = reset; }
    void setCameraNeedsUpdate(bool b)     { mCameraUpdated = b; }
    bool getCameraNeedsUpdate() const     { return mCameraUpdated; }
    // Flycam's state now lives on LLAgentCamera (shared with the game-control
    // flycam); this just forwards.
    bool getOverrideCamera();
    bool toggleFlycam();
    void setSNDefaults();
    bool isDeviceUUIDSet();
    // There is an NDOF_Device for initDevice() to hand to libndofdev
    bool hasNdofDevice() const { return mNdofDev != nullptr; }
    LLSD getDeviceUUID(); //unconverted, OS dependent value wrapped into LLSD, for comparison/search
    std::string getDeviceUUIDString(); // converted readable value for settings
    std::string getDescription();
    void saveDeviceIdToSettings();

    // Identifies a 3Dconnexion device by its USB ids or its product name.
    // Returns std::nullopt if it isn't one; otherwise device_name, or a
    // descriptive substitute (e.g. "3Dconnexion device 256F:C63A") when only
    // the USB ids identify it: some devices (e.g. the SpaceMouse Wireless BT
    // on Windows) report a generic product name such as "6 axis 2 button device".
    // usage_page/usage: the HID primary usage, if known (0 if not).  If known,
    // it must be joystick-like, which rejects e.g. the mouse and keyboard
    // interfaces of a 3Dconnexion Universal Receiver.
    static std::optional<std::string> get3DConnexionDeviceName(U16 vendor_id, U16 product_id, const std::string& device_name,
                                                               U16 usage_page = 0, U16 usage = 0);
#if LL_WINDOWS && !LL_MESA_HEADLESS
    // The same for a DirectInput device: reads its USB ids and HID usage.  Use it
    // both to list devices and to open them, so that the joystick floater lists
    // only devices the viewer will open.
    static std::optional<std::string> get3DConnexionDeviceName(const DIDEVICEINSTANCEW* device_instance);
#endif

    // macOS: true if a device from LLWindow::getInputDevices() (or a saved
    // JoystickDeviceUUID map) is a 3Dconnexion device, by USB ids, product name
    // or manufacturer name, and (if the data has it) a joystick-like HID usage.
    static bool is3DConnexionDeviceData(const LLSD& data);

    // macOS: true if LLWindow::getInputDevices() lists a 3Dconnexion device.
    // That only reads the HID registry, without opening any device (unlike
    // ndof_libinit(), which opens every HID device, keyboards included, and so
    // can make macOS ask for Input Monitoring).  False on other platforms.
    static bool has3DConnexionDevice();

    // Summary of 3Dconnexion usage this session, for the viewer stats:
    // { enabled, devices: [ { name, used, connected }, ... ] }
    // 'devices' lists every 3Dconnexion device accepted at some point this session.
    LLSD getSessionStatsAsLLSD() const;

protected:
    void updateEnabled(bool autoenable);
    void finishDeviceSetup(bool autoenable, bool hotplug = false);
    void handleRun(F32 inc);
    void agentSlide(F32 inc);
    void agentPush(F32 inc);
    void agentFly(F32 inc);
    void agentPitch(F32 pitch_inc);
    void agentYaw(F32 yaw_inc);
    void agentJump();
    void resetDeltas(S32 axis[]);
    void loadDeviceIdFromSettings();
    // Call after a successful ndof_init_first(): marks the driver initialized
    // only if the device is a 3Dconnexion one (either is_3dconnexion is true or
    // its product/manufacturer name says so).  Returns true if accepted.
    // opened_requested: false if ndof opened another device than the one
    // mLastDeviceUUID names; if accepted, mLastDeviceUUID is updated to it.
    bool acceptInitializedDevice(bool is_3dconnexion = false, bool opened_requested = true);
#if LIB_NDOF && LL_DARWIN
    // ndof_init_first() for the device named in mNdofDev (and described by
    // mLastDeviceUUID), unless an earlier try opened another device instead (see
    // mHiddenDevices).  Returns its result; opened_requested tells whether it
    // opened a device with exactly the requested names.
    int ndofInitRequested(bool& opened_requested);
#endif
#if LIB_NDOF
    // Called on libndofdev's hotplug thread: they only queue the event for
    // processHotplugEvents(), which calls handleHotplugAdded()/Removed().
    static NDOF_HotPlugResult HotPlugAddCallback(NDOF_Device *dev);
    static void HotPlugRemovalCallback(NDOF_Device *dev);
    void handleHotplugAdded(NDOF_Device *dev);
    void handleHotplugRemoved(NDOF_Device *dev);
#endif

private:
    // 3Dconnexion devices accepted this session (product name -> used), for viewer stats.
    std::map<std::string, bool> mSessionDevices;

#if LL_DARWIN
    // (manufacturer, product, axes asked for, or 0) of devices that
    // ndof_init_first() couldn't open because another device matched first.
    // Cleared on hotplug.
    std::set<std::tuple<std::string, std::string, S32>> mHiddenDevices;
#endif

    F32                     mAxes[6];
    long                    mBtn[16];
    EJoystickDriverState    mDriverState { JDS_UNINITIALIZED };
    NDOF_Device             *mNdofDev { nullptr };

    // Windows: _GUID as U8 binary map
    // MacOS: long as an U8 binary map
    // Else: integer 1 for no device/ndof's default device
    LLSD                    mLastDeviceUUID;

    F32                     mPerfScale;
    U32                     mJoystickRun { 0 };
    bool                    mResetFlag { false };
    bool                    mCameraUpdated { true };

    static F32              sLastDelta[7];
    static F32              sDelta[7];

    // This device's own feathered-delta state feeding
    // LLAgentCamera::applyNdofFlycamFrameDelta() (which owns the shared flycam
    // transform/engine, also used by the game-control flycam), kept separate
    // from sDelta/sLastDelta above (which moveAvatar()/moveObjects() still
    // use for non-flycam axis handling).
    F32                     mJoystickFlycamDelta[7] { 0,0,0,0,0,0,0 };
    F32                     mJoystickFlycamLastDelta[7] { 0,0,0,0,0,0,0 };
};

#endif
