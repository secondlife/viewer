/**
 * @file llgamecontrol.h
 * @brief GameController detection and management
 *
 * $LicenseInfo:firstyear=2023&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2023, Linden Research, Inc.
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

#include "llgamecontrol.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "SDL3/SDL.h"
#include "SDL3/SDL_gamepad.h"
#include "SDL3/SDL_joystick.h"

#include "indra_constants.h"
#include "llfile.h"
#include "llformat.h"
#include "llgamecontroltranslator.h"
#include "llsd.h"
#include "llsdl.h"
#include "lltimer.h"

namespace std
{
    string to_string(const SDL_GUID& guid)
    {
        char buffer[33] = { 0 };
        // Third arg is the output buffer size, not the GUID size: a full GUID is 32 hex
        // chars + NUL = 33. Passing sizeof(guid) (16) truncated every GUID to 15 chars.
        SDL_GUIDToString(guid, buffer, sizeof(buffer));
        return buffer;
    }

    string to_string(SDL_JoystickType type)
    {
        switch (type)
        {
        case SDL_JOYSTICK_TYPE_GAMEPAD:
            return "GAMECONTROLLER";
        case SDL_JOYSTICK_TYPE_WHEEL:
            return "WHEEL";
        case SDL_JOYSTICK_TYPE_ARCADE_STICK:
            return "ARCADE_STICK";
        case SDL_JOYSTICK_TYPE_FLIGHT_STICK:
            return "FLIGHT_STICK";
        case SDL_JOYSTICK_TYPE_DANCE_PAD:
            return "DANCE_PAD";
        case SDL_JOYSTICK_TYPE_GUITAR:
            return "GUITAR";
        case SDL_JOYSTICK_TYPE_DRUM_KIT:
            return "DRUM_KIT";
        case SDL_JOYSTICK_TYPE_ARCADE_PAD:
            return "ARCADE_PAD";
        case SDL_JOYSTICK_TYPE_THROTTLE:
            return "THROTTLE";
        default:;
        }
        return "UNKNOWN";
    }

    string to_string(SDL_GamepadType type)
    {
        switch (type)
        {
        case SDL_GAMEPAD_TYPE_STANDARD:
            return "STANDARD";
        case SDL_GAMEPAD_TYPE_XBOX360:
            return "XBOX360";
        case SDL_GAMEPAD_TYPE_XBOXONE:
            return "XBOXONE";
        case SDL_GAMEPAD_TYPE_PS3:
            return "PS3";
        case SDL_GAMEPAD_TYPE_PS4:
            return "PS4";
        case SDL_GAMEPAD_TYPE_PS5:
            return "PS5";
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
            return "NINTENDO_SWITCH_PRO";
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
            return "NINTENDO_SWITCH_JOYCON_LEFT";
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
            return "NINTENDO_SWITCH_JOYCON_RIGHT";
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
            return "NINTENDO_SWITCH_JOYCON_PAIR";
        default:;
        }
        return "UNKNOWN";
    }

    string to_string(SDL_GamepadButton button)
    {
        return SDL_GetGamepadStringForButton(button);
    }

    string to_string(SDL_GamepadAxis axis)
    {
        return SDL_GetGamepadStringForAxis(axis);
    }

    string to_string(SDL_GamepadButtonLabel label)
    {
        switch (label)
        {
        case SDL_GAMEPAD_BUTTON_LABEL_A:
            return "a";
        case SDL_GAMEPAD_BUTTON_LABEL_B:
            return "b";
        case SDL_GAMEPAD_BUTTON_LABEL_X:
            return "x";
        case SDL_GAMEPAD_BUTTON_LABEL_Y:
            return "y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
            return "cross";
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
            return "circle";
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
            return "square";
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
            return "triangle";
        default:
            return "UNKOWN";
        }
    }
}

// Util for dumping SDL_JoystickGUID info
std::ostream& operator<<(std::ostream& out, SDL_GUID& guid)
{
    return out << std::to_string(guid);
}

// Util for dumping SDL_JoystickType type name
std::ostream& operator<<(std::ostream& out, SDL_JoystickType type)
{
    return out << std::to_string(type);
}

// Util for dumping SDL_GameControllerType type name
std::ostream& operator<<(std::ostream& out, SDL_GamepadType type)
{
    return out << std::to_string(type);
}

namespace std
{
    string to_string(SDL_Joystick* joystick)
    {
        if (!joystick)
        {
            return "nullptr";
        }

        std::stringstream ss;

        ss << "{id:" << SDL_GetJoystickID(joystick);
        SDL_GUID guid = SDL_GetJoystickGUID(joystick);
        ss << ",guid:'" << guid << "'";
        ss << ",type:'" << SDL_GetJoystickType(joystick) << "'";
        ss << ",name:'" << ll_safe_string(SDL_GetJoystickName(joystick)) << "'";
        ss << ",vendor:" << SDL_GetJoystickVendor(joystick);
        ss << ",product:" << SDL_GetJoystickProduct(joystick);
        if (U16 version = SDL_GetJoystickProductVersion(joystick))
        {
            ss << ",version:" << version;
        }
        if (const char* serial = SDL_GetJoystickSerial(joystick))
        {
            ss << ",serial:'" << serial << "'";
        }
        ss << ",num_axes:" << SDL_GetNumJoystickAxes(joystick);
        ss << ",num_balls:" << SDL_GetNumJoystickBalls(joystick);
        ss << ",num_hats:" << SDL_GetNumJoystickHats(joystick);
        ss << ",num_buttons:" << SDL_GetNumJoystickButtons(joystick);
        ss << "}";

        return ss.str();
    }

    string to_string(SDL_Gamepad* controller)
    {
        if (!controller)
        {
            return "nullptr";
        }

        stringstream ss;

        ss << "{type:'" << SDL_GetGamepadType(controller) << "'";
        ss << ",name:'" << ll_safe_string(SDL_GetGamepadName(controller)) << "'";
        ss << ",vendor:" << SDL_GetGamepadVendor(controller);
        ss << ",product:" << SDL_GetGamepadProduct(controller);
        if (U16 version = SDL_GetGamepadProductVersion(controller))
        {
            ss << ",version:" << version;
        }
        if (const char* serial = SDL_GetGamepadSerial(controller))
        {
            ss << ",serial:'" << serial << "'";
        }
        ss << "}";

        return ss.str();
    }
}

// Util for dumping SDL_Joystick info
std::ostream& operator<<(std::ostream& out, SDL_Joystick* joystick)
{
    return out << std::to_string(joystick);
}

// Util for dumping SDL_GameController info
std::ostream& operator<<(std::ostream& out, SDL_Gamepad* controller)
{
    return out << std::to_string(controller);
}

std::string LLGameControl::InputChannel::getLocalName() const
{
    // HACK: we hard-code English channel names, but
    // they should be loaded from localized XML config files.

    if (isAxis() && mIndex < NUM_AXES)
    {
        return "AXIS_" + std::to_string((U32)mIndex);
    }

    if (isButton() && mIndex < NUM_BUTTONS)
    {
        return "BUTTON_" + std::to_string((U32)mIndex);
    }

    return "NONE";
}

std::string LLGameControl::InputChannel::getSignedLocalName() const
{
    std::string name = getLocalName();
    if (isAxis() && mIndex < NUM_AXES)
    {
        name.append(mSign < 0 ? "-" : mSign > 0 ? "+" : "");
    }
    return name;
}

std::string LLGameControl::InputChannel::getRemoteName() const
{
    // HACK: we hard-code English channel names, but
    // they should be loaded from localized XML config files.
    std::string name = " ";
    // AXIS_LEFTX, BUTTON_SOUTH, etc
    if (isAxis())
    {
        switch (mIndex)
        {
            case 0:
                name = "AXIS_LEFTX";
                break;
            case 1:
                name = "AXIS_LEFTY";
                break;
            case 2:
                name = "AXIS_RIGHTX";
                break;
            case 3:
                name = "AXIS_RIGHTY";
                break;
            case 4:
                name = "AXIS_LEFT_TRIGGER";
                break;
            case 5:
                name = "AXIS_RIGHT_TRIGGER";
                break;
            default:
                break;
        }
    }
    else if (isButton())
    {
        switch(mIndex)
        {
            case 0:
                name = "BUTTON_SOUTH";
                break;
            case 1:
                name = "BUTTON_EAST";
                break;
            case 2:
                name = "BUTTON_WEST";
                break;
            case 3:
                name = "BUTTON_NORTH";
                break;
            case 4:
                name = "BUTTON_SELECT";
                break;
            case 5:
                name = "BUTTON_HOME";
                break;
            case 6:
                name = "BUTTON_START";
                break;
            case 7:
                name = "BUTTON_LEFT_STICK";
                break;
            case 8:
                name = "BUTTON_RIGHT_STICK";
                break;
            case 9:
                name = "BUTTON_LEFT_SHOULDER";
                break;
            case 10:
                name = "BUTTON_RIGHT_SHOULDER";
                break;
            case 11:
                name = "BUTTON_DPAD_UP";
                break;
            case 12:
                name = "BUTTON_DPAD_DOWN";
                break;
            case 13:
                name = "BUTTON_DPAD_LEFT";
                break;
            case 14:
                name = "BUTTON_DPAD_RIGHT";
                break;
            case 15:
                name = "BUTTON_MISC1";
                break;
            case 16:
                name = "BUTTON_PADDLE1";
                break;
            case 17:
                name = "BUTTON_PADDLE2";
                break;
            case 18:
                name = "BUTTON_PADDLE3";
                break;
            case 19:
                name = "BUTTON_PADDLE4";
                break;
            case 20:
                name = "BUTTON_TOUCHPAD";
                break;
            default:
                break;
        }
    }
    return name;
}


// How a physical/canonical axis feeds the analog action it is bound to.  A normal
// bidirectional stick axis drives both directions (HALF_FULL).  A single trigger,
// used as one side of the "Triggers left/right" pair, is positive-only and drives
// just one direction of the action: the left trigger the negative side, the right
// trigger the positive side.
enum AxisHalf : S8
{
    HALF_NEGATIVE = -1,
    HALF_FULL     = 0,
    HALF_POSITIVE = 1,
};

struct AxisActionBinding
{
    std::string label;          // bound UI action label, empty when unbound
    S8          half { HALF_FULL };
    bool        invert { false }; // per-mode, per-action Invert flag (see getAxisInvert)
};

// internal class for managing list of controllers and per-controller state
class LLGameControllerManager
{
public:
    using ActionToChannelMap = std::map< std::string, LLGameControl::InputChannel >;
    LLGameControllerManager();

    void resetDeviceOptionsToDefaults();
    void applyRememberedDeviceOptions();
    void rememberDeviceOptions() const;
    void setDeviceOptions(const std::string& guid, const LLGameControl::Options& options);

    void addController(SDL_JoystickID id, const std::string& guid, const std::string& name);
    void removeController(SDL_JoystickID id);

    // Remembers a controller connected at any point this session, for the viewer stats.
    void recordSessionDevice(const std::string& guid, const std::string& name,
        const std::string& type, U16 vendor, U16 product);
    LLSD getSessionDevicesAsLLSD() const;

    const LLGameControl::Device* getLastActiveDevice() const;

    void onAxis(SDL_JoystickID id, U8 axis, S16 value);
    void onButton(SDL_JoystickID id, U8 button, bool pressed);

    // Re-derives a device's live (post-fix) axis state from its last-known raw
    // values using its *current* Options, instead of waiting for the next
    // hardware axis event.
    void recomputeDeviceAxesFromRaw(LLGameControl::Device& device);

    void clearAllStates();

    void accumulateInternalState();
    void computeFinalState();
    void accumulateFinalState();
    void computeSemanticState(LLGameControl::ServerState& state);

    LLGameControl::ActionNameType getActionNameType(const std::string& action) const;

    LLGameControl::AgentActions computeAgentActions();
    void getFlycamInputs(std::vector<F32>& inputs_out, U32& misc_actions_out, U32& modifiers_out);
    void setExternalInput(U32 action_flags, U32 buttons, bool is_running);
    void setMouseCursorPosition(S32 pixel_x, S32 pixel_y, S32 rect_width, S32 rect_height);
    void setMouseCursorButtons(bool left_down, bool right_down);

    // Rebuild mAxisActionBindings/mButtonActionLabels from the global ModeMappings
    // for the currently-active AgentControlMode.  Cheap; called on settings change
    // and on mode change.  Safe to call every frame (early-outs when up to date).
    void rebuildActionLookup(bool force = false);

    void clear();

private:
    // Invert one mode's ModeMappings[Axes|Buttons] (action label -> input name)
    // into canonical input index -> action binding/label, merging into
    // mAxisActionBindings/mButtonActionLabels ("last write wins" on collision).
    // Shared by rebuildActionLookup()'s plain per-mode lookup and its FlyCam/Cursor
    // merge (see there). 'mode' is used only for per-mode action validation/Invert
    // lookup -- it need not equal g_agentControlMode.
    void applyAxisMappings(LLGameControl::AgentControlMode mode, const LLSD& axes);
    void applyButtonMappings(const LLSD& buttons);


    std::list<LLGameControl::Device> mDevices; // all connected devices
    using device_it = std::list<LLGameControl::Device>::iterator;
    device_it findDevice(SDL_JoystickID id)
    {
        return std::find_if(mDevices.begin(), mDevices.end(),
            [id](LLGameControl::Device& device)
            {
                return device.getJoystickID() == id;
            });
    }

    // Keyboard-only contribution (from AGENT_CONTROL_* bits, via setExternalInput()),
    // already reduced to the same wire format as g_finalState.  Kept separate from
    // the controller-only g_controllerState and combined into g_finalState only in
    // accumulateFinalState(), so keyboard input never flows through the
    // controller's own axis/button pipeline and vice-versa.
    LLGameControl::ServerState mExternalServerState;
    LLGameControlTranslator mActionTranslator;
    std::map<std::string, LLGameControl::ActionNameType> mActions;

    // Raw copies of setExternalInput()'s arguments, kept for computeSemanticState()'s
    // keyboard fold-in: it maps 'mExternalActionFlags' (AGENT_CONTROL_* bits) directly
    // onto the avatar semantic axes, which needs the flags themselves rather than
    // mExternalServerState's already-reduced (and mapping-order-agnostic) axes/buttons.
    U32 mExternalActionFlags { 0 };
    bool mExternalIsRunning { false };

    // Fed in via setMouseCursorPosition(); consumed by computeSemanticState() to fill
    // CONTROL_MODE_CURSOR's CURSOR_PX/PY/NX/NY slots. See setMouseCursorPosition()'s
    // header comment for the coordinate convention.
    S32 mMouseCursorPixelX { 0 };
    S32 mMouseCursorPixelY { 0 };
    S32 mMouseCursorRectWidth { 0 };
    S32 mMouseCursorRectHeight { 0 };

    // Fed in via setMouseCursorButtons(); consumed by computeSemanticState() to set
    // CONTROL_MODE_CURSOR's "Mouse click left"/"Mouse click right" ModeButtons bits
    // from the real mouse buttons.
    bool mMouseCursorButtonLeft { false };
    bool mMouseCursorButtonRight { false };

    // Runtime action lookup for the active AgentControlMode, rebuilt from the
    // global ModeMappings whenever settings or the active mode change.  Each entry
    // holds the UI action label (e.g. "Fly up/down") bound to that canonical
    // input, or "" if unbound.  mAxisActionBindings is indexed by canonical axis
    // (KeyboardAxis, NUM_AXES) and also records which half of the action a trigger
    // half-axis feeds; mButtonActionLabels by Button (NUM_BUTTONS).
    std::vector<AxisActionBinding> mAxisActionBindings;
    std::vector<std::string> mButtonActionLabels;
    LLGameControl::AgentControlMode mLookupMode { LLGameControl::CONTROL_MODE_NONE };

    // Whether the lookup currently in mAxisActionBindings/mButtonActionLabels is the
    // FlyCam/Cursor merge (see rebuildActionLookup()) rather than mLookupMode's plain
    // mapping; part of the "is this still current" check alongside mLookupMode.
    bool mLookupCursorOverFlycam { false };

    U32 mLastActiveFlags { 0 };
    U32 mLastFlycamActionFlags { 0 };
    SDL_JoystickID mlastActiveControllerID { 0 };

    // Every controller connected at some point this session, keyed by GUID.
    // Unlike mDevices, entries persist after the device is disconnected.
    struct SessionDevice
    {
        std::string mName;
        std::string mType;
        U16 mVendor { 0 };
        U16 mProduct { 0 };
        bool mUsed { false }; // produced a button press or out-of-dead-zone axis value
    };
    std::map<std::string, SessionDevice> mSessionDevices;
    void markSessionDeviceUsed(const std::string& guid);

    // Persistent "is running" state, folded into AgentActions::mIsRunning by
    // computeAgentActions(): follows how hard the movement axes are pushed, with
    // hysteresis so it doesn't flicker at the boundary.
    bool mIsAnalogRunning { false };

    friend class LLGameControl;
};

// local globals
namespace
{
    LLGameControl* g_gameControl = nullptr;
    LLGameControllerManager g_manager;

    // The GameControlData message is sent via UDP which is lossy, and every message
    // packs the complete current state (all canonical axes/buttons and all of the
    // active mode's semantic axes/buttons), not just what changed.  So we resend
    // the last final state a few times and then continue to send it with a geometrically
    // expanding period.
    //
    // To ensure the data eventually arives we resend the last final state forever
    // but with an expanding resend period.
    constexpr U64 USEC_PER_MSEC = 1000;
    constexpr U64 FIRST_RESEND_PERIOD = 100 * USEC_PER_MSEC; // 100 msec, in usec
    constexpr U64 RESEND_EXPANSION_RATE = 4;

    constexpr F32 DEFAULT_SERVER_FRAME_RATE = 45.f; // Hz
    constexpr F32 MIN_SERVER_FRAME_RATE = 1.f; // Hz: clamp against div-by-near-zero on a stalled/lagged sim
    constexpr U64 MIN_RESEND_PERIOD = (U64)(USEC_PER_SEC / DEFAULT_SERVER_FRAME_RATE);
    F32 g_serverFrameRate = DEFAULT_SERVER_FRAME_RATE;

    U64 getMinSendPeriod()
    {
        // We don't want to flood the server faster than it can handle GameControlData events
        // so we track its reported frame rate and adjust accordingly.
        U64 period = (U64)((F32)(USEC_PER_SEC) / g_serverFrameRate);
        return llmax(period, MIN_RESEND_PERIOD);
    }

    LLGameControl::State g_innerState; // state from all game controllers
    LLGameControl::State g_mappedState; // state after user mapping is applied
    LLGameControl::State g_flycamMappedState; // state for flycam after user mapping is applied
    LLGameControl::ServerState g_controllerState; // controller-only, pre-keyboard-accumulation
    LLGameControl::ServerState g_finalState; // g_controllerState + mExternalServerState (see accumulateFinalState)

    LLTimer g_buttonLevelTimer[LLGameControl::Button::NUM_BUTTONS];
    LLTimer g_axisHeldTimer[LLGameControl::MovementDirection::NUM_MOVE_DIRS];
    S32 g_buttonLevelFrames[LLGameControl::Button::NUM_BUTTONS];
    S32 g_axisHeldFrames[LLGameControl::MovementDirection::NUM_MOVE_DIRS];

    // g_nextSend is an absolute expiry timestamp (usec, same clock as totalTime()):
    // once it's in the past ('g_nextSend < now') the next GameControlData is due.
    // Keeping the deadline itself (rather than a last-sent time + period to add at
    // check time) means the check is a single comparison; see updateResendPeriod()
    // and scheduleImmediateResend() for the only two places it's computed.
    U64 g_nextSend = 0;
    U64 g_nextResendPeriod = 0;
    U8 g_packetNum = 0; // GameControlData's AgentData.Packet sequence number; wraps at 255

    // Call whenever outgoing state changes: restarts the resend backoff and pulls
    // the send deadline up so the change goes out as soon as the min-send-period
    // floor allows. Uses std::min (never pushes the deadline later) so that calling
    // this every frame during continuous input (e.g. an analog stick held off-center)
    // does not repeatedly reset an already-pending near-term deadline out to
    // "now + floor" forever -- once the deadline is closer than a full floor period,
    // the candidate computed from the (advancing) 'now' is always later than it,
    // and std::min leaves the pending deadline alone.
    void scheduleImmediateResend()
    {
        g_nextResendPeriod = 0;
        g_nextSend = std::min(g_nextSend, (U64)totalTime() + getMinSendPeriod());
    }

    bool g_sendToServer = true;
    LLGameControl::AgentControlMode g_agentControlMode = LLGameControl::CONTROL_MODE_AVATAR;

    // Set alongside g_agentControlMode by LLAgent::updateGameControlMode(); see
    // LLGameControl::setFlycamEngaged()'s header comment.
    bool g_flycamEngaged = false;

    // g_gameControlSettings is the nested GameControl structure stored under the
    // single "GameControl" setting key: global per-mode action mappings plus
    // per-device hardware config.  See buildDefaultGameControlSettings() below.
    LLSD g_gameControlSettings;

    // g_deviceOptions is a map of [guid,deviceOptions] pairs for known devices
    // its values are expected to agree with connected device
    std::map<std::string, std::string> g_deviceOptions;

    LLGameControl::LoadSettingsFn s_loadSettings;
    LLGameControl::SaveSettingsFn s_saveSettings;
    std::function<void()> s_updateUI;

    std::string SETTING_GAMECONTROL("GameControl");

    // Keys used within the nested GameControl LLSD structure
    // (see buildDefaultGameControlSettings()).
    const std::string GC_COMMENT("Comment");
    const std::string GC_SENDTOSERVER("SendDataToServer");
    const std::string GC_DEVICES("Devices");
    const std::string GC_DEFAULT_DEVICE("Default");
    const std::string GC_CONFIG("Config");
    const std::string GC_MODEMAPPINGS("ModeMappings");
    const std::string GC_AXES("Axes");
    const std::string GC_BUTTONS("Buttons");
    // Per-mode axis-action -> Invert(bool) map, sibling of GC_AXES.  Buttons have no
    // polarity so there is no button counterpart.
    const std::string GC_AXES_INVERT("AxesInvert");
    // Per-mode flag gating whether game-control input is converted to that mode's
    // actions.  When false the mode's mappings are locked and no actions fire.
    const std::string GC_ENABLED("Enabled");
    // FlyCam-only flag gating whether Roll input rotates the flycam about its
    // forward axis (see LLFlycam::mAllowRoll). Absent/false means Roll is ignored.
    const std::string GC_ALLOW_ROLL("AllowRoll");
    // FlyCam/Mouselook speed multiplier (see LLGameControl::getSpeedFactor()).
    // Absent means the default (1.0, i.e. unscaled) is used.
    const std::string GC_SPEED_FACTOR("SpeedFactor");
    // Valid range for the speed multiplier; the preferences slider enforces it, but a
    // corrupt or hand-edited setting must be clamped before it reaches a consumer.
    constexpr F32 SPEED_FACTOR_MIN = 0.5f;
    constexpr F32 SPEED_FACTOR_MAX = 2.0f;
    // Clamp a speed multiplier into the valid range, treating a non-finite value as
    // the 1.0 default. std::clamp alone is not enough: every comparison with NaN is
    // false, so std::clamp(NaN, lo, hi) returns NaN unchanged, and a corrupt/hand-
    // edited setting (or any Inf) would otherwise flow live into the FlyCam/agent
    // speed consumers. Check finiteness first, then clamp.
    F32 sanitizeFactor(F32 value, F32 min_value, F32 max_value)
    {
        if (!std::isfinite(value))
        {
            return 1.0f;
        }
        return std::clamp(value, min_value, max_value);
    }
    F32 sanitizeSpeedFactor(F32 value)
    {
        return sanitizeFactor(value, SPEED_FACTOR_MIN, SPEED_FACTOR_MAX);
    }
    // FlyCam-only extra multiplier for Pan/Tilt/Roll (see getFlycamTurnSpeedFactor()).
    const std::string GC_TURN_SPEED_FACTOR("TurnSpeedFactor");
    constexpr F32 TURN_SPEED_FACTOR_MIN = 0.5f;
    constexpr F32 TURN_SPEED_FACTOR_MAX = 4.0f;
    F32 sanitizeTurnSpeedFactor(F32 value)
    {
        return sanitizeFactor(value, TURN_SPEED_FACTOR_MIN, TURN_SPEED_FACTOR_MAX);
    }
    // FlyCam-only flag gating whether a centered crosshair is drawn over the
    // 3D view while flycam is engaged (see LLViewerWindow::draw()).
    // Absent/false means no crosshair is drawn.
    const std::string GC_SHOW_CROSSHAIR("ShowCrosshair");
    // FlyCam-only flag gating whether the mouse cursor is hidden while flycam is
    // engaged, reappearing only while the mouse itself is moving (see
    // LLAgent::updateFlycamCursorVisibility()).  Absent means true (hidden).
    const std::string GC_HIDE_CURSOR("HideCursor");
    const std::string GC_MODE_AVATAR("Avatar");
    const std::string GC_MODE_MOUSELOOK("Mouselook");
    const std::string GC_MODE_FLYCAM("FlyCam");
    const std::string GC_MODE_CAPTIVE("Captive");
    const std::string GC_MODE_CURSOR("Cursor");

    // Symbolic input name for the combined trigger pair, used both as an axis-action
    // The two triggers form a single bidirectional axis: left trigger drives the
    // negative direction, right trigger the positive.
    const std::string INPUT_AXIS_TRIGGERS("AXIS_TRIGGERS");

#ifdef TEMPORARILY_DISABLED
    std::string ENUM_AGENTCONTROLMODE_FLYCAM("flycam");
    std::string ENUM_AGENTCONTROLMODE_NONE("none");

    LLGameControl::AgentControlMode convertStringToAgentControlMode(const std::string& mode)
    {
        if (mode == ENUM_AGENTCONTROLMODE_NONE)
            return LLGameControl::CONTROL_MODE_NONE;
        if (mode == ENUM_AGENTCONTROLMODE_FLYCAM)
            return LLGameControl::CONTROL_MODE_FLYCAM;
        // All values except NONE and FLYCAM are treated as default (AVATAR)
        return LLGameControl::CONTROL_MODE_AVATAR;
    }

    const std::string& convertAgentControlModeToString(LLGameControl::AgentControlMode mode)
    {
        if (mode == LLGameControl::CONTROL_MODE_NONE)
            return ENUM_AGENTCONTROLMODE_NONE;
        if (mode == LLGameControl::CONTROL_MODE_FLYCAM)
            return ENUM_AGENTCONTROLMODE_FLYCAM;
        // All values except NONE and FLYCAM are treated as default (AVATAR)
        return LLStringUtil::null;
    }
#endif // TEMPORARILY_DISABLED

    const std::string& getDeviceOptionsString(const std::string& guid)
    {
        const auto& it = g_deviceOptions.find(guid);
        return it == g_deviceOptions.end() ? LLStringUtil::null : it->second;
    }

    // Map an AgentControlMode to the mode key used in the GameControl LLSD.
    // Returns empty for modes without a mapping (e.g. CONTROL_MODE_NONE).
    const std::string& modeToString(LLGameControl::AgentControlMode mode)
    {
        switch (mode)
        {
            case LLGameControl::CONTROL_MODE_AVATAR:    return GC_MODE_AVATAR;
            case LLGameControl::CONTROL_MODE_MOUSELOOK: return GC_MODE_MOUSELOOK;
            case LLGameControl::CONTROL_MODE_FLYCAM:    return GC_MODE_FLYCAM;
            case LLGameControl::CONTROL_MODE_CAPTIVE:   return GC_MODE_CAPTIVE;
            case LLGameControl::CONTROL_MODE_CURSOR:    return GC_MODE_CURSOR;
            default:                                    return LLStringUtil::null;
        }
    }

    // Build the default global per-mode mapping structure.  Layout:
    //   { <Mode> : { "Axes": {action:input...}, "Buttons": {action:input...} } }
    // Action keys match the combo-box labels in panel_preferences_game_control.xml;
    // input values match the axis_input_selector / button_input_selector values.
    LLSD buildDefaultModeMappings()
    {
        // Axes: action label -> axis input
        LLSD avatar_axes;
        avatar_axes["Strafe left/right"]    = "AXIS_LEFTX";
        avatar_axes["Advance forward/back"] = "AXIS_LEFTY";
        avatar_axes["Turn left/right"]      = "AXIS_RIGHTX";
        avatar_axes["Look up/down"]         = "AXIS_RIGHTY";
        avatar_axes["Fly up/down"]          = "AXIS_TRIGGERS";
        // Unbound by default: every physical axis is already claimed above (the
        // trigger pair covers Fly up/down), same as FlyCam's Roll axis below.
        avatar_axes["Zoom +/-"]             = "AXIS_NONE";
        // Camera distance from the avatar (see AgentActions::mScrollAmplitude);
        // client-side only, so it has no ModeAxes/ModeButtons slot.
        avatar_axes["Scroll +/-"]           = "AXIS_NONE";

        // Buttons: action label -> button input
        LLSD avatar_buttons;
        avatar_buttons["Jump"]                   = "BUTTON_SOUTH";
        avatar_buttons["Crouch"]                 = "BUTTON_EAST";
        avatar_buttons["Toggle sit"]             = "BUTTON_WEST";
        // TODO: implement Interact feature
        //avatar_buttons["Interact"]               = "BUTTON_NORTH";
        avatar_buttons["Toggle mouse cursor"]    = "BUTTON_SELECT";
        avatar_buttons["Toggle speak"]           = "BUTTON_HOME";
        avatar_buttons["Toggle mouselook"]       = "BUTTON_START";
        avatar_buttons["Toggle flycam"]          = "BUTTON_RIGHT_STICK";
        avatar_buttons["Advance forward"]        = "BUTTON_DPAD_UP";
        avatar_buttons["Advance back"]           = "BUTTON_DPAD_DOWN";
        avatar_buttons["Strafe left"]            = "BUTTON_DPAD_LEFT";
        avatar_buttons["Strafe right"]           = "BUTTON_DPAD_RIGHT";
        // Unbound by default, same as the "Scroll +/-" axis above.
        avatar_buttons["Scroll +"]               = "BUTTON_NONE";
        avatar_buttons["Scroll -"]               = "BUTTON_NONE";

        // Default per-axis-action Invert flags
        LLSD avatar_axes_invert;
        avatar_axes_invert["Strafe left/right"] = true;
        avatar_axes_invert["Advance forward/back"] = true;
        avatar_axes_invert["Turn left/right"] = true;

        // Mouselook shares the avatar action set (movement/look/jump/etc. still
        // apply while the camera is in mouselook), but is initialized as its own
        // independent copy so its defaults can be tuned separately later.
        LLSD mouselook_axes;
        mouselook_axes["Strafe left/right"]    = "AXIS_LEFTX";
        mouselook_axes["Advance forward/back"] = "AXIS_LEFTY";
        mouselook_axes["Turn left/right"]      = "AXIS_RIGHTX";
        mouselook_axes["Look up/down"]         = "AXIS_RIGHTY";
        mouselook_axes["Fly up/down"]          = "AXIS_TRIGGERS";
        mouselook_axes["Zoom +/-"]             = "AXIS_NONE";

        LLSD mouselook_buttons;
        mouselook_buttons["Jump"]                   = "BUTTON_SOUTH";
        mouselook_buttons["Crouch"]                 = "BUTTON_EAST";
        mouselook_buttons["Toggle sit"]             = "BUTTON_WEST";
        mouselook_buttons["Toggle mouse cursor"]    = "BUTTON_SELECT";
        mouselook_buttons["Toggle speak"]           = "BUTTON_HOME";
        mouselook_buttons["Mouse click left"]       = "BUTTON_LEFT_SHOULDER";
        mouselook_buttons["Mouse click right"]      = "BUTTON_RIGHT_SHOULDER";
        mouselook_buttons["Toggle mouselook"]       = "BUTTON_START";
        mouselook_buttons["Toggle flycam"]          = "BUTTON_RIGHT_STICK";
        // Unbound by default; see the "ESC" entry under flycam_buttons below.
        mouselook_buttons["ESC"]                    = "BUTTON_NONE";
        mouselook_buttons["Advance forward"]        = "BUTTON_DPAD_UP";
        mouselook_buttons["Advance back"]           = "BUTTON_DPAD_DOWN";
        mouselook_buttons["Strafe left"]            = "BUTTON_DPAD_LEFT";
        mouselook_buttons["Strafe right"]           = "BUTTON_DPAD_RIGHT";

        LLSD mouselook_axes_invert;
        mouselook_axes_invert["Strafe left/right"] = true;
        mouselook_axes_invert["Advance forward/back"] = true;
        mouselook_axes_invert["Turn left/right"] = true;

        // Cursor mode defaults are the same as Avatar mode but with the left
        // stick repurposed to move the on-screen cursor, and shoulder buttons
        // mapped to mouse clicks left and right.
        LLSD cursor_axes;
        cursor_axes["Mouse left/right"] = "AXIS_LEFTX";
        cursor_axes["Mouse up/down"]    = "AXIS_LEFTY";
        cursor_axes["Turn left/right"]  = "AXIS_RIGHTX";
        cursor_axes["Look up/down"]     = "AXIS_RIGHTY";
        cursor_axes["Fly up/down"]      = "AXIS_TRIGGERS";

        LLSD cursor_buttons;
        cursor_buttons["Jump"]                   = "BUTTON_SOUTH";
        cursor_buttons["Crouch"]                 = "BUTTON_EAST";
        cursor_buttons["Toggle sit"]             = "BUTTON_WEST";
        cursor_buttons["Toggle mouse cursor"]    = "BUTTON_SELECT";
        cursor_buttons["Toggle speak"]           = "BUTTON_HOME";
        cursor_buttons["Toggle mouselook"]       = "BUTTON_START";
        cursor_buttons["Toggle flycam"]          = "BUTTON_RIGHT_STICK";
        // Unbound by default; see the "ESC" entry under flycam_buttons below.
        cursor_buttons["ESC"]                    = "BUTTON_NONE";
        cursor_buttons["Mouse click left"]       = "BUTTON_LEFT_SHOULDER";
        cursor_buttons["Mouse click right"]      = "BUTTON_RIGHT_SHOULDER";
        cursor_buttons["Advance forward"]        = "BUTTON_DPAD_UP";
        cursor_buttons["Advance back"]           = "BUTTON_DPAD_DOWN";
        cursor_buttons["Strafe left"]            = "BUTTON_DPAD_LEFT";
        cursor_buttons["Strafe right"]           = "BUTTON_DPAD_RIGHT";

        LLSD cursor_axes_invert;
        // Kept in case the user re-binds Strafe/Advance back onto an axis; matches
        // the Avatar/Mouselook default so re-binding doesn't silently feel different.
        cursor_axes_invert["Strafe left/right"] = true;
        cursor_axes_invert["Advance forward/back"] = true;
        cursor_axes_invert["Turn left/right"] = true;

        // FlyCam adds a Roll axis and uses a distinct button set.
        LLSD flycam_axes;
        flycam_axes["Truck left/right"]    = "AXIS_LEFTX";
        flycam_axes["Dolly forward/back"]  = "AXIS_LEFTY";
        flycam_axes["Pan left/right"]      = "AXIS_RIGHTX";
        flycam_axes["Tilt up/down"]        = "AXIS_RIGHTY";
        flycam_axes["Boom up/down"]        = "AXIS_TRIGGERS";
        flycam_axes["Roll CCW/CW"]         = "AXIS_NONE";

        LLSD flycam_buttons;
        flycam_buttons["Zoom out"]        = "BUTTON_SOUTH";
        flycam_buttons["Zoom in"]         = "BUTTON_NORTH";
        flycam_buttons["Toggle mouse cursor"] = "BUTTON_SELECT";
        flycam_buttons["Toggle flycam" ]  = "BUTTON_RIGHT_STICK";
        // Unbound by default: Roll/Unroll only do anything once "Allow Roll" is
        // turned on (see LLGameControl::isFlycamRollAllowed()), so a fresh
        // install shouldn't have them occupying buttons before the user opts in.
        flycam_buttons["Unroll"]          = "BUTTON_NONE";
        flycam_buttons["Roll CCW"]        = "BUTTON_NONE";
        flycam_buttons["Roll CW"]         = "BUTTON_NONE";
        flycam_buttons["Orbit"]           = "BUTTON_RIGHT_SHOULDER";
        // Unbound by default -- every physical button above is already claimed,
        // same reasoning as "Zoom +/-"/"Roll CCW/CW" being unbound axes.
        // Resets straight back to Avatar mode (see AVATAR_ACTION_ESCAPE/
        // FLYCAM_ACTION_ESCAPE and LLAgent::resetToAvatarMode()).
        flycam_buttons["ESC"]             = "BUTTON_NONE";

        LLSD flycam_axes_invert;
        flycam_axes_invert["Truck left/right"] = true;
        flycam_axes_invert["Dolly forward/back"] = true;
        flycam_axes_invert["Pan left/right"] = true;

        auto makeMode = [](const LLSD& axes, const LLSD& buttons, const LLSD& axes_invert)
        {
            LLSD mode;
            mode[GC_AXES]        = axes;
            mode[GC_BUTTONS]     = buttons;
            mode[GC_AXES_INVERT] = axes_invert;
            // Conversion for each mode is enabled by default.
            mode[GC_ENABLED] = true;
            return mode;
        };

        LLSD mappings;
        mappings[GC_MODE_AVATAR]    = makeMode(avatar_axes, avatar_buttons, avatar_axes_invert);
        mappings[GC_MODE_MOUSELOOK] = makeMode(mouselook_axes, mouselook_buttons, mouselook_axes_invert);
        mappings[GC_MODE_FLYCAM]    = makeMode(flycam_axes, flycam_buttons, flycam_axes_invert);
        mappings[GC_MODE_CAPTIVE]   = makeMode(avatar_axes, avatar_buttons, avatar_axes_invert);
        mappings[GC_MODE_CURSOR]    = makeMode(cursor_axes, cursor_buttons, cursor_axes_invert);
        return mappings;
    }

    // Build the full default GameControl structure: global per-mode action mappings
    // plus a single empty "Default" device template.  ModeMappings are global (not
    // per-device): the Devices layer normalizes hardware to canonical inputs, while
    // the global ModeMappings layer binds canonical inputs to logical actions per mode.
    LLSD buildDefaultGameControlSettings()
    {
        LLSD device;
        device[GC_CONFIG] = "";

        LLSD settings;
        settings[GC_COMMENT] = "GameControl settings";
        settings[GC_SENDTOSERVER] = true;
        settings[GC_MODEMAPPINGS] = buildDefaultModeMappings();
        settings[GC_DEVICES][GC_DEFAULT_DEVICE] = device;
        return settings;
    }

    // Ensure g_gameControlSettings holds a usable structure; seed from defaults
    // if it is empty or malformed.  The global ModeMappings block is seeded
    // independently so an older config that lacks it still gets sane defaults.
    void ensureGameControlSettings()
    {
        if (!g_gameControlSettings.isMap() || !g_gameControlSettings.has(GC_DEVICES))
        {
            g_gameControlSettings = buildDefaultGameControlSettings();
        }
        if (!g_gameControlSettings[GC_MODEMAPPINGS].isMap())
        {
            g_gameControlSettings[GC_MODEMAPPINGS] = buildDefaultModeMappings();
        }
    }

    // Ensure a per-device entry exists before mutating it.  Devices now hold only
    // their hardware Config; the action mappings live in the global ModeMappings.
    void ensureDeviceEntry(const std::string& guid)
    {
        ensureGameControlSettings();
        LLSD& devices = g_gameControlSettings[GC_DEVICES];
        if (!devices.has(guid))
        {
            LLSD device;
            device[GC_CONFIG] = "";
            devices[guid] = device;
        }
    }

}

LLGameControl::~LLGameControl()
{
    terminate();
}

LLGameControl::State::State()
    :
    mButtons(0),
    mPhysicalButtons(0),
    mPrevButtons(0)

{
    mAxes.resize(NUM_MOVE_DIRS, 0);
    mRawAxes.resize(NUM_MOVE_DIRS, 0);
    mPrevAxes.resize(NUM_MOVE_DIRS, 0);
    mPhysicalRawAxes.resize(NUM_AXES, 0);
    mPhysicalFixedAxes.resize(NUM_AXES, 0);
}

void LLGameControl::State::clear()
{
    std::fill(mAxes.begin(), mAxes.end(), 0);
    std::fill(mRawAxes.begin(), mRawAxes.end(), 0);
    std::fill(mPhysicalRawAxes.begin(), mPhysicalRawAxes.end(), 0);
    std::fill(mPhysicalFixedAxes.begin(), mPhysicalFixedAxes.end(), 0);
    mButtons = 0;
    mPhysicalButtons = 0;

    // // DO NOT clear mPrevAxes because those are managed by external logic.
    // std::fill(mPrevAxes.begin(), mPrevAxes.end(), 0);
    // mPrevButtons = 0;
}

void LLGameControl::State::storePrevious()
{
    mPrevButtons = mButtons;
    for(size_t i = 0; i < mAxes.size(); i++)
    {
        mPrevAxes[i] = mAxes[i];
    }
}

bool LLGameControl::State::onButton(U8 button, bool pressed)
{
    U32 old_buttons = mButtons;
    if (button < NUM_BUTTONS)
    {
        if (pressed)
        {
            mButtons |= (0x01 << button);
        }
        else
        {
            mButtons &= ~(0x01 << button);
        }
    }
    return mButtons != old_buttons;
}

LLGameControl::ServerState::ServerState()
: mButtons(0)
, mPrevButtons(0)
, mSemanticButtons(0)
, mPrevSemanticButtons(0)
, mActionMode(LLGameControl::CONTROL_MODE_AVATAR)
, mPrevActionMode(LLGameControl::CONTROL_MODE_AVATAR)
{
    mAxes.resize(NUM_AXES,0);
    mPrevAxes.resize(NUM_AXES,0);
    mSemanticAxes.resize(NUM_SEMANTIC_SLOTS,0);
    mPrevSemanticAxes.resize(NUM_SEMANTIC_SLOTS,0);
}

void LLGameControl::ServerState::clear()
{
    std::fill(mAxes.begin(), mAxes.end(), 0);
    mButtons = 0;
    std::fill(mSemanticAxes.begin(), mSemanticAxes.end(), 0);
    mSemanticButtons = 0;

    // // DO NOT clear mPrevAxes/mPrevSemanticAxes because those are managed by external logic.
    // std::fill(mPrevAxes.begin(), mPrevAxes.end(), 0);
    // mPrevButtons = 0;
}

LLGameControl::Device::Device(int joystickID, const std::string& guid, const std::string& name)
: mJoystickID(joystickID)
, mGUID(guid)
, mName(name)
{
}

S16 LLGameControl::Options::AxisOptions::computeModifiedValue(S16 raw_value) const
{
    S16 new_value = (S16)(std::clamp(((S32)raw_value + S32(mOffset)) * mMultiplier, -32768, 32767));
    if (abs(new_value) < mDeadZone)
    {
        new_value = 0;
    }
    else if (mCurve != DEFAULT_AXIS_CURVE)
    {
        // Apply the response curve to the travel beyond the dead zone. Output
        // starts at the dead-zone value (as in the linear case) and still
        // ends where the linear case does: at the farthest value this side of
        // the axis can reach once offset and invert are applied.
        S32 raw_end = (new_value < 0) == (mMultiplier > 0) ? -32768 : 32767;
        S32 reach = abs(std::clamp((raw_end + S32(mOffset)) * mMultiplier, -32768, 32767));
        F32 range = std::max((F32)(reach - mDeadZone), 1.f);
        F32 t = std::min(((F32)abs(new_value) - (F32)mDeadZone) / range, 1.f);
        F32 curved = (F32)mDeadZone + std::pow(t, mCurve) * range;
        S32 magnitude = (S32)std::lround(curved);
        new_value = (S16)std::clamp(new_value < 0 ? -magnitude : magnitude, -32768, 32767);
    }
    return new_value;
}

void LLGameControl::Options::AxisOptions::resetToDefaults()
{
    mMultiplier = 1;
    mDeadZone = DEFAULT_AXIS_DEAD_ZONE;
    mOffset = 0;
    mCurve = DEFAULT_AXIS_CURVE;
}

LLGameControl::Options::Options()
{
    mAxisOptions.resize(NUM_AXES);
    mAxisMap.resize(NUM_AXES);
    mButtonMap.resize(NUM_BUTTONS);
    resetToDefaults();
}

void LLGameControl::Options::resetToDefaults()
{
    for (size_t i = 0; i < NUM_AXES; ++i)
    {
        mAxisOptions[i].resetToDefaults();
        mAxisMap[i] = (U8)i;
    }
    for (size_t i = 0; i < NUM_BUTTONS; ++i)
    {
        mButtonMap[i] = (U8)i;
    }
}

U8 LLGameControl::Options::mapAxis(U8 axis) const
{
    if (axis >= NUM_AXES)
    {
        LL_WARNS("SDL3") << "Invalid input axis: " << axis << LL_ENDL;
        return axis;
    }
    return mAxisMap[axis];
}

U8 LLGameControl::Options::mapButton(U8 button) const
{
    if (button >= NUM_BUTTONS)
    {
        LL_WARNS("SDL3") << "Invalid input button: " << button << LL_ENDL;
        return button;
    }
    return mButtonMap[button];
}

U8 LLGameControl::Options::unmapAxis(U8 axis) const
{
    if (axis >= NUM_AXES)
    {
        LL_WARNS("SDL3") << "Invalid unmap axis: " << axis << LL_ENDL;
        return axis;
    }
    for(size_t i=0; i < mAxisMap.size(); i++)
    {
        if(mAxisMap[i] == axis)
        {
            return (U8)i;
        }
    }
    return axis;
}

U8 LLGameControl::Options::unmapButton(U8 button) const
{

    if (button >= NUM_BUTTONS)
    {
        LL_WARNS("SDL3") << "Invalid unmap button: " << button << LL_ENDL;
        return button;
    }

    for(size_t i=0; i < mButtonMap.size(); i++)
    {
        if(mButtonMap[i] == button)
        {
            return (U8)i;
        }
    }
    return button;
}

S16 LLGameControl::Options::fixAxisValue(U8 axis, S16 value) const
{
    if (axis >= NUM_AXES)
    {
        LL_WARNS("SDL3") << "Invalid input axis: " << axis << LL_ENDL;
    }
    else
    {
        value = mAxisOptions[axis].computeModifiedValue(value);
    }
    return value;
}

std::string LLGameControl::Options::AxisOptions::saveToString() const
{
    std::list<std::string> options;

    if (mMultiplier == -1)
    {
        options.push_back("invert:1");
    }
    if (mDeadZone != DEFAULT_AXIS_DEAD_ZONE)
    {
        options.push_back(llformat("dead_zone:%u", mDeadZone));
    }
    if (mOffset)
    {
        options.push_back(llformat("offset:%d", mOffset));
    }
    if (mCurve != DEFAULT_AXIS_CURVE)
    {
        options.push_back(llformat("curve:%.1f", mCurve));
    }

    std::string result = LLStringUtil::join(options);

    return result.empty() ? result : "{" + result + "}";
}

// Parse string "{key:value,key:{key:value,key:value}}" and fill the map
static bool parse(std::map<std::string, std::string>& result, std::string source)
{
    result.clear();

    LLStringUtil::trim(source);
    if (source.empty())
        return true;

    if (source.front() != '{' || source.back() != '}')
        return false;

    source = source.substr(1, source.size() - 2);

    LLStringUtil::trim(source);
    if (source.empty())
        return true;

    // Split the string "key:value" and add the pair to the map
    auto split = [&](const std::string& pair) -> bool
    {
        size_t pos = pair.find(':');
        if (!pos || pos == std::string::npos)
            return false;
        std::string key = pair.substr(0, pos);
        std::string value = pair.substr(pos + 1);
        LLStringUtil::trim(key);
        LLStringUtil::trim(value);
        if (key.empty() || value.empty())
            return false;
        result[key] = value;
        return true;
    };

    U32 depth = 0;
    size_t offset = 0;
    while (true)
    {
        size_t pos = source.find_first_of(depth ? "{}" : ",{}", offset);
        if (pos == std::string::npos)
        {
            return !depth && split(source);
        }
        if (source[pos] == ',')
        {
            if (!split(source.substr(0, pos)))
                return false;
            source = source.substr(pos + 1);
            offset = 0;
        }
        else if (source[pos] == '{')
        {
            depth++;
            offset = pos + 1;
        }
        else if (depth) // Assume '}' here
        {
            depth--;
            offset = pos + 1;
        }
        else
        {
            return false; // Extra '}' found
        }
    }

    return true;
}

void LLGameControl::Options::AxisOptions::loadFromString(std::string options)
{
    resetToDefaults();

    if (options.empty())
        return;

    std::map<std::string, std::string> pairs;
    if (!parse(pairs, options))
    {
        LL_WARNS("SDL3") << "Invalid axis options: '" << options << "'" << LL_ENDL;
    }

    mMultiplier = 1;
    std::string invert = pairs["invert"];
    if (!invert.empty())
    {
        if (invert == "1")
        {
            mMultiplier = -1;
        }
        else
        {
            LL_WARNS("SDL3") << "Invalid invert value: '" << invert << "'" << LL_ENDL;
        }
    }

    std::string dead_zone = pairs["dead_zone"];
    if (!dead_zone.empty())
    {
        U32 number;
        if (LLStringUtil::convertToU32(dead_zone, number) && number <= MAX_AXIS_DEAD_ZONE
            && std::to_string(number) == dead_zone)
        {
            mDeadZone = (U16)number;
        }
        else
        {
            LL_WARNS("SDL3") << "Invalid dead_zone value: '" << dead_zone << "'" << LL_ENDL;
        }
    }

    std::string offset = pairs["offset"];
    if (!offset.empty())
    {
        S32 number;
        // Range-check without abs(number): convertToS32 accepts INT_MIN, and abs(INT_MIN)
        // is undefined behavior.
        if (!LLStringUtil::convertToS32(offset, number)
            || number < -MAX_AXIS_OFFSET || number > MAX_AXIS_OFFSET
            || std::to_string(number) != offset)
        {
            LL_WARNS("SDL3") << "Invalid offset value: '" << offset << "'" << LL_ENDL;
        }
        else
        {
            mOffset = (S16)number;
        }
    }

    std::string curve = pairs["curve"];
    if (!curve.empty())
    {
        F32 number;
        if (LLStringUtil::convertToF32(curve, number) && number >= MIN_AXIS_CURVE && number <= MAX_AXIS_CURVE
            && llformat("%.1f", number) == curve)
        {
            mCurve = number;
        }
        else
        {
            LL_WARNS("SDL3") << "Invalid curve value: '" << curve << "'" << LL_ENDL;
        }
    }
}

std::string LLGameControl::Options::saveToString(const std::string& name, bool force_empty) const
{
    return stringifyDeviceOptions(name, mAxisOptions, mAxisMap, mButtonMap, force_empty);
}

bool LLGameControl::Options::loadFromString(std::string& name, std::string options)
{
    resetToDefaults();
    return LLGameControl::parseDeviceOptions(options, name, mAxisOptions, mAxisMap, mButtonMap);
}

bool LLGameControl::Options::loadFromString(std::string options)
{
    resetToDefaults();
    std::string dummy_name;
    return LLGameControl::parseDeviceOptions(options, dummy_name, mAxisOptions, mAxisMap, mButtonMap);
}

LLGameControllerManager::LLGameControllerManager()
{
}

void LLGameControllerManager::resetDeviceOptionsToDefaults()
{
    for (LLGameControl::Device& device : mDevices)
    {
        device.resetOptionsToDefaults();
    }
}

void LLGameControllerManager::applyRememberedDeviceOptions()
{
    for (LLGameControl::Device& device : mDevices)
    {
        device.loadOptionsFromString(getDeviceOptionsString(device.getGUID()));
    }
}

void LLGameControllerManager::rememberDeviceOptions() const
{
    for (const LLGameControl::Device& device : mDevices)
    {
        // force_empty=true: a connected device counts as "known" even when its
        // axis/button options are still at defaults, so its name gets persisted
        // and "Show all known devices" can find it again after it's unplugged.
        g_deviceOptions[device.getGUID()] = device.saveOptionsToString(true);
    }
}

void LLGameControllerManager::setDeviceOptions(const std::string& guid, const LLGameControl::Options& options)
{
    for (LLGameControl::Device& device : mDevices)
    {
        if (device.getGUID() == guid)
        {
            device.mOptions = options;
            recomputeDeviceAxesFromRaw(device);

            // remember the options
            std::string options_str = device.saveOptionsToString(true);
            auto itr = g_deviceOptions.find(guid);
            if (itr == g_deviceOptions.end())
            {
                g_deviceOptions.insert({guid, options_str});
            }
            else
            {
                itr->second = options_str;
            }
            return;
        }
    }
}

void LLGameControllerManager::addController(SDL_JoystickID id, const std::string& guid, const std::string& name)
{
    llassert(id >= 0);

    for (const LLGameControl::Device& device :  mDevices)
    {
        if (device.getJoystickID() == id)
        {
            LL_WARNS("SDL3") << "device with id=" << id << " was already added"
                << ", guid: '" << device.getGUID() << "'"
                << ", name: '" << device.getName() << "'"
                << LL_ENDL;
            return;
        }
    }

    mDevices.emplace_back(id, guid, name).loadOptionsFromString(getDeviceOptionsString(guid));
}

void LLGameControllerManager::recordSessionDevice(const std::string& guid, const std::string& name,
    const std::string& type, U16 vendor, U16 product)
{
    SessionDevice& device = mSessionDevices[guid];
    device.mName = name;
    device.mType = type;
    device.mVendor = vendor;
    device.mProduct = product;
}

void LLGameControllerManager::markSessionDeviceUsed(const std::string& guid)
{
    auto it = mSessionDevices.find(guid);
    if (it != mSessionDevices.end())
    {
        it->second.mUsed = true;
    }
}

LLSD LLGameControllerManager::getSessionDevicesAsLLSD() const
{
    LLSD result = LLSD::emptyArray();
    for (const auto& [guid, device] : mSessionDevices)
    {
        bool connected = std::any_of(mDevices.begin(), mDevices.end(),
            [&guid](const LLGameControl::Device& d) { return d.getGUID() == guid; });

        LLSD entry;
        entry["name"] = device.mName;
        entry["type"] = device.mType;
        entry["vendor_id"] = llformat("%04x", device.mVendor);
        entry["product_id"] = llformat("%04x", device.mProduct);
        entry["used"] = device.mUsed;
        entry["connected"] = connected;
        result.append(entry);
    }
    return result;
}

void LLGameControllerManager::removeController(SDL_JoystickID id)
{
    LL_INFOS("SDL3") << "joystick id: " << id << LL_ENDL;

    mDevices.remove_if([id](LLGameControl::Device& device)
        {
            return device.getJoystickID() == id;
        });
}

const LLGameControl::Device* LLGameControllerManager::getLastActiveDevice() const
{
    if (mDevices.empty())
    {
        return nullptr;
    }

    if (mlastActiveControllerID != 0)
    {
        auto it = std::find_if(mDevices.begin(), mDevices.end(),
            [this](const LLGameControl::Device& device)
            {
                return device.getJoystickID() == mlastActiveControllerID;
            });
        if (it != mDevices.end())
        {
            return &(*it);
        }
    }

    return &mDevices.front();
}

// Splits a signed axis value into the +/- half-axis pair used by State::mAxes /
// State::mRawAxes: the positive magnitude lands in half_axes[base], the negative
// magnitude in half_axes[base + 1].
static void storeHalfAxes(std::vector<U16>& half_axes, U8 base, S16 value)
{
    half_axes[base] = 0;
    half_axes[base + 1] = 0;
    if (value > 0)
    {
        half_axes[base] = value;
    }
    else
    {
        half_axes[base + 1] = (U16)abs(value);
    }
}

// Writes a single half-axis slot to a magnitude without disturbing its sibling.
// Used when two physical axes each own one half of the same canonical axis (the
// "Triggers left/right" merge) so their contributions do not clobber each other.
static void storeOneHalf(std::vector<U16>& half_axes, U8 slot, S16 value)
{
    half_axes[slot] = (U16)std::max<S32>(0, value);
}

// Fans a single bidirectional axis value across the canonical trigger channels:
// the negative part drives the LEFT_TRIGGER channel, the positive part the
// RIGHT_TRIGGER channel.  Triggers are positive-only, so each magnitude lands in
// its channel's positive half and the unused negative halves are cleared.
static void storeTriggerPairFanout(std::vector<U16>& half_axes, S16 value)
{
    constexpr U8 LT = LLGameControl::AXIS_LEFT_TRIGGER;
    constexpr U8 RT = LLGameControl::AXIS_RIGHT_TRIGGER;
    half_axes[RT * 2]     = value > 0 ? (U16)value : 0;
    half_axes[RT * 2 + 1] = 0;
    half_axes[LT * 2]     = value < 0 ? (U16)abs((S32)value) : 0;
    half_axes[LT * 2 + 1] = 0;
}

// Routes a (fixed, sign-corrected) axis value into the canonical half-axis slots of
// 'state' according to the physical axis' output code 'out':
//   - a specific canonical axis: split by sign into that axis' two halves (1:1);
//   - AXIS_OUTPUT_TRIGGER_PAIR: fan a bidirectional axis across the trigger channels
//     (negative -> LEFT_TRIGGER, positive -> RIGHT_TRIGGER);
//   - a stick canonical axis fed by a physical trigger: merge into one half of it
//     (left trigger -> negative half, right trigger -> positive half).
// 'phys' is the physical axis index; 'phys_is_trigger' whether it is a trigger.
static void routeAxisValue(LLGameControl::State& state, U8 phys, bool phys_is_trigger,
    U8 out, S16 value, S16 raw_value)
{
    constexpr U8 LT = LLGameControl::AXIS_LEFT_TRIGGER;

    if (out == LLGameControl::AXIS_OUTPUT_NONE)
    {
        return; // physical axis disabled: contributes nothing
    }

    if (out == LLGameControl::AXIS_OUTPUT_TRIGGER_PAIR)
    {
        // Fan-out: a single bidirectional axis drives the whole trigger pair, so this
        // physical axis owns both trigger channels and clears their unused halves.
        storeTriggerPairFanout(state.mAxes, value);
        storeTriggerPairFanout(state.mRawAxes, raw_value);
        return;
    }

    if (phys_is_trigger && out < LT)
    {
        // Merge: a physical trigger feeds one half of a bidirectional (stick) axis.
        // Left trigger -> negative half, right trigger -> positive half.  Write only
        // our half, using the press magnitude so the two triggers do not clobber each
        // other; inversion is not meaningful here (the half is fixed by which trigger).
        U8 slot = (phys == LT) ? (U8)(out * 2 + 1) : (U8)(out * 2);
        // Clamp the magnitude to the S16 max: abs(-32768) == 32768 would wrap to -32768
        // on the cast to S16 and then store as 0, silently dropping a full deflection.
        storeOneHalf(state.mAxes, slot, (S16)std::min(abs((S32)value), 32767));
        storeOneHalf(state.mRawAxes, slot, (S16)std::min(abs((S32)raw_value), 32767));
        return;
    }

    // Normal 1:1 mapping: split the signed value into the canonical axis' halves.
    storeHalfAxes(state.mAxes, (U8)(out * 2), value);
    storeHalfAxes(state.mRawAxes, (U8)(out * 2), raw_value);
}

void LLGameControllerManager::onAxis(SDL_JoystickID id, U8 axis, S16 raw_value)
{
    device_it it = findDevice(id);
    if (it == mDevices.end())
    {
        LL_WARNS("SDL3") << "Unknown device: joystick=0x" << std::hex << id << std::dec
            << " axis=" << (S32)axis
            << " value=" << (S32)raw_value << LL_ENDL;
        return;
    }

    // 'axis' is the physical axis index for the remainder of this function; the
    // hardware fix below is keyed on it so it describes the physical sensor, then
    // the output code routes the result to canonical slots.
    U8 phys = axis;
    if (phys >= LLGameControl::NUM_AXES)
    {
        LL_WARNS("SDL3") << "Unknown axis: joystick=0x" << std::hex << id << std::dec
            << " axis=" << (S32)(phys)
            << " value=" << (S32)(raw_value) << LL_ENDL;
        return;
    }

    // The output code says where this physical axis goes: a single canonical axis,
    // the trigger pair (fan-out), or None.
    U8 out = it->mOptions.mapAxis(phys);

    bool phys_is_trigger = phys >= LLGameControl::AXIS_LEFT_TRIGGER;

    S16 fixed_value = it->mOptions.fixAxisValue(phys, raw_value);
    LL_DEBUGS("SDL3") << "joystick=0x" << std::hex << id << std::dec
        << " axis=" << (S32)(phys)
        << " raw_value=" << (S32)(raw_value)
        << " fixed_value=" << (S32)(fixed_value) << LL_ENDL;

    // Preserve the pre-map values keyed by physical axis for the preferences UI.
    // routeAxisValue() below re-keys the state axes by canonical output axis, which
    // loses 'phys'; the Device-State tab's per-physical-axis rows need it.  Stored
    // unconditionally (even when 'out' is disabled) so a row still shows its reading.
    it->mState.mPhysicalRawAxes[phys]   = raw_value;
    it->mState.mPhysicalFixedAxes[phys] = fixed_value;

    if (fixed_value != 0)
    {
        markSessionDeviceUsed(it->getGUID());
    }

    routeAxisValue(it->mState, phys, phys_is_trigger, out, fixed_value, raw_value);
}

void LLGameControllerManager::recomputeDeviceAxesFromRaw(LLGameControl::Device& device)
{
    for (U8 phys = 0; phys < LLGameControl::NUM_AXES; ++phys)
    {
        S16 raw_value = device.mState.mPhysicalRawAxes[phys];
        U8 out = device.mOptions.mapAxis(phys);
        bool phys_is_trigger = phys >= LLGameControl::AXIS_LEFT_TRIGGER;
        S16 fixed_value = device.mOptions.fixAxisValue(phys, raw_value);
        device.mState.mPhysicalFixedAxes[phys] = fixed_value;
        routeAxisValue(device.mState, phys, phys_is_trigger, out, fixed_value, raw_value);
    }
}

void LLGameControllerManager::onButton(SDL_JoystickID id, U8 button, bool pressed)
{
    device_it it = findDevice(id);
    if (it == mDevices.end())
    {
        LL_WARNS("SDL3") << "Unknown device: joystick=0x" << std::hex << id << std::dec
            << " button i=" << (S32)button << LL_ENDL;
        return;
    }

    mlastActiveControllerID = id;

    if (pressed)
    {
        markSessionDeviceUsed(it->getGUID());
    }

    // 'button' is the physical button index here; preserve its pressed state keyed by
    // that index for the preferences Device-State tab (whose rows are physical buttons)
    // before mapButton() below re-keys it to the canonical button for the input pipeline.
    if (button < LLGameControl::NUM_BUTTONS)
    {
        if (pressed)
        {
            it->mState.mPhysicalButtons |= (0x01 << button);
        }
        else
        {
            it->mState.mPhysicalButtons &= ~(0x01 << button);
        }
    }

    // Map button using device-specific settings
    // or leave the value unchanged
    U8 mapped_button = it->mOptions.mapButton(button);
    if (mapped_button != button)
    {
        LL_DEBUGS("SDL3") << "Button mapped: joystick=0x" << std::hex << id << std::dec
            << " input button i=" << (S32)button
            << " mapped button i=" << (S32)mapped_button << LL_ENDL;
        button = mapped_button;
    }

    if (button >= LLGameControl::NUM_BUTTONS)
    {
        LL_WARNS("SDL3") << "Unknown button: joystick=0x" << std::hex << id << std::dec
            << " button i=" << (S32)button << LL_ENDL;
        return;
    }

    if (it->mState.onButton(button, pressed))
    {
        LL_DEBUGS("SDL3") << "joystick=0x" << std::hex << id << std::dec
            << " button i=" << (S32)button
            << " pressed=" << pressed << LL_ENDL;
    }
}

void LLGameControllerManager::clearAllStates()
{
    for (auto& device : mDevices)
    {
        device.mState.clear();
    }
    mExternalServerState.clear();
    mLastActiveFlags = 0;
    mLastFlycamActionFlags = 0;
}

void LLGameControllerManager::accumulateInternalState()
{
    g_innerState.storePrevious();
    // clear the old state
    g_innerState.clear();


    // accumulate the controllers
    for (const auto& device : mDevices)
    {
        g_innerState.mButtons |= device.mState.mButtons;
        for(U8 i = 0; i < LLGameControl::Button::NUM_BUTTONS; i++)
        {
            U32 button = 1 << i;
            if(g_innerState.mButtons & button && ~(g_innerState.mPrevButtons) & button)
            {
                g_buttonLevelTimer[i].reset();
                g_buttonLevelFrames[i] = 0;
            }
            else
            {
                g_buttonLevelFrames[i]++;
            }
        }
        for (size_t i = 0; i < LLGameControl::NUM_MOVE_DIRS; ++i)
        {
            // Note: we don't bother to clamp the axes yet
            // because at this stage we haven't yet accumulated the "inner" state.
            if (device.mState.mAxes[i] > g_innerState.mAxes[i])
            {
                g_innerState.mAxes[i] = (S32)device.mState.mAxes[i];
                if(g_innerState.mPrevAxes[i] < 1)
                {
                    g_axisHeldTimer[i].reset();
                    g_axisHeldFrames[i] = 0;
                }
                else
                {
                    g_axisHeldFrames[i]++;
                }
            }
        }
    }
}

F32 LLGameControl::getControllerHeldTime(ActionType actionType, U8 action)
{
    switch (actionType)
    {
        case ActionType::DOF:
            return g_axisHeldTimer[action].getElapsedTimeF32();
        case ActionType::BUTTON:
            return g_buttonLevelTimer[action].getElapsedTimeF32();
        default:
            return 0.0;
    }
}

S32 LLGameControl::getControllerHeldFrames(ActionType actionType, U8 action)
{
    switch (actionType)
    {
        case ActionType::DOF:
            return g_axisHeldFrames[action];
        case ActionType::BUTTON:
            return g_buttonLevelFrames[action];
        default:
            return 0;
    }
}

void LLGameControllerManager::computeFinalState()
{
    static const LLGameControlTranslator::ControllerMappings axis_mappings = {
        // Axes
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_STRAFE_LEFT},  LLGameControl::MovementDirection::MOVE_DIR_STRAFE_LEFT},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_STRAFE_RIGHT}, LLGameControl::MovementDirection::MOVE_DIR_STRAFE_RIGHT},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_ADVANCE},      LLGameControl::MovementDirection::MOVE_DIR_ADVANCE},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_RETREAT},      LLGameControl::MovementDirection::MOVE_DIR_RETREAT},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_TURN_LEFT},    LLGameControl::MovementDirection::MOVE_DIR_TURN_LEFT},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_TURN_RIGHT},   LLGameControl::MovementDirection::MOVE_DIR_TURN_RIGHT},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_LOOK_UP},      LLGameControl::MovementDirection::MOVE_DIR_LOOK_UP},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_LOOK_DOWN},    LLGameControl::MovementDirection::MOVE_DIR_LOOK_DOWN},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_RISE_UP},      LLGameControl::MovementDirection::MOVE_DIR_RISE_UP},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_DROP_DOWN},    LLGameControl::MovementDirection::MOVE_DIR_DROP_DOWN},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_ROLL_LEFT},    LLGameControl::MovementDirection::MOVE_DIR_ROLL_LEFT},
        {{LLGameControl::ActionType::DOF, LLGameControl::MovementDirection::MOVE_DIR_ROLL_RIGHT},   LLGameControl::MovementDirection::MOVE_DIR_ROLL_RIGHT}
    };

    static const LLGameControlTranslator::ControllerMappings button_mappings = {
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_SOUTH},          (U32)1 << LLGameControl::Button::BUTTON_SOUTH},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_EAST},           (U32)1 << LLGameControl::Button::BUTTON_EAST},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_WEST},           (U32)1 << LLGameControl::Button::BUTTON_WEST},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_NORTH},          (U32)1 << LLGameControl::Button::BUTTON_NORTH},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_SELECT},         (U32)1 << LLGameControl::Button::BUTTON_SELECT},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_HOME},           (U32)1 << LLGameControl::Button::BUTTON_HOME},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_START},          (U32)1 << LLGameControl::Button::BUTTON_START},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_LEFT_STICK},     (U32)1 << LLGameControl::Button::BUTTON_LEFT_STICK},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_RIGHT_STICK},    (U32)1 << LLGameControl::Button::BUTTON_RIGHT_STICK},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_LEFT_SHOULDER},  (U32)1 << LLGameControl::Button::BUTTON_LEFT_SHOULDER},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_RIGHT_SHOULDER}, (U32)1 << LLGameControl::Button::BUTTON_RIGHT_SHOULDER},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_DPAD_UP},        (U32)1 << LLGameControl::Button::BUTTON_DPAD_UP},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_DPAD_DOWN},      (U32)1 << LLGameControl::Button::BUTTON_DPAD_DOWN},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_DPAD_LEFT},      (U32)1 << LLGameControl::Button::BUTTON_DPAD_LEFT},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_DPAD_RIGHT},     (U32)1 << LLGameControl::Button::BUTTON_DPAD_RIGHT},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_MISC1},          (U32)1 << LLGameControl::Button::BUTTON_MISC1},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_PADDLE1},        (U32)1 << LLGameControl::Button::BUTTON_PADDLE1},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_PADDLE2},        (U32)1 << LLGameControl::Button::BUTTON_PADDLE2},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_PADDLE3},        (U32)1 << LLGameControl::Button::BUTTON_PADDLE3},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_PADDLE4},        (U32)1 << LLGameControl::Button::BUTTON_PADDLE4},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_TOUCHPAD},       (U32)1 << LLGameControl::Button::BUTTON_TOUCHPAD},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_21},             (U32)1 << LLGameControl::Button::BUTTON_21},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_22},             (U32)1 << LLGameControl::Button::BUTTON_22},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_23},             (U32)1 << LLGameControl::Button::BUTTON_23},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_24},             (U32)1 << LLGameControl::Button::BUTTON_24},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_25},             (U32)1 << LLGameControl::Button::BUTTON_25},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_26},             (U32)1 << LLGameControl::Button::BUTTON_26},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_27},             (U32)1 << LLGameControl::Button::BUTTON_27},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_28},             (U32)1 << LLGameControl::Button::BUTTON_28},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_29},             (U32)1 << LLGameControl::Button::BUTTON_29},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_30},             (U32)1 << LLGameControl::Button::BUTTON_30},
        {{LLGameControl::ActionType::BUTTON, LLGameControl::Button::BUTTON_31},             (U32)1 << LLGameControl::Button::BUTTON_31}
    };

    // We assume accumulateInternalState() has already been called.  This
    // computes the CONTROLLER-ONLY state into g_controllerState -- no keyboard
    // (mExternalServerState) contribution here -- so that a real controller's
    // input can never flow through agent control flags and back into itself.
    // The keyboard contribution is combined in afterward, exclusively by
    // accumulateFinalState() below.
    g_mappedState.clear();
    g_mappedState.mButtons = mActionTranslator.calculateTranslatedButtons(button_mappings, g_innerState);

    mActionTranslator.calculateTranslatedAxes(axis_mappings, g_innerState, g_mappedState.mAxes);

    g_controllerState.mButtons = g_mappedState.mButtons;

    size_t j = 0;
    // clamp the accumulated axes
    for(size_t i = 0; i < LLGameControl::NUM_MOVE_DIRS; i+=2)
    {
        // Accumulate in S32 to avoid overflow
        S32 axis_pos = g_mappedState.mAxes[i];
        S32 axis_neg = g_mappedState.mAxes[i+1];
        // Note: g_mappedState uses NUM_MOVE_DIRS split half-axes (indexed by 'i'),
        // while g_controllerState uses NUM_AXES combined signed axes (indexed by 'j').
        g_controllerState.mAxes[j] = (S16)std::clamp(axis_pos - axis_neg, -32768, 32767);
        ++j;
    }

    accumulateFinalState();
}

void LLGameControllerManager::accumulateFinalState()
{
    // This is the only place controller state (g_controllerState, real hardware)
    // and keyboard state (mExternalServerState, from AGENT_CONTROL_* bits -- see
    // setExternalInput()) are combined: into g_finalState, the single
    // ServerState actually packed into the outgoing GameControlData message.
    // Buttons OR together; axes sum (clamped to the wire's signed range) so
    // simultaneous keyboard + controller input on the same axis combines
    // rather than either one masking the other.
    U32 old_buttons = g_finalState.mButtons;
    U32 new_buttons = g_controllerState.mButtons | mExternalServerState.mButtons;
    g_finalState.mPrevButtons = old_buttons;
    g_finalState.mButtons = new_buttons;
    if (old_buttons != new_buttons)
    {
        scheduleImmediateResend(); // packet needs to go out ASAP
    }

    for (size_t j = 0; j < LLGameControl::NUM_AXES; ++j)
    {
        S32 combined = (S32)g_controllerState.mAxes[j] + (S32)mExternalServerState.mAxes[j];
        S16 axis = (S16)std::clamp(combined, -32768, 32767);
        if (g_finalState.mAxes[j] != axis)
        {
            // When axis changes we explicitly update the corresponding prevAxis
            // prior to storing axis.  The only other place where prevAxis
            // is updated is updateResendPeriod() which is explicitly called after
            // a packet is sent.  The result is: unchanged axes are included in
            // first resend but not later ones.
            g_finalState.mPrevAxes[j] = g_finalState.mAxes[j];
            g_finalState.mAxes[j] = axis;
            scheduleImmediateResend(); // packet needs to go out ASAP
        }
    }

    computeSemanticState(g_finalState);
}

LLGameControl::ActionNameType LLGameControllerManager::getActionNameType(const std::string& action) const
{
    auto it = mActions.find(action);
    return it == mActions.end() ? LLGameControl::ACTION_NAME_UNKNOWN : it->second;
}

namespace
{
    // Resolve a symbolic input name as stored in ModeMappings ("AXIS_LEFTX",
    // "BUTTON_SOUTH", "AXIS_NONE", ...) to a canonical InputChannel.  This is the
    // inverse of InputChannel::getRemoteName(); axis channels are returned with
    // sign 0 (bidirectional) because ModeMappings do not store a sign.  Anything
    // unrecognized (including the "none" sentinels) yields an isNone() channel.
    LLGameControl::InputChannel channelFromInputName(const std::string& name)
    {
        static const std::map<std::string, U8> s_axis_names = {
            { "AXIS_LEFTX",         LLGameControl::AXIS_LEFTX },
            { "AXIS_LEFTY",         LLGameControl::AXIS_LEFTY },
            { "AXIS_RIGHTX",        LLGameControl::AXIS_RIGHTX },
            { "AXIS_RIGHTY",        LLGameControl::AXIS_RIGHTY },
            { "AXIS_LEFT_TRIGGER",  LLGameControl::AXIS_LEFT_TRIGGER },
            { "AXIS_RIGHT_TRIGGER", LLGameControl::AXIS_RIGHT_TRIGGER },
        };
        static const std::map<std::string, U8> s_button_names = {
            { "BUTTON_SOUTH",          LLGameControl::BUTTON_SOUTH },
            { "BUTTON_EAST",           LLGameControl::BUTTON_EAST },
            { "BUTTON_WEST",           LLGameControl::BUTTON_WEST },
            { "BUTTON_NORTH",          LLGameControl::BUTTON_NORTH },
            { "BUTTON_SELECT",         LLGameControl::BUTTON_SELECT },
            { "BUTTON_HOME",           LLGameControl::BUTTON_HOME },
            { "BUTTON_START",          LLGameControl::BUTTON_START },
            { "BUTTON_LEFT_STICK",     LLGameControl::BUTTON_LEFT_STICK },
            { "BUTTON_RIGHT_STICK",    LLGameControl::BUTTON_RIGHT_STICK },
            { "BUTTON_LEFT_SHOULDER",  LLGameControl::BUTTON_LEFT_SHOULDER },
            { "BUTTON_RIGHT_SHOULDER", LLGameControl::BUTTON_RIGHT_SHOULDER },
            { "BUTTON_DPAD_UP",        LLGameControl::BUTTON_DPAD_UP },
            { "BUTTON_DPAD_DOWN",      LLGameControl::BUTTON_DPAD_DOWN },
            { "BUTTON_DPAD_LEFT",      LLGameControl::BUTTON_DPAD_LEFT },
            { "BUTTON_DPAD_RIGHT",     LLGameControl::BUTTON_DPAD_RIGHT },
            { "BUTTON_MISC1",          LLGameControl::BUTTON_MISC1 },
            { "BUTTON_PADDLE1",        LLGameControl::BUTTON_PADDLE1 },
            { "BUTTON_PADDLE2",        LLGameControl::BUTTON_PADDLE2 },
            { "BUTTON_PADDLE3",        LLGameControl::BUTTON_PADDLE3 },
            { "BUTTON_PADDLE4",        LLGameControl::BUTTON_PADDLE4 },
            { "BUTTON_TOUCHPAD",       LLGameControl::BUTTON_TOUCHPAD },
        };

        auto ait = s_axis_names.find(name);
        if (ait != s_axis_names.end())
        {
            return LLGameControl::InputChannel(LLGameControl::InputChannel::TYPE_AXIS, ait->second, 0);
        }
        auto bit = s_button_names.find(name);
        if (bit != s_button_names.end())
        {
            return LLGameControl::InputChannel(LLGameControl::InputChannel::TYPE_BUTTON, bit->second);
        }
        // Numeric fallback for the higher buttons (e.g. "BUTTON_21").
        if (LLStringUtil::startsWith(name, "BUTTON_"))
        {
            S32 index = atoi(name.substr(7).c_str());
            if (index > 0 && index < LLGameControl::NUM_BUTTONS)
            {
                return LLGameControl::InputChannel(LLGameControl::InputChannel::TYPE_BUTTON, (U8)index);
            }
        }
        return LLGameControl::InputChannel(); // isNone()
    }

    // Step-0 bridge (approach A): UI action label -> engine effect for the
    // Avatar/Mouselook/Captive modes.  Analog axis labels expand to a positive-half and
    // negative-half AGENT_CONTROL bit; when an axis is bound to the trigger pair the
    // per-axis binding half (see AxisActionBinding) selects which of these two bits a
    // given trigger drives.  Button labels expand to a single AGENT_CONTROL bit via
    // avatarButtonBridge(), except the one-shot commands in avatarMiscButtonBridge()
    // (below), which are non-flag actions carried via AgentActions::mMiscActionBits
    // and processed by LLAgent::applyExternalActions.
    // TODO: implement "Interact" action.
    struct AxisActionEffect { U32 posFlag; U32 negFlag; };

    const std::map<std::string, AxisActionEffect>& avatarAxisBridge()
    {
        // Note: g_innerState half-axes are pre-negated so LEFT/FORWARD/UP land in
        // the positive half (axis*2); see LLGameControllerManager::onAxis().
        static const std::map<std::string, AxisActionEffect> bridge = {
            { "Strafe left/right",    { AGENT_CONTROL_LEFT_POS,  AGENT_CONTROL_LEFT_NEG } },
            { "Advance forward/back", { AGENT_CONTROL_AT_POS,    AGENT_CONTROL_AT_NEG } },
            { "Turn left/right",      { AGENT_CONTROL_YAW_POS,   AGENT_CONTROL_YAW_NEG } },
            { "Look up/down",         { AGENT_CONTROL_PITCH_POS, AGENT_CONTROL_PITCH_NEG } },
            { "Fly up/down",          { AGENT_CONTROL_UP_POS,    AGENT_CONTROL_UP_NEG } },
        };
        return bridge;
    }

    const std::map<std::string, U32>& avatarButtonBridge()
    {
        static const std::map<std::string, U32> bridge = {
            { "Jump",            AGENT_CONTROL_UP_POS },
            { "Crouch",          AGENT_CONTROL_UP_NEG },
            { "Fly up",          AGENT_CONTROL_UP_POS },
            { "Fly down",        AGENT_CONTROL_UP_NEG },
            { "Advance forward", AGENT_CONTROL_AT_POS },
            { "Advance back",    AGENT_CONTROL_AT_NEG },
            { "Strafe left",     AGENT_CONTROL_LEFT_POS },
            { "Strafe right",    AGENT_CONTROL_LEFT_NEG },
            { "Turn left",       AGENT_CONTROL_YAW_POS },
            { "Turn right",      AGENT_CONTROL_YAW_NEG },
            { "Look up",         AGENT_CONTROL_PITCH_POS },
            { "Look down",       AGENT_CONTROL_PITCH_NEG },
            // HACK bits consumed by LLAgent::applyExternalActions for toggles.
            //{ "Toggle fly",      AGENT_CONTROL_FLY },          // HACK
            //{ "Toggle flycam",   AGENT_CONTROL_NUDGE_AT_NEG }, // HACK
            /*
            // Real protocol bits: LLAgent::applyExternalActions gates these on
            // avatar state (only sits down when standing on the ground, only stands
            // up when sitting) so holding the button while the action doesn't apply
            // is inert.
            { "Sit down",        AGENT_CONTROL_SIT_DOWN },
            { "Stand up",        AGENT_CONTROL_STAND_UP },
            */
        };
        return bridge;
    }

    // Avatar/Mouselook/Captive/Cursor-mode button label -> one-shot AvatarMiscAction bit.
    // These don't correspond to an AGENT_CONTROL_* flag, so they're kept in a bridge
    // separate from avatarButtonBridge() and edge-triggered (not-pressed ->
    // pressed) by computeAgentActions() into AgentActions::mMiscActionBits,
    // rather than OR'd every frame the button is held like a movement flag.
    const std::map<std::string, U32>& avatarMiscButtonBridge()
    {
        static const std::map<std::string, U32> bridge = {
            { "Toggle fly",          LLGameControl::AVATAR_ACTION_TOGGLE_FLY },
            { "Toggle sit",          LLGameControl::AVATAR_ACTION_TOGGLE_SIT },
            { "Toggle speak",        LLGameControl::AVATAR_ACTION_TOGGLE_SPEAK },
            { "Toggle flycam",       LLGameControl::AVATAR_ACTION_TOGGLE_FLYCAM },
            { "Toggle mouselook",    LLGameControl::AVATAR_ACTION_TOGGLE_MOUSELOOK },
            { "Toggle mouse cursor", LLGameControl::AVATAR_ACTION_TOGGLE_MOUSE_CURSOR },
            { "ESC",                 LLGameControl::AVATAR_ACTION_ESCAPE },
        };
        return bridge;
    }

    // Avatar/Mouselook/Captive-mode button label -> AvatarMouseButton bit.  Unlike
    // avatarMiscButtonBridge()'s one-shot commands, a simulated mouse button should
    // behave like the real thing (held down for as long as the bound button is),
    // so these are level-triggered every frame into AgentActions::mMouseButtonBits
    // -- mirroring avatarButtonBridge() rather than avatarMiscButtonBridge().
    const std::map<std::string, U32>& avatarMouseButtonBridge()
    {
        static const std::map<std::string, U32> bridge = {
            { "Mouse click left",  LLGameControl::AVATAR_MOUSE_BUTTON_LEFT },
            { "Mouse click right", LLGameControl::AVATAR_MOUSE_BUTTON_RIGHT },
        };
        return bridge;
    }

    // Avatar/Mouselook/Captive-mode button label -> full-deflection contribution to
    // the same zoom accumulator as the "Zoom +/-" axis (see computeAgentActions()).
    // Mirrors mouseCursorButtonBridge()'s "only override if stronger" pattern rather
    // than avatarButtonBridge()'s OR-into-mControlFlags, since zoom has no
    // AGENT_CONTROL_* bit of its own.
    const std::map<std::string, F32>& avatarZoomButtonBridge()
    {
        static const std::map<std::string, F32> bridge = {
            { "Zoom +", 1.f },
            { "Zoom -", -1.f },
        };
        return bridge;
    }

    // Avatar-mode button label -> full-deflection contribution to the same scroll
    // (camera distance) accumulator as the "Scroll +/-" axis, same pattern as
    // avatarZoomButtonBridge() above.
    const std::map<std::string, F32>& avatarScrollButtonBridge()
    {
        static const std::map<std::string, F32> bridge = {
            { "Scroll +", 1.f },
            { "Scroll -", -1.f },
        };
        return bridge;
    }

    // Cursor mode's digital (button) equivalent of "Mouse left/right"/"Mouse up/down":
    // a discrete alternative/addition to the analog stick for driving the on-screen
    // cursor, e.g. so the D-Pad can be rebound to nudge the cursor instead of moving
    // the avatar. Not part of Cursor mode's default button map (see cursor_buttons in
    // buildDefaultModeMappings()) -- purely opt-in via rebinding. A pressed button
    // contributes full deflection into computeAgentActions()'s mouse_dx/mouse_dy,
    // same "only override if stronger" pattern as Turn/Look's button contribution.
    struct MouseCursorButtonEffect { bool isX; F32 sign; };
    const std::map<std::string, MouseCursorButtonEffect>& mouseCursorButtonBridge()
    {
        static const std::map<std::string, MouseCursorButtonEffect> bridge = {
            { "Cursor up",    { false,  1.f } },
            { "Cursor down",  { false, -1.f } },
            { "Cursor left",  { true,  -1.f } },
            { "Cursor right", { true,   1.f } },
        };
        return bridge;
    }

    // GameControlData's ModeAxes packs the 5 avatar-movement axes in this
    // fixed order (LLGameControl::SemanticAxis), regardless of which physical inputs
    // are mapped.  This mirrors avatarAxisBridge()'s label set -- keep the two in sync
    // by hand, same as the other avatar*Bridge()s.
    const std::map<std::string, LLGameControl::SemanticAxis>& avatarSemanticAxisSlots()
    {
        static const std::map<std::string, LLGameControl::SemanticAxis> bridge = {
            { "Strafe left/right",    LLGameControl::SEMANTIC_AXIS_STRAFE },
            { "Advance forward/back", LLGameControl::SEMANTIC_AXIS_ADVANCE },
            { "Turn left/right",      LLGameControl::SEMANTIC_AXIS_TURN },
            { "Look up/down",         LLGameControl::SEMANTIC_AXIS_LOOK },
            { "Fly up/down",          LLGameControl::SEMANTIC_AXIS_RISE },
        };
        return bridge;
    }

    // Digital (button) equivalents of the same 5 axes -- mirrors avatarButtonBridge()'s
    // movement-action label set, adding the semantic slot + sign each one drives.  A
    // pressed button contributes full deflection (+/-32767) to its slot, same as
    // computeAgentActions() does for Turn/Look -- *and* also sets its own bit in
    // ModeButtons (see computeSemanticState()), unlike an analog stick tilt of the
    // same axis, which only ever shows up in ModeAxes.
    struct SemanticButtonAxisEffect { LLGameControl::SemanticAxis slot; F32 sign; };
    const std::map<std::string, SemanticButtonAxisEffect>& avatarSemanticButtonAxisSlots()
    {
        static const std::map<std::string, SemanticButtonAxisEffect> bridge = {
            { "Strafe left",     { LLGameControl::SEMANTIC_AXIS_STRAFE,  1.f } },
            { "Strafe right",    { LLGameControl::SEMANTIC_AXIS_STRAFE, -1.f } },
            { "Advance forward", { LLGameControl::SEMANTIC_AXIS_ADVANCE, 1.f } },
            { "Advance back",    { LLGameControl::SEMANTIC_AXIS_ADVANCE,-1.f } },
            { "Turn left",       { LLGameControl::SEMANTIC_AXIS_TURN,    1.f } },
            { "Turn right",      { LLGameControl::SEMANTIC_AXIS_TURN,   -1.f } },
            { "Look up",         { LLGameControl::SEMANTIC_AXIS_LOOK,    1.f } },
            { "Look down",       { LLGameControl::SEMANTIC_AXIS_LOOK,   -1.f } },
            { "Jump",            { LLGameControl::SEMANTIC_AXIS_RISE,    1.f } },
            { "Crouch",          { LLGameControl::SEMANTIC_AXIS_RISE,   -1.f } },
            { "Fly up",          { LLGameControl::SEMANTIC_AXIS_RISE,    1.f } },
            { "Fly down",        { LLGameControl::SEMANTIC_AXIS_RISE,   -1.f } },
        };
        return bridge;
    }

    // Cursor mode's ModeAxes slots 0-1 (CURSOR_DX/CURSOR_DY): reuses SemanticAxis's
    // STRAFE/ADVANCE slots purely as storage, but they carry "Mouse left/right"/"Mouse
    // up/down" (on-screen cursor movement). Slots 2-5 carry cursor position, filled
    // separately in computeSemanticState() from setMouseCursorPosition().
    const std::map<std::string, LLGameControl::SemanticAxis>& cursorSemanticAxisSlots()
    {
        static const std::map<std::string, LLGameControl::SemanticAxis> bridge = {
            { "Mouse left/right", LLGameControl::SEMANTIC_AXIS_STRAFE },
            { "Mouse up/down",    LLGameControl::SEMANTIC_AXIS_ADVANCE },
        };
        return bridge;
    }

    // Is 'label' one of Cursor mode's mouse-cursor-emulation actions -- the only
    // Cursor-mode actions allowed to steal a physical input away from FlyCam's own
    // mapping when FlyCam is concurrently engaged (see
    // LLGameControllerManager::rebuildActionLookup()). Reuses the existing bridge
    // tables that already enumerate these action labels rather than duplicating
    // the literal strings.
    bool isMouseCursorAxisAction(const std::string& label)
    {
        return cursorSemanticAxisSlots().count(label) > 0; // "Mouse left/right"/"Mouse up/down"
    }
    bool isMouseCursorButtonAction(const std::string& label)
    {
        // "Mouse click left/right" (avatarMouseButtonBridge) and the digital
        // "Cursor up/down/left/right" equivalent (mouseCursorButtonBridge).
        return avatarMouseButtonBridge().count(label) > 0 || mouseCursorButtonBridge().count(label) > 0;
    }

    // Defensive-repair helpers for stale/renamed axis-action keys in saved settings
    // (e.g. a pre-merge "Rise up").  Defined below, after the flycam bridge.
    //   isKnownAnalogAxisAction - is 'label' a real axis action for this mode?
    //   defaultAxisActionForInput - which action owns 'input' in the built-in defaults?
    bool isKnownAnalogAxisAction(LLGameControl::AgentControlMode mode, const std::string& label);
    std::string defaultAxisActionForInput(LLGameControl::AgentControlMode mode, const std::string& input);
} // namespace

void LLGameControllerManager::applyAxisMappings(LLGameControl::AgentControlMode mode, const LLSD& axes)
{
    const std::string& mode_name = modeToString(mode);

    // Invert ModeMappings[mode][Axes] (action label -> input name) into
    // canonical input index -> action binding.  Last binding wins on collision.
    for (auto it = axes.beginMap(); it != axes.endMap(); ++it)
    {
        const std::string& action = it->first;
        std::string input = it->second.asString();

        // Defensively handle stale/renamed action keys (e.g. a pre-merge "Rise up"
        // left in saved settings).  If the key isn't a valid axis action for this mode,
        // reassign its input to the action that owns that input by default -- unless
        // that default action is already mapped, in which case drop the stale key
        // (treat as None).  This only sanitizes the in-memory lookup; the stored
        // settings are left untouched (they'll be fixed if/when the user edits them).
        std::string bound_action = action;
        if (!isKnownAnalogAxisAction(mode, action))
        {
            std::string default_action = defaultAxisActionForInput(mode, input);
            if (default_action.empty() || axes.has(default_action))
            {
                continue; // no free default owner for this input: treat as None
            }
            bound_action = default_action;
        }

        bool invert = LLGameControl::getAxisInvert(mode_name, bound_action);

        if (input == INPUT_AXIS_TRIGGERS)
        {
            // The trigger pair is one bidirectional axis: the left trigger feeds the
            // action's negative side, the right trigger its positive side.  (SL's
            // positive sense is left/forward/up and, for yaw, counter-clockwise per
            // the right-hand rule, so e.g. the right trigger turns left by default;
            // invert the trigger axes in Device Options to reverse that.)
            mAxisActionBindings[LLGameControl::AXIS_LEFT_TRIGGER]  = { bound_action, HALF_NEGATIVE, invert };
            mAxisActionBindings[LLGameControl::AXIS_RIGHT_TRIGGER] = { bound_action, HALF_POSITIVE, invert };
            continue;
        }
        LLGameControl::InputChannel channel = channelFromInputName(input);
        if (channel.isAxis() && channel.mIndex < LLGameControl::NUM_AXES)
        {
            mAxisActionBindings[channel.mIndex] = { bound_action, HALF_FULL, invert };
        }
    }
}

void LLGameControllerManager::applyButtonMappings(const LLSD& buttons)
{
    for (auto it = buttons.beginMap(); it != buttons.endMap(); ++it)
    {
        LLGameControl::InputChannel channel = channelFromInputName(it->second.asString());
        if (channel.isButton() && channel.mIndex < LLGameControl::NUM_BUTTONS)
        {
            mButtonActionLabels[channel.mIndex] = it->first;
        }
    }
}

void LLGameControllerManager::rebuildActionLookup(bool force)
{
    LLGameControl::AgentControlMode mode = g_agentControlMode;

    // Cursor mode with FlyCam concurrently engaged underneath (see
    // LLAgent::updateGameControlMode()/setFlycamEngaged()) is a merge of two modes'
    // mappings rather than a plain per-mode lookup -- see below.
    bool cursor_over_flycam = (mode == LLGameControl::CONTROL_MODE_CURSOR) && g_flycamEngaged;

    if (!force && mode == mLookupMode && cursor_over_flycam == mLookupCursorOverFlycam
        && !mAxisActionBindings.empty())
    {
        return; // already current
    }
    mLookupMode = mode;
    mLookupCursorOverFlycam = cursor_over_flycam;
    mAxisActionBindings.assign(LLGameControl::NUM_AXES, AxisActionBinding());
    mButtonActionLabels.assign(LLGameControl::NUM_BUTTONS, std::string());

    if (cursor_over_flycam)
    {
        // Base layer: FlyCam mode's own configured axes/buttons (Truck/Dolly/Pan/
        // Tilt/Boom/Roll/Zoom/Reset/...), so whatever physical inputs FlyCam already
        // owns keep driving the camera exactly as they do in plain FlyCam mode.
        applyAxisMappings(LLGameControl::CONTROL_MODE_FLYCAM,
                           LLGameControl::getModeMapping(GC_MODE_FLYCAM, GC_AXES));
        applyButtonMappings(LLGameControl::getModeMapping(GC_MODE_FLYCAM, GC_BUTTONS));

        // Overlay: only Cursor mode's own mouse-cursor-emulation actions (the on-
        // screen cursor movement axes, simulated clicks, and the digital cursor-move
        // buttons), so those -- and only those -- win any physical-input collision
        // with the FlyCam base above (e.g. the default left stick: FlyCam's
        // Truck/Dolly underneath, Cursor's Mouse left/right / up/down on top). Every
        // other Cursor-mode action (Turn/Look/Fly/Jump/Strafe/...) is intentionally
        // dropped here: it must not steal an input away from FlyCam's own mapping.
        LLSD cursor_axes = LLGameControl::getModeMapping(GC_MODE_CURSOR, GC_AXES);
        LLSD mouse_axes;
        for (auto it = cursor_axes.beginMap(); it != cursor_axes.endMap(); ++it)
        {
            if (isMouseCursorAxisAction(it->first))
            {
                mouse_axes[it->first] = it->second;
            }
        }
        applyAxisMappings(LLGameControl::CONTROL_MODE_CURSOR, mouse_axes);

        LLSD cursor_buttons = LLGameControl::getModeMapping(GC_MODE_CURSOR, GC_BUTTONS);
        LLSD mouse_buttons;
        for (auto it = cursor_buttons.beginMap(); it != cursor_buttons.endMap(); ++it)
        {
            if (isMouseCursorButtonAction(it->first))
            {
                mouse_buttons[it->first] = it->second;
            }
        }
        applyButtonMappings(mouse_buttons);
        return;
    }

    const std::string& mode_name = modeToString(mode);
    if (mode_name.empty())
    {
        return; // CONTROL_MODE_NONE has no mappings
    }
    applyAxisMappings(mode, LLGameControl::getModeMapping(mode_name, GC_AXES));
    applyButtonMappings(LLGameControl::getModeMapping(mode_name, GC_BUTTONS));
}

LLGameControl::AgentActions LLGameControllerManager::computeAgentActions()
{
    // Ensure the lookup matches the active mode (cheap no-op when up to date).
    rebuildActionLookup();

    // Threshold matching LLGameControlTranslator's ON/OFF zone for analog->digital.
    constexpr U16 AXIS_THRESHOLD = 32768 / 8;

    LLGameControl::AgentActions result;

    // step through the axis mappings and calculate the combined contribution to various
    // action directions
    const auto& axis_bridge = avatarAxisBridge();
    S32 movement_magnitude = 0;
    S32 yaw_value = 0;
    S32 pitch_value = 0;
    S32 mouse_dx = 0;
    S32 mouse_dy = 0;
    S32 zoom_value = 0;
    S32 scroll_value = 0;
    for (U8 axis = 0; axis < LLGameControl::NUM_AXES; ++axis)
    {
        const AxisActionBinding& binding = mAxisActionBindings[axis];
        if (binding.label.empty())
        {
            continue;
        }

        // "Mouse left/right"/"Mouse up/down" (Cursor mode only) drive the on-screen
        // cursor rather than an AGENT_CONTROL_* flag, so they're captured here
        // separately from avatarAxisBridge() below.
        bool is_mouse_x = binding.label == "Mouse left/right";
        bool is_mouse_y = binding.label == "Mouse up/down";
        if (is_mouse_x || is_mouse_y)
        {
            S32 deflection = (S32)g_innerState.mAxes[axis * 2] - (S32)g_innerState.mAxes[axis * 2 + 1];
            S32 value = binding.half == HALF_NEGATIVE ? -deflection : deflection;
            if (binding.invert)
            {
                value = -value;
            }
            S32& mouse_axis_value = is_mouse_x ? mouse_dx : mouse_dy;
            if (std::abs(value) > std::abs(mouse_axis_value))
            {
                mouse_axis_value = value;
            }
            continue;
        }

        // "Zoom +/-" (Avatar/Mouselook/Captive only) drives the camera zoom rate
        // rather than an AGENT_CONTROL_* bit, so it's captured here separately from
        // avatarAxisBridge() below, same reasoning as the mouse-cursor axes above.
        if (binding.label == "Zoom +/-")
        {
            S32 deflection = (S32)g_innerState.mAxes[axis * 2] - (S32)g_innerState.mAxes[axis * 2 + 1];
            S32 value = binding.half == HALF_NEGATIVE ? -deflection : deflection;
            if (binding.invert)
            {
                value = -value;
            }
            if (std::abs(value) > std::abs(zoom_value))
            {
                zoom_value = value;
            }
            continue;
        }

        // "Scroll +/-" drives the camera's distance from the avatar, captured
        // separately for the same reason as "Zoom +/-" above.
        if (binding.label == "Scroll +/-")
        {
            S32 deflection = (S32)g_innerState.mAxes[axis * 2] - (S32)g_innerState.mAxes[axis * 2 + 1];
            S32 value = binding.half == HALF_NEGATIVE ? -deflection : deflection;
            if (binding.invert)
            {
                value = -value;
            }
            if (std::abs(value) > std::abs(scroll_value))
            {
                scroll_value = value;
            }
            continue;
        }

        auto it = axis_bridge.find(binding.label);
        if (it == axis_bridge.end())
        {
            continue;
        }

        // Axes: work from each canonical axis' signed deflection (positive half at
        // axis*2 minus negative half at axis*2+1). Using the deflection rather than a
        // single half makes the Device Options per-axis Invert option work for triggers
        // too: inverting there moves the magnitude into the other half and flips the
        // sign.  A trigger half (HALF_NEGATIVE = left, HALF_POSITIVE = right) applies
        // its side's polarity; a full axis (HALF_FULL) uses the deflection directly.
        // binding.invert (the per-mode, per-action Invert flag) is then applied on top.
        S32 deflection = (S32)g_innerState.mAxes[axis * 2] - (S32)g_innerState.mAxes[axis * 2 + 1];

        S32 value = binding.half == HALF_NEGATIVE ? -deflection : deflection;
        if (binding.invert)
        {
            value = -value;
        }
        if (value > AXIS_THRESHOLD)
        {
            result.mControlFlags |= it->second.posFlag;
        }
        if (value < -(S32)AXIS_THRESHOLD)
        {
            result.mControlFlags |= it->second.negFlag;
        }
        if (binding.label == "Strafe left/right" || binding.label == "Advance forward/back")
        {
            // Largest deflection seen on a ground-movement axis (Strafe/Advance) this frame,
            // drives the analog "is running" hysteresis.
            movement_magnitude = std::max(movement_magnitude, std::abs(value));
        }
        else if (binding.label == "Turn left/right" && std::abs(value) > std::abs(yaw_value))
        {
            yaw_value = value;
        }
        else if (binding.label == "Look up/down" && std::abs(value) > std::abs(pitch_value))
        {
            pitch_value = value;
        }
    }

    // Analog "is running" hysteresis: engage once a movement axis is pushed past
    // 90% of full deflection, release once every movement axis drops back below
    // 70%.  The dead zone between the two thresholds avoids flicker right at the
    // boundary.
    constexpr F32 RUN_ENGAGE_FRACTION = 0.9f;
    constexpr F32 RUN_RELEASE_FRACTION = 0.7f;
    F32 movement_fraction = (F32)movement_magnitude / 32767.f;
    if (movement_fraction > RUN_ENGAGE_FRACTION)
    {
        mIsAnalogRunning = true;
    }
    else if (movement_fraction < RUN_RELEASE_FRACTION)
    {
        mIsAnalogRunning = false;
    }

    // Each pressed button contributes its bound label's action.
    // Most labels in avatarButtonBridge() are level-triggered (held == asserted),
    // matching how the movement bits work, and OR their AGENT_CONTROL_* bit
    // into mControlFlags every frame they're held.
    //
    // Simulated mouse buttons in avatarMouseButtonBridge() are likewise
    // level-triggered, OR'd into mMouseButtonBits every frame they're held,
    // so a held bound button holds the mouse button down (e.g. for click-drag)
    // LLAgent::applyExternalActions diffs mMouseButtonBits against its own
    // previous-frame value to find the press/release edges.
    //
    // One-shot *commands* (avatarMiscButtonBridge(), plus "Sit down"/"Stand up")
    // should instead fire once per physical press -- for those, only the not-pressed
    // -> pressed edge counts.  Edge state is tracked per physical button via
    // g_innerState.mPrevButtons (maintained every frame by accumulateInternalState()'s
    // storePrevious(), which runs before this), not on the resulting bit, since
    // the same held button can flip which of these labels it's bound to across a
    // single frame boundary (sitting flips the active mode Avatar -> Captive);
    // from the new bit's own history that would otherwise look like a fresh press.

    const auto& button_bridge = avatarButtonBridge();
    const auto& mouse_button_bridge = avatarMouseButtonBridge();
    const auto& misc_button_bridge = avatarMiscButtonBridge();
    const auto& mouse_cursor_button_bridge = mouseCursorButtonBridge();
    const auto& zoom_button_bridge = avatarZoomButtonBridge();
    const auto& scroll_button_bridge = avatarScrollButtonBridge();
    U32 pressed_edges = g_innerState.mButtons & ~g_innerState.mPrevButtons;
    for (U8 btn = 0; btn < LLGameControl::NUM_BUTTONS; ++btn)
    {
        if (!(g_innerState.mButtons & (1U << btn)))
        {
            continue;
        }
        const std::string& label = mButtonActionLabels[btn];
        if (label.empty())
        {
            continue;
        }
        if ((label == "Sit down" || label == "Stand up") && !(pressed_edges & (1U << btn)))
        {
            continue;
        }
        auto it = button_bridge.find(label);
        if (it != button_bridge.end())
        {
            // this action corresponds to AGENT_CONTROL_* and sets a bit in mControlFlags
            result.mControlFlags |= it->second;

            // but we also want to compute contribution modulation so
            // button input can be reasonably combined with axis input
            if (label == "Turn left" && 32767 > std::abs(yaw_value))
            {
                yaw_value = 32767;
            }
            else if (label == "Turn right" && 32767 > std::abs(yaw_value))
            {
                yaw_value = -32767;
            }
            else if (label == "Look up" && 32767 > std::abs(pitch_value))
            {
                pitch_value = 32767;
            }
            else if (label == "Look down" && 32767 > std::abs(pitch_value))
            {
                pitch_value = -32767;
            }
            continue;
        }
        auto bit = mouse_button_bridge.find(label);
        if (bit != mouse_button_bridge.end())
        {
            // level-triggered: held for as long as the bound button is
            result.mMouseButtonBits |= bit->second;
            continue;
        }
        auto cursor_it = mouse_cursor_button_bridge.find(label);
        if (cursor_it != mouse_cursor_button_bridge.end())
        {
            S32 full = (S32)(cursor_it->second.sign * 32767.f);
            S32& mouse_axis_value = cursor_it->second.isX ? mouse_dx : mouse_dy;
            if (std::abs(full) > std::abs(mouse_axis_value))
            {
                mouse_axis_value = full;
            }
            continue;
        }
        auto zoom_it = zoom_button_bridge.find(label);
        if (zoom_it != zoom_button_bridge.end())
        {
            S32 full = (S32)(zoom_it->second * 32767.f);
            if (std::abs(full) > std::abs(zoom_value))
            {
                zoom_value = full;
            }
            continue;
        }
        auto scroll_it = scroll_button_bridge.find(label);
        if (scroll_it != scroll_button_bridge.end())
        {
            S32 full = (S32)(scroll_it->second * 32767.f);
            if (std::abs(full) > std::abs(scroll_value))
            {
                scroll_value = full;
            }
            continue;
        }
        auto mit = misc_button_bridge.find(label);
        if (mit != misc_button_bridge.end() && (pressed_edges & (1U << btn)))
        {
            result.mMiscActionBits |= mit->second;
        }
    }

    result.mIsRunning = mIsAnalogRunning;

    result.mYawAmplitude = std::clamp((F32)yaw_value / 32767.f, -1.f, 1.f);
    result.mPitchAmplitude = std::clamp((F32)pitch_value / 32767.f, -1.f, 1.f);
    result.mMouseCursorDX = std::clamp((F32)mouse_dx / 32767.f, -1.f, 1.f);
    result.mMouseCursorDY = std::clamp((F32)mouse_dy / 32767.f, -1.f, 1.f);
    result.mZoomAmplitude = std::clamp((F32)zoom_value / 32767.f, -1.f, 1.f);
    result.mScrollAmplitude = std::clamp((F32)scroll_value / 32767.f, -1.f, 1.f);

    return result;
}

namespace
{
    // Flycam channel packing order is defined by LLGameControl::FlycamChannel
    // (shared with LLAgent::updateFlycam()).
    struct FlycamAxisEffect { U8 channel; F32 polarity; };

    // FlyCam-mode axis label -> flycam channel + polarity applied to the axis'
    // signed value (positive half minus negative half).  "Fly up/down" bound to the
    // trigger pair yields the tied-trigger RISE behavior: the right trigger (positive
    // half) rises, the left trigger (negative half) drops.
    const std::map<std::string, FlycamAxisEffect>& flycamAxisBridge()
    {
        static const std::map<std::string, FlycamAxisEffect> bridge = {
            { "Truck left/right",   { LLGameControl::FLYCAM_TRUCK,    1.f } },
            { "Dolly forward/back", { LLGameControl::FLYCAM_DOLLY,    1.f } },
            { "Tilt up/down",       { LLGameControl::FLYCAM_TILT,     1.f } },
            { "Pan left/right",     { LLGameControl::FLYCAM_PAN,      1.f } },
            { "Boom up/down",       { LLGameControl::FLYCAM_BOOM,     1.f } },
            { "Roll CCW/CW",        { LLGameControl::FLYCAM_ROLL,     1.f } },
            { "Zoom in/out",        { LLGameControl::FLYCAM_ZOOM,     1.f } },
        };
        return bridge;
    }

    // FlyCam-mode button label -> flycam channel + full-deflection contribution.
    // A gamepad has no free axis for roll (all six are used for translate/look),
    // so roll is driven by the shoulder buttons by default; the dpad likewise
    // provides digital dolly/pan.
    const std::map<std::string, FlycamAxisEffect>& flycamButtonBridge()
    {
        static const std::map<std::string, FlycamAxisEffect> bridge = {
            { "Truck left",     { LLGameControl::FLYCAM_TRUCK,   1.f } },
            { "Truck right",    { LLGameControl::FLYCAM_TRUCK,  -1.f } },
            { "Dolly forward",  { LLGameControl::FLYCAM_DOLLY,   1.f } },
            { "Dolly back",     { LLGameControl::FLYCAM_DOLLY,  -1.f } },
            { "Pan left",       { LLGameControl::FLYCAM_PAN,     1.f } },
            { "Pan right",      { LLGameControl::FLYCAM_PAN,    -1.f } },
            { "Tilt up",        { LLGameControl::FLYCAM_TILT,    1.f } },
            { "Tilt down",      { LLGameControl::FLYCAM_TILT,   -1.f } },
            { "Boom up",        { LLGameControl::FLYCAM_BOOM,    1.f } },
            { "Boom down",      { LLGameControl::FLYCAM_BOOM,   -1.f } },
            { "Roll CCW",       { LLGameControl::FLYCAM_ROLL,    1.f } },
            { "Roll CW",        { LLGameControl::FLYCAM_ROLL,   -1.f } },
            { "Zoom in",        { LLGameControl::FLYCAM_ZOOM,    1.f } },
            { "Zoom out",       { LLGameControl::FLYCAM_ZOOM,   -1.f } },
        };
        return bridge;
    }

    // FlyCam-mode button label -> one-shot FlycamMiscAction bit.  These are
    // discrete commands rather than per-frame DOF contributions, so they're
    // kept in a bridge separate from flycamButtonBridge() and edge-triggered
    // (not-pressed -> pressed) by getFlycamInputs() into its misc_actions_out
    // bitmask, mirroring avatarMiscButtonBridge()/mMiscActionBits above.
    const std::map<std::string, U32>& flycamMiscButtonBridge()
    {
        static const std::map<std::string, U32> bridge = {
            { "Unroll", LLGameControl::FLYCAM_ACTION_UNROLL },
            { "ESC",    LLGameControl::FLYCAM_ACTION_ESCAPE },
        };
        return bridge;
    }

    // FlyCam-mode button label -> level-triggered FlycamModifier bit. Unlike
    // flycamMiscButtonBridge()'s one-shot commands, these are asserted every
    // frame the bound button is held down, mirroring the plain (non-edge)
    // button-held check flycamButtonBridge() itself uses.
    const std::map<std::string, U32>& flycamModifierButtonBridge()
    {
        static const std::map<std::string, U32> bridge = {
            { "Orbit", LLGameControl::FLYCAM_MODIFIER_ORBIT },
        };
        return bridge;
    }

    // Per-mode ModeButtons slot table: default-mapped action label -> semantic slot
    // (the canonical Button index 'mode's DEFAULT mapping assigns that action), e.g.
    // "Crouch" -> 1 (BUTTON_EAST) for Avatar mode. This is derived solely from the
    // DEFAULT mapping (buildDefaultModeMappings()), so it stays fixed no matter how
    // the user remaps buttons in Preferences: whichever physical button "Crouch" is
    // currently bound to, pressing it must still set the same ModeButtons bit (see
    // message_template.msg's GameControlData doc -- "a ModeButtons bit index is
    // always identical to the canonical Button index to which it is mapped by
    // default, no matter how it is actually mapped"). Actions the default mapping
    // leaves unbound, and CONTROL_MODE_NONE (which has no ModeButtons concept at
    // all), are simply absent from the map.
    const std::map<std::string, U8>& getDefaultButtonSemanticSlots(LLGameControl::AgentControlMode mode)
    {
        static std::map<LLGameControl::AgentControlMode, std::map<std::string, U8>> cache;
        auto found = cache.find(mode);
        if (found != cache.end())
        {
            return found->second;
        }

        std::map<std::string, U8> table;
        const std::string& mode_name = modeToString(mode);
        if (!mode_name.empty())
        {
            LLSD default_buttons = buildDefaultModeMappings()[mode_name][GC_BUTTONS];
            for (auto it = default_buttons.beginMap(); it != default_buttons.endMap(); ++it)
            {
                LLGameControl::InputChannel channel = channelFromInputName(it->second.asString());
                if (channel.isButton() && channel.mIndex < LLGameControl::NUM_BUTTONS)
                {
                    table[it->first] = channel.mIndex;
                }
            }
        }

        return cache.emplace(mode, std::move(table)).first->second;
    }

    // (Declared above, before rebuildActionLookup.)  The axis bridges are the complete
    // set of valid axis actions per mode, so bridge membership is the authoritative
    // "is this a real axis action" test.
    bool isKnownAnalogAxisAction(LLGameControl::AgentControlMode mode, const std::string& label)
    {
        if (mode == LLGameControl::CONTROL_MODE_FLYCAM)
        {
            return flycamAxisBridge().count(label) > 0;
        }
        if (mode == LLGameControl::CONTROL_MODE_CURSOR)
        {
            // Shares the avatar axis actions (Turn/Look/Fly, plus Strafe/Advance if the
            // user re-binds them) and adds the two cursor-movement axes.
            return avatarAxisBridge().count(label) > 0
                || label == "Mouse left/right" || label == "Mouse up/down";
        }
        // Avatar, Mouselook, and Captive share the avatar axis actions,
        // plus "Zoom +/-" (camera FOV zoom rate) and "Scroll +/-" (camera
        // distance); see computeAgentActions().
        return avatarAxisBridge().count(label) > 0 || label == "Zoom +/-" || label == "Scroll +/-";
    }

    std::string defaultAxisActionForInput(LLGameControl::AgentControlMode mode, const std::string& input)
    {
        const std::string& mode_name = modeToString(mode);
        if (mode_name.empty())
        {
            return LLStringUtil::null;
        }
        LLSD axes = buildDefaultModeMappings()[mode_name][GC_AXES];
        for (auto it = axes.beginMap(); it != axes.endMap(); ++it)
        {
            if (it->second.asString() == input)
            {
                return it->first;
            }
        }
        return LLStringUtil::null;
    }
}

// Fills in state.mActionMode/mSemanticAxes/mSemanticButtons (the AgentData.ActionMode/
// ModeAxes/ModeButtons blocks of GameControlData) from the current
// controller + keyboard state and the active mode's *live* action mapping
// (mAxisActionBindings/mButtonActionLabels), mirroring computeAgentActions()'s
// per-axis/per-button loops but emitting signed magnitudes / renumbered indices
// instead of AGENT_CONTROL_*/FlycamChannel bits, and packed in whichever mode-specific
// slot order applies (SemanticAxis for Avatar/Mouselook/Captive/Mouse, FlycamChannel for
// FlyCam; see LLGameControl::NUM_SEMANTIC_SLOTS/numSemanticAxesForMode()).
void LLGameControllerManager::computeSemanticState(LLGameControl::ServerState& state)
{
    rebuildActionLookup();

    // AgentData.ActionMode: resend immediately on change, same as axes/buttons below.
    U8 old_mode = state.mActionMode;
    U8 new_mode = (U8)g_agentControlMode;
    state.mPrevActionMode = old_mode;
    state.mActionMode = new_mode;
    if (old_mode != new_mode)
    {
        scheduleImmediateResend();
    }

    S32 semantic_values[LLGameControl::NUM_SEMANTIC_SLOTS] = { 0 };
    U32 new_semantic_buttons = 0;

    if (g_agentControlMode == LLGameControl::CONTROL_MODE_AVATAR
        || g_agentControlMode == LLGameControl::CONTROL_MODE_MOUSELOOK
        || g_agentControlMode == LLGameControl::CONTROL_MODE_CAPTIVE
        || g_agentControlMode == LLGameControl::CONTROL_MODE_CURSOR)
    {
        // In Cursor mode the STRAFE/ADVANCE wire slots carry "Mouse left/right"/"Mouse
        // up/down" (cursor movement) instead of Strafe/Advance -- see
        // cursorSemanticAxisSlots(). Slots 2-5 (Turn/Look in every other mode) instead
        // carry cursor position, filled in below.
        bool is_cursor_mode = (g_agentControlMode == LLGameControl::CONTROL_MODE_CURSOR);

        const auto& axis_slots = is_cursor_mode ? cursorSemanticAxisSlots() : avatarSemanticAxisSlots();
        for (U8 axis = 0; axis < LLGameControl::NUM_AXES; ++axis)
        {
            const AxisActionBinding& binding = mAxisActionBindings[axis];
            if (binding.label.empty())
            {
                continue;
            }
            auto it = axis_slots.find(binding.label);
            if (it == axis_slots.end())
            {
                continue;
            }

            // Same signed-deflection calculation as computeAgentActions(): positive
            // half minus negative half, trigger-half selection, then per-action invert.
            S32 deflection = (S32)g_innerState.mAxes[axis * 2] - (S32)g_innerState.mAxes[axis * 2 + 1];
            S32 value = binding.half == HALF_NEGATIVE ? -deflection : deflection;
            if (binding.invert)
            {
                value = -value;
            }
            U8 slot = it->second;
            if (std::abs(value) > std::abs(semantic_values[slot]))
            {
                semantic_values[slot] = value;
            }
        }

        if (!is_cursor_mode)
        {
            // Movement buttons (real controller only -- keyboard's contribution to these
            // same actions is folded in below via mExternalActionFlags.
            const auto& button_axis_slots = avatarSemanticButtonAxisSlots();
            for (U8 btn = 0; btn < LLGameControl::NUM_BUTTONS; ++btn)
            {
                if (!(g_innerState.mButtons & (1U << btn)))
                {
                    continue;
                }
                const std::string& label = mButtonActionLabels[btn];
                if (label.empty())
                {
                    continue;
                }
                auto it = button_axis_slots.find(label);
                if (it == button_axis_slots.end())
                {
                    continue;
                }
                S32 full = (S32)(it->second.sign * 32767.f);
                if (std::abs(full) > std::abs(semantic_values[it->second.slot]))
                {
                    semantic_values[it->second.slot] = full;
                }
            }

            // Keyboard-only contribution: setExternalInput()'s AGENT_CONTROL_* bits map
            // directly onto the TURN/LOOK/RISE/STRAFE/ADVANCE semantic slots (YAW->TURN,
            // PITCH->LOOK, UP->RISE, LEFT->STRAFE, AT->ADVANCE). Summed on top of the
            // controller-only value above, mirroring how accumulateFinalState() sums
            // keyboard + controller for the raw axes, so a keyboard-only user still
            // produces meaningful ModeAxes.
            static const struct { U32 posFlag; U32 negFlag; LLGameControl::SemanticAxis slot; } KEY_AXIS_BITS[] = {
                { AGENT_CONTROL_YAW_POS,   AGENT_CONTROL_YAW_NEG,   LLGameControl::SEMANTIC_AXIS_TURN },
                { AGENT_CONTROL_PITCH_POS, AGENT_CONTROL_PITCH_NEG, LLGameControl::SEMANTIC_AXIS_LOOK },
                { AGENT_CONTROL_UP_POS,    AGENT_CONTROL_UP_NEG,    LLGameControl::SEMANTIC_AXIS_RISE },
                { AGENT_CONTROL_LEFT_POS,  AGENT_CONTROL_LEFT_NEG,  LLGameControl::SEMANTIC_AXIS_STRAFE },
                { AGENT_CONTROL_AT_POS,    AGENT_CONTROL_AT_NEG,    LLGameControl::SEMANTIC_AXIS_ADVANCE },
            };
            const S32 key_magnitude = mExternalIsRunning ? 32767 : 32767 / 2;
            for (const auto& bit : KEY_AXIS_BITS)
            {
                S32 kb_value = 0;
                if (mExternalActionFlags & bit.posFlag)
                {
                    kb_value += key_magnitude;
                }
                if (mExternalActionFlags & bit.negFlag)
                {
                    kb_value -= key_magnitude;
                }
                semantic_values[bit.slot] += kb_value;
            }
        }
        else
        {
            // CURSOR_PX/PY/NX/NY (slots 2-5): the actual on-screen cursor position
            // within the rect available to a gamepad-driven cursor, fed in externally
            // via setMouseCursorPosition() since this module has no notion of window
            // geometry -- unlike every other semantic axis, these don't come from any
            // bound controller/keyboard input at all.
            S32 px = std::clamp(mMouseCursorPixelX, 0, mMouseCursorRectWidth);
            S32 py = std::clamp(mMouseCursorPixelY, 0, mMouseCursorRectHeight);
            semantic_values[2] = px;
            semantic_values[3] = py;
            // NX/NY: [0.0, 1.0] normalized position mapped onto the S16 wire range,
            // rounded to nearest and clamped to 32767 (S16_MAX -- 1.0 would otherwise
            // map to the unrepresentable 32768).
            semantic_values[4] = mMouseCursorRectWidth > 0
                ? std::clamp((px * 32767 + mMouseCursorRectWidth / 2) / mMouseCursorRectWidth, 0, 32767)
                : 0;
            semantic_values[5] = mMouseCursorRectHeight > 0
                ? std::clamp((py * 32767 + mMouseCursorRectHeight / 2) / mMouseCursorRectHeight, 0, 32767)
                : 0;
        }
    }
    else if (g_agentControlMode == LLGameControl::CONTROL_MODE_FLYCAM)
    {
        // No keyboard-driven path to FlyCam's channels exists in this codebase (FlyCam
        // motion is only ever produced by a real controller, via getFlycamInputs()),
        // so this is controller-only -- same scope FlyCam has always had.
        const auto& axis_slots = flycamAxisBridge();
        for (U8 axis = 0; axis < LLGameControl::NUM_AXES; ++axis)
        {
            const AxisActionBinding& binding = mAxisActionBindings[axis];
            if (binding.label.empty())
            {
                continue;
            }
            auto it = axis_slots.find(binding.label);
            if (it == axis_slots.end())
            {
                continue;
            }
            S32 deflection = (S32)g_innerState.mAxes[axis * 2] - (S32)g_innerState.mAxes[axis * 2 + 1];
            S32 value = binding.half == HALF_NEGATIVE ? -deflection : deflection;
            if (binding.invert)
            {
                value = -value;
            }
            S32 signed_value = (S32)(it->second.polarity * (F32)value);
            U8 slot = it->second.channel;
            if (std::abs(signed_value) > std::abs(semantic_values[slot]))
            {
                semantic_values[slot] = signed_value;
            }
        }

        const auto& button_axis_slots = flycamButtonBridge();
        for (U8 btn = 0; btn < LLGameControl::NUM_BUTTONS; ++btn)
        {
            if (!(g_innerState.mButtons & (1U << btn)))
            {
                continue;
            }
            const std::string& label = mButtonActionLabels[btn];
            if (label.empty())
            {
                continue;
            }
            auto it = button_axis_slots.find(label);
            if (it == button_axis_slots.end())
            {
                continue;
            }
            S32 full = (S32)(it->second.polarity * 32767.f);
            U8 slot = it->second.channel;
            if (std::abs(full) > std::abs(semantic_values[slot]))
            {
                semantic_values[slot] = full;
            }
        }
    }
    // else CONTROL_MODE_NONE: no movement concept applies; semantic_values stays zero.

    // ModeButtons: every currently-pressed button -- real controller OR a
    // keyboard-simulated press folded in via setExternalInput() (mExternalServerState,
    // e.g. a literal "simulate this GameControl button" keybind) -- sets the bit for
    // whichever action is CURRENTLY bound to it (mButtonActionLabels), looked up
    // against the mode's default mapping to find that action's stable slot -- NOT the
    // bit matching the button's own (possibly remapped) canonical index. This includes
    // buttons whose current action is a movement action (e.g. D-Pad Strafe/Advance):
    // those already fold into mSemanticAxes above too, so a movement button (or a
    // keyboard key mapped to the same action) shows up in both ModeAxes and
    // ModeButtons, whereas tilting the equivalent analog stick only ever shows up in
    // ModeAxes.
    U32 combined_buttons = g_innerState.mButtons | mExternalServerState.mButtons;
    const std::map<std::string, U8>& default_slots = getDefaultButtonSemanticSlots(g_agentControlMode);
    for (U8 btn = 0; btn < LLGameControl::NUM_BUTTONS; ++btn)
    {
        if (!(combined_buttons & (1U << btn)))
        {
            continue;
        }
        const std::string& label = mButtonActionLabels[btn];
        if (label.empty())
        {
            continue;
        }
        auto it = default_slots.find(label);
        if (it != default_slots.end())
        {
            new_semantic_buttons |= (1U << it->second);
        }
    }

    // In Cursor mode the real mouse buttons also count as "Mouse click left"/"Mouse
    // click right", so a click with the hardware mouse looks the same to LSL as one
    // simulated by a controller button.
    if (g_agentControlMode == LLGameControl::CONTROL_MODE_CURSOR)
    {
        static const struct { const char* label; bool LLGameControllerManager::* down; } MOUSE_BUTTONS[] = {
            { "Mouse click left",  &LLGameControllerManager::mMouseCursorButtonLeft  },
            { "Mouse click right", &LLGameControllerManager::mMouseCursorButtonRight },
        };
        for (const auto& mouse_button : MOUSE_BUTTONS)
        {
            if (!(this->*mouse_button.down))
            {
                continue;
            }
            auto it = default_slots.find(mouse_button.label);
            if (it != default_slots.end())
            {
                new_semantic_buttons |= (1U << it->second);
            }
        }
    }

    U32 old_semantic_buttons = state.mSemanticButtons;
    state.mPrevSemanticButtons = old_semantic_buttons;
    state.mSemanticButtons = new_semantic_buttons;
    if (old_semantic_buttons != new_semantic_buttons)
    {
        scheduleImmediateResend();
    }

    for (U8 slot = 0; slot < LLGameControl::NUM_SEMANTIC_SLOTS; ++slot)
    {
        S16 value = (S16)std::clamp(semantic_values[slot], -32768, 32767);
        if (state.mSemanticAxes[slot] != value)
        {
            // Same first-resend-includes-the-change, later-resends-don't pattern as
            // mAxes above; updateResendPeriod() catches mPrevSemanticAxes up on
            // second+ resend.
            state.mPrevSemanticAxes[slot] = state.mSemanticAxes[slot];
            state.mSemanticAxes[slot] = value;
            scheduleImmediateResend();
        }
    }
}

void LLGameControllerManager::getFlycamInputs(std::vector<F32>& inputs, U32& misc_actions, U32& modifiers)
{
    misc_actions = 0;
    modifiers = 0;

    // When FlyCam-mode conversion is disabled, produce no motion.  This path
    // (LLAgent::updateFlycam) is not gated by willControlFlycam(), so gate it
    // here on the per-mode flag.
    if (!LLGameControl::isModeEnabled(GC_MODE_FLYCAM))
    {
        inputs.assign(LLGameControl::FLYCAM_NUM_CHANNELS, 0.f);
        return;
    }

    // Ensure the runtime lookup matches the active (FlyCam) mode.
    rebuildActionLookup();

    // Accumulate each flycam channel from the bound FlyCam-mode axes, reading the
    // canonical device state.  Values are normalized to [-1, 1] and packed in the
    // fixed order consumed by LLAgent::updateFlycam().
    std::vector<F32> dof(LLGameControl::FLYCAM_NUM_CHANNELS, 0.f);
    const auto& bridge = flycamAxisBridge();
    for (U8 axis = 0; axis < LLGameControl::NUM_AXES; ++axis)
    {
        const AxisActionBinding& binding = mAxisActionBindings[axis];
        if (binding.label.empty())
        {
            continue;
        }
        auto it = bridge.find(binding.label);
        if (it == bridge.end())
        {
            continue;
        }
        // g_innerState half-axes: positive magnitude at axis*2, negative at axis*2+1.
        // Use the signed deflection so the Device Options per-axis Invert option
        // works for triggers too (inverting there swaps which half holds the
        // magnitude, flipping the sign).  A right-trigger half (HALF_NEGATIVE)
        // negates; left (HALF_POSITIVE) and full axes use the deflection as-is.
        // binding.invert (the per-mode, per-action Invert flag) is applied on top.
        F32 pos = (F32)g_innerState.mAxes[axis * 2]     / 32767.f;
        F32 neg = (F32)g_innerState.mAxes[axis * 2 + 1] / 32767.f;
        F32 deflection = pos - neg;
        F32 signed_value = binding.half == HALF_NEGATIVE ? -deflection : deflection;
        if (binding.invert)
        {
            signed_value = -signed_value;
        }
        dof[it->second.channel] += it->second.polarity * signed_value;
    }

    // TODO: avoid repetitive button_bridge.find() by building
    // the index translation once and then just iterating over the indicies.

    // Button-driven flycam motion: each pressed button contributes full
    // deflection to its channel, every frame it's held (flycamButtonBridge()).
    // One-shot commands (flycamMiscButtonBridge()) fire only on the
    // not-pressed -> pressed edge instead, mirroring how computeAgentActions()
    // splits avatarButtonBridge()/avatarMiscButtonBridge() above.  Modifiers
    // (flycamModifierButtonBridge()) are level-triggered like the channel
    // buttons, just reported in their own bitmask instead of a DOF channel.
    const auto& button_bridge = flycamButtonBridge();
    const auto& misc_button_bridge = flycamMiscButtonBridge();
    const auto& modifier_button_bridge = flycamModifierButtonBridge();
    U32 pressed_edges = g_innerState.mButtons & ~g_innerState.mPrevButtons;
    for (U8 btn = 0; btn < LLGameControl::NUM_BUTTONS; ++btn)
    {
        if (!(g_innerState.mButtons & (1U << btn)))
        {
            continue;
        }
        const std::string& label = mButtonActionLabels[btn];
        if (label.empty())
        {
            continue;
        }
        auto it = button_bridge.find(label);
        if (it != button_bridge.end())
        {
            dof[it->second.channel] += it->second.polarity;
            continue;
        }
        auto mod_it = modifier_button_bridge.find(label);
        if (mod_it != modifier_button_bridge.end())
        {
            modifiers |= mod_it->second;
            continue;
        }
        auto mit = misc_button_bridge.find(label);
        if (mit != misc_button_bridge.end() && (pressed_edges & (1U << btn)))
        {
            misc_actions |= mit->second;
        }
    }

    for (F32& v : dof)
    {
        v = std::clamp(v, -1.f, 1.f);
    }
    inputs = dof;
}

void LLGameControllerManager::setExternalInput(U32 action_flags, U32 buttons, bool is_running)
{
    // Kept raw for computeSemanticState()'s keyboard fold-in (see mExternalActionFlags).
    mExternalActionFlags = action_flags;
    mExternalIsRunning = is_running;    // avatar is running via external input

    // Translate the AGENT_CONTROL_* bits that correspond directly to a
    // movement/turn/look/fly axis into the matching canonical wire axis of
    // mExternalServerState -- the same final ServerState format
    // sendGameControlData() packs -- so keyboard-driven avatar movement
    // (control_flags) is mirrored into outgoing GameControlData (and
    // therefore visible to LSL scripts) even when no physical game controller
    // is present.  'action_flags' is expected to be gAgent::getControlFlags()
    // read BEFORE any game-controller-driven movement (see
    // LLGameControllerManager::computeAgentActions()/LLAgent::
    // applyExternalActions()) is folded into it this frame, so this never
    // re-derives GameControl data from the controller's own output; the
    // controller-only contribution (g_controllerState) is computed entirely
    // separately by computeFinalState() and the two are combined only in
    // accumulateFinalState(), right before a packet is sent.  Other
    // AGENT_CONTROL_* bits (Stop, fast-movement modifiers, sit, etc.) have no
    // direct GameControl axis/button equivalent and are left untranslated.
    static const struct { U32 posFlag; U32 negFlag; U8 axis; } AXIS_BITS[] = {
        { AGENT_CONTROL_LEFT_POS,  AGENT_CONTROL_LEFT_NEG,  LLGameControl::AXIS_LEFTX        },
        { AGENT_CONTROL_AT_POS,    AGENT_CONTROL_AT_NEG,    LLGameControl::AXIS_LEFTY        },
        { AGENT_CONTROL_YAW_POS,   AGENT_CONTROL_YAW_NEG,   LLGameControl::AXIS_RIGHTX       },
        { AGENT_CONTROL_PITCH_POS, AGENT_CONTROL_PITCH_NEG, LLGameControl::AXIS_RIGHTY       },
        { AGENT_CONTROL_UP_POS,    AGENT_CONTROL_UP_NEG,    LLGameControl::AXIS_LEFT_TRIGGER },
    };

    // Approximate the walk/run stick-tilt threshold (see RUN_ENGAGE_FRACTION /
    // RUN_RELEASE_FRACTION in computeAgentActions()) as a flat 50%: a keyboard
    // "walk" looks like a half-deflected axis, a keyboard "run" looks like a
    // fully-deflected one.
    const S16 magnitude = is_running ? std::numeric_limits<S16>::max()
                                      : std::numeric_limits<S16>::max() / 2;

    mExternalServerState.clear();
    for (const auto& bit : AXIS_BITS)
    {
        S32 value = 0;
        if (action_flags & bit.posFlag)
        {
            value += magnitude;
        }
        if (action_flags & bit.negFlag)
        {
            value -= magnitude;
        }
        mExternalServerState.mAxes[bit.axis] = (S16)std::clamp(value, -32768, 32767);
    }

    // Also translate those same bits into a "pressed" state for whichever
    // GameControl button (if any) is currently bound -- via the active mode's
    // Button mappings -- to the action that produces that bit (e.g. "Jump"
    // bound to BUTTON_SOUTH).  This mirrors computeAgentActions()'s button
    // loop in reverse: there, a pressed physical button yields a control
    // flag; here, an active control flag yields a "pressed" button so
    // outgoing GameControlData/LSL-visible button state matches whichever
    // button the user has mapped to that keyboard action.  Labels bound to a
    // one-shot AvatarMiscAction (avatarMiscButtonBridge()) have no persistent
    // flag to test and are absent from avatarButtonBridge(), so they're
    // skipped automatically here.  Nothing is mirrored while the active mode is
    // disabled in the preferences, so keyboard movement can't show up as button
    // input (e.g. D-pad) for a mode the user turned off.
    rebuildActionLookup();
    const std::string& mode_name = modeToString(g_agentControlMode);
    // modeToString() is empty for CONTROL_MODE_NONE, which has no settings entry
    // (isModeEnabled() would create one) and no button labels either.
    if (!mode_name.empty() && LLGameControl::isModeEnabled(mode_name))
    {
        const auto& button_bridge = avatarButtonBridge();
        for (U8 btn = 0; btn < LLGameControl::NUM_BUTTONS; ++btn)
        {
            const std::string& label = mButtonActionLabels[btn];
            if (label.empty())
            {
                continue;
            }
            auto it = button_bridge.find(label);
            if (it == button_bridge.end())
            {
                continue;
            }
            if (action_flags & it->second)
            {
                mExternalServerState.mButtons |= (0x01U << btn);
            }
        }
    }

    mExternalServerState.mButtons |= buttons;
}

void LLGameControllerManager::setMouseCursorPosition(S32 pixel_x, S32 pixel_y, S32 rect_width, S32 rect_height)
{
    mMouseCursorPixelX = pixel_x;
    mMouseCursorPixelY = pixel_y;
    mMouseCursorRectWidth = rect_width;
    mMouseCursorRectHeight = rect_height;
}

void LLGameControllerManager::setMouseCursorButtons(bool left_down, bool right_down)
{
    mMouseCursorButtonLeft = left_down;
    mMouseCursorButtonRight = right_down;
}

void LLGameControllerManager::clear()
{
    // Each device was opened via SDL_OpenGamepad in onControllerDeviceAdded;
    // close any still-connected ones before dropping their records.
    for (const LLGameControl::Device& device : mDevices)
    {
        if (SDL_Gamepad* controller = SDL_GetGamepadFromID(device.getJoystickID()))
        {
            SDL_CloseGamepad(controller);
        }
    }
    mDevices.clear();
}

void onJoystickDeviceAdded(const SDL_Event& event)
{
    std::string guid(std::to_string(SDL_GetJoystickGUIDForID(event.jdevice.which)));
    SDL_JoystickType type(SDL_GetJoystickTypeForID(event.jdevice.which));
    std::string name(ll_safe_string(SDL_GetJoystickNameForID(event.jdevice.which)));

    LL_INFOS("SDL3") << "joystick {id:" << event.jdevice.which
        << ",guid:'" << guid << "'"
        << ",type:'" << type << "'"
        << ",name:'" << name << "'"
        << "}" << LL_ENDL;

    if (SDL_Joystick* joystick = SDL_OpenJoystick(event.jdevice.which))
    {
        LL_INFOS("SDL3") << "joystick " << joystick << LL_ENDL;
        SDL_CloseJoystick(joystick);
    }
    else
    {
        LL_WARNS("SDL3") << "Can't open joystick: " << SDL_GetError() << LL_ENDL;
    }
}

void onJoystickDeviceRemoved(const SDL_Event& event)
{
    LL_INFOS("SDL3") << "joystick id: " << event.jdevice.which << LL_ENDL;
}

void onControllerDeviceAdded(const SDL_Event& event)
{
    std::string guid(std::to_string(SDL_GetGamepadGUIDForID(event.gdevice.which)));
    SDL_GamepadType type(SDL_GetGamepadTypeForID(event.gdevice.which));
    std::string name(ll_safe_string(SDL_GetGamepadNameForID(event.gdevice.which)));

    LL_INFOS("SDL3") << "controller {id:" << event.gdevice.which
        << ",guid:'" << guid << "'"
        << ",type:'" << type << "'"
        << ",name:'" << name << "'"
        << "}" << LL_ENDL;

    SDL_Gamepad* controller = SDL_OpenGamepad(event.gdevice.which);
    if (!controller)
    {
        LL_WARNS("SDL3") << "Can't open game controller: " << SDL_GetError() << LL_ENDL;
        return;
    }

    g_manager.addController(event.gdevice.which, guid, name);
    g_manager.recordSessionDevice(guid, name,
        ll_safe_string(SDL_GetGamepadStringForType(type)),
        SDL_GetGamepadVendorForID(event.gdevice.which),
        SDL_GetGamepadProductForID(event.gdevice.which));

    // this event could happen while the preferences UI is open
    // in which case we need to force it to update
    s_updateUI();
}

void onControllerDeviceRemoved(const SDL_Event& event)
{
    LL_INFOS("SDL3") << "joystick id=" << event.gdevice.which << LL_ENDL;

    SDL_JoystickID id = event.gdevice.which;

    // onControllerDeviceAdded opened the gamepad (SDL_OpenGamepad) but kept no handle,
    // so close it here via the still-valid id or it leaks on every connect/disconnect.
    if (SDL_Gamepad* controller = SDL_GetGamepadFromID(id))
    {
        SDL_CloseGamepad(controller);
    }

    g_manager.removeController(id);

    // this event could happen while the preferences UI is open
    // in which case we need to force it to update
    s_updateUI();
}

void onControllerButton(const SDL_Event& event)
{
    g_manager.onButton(event.gbutton.which, event.gbutton.button, event.gbutton.down);
}

void onControllerAxis(const SDL_Event& event)
{
    LL_DEBUGS("SDL3") << "joystick=0x" << std::hex << event.gaxis.which << std::dec
        << " axis=" << (S32)(event.gaxis.axis)
        << " value=" << (S32)(event.gaxis.value) << LL_ENDL;
    g_manager.onAxis(event.gaxis.which, event.gaxis.axis, event.gaxis.value);
}

// static
bool LLGameControl::actionFromString(const std::string& string, ActionType& actionType, U8& action)
{
    actionType = ActionType::NONE;
    if(LLStringUtil::startsWith(string, "axis_")) {
        actionType = ActionType::DOF;
        if(string == "axis_left")
        {
            action = MOVE_DIR_STRAFE_LEFT;
        }
        else if(string == "axis_right")
        {
            action = MOVE_DIR_STRAFE_RIGHT;
        }
        else if(string == "axis_forward")
        {
            action = MOVE_DIR_ADVANCE;
        }
        else if(string == "axis_backward")
        {
            action = MOVE_DIR_RETREAT;
        }
        else if(string == "axis_turn_left")
        {
            action = MOVE_DIR_TURN_LEFT;
        }
        else if(string == "axis_turn_right")
        {
            action = MOVE_DIR_TURN_RIGHT;
        }
        else if(string == "axis_look_up")
        {
            action = MOVE_DIR_LOOK_UP;
        }
        else if(string == "axis_look_down")
        {
            action = MOVE_DIR_LOOK_DOWN;
        }
        else if(string == "axis_up")
        {
            action = MOVE_DIR_RISE_UP;
        }
        else if(string == "axis_down")
        {
            action = MOVE_DIR_DROP_DOWN;
        }
        else if(string == "axis_roll_left")
        {
            action = MOVE_DIR_ROLL_LEFT;
        }
        else if(string == "axis_roll_right")
        {
            action = MOVE_DIR_ROLL_RIGHT;
        }
        else
        {
            actionType = ActionType::NONE;
            return false;
        }
        return true;
    }
    else if(LLStringUtil::startsWith(string, "button_")) {
        actionType = ActionType::BUTTON;
        if(string == "button_south")
        {
            action = BUTTON_SOUTH;
        }
        else if(string == "button_east")
        {
            action = BUTTON_EAST;
        }
        else if(string == "button_west")
        {
            action = BUTTON_WEST;
        }
        else if(string == "button_north")
        {
            action = BUTTON_NORTH;
        }
        else if(string == "button_back")
        {
            action = BUTTON_SELECT;
        }
        else if(string == "button_start")
        {
            action = BUTTON_START;
        }
        else if(string == "button_guide")
        {
            action = BUTTON_HOME;
        }
        else if(string == "button_leftstick")
        {
            action = BUTTON_LEFT_STICK;
        }
        else if(string == "button_rightstick")
        {
            action = BUTTON_RIGHT_STICK;
        }
        else if(string == "button_leftshoulder")
        {
            action = BUTTON_LEFT_SHOULDER;
        }
        else if(string == "button_rightshoulder")
        {
            action = BUTTON_RIGHT_SHOULDER;
        }
        else if(string == "button_dpad_up")
        {
            action = BUTTON_DPAD_UP;
        }
        else if(string == "button_dpad_down")
        {
            action = BUTTON_DPAD_DOWN;
        }
        else if(string == "button_dpad_left")
        {
            action = BUTTON_DPAD_LEFT;
        }
        else if(string == "button_dpad_right")
        {
            action = BUTTON_DPAD_RIGHT;
        }
        else if(string == "button_misc1")
        {
            action = BUTTON_MISC1;
        }
        else if(string == "button_paddle1")
        {
            action = BUTTON_PADDLE1;
        }
        else if(string == "button_paddle2")
        {
            action = BUTTON_PADDLE2;
        }
        else if(string == "button_paddle3")
        {
            action = BUTTON_PADDLE3;
        }
        else if(string == "button_paddle4")
        {
            action = BUTTON_PADDLE4;
        }
        else if(string == "button_touchpad")
        {
            action = BUTTON_TOUCHPAD;
        }
        else
        {
            actionType = ActionType::NONE;
            return false;
        }
        return true;
    }
    return false;
}

std::string LLGameControl::stringFromAction(const ActionType actionType, const U8 action)
{
    switch (actionType)
    {
        case ActionType::DOF:
        {
            switch(action)
            {
                case MovementDirection::MOVE_DIR_STRAFE_LEFT:   return "axis_left";
                case MovementDirection::MOVE_DIR_STRAFE_RIGHT:  return "axis_right";
                case MovementDirection::MOVE_DIR_ADVANCE:       return "axis_forward";
                case MovementDirection::MOVE_DIR_RETREAT:       return "axis_backward";
                case MovementDirection::MOVE_DIR_TURN_LEFT:     return "axis_turn_left";
                case MovementDirection::MOVE_DIR_TURN_RIGHT:    return "axis_turn_right";
                case MovementDirection::MOVE_DIR_LOOK_UP:       return "axis_look_up";
                case MovementDirection::MOVE_DIR_LOOK_DOWN:     return "axis_look_down";
                case MovementDirection::MOVE_DIR_RISE_UP:       return "axis_up";
                case MovementDirection::MOVE_DIR_DROP_DOWN:     return "axis_down";
                case MovementDirection::MOVE_DIR_ROLL_LEFT:     return "axis_roll_left";
                case MovementDirection::MOVE_DIR_ROLL_RIGHT:    return "axis_roll_right";
            }
        }
        case ActionType::BUTTON:
        {
            switch(action)
            {
                case BUTTON_SOUTH:     return "button_south";
                case BUTTON_EAST:      return "button_east";
                case BUTTON_WEST:      return "button_west";
                case BUTTON_NORTH:     return "button_north";
                case BUTTON_SELECT:         return "button_back";
                case BUTTON_START:          return "button_start";
                case BUTTON_HOME:           return "button_guide";
                case BUTTON_LEFT_STICK:     return "button_leftstick";
                case BUTTON_RIGHT_STICK:    return "button_rightstick";
                case BUTTON_LEFT_SHOULDER:  return "button_leftshoulder";
                case BUTTON_RIGHT_SHOULDER: return "button_rightshoulder";
                case BUTTON_DPAD_UP:        return "button_dpad_up";
                case BUTTON_DPAD_DOWN:      return "button_dpad_down";
                case BUTTON_DPAD_LEFT:      return "button_dpad_left";
                case BUTTON_DPAD_RIGHT:     return "button_dpad_right";
                case BUTTON_MISC1:          return "button_misc1";
                case BUTTON_PADDLE1:        return "button_paddle1";
                case BUTTON_PADDLE2:        return "button_paddle2";
                case BUTTON_PADDLE3:        return "button_paddle3";
                case BUTTON_PADDLE4:        return "button_paddle4";
                case BUTTON_TOUCHPAD:       return "button_touchpad";
            }
        }
        default:
            return "";
    }
    return "";
}

std::string LLGameControl::controllerInputStringFromAction(const ActionType actionType, const U8 action)
{
    //TODO map to recent controller
    std::string aa = stringFromAction(actionType, action);
    if(actionType < 2) {
        LL_WARNS() << "MAP KEYBIND " << (S32)actionType << ":" << (S32)action << " = " << aa << LL_ENDL;
    }
    return aa;
}

// static
bool LLGameControl::isInitialized()
{
    return g_gameControl != nullptr;
}

// static
void LLGameControl::init(const std::string& gamecontrollerdb_path,
    LoadSettingsFn loadSettings,
    SaveSettingsFn saveSettings,
    std::function<void()> updateUI)
{
    if (g_gameControl)
        return;

    llassert(loadSettings);
    llassert(saveSettings);
    llassert(updateUI);

    bool result = SDL_InitSubSystem(SDL_INIT_GAMEPAD | SDL_INIT_SENSOR);
    if (!result)
    {
        // This error is critical, we stop working with SDL and return
        LL_WARNS("SDL3") << "Error initializing GameController subsystems : " << SDL_GetError() << LL_ENDL;
        return;
    }

    // The inability to read this file is not critical, we can continue working
    if (!LLFile::isfile(gamecontrollerdb_path.c_str()))
    {
        LL_WARNS("SDL3") << "Device mapping db file not found: " << gamecontrollerdb_path << LL_ENDL;
    }
    else
    {
        int count = SDL_AddGamepadMappingsFromFile(gamecontrollerdb_path.c_str());
        if (count < 0)
        {
            LL_WARNS("SDL3") << "Error adding mappings from " << gamecontrollerdb_path << " : " << SDL_GetError() << LL_ENDL;
        }
        else
        {
            LL_INFOS("SDL3") << "Total " << count << " mappings added from " << gamecontrollerdb_path << LL_ENDL;
        }
    }

    g_gameControl = LLGameControl::getInstance();

    s_loadSettings = loadSettings;
    s_saveSettings = saveSettings;
    s_updateUI = updateUI;

    loadFromSettings();
}

// static
void LLGameControl::terminate()
{
    g_manager.clear();
}

// static
const std::list<LLGameControl::Device>& LLGameControl::getDevices()
{
    return g_manager.mDevices;
}

// static
LLSD LLGameControl::getSessionStatsAsLLSD()
{
    LLSD result;
    result["initialized"] = isInitialized();
    result["send_to_server"] = g_sendToServer;
    result["devices"] = g_manager.getSessionDevicesAsLLSD();
    return result;
}

//static
const std::map<std::string, std::string>& LLGameControl::getDeviceOptions()
{
    return g_deviceOptions;
}

//static
void LLGameControl::computeFinalState()
{
    g_manager.accumulateInternalState();
    // Note: LLGameControllerManager::computeFinalState() calls scheduleImmediateResend()
    // (pulling g_nextSend forward) as a side-effect whenever outgoing state changed.
    g_manager.computeFinalState();
}

//static
// returns 'true' if GameControlData message needs to go out,
// which will be the case for new data or resend. Call this right
// before deciding to put a GameControlData packet on the wire
// or not.
bool LLGameControl::computeFinalStateAndCheckForChanges()
{
    computeFinalState();

    // g_nextSend is the absolute deadline (see scheduleImmediateResend() and
    // updateResendPeriod(), the only two places that set it): once it's in the
    // past, the next GameControlData is due.
    return g_sendToServer && (g_nextSend < (U64)totalTime());
}

// static
void LLGameControl::clearAllStates()
{
    g_manager.clearAllStates();
}

// static
void LLGameControl::processEvents(bool app_has_focus)
{
    if (!gSDLMainHandled)
    {
        // This logic is used by non-linux platforms which only use SDL for GameController input
        SDL_Event event;
        while (g_gameControl && SDL_PollEvent(&event))
        {
            handleEvent(event, app_has_focus);
        }
    }

    if (!app_has_focus)
    {
        g_manager.clearAllStates();
    }
}

void LLGameControl::handleEvent(const SDL_Event& event, bool app_has_focus)
{
    switch (event.type)
    {
        case SDL_EVENT_JOYSTICK_ADDED:
            onJoystickDeviceAdded(event);
            break;
        case SDL_EVENT_JOYSTICK_REMOVED:
            onJoystickDeviceRemoved(event);
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            onControllerDeviceAdded(event);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            onControllerDeviceRemoved(event);
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            /* FALLTHROUGH */
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (app_has_focus)
            {
                onControllerButton(event);
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (app_has_focus)
            {
                onControllerAxis(event);
            }
            break;
        default:
            break;
    }
}

// static
const LLGameControl::ServerState& LLGameControl::getServerState()
{
    return g_finalState;
}

const LLGameControl::State& LLGameControl::getState()
{
    return g_innerState;
}

// static
LLGameControl::InputChannel LLGameControl::getActiveInputChannel()
{
    InputChannel input;

    ServerState state = g_finalState;
    if (state.mButtons > 0)
    {
        // check buttons
        input.mType = LLGameControl::InputChannel::TYPE_BUTTON;
        for (U8 i = 0; i < 32; ++i)
        {
            if ((0x1u << i) & state.mButtons)
            {
                input.mIndex = i;
                break;
            }
        }
    }
    else
    {
        // scan axes
        constexpr S16 threshold = std::numeric_limits<S16>::max() / 2;
        for (U8 i = 0; i < 6; ++i)
        {
            if (abs(state.mAxes[i]) > threshold)
            {
                input.mType = LLGameControl::InputChannel::TYPE_AXIS;
                // input.mIndex ultimately translates to a LLGameControl::KeyboardAxis
                // which distinguishes between negative and positive directions
                // so we must translate to axis index "i" according to the sign
                // of the axis value.
                input.mIndex = i;
                input.mSign = state.mAxes[i] > 0 ? 1 : -1;
                break;
            }
        }
    }

    return input;
}

// static
void LLGameControl::getFlycamInputs(std::vector<F32>& inputs_out, U32& misc_actions_out, U32& modifiers_out)
{
    return g_manager.getFlycamInputs(inputs_out, misc_actions_out, modifiers_out);
}

// static
void LLGameControl::setSendToServer(bool enable)
{
    g_sendToServer = enable;
    // SendDataToServer lives inside the GameControl map; it is persisted along with
    // the rest of that map (mode mappings, device config) when settings are saved.
    ensureGameControlSettings();
    g_gameControlSettings[GC_SENDTOSERVER] = g_sendToServer;
}

// static
bool LLGameControl::sendToServer()
{
    return g_sendToServer;
}

// static
void LLGameControl::setServerFrameRate(F32 fps)
{
    if (fps <= 0.f)
    {
        g_serverFrameRate = DEFAULT_SERVER_FRAME_RATE;
        return;
    }
    g_serverFrameRate = llmin(DEFAULT_SERVER_FRAME_RATE, llmax(fps, MIN_SERVER_FRAME_RATE));
}

// static
void LLGameControl::setAgentControlMode(AgentControlMode mode)
{
    // AgentControlMode is purely runtime state, auto-derived from avatar state
    // every frame (see LLAgent::updateGameControlMode).  It is intentionally not
    // persisted: the panel's "action_mode" selector only chooses which mode's
    // mappings are shown for editing, not the live mode.
    g_agentControlMode = mode;
}

// static
void LLGameControl::setFlycamEngaged(bool engaged)
{
    g_flycamEngaged = engaged;
}

// static
LLGameControl::AgentControlMode LLGameControl::getAgentControlMode()
{
    return g_agentControlMode;
}

// static
bool LLGameControl::isEnabled()
{
    // "Enabled" means at least one controller is connected.
    // willControlAvatar()/willControlFlycam() build on this.
    return !g_manager.mDevices.empty();
}

// static
bool LLGameControl::willControlAvatar()
{
    return isEnabled()
        && (g_agentControlMode == CONTROL_MODE_AVATAR
            || g_agentControlMode == CONTROL_MODE_MOUSELOOK
            || g_agentControlMode == CONTROL_MODE_CAPTIVE
            || g_agentControlMode == CONTROL_MODE_CURSOR)
        && isModeEnabled(modeToString(g_agentControlMode));
}

// static
bool LLGameControl::willControlFlycam()
{
    return isEnabled()
        && g_agentControlMode == CONTROL_MODE_FLYCAM
        && isModeEnabled(GC_MODE_FLYCAM);
}

// static
std::string LLGameControl::getModeName(AgentControlMode mode)
{
    return modeToString(mode);
}

// static
LLSD LLGameControl::getDefaultModeMappings()
{
    return buildDefaultModeMappings();
}

// static
LLSD LLGameControl::getDefaultGameControlSettings()
{
    return buildDefaultGameControlSettings();
}

// static
const LLSD& LLGameControl::getGameControlSettings()
{
    ensureGameControlSettings();
    return g_gameControlSettings;
}

// static
void LLGameControl::setGameControlSettings(const LLSD& settings)
{
    g_gameControlSettings = settings;
    ensureGameControlSettings();
    // Mappings may have changed: refresh the runtime action lookup immediately.
    g_manager.rebuildActionLookup(true);
}

// static
LLSD LLGameControl::getModeMapping(const std::string& mode, const std::string& kind)
{
    ensureGameControlSettings();
    LLSD mapping = g_gameControlSettings[GC_MODEMAPPINGS][mode][kind];
    if (!mapping.isMap())
    {
        // Fall back to the built-in defaults for this mode/kind.
        mapping = buildDefaultModeMappings()[mode][kind];
    }
    return mapping;
}

// static
void LLGameControl::setModeMapping(const std::string& mode, const std::string& kind,
    const LLSD& mapping)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][mode][kind] = mapping;
    // Take effect immediately (e.g. panel "reset to defaults"), without waiting
    // for OK: refresh the runtime action lookup for the active mode.
    g_manager.rebuildActionLookup(true);
}

// static
void LLGameControl::updateModeMapping(const std::string& mode, const std::string& kind,
    const std::string& action, const std::string& input)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][mode][kind][action] = input;
    // Take effect immediately (live panel edit), without waiting for OK: refresh
    // the runtime action lookup for the active mode.
    g_manager.rebuildActionLookup(true);
}

// static
bool LLGameControl::getAxisInvert(const std::string& mode, const std::string& action)
{
    LLSD inverts = getModeMapping(mode, GC_AXES_INVERT);
    return inverts.has(action) && inverts[action].asBoolean();
}

// static
void LLGameControl::setAxisInvert(const std::string& mode, const std::string& action, bool invert)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][mode][GC_AXES_INVERT][action] = invert;
    // Take effect immediately (live panel edit), without waiting for OK: refresh
    // the runtime action lookup for the active mode.
    g_manager.rebuildActionLookup(true);
}

// static
bool LLGameControl::isModeEnabled(const std::string& mode)
{
    ensureGameControlSettings();
    const LLSD& mode_map = g_gameControlSettings[GC_MODEMAPPINGS][mode];
    // Default to enabled when the flag is absent (e.g. settings saved before this
    // flag existed), so pre-existing configs keep working.
    if (mode_map.isMap() && mode_map.has(GC_ENABLED))
    {
        return mode_map[GC_ENABLED].asBoolean();
    }
    return true;
}

// static
void LLGameControl::setModeEnabled(const std::string& mode, bool enabled)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][mode][GC_ENABLED] = enabled;
    // The runtime gates (willControlAvatar/willControlFlycam/getFlycamInputs) read
    // this flag live each frame, so no action-lookup rebuild is needed here.
}

// static
bool LLGameControl::isFlycamRollAllowed()
{
    ensureGameControlSettings();
    const LLSD& mode_map = g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM];
    // Default to disallowed when the flag is absent (e.g. settings saved before
    // this flag existed, or LLFlycam::mAllowRoll's own default).
    return mode_map.isMap() && mode_map[GC_ALLOW_ROLL].asBoolean();
}

// static
void LLGameControl::setFlycamRollAllowed(bool allowed)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM][GC_ALLOW_ROLL] = allowed;
    // The runtime reads this flag live each frame (LLAgentCamera::updateFlycam()),
    // so no action-lookup rebuild is needed here.
}

// static
F32 LLGameControl::getSpeedFactor(const std::string& mode)
{
    ensureGameControlSettings();
    const LLSD& mode_map = g_gameControlSettings[GC_MODEMAPPINGS][mode];
    // Default to 1.0 (unscaled, i.e. LLFlycam::mSpeedFactor's own default) when
    // the value is absent, e.g. settings saved before this flag existed.
    if (mode_map.isMap() && mode_map.has(GC_SPEED_FACTOR))
    {
        // Sanitize to the valid range: the stored value can be corrupt, stale, non-
        // finite (NaN/Inf), or of the wrong LLSD type (asReal() == 0), and it feeds
        // camera/turn-speed consumers live. See sanitizeSpeedFactor() re: NaN.
        return sanitizeSpeedFactor((F32)mode_map[GC_SPEED_FACTOR].asReal());
    }
    return 1.0f;
}

// static
void LLGameControl::setSpeedFactor(const std::string& mode, F32 speed_factor)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][mode][GC_SPEED_FACTOR] = sanitizeSpeedFactor(speed_factor);
    // The runtime reads this value live each frame (LLAgentCamera::updateFlycam(),
    // LLAgent::applyExternalActions()), so no action-lookup rebuild is needed here.
}

// static
F32 LLGameControl::getFlycamTurnSpeedFactor()
{
    ensureGameControlSettings();
    const LLSD& mode_map = g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM];
    if (mode_map.isMap() && mode_map.has(GC_TURN_SPEED_FACTOR))
    {
        return sanitizeTurnSpeedFactor((F32)mode_map[GC_TURN_SPEED_FACTOR].asReal());
    }
    return 1.0f;
}

// static
void LLGameControl::setFlycamTurnSpeedFactor(F32 turn_speed_factor)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM][GC_TURN_SPEED_FACTOR] = sanitizeTurnSpeedFactor(turn_speed_factor);
    // Read live each frame by LLAgentCamera::updateFlycam(); no rebuild needed.
}

// static
bool LLGameControl::isFlycamCrosshairEnabled()
{
    ensureGameControlSettings();
    const LLSD& mode_map = g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM];
    // Default to disabled when the flag is absent (e.g. settings saved before
    // this flag existed).
    return mode_map.isMap() && mode_map[GC_SHOW_CROSSHAIR].asBoolean();
}

// static
void LLGameControl::setFlycamCrosshairEnabled(bool enabled)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM][GC_SHOW_CROSSHAIR] = enabled;
    // The runtime reads this flag live each frame (LLViewerWindow::draw()),
    // so no action-lookup rebuild is needed here.
}

// static
bool LLGameControl::isFlycamHideCursorEnabled()
{
    ensureGameControlSettings();
    const LLSD& mode_map = g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM];
    // Default to enabled when the flag is absent (e.g. settings saved before
    // this flag existed).
    return !mode_map.isMap() || !mode_map.has(GC_HIDE_CURSOR) || mode_map[GC_HIDE_CURSOR].asBoolean();
}

// static
void LLGameControl::setFlycamHideCursorEnabled(bool enabled)
{
    ensureGameControlSettings();
    g_gameControlSettings[GC_MODEMAPPINGS][GC_MODE_FLYCAM][GC_HIDE_CURSOR] = enabled;
    // The runtime reads this flag live each frame
    // (LLAgent::updateFlycamCursorVisibility()), so no action-lookup rebuild is
    // needed here.
}

// static
std::string LLGameControl::getDeviceConfig(const std::string& guid)
{
    ensureGameControlSettings();
    const LLSD& devices = g_gameControlSettings[GC_DEVICES];
    return devices.has(guid) ? devices[guid][GC_CONFIG].asString() : LLStringUtil::null;
}

// static
void LLGameControl::setDeviceConfig(const std::string& guid, const std::string& config)
{
    ensureDeviceEntry(guid);
    g_gameControlSettings[GC_DEVICES][guid][GC_CONFIG] = config;
}


// static
LLGameControl::ActionNameType LLGameControl::getActionNameType(const std::string& action)
{
    return g_manager.getActionNameType(action);
}

// static
//
// Given a name like "AXIS_1-" or "BUTTON_5" returns the corresponding InputChannel
// If the axis name lacks the +/- postfix it assumes '+' postfix.
LLGameControl::InputChannel LLGameControl::getChannelByName(const std::string& name)
{
    LLGameControl::InputChannel channel;

    // 'name' has two acceptable formats: AXIS_<index>[sign] or BUTTON_<index>
    if (LLStringUtil::startsWith(name, "AXIS_"))
    {
        channel.mType = LLGameControl::InputChannel::Type::TYPE_AXIS;
        // Decimal postfix is only one character
        channel.mIndex = atoi(name.substr(5, 1).c_str());
        // AXIS_n can have an optional +/- at index 6
        // Assume positive axis when sign not provided
        channel.mSign = name.back() == '-' ? -1 : 1;
    }
    else if (LLStringUtil::startsWith(name, "BUTTON_"))
    {
        channel.mType = LLGameControl::InputChannel::Type::TYPE_BUTTON;
        // Decimal postfix is only one or two characters
        channel.mIndex = atoi(name.substr(7).c_str());
    }

    return channel;
}

// static
U8 LLGameControl::axisOutputFromName(const std::string& name)
{
    if (name == INPUT_AXIS_TRIGGERS)
    {
        return AXIS_OUTPUT_TRIGGER_PAIR;
    }
    InputChannel channel = channelFromInputName(name);
    if (channel.isAxis() && channel.mIndex < NUM_AXES)
    {
        return channel.mIndex;
    }
    return AXIS_OUTPUT_NONE; // "AXIS_NONE" or anything unrecognized
}

// static
std::string LLGameControl::axisOutputName(U8 code)
{
    if (code == AXIS_OUTPUT_TRIGGER_PAIR)
    {
        return INPUT_AXIS_TRIGGERS;
    }
    if (code < NUM_AXES)
    {
        return InputChannel(InputChannel::TYPE_AXIS, code).getRemoteName();
    }
    return "AXIS_NONE";
}

// static
LLGameControl::AgentActions LLGameControl::computeAgentActions()
{
    return g_manager.computeAgentActions();
}

// static
void LLGameControl::setExternalInput(U32 action_flags, U32 buttons, bool is_running)
{
    g_manager.setExternalInput(action_flags, buttons, is_running);
}

// static
void LLGameControl::setMouseCursorPosition(S32 pixel_x, S32 pixel_y, S32 rect_width, S32 rect_height)
{
    g_manager.setMouseCursorPosition(pixel_x, pixel_y, rect_width, rect_height);
}

// static
void LLGameControl::setMouseCursorButtons(bool left_down, bool right_down)
{
    g_manager.setMouseCursorButtons(left_down, right_down);
}

//static
void LLGameControl::updateResendPeriod()
{
    // we expect this method to be called right after data is sent
    g_finalState.mPrevAxes = g_finalState.mAxes;
    g_finalState.mPrevSemanticAxes = g_finalState.mSemanticAxes;
    // resend starts at FIRST_RESEND_PERIOD and expands by RESEND_EXPANSION_RATE on each resend
    if (g_nextResendPeriod == 0)
    {
        g_nextResendPeriod = llmax(FIRST_RESEND_PERIOD, getMinSendPeriod());
    }
    else
    {
        g_nextResendPeriod *= RESEND_EXPANSION_RATE;
    }
    g_nextSend = (U64)totalTime() + std::max(g_nextResendPeriod, getMinSendPeriod());
}

//static
U8 LLGameControl::getNextPacketNum()
{
    return g_packetNum++;
}

//static
U8 LLGameControl::numSemanticAxesForMode(AgentControlMode mode)
{
    switch (mode)
    {
        case CONTROL_MODE_AVATAR:
        case CONTROL_MODE_MOUSELOOK:
        case CONTROL_MODE_CAPTIVE:
            return NUM_SEMANTIC_AXES;
        case CONTROL_MODE_CURSOR:
            return NUM_CURSOR_SEMANTIC_AXES;
        case CONTROL_MODE_FLYCAM:
            return FLYCAM_NUM_CHANNELS;
        case CONTROL_MODE_NONE:
        default:
            return 0;
    }
}

// static
U8 LLGameControl::numSemanticButtonsForMode(AgentControlMode mode)
{
    if (mode == CONTROL_MODE_NONE)
    {
        return 0;
    }
    U8 count = 0;
    for (const auto& label_and_slot : getDefaultButtonSemanticSlots(mode))
    {
        U8 slot = label_and_slot.second;
        if ((U8)(slot + 1) > count)
        {
            count = (U8)(slot + 1);
        }
    }
    return count;
}

// static
std::string LLGameControl::semanticAxisName(AgentControlMode mode, U8 slot)
{
    static const char* const AVATAR_FAMILY_NAMES[NUM_SEMANTIC_AXES] =
        { "AXIS_STRAFE", "AXIS_ADVANCE", "AXIS_TURN", "AXIS_LOOK", "AXIS_RISE" };
    static const char* const CURSOR_NAMES[NUM_CURSOR_SEMANTIC_AXES] =
        { "CURSOR_DX", "CURSOR_DY", "CURSOR_PX", "CURSOR_PY", "CURSOR_NX", "CURSOR_NY" };
    static const char* const FLYCAM_NAMES[FLYCAM_NUM_CHANNELS] =
        { "FLYCAM_AXIS_TRUCK", "FLYCAM_AXIS_DOLLY", "FLYCAM_AXIS_PAN", "FLYCAM_AXIS_TILT",
          "FLYCAM_AXIS_BOOM", "FLYCAM_AXIS_ROLL", "FLYCAM_AXIS_ZOOM" };

    switch (mode)
    {
        case CONTROL_MODE_AVATAR:
        case CONTROL_MODE_MOUSELOOK:
        case CONTROL_MODE_CAPTIVE:
            if (slot < NUM_SEMANTIC_AXES)
            {
                return AVATAR_FAMILY_NAMES[slot];
            }
            break;
        case CONTROL_MODE_CURSOR:
            if (slot < NUM_CURSOR_SEMANTIC_AXES)
            {
                return CURSOR_NAMES[slot];
            }
            break;
        case CONTROL_MODE_FLYCAM:
            if (slot < FLYCAM_NUM_CHANNELS)
            {
                return FLYCAM_NAMES[slot];
            }
            break;
        case CONTROL_MODE_NONE:
        default:
            break;
    }
    return LLStringUtil::null;
}

// static
std::string LLGameControl::semanticButtonName(AgentControlMode mode, U8 slot)
{
    if (mode == CONTROL_MODE_NONE || slot >= numSemanticButtonsForMode(mode))
    {
        return LLStringUtil::null;
    }

    // Find the action 'mode's default mapping assigned this semantic slot to
    // (getDefaultButtonSemanticSlots() maps each default-bound action label to its
    // stable slot), e.g. "Toggle sit" for Avatar slot 2 (BUTTON_WEST). Slots the
    // default mapping leaves unassigned fall back to a generic name.
    for (const auto& label_and_slot : getDefaultButtonSemanticSlots(mode))
    {
        if (label_and_slot.second == slot)
        {
            return label_and_slot.first;
        }
    }
    return llformat("MODE_BUTTON_%d", (S32)slot);
}

// static
bool LLGameControl::parseDeviceOptions(const std::string& options, std::string& name,
    std::vector<LLGameControl::Options::AxisOptions>& axis_options,
    std::vector<U8>& axis_map, std::vector<U8>& button_map)
{
    if (options.empty())
        return false;

    name.clear();
    axis_options.resize(NUM_AXES);
    axis_map.resize(NUM_AXES);
    button_map.resize(NUM_BUTTONS);

    for (size_t i = 0; i < NUM_AXES; ++i)
    {
        axis_options[i].resetToDefaults();
        axis_map[i] = (U8)i;
    }

    for (size_t i = 0; i < NUM_BUTTONS; ++i)
    {
        button_map[i] = (U8)i;
    }

    std::map<std::string, std::string> pairs;
    if (!parse(pairs, options))
    {
        LL_WARNS("SDL3") << "Invalid options: '" << options << "'" << LL_ENDL;
        return false;
    }

    std::map<std::string, std::string> axis_string_options;
    if (!parse(axis_string_options, pairs["axis_options"]))
    {
        LL_WARNS("SDL3") << "Invalid axis_options: '" << pairs["axis_options"] << "'" << LL_ENDL;
        return false;
    }

    std::map<std::string, std::string> axis_string_map;
    if (!parse(axis_string_map, pairs["axis_map"]))
    {
        LL_WARNS("SDL3") << "Invalid axis_map: '" << pairs["axis_map"] << "'" << LL_ENDL;
        return false;
    }

    std::map<std::string, std::string> button_string_map;
    if (!parse(button_string_map, pairs["button_map"]))
    {
        LL_WARNS("SDL3") << "Invalid button_map: '" << pairs["button_map"] << "'" << LL_ENDL;
        return false;
    }

    name = pairs["name"];

    for (size_t i = 0; i < NUM_AXES; ++i)
    {
        std::string key = std::to_string(i);

        std::string one_axis_options = axis_string_options[key];
        if (!one_axis_options.empty())
        {
            axis_options[i].loadFromString(one_axis_options);
        }

        std::string value = axis_string_map[key];
        if (!value.empty())
        {
            U32 number;
            // Output codes cover the canonical axes plus the None and trigger-pair
            // sentinels (see LLGameControl::AXIS_OUTPUT_*).
            if (!LLStringUtil::convertToU32(value, number) || number >= NUM_AXIS_OUTPUTS
                || std::to_string(number) != value)
            {
                LL_WARNS("SDL3") << "Invalid axis mapping: " << i << "->" << value << LL_ENDL;
            }
            else
            {
                axis_map[i] = (U8)number;
            }
        }
    }

    for (size_t i = 0; i < NUM_BUTTONS; ++i)
    {
        std::string value = button_string_map[std::to_string(i)];
        if (!value.empty())
        {
            U32 number;
            if (!LLStringUtil::convertToU32(value, number) || number >= NUM_BUTTONS
                || std::to_string(number) != value)
            {
                LL_WARNS("SDL3") << "Invalid button mapping: " << i << "->" << value << LL_ENDL;
            }
            else
            {
                button_map[i] = (U8)number;
            }
        }
    }

    return true;
}

// static
std::string LLGameControl::stringifyDeviceOptions(const std::string& name,
    const std::vector<LLGameControl::Options::AxisOptions>& axis_options,
    const std::vector<U8>& axis_map, const std::vector<U8>& button_map,
    bool force_empty)
{
    std::list<std::string> options;

    auto opts2str = [](size_t i, const Options::AxisOptions& options) -> std::string
        {
            std::string string = options.saveToString();
            return string.empty() ? string : llformat("%u:%s", i, string.c_str());
        };

    std::string axis_options_string = LLStringUtil::join<std::vector<Options::AxisOptions>, Options::AxisOptions>(axis_options, opts2str);
    if (!axis_options_string.empty())
    {
        options.push_back("axis_options:{" + axis_options_string + "}");
    }

    auto map2str = [](size_t index, const U8& value) -> std::string
        {
            return value == index ? LLStringUtil::null : llformat("%u:%u", index, value);
        };

    std::string axis_map_string = LLStringUtil::join<std::vector<U8>, U8>(axis_map, map2str);
    if (!axis_map_string.empty())
    {
        options.push_back("axis_map:{" + axis_map_string + "}");
    }

    std::string button_map_string = LLStringUtil::join<std::vector<U8>, U8>(button_map, map2str);
    if (!button_map_string.empty())
    {
        options.push_back("button_map:{" + button_map_string + "}");
    }

    if (!force_empty && options.empty())
        return LLStringUtil::null;

    // Remove control characters [',', '{', '}'] from name
    std::string safe_name;
    safe_name.reserve(name.size());
    for (char c : name)
    {
        if (c != ',' && c != '{' && c != '}')
        {
            safe_name.push_back(c);
        }
    }
    options.push_front(llformat("name:%s", safe_name.c_str()));

    std::string result = LLStringUtil::join(options);

    return "{" + result + "}";
}

// static
void LLGameControl::initByDefault()
{
    g_sendToServer = true;
    g_agentControlMode = CONTROL_MODE_AVATAR;
    g_gameControlSettings = buildDefaultGameControlSettings();
    g_manager.resetDeviceOptionsToDefaults();
    g_deviceOptions.clear();
}

// static
const std::vector<std::string>& LLGameControl::getSettingKeys()
{
    static const std::vector<std::string> keys = {
        SETTING_GAMECONTROL
    };
    return keys;
}

// static
LLSD LLGameControl::getSettingsAsLLSD()
{
    ensureGameControlSettings();

    // Fold each device's serialized options into GameControl/Devices/<guid>/Config.
    g_manager.rememberDeviceOptions();  // refresh g_deviceOptions from current device state
    for (const auto& [guid, options] : g_deviceOptions)
    {
        if (!options.empty())
        {
            g_gameControlSettings[GC_DEVICES][guid][GC_CONFIG] = options;
        }
    }

    g_gameControlSettings[GC_SENDTOSERVER] = g_sendToServer;

    LLSD result = LLSD::emptyMap();
    result[SETTING_GAMECONTROL] = g_gameControlSettings;
    return result;
}

// static
void LLGameControl::applySettingsFromLLSD(const LLSD& settings)
{
    if (settings.has(SETTING_GAMECONTROL))       g_gameControlSettings = settings[SETTING_GAMECONTROL];
    ensureGameControlSettings();

    // SendDataToServer is nested inside the GameControl map.
    if (g_gameControlSettings.has(GC_SENDTOSERVER))
        g_sendToServer = g_gameControlSettings[GC_SENDTOSERVER].asBoolean();

    // Rebuild the device-options cache from GameControl/Devices/<guid>/Config and
    // apply it to the connected devices.
    g_deviceOptions.clear();
    const LLSD& devices = g_gameControlSettings[GC_DEVICES];
    for (auto it = devices.beginMap(); it != devices.endMap(); ++it)
    {
        if (it->first == GC_DEFAULT_DEVICE)
            continue;  // the "Default" template is not a real device
        std::string config = it->second[GC_CONFIG].asString();
        if (!config.empty())
        {
            g_deviceOptions.emplace(it->first, config);
        }
    }
    g_manager.applyRememberedDeviceOptions();

    // ModeMappings may have changed (e.g. live edits in the preferences panel);
    // force the runtime action lookup to rebuild for the active mode.
    g_manager.rebuildActionLookup(true);
}

// static
void LLGameControl::loadFromSettings()
{
    applySettingsFromLLSD(s_loadSettings(getSettingKeys()));
}

// static
void LLGameControl::saveToSettings()
{
    s_saveSettings(getSettingsAsLLSD());
}

// static
void LLGameControl::setDeviceOptions(const std::string& guid, const Options& options)
{
    g_manager.setDeviceOptions(guid, options);
}

static bool mapLocalStringToTypeAndIndex(const std::string control, LLGameControl::InputChannel::Type& cType, U8& cIndex)
{
    // HACK: needs proper method to map strings to Input Types and Indexes
    for(U8 i = 0;i < 8;i++)
    {
        if(control == ("AXIS_" + std::to_string((U32)i)))
        {
            cIndex = i;
            cType = LLGameControl::InputChannel::Type::TYPE_AXIS;
            return true;
        }
    }

    for(U8 i = 0;i < 32;i++)
    {
        if(control == ("BUTTON_" + std::to_string((U32)i)))
        {
            cIndex = i;
            cType = LLGameControl::InputChannel::Type::TYPE_BUTTON;
            return true;
        }
    }
    // /HACK
    return false;
}

// virtual, from LLGameControllerBindingToStringHandler
std::string LLGameControl::getBindingAsString(const std::string& control) const
{
    if(!hasHandlingDevice()) {
        return std::string();
    }

    InputChannel::Type cType = InputChannel::Type::TYPE_NONE;
    U8 cIndex = 255;
    if(!mapLocalStringToTypeAndIndex(control, cType, cIndex))
    {
        return std::string();
    }

    if(cType == InputChannel::Type::TYPE_NONE)
    {
        return std::string();
    }

    const LLGameControl::Device* device = g_manager.getLastActiveDevice();

    if(!device)
    {
        return std::string();
    }

    SDL_Gamepad* gp = SDL_GetGamepadFromID(device->getJoystickID());

    if(cType == InputChannel::Type::TYPE_AXIS)
    {
        U8 axis = device->getOptions().unmapAxis(cIndex);
        return std::to_string((SDL_GamepadAxis)axis);
    }
    else
    {
        U8 button = device->getOptions().unmapButton(cIndex);
        if(button < 4)
        {
            return std::to_string(SDL_GetGamepadButtonLabel(gp, (SDL_GamepadButton)button));
        }
        return std::to_string((SDL_GamepadButton)button);

    }
}

// virtual, from LLGameControllerBindingToStringHandler
bool LLGameControl::hasHandlingDevice() const
{
    return !g_manager.mDevices.empty();
}
