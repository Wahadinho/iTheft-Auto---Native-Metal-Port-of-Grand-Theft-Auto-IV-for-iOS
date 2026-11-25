#include <stdafx.h>
#include "gyro.h"
#include "hid.h"
#include <user/config.h>
#include <os/logger.h>
#include <debugging/debug_options.h>
#include <algorithm>
#include <cstdio>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

namespace
{
    // Bias: while the corrected rate stays under kStillRate for kStillTime, the bias follows the
    // raw rate slowly (a resting controller still reads a small rate that drifts with temperature).
    constexpr float kStillRate = 0.04f;     // rad/s
    constexpr float kStillTime = 0.5f;      // s
    constexpr float kBiasFollow = 0.5f;     // per second while still
    // Soft tightening: rates under kTightRate are scaled down (by rate / kTightRate), so a hand
    // holding still does not creep, while real motion is untouched.
    constexpr float kTightRate = 0.01f;     // rad/s
    // Player space: how far the yaw of a tilted controller may count beyond its world yaw.
    constexpr float kYawRelax = 1.41f;
    // Gravity low-pass (per second).
    constexpr float kGravityFollow = 4.0f;

    struct State
    {
        std::mutex mutex;
        uint64_t lastTimestampNs = 0;
        float bias[3] = {};
        float stillTime = 0.0f;
        float gravity[3] = { 0.0f, -1.0f, 0.0f }; // pointing down, controller level
        bool gravityValid = false;
        float acceleration[3] = {};
        bool accelerationNew = false;
    };

    State g_state;

    // RELIBERTY_GYRO_SIM replaces the controllers' samples (mixing two sensor clocks breaks the timing).
    std::atomic<bool> g_simulating{ false };

    float Length(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

    float Tighten(float rate)
    {
        const float magnitude = std::fabs(rate);
        return magnitude < kTightRate ? rate * (magnitude / kTightRate) : rate;
    }
}

float hid::gyro::SensitivityMultiplier()
{
    const float steps = std::clamp(float(Config::GyroSensitivity), 0.0f, 10.0f);
    return 1.5f * std::exp2((steps - 5.0f) / 2.5f);
}

void hid::gyro::Reset()
{
    std::lock_guard lock(g_state.mutex);
    g_state.lastTimestampNs = 0;
    g_state.bias[0] = g_state.bias[1] = g_state.bias[2] = 0.0f;
    g_state.stillTime = 0.0f;
    g_state.gravityValid = false;
}

static void ProcessAcceleration(const float acceleration[3])
{
    std::lock_guard lock(g_state.mutex);
    std::copy(acceleration, acceleration + 3, g_state.acceleration);
    g_state.accelerationNew = true;
}

static void Process(const float raw[3], uint64_t timestampNs)
{
    if (!Config::GyroAim)
        return;

    float yaw = 0.0f, pitch = 0.0f;
    {
        std::lock_guard lock(g_state.mutex);
        State& s = g_state;
        const uint64_t previous = s.lastTimestampNs;
        s.lastTimestampNs = timestampNs;
        if (previous == 0 || timestampNs <= previous)
            return;
        // A gap (sensor reports paused, controller asleep) counts as one normal sample.
        const float dt = std::min(float(double(timestampNs - previous) * 1e-9), 0.02f);

        // Gravity from the accelerometer (it reads the reaction to gravity, pointing up).
        if (s.accelerationNew)
        {
            s.accelerationNew = false;
            const float length = Length(s.acceleration);
            if (length > 1.0f)
            {
                const float down[3] = { -s.acceleration[0] / length, -s.acceleration[1] / length, -s.acceleration[2] / length };
                const float k = s.gravityValid ? std::min(1.0f, kGravityFollow * dt) : 1.0f;
                for (int i = 0; i < 3; i++)
                    s.gravity[i] += (down[i] - s.gravity[i]) * k;
                const float g = Length(s.gravity);
                for (int i = 0; i < 3; i++)
                    s.gravity[i] /= g;
                s.gravityValid = true;
            }
        }

        float rate[3];
        for (int i = 0; i < 3; i++)
            rate[i] = raw[i] - s.bias[i];
        if (Length(rate) < kStillRate)
        {
            s.stillTime += dt;
            if (s.stillTime >= kStillTime)
            {
                const float k = std::min(1.0f, kBiasFollow * dt);
                for (int i = 0; i < 3; i++)
                {
                    s.bias[i] += (raw[i] - s.bias[i]) * k;
                    rate[i] = raw[i] - s.bias[i];
                }
            }
        }
        else
            s.stillTime = 0.0f;

        // Yaw: positive turns the controller counter-clockwise seen from above (left).
        float turn;
        if (Config::GyroSpace.Value == "Yaw" || !s.gravityValid)
            turn = rate[1];
        else
        {
            // Player space: the turn around the world's vertical, but a tilted controller's own yaw
            // and roll count up to kYawRelax as much, so it never feels dead (Jibb Smart's gyro guide).
            const float world = -(s.gravity[1] * rate[1] + s.gravity[2] * rate[2]);
            turn = std::copysign(std::min(std::fabs(world) * kYawRelax, std::sqrt(rate[1] * rate[1] + rate[2] * rate[2])), world);
        }

        const float multiplier = hid::gyro::SensitivityMultiplier();
        yaw = -Tighten(turn) * dt * multiplier;
        pitch = Tighten(rate[0]) * dt * multiplier * (Config::GyroInvertY ? -1.0f : 1.0f);
    }

    if (yaw != 0.0f || pitch != 0.0f)
        hid::AddGyroDelta(yaw, pitch);
}

void hid::gyro::OnAccel(const float acceleration[3])
{
    if (!g_simulating)
        ProcessAcceleration(acceleration);
}

void hid::gyro::OnGyro(const float raw[3], uint64_t timestampNs)
{
    if (!g_simulating)
        Process(raw, timestampNs);
}

void hid::gyro::StartSimulation()
{
    if constexpr (!Debug::kEnabled)
        return;
    const char* value = Debug::Get("GYRO_SIM");
    float yaw = 0.0f, pitch = 0.0f;
    if (value == nullptr || sscanf(value, "%f,%f", &yaw, &pitch) < 1)
        return;
    LOGF_UTILITY("Gyro simulation: {} rad/s right, {} rad/s up", yaw, pitch);
    g_simulating = true;
    std::thread([yaw, pitch]
    {
        const float level[3] = { 0.0f, 9.80665f, 0.0f };
        const float rate[3] = { pitch, -yaw, 0.0f };
        for (;;)
        {
            const uint64_t now = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
            ProcessAcceleration(level);
            Process(rate, now);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }).detach();
}
