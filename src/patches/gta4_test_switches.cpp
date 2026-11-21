// Switches for reproducible tests (dev builds).
//
// RELIBERTY_NO_TRAFFIC: no random cars, parked cars or pedestrians, so a recorded drive replays
// the same way every time (issue #7: a single car where the recording had none ruined the
// replay). Forces the multipliers that the script commands SET_RANDOM_CAR_DENSITY_MULTIPLIER
// (0x82A2FC30), SET_PARKED_CAR_DENSITY_MULTIPLIER (0x82A2FC34) and SET_PED_DENSITY_MULTIPLIER
// (0x82A30E74) write to zero every frame; cars and people already spawned stay until the game
// removes them. Live: the file `no_traffic` in the debug directory.

#include <stdafx.h>
#include "gta4_test_switches.h"
#include <kernel/memory.h>
#include <os/logger.h>

void TestSwitches::PerFrame()
{
    if (!Debug::kEnabled)
        return;
    static const bool s_noTraffic = Debug::Get("NO_TRAFFIC") != nullptr;
    static uint32_t s_frame = 0;
    static bool s_live = false;
    if ((++s_frame % 30) == 0 && !s_noTraffic)
    {
        std::error_code ec;
        const bool live = std::filesystem::exists(Debug::Live("no_traffic"), ec);
        if (live != s_live)
            LOGF_IMPL(Utility, "Test", "no traffic: {}", live ? "on" : "off");
        s_live = live;
    }
    if (!s_noTraffic && !s_live)
        return;
    for (const uint32_t address : { 0x82A2FC30u, 0x82A2FC34u, 0x82A30E74u })
        *reinterpret_cast<be<float>*>(g_memory.base + address) = 0.0f;
}
