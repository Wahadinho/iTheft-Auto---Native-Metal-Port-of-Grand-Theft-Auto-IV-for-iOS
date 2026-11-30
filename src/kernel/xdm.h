#pragma once

#include "heap.h"
#include "memory.h"

#define OBJECT_SIGNATURE           (uint32_t)'XBOX'
#define GUEST_INVALID_HANDLE_VALUE 0xFFFFFFFF

#ifndef _WIN32

#define S_OK                       0x00000000
#define FALSE                      0x00000000
#define TRUE                       0x00000001
#define STATUS_SUCCESS             0x00000000
#define STATUS_WAIT_0              0x00000000
#define STATUS_USER_APC            0x000000C0
#define STATUS_TIMEOUT             0x00000102
#define STATUS_NOT_IMPLEMENTED     0xC0000002
#define STATUS_MUTANT_NOT_OWNED    0xC0000046
#define STATUS_SEMAPHORE_LIMIT_EXCEEDED             0xC0000047
#define STATUS_FAIL_CHECK          0xC0000229
#define INFINITE                   0xFFFFFFFF
#define FILE_ATTRIBUTE_DIRECTORY   0x00000010  
#define FILE_ATTRIBUTE_NORMAL      0x00000080  
#define GENERIC_READ               0x80000000
#define GENERIC_WRITE              0x40000000
#define FILE_READ_DATA             0x0001
#define FILE_SHARE_READ            0x00000001  
#define FILE_SHARE_WRITE           0x00000002
#define CREATE_NEW                 1
#define CREATE_ALWAYS              2
#define OPEN_EXISTING              3
#define INVALID_FILE_SIZE          0xFFFFFFFF
#define INVALID_SET_FILE_POINTER   0xFFFFFFFF
#define INVALID_FILE_ATTRIBUTES    0xFFFFFFFF
#define FILE_BEGIN                 0
#define FILE_CURRENT               1
#define FILE_END                   2
#define ERROR_NO_MORE_FILES        0x12
#define ERROR_NO_SUCH_USER         0x525
#define ERROR_SUCCESS              0x0
#define ERROR_FILE_NOT_FOUND       0x2
#define ERROR_PATH_NOT_FOUND       0x3
#define ERROR_ACCESS_DENIED        0x5
#define ERROR_INVALID_HANDLE       0x6
#define ERROR_INVALID_PARAMETER    0x57
#define ERROR_INVALID_NAME         0x7B
#define ERROR_HANDLE_EOF           0x26
#define ERROR_ALREADY_EXISTS       0xB7
#define ERROR_FILE_EXISTS          0x50
#define ERROR_CALL_NOT_IMPLEMENTED 0x78
#define ERROR_BAD_ARGUMENTS        0xA0
#define ERROR_TOO_MANY_POSTS       0x12A
#define ERROR_DEVICE_NOT_CONNECTED 0x48F
#define PAGE_READWRITE             0x04

typedef union _LARGE_INTEGER {
    struct {
        uint32_t LowPart;
        int32_t HighPart;
    };
    struct {
        uint32_t LowPart;
        int32_t HighPart;
    } u;
    int64_t QuadPart;
} LARGE_INTEGER;

static_assert(sizeof(LARGE_INTEGER) == 8);

typedef struct _FILETIME
{
    uint32_t dwLowDateTime;
    uint32_t dwHighDateTime;
} FILETIME;

static_assert(sizeof(FILETIME) == 8);

typedef struct _WIN32_FIND_DATAA
{
    uint32_t dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    uint32_t nFileSizeHigh;
    uint32_t nFileSizeLow;
    uint32_t dwReserved0;
    uint32_t dwReserved1;
    char cFileName[260];
    char cAlternateFileName[14];
} WIN32_FIND_DATAA;

static_assert(sizeof(WIN32_FIND_DATAA) == 320);

#endif

// Status codes the guest kernel returns. Windows headers define some of these as macros and
// not others; fill in the ones this tree uses either way.
#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS 0x00000000
#endif
#ifndef STATUS_WAIT_0
#define STATUS_WAIT_0 0x00000000
#endif
#ifndef STATUS_TIMEOUT
#define STATUS_TIMEOUT 0x00000102
#endif
#ifndef STATUS_USER_APC
#define STATUS_USER_APC 0x000000C0
#endif
#ifndef STATUS_NOT_IMPLEMENTED
#define STATUS_NOT_IMPLEMENTED 0xC0000002
#endif
#ifndef STATUS_MUTANT_NOT_OWNED
#define STATUS_MUTANT_NOT_OWNED 0xC0000046
#endif
#ifndef STATUS_SEMAPHORE_LIMIT_EXCEEDED
#define STATUS_SEMAPHORE_LIMIT_EXCEEDED 0xC0000047
#endif
#ifndef STATUS_FAIL_CHECK
#define STATUS_FAIL_CHECK 0xC0000229
#endif

// Wake-ups for waits that cannot block on a single object (several objects, or a timeout):
// Event::Set and Semaphore::Release bump a generation counter (a futex) while such waiters exist.
// The waiters register, poll their objects, then sleep on the counter (at most a couple of
// milliseconds, so objects that don't notify, like thread handles, are still seen).
void KernelSignalNotify();
// Polls `poll` (returns true when the wait is satisfied) until it succeeds or timeoutMs passes
// (INFINITE = no limit). Returns false on timeout.
template<typename Poll>
bool KernelSignalWait(Poll&& poll, uint32_t timeoutMs);

struct KernelObject
{
    virtual ~KernelObject() 
    {
    }

    virtual uint32_t Wait(uint32_t timeout) 
    {
        assert(false && "Wait not implemented for this kernel object.");
        return STATUS_TIMEOUT;
    }
};

// Live kernel objects, so handles can be validated (a handle is the object's guest address, and
// many guest pointers look like handles).
void RegisterKernelObject(KernelObject* obj);

template<typename T, typename... Args>
inline T* CreateKernelObject(Args&&... args)
{
    static_assert(std::is_base_of_v<KernelObject, T>);
    T* obj = g_userHeap.AllocPhysical<T>(std::forward<Args>(args)...);
    RegisterKernelObject(obj);
    return obj;
}

template<typename T = KernelObject>
inline T* GetKernelObject(uint32_t handle)
{
    assert(handle != GUEST_INVALID_HANDLE_VALUE);
    return reinterpret_cast<T*>(g_memory.Translate(handle));
}

uint32_t GetKernelHandle(KernelObject* obj);

void DestroyKernelObject(KernelObject* obj);
void DestroyKernelObject(uint32_t handle);

bool IsKernelObject(uint32_t handle);
bool IsKernelObject(void* obj);

bool IsInvalidKernelObject(void* obj);

template<typename T = void>
inline T* GetInvalidKernelObject()
{
    return reinterpret_cast<T*>(g_memory.Translate(GUEST_INVALID_HANDLE_VALUE));
}

extern Mutex g_kernelLock;

template<typename T>
inline T* QueryKernelObject(XDISPATCHER_HEADER& header)
{
    std::lock_guard guard{ g_kernelLock };
    if (header.WaitListHead.Flink != OBJECT_SIGNATURE)
    {
        header.WaitListHead.Flink = OBJECT_SIGNATURE;
        auto* obj = CreateKernelObject<T>(reinterpret_cast<typename T::guest_type*>(&header));
        header.WaitListHead.Blink = g_memory.MapVirtual(obj);

        return obj;
    }

    return static_cast<T*>(g_memory.Translate(header.WaitListHead.Blink.get()));
}

// Get object without initialisation
template<typename T>
inline T* TryQueryKernelObject(XDISPATCHER_HEADER& header)
{
    if (header.WaitListHead.Flink != OBJECT_SIGNATURE)
        return nullptr;

    return static_cast<T*>(g_memory.Translate(header.WaitListHead.Blink.get()));
}