#pragma once

#include <string>

namespace VulkanCheck
{
    struct Result
    {
        bool ok = false;
        std::string text; // the GPU and its Vulkan version, or what is missing (short, for one line)
    };

    // Whether the game can run here: a Vulkan loader with a device that supports Vulkan 1.2
    // (plume, thirdparty/plume). Loads the Vulkan loader itself, so it works with any SDL video
    // driver. Takes up to a second (drivers load): run it off the UI thread.
    Result Run();
}
