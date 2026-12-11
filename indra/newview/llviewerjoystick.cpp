/**
 * @file llviewerjoystick.cpp
 * @brief Joystick / NDOF device functionality.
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

#include "llviewerprecompiledheaders.h"

#include "llviewerjoystick.h"

#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "llviewercamera.h"
#include "llappviewer.h"
#include "llkeyboard.h"
#include "lltoolmgr.h"
#include "llselectmgr.h"
#include "llviewermenu.h"
#include "llwindow.h"
#include "llagent.h"
#include "llagentcamera.h"
#include "llfocusmgr.h"
#include "llgamecontrol.h"
#include "llformat.h"

#include <algorithm>
#include <mutex>
#include <string_view>
#include <vector>

#if LL_WINDOWS && !LL_MESA_HEADLESS
// Require DirectInput version 8
#define DIRECTINPUT_VERSION 0x0800

#include <dinput.h>
#endif

#if LIB_NDOF && LL_LINUX
#include "SDL3/SDL.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/input.h>
#endif


// ----------------------------------------------------------------------------
// Constants

#define  X_I    1
#define  Y_I    2
#define  Z_I    0
#define RX_I    4
#define RY_I    5
#define RZ_I    3

F32  LLViewerJoystick::sLastDelta[] = {0,0,0,0,0,0,0};
F32  LLViewerJoystick::sDelta[] = {0,0,0,0,0,0,0};

// These constants specify the maximum absolute value coming in from the device.
// HACK ALERT! the value of MAX_JOYSTICK_INPUT_VALUE is not arbitrary as it
// should be.  It has to be equal to 3000 because the SpaceNavigator on Windows
// refuses to respond to the DirectInput SetProperty call; it always returns
// values in the [-3000, 3000] range.
#define MAX_SPACENAVIGATOR_INPUT  3000.0f
#define MAX_JOYSTICK_INPUT_VALUE  MAX_SPACENAVIGATOR_INPUT


#if LIB_NDOF
static bool sNdofLibInitialized = false;

std::ostream& operator<<(std::ostream& out, NDOF_Device* ptr)
{
    if (! ptr)
    {
        return out << "nullptr";
    }
    out << "NDOF_Device{ ";
    out << "axes [";
    const char* delim = "";
    for (short axis = 0; axis < ptr->axes_count; ++axis)
    {
        out << delim << ptr->axes[axis];
        delim = ", ";
    }
    out << "]";
    out << ", buttons [";
    delim = "";
    for (short button = 0; button < ptr->btn_count; ++button)
    {
        out << delim << ptr->buttons[button];
        delim = ", ";
    }
    out << "]";
    out << ", range " << ptr->axes_min << ':' << ptr->axes_max;
    // If we don't coerce these to unsigned, they're streamed as characters,
    // e.g. ctrl-A or nul.
    out << ", absolute " << unsigned(ptr->absolute);
    out << ", valid " << unsigned(ptr->valid);
    out << ", manufacturer '" << ptr->manufacturer << "'";
    out << ", product '" << ptr->product << "'";
    out << ", private " << ptr->private_data;
    out << " }";
    return out;
}
#endif // LIB_NDOF

namespace
{
    // Product-name check, for when nothing better is available
    bool is_3dconnexion_name(std::string_view name)
    {
        // Linux (evdev) prefixes the product with the vendor, e.g. "3Dconnexion SpaceNavigator"
        constexpr std::string_view VENDOR_PREFIX("3Dconnexion ");
        constexpr std::string_view MODELS[] = {
            "SpaceNavigator", "SpaceExplorer", "SpaceTraveler", "SpacePilot", "SpaceMouse" };
        if (name.starts_with(VENDOR_PREFIX))
        {
            name.remove_prefix(VENDOR_PREFIX.size());
        }
        return std::ranges::any_of(MODELS, [name](std::string_view model) { return name.starts_with(model); });
    }

    // Is this USB id one of 3Dconnexion's?  Not every 3Dconnexion product is a
    // 6-axis device: they also make the CadMouse, keyboards and numpads, and a
    // Universal Receiver (256f:c652) carries a paired SpaceMouse together with
    // those, each as its own interface with the receiver's id.  Callers must
    // also check the interface is joystick-like (is_joystick_hid_usage(), or 6
    // axes) before treating it as a SpaceMouse.  We match the vendor rather than
    // a list of product ids so new models, e.g. the SpaceMouse Wireless BT
    // (256f:c63a), work without a viewer update.
    bool is_3dconnexion_usb_id(U16 vendor_id, U16 product_id)
    {
        constexpr U16 VID_3DCONNEXION = 0x256f;
        // Older 3Dconnexion devices (e.g. SpaceNavigator) use Logitech's vendor id
        // with product ids in the 0xc6xx range
        constexpr U16 VID_LOGITECH = 0x046d;
        return vendor_id == VID_3DCONNEXION
            || (vendor_id == VID_LOGITECH && (product_id & 0xff00) == 0xc600);
    }

    // HID primary usage of a joystick-like interface: Generic Desktop page,
    // Joystick, Game Pad or Multi-axis Controller (SpaceMice report the
    // latter).  Rejects e.g. the Mouse and Keyboard interfaces of a Universal
    // Receiver.  A usage page of 0 means unknown (not reported, or device data
    // saved by an older viewer), which is accepted.
    bool is_joystick_hid_usage(U16 usage_page, U16 usage)
    {
        constexpr U16 PAGE_GENERIC_DESKTOP = 0x01;
        constexpr U16 USAGE_JOYSTICK = 0x04;
        constexpr U16 USAGE_GAME_PAD = 0x05;
        constexpr U16 USAGE_MULTI_AXIS_CONTROLLER = 0x08;
        return usage_page == 0
            || (usage_page == PAGE_GENERIC_DESKTOP
                && (usage == USAGE_JOYSTICK || usage == USAGE_GAME_PAD
                    || usage == USAGE_MULTI_AXIS_CONTROLLER));
    }

#if LIB_NDOF
    // Reads one of NDOF_Device's fixed-size name buffers up to its NUL (or the
    // end of the buffer if strncpy() filled it).  Unlike the two-argument
    // ll_safe_string(), this doesn't keep the NUL padding.
    template <size_t N>
    std::string ndof_name(const char (&buf)[N])
    {
        return std::string(buf, strnlen(buf, N));
    }

    // For a device opened by libndofdev, which doesn't expose the USB ids:
    // checks the product name and the manufacturer name.
    bool is_3dconnexion_ndof(const NDOF_Device* dev)
    {
        if (!dev)
        {
            return false;
        }
        if (is_3dconnexion_name(ndof_name(dev->product)))
        {
            return true;
        }
        // On macOS libndofdev fills in the HID manufacturer string, which
        // identifies 3Dconnexion devices whose product name doesn't.
        // On Windows the manufacturer is left empty: there the id-based check is
        // done earlier, during DirectInput enumeration (di8_devices_callback).
        return ndof_name(dev->manufacturer).starts_with("3Dconnexion");
    }

#if LL_DARWIN
    // libndofdev's ndof_init_first() on macOS opens the first joystick-like HID
    // device whose names *start like* the requested ones (an empty name matches
    // any device), so check it opened exactly the device we asked for.
    bool ndof_opened_requested(const NDOF_Device* dev, const std::string& manufacturer, const std::string& product)
    {
        return ndof_name(dev->manufacturer) == manufacturer
            && ndof_name(dev->product) == product;
    }

    // Can ndof_init_first() be asked for exactly this device?  By its names, or
    // if libndofdev couldn't read any, by its axis count (see
    // ndofInitRequested()).  A request without either would open any device.
    bool ndof_requestable(const LLSD& data)
    {
        return data.isMap()
            && (!data["product"].asString().empty() || data["axes"].asInteger() > 0);
    }
#endif // LL_DARWIN

#if LL_LINUX
    // open-libndofdev's ndof_init_first() looks for a device with one of these
    // USB ids on /dev/input/event0..31, and if there is none it opens the first
    // SDL joystick instead, whatever it is.  Keep this list in sync with that
    // function (3p-open-libndofdev v1.14-r7, libndofdev/ndofdev.c).
    bool is_open_libndofdev_evdev_id(U16 vendor_id, U16 product_id)
    {
        // 3Dconnexion used to be a Logitech subsidiary, and its older devices were sold
        // under Logitech's USB vendor ID, 0x046d. Newer devices use 3Dconnexion's own
        // vendor ID, 0x256f.
        constexpr U16 LOGITECH_PRODUCTS[] = {
            0xc603, 0xc605, 0xc606, 0xc621, 0xc623, 0xc625, 0xc626, 0xc627, 0xc628, 0xc629, 0xc62b };
        constexpr U16 TDCONNEXION_PRODUCTS[] = { 0xc62e, 0xc62f, 0xc631, 0xc632, 0xc633, 0xc635 };
        if (vendor_id == 0x046d)
        {
            return std::ranges::find(LOGITECH_PRODUCTS, product_id) != std::end(LOGITECH_PRODUCTS);
        }
        if (vendor_id == 0x256f)
        {
            return std::ranges::find(TDCONNEXION_PRODUCTS, product_id) != std::end(TDCONNEXION_PRODUCTS);
        }
        return false;
    }

    // Does the same search as ndof_init_first(): returns the evdev name of the
    // 3Dconnexion device it would open, or std::nullopt if it would fall back
    // to SDL.  Like the library, opens each node read-write.  Mirrors its quirks
    // too, so both searches agree: it only takes fd > 0, and it ignores the
    // EVIOCGID result, so a failed ioctl leaves the previous node's ids.
    std::optional<std::string> find_open_libndofdev_evdev_device()
    {
        struct input_id id {}; // outside the loop, like the library's
        for (int i = 0; i < 32; ++i)
        {
            std::string path = llformat("/dev/input/event%d", i);
            int fd = open(path.c_str(), O_RDWR | O_NONBLOCK);
            if (fd <= 0)
            {
                if (fd == 0)
                {
                    close(fd); // the library skips (and leaks) it
                }
                continue;
            }
            std::optional<std::string> name;
            ioctl(fd, EVIOCGID, &id);
            if (is_open_libndofdev_evdev_id(id.vendor, id.product))
            {
                char buffer[256] = {};
                ioctl(fd, EVIOCGNAME(sizeof(buffer) - 1), buffer);
                name = std::string(buffer);
            }
            close(fd);
            if (name)
            {
                return name;
            }
        }
        return std::nullopt;
    }

    // When find_open_libndofdev_evdev_device() finds nothing, ndof_init_first()
    // opens the first SDL joystick (SDL_GetJoysticks()[0]) instead.  That is
    // how 3Dconnexion devices missing from the library's id list are opened,
    // e.g. the SpaceMouse Wireless BT, or a SpaceMouse paired with a Universal
    // Receiver.  Returns that joystick's name if it's a 3Dconnexion device with
    // 6 axes, or std::nullopt if the library would open something else (e.g. a
    // gamepad, which belongs to LLGameControl and which it couldn't close again).
    // SDL lists only joystick-like interfaces, and the axis count rules out
    // any other 3Dconnexion interface that gets through.
    std::optional<std::string> find_open_libndofdev_sdl_device()
    {
        // ndof_libinit() initializes SDL's joystick subsystem
        if (!SDL_WasInit(SDL_INIT_JOYSTICK) || !SDL_HasJoystick())
        {
            return std::nullopt;
        }
        int count = 0;
        SDL_JoystickID* ids = SDL_GetJoysticks(&count);
        if (!ids)
        {
            return std::nullopt;
        }
        SDL_JoystickID first = (count > 0) ? ids[0] : 0;
        SDL_free(ids);
        if (!first)
        {
            return std::nullopt;
        }

        std::string name(ll_safe_string(SDL_GetJoystickNameForID(first)));
        U16 vendor_id = SDL_GetJoystickVendorForID(first);
        U16 product_id = SDL_GetJoystickProductForID(first);
        if (!is_3dconnexion_usb_id(vendor_id, product_id))
        {
            LL_INFOS("Joystick") << "First SDL joystick isn't a 3Dconnexion device, not opening: '"
                                 << name << "' " << llformat("%04x:%04x", vendor_id, product_id) << LL_ENDL;
            return std::nullopt;
        }
        int axes = 0;
        if (SDL_Joystick* joystick = SDL_OpenJoystick(first))
        {
            axes = SDL_GetNumJoystickAxes(joystick);
            SDL_CloseJoystick(joystick);
        }
        if (axes < 6)
        {
            LL_INFOS("Joystick") << "3Dconnexion SDL joystick has " << axes << " axes, not opening: '"
                                 << name << "' " << llformat("%04x:%04x", vendor_id, product_id) << LL_ENDL;
            return std::nullopt;
        }
        return name;
    }
#endif // LL_LINUX
#endif // LIB_NDOF
} // anonymous namespace


#if LL_WINDOWS && !LL_MESA_HEADLESS
// this should reflect ndof and set axises, see ndofdev_win.cpp from ndof package
BOOL CALLBACK EnumObjectsCallback(const DIDEVICEOBJECTINSTANCE* inst, VOID* user_data)
{
    if (inst->dwType & DIDFT_AXIS)
    {
        LPDIRECTINPUTDEVICE8 device = *((LPDIRECTINPUTDEVICE8 *)user_data);
        DIPROPRANGE diprg;
        diprg.diph.dwSize = sizeof(DIPROPRANGE);
        diprg.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        diprg.diph.dwHow = DIPH_BYID;
        diprg.diph.dwObj = inst->dwType; // specify the enumerated axis

        // Set the range for the axis
        diprg.lMin = (long)-MAX_JOYSTICK_INPUT_VALUE;
        diprg.lMax = (long)+MAX_JOYSTICK_INPUT_VALUE;
        HRESULT hr = device->SetProperty(DIPROP_RANGE, &diprg.diph);

        if (FAILED(hr))
        {
            return DIENUM_STOP;
        }
    }

    return DIENUM_CONTINUE;
}

BOOL CALLBACK di8_devices_callback(LPCDIDEVICEINSTANCE device_instance_ptr, LPVOID pvRef)
{
    // Note: If a single device can function as more than one DirectInput
    // device type, it is enumerated as each device type that it supports.
    // Capable of detecting devices like Oculus Rift
    if (device_instance_ptr)
    {
        std::string product_name = ll_convert<std::string>(std::wstring(device_instance_ptr->tszProductName));

        // Only 3Dconnexion devices are handled by ndof: generic game controllers
        // belong to LLGameControl (SDL)
        std::optional<std::string> device_name = LLViewerJoystick::get3DConnexionDeviceName(device_instance_ptr);
        if (!device_name)
        {
            LL_DEBUGS("Joystick") << "Skipping non-3Dconnexion device: " << product_name << LL_ENDL;
            return DIENUM_CONTINUE;
        }
        product_name = *device_name;

        LLSD guid = LLViewerJoystick::getInstance()->getDeviceUUID();

        bool init_device = false;
        if (guid.isBinary())
        {
            std::vector<U8> bin_bucket = guid.asBinary();
            init_device = memcmp(&bin_bucket[0], &device_instance_ptr->guidInstance, sizeof(GUID)) == 0;
        }
        else
        {
            // It might be better to init space navigator here, but if system doesn't has one,
            // ndof will pick a random device, it is simpler to pick first device now to have an id
            init_device = true;
        }

        if (init_device && !LLViewerJoystick::getInstance()->hasNdofDevice())
        {
            // initDevice() would fail before handing the device to libndofdev,
            // and so would every other device: don't create any.
            LL_WARNS("Joystick") << "No NDOF device to initialize, not opening: " << product_name << LL_ENDL;
            return DIENUM_STOP;
        }

        if (init_device)
        {
            LL_DEBUGS("Joystick") << "Found and attempting to use device: " << product_name << LL_ENDL;
            LPDIRECTINPUT8       di8_interface = *((LPDIRECTINPUT8 *)gViewerWindow->getWindow()->getDirectInput8());
            LPDIRECTINPUTDEVICE8 device = NULL;

            HRESULT status = di8_interface->CreateDevice(
                device_instance_ptr->guidInstance, // REFGUID rguid,
                &device,                           // LPDIRECTINPUTDEVICE * lplpDirectInputDevice,
                NULL                               // LPUNKNOWN pUnkOuter
                );

            if (status == DI_OK)
            {
                // prerequisite for aquire()
                LL_DEBUGS("Joystick") << "Device created" << LL_ENDL;
                status = device->SetDataFormat(&c_dfDIJoystick); // c_dfDIJoystick2
            }

            if (status == DI_OK)
            {
                // set properties
                LL_DEBUGS("Joystick") << "Format set" << LL_ENDL;
                status = device->EnumObjects(EnumObjectsCallback, &device, DIDFT_ALL);
            }

            if (status == DI_OK)
            {
                // libndofdev's ndof_init_first() calls Acquire() on this device and, if that
                // fails, opens the first DI8DEVCLASS_GAMECTRL device instead, whatever it is.
                // Make sure Acquire() works before handing the device over, so ndof never
                // takes that fallback (and a device ndof never saw is still ours to release).
                status = device->Acquire();
                if (status == DI_OK)
                {
                    device->Unacquire();
                }
            }

            if (status == DI_OK)
            {
                LL_DEBUGS("Joystick") << "Properties updated" << LL_ENDL;

                S32 size = sizeof(GUID);
                LLSD::Binary data; //just an std::vector
                data.resize(size);
                memcpy(&data[0], &device_instance_ptr->guidInstance /*POD _GUID*/, size);
                if (LLViewerJoystick::getInstance()->initDevice(&device, product_name, LLSD(data), true))
                {
                    return DIENUM_STOP;
                }
                // ndof_init_first() failed: keep looking for another matching device.
                // Note: we don't Release() the device here because we don't know whether
                // libndofdev took ownership of it before failing, and a double Release()
                // is worse than a leak.
                LL_INFOS("Joystick") << "Failed to init device: " << product_name << LL_ENDL;
                return DIENUM_CONTINUE;
            }

            // Failed before handing the device to libndofdev, so it is still ours to release
            LL_WARNS("Joystick") << "Failed to set up device: " << product_name << " status: " << status << LL_ENDL;
            if (device)
            {
                device->Release();
            }
        }
        else
        {
            LL_DEBUGS("Joystick") << "Found device: " << product_name << LL_ENDL;
        }
    }
    return DIENUM_CONTINUE;
}

// Windows guids
// This is GUID2 so teoretically it can be memcpy copied into LLUUID
void guid_from_string(GUID &guid, const std::string &input)
{
    CLSIDFromString(ll_convert<std::wstring>(input).c_str(), &guid);
}

std::string string_from_guid(const GUID &guid)
{
    OLECHAR* guidString; //wchat
    StringFromCLSID(guid, &guidString);

    // use guidString...

    std::string res = ll_convert<std::string>(std::wstring(guidString));
    // ensure memory is freed
    ::CoTaskMemFree(guidString);

    return res;
}
#elif LL_DARWIN

bool macos_devices_callback(std::string &product_name, LLSD &data, void* userdata)
{
    std::string product = data["product"].asString();

    // Only 3Dconnexion devices are handled by ndof: generic game controllers
    // belong to LLGameControl (SDL).
    if (!LLViewerJoystick::is3DConnexionDeviceData(data))
    {
        LL_DEBUGS("Joystick") << "Skipping non-3Dconnexion device: " << product << LL_ENDL;
        return false; // keep looking
    }

    return LLViewerJoystick::getInstance()->initDevice(nullptr, product, data, true);
}

#if LIB_NDOF
// The HID devices (as listed by getInputDevices()) that libndofdev knows by
// these names.  Several interfaces of one device can share them: a Universal
// Receiver lists its SpaceMouse, mouse and keyboard as "3Dconnexion" "Universal
// Receiver".
static std::vector<LLSD> hid_devices_named(const std::string& manufacturer, const std::string& product)
{
    std::vector<LLSD> found;
    if (gViewerWindow && gViewerWindow->getWindow())
    {
        auto collect = [&](std::string&, LLSD& data, void*) -> bool
        {
            if (data["manufacturer"].asString() == manufacturer && data["product"].asString() == product)
            {
                found.push_back(data);
            }
            return false; // keep looking
        };
        gViewerWindow->getWindow()->getInputDevices(0, collect, nullptr, nullptr);
    }
    return found;
}

// How many HID devices (as listed by getInputDevices()) ndof_init_first() could
// open when asked for these names.  It compares only as many characters as the
// device's own name has (strncmp(requested, device, strlen(device))), so it
// takes the first joystick-like device whose names are prefixes of the
// requested ones: a device with an empty name matches any request.  An empty
// requested name also matches any device.
static size_t count_hid_devices_ndof_matches(const std::string& manufacturer, const std::string& product)
{
    size_t count = 0;
    if (gViewerWindow && gViewerWindow->getWindow())
    {
        auto ndof_name_matches = [](const std::string& requested, const std::string& device_name)
        {
            return requested.empty() || requested.starts_with(device_name);
        };
        auto collect = [&](std::string&, LLSD& data, void*) -> bool
        {
            if (ndof_name_matches(manufacturer, data["manufacturer"].asString())
                && ndof_name_matches(product, data["product"].asString()))
            {
                ++count;
            }
            return false; // keep looking
        };
        gViewerWindow->getWindow()->getInputDevices(0, collect, nullptr, nullptr);
    }
    return count;
}

// Is a device libndofdev opened (or hotplugged) a 3Dconnexion multi-axis
// interface?  ndof only tells us its names and its number of usable axes, not
// its USB ids or HID usage, so look it up among the HID devices by those and
// judge it as macos_devices_callback() does: a 3Dconnexion device recognized
// only by its ids is accepted, and a non-joystick interface (e.g. the mouse of
// a Universal Receiver, whose manufacturer is "3Dconnexion") is rejected.
// Returns nullopt if no HID device has its names; otherwise whether it is a
// 3Dconnexion device, and if so its device data (as listed, to save as the
// device id).
struct NdofDeviceIdentity
{
    bool is_3dconnexion;
    LLSD data;
};
static std::optional<NdofDeviceIdentity> identify_ndof_device(const NDOF_Device* dev)
{
    std::vector<LLSD> named = hid_devices_named(ndof_name(dev->manufacturer), ndof_name(dev->product));
    if (named.empty())
    {
        return std::nullopt;
    }
    std::vector<LLSD> same_axes;
    for (const LLSD& data : named)
    {
        if (data["ndof_axes"].asInteger() == dev->axes_count)
        {
            same_axes.push_back(data);
        }
    }
    // If none has its axis count (it shouldn't happen), go by the names alone
    const std::vector<LLSD>& candidates = same_axes.empty() ? named : same_axes;
    bool is_3dconnexion = LLViewerJoystick::is3DConnexionDeviceData(candidates.front());
    for (const LLSD& data : candidates)
    {
        if (LLViewerJoystick::is3DConnexionDeviceData(data) != is_3dconnexion)
        {
            LL_WARNS("Joystick") << "Can't tell which interface of '" << ndof_name(dev->product)
                                 << "' ndof has (" << dev->axes_count << " axes), not using it" << LL_ENDL;
            return NdofDeviceIdentity{ false, LLSD() };
        }
    }
    return NdofDeviceIdentity{ is_3dconnexion, is_3dconnexion ? candidates.front() : LLSD() };
}

// Is a hotplugged device a 3Dconnexion device?  If so, 'device_id' gets its
// device data to use as the device id (as acceptInitializedDevice() does), or
// LLSD() if no HID device has its names.
static bool is_3dconnexion_hotplugged(const NDOF_Device* dev, LLSD& device_id)
{
    device_id = LLSD();
    if (!dev)
    {
        return false;
    }
    std::optional<NdofDeviceIdentity> identified = identify_ndof_device(dev);
    if (!identified)
    {
        return is_3dconnexion_ndof(dev);
    }
    device_id = identified->data;
    return identified->is_3dconnexion;
}
#endif // LIB_NDOF

#endif


// -----------------------------------------------------------------------------
void LLViewerJoystick::updateEnabled(bool autoenable)
{
    if (mDriverState == JDS_UNINITIALIZED)
    {
        if (gSavedSettings.getBOOL("JoystickEnabled"))
        {
            // Remember that the user had it enabled, so a device that shows up
            // later (macOS hotplug, Windows WM_DEVICECHANGE, or a later session)
            // can turn it back on; see finishDeviceSetup().  Saved, because
            // JoystickEnabled=false is too.
            gSavedSettings.setS32("JoystickReenableOnConnect", JROC_YES);
        }
        // Otherwise leave JROC_UNKNOWN alone: an older viewer may have switched
        // JoystickEnabled off because the device was missing.
        gSavedSettings.setBOOL("JoystickEnabled", false);
    }
    else
    {
        // autoenable if user specifically chose this device
        if (autoenable && (isLikeSpaceNavigator() || isDeviceUUIDSet()))
        {
            gSavedSettings.setBOOL("JoystickEnabled", true );
        }
    }
    // No flycam exit here when the joystick ends up disabled: the flycam may be
    // driven by keyboard or game controller instead (see toggleFlycam()).
}

bool LLViewerJoystick::getOverrideCamera()
{
    return gAgentCamera.isUsingFlycam();
}

// -----------------------------------------------------------------------------
#if LIB_NDOF
// The hotplug callbacks run on libndofdev's own thread (on macOS a dispatch
// queue running a CFRunLoop; they never fire on Windows or Linux), so they only
// queue the event here.  processHotplugEvents() handles them on the main thread,
// in order, which may touch the device lists, settings and the camera.
namespace
{
    struct NdofHotplugEvent
    {
        bool added;
        NDOF_Device* dev;
    };
    std::mutex sNdofHotplugMutex;
    std::vector<NdofHotplugEvent> sNdofHotplugEvents;

    void queue_ndof_hotplug_event(bool added, NDOF_Device* dev)
    {
        std::lock_guard<std::mutex> lock(sNdofHotplugMutex);
        sNdofHotplugEvents.push_back({ added, dev });
    }
}

NDOF_HotPlugResult LLViewerJoystick::HotPlugAddCallback(NDOF_Device *dev)
{
    // Note: hotplug thread.  Whether to use the device is decided on the main
    // thread, so keep it either way: libndofdev only offers joystick-like
    // devices, reuses a kept device's struct when it is replugged, and frees
    // them all in ndof_libcleanup().  (Discarding would have libndofdev free
    // the struct right away, before the main thread got to look at it.)
    if (!dev)
    {
        return NDOF_DISCARD_HOTPLUGGED;
    }
    queue_ndof_hotplug_event(true, dev);
    return NDOF_KEEP_HOTPLUGGED;
}

void LLViewerJoystick::HotPlugRemovalCallback(NDOF_Device *dev)
{
    // Note: hotplug thread; see processHotplugEvents()
    queue_ndof_hotplug_event(false, dev);
}
#endif

// -----------------------------------------------------------------------------
void LLViewerJoystick::processHotplugEvents()
{
#if LIB_NDOF
    std::vector<NdofHotplugEvent> events;
    {
        std::lock_guard<std::mutex> lock(sNdofHotplugMutex);
        events.swap(sNdofHotplugEvents);
    }
    for (const NdofHotplugEvent& event : events)
    {
        if (event.added)
        {
            handleHotplugAdded(event.dev);
        }
        else
        {
            handleHotplugRemoved(event.dev);
        }
    }
#endif
}

#if LIB_NDOF
// -----------------------------------------------------------------------------
void LLViewerJoystick::handleHotplugAdded(NDOF_Device *dev)
{
    // Note: macOS only: hotplug callbacks never fire on Windows or Linux
    if (!dev)
    {
        return;
    }
#if LL_DARWIN
    // The device list changed: a hidden device may be reachable now.
    mHiddenDevices.clear();
    LLSD device_id;
#endif
    if (mDriverState == JDS_UNINITIALIZED
#if LL_DARWIN
        && is_3dconnexion_hotplugged(dev, device_id))
#else
        && is_3dconnexion_ndof(dev))
#endif
    {
        LL_INFOS("Joystick") << "Hotplugged device, will use it: " << (void*)(dev) << LL_ENDL;
        ndof_dump(stderr, dev);

#if LL_DARWIN
        // Make the device id name the device in use, as the floater shows
        // and saves it (see acceptInitializedDevice()).
        mLastDeviceUUID = device_id;
#endif

        // POTENTIAL LEAK: libndofdev has no per-device free and we belive its memory is
        // only released by ndof_libcleanup().  We don't want to free it ourselves for
        // worry it might still be used later, so we drop it.
        mNdofDev = dev;

        // Use absolute values, same as what initDevice() does.
        // moveAvatar() only turns them into deltas (with Cursor3D) if 'absolute' is set,
        // and ndof_create() leaves it 0 for a hotplugged device.
        // Leave the range alone because unlike the initDevice() case:
        // libndofdev already scaled this device to ndof_create()'s default when
        // it opened it, and updateStatus() normalizes by whatever axes_max the
        // device was opened with.
        dev->absolute = 1;

        mDriverState = JDS_INITIALIZED;
        // Record it for the viewer stats, as acceptInitializedDevice() does
        mSessionDevices.try_emplace(ndof_name(dev->product), false);

        // Same enable rules and first-device setup as init().  Only for a
        // device we use: with no device, updateEnabled() would switch
        // JoystickEnabled off, undoing handleHotplugRemoved() leaving it on
        // so the setting survives an unplug/replug.
        finishDeviceSetup(false, true);
    }
    // Otherwise libndofdev keeps the device (see HotPlugAddCallback()) and we
    // just don't use it.
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::handleHotplugRemoved(NDOF_Device *dev)
{
    // Note: macOS only: hotplug callbacks never fire on Windows or Linux
#if LL_DARWIN
    // The device list changed: a hidden device may be reachable now.
    mHiddenDevices.clear();
#endif
    if (dev && mNdofDev == dev)
    {
        LL_INFOS("Joystick") << "Removed device in use: mNdofDev=" << mNdofDev << LL_ENDL;
        ndof_dump(stderr, dev);
        mDriverState = JDS_UNINITIALIZED;

        // POTENTIAL LEAK: ndofdev_external.h doesn't say what becomes of 'dev' after this
        // callback, so we don't free it or keep using it.  init() allocates a new struct if
        // it needs one (and a replug hands us a new 'dev' via HotPlugAddCallback()).
        // If libndofdev doesn't free 'dev' itself, its memory is lost until ndof_libcleanup().
        mNdofDev = nullptr;

        // Leave JoystickEnabled alone (don't call updateEnabled()): it is the user's
        // choice and should survive an unplug/replug.  Just stop flying the camera
        // with a device that's gone.
        if (gAgentCamera.isUsingFlycam())
        {
            gAgentCamera.toggleFlycam();
        }
    }
}
#endif

// -----------------------------------------------------------------------------
LLViewerJoystick::LLViewerJoystick()
{
    for (int i = 0; i < 6; i++)
    {
        mAxes[i] = sDelta[i] = sLastDelta[i] = 0.0f;
    }
    memset(mBtn, 0, sizeof(mBtn));

    // factor in bandwidth? bandwidth = gViewerStats->mKBitStat
    mPerfScale = 4000.f / (F32)gSysCPU.getMHz(); // hmm.  why?

    mLastDeviceUUID = LLSD::Integer(1);
}

// -----------------------------------------------------------------------------
LLViewerJoystick::~LLViewerJoystick()
{
    if (mDriverState == JDS_INITIALIZED)
    {
        terminate();
    }
}

// -----------------------------------------------------------------------------
// Shared by init() and handleHotplugAdded(), after a device was looked for.
void LLViewerJoystick::finishDeviceSetup(bool autoenable, bool hotplug)
{
    // Autoenable the joystick for recognized devices if nothing was connected
    // previously, so a user who chose "None" doesn't get it turned back on.
    // Also restore it if it was only disabled because no device was connected.
    // If we don't know (settings from an older viewer), behave like it did: it
    // autoenabled on hotplug, but not at startup or when the floater opened, so
    // a user who chose "None" with the device connected keeps that choice (and
    // we record it as JROC_NO below).
    S32 reenable = gSavedSettings.getS32("JoystickReenableOnConnect");
    bool restore = (mDriverState == JDS_INITIALIZED
                    && (reenable == JROC_YES || (hotplug && reenable == JROC_UNKNOWN)));
    if (!autoenable)
    {
        autoenable = restore || gSavedSettings.getString("JoystickInitialized").empty();
    }
    updateEnabled(autoenable);

    if (mDriverState == JDS_INITIALIZED)
    {
        gSavedSettings.setS32("JoystickReenableOnConnect", JROC_NO);

        // A 3Dconnexion device is plugged in (only those are accepted), we have defaults for it.
        if (gSavedSettings.getString("JoystickInitialized") != "SpaceNavigator")
        {
            // Only set the defaults if we haven't already (in case they were overridden)
            setSNDefaults();
            gSavedSettings.setString("JoystickInitialized", "SpaceNavigator");
        }
    }
    else
    {
        // No device connected, don't change any settings
    }
    LL_INFOS("Joystick") << "ndof: mDriverState=" << mDriverState << "; mNdofDev="
            << (void*)(mNdofDev) << "; libinit=" << sNdofLibInitialized << LL_ENDL;
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::init(bool autoenable, bool hotplug)
{
#if LIB_NDOF
    mDriverState = JDS_INITIALIZING;

    loadDeviceIdFromSettings();

    if (!sNdofLibInitialized)
    {
        // Note: The HotPlug callbacks are not actually getting called on Windows
        if (ndof_libinit(HotPlugAddCallback,
                         HotPlugRemovalCallback,
                         gViewerWindow->getWindow()->getDirectInput8()))
        {
            mDriverState = JDS_UNINITIALIZED;
        }
        else
        {
            // NB: ndof_libinit succeeds when there's no device
            sNdofLibInitialized = true;
        }
    }

    if (sNdofLibInitialized && !mNdofDev)
    {
        // allocate memory for an eventual device; also after a hot-unplug
        // (see handleHotplugRemoved()) or a failed ndof_create()
        mNdofDev = ndof_create();
    }

    if (sNdofLibInitialized)
    {
        if (mNdofDev)
        {
            U32 device_type = 0;
            void* win_callback = nullptr;
            std::function<bool(std::string&, LLSD&, void*)> osx_callback;
            // di8_devices_callback callback is immediate and happens in scope of getInputDevices()
#if LL_WINDOWS && !LL_MESA_HEADLESS
            // space navigator is marked as DI8DEVCLASS_GAMECTRL in ndof lib
            device_type = DI8DEVCLASS_GAMECTRL;
            win_callback = &di8_devices_callback;
#elif LL_DARWIN
            osx_callback = macos_devices_callback;

            // Only reopen a saved 3Dconnexion device (an older viewer could have saved any
            // joystick-like device), and only if it can be asked for exactly: ndof_init_first()
            // treats an empty name as "any device".
            if (is3DConnexionDeviceData(mLastDeviceUUID) && ndof_requestable(mLastDeviceUUID))
            {
                std::string manufacturer = mLastDeviceUUID["manufacturer"].asString();
                std::string product = mLastDeviceUUID["product"].asString();

                strncpy(mNdofDev->manufacturer, manufacturer.c_str(), sizeof(mNdofDev->manufacturer));
                strncpy(mNdofDev->product, product.c_str(), sizeof(mNdofDev->product));

                bool opened_requested = false;
                if (ndofInitRequested(opened_requested))
                {
                    mDriverState = JDS_INITIALIZING;
                    // Saved device no longer exist
                    // No device found
                    LL_WARNS() << "ndof_init_first FAILED" << LL_ENDL;
                }
                else
                {
                    // Trust the saved identification only if ndof opened that very device;
                    // otherwise acceptInitializedDevice() judges what it opened, and if it
                    // accepts it, makes the device id name it.
                    acceptInitializedDevice(opened_requested, opened_requested);
                }
            }
#endif
            if (mDriverState != JDS_INITIALIZED)
            {
                if (!gViewerWindow->getWindow()->getInputDevices(device_type, osx_callback, win_callback, NULL))
                {
                    LL_INFOS("Joystick") << "Failed to gather input devices. Falling back to ndof's init" << LL_ENDL;
                    // Failed to gather devices, init first suitable one
                mLastDeviceUUID = LLSD();
                void *preffered_device = NULL;
                initDevice(preffered_device);
            }
            }

            if (mDriverState == JDS_INITIALIZING)
            {
                LL_INFOS("Joystick") << "Found no matching joystick devices." << LL_ENDL;
                mDriverState = JDS_UNINITIALIZED;
            }
        }
        else
        {
            mDriverState = JDS_UNINITIALIZED;
        }
    }

    finishDeviceSetup(autoenable, hotplug);

#endif
}

void LLViewerJoystick::initDevice(LLSD &guid)
{
#if LIB_NDOF
    mLastDeviceUUID = guid;
    U32 device_type = 0;
    void* win_callback = nullptr;
    std::function<bool(std::string&, LLSD&, void*)> osx_callback;
    if (sNdofLibInitialized && !mNdofDev)
    {
        // After a hot-unplug (see handleHotplugRemoved()) or a failed
        // ndof_create() in acceptInitializedDevice(), as init() does
        mNdofDev = ndof_create();
    }
    if (!mNdofDev)
    {
        // Don't leave JDS_INITIALIZING behind: handleHotplugAdded() only takes
        // a device while JDS_UNINITIALIZED.
        mDriverState = JDS_UNINITIALIZED;
        return;
    }
    mDriverState = JDS_INITIALIZING;

#if LL_WINDOWS && !LL_MESA_HEADLESS
    // space navigator is marked as DI8DEVCLASS_GAMECTRL in ndof lib
    device_type = DI8DEVCLASS_GAMECTRL;
    win_callback = &di8_devices_callback;
#elif LL_DARWIN
    osx_callback = macos_devices_callback;
    // Only reopen a saved 3Dconnexion device (an older viewer could have saved any
    // joystick-like device), and only if it can be asked for exactly: ndof_init_first()
    // treats an empty name as "any device".
    if (is3DConnexionDeviceData(mLastDeviceUUID) && ndof_requestable(mLastDeviceUUID))
    {
        std::string manufacturer = mLastDeviceUUID["manufacturer"].asString();
        std::string product = mLastDeviceUUID["product"].asString();

        strncpy(mNdofDev->manufacturer, manufacturer.c_str(), sizeof(mNdofDev->manufacturer));
        strncpy(mNdofDev->product, product.c_str(), sizeof(mNdofDev->product));

        bool opened_requested = false;
        if (ndofInitRequested(opened_requested))
        {
            mDriverState = JDS_INITIALIZING;
            // Saved device no longer exist
            // Np other device present
            LL_WARNS() << "ndof_init_first FAILED" << LL_ENDL;
        }
        else
        {
            // Trust the saved identification only if ndof opened that very device;
            // otherwise acceptInitializedDevice() judges what it opened, and if it
            // accepts it, makes the device id name it.
            acceptInitializedDevice(opened_requested, opened_requested);
        }
    }
#endif

    if (mDriverState != JDS_INITIALIZED)
    {
        if (!gViewerWindow->getWindow()->getInputDevices(device_type, osx_callback, win_callback, NULL))
        {
            LL_INFOS("Joystick") << "Failed to gather input devices. Falling back to ndof's init" << LL_ENDL;
            // Failed to gather devices from window, init first suitable one
            void *preffered_device = NULL;
            mLastDeviceUUID = LLSD();
            initDevice(preffered_device);
        }
    }

    if (mDriverState == JDS_INITIALIZING)
    {
        LL_INFOS("Joystick") << "Found no matching joystick devices." << LL_ENDL;
        mDriverState = JDS_UNINITIALIZED;
    }
#endif
}

bool LLViewerJoystick::initDevice(void * preffered_device /*LPDIRECTINPUTDEVICE8*/, const std::string &name, const LLSD &guid, bool is_3dconnexion)
{
#if LIB_NDOF
    // Only keep guid if the device opens: di8_devices_callback treats a set
    // device id as the user's choice and would skip every remaining device.
    LLSD previous_uuid = mLastDeviceUUID;
    mLastDeviceUUID = guid;

    if (!mNdofDev)
    {
        mLastDeviceUUID = previous_uuid;
        return false;
    }

#if LL_DARWIN
    if (guid.isMap())
    {
        std::string manufacturer = mLastDeviceUUID["manufacturer"].asString();
        std::string product = mLastDeviceUUID["product"].asString();

        strncpy(mNdofDev->manufacturer, manufacturer.c_str(), sizeof(mNdofDev->manufacturer));
        strncpy(mNdofDev->product, product.c_str(), sizeof(mNdofDev->product));
    }
    else
    {
        mNdofDev->product[0] = '\0';
        mNdofDev->manufacturer[0] = '\0';
    }
#else
    strncpy(mNdofDev->product, name.c_str(), sizeof(mNdofDev->product));
    mNdofDev->manufacturer[0] = '\0';
#endif

    if (initDevice(preffered_device, is_3dconnexion))
    {
        return true;
    }
    mLastDeviceUUID = previous_uuid;
    return false;
#else
    return false;
#endif
}

bool LLViewerJoystick::initDevice(void * preffered_device /* LPDIRECTINPUTDEVICE8* */, bool is_3dconnexion)
{
#if LIB_NDOF
    if (!mNdofDev)
    {
        mDriverState = JDS_UNINITIALIZED;
        return false;
    }

    // Different joysticks will return different ranges of raw values.
    // Since we want to handle every device in the same uniform way,
    // we initialize the mNdofDev struct and we set the range
    // of values we would like to receive.
    //
    // HACK: On Windows, libndofdev passes our range to DI with a
    // SetProperty call. This works but with one notable exception, the
    // SpaceNavigator, who doesn't seem to care about the SetProperty
    // call. In theory, we should handle this case inside libndofdev.
    // However, the range we're setting here is arbitrary anyway,
    // so let's just use the SpaceNavigator range for our purposes.
    mNdofDev->axes_min = (long)-MAX_JOYSTICK_INPUT_VALUE;
    mNdofDev->axes_max = (long)+MAX_JOYSTICK_INPUT_VALUE;

    // libndofdev could be used to return deltas.  Here we choose to
    // just have the absolute values instead.
    mNdofDev->absolute = 1;

    // ndof must only open 3Dconnexion devices: generic game controllers belong to
    // LLGameControl (SDL).  But each platform's ndof_init_first() falls back to
    // "the first joystick-like device" when it isn't told exactly which device
    // to open, so don't call it unless it is.
#if LL_WINDOWS && !LL_MESA_HEADLESS
    // With no DirectInput device, ndof_init_first() opens the first
    // DI8DEVCLASS_GAMECTRL device.  di8_devices_callback() always passes one.
    if (!preffered_device || !*((LPDIRECTINPUTDEVICE8 *)preffered_device))
    {
        LL_INFOS("Joystick") << "No 3Dconnexion device given, not letting ndof pick one" << LL_ENDL;
        mDriverState = JDS_UNINITIALIZED;
        return false;
    }
    // If Acquire() fails on our device, ndof_init_first() opens the first
    // DI8DEVCLASS_GAMECTRL device instead and copies that device's name into
    // 'product' (di8_devices_callback() checks Acquire() to avoid this).
    // Put a marker in 'product' to detect it: when it opens our device,
    // ndof_init_first() leaves 'product' alone (only its fallback,
    // EnumNDOFDeviceCallback(), writes it; libndofdev v0.1.a0b7d99,
    // ndofdev_win.cpp).
    constexpr char REQUESTED_MARKER[] = "\x01ll-requested-device";
    std::string requested_product = ndof_name(mNdofDev->product);
    strncpy(mNdofDev->product, REQUESTED_MARKER, sizeof(mNdofDev->product));
#elif LL_DARWIN
    // ndof_init_first() opens the first joystick-like device whose names start
    // like these; an empty name matches any device, unless ndofInitRequested()
    // can ask for the device's axis count instead.
    std::string requested_product = ndof_name(mNdofDev->product);
    if ((requested_product.empty() && !ndof_requestable(mLastDeviceUUID))
        || !(is_3dconnexion || is_3dconnexion_ndof(mNdofDev)))
    {
        LL_INFOS("Joystick") << "Not a 3Dconnexion device, not opening: '" << requested_product << "'" << LL_ENDL;
        mDriverState = JDS_UNINITIALIZED;
        return false;
    }
#elif LL_LINUX
    // Without a 3Dconnexion evdev device ndof_init_first() opens the first SDL
    // joystick: allow that only if it's a 3Dconnexion device too.
    std::optional<std::string> expected_name = find_open_libndofdev_evdev_device();
    if (!expected_name)
    {
        expected_name = find_open_libndofdev_sdl_device();
    }
    if (!expected_name)
    {
        LL_INFOS("Joystick") << "No 3Dconnexion device ndof can open" << LL_ENDL;
        mDriverState = JDS_UNINITIALIZED;
        return false;
    }
#endif

    // init & use the first suitable NDOF device found on the USB chain
    // On windows preffered_device needs to be a pointer to LPDIRECTINPUTDEVICE8
#if LL_DARWIN
    bool opened_requested = false;
    int ndof_result = ndofInitRequested(opened_requested);
#else
    int ndof_result = ndof_init_first(mNdofDev, preffered_device);
#endif

#if LL_WINDOWS && !LL_MESA_HEADLESS
    bool opened_requested = true;
    if (strncmp(mNdofDev->product, REQUESTED_MARKER, sizeof(REQUESTED_MARKER)) == 0)
    {
        strncpy(mNdofDev->product, requested_product.c_str(), sizeof(mNdofDev->product));
    }
    else if (ndof_result == 0)
    {
        opened_requested = false;
        // ndof opened a different device than ours: only accept it by name.
        // Note: if it's rejected, ndof keeps it acquired (but never reads it):
        // libndofdev can't release a single device.
        LL_WARNS("Joystick") << "ndof opened another device than requested: "
                             << ndof_name(mNdofDev->product) << LL_ENDL;
        is_3dconnexion = false;
    }
#elif LL_DARWIN
    // Trust the caller's identification only if ndof opened that very device
    is_3dconnexion = is_3dconnexion && opened_requested;
#elif LL_LINUX
    // ndof opened the device found above (evdev, or the SDL fallback)
    is_3dconnexion = (ndof_name(mNdofDev->product) == *expected_name);
#endif

    if (ndof_result)
    {
        mDriverState = JDS_UNINITIALIZED;
        LL_WARNS() << "ndof_init_first FAILED" << LL_ENDL;
    }
    else
    {
#if LL_DARWIN || (LL_WINDOWS && !LL_MESA_HEADLESS)
        return acceptInitializedDevice(is_3dconnexion, opened_requested);
#else
        return acceptInitializedDevice(is_3dconnexion);
#endif
    }
#endif
    return false;
}

#if LIB_NDOF && LL_DARWIN
int LLViewerJoystick::ndofInitRequested(bool& opened_requested)
{
    opened_requested = false;
    std::string manufacturer = ndof_name(mNdofDev->manufacturer);
    std::string product = ndof_name(mNdofDev->product);

    // libndofdev opens the first matching device
    // axes is part of the request, where a value of 0 means "any number is acceptable"
    S32 axes = 0;
    if (mLastDeviceUUID.isMap()
        && (product.empty() || count_hid_devices_ndof_matches(manufacturer, product) > 1))
    {
        axes = mLastDeviceUUID["axes"].asInteger();
    }
    mNdofDev->axes_count = (short)axes; // 0: any number

    // Check if this device has already been rejected
    std::tuple<std::string, std::string, S32> requested(manufacturer, product, axes);
    if (mHiddenDevices.contains(requested))
    {
        // Every rejection costs a leaked device pointer, so don't try to reload this one.
        LL_DEBUGS("Joystick") << "Not retrying hidden device: '" << product << "'" << LL_ENDL;
        return -1;
    }

    // Try to open it
    int result = ndof_init_first(mNdofDev, nullptr);
    if (result == 0)
    {
        opened_requested = ndof_opened_requested(mNdofDev, manufacturer, product);
        if (!opened_requested)
        {
            // e.g. a device listed earlier with empty (or shorter) names, like
            // a generic gamepad, hides ours.
            LL_WARNS("Joystick") << "Asked ndof for '" << manufacturer << "' '" << product
                                 << "' (" << axes << " axes) but it opened '"
                                 << ndof_name(mNdofDev->manufacturer) << "' '"
                                 << ndof_name(mNdofDev->product)
                                 << "' instead; not retrying until a device is plugged in or removed"
                                 << LL_ENDL;
            mHiddenDevices.insert(std::move(requested));
        }
    }
    return result;
}
#endif

bool LLViewerJoystick::acceptInitializedDevice(bool is_3dconnexion, bool opened_requested)
{
#if LIB_NDOF
    // ndof_init_first() will open any joystick-like device (e.g. an Xbox
    // controller via DirectInput), but ndof is only meant to drive 3Dconnexion
    // devices: everything else is handled by LLGameControl (SDL).  Accepting a
    // generic controller here would have both paths drive the flycam from the
    // same physical input.
    // Note: this is the only place (besides handleHotplugAdded()) that sets
    // JDS_INITIALIZED, so an initialized driver always has a 3Dconnexion device.
#if LL_DARWIN
    // Judge the interface ndof actually opened, not the one we asked for, nor by
    // its names alone: a Universal Receiver's mouse shares the SpaceMouse's names
    // and its "3Dconnexion" manufacturer.
    std::optional<NdofDeviceIdentity> identified = identify_ndof_device(mNdofDev);
    if (identified)
    {
        is_3dconnexion = identified->is_3dconnexion;
    }
    else
#endif
    {
        is_3dconnexion = is_3dconnexion || is_3dconnexion_ndof(mNdofDev);
    }
    if (is_3dconnexion)
    {
        if (!opened_requested)
        {
            // ndof opened another device than mLastDeviceUUID names: make the
            // device id name the device in use, as the floater shows and saves
            // it.  On macOS that's its HID device data.  On Windows we don't know
            // which DirectInput device ndof fell back to, so no id: the floater
            // then lists the device by its description, and the next session
            // opens the first 3Dconnexion device.
#if LL_DARWIN
            mLastDeviceUUID = identified ? identified->data : LLSD();
#else
            mLastDeviceUUID = LLSD();
#endif
            LL_INFOS("Joystick") << "Using '" << ndof_name(mNdofDev->product)
                                 << "' instead of the requested device" << LL_ENDL;
        }
        mDriverState = JDS_INITIALIZED;
        mSessionDevices.try_emplace(ndof_name(mNdofDev->product), false);
        return true;
    }
    LL_INFOS("Joystick") << "Ignoring non-3Dconnexion device: " << ndof_name(mNdofDev->product) << LL_ENDL;
    // Leave the state as INITIALIZING so callers still report "no matching device"
    mDriverState = JDS_INITIALIZING;

    // Don't reuse this NDOF_Device for the next attempt: ndof_init_first() would
    // overwrite its handle on the rejected device without releasing it, and on
    // macOS a hot-unplug of the rejected device would be reported for it.
    // libndofdev has no per-device close, so retire it instead:
    // - Windows and macOS: the library keeps every NDOF_Device it created and
    //   disposes of them (Windows: releasing the DirectInput device) in
    //   ndof_libcleanup().  On macOS a rejected device was never opened by
    //   ndof_init_first() (it only records which HID device to read).
    // - Linux: open-libndofdev doesn't track or close devices, so this struct and
    //   the rejected device stay allocated/open until exit.  With the check in
    //   initDevice() this only happens if a device disappears during the call.
    mNdofDev = ndof_create();
#endif
    return false;
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::terminate()
{
#if LIB_NDOF
    if (sNdofLibInitialized)
    {
        ndof_libcleanup(); // frees alocated memory in mNdofDev
        {
            // Queued hotplug events name devices ndof_libcleanup() just freed
            std::lock_guard<std::mutex> lock(sNdofHotplugMutex);
            sNdofHotplugEvents.clear();
        }
        sNdofLibInitialized = false;
        mDriverState = JDS_UNINITIALIZED;
        mNdofDev = NULL;
        LL_INFOS("Joystick") << "Terminated connection with NDOF device." << LL_ENDL;
    }
#endif
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::updateStatus()
{
#if LIB_NDOF
    if (mNdofDev != NULL && mDriverState == JDS_INITIALIZED)
    {
        ndof_update(mNdofDev);
        for (int i=0; i<6; i++)
        {
            mAxes[i] = (F32) mNdofDev->axes[i] / mNdofDev->axes_max;
        }
        for (int i=0; i<16; i++)
        {
            mBtn[i] = mNdofDev->buttons[i];
        }

        // Remember that this device produced real input, for the viewer stats.
        // The threshold ignores small resting drift on the axes.
        constexpr F32 USED_AXIS_THRESHOLD = 0.1f;
        bool used = std::any_of(std::begin(mAxes), std::end(mAxes),
                        [](F32 axis) { return fabsf(axis) > USED_AXIS_THRESHOLD; })
                    || std::any_of(std::begin(mBtn), std::end(mBtn),
                        [](long btn) { return btn != 0; });
        if (used)
        {
            auto it = mSessionDevices.find(ndof_name(mNdofDev->product));
            if (it != mSessionDevices.end())
            {
                it->second = true;
            }
        }
    }
#endif
}

// -----------------------------------------------------------------------------
F32 LLViewerJoystick::getJoystickAxis(U32 axis) const
{
    if (axis < 6)
    {
        return mAxes[axis];
    }
    return 0.f;
}

// -----------------------------------------------------------------------------
U32 LLViewerJoystick::getJoystickButton(U32 button) const
{
    if (button < 16)
    {
        return mBtn[button];
    }
    return 0;
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::handleRun(F32 inc)
{
    // Decide whether to walk or run by applying a threshold, with slight
    // hysteresis to avoid oscillating between the two with input spikes.
    // Analog speed control would be better, but not likely any time soon.
    if (inc > gSavedSettings.getF32("JoystickRunThreshold"))
    {
        if (1 == mJoystickRun)
        {
            ++mJoystickRun;
            gAgent.setRunning();
            gAgent.sendWalkRun(gAgent.getRunning());
        }
        else if (0 == mJoystickRun)
        {
            // hysteresis - respond NEXT frame
            ++mJoystickRun;
        }
    }
    else
    {
        if (mJoystickRun > 0)
        {
            --mJoystickRun;
            if (0 == mJoystickRun)
            {
                gAgent.clearRunning();
                gAgent.sendWalkRun(gAgent.getRunning());
            }
        }
    }
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::agentJump()
{
    gAgent.moveUp(1);
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::agentSlide(F32 inc)
{
    if (inc < 0.f)
    {
        gAgent.moveLeft(1);
    }
    else if (inc > 0.f)
    {
        gAgent.moveLeft(-1);
    }
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::agentPush(F32 inc)
{
    if (inc < 0.f)                            // forward
    {
        gAgent.moveAt(1, false);
    }
    else if (inc > 0.f)                       // backward
    {
        gAgent.moveAt(-1, false);
    }
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::agentFly(F32 inc)
{
    if (inc < 0.f)
    {
        if (! (gAgent.getFlying() ||
               !gAgent.canFly() ||
               gAgent.upGrabbed() ||
               !gSavedSettings.getBOOL("AutomaticFly")) )
        {
            gAgent.setFlying(true);
        }
        gAgent.moveUp(1);
    }
    else if (inc > 0.f)
    {
        // crouch
        gAgent.moveUp(-1);
    }
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::agentPitch(F32 pitch_inc)
{
    if (pitch_inc < 0)
    {
        gAgent.setControlFlags(AGENT_CONTROL_PITCH_POS);
    }
    else if (pitch_inc > 0)
    {
        gAgent.setControlFlags(AGENT_CONTROL_PITCH_NEG);
    }

    gAgent.pitch(-pitch_inc);
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::agentYaw(F32 yaw_inc)
{
    // Cannot steer some vehicles in mouselook if the script grabs the controls
    if (gAgentCamera.cameraMouselook() && !gSavedSettings.getBOOL("JoystickMouselookYaw"))
    {
        gAgent.rotate(-yaw_inc, gAgent.getReferenceUpVector());
    }
    else
    {
        if (yaw_inc < 0)
        {
            gAgent.setControlFlags(AGENT_CONTROL_YAW_POS);
        }
        else if (yaw_inc > 0)
        {
            gAgent.setControlFlags(AGENT_CONTROL_YAW_NEG);
        }

        gAgent.yaw(-yaw_inc);
    }
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::resetDeltas(S32 axis[])
{
    for (U32 i = 0; i < 6; i++)
    {
        sLastDelta[i] = -mAxes[axis[i]];
        sDelta[i] = 0.f;
    }

    sLastDelta[6] = sDelta[6] = 0.f;
    mResetFlag = false;
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::moveObjects(bool reset)
{
    static bool toggle_send_to_sim = false;

    if (!gFocusMgr.getAppHasFocus() || mDriverState != JDS_INITIALIZED
        || !gSavedSettings.getBOOL("JoystickEnabled") || !gSavedSettings.getBOOL("JoystickBuildEnabled"))
    {
        return;
    }

    S32 axis[] =
    {
        gSavedSettings.getS32("JoystickAxis0"),
        gSavedSettings.getS32("JoystickAxis1"),
        gSavedSettings.getS32("JoystickAxis2"),
        gSavedSettings.getS32("JoystickAxis3"),
        gSavedSettings.getS32("JoystickAxis4"),
        gSavedSettings.getS32("JoystickAxis5"),
    };

    if (reset || mResetFlag)
    {
        resetDeltas(axis);
        return;
    }

    F32 axis_scale[] =
    {
        gSavedSettings.getF32("BuildAxisScale0"),
        gSavedSettings.getF32("BuildAxisScale1"),
        gSavedSettings.getF32("BuildAxisScale2"),
        gSavedSettings.getF32("BuildAxisScale3"),
        gSavedSettings.getF32("BuildAxisScale4"),
        gSavedSettings.getF32("BuildAxisScale5"),
    };

    F32 dead_zone[] =
    {
        gSavedSettings.getF32("BuildAxisDeadZone0"),
        gSavedSettings.getF32("BuildAxisDeadZone1"),
        gSavedSettings.getF32("BuildAxisDeadZone2"),
        gSavedSettings.getF32("BuildAxisDeadZone3"),
        gSavedSettings.getF32("BuildAxisDeadZone4"),
        gSavedSettings.getF32("BuildAxisDeadZone5"),
    };

    F32 cur_delta[6];
    F32 time = gFrameIntervalSeconds.value();

    // avoid making ridicously big movements if there's a big drop in fps
    if (time > .2f)
    {
        time = .2f;
    }

    // max feather is 32
    F32 feather = gSavedSettings.getF32("BuildFeathering");
    bool is_zero = true, absolute = gSavedSettings.getBOOL("Cursor3D");

    for (U32 i = 0; i < 6; i++)
    {
        cur_delta[i] = -mAxes[axis[i]];
        F32 tmp = cur_delta[i];
        if (absolute)
        {
            cur_delta[i] = cur_delta[i] - sLastDelta[i];
        }
        sLastDelta[i] = tmp;
        is_zero = is_zero && (cur_delta[i] == 0.f);

        if (cur_delta[i] > 0)
        {
            cur_delta[i] = llmax(cur_delta[i]-dead_zone[i], 0.f);
        }
        else
        {
            cur_delta[i] = llmin(cur_delta[i]+dead_zone[i], 0.f);
        }
        cur_delta[i] *= axis_scale[i];

        if (!absolute)
        {
            cur_delta[i] *= time;
        }

        sDelta[i] = sDelta[i] + (cur_delta[i]-sDelta[i])*time*feather;
    }

    U32 upd_type = UPD_NONE;
    LLVector3 v;

    if (!is_zero)
    {
        // Clear AFK state if moved beyond the deadzone
        if (gAwayTimer.getElapsedTimeF32() > LLAgent::MIN_AFK_TIME)
        {
            gAgent.clearAFK();
        }
        else
        {
            gAwayTriggerTimer.reset();
        }

        if (sDelta[0] || sDelta[1] || sDelta[2])
        {
            upd_type |= UPD_POSITION;
            v.setVec(sDelta[0], sDelta[1], sDelta[2]);
        }

        if (sDelta[3] || sDelta[4] || sDelta[5])
        {
            upd_type |= UPD_ROTATION;
        }

        // the selection update could fail, so we won't send
        if (LLSelectMgr::getInstance()->selectionMove(v, sDelta[3],sDelta[4],sDelta[5], upd_type))
        {
            toggle_send_to_sim = true;
        }
    }
    else if (toggle_send_to_sim)
    {
        LLSelectMgr::getInstance()->sendSelectionMove();
        toggle_send_to_sim = false;
    }
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::moveAvatar(bool reset)
{
    if (!gFocusMgr.getAppHasFocus() || mDriverState != JDS_INITIALIZED
        || !gSavedSettings.getBOOL("JoystickEnabled") || !gSavedSettings.getBOOL("JoystickAvatarEnabled"))
    {
        return;
    }

    S32 axis[] =
    {
        // [1 0 2 4  3  5]
        // [Z X Y RZ RX RY]
        gSavedSettings.getS32("JoystickAxis0"),
        gSavedSettings.getS32("JoystickAxis1"),
        gSavedSettings.getS32("JoystickAxis2"),
        gSavedSettings.getS32("JoystickAxis3"),
        gSavedSettings.getS32("JoystickAxis4"),
        gSavedSettings.getS32("JoystickAxis5")
    };

    if (reset || mResetFlag)
    {
        resetDeltas(axis);
        if (reset)
        {
            // Note: moving the agent triggers agent camera mode;
            //  don't do this every time we set mResetFlag (e.g. because we gained focus)
            gAgent.moveAt(0, true);
        }
        return;
    }

    bool is_zero = true;
    static bool button_held = false;

    if (mBtn[1] == 1)
    {
        // If AutomaticFly is enabled, then button1 merely causes a
        // jump (as the up/down axis already controls flying) if on the
        // ground, or cease flight if already flying.
        // If AutomaticFly is disabled, then button1 toggles flying.
        if (gSavedSettings.getBOOL("AutomaticFly"))
        {
            if (!gAgent.getFlying())
            {
                gAgent.moveUp(1);
            }
            else if (!button_held)
            {
                button_held = true;
                gAgent.setFlying(false);
            }
        }
        else if (!button_held)
        {
            button_held = true;
            gAgent.setFlying(!gAgent.getFlying());
        }

        is_zero = false;
    }
    else
    {
        button_held = false;
    }

    F32 axis_scale[] =
    {
        gSavedSettings.getF32("AvatarAxisScale0"),
        gSavedSettings.getF32("AvatarAxisScale1"),
        gSavedSettings.getF32("AvatarAxisScale2"),
        gSavedSettings.getF32("AvatarAxisScale3"),
        gSavedSettings.getF32("AvatarAxisScale4"),
        gSavedSettings.getF32("AvatarAxisScale5")
    };

    F32 dead_zone[] =
    {
        gSavedSettings.getF32("AvatarAxisDeadZone0"),
        gSavedSettings.getF32("AvatarAxisDeadZone1"),
        gSavedSettings.getF32("AvatarAxisDeadZone2"),
        gSavedSettings.getF32("AvatarAxisDeadZone3"),
        gSavedSettings.getF32("AvatarAxisDeadZone4"),
        gSavedSettings.getF32("AvatarAxisDeadZone5")
    };

    // time interval in seconds between this frame and the previous
    F32 time = gFrameIntervalSeconds.value();

    // avoid making ridicously big movements if there's a big drop in fps
    if (time > .2f)
    {
        time = .2f;
    }

    // note: max feather is 32.0
    F32 feather = gSavedSettings.getF32("AvatarFeathering");

    F32 cur_delta[6];
    F32 val, dom_mov = 0.f;
    U32 dom_axis = Z_I;
#if LIB_NDOF
    bool absolute = mNdofDev != NULL && (gSavedSettings.getBOOL("Cursor3D") && mNdofDev->absolute);
#else
    bool absolute = false;
#endif
    // remove dead zones and determine biggest movement on the joystick
    for (U32 i = 0; i < 6; i++)
    {
        cur_delta[i] = -mAxes[axis[i]];
        if (absolute)
        {
            F32 tmp = cur_delta[i];
            cur_delta[i] = cur_delta[i] - sLastDelta[i];
            sLastDelta[i] = tmp;
        }

        if (cur_delta[i] > 0)
        {
            cur_delta[i] = llmax(cur_delta[i]-dead_zone[i], 0.f);
        }
        else
        {
            cur_delta[i] = llmin(cur_delta[i]+dead_zone[i], 0.f);
        }

        // we don't care about Roll (RZ) and Z is calculated after the loop
        if (i != Z_I && i != RZ_I)
        {
            // find out the axis with the biggest joystick motion
            val = fabs(cur_delta[i]);
            if (val > dom_mov)
            {
                dom_axis = i;
                dom_mov = val;
            }
        }

        is_zero = is_zero && (cur_delta[i] == 0.f);
    }

    if (!is_zero)
    {
        // Clear AFK state if moved beyond the deadzone
        if (gAwayTimer.getElapsedTimeF32() > LLAgent::MIN_AFK_TIME)
        {
            gAgent.clearAFK();
        }
        else
        {
            gAwayTriggerTimer.reset();
        }

        setCameraNeedsUpdate(true);
    }

    // forward|backward movements overrule the real dominant movement if
    // they're bigger than its 20%. This is what you want 'cos moving forward
    // is what you do most. We also added a special (even more lenient) case
    // for RX|RY to allow walking while pitching and turning
    if (fabs(cur_delta[Z_I]) > .2f * dom_mov
        || ((dom_axis == RX_I || dom_axis == RY_I)
        && fabs(cur_delta[Z_I]) > .05f * dom_mov))
    {
        dom_axis = Z_I;
    }

    sDelta[X_I] = -cur_delta[X_I] * axis_scale[X_I];
    sDelta[Y_I] = -cur_delta[Y_I] * axis_scale[Y_I];
    sDelta[Z_I] = -cur_delta[Z_I] * axis_scale[Z_I];
    cur_delta[RX_I] *= -axis_scale[RX_I] * mPerfScale;
    cur_delta[RY_I] *= -axis_scale[RY_I] * mPerfScale;

    if (!absolute)
    {
        cur_delta[RX_I] *= time;
        cur_delta[RY_I] *= time;
    }
    sDelta[RX_I] += (cur_delta[RX_I] - sDelta[RX_I]) * time * feather;
    sDelta[RY_I] += (cur_delta[RY_I] - sDelta[RY_I]) * time * feather;

    handleRun((F32) sqrt(sDelta[Z_I]*sDelta[Z_I] + sDelta[X_I]*sDelta[X_I]));

    // Allow forward/backward movement some priority
    if (dom_axis == Z_I)
    {
        agentPush(sDelta[Z_I]);         // forward/back

        if (fabs(sDelta[X_I])  > .1f)
        {
            agentSlide(sDelta[X_I]);    // move sideways
        }

        if (fabs(sDelta[Y_I])  > .1f)
        {
            agentFly(sDelta[Y_I]);      // up/down & crouch
        }

        // too many rotations during walking can be confusing, so apply
        // the deadzones one more time (quick & dirty), at 50%|30% power
        F32 eff_rx = .3f * dead_zone[RX_I];
        F32 eff_ry = .3f * dead_zone[RY_I];

        if (sDelta[RX_I] > 0)
        {
            eff_rx = llmax(sDelta[RX_I] - eff_rx, 0.f);
        }
        else
        {
            eff_rx = llmin(sDelta[RX_I] + eff_rx, 0.f);
        }

        if (sDelta[RY_I] > 0)
        {
            eff_ry = llmax(sDelta[RY_I] - eff_ry, 0.f);
        }
        else
        {
            eff_ry = llmin(sDelta[RY_I] + eff_ry, 0.f);
        }


        if (fabs(eff_rx) > 0.f || fabs(eff_ry) > 0.f)
        {
            if (gAgent.getFlying())
            {
                agentPitch(eff_rx);
                agentYaw(eff_ry);
            }
            else
            {
                agentPitch(eff_rx);
                agentYaw(2.f * eff_ry);
            }
        }
    }
    else
    {
        agentSlide(sDelta[X_I]);        // move sideways
        agentFly(sDelta[Y_I]);          // up/down & crouch
        agentPush(sDelta[Z_I]);         // forward/back
        agentPitch(sDelta[RX_I]);       // pitch
        agentYaw(sDelta[RY_I]);         // turn
    }
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::moveFlycam(bool reset)
{
    if (!gFocusMgr.getAppHasFocus() || mDriverState != JDS_INITIALIZED
        || !gSavedSettings.getBOOL("JoystickEnabled") || !gSavedSettings.getBOOL("JoystickFlycamEnabled"))
    {
        return;
    }

    S32 axis[] =
    {
        gSavedSettings.getS32("JoystickAxis0"),
        gSavedSettings.getS32("JoystickAxis1"),
        gSavedSettings.getS32("JoystickAxis2"),
        gSavedSettings.getS32("JoystickAxis3"),
        gSavedSettings.getS32("JoystickAxis4"),
        gSavedSettings.getS32("JoystickAxis5"),
        gSavedSettings.getS32("JoystickAxis6")
    };

    bool in_build_mode = LLToolMgr::getInstance()->inBuildMode();
    if (reset || mResetFlag)
    {
        gAgentCamera.resetFlycamToCurrentView();

        for (U32 i = 0; i < 6; i++)
        {
            mJoystickFlycamLastDelta[i] = -getJoystickAxis(axis[i]);
            mJoystickFlycamDelta[i] = 0.f;
        }
        mJoystickFlycamLastDelta[6] = mJoystickFlycamDelta[6] = 0.f;
        mResetFlag = false;

        return;
    }

    F32 axis_scale[] =
    {
        gSavedSettings.getF32("FlycamAxisScale0"),
        gSavedSettings.getF32("FlycamAxisScale1"),
        gSavedSettings.getF32("FlycamAxisScale2"),
        gSavedSettings.getF32("FlycamAxisScale3"),
        gSavedSettings.getF32("FlycamAxisScale4"),
        gSavedSettings.getF32("FlycamAxisScale5"),
        gSavedSettings.getF32("FlycamAxisScale6")
    };

    F32 dead_zone[] =
    {
        gSavedSettings.getF32("FlycamAxisDeadZone0"),
        gSavedSettings.getF32("FlycamAxisDeadZone1"),
        gSavedSettings.getF32("FlycamAxisDeadZone2"),
        gSavedSettings.getF32("FlycamAxisDeadZone3"),
        gSavedSettings.getF32("FlycamAxisDeadZone4"),
        gSavedSettings.getF32("FlycamAxisDeadZone5"),
        gSavedSettings.getF32("FlycamAxisDeadZone6")
    };

    F32 time = gFrameIntervalSeconds.value();

    // avoid making ridiculously big movements if there's a big drop in fps
    if (time > .2f)
    {
        time = .2f;
    }

    F32 cur_delta[7];
    F32 feather = gSavedSettings.getF32("FlycamFeathering");
    bool absolute = gSavedSettings.getBOOL("Cursor3D");
    bool is_zero = true;

    for (U32 i = 0; i < 7; i++)
    {
        cur_delta[i] = -getJoystickAxis(axis[i]);


        F32 tmp = cur_delta[i];
        if (absolute)
        {
            cur_delta[i] = cur_delta[i] - mJoystickFlycamLastDelta[i];
        }
        mJoystickFlycamLastDelta[i] = tmp;

        if (cur_delta[i] > 0)
        {
            cur_delta[i] = llmax(cur_delta[i]-dead_zone[i], 0.f);
        }
        else
        {
            cur_delta[i] = llmin(cur_delta[i]+dead_zone[i], 0.f);
        }

        // We may want to scale camera movements up or down in build mode.
        // NOTE: this needs to remain after the deadzone calculation, otherwise
        // we have issues with flycam "jumping" when the build dialog is opened/closed  -Nyx
        if (in_build_mode)
        {
            if (i == X_I || i == Y_I || i == Z_I)
            {
                static LLCachedControl<F32> build_mode_scale(gSavedSettings,"FlycamBuildModeScale", 1.0);
                cur_delta[i] *= build_mode_scale;
            }
        }

        cur_delta[i] *= axis_scale[i];

        if (!absolute)
        {
            cur_delta[i] *= time;
        }

        mJoystickFlycamDelta[i] = mJoystickFlycamDelta[i] + (cur_delta[i]-mJoystickFlycamDelta[i])*time*feather;

        is_zero = is_zero && (cur_delta[i] == 0.f);

    }

    // Clear AFK state if moved beyond the deadzone
    if (!is_zero)
    {
        if (gAwayTimer.getElapsedTimeF32() > LLAgent::MIN_AFK_TIME)
    {
        gAgent.clearAFK();
    }
        else
        {
            gAwayTriggerTimer.reset();
        }
    }

    bool auto_level = gSavedSettings.getBOOL("AutoLeveling");
    F32 auto_level_fraction = llmin(feather*time, 1.f);
    bool zoom_direct = gSavedSettings.getBOOL("ZoomDirect");
    F32 direct_view_value = mJoystickFlycamLastDelta[6]*axis_scale[6]+dead_zone[6];

    gAgentCamera.applyNdofFlycamFrameDelta(mJoystickFlycamDelta, auto_level, auto_level_fraction, zoom_direct, direct_view_value);
}

// -----------------------------------------------------------------------------
bool LLViewerJoystick::toggleFlycam()
{
    // The flycam is shared state (LLAgentCamera) that keyboard and game controller
    // input drive too, so toggling it must not require a 3D mouse / joystick:
    // moveFlycam() already skips the joystick's own input when it's disabled.
    if (!gAgentCamera.isUsingFlycam())
    {
        gAgentCamera.changeCameraToDefault();
    }

    if (gAwayTimer.getElapsedTimeF32() > LLAgent::MIN_AFK_TIME)
    {
        gAgent.clearAFK();
    }
    else
    {
        gAwayTriggerTimer.reset();
    }

    gAgentCamera.toggleFlycam();
    if (gAgentCamera.isUsingFlycam())
    {
        moveFlycam(true);

    }
    else
    {
        // Exiting from the flycam mode: since we are going to keep the flycam POV for
        // the main camera until the avatar moves, we need to track this situation.
        setCameraNeedsUpdate(false);
        setNeedsReset(true);
    }
    return true;
}

void LLViewerJoystick::scanJoystick()
{
    if (mDriverState != JDS_INITIALIZED
            || !gSavedSettings.getBOOL("JoystickEnabled"))
    {
        return;
    }

#if LL_WINDOWS
    // On windows, the flycam is updated syncronously with a timer, so there is
    // no need to update the status of the joystick here.
    if (!getOverrideCamera())
#endif
    updateStatus();

    // App focus check Needs to happen AFTER updateStatus in case the joystick
    // is not centred when the app loses focus.
    if (!gFocusMgr.getAppHasFocus())
    {
        return;
    }

    static long toggle_flycam = 0;

    if (mBtn[0] == 1)
    {
        // toggleFlycam() itself is ungated (keyboard/menu use it too), so the
        // device's own flycam option is honoured here for its button.
        if (mBtn[0] != toggle_flycam && gSavedSettings.getBOOL("JoystickFlycamEnabled"))
        {
            toggle_flycam = toggleFlycam() ? 1 : 0;
        }
    }
    else
    {
        toggle_flycam = 0;
    }

    if (!getOverrideCamera() && !(LLToolMgr::getInstance()->inBuildMode() && gSavedSettings.getBOOL("JoystickBuildEnabled")))
    {
        moveAvatar();
    }
}

// -----------------------------------------------------------------------------
bool LLViewerJoystick::isDeviceUUIDSet()
{
#if LL_WINDOWS && !LL_MESA_HEADLESS
    // for ease of comparison and to dial less with platform specific variables, we store id as LLSD binary
    return mLastDeviceUUID.isBinary();
#elif LL_DARWIN
    return mLastDeviceUUID.isMap();
#else
    return false;
#endif
}

LLSD LLViewerJoystick::getDeviceUUID()
{
    return mLastDeviceUUID;
}

std::string LLViewerJoystick::getDeviceUUIDString()
{
#if LL_WINDOWS && !LL_MESA_HEADLESS
    // Might be simpler to just convert _GUID into string everywhere, store and compare as string
    if (mLastDeviceUUID.isBinary())
    {
        S32 size = sizeof(GUID);
        LLSD::Binary data = mLastDeviceUUID.asBinary();
        GUID guid;
        memcpy(&guid, &data[0], size);
        return string_from_guid(guid);
    }
    else
    {
        return std::string();
    }
#elif LL_DARWIN
    if (mLastDeviceUUID.isMap())
    {
        std::string manufacturer = mLastDeviceUUID["manufacturer"].asString();
        std::string product = mLastDeviceUUID["product"].asString();
        return manufacturer + ":" + product;
    }
    else
    {
        return std::string();
    }
#else
    return std::string();
#endif
}

void LLViewerJoystick::saveDeviceIdToSettings()
{
#if LL_WINDOWS && !LL_MESA_HEADLESS
    // can't save as binary directly,
    // someone editing the xml will corrupt it
    // so convert to string first
    std::string device_string = getDeviceUUIDString();
    gSavedSettings.setLLSD("JoystickDeviceUUID", LLSD(device_string));
#else
    LLSD device_id = getDeviceUUID();
    gSavedSettings.setLLSD("JoystickDeviceUUID", device_id);
#endif
}

void LLViewerJoystick::loadDeviceIdFromSettings()
{
    LLSD dev_id = gSavedSettings.getLLSD("JoystickDeviceUUID");
#if LL_WINDOWS && !LL_MESA_HEADLESS
    // We can't save binary data to gSavedSettings, somebody editing the file will corrupt it,
    // so _GUID data gets converted to string (we probably can convert it to LLUUID with memcpy)
    // and here we need to convert it back to binary from string
    std::string device_string;
    if (dev_id.isString())
    {
        device_string = dev_id.asString();
    }
    if (device_string.empty())
    {
        mLastDeviceUUID = LLSD();
    }
    else
    {
        LL_DEBUGS("Joystick") << "Looking for device by id: " << device_string << LL_ENDL;
        GUID guid;
        guid_from_string(guid, device_string);
        S32 size = sizeof(GUID);
        LLSD::Binary data; //just an std::vector
        data.resize(size);
        memcpy(&data[0], &guid /*POD _GUID*/, size);
        // We store this data in LLSD since it can handle both GUID2 and long
        mLastDeviceUUID = LLSD(data);
    }
#elif LL_DARWIN
    if (!dev_id.isMap())
    {
        mLastDeviceUUID = LLSD();
    }
    else
    {
        std::string manufacturer = dev_id["manufacturer"].asString();
        std::string product = dev_id["product"].asString();
        LL_DEBUGS("Joystick") << "Looking for device by manufacturer: " << manufacturer << " and product: " << product <<  LL_ENDL;
        // We store this data in LLSD since it can handle both GUID2 and long
        mLastDeviceUUID = dev_id;
    }
#else
    mLastDeviceUUID = LLSD();
    //mLastDeviceUUID = gSavedSettings.getLLSD("JoystickDeviceUUID");
#endif
}

// -----------------------------------------------------------------------------
std::string LLViewerJoystick::getDescription()
{
    std::string res;
#if LIB_NDOF
    if (mDriverState == JDS_INITIALIZED && mNdofDev)
    {
        res = ndof_name(mNdofDev->product);
    }
#endif
    return res;
}

// static
bool LLViewerJoystick::has3DConnexionDevice()
{
    bool found = false;
#if LL_DARWIN
    if (gViewerWindow && gViewerWindow->getWindow())
    {
        auto check = [&](std::string&, LLSD& data, void*) -> bool
        {
            found = is3DConnexionDeviceData(data);
            return found; // stop at the first one
        };
        gViewerWindow->getWindow()->getInputDevices(0, check, nullptr, nullptr);
    }
#endif
    return found;
}

// -----------------------------------------------------------------------------
bool LLViewerJoystick::is3DConnexionDeviceData(const LLSD& data)
{
    if (!data.isMap())
    {
        return false;
    }
    U16 vendor_id = (U16)data["vendor_id"].asInteger();
    U16 product_id = (U16)data["product_id"].asInteger();
    // Absent (0) in device ids saved by an older viewer
    U16 usage_page = (U16)data["usage_page"].asInteger();
    U16 usage = (U16)data["usage"].asInteger();
    if (get3DConnexionDeviceName(vendor_id, product_id, data["product"].asString(), usage_page, usage))
    {
        return true;
    }
    return is_joystick_hid_usage(usage_page, usage)
        && data["manufacturer"].asString().starts_with("3Dconnexion");
}

// static
std::optional<std::string> LLViewerJoystick::get3DConnexionDeviceName(U16 vendor_id, U16 product_id, const std::string& device_name,
                                                                      U16 usage_page, U16 usage)
{
    if (!is_joystick_hid_usage(usage_page, usage))
    {
        // e.g. the mouse or keyboard interface of a Universal Receiver, which
        // shares the receiver's id and names with the paired SpaceMouse
        return std::nullopt;
    }
    if (is_3dconnexion_name(device_name))
    {
        return device_name;
    }
    if (is_3dconnexion_usb_id(vendor_id, product_id))
    {
        // Recognized by USB ids only: the OS gave it a generic name
        // (e.g. "6 axis 2 button device" for the SpaceMouse Wireless BT on Windows)
        return llformat("3Dconnexion device %04X:%04X", vendor_id, product_id);
    }
    return std::nullopt;
}

#if LL_WINDOWS && !LL_MESA_HEADLESS
// static
std::optional<std::string> LLViewerJoystick::get3DConnexionDeviceName(const DIDEVICEINSTANCEW* device_instance)
{
    if (!device_instance)
    {
        return std::nullopt;
    }
    std::string product_name = ll_convert<std::string>(std::wstring(device_instance->tszProductName));
    // For HID devices DirectInput encodes the USB ids in guidProduct as MAKELONG(VID, PID)
    U16 vendor_id = LOWORD(device_instance->guidProduct.Data1);
    U16 product_id = HIWORD(device_instance->guidProduct.Data1);
    // HID primary usage, to skip e.g. the mouse interface of a Universal Receiver
    U16 usage_page = 0;
    U16 usage = 0;
    if (device_instance->dwDevType & DIDEVTYPE_HID)
    {
        usage_page = device_instance->wUsagePage;
        usage = device_instance->wUsage;
    }
    return get3DConnexionDeviceName(vendor_id, product_id, product_name, usage_page, usage);
}
#endif

LLSD LLViewerJoystick::getSessionStatsAsLLSD() const
{
    std::string current_device;
#if LIB_NDOF
    if (mNdofDev != nullptr && mDriverState == JDS_INITIALIZED)
    {
        current_device = ndof_name(mNdofDev->product);
    }
#endif

    LLSD result;
    // JoystickEnabled stays on across a macOS hot-unplug (so a replug restores
    // it), so also require a device to report the joystick as enabled.
    result["enabled"] = gSavedSettings.getBOOL("JoystickEnabled") && mDriverState == JDS_INITIALIZED;
    LLSD& devices = result["devices"] = LLSD::emptyArray();
    for (const auto& [name, used] : mSessionDevices)
    {
        LLSD entry;
        entry["name"] = name;
        entry["used"] = used;
        entry["connected"] = (name == current_device);
        devices.append(entry);
    }
    return result;
}

bool LLViewerJoystick::isLikeSpaceNavigator() const
{
#if LIB_NDOF
    // Only 3Dconnexion devices are ever accepted (see acceptInitializedDevice()
    // and handleHotplugAdded()), so any initialized device is one.  Don't check
    // mNdofDev->product again: the product name may be generic.
    return (mNdofDev != NULL && isJoystickInitialized());
#else
    return false;
#endif
}

// -----------------------------------------------------------------------------
void LLViewerJoystick::setSNDefaults()
{
#if LL_DARWIN || LL_LINUX
    const float platformScale = 20.f;
    const float platformScaleAvXZ = 1.f;
    // The SpaceNavigator doesn't act as a 3D cursor on macOS / Linux.
    const bool is_3d_cursor = false;
#else
    const float platformScale = 1.f;
    const float platformScaleAvXZ = 2.f;
    const bool is_3d_cursor = true;
#endif

    //gViewerWindow->alertXml("CacheWillClear");
    LL_INFOS("Joystick") << "restoring SpaceNavigator defaults..." << LL_ENDL;

    gSavedSettings.setS32("JoystickAxis0", 1); // z (at)
    gSavedSettings.setS32("JoystickAxis1", 0); // x (slide)
    gSavedSettings.setS32("JoystickAxis2", 2); // y (up)
    gSavedSettings.setS32("JoystickAxis3", 4); // pitch
    gSavedSettings.setS32("JoystickAxis4", 3); // roll
    gSavedSettings.setS32("JoystickAxis5", 5); // yaw
    gSavedSettings.setS32("JoystickAxis6", -1);

    gSavedSettings.setBOOL("Cursor3D", is_3d_cursor);
    gSavedSettings.setBOOL("AutoLeveling", true);
    gSavedSettings.setBOOL("ZoomDirect", false);

    gSavedSettings.setF32("AvatarAxisScale0", 1.f * platformScaleAvXZ);
    gSavedSettings.setF32("AvatarAxisScale1", 1.f * platformScaleAvXZ);
    gSavedSettings.setF32("AvatarAxisScale2", 1.f);
    gSavedSettings.setF32("AvatarAxisScale4", .1f * platformScale);
    gSavedSettings.setF32("AvatarAxisScale5", .1f * platformScale);
    gSavedSettings.setF32("AvatarAxisScale3", 0.f * platformScale);
    gSavedSettings.setF32("BuildAxisScale1", .3f * platformScale);
    gSavedSettings.setF32("BuildAxisScale2", .3f * platformScale);
    gSavedSettings.setF32("BuildAxisScale0", .3f * platformScale);
    gSavedSettings.setF32("BuildAxisScale4", .3f * platformScale);
    gSavedSettings.setF32("BuildAxisScale5", .3f * platformScale);
    gSavedSettings.setF32("BuildAxisScale3", .3f * platformScale);
    gSavedSettings.setF32("FlycamAxisScale1", 2.f * platformScale);
    gSavedSettings.setF32("FlycamAxisScale2", 2.f * platformScale);
    gSavedSettings.setF32("FlycamAxisScale0", 2.1f * platformScale);
    gSavedSettings.setF32("FlycamAxisScale4", .1f * platformScale);
    gSavedSettings.setF32("FlycamAxisScale5", .15f * platformScale);
    gSavedSettings.setF32("FlycamAxisScale3", 0.f * platformScale);
    gSavedSettings.setF32("FlycamAxisScale6", 0.f * platformScale);

    gSavedSettings.setF32("AvatarAxisDeadZone0", .1f);
    gSavedSettings.setF32("AvatarAxisDeadZone1", .1f);
    gSavedSettings.setF32("AvatarAxisDeadZone2", .1f);
    gSavedSettings.setF32("AvatarAxisDeadZone3", 1.f);
    gSavedSettings.setF32("AvatarAxisDeadZone4", .02f);
    gSavedSettings.setF32("AvatarAxisDeadZone5", .01f);
    gSavedSettings.setF32("BuildAxisDeadZone0", .01f);
    gSavedSettings.setF32("BuildAxisDeadZone1", .01f);
    gSavedSettings.setF32("BuildAxisDeadZone2", .01f);
    gSavedSettings.setF32("BuildAxisDeadZone3", .01f);
    gSavedSettings.setF32("BuildAxisDeadZone4", .01f);
    gSavedSettings.setF32("BuildAxisDeadZone5", .01f);
    gSavedSettings.setF32("FlycamAxisDeadZone0", .01f);
    gSavedSettings.setF32("FlycamAxisDeadZone1", .01f);
    gSavedSettings.setF32("FlycamAxisDeadZone2", .01f);
    gSavedSettings.setF32("FlycamAxisDeadZone3", .01f);
    gSavedSettings.setF32("FlycamAxisDeadZone4", .01f);
    gSavedSettings.setF32("FlycamAxisDeadZone5", .01f);
    gSavedSettings.setF32("FlycamAxisDeadZone6", 1.f);

    gSavedSettings.setF32("AvatarFeathering", 6.f);
    gSavedSettings.setF32("BuildFeathering", 12.f);
    gSavedSettings.setF32("FlycamFeathering", 5.f);
}
