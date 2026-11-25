#include "hid.h"
#include <ui/game_window.h>
#include <user/config.h>
#include <chrono>
#include <mutex>

hid::EInputDevice hid::g_inputDevice;
hid::EInputDevice hid::g_inputDeviceController;
hid::EInputDeviceExplicit hid::g_inputDeviceExplicit;

uint16_t hid::g_prohibitedButtons;
bool hid::g_isLeftStickProhibited;
bool hid::g_isRightStickProhibited;

void hid::SetProhibitedInputs(uint16_t wButtons, bool leftStick, bool rightStick)
{
    hid::g_prohibitedButtons = wButtons;
    hid::g_isLeftStickProhibited = leftStick;
    hid::g_isRightStickProhibited = rightStick;
}

bool hid::IsInputAllowed()
{
    return GameWindow::s_isFocused || Config::AllowBackgroundInput;
}

bool hid::IsInputDeviceController()
{
    return hid::g_inputDevice != hid::EInputDevice::Keyboard &&
        hid::g_inputDevice != hid::EInputDevice::Mouse;
}

namespace
{
    std::mutex g_lookMutex;
    float g_lookYaw;
    float g_lookPitch;
    std::chrono::steady_clock::time_point g_lookLastTake;
}

void hid::AddLookDelta(float yaw, float pitch)
{
    std::lock_guard lock(g_lookMutex);

    // No camera has taken input for a while: drop it rather than turn by all of it later.
    if (std::chrono::steady_clock::now() - g_lookLastTake > std::chrono::milliseconds(250))
    {
        g_lookYaw = 0.0f;
        g_lookPitch = 0.0f;
        return;
    }

    g_lookYaw += yaw;
    g_lookPitch += pitch;
}

bool hid::TakeLookDelta(float& yaw, float& pitch)
{
    std::lock_guard lock(g_lookMutex);

    g_lookLastTake = std::chrono::steady_clock::now();
    yaw = g_lookYaw;
    pitch = g_lookPitch;
    g_lookYaw = 0.0f;
    g_lookPitch = 0.0f;

    return yaw != 0.0f || pitch != 0.0f;
}
