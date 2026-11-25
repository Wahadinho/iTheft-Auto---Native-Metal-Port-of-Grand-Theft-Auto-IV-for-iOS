// 1:1 camera look (mouse, gyro; issue #26). The game turns the camera only through the look
// stick: an 8-bit axis, a 0.25 deadzone, a curve, then a heading/pitch velocity that is smoothed
// towards the stick's target rate and capped. None of that can give a 1:1 turn, so the hooks add
// the look delta (hid::TakeLookDelta, radians) straight to the camera's angles after the game's
// own update. The stick keeps working: both add up.
//
// CCamFollowPed (on foot), update sub_824F7F40, camera in r31: pitch +772 (clamped to f19..f24),
// heading +776 (wrapped to +-pi), heading/pitch velocity +780/+784. At 0x824F8928 both angles are
// final for the frame; the view direction is built from them right after. f31 is the desired
// pitch the camera keeps for the next frame.
//
// CCamAimWeapon (aiming), look input in sub_82501D88, camera in r31: pitch +504, heading +508, their
// velocities +512 / +516, smoothed with an acceleration ramp (+520). At 0x82502158 both angles are
// final; when locked on a target (r28) the camera aims at it instead and the look delta is left out.
//
// The heading also chases the ped: each frame the camera aims at the heading from its last
// position to the ped (adjusted by sub_824F41E8, which swings it behind a moving ped), as the
// rate f29 = (desired - heading) / dt (0x824F857C), on top of the stick's rate. While the ped
// walks this pulls a 1:1 turn back almost completely within a second, so for kFollowHold after the
// last look input f29 is zero: the camera orbits the ped at the heading it was given, as in PC
// games. The stick keeps the game's behaviour.

#include <stdafx.h>
#include <cpu/ppc_context.h>
#include <kernel/memory.h>
#include <hid/hid.h>
#include <os/logger.h>
#include <debugging/debug_options.h>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <numbers>

namespace
{
    float LoadFloat(uint32_t address)
    {
        return std::bit_cast<float>(ByteSwap(*reinterpret_cast<const uint32_t*>(g_memory.base + address)));
    }

    void StoreFloat(uint32_t address, float value)
    {
        *reinterpret_cast<uint32_t*>(g_memory.base + address) = ByteSwap(std::bit_cast<uint32_t>(value));
    }

    float WrapAngle(float angle)
    {
        constexpr float pi = std::numbers::pi_v<float>;
        if (angle > pi)
            angle -= 2.0f * pi;
        else if (angle < -pi)
            angle += 2.0f * pi;
        return angle;
    }

    constexpr auto kFollowHold = std::chrono::seconds(2);
    std::chrono::steady_clock::time_point g_lastLook;
    std::atomic<int64_t> g_lastCameraUpdateNs{ 0 };

    int64_t NowNs()
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // RELIBERTY_CAMERA_LOOK_LOG: log the angles of every camera update that took a delta.
    bool LogEnabled()
    {
        static const bool enabled = Debug::Get("CAMERA_LOOK_LOG") != nullptr;
        return enabled;
    }
}

void GTA4_FollowPedLook(PPCRegister& r31, PPCRegister& f19, PPCRegister& f24, PPCRegister& f31)
{
    g_lastCameraUpdateNs = NowNs();

    float yaw, pitch;
    const bool took = hid::TakeLookDelta(yaw, pitch);
    if (LogEnabled())
    {
        // Every update, with or without a delta, and the time since the last one (pacing).
        static int64_t s_frameNs = 0;
        const int64_t nowNs = NowNs();
        LOGF_IMPL(Utility, "CameraLook", "pace d={:.6f} frame={:.3f}", took ? yaw : 0.0f, (nowNs - s_frameNs) * 1e-6);
        s_frameNs = nowNs;
    }
    if (!took)
        return;

    g_lastLook = std::chrono::steady_clock::now();

    const uint32_t camera = r31.u32;
    // Turning right lowers the heading (the stick's X is negated in sub_824F13E0).
    const float heading = WrapAngle(LoadFloat(camera + 776) - yaw);
    const float pitchAngle = std::clamp(LoadFloat(camera + 772) + pitch, float(f24.f64), float(f19.f64));
    StoreFloat(camera + 776, heading);
    StoreFloat(camera + 772, pitchAngle);
    // f31 is the desired pitch the camera keeps for the next frame (its direction at +64 is built
    // from it right after this point); without it the pitch is pulled back to where it was.
    f31.f64 = std::clamp(float(f31.f64) + pitch, float(f24.f64), float(f19.f64));

    if (LogEnabled())
        LOGF_IMPL(Utility, "CameraLook", "follow-ped cam=0x{:08X} heading={:.6f} pitch={:.6f} (d {:.6f} {:.6f}, pitch {:.3f}..{:.3f}) vel={:.5f}",
            camera, heading, pitchAngle, yaw, pitch, f24.f64, f19.f64, LoadFloat(camera + 780));
}

void GTA4_AimWeaponLook(PPCRegister& r31, PPCRegister& r28)
{
    g_lastCameraUpdateNs = NowNs();

    if ((r28.u32 & 0xFF) != 0)
        return;

    float yaw, pitch;
    if (!hid::TakeLookDelta(yaw, pitch))
        return;

    constexpr float kPitchLimit = 1.45f;
    const uint32_t camera = r31.u32;
    const float heading = WrapAngle(LoadFloat(camera + 508) - yaw);
    const float pitchAngle = std::clamp(LoadFloat(camera + 504) + pitch, -kPitchLimit, kPitchLimit);
    StoreFloat(camera + 508, heading);
    StoreFloat(camera + 504, pitchAngle);

    if (LogEnabled())
        LOGF_IMPL(Utility, "CameraLook", "aim cam=0x{:08X} heading={:.6f} pitch={:.6f} (d {:.6f} {:.6f})",
            camera, heading, pitchAngle, yaw, pitch);
}

// sub_824F7F40 after f29 (the heading rate that chases the ped) is computed.
void GTA4_FollowPedHoldHeading(PPCRegister& f29)
{
    if (std::chrono::steady_clock::now() - g_lastLook < kFollowHold)
        f29.f64 = 0.0;
}

// True while a hooked camera takes the look delta (gta4_controls.cpp turns it into look-stick
// deflection otherwise).
bool GTA4_CameraLookActive()
{
    return NowNs() - g_lastCameraUpdateNs.load() < 100'000'000;
}
