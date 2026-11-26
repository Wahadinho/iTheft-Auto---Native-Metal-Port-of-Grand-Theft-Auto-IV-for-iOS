#pragma once

#include <cstdint>

// Native gyro aim (issue #26): sensor samples of the active controller become camera turns
// (hid::AddGyroDelta), which only the aiming cameras take. Off unless [Gyro] GyroAim is set.
namespace hid::gyro
{
    // SDL sensor axes (rad/s; m/s^2): x right, y up, z towards the player.
    void OnGyro(const float rate[3], uint64_t timestampNs);
    void OnAccel(const float acceleration[3]);

    // A different controller became active: forget its timing, bias and gravity.
    void Reset();

    // Camera radians per radian the controller turns, for Config::GyroSensitivity
    // (0..10, 5 = 1.5, x2 every 2.5 steps).
    float SensitivityMultiplier();

    // RELIBERTY_GYRO_SIM=<yaw rad/s>,<pitch rad/s> (dev builds): synthetic samples at 1 kHz from a
    // level controller turning at that rate (positive: right, up), through the same processing.
    void StartSimulation();
}
