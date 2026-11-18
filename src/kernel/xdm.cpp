#include <stdafx.h>
#include "xdm.h"
#include "freelist.h"
#include <unordered_set>

Mutex g_kernelLock;

static std::mutex g_liveObjectsLock;
static std::unordered_set<uint32_t> g_liveObjects;

void RegisterKernelObject(KernelObject* obj)
{
    if (obj == nullptr)
        return;
    std::lock_guard lock(g_liveObjectsLock);
    g_liveObjects.insert(g_memory.MapVirtual(obj));
}

void DestroyKernelObject(KernelObject* obj)
{
    {
        std::lock_guard lock(g_liveObjectsLock);
        g_liveObjects.erase(g_memory.MapVirtual(obj));
    }
    obj->~KernelObject();
    g_userHeap.Free(obj);
}

uint32_t GetKernelHandle(KernelObject* obj)
{
    assert(obj != GetInvalidKernelObject());
    return g_memory.MapVirtual(obj);
}

void DestroyKernelObject(uint32_t handle)
{
    DestroyKernelObject(GetKernelObject(handle));
}

bool IsKernelObject(uint32_t handle)
{
    if ((handle & 0x80000000) == 0)
        return false;
    std::lock_guard lock(g_liveObjectsLock);
    return g_liveObjects.count(handle) != 0;
}

bool IsKernelObject(void* obj)
{
    return IsKernelObject(g_memory.MapVirtual(obj));
}

bool IsInvalidKernelObject(void* obj)
{
    return obj == GetInvalidKernelObject();
}
