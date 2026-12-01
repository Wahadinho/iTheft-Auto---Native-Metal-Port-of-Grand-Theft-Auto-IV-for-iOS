#pragma once

#ifdef _WIN32
#include <windows.h>
#endif

// A Windows build running under Wine is a Linux process: the Win32 AWE calls are stubs, and the
// guest physical views are mapped with the same memfd the native Linux build uses.
inline bool DetectWine()
{
#ifdef _WIN32
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll != nullptr && GetProcAddress(ntdll, "wine_get_version") != nullptr;
#else
    return false;
#endif
}
