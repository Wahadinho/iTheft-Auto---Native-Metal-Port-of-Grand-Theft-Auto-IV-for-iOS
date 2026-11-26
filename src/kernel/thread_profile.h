#pragma once

#include <chrono>
#include <cstdint>

// RELIBERTY_THREAD_LOG (or the live file `thread_log`): what every guest thread spends its time on,
// once a second per thread that did anything: CPU time, file reads, and the time it was blocked
// in sleeps, waits and contended critical sections, each by the guest call site and the two
// frames above it (the game calls the kernel through thin wrappers).
// Made to find what paces the game's streaming while driving (issue #34). Dev builds only.
namespace ThreadProfile
{
    enum class Kind : uint8_t { Sleep, Wait, CriticalSection, Count };

    bool Enabled();
    // Called on each guest thread as it starts (its entry function and argument).
    void SetEntry(uint32_t function, uint32_t argument);
    void Read(uint32_t bytes, std::chrono::steady_clock::duration duration);
    void Blocked(Kind kind, uint32_t caller, uint32_t stack, std::chrono::steady_clock::duration duration);

    // Times the enclosing block as `kind`, called from `caller` (the guest lr) with the guest stack
    // pointer `stack` (r1), whose back chain gives the frames above.
    struct Scope
    {
        Scope(Kind kind, uint32_t caller, uint32_t stack) : kind(kind), caller(caller), stack(stack), active(Enabled())
        {
            if (active)
                start = std::chrono::steady_clock::now();
        }
        ~Scope()
        {
            if (active)
                Blocked(kind, caller, stack, std::chrono::steady_clock::now() - start);
        }
        Kind kind;
        uint32_t caller;
        uint32_t stack;
        bool active;
        std::chrono::steady_clock::time_point start{};
    };
}
