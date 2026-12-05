#include "vulkan_check.h"

#include <SDL3/SDL.h>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>

#include <vector>

namespace VulkanCheck
{
    Result Run()
    {
#ifdef _WIN32
        const char* names[] = { "vulkan-1.dll" };
#else
        const char* names[] = { "libvulkan.so.1", "libvulkan.so" };
#endif
        SDL_SharedObject* loader = nullptr;
        for (const char* name : names)
        {
            if ((loader = SDL_LoadObject(name)) != nullptr)
                break;
        }
        if (loader == nullptr)
            return { false, "no Vulkan driver" };

        Result result{ false, "no GPU with Vulkan 1.2" };
        auto getProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_LoadFunction(loader, "vkGetInstanceProcAddr"));
        auto createInstance = getProc != nullptr
            ? reinterpret_cast<PFN_vkCreateInstance>(getProc(nullptr, "vkCreateInstance")) : nullptr;
        VkInstance instance = VK_NULL_HANDLE;
        VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
        app.pApplicationName = "reliberty-builder";
        app.apiVersion = VK_API_VERSION_1_2;
        VkInstanceCreateInfo info{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
        info.pApplicationInfo = &app;
        if (createInstance != nullptr && createInstance(&info, nullptr, &instance) == VK_SUCCESS)
        {
            auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(getProc(instance, "vkEnumeratePhysicalDevices"));
            auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(getProc(instance, "vkGetPhysicalDeviceProperties"));
            auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(getProc(instance, "vkDestroyInstance"));
            uint32_t count = 0;
            if (enumerate != nullptr && properties != nullptr && enumerate(instance, &count, nullptr) == VK_SUCCESS && count > 0)
            {
                std::vector<VkPhysicalDevice> devices(count);
                enumerate(instance, &count, devices.data());
                // The best device: a discrete GPU before an integrated one before anything else
                // (software renderers such as llvmpipe last).
                auto rank = [](VkPhysicalDeviceType type)
                {
                    switch (type)
                    {
                    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 3;
                    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 2;
                    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 1;
                    default: return 0;
                    }
                };
                VkPhysicalDeviceProperties best{};
                bool found = false;
                for (VkPhysicalDevice device : devices)
                {
                    VkPhysicalDeviceProperties props{};
                    properties(device, &props);
                    if (props.apiVersion < VK_API_VERSION_1_2)
                        continue;
                    if (!found || rank(props.deviceType) > rank(best.deviceType))
                        best = props;
                    found = true;
                }
                if (found)
                {
                    result.ok = true;
                    // Without the driver Mesa appends ("AMD Radeon 760M Graphics (RADV PHOENIX)").
                    std::string name = best.deviceName;
                    if (const size_t paren = name.find(" ("); paren != std::string::npos && name.back() == ')')
                        name.resize(paren);
                    result.text = name + ", Vulkan " + std::to_string(VK_API_VERSION_MAJOR(best.apiVersion)) +
                        "." + std::to_string(VK_API_VERSION_MINOR(best.apiVersion));
                    if (best.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)
                        result.text += " (software: the game will be very slow)";
                }
            }
            if (destroy != nullptr)
                destroy(instance, nullptr);
        }
        SDL_UnloadObject(loader);
        return result;
    }
}
