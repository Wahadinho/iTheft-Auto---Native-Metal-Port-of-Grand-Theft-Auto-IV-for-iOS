#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <pthread.h>
#endif
#include <stdafx.h>
#include "xma_hw.h"

#include <kernel/heap.h>
#include <kernel/memory.h>
#include <os/logger.h>
#include "xma_decoder.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <atomic>
#include <mutex>
#include <thread>

void Decode(XmaPlayback* playback);
void Consume(XmaPlayback* playback);

namespace XmaHw
{
namespace
{
    constexpr uint32_t kMmioBase = 0x7FEA0000;
    constexpr uint32_t kContextCount = 320;
    constexpr uint32_t kContextSize = 64;

    // Register byte offsets (Xenia: 0x0600 ContextArrayAddress, 0x0606 CurrentContextIndex,
    // 0x0650 kick, 0x0660 lock, 0x0670 clear; ten 32-bit masks each).
    constexpr uint32_t REG_CONTEXT_ARRAY_ADDRESS = 0x1800;
    constexpr uint32_t REG_CURRENT_CONTEXT_INDEX = 0x1818;
    constexpr uint32_t REG_NEXT_CONTEXT_INDEX = 0x181C;
    constexpr uint32_t REG_CONTEXT_KICK = 0x1940;
    constexpr uint32_t REG_CONTEXT_LOCK = 0x1980;
    constexpr uint32_t REG_CONTEXT_CLEAR = 0x19C0;

    uint32_t g_arrayGuest = 0;
    std::mutex g_allocMutex;
    std::array<bool, kContextCount> g_allocated{};
    std::array<std::atomic<bool>, kContextCount> g_enabled{};
    std::array<XmaPlayback*, kContextCount> g_playbacks{}; // host decoder state per context
    std::atomic<uint32_t> g_kicks{ 0 }, g_blocks{ 0 }, g_packets{ 0 };

    // The registers are accessed little endian (lwbrx/stwbrx), i.e. host byte order here.
    uint32_t* Register(uint32_t offset)
    {
        return reinterpret_cast<uint32_t*>(g_memory.base + kMmioBase + offset);
    }

    uint32_t TakeRegister(uint32_t offset)
    {
        return __atomic_exchange_n(Register(offset), 0u, __ATOMIC_ACQ_REL);
    }

    // XMA_CONTEXT_DATA dwords are big endian in guest memory.
    uint32_t* ContextWord(uint32_t index, uint32_t word)
    {
        return reinterpret_cast<uint32_t*>(g_memory.base + g_arrayGuest + index * kContextSize + word * 4);
    }

    uint32_t Load(uint32_t index, uint32_t word) { return ByteSwap(*ContextWord(index, word)); }
    void Store(uint32_t index, uint32_t word, uint32_t value) { *ContextWord(index, word) = ByteSwap(value); }

    uint32_t Bits(uint32_t value, uint32_t shift, uint32_t count) { return (value >> shift) & ((1u << count) - 1); }
    uint32_t SetBits(uint32_t value, uint32_t shift, uint32_t count, uint32_t bits)
    {
        const uint32_t mask = ((1u << count) - 1) << shift;
        return (value & ~mask) | ((bits << shift) & mask);
    }

    void ClearContext(uint32_t index)
    {
        uint32_t d0 = Load(index, 0), d1 = Load(index, 1), d9 = Load(index, 9);
        d0 = SetBits(d0, 20, 1, 0); // input_buffer_0_valid
        d0 = SetBits(d0, 21, 1, 0); // input_buffer_1_valid
        d0 = SetBits(d0, 27, 5, 0); // output_buffer_write_offset
        d1 = SetBits(d1, 31, 1, 0); // output_buffer_valid
        d9 = SetBits(d9, 0, 5, 0);  // output_buffer_read_offset
        Store(index, 0, d0);
        Store(index, 1, d1);
        Store(index, 9, d9);
        if (g_playbacks[index] != nullptr)
            g_playbacks[index]->currentFrameRemainingSubframes = 0;
    }

    std::atomic<uint32_t> g_frames{ 0 };

    uint32_t GuestFromPhysical(uint32_t address)
    {
        return address == 0 ? 0 : ((address & 0x1FFFFFFF) | 0xA0000000);
    }

    // Atomically update a context dword: replace the bits in `mask` with `value` and clear the
    // bits in `clear`, leaving whatever the game changed in the meantime alone.
    void UpdateWord(uint32_t index, uint32_t word, uint32_t mask, uint32_t value, uint32_t clear)
    {
        uint32_t* p = ContextWord(index, word);
        uint32_t expected = __atomic_load_n(p, __ATOMIC_ACQUIRE);
        while (true)
        {
            uint32_t current = ByteSwap(expected);
            uint32_t updated = ((current & ~mask) | (value & mask)) & ~clear;
            if (updated == current)
                return;
            if (__atomic_compare_exchange_n(p, &expected, ByteSwap(updated), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
                return;
        }
    }

    // RELIBERTY_XMA_TRACE=<file>: one line per context run that changed something (debugging).
    FILE* TraceFile()
    {
        static FILE* s_file = [] { const char* path = Debug::Get("XMA_TRACE"); return path ? fopen(path, "w") : nullptr; }();
        return s_file;
    }

    // Decode an enabled context (Xenia's XmaContextNew logic, apu/xma_decoder.cpp).
    void RunContext(uint32_t index)
    {
        const uint32_t d0 = Load(index, 0), d1 = Load(index, 1), d2 = Load(index, 2), d3 = Load(index, 3);
        const uint32_t d4 = Load(index, 4), d9 = Load(index, 9);
        if (!Bits(d1, 31, 1) || !(Bits(d0, 20, 1) || Bits(d0, 21, 1)))
            return; // output buffer not valid or no input queued

        const uint32_t blockCount = Bits(d0, 22, 5);
        const uint32_t outputPtr = GuestFromPhysical(Load(index, 7));
        if (blockCount == 0 || outputPtr == 0)
            return;

        static constexpr uint32_t kSampleRates[4] = { 24000, 32000, 44100, 48000 };
        const uint32_t channels = Bits(d1, 29, 1) ? 2 : 1;
        const uint32_t sampleRate = kSampleRates[Bits(d1, 27, 2)];
        const uint32_t subframes = std::max<uint32_t>(1, Bits(d1, 20, 4));

        XmaPlayback*& pb = g_playbacks[index];
        if (pb == nullptr || pb->channelCount != channels || pb->sampleRate != sampleRate)
        {
            static uint32_t s_logged = 0;
            if (s_logged++ < 300)
                LOGF_IMPL(Utility, "XmaHw", "context {} playback: {} ch {} Hz, {} subframes, output {} blocks at 0x{:08X}", index, channels, sampleRate, subframes, blockCount, outputPtr);
            delete pb;
            pb = new XmaPlayback(sampleRate, 0, channels, subframes);
        }
        pb->subframes = subframes;
        pb->inputBuffer1 = GuestFromPhysical(Load(index, 5));
        pb->inputBuffer2 = GuestFromPhysical(Load(index, 6));
        pb->inputBuffer1Size = Bits(d0, 0, 12);
        pb->inputBuffer2Size = Bits(d1, 0, 12);
        pb->inputBuffer1Valid = Bits(d0, 20, 1);
        pb->inputBuffer2Valid = Bits(d0, 21, 1);
        pb->currentBuffer = Bits(d4, 31, 1);
        pb->inputBufferReadOffset = std::max<uint32_t>(32, Bits(d2, 0, 26));
        pb->outputBuffer = outputPtr;
        pb->outputBufferBlockCount = blockCount;
        pb->outputBufferWriteOffset = Bits(d0, 27, 5);
        pb->outputBufferReadOffset = Bits(d9, 0, 5);
        pb->outputBufferValid = 1;
        pb->numLoops = Bits(d0, 12, 8);
        pb->loopStartOffset = Bits(d3, 0, 26);
        pb->loopEndOffset = Bits(d4, 0, 26);

        // One pass of the decoder loop (DecoderThreadFunc without the waiting).
        const int32_t minimumSubframeDecodeCount = int32_t(pb->subframes * pb->channelCount) - 1;
        const size_t capacity = size_t(blockCount) * 256;
        pb->outputRb = RingBuffer(g_memory.base + outputPtr, capacity);
        pb->outputRb.set_read_offset(pb->outputBufferReadOffset * 256);
        pb->outputRb.set_write_offset(pb->outputBufferWriteOffset * 256);
        pb->remainingSubframeBlocksInOutputBuffer = int32_t(pb->outputRb.write_count() / 256);
        while (pb->remainingSubframeBlocksInOutputBuffer >= minimumSubframeDecodeCount && pb->remainingSubframeBlocksInOutputBuffer > 0)
        {
            const bool hadFrame = pb->currentFrameRemainingSubframes > 0;
            Decode(pb);
            if (!hadFrame && pb->currentFrameRemainingSubframes > 0)
                ++g_frames;
            const int32_t before = pb->remainingSubframeBlocksInOutputBuffer;
            Consume(pb);
            g_blocks += uint32_t(before - pb->remainingSubframeBlocksInOutputBuffer);
            if (!pb->IsAnyInputBufferValid() || before == pb->remainingSubframeBlocksInOutputBuffer)
                break;
        }
        const uint32_t writeOffset = uint32_t(pb->outputRb.write_offset() / 256);
        // RELIBERTY_XMA_DUMP=<ctx>,<ctx>...: append each listed context's decoded output (big endian
        // s16 as written to the ring) to <debug dir>/xma-<ctx>.s16.
        {
            static const std::array<FILE*, kContextCount> s_dumps = [] {
                std::array<FILE*, kContextCount> files{};
                if (const char* list = Debug::Get("XMA_DUMP"))
                {
                    for (const char* p = list; *p;)
                    {
                        char* end;
                        const unsigned long ctx = strtoul(p, &end, 10);
                        if (end == p) break;
                        if (ctx < kContextCount)
                            files[ctx] = OpenHostFile(Debug::LiveDirectory() / fmt::format("xma-{}.s16", ctx), "wb");
                        p = *end ? end + 1 : end;
                    }
                }
                return files;
            }();
            if (FILE* dump = s_dumps[index])
            {
                fflush(dump);
                if (pb->frameTrace == nullptr)
                {
                    pb->frameTrace = OpenHostFile(Debug::LiveDirectory() / fmt::format("xma-{}.frames", index), "a");
                    if (pb->frameTrace)
                        setvbuf(pb->frameTrace, nullptr, _IOLBF, 0);
                }
                for (uint32_t block = Bits(d0, 27, 5); block != writeOffset; block = (block + 1) % blockCount)
                    fwrite(g_memory.base + outputPtr + block * 256, 256, 1, dump);
            }
        }
        if (FILE* trace = TraceFile())
        {
            static const auto s_start = std::chrono::steady_clock::now();
            const bool changed = writeOffset != Bits(d0, 27, 5) || pb->inputBufferReadOffset != Bits(d2, 0, 26) ||
                pb->currentBuffer != Bits(d4, 31, 1) || pb->inputBuffer1Valid != Bits(d0, 20, 1) || pb->inputBuffer2Valid != Bits(d0, 21, 1);
            if (changed)
                fprintf(trace, "%.3f ctx %u rate %u blocks %u w %u->%u r %u buf %u->%u valid %u%u->%u%u in0 %08X/%u in1 %08X/%u roff %u->%u rem %d left %u\n",
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - s_start).count(), index, sampleRate, blockCount,
                    Bits(d0, 27, 5), writeOffset, Bits(d9, 0, 5), Bits(d4, 31, 1), pb->currentBuffer,
                    Bits(d0, 20, 1), Bits(d0, 21, 1), pb->inputBuffer1Valid, pb->inputBuffer2Valid,
                    pb->inputBuffer1, Bits(d0, 0, 12), pb->inputBuffer2, Bits(d1, 0, 12),
                    Bits(d2, 0, 26), pb->inputBufferReadOffset, pb->remainingSubframeBlocksInOutputBuffer, pb->currentFrameRemainingSubframes);
        }

        // Write back what the hardware owns.
        uint32_t clear0 = 0;
        if (Bits(d0, 20, 1) && !pb->inputBuffer1Valid) clear0 |= 1u << 20;
        if (Bits(d0, 21, 1) && !pb->inputBuffer2Valid) clear0 |= 1u << 21;
        UpdateWord(index, 0, 0x1Fu << 27, writeOffset << 27, clear0);
        UpdateWord(index, 0, 0xFFu << 12, uint32_t(pb->numLoops) << 12, 0);
        UpdateWord(index, 2, 0x3FFFFFF, pb->inputBufferReadOffset, 0);
        UpdateWord(index, 4, 1u << 31, pb->currentBuffer << 31, 0);
        if (clear0 != 0)
            ++g_packets;
    }

    std::mutex g_sweepMutex;
    std::atomic<bool> g_initialized{ false };

    // One pass of the hardware: take kick/lock/clear requests, then run every enabled context.
    void Sweep()
    {
        std::lock_guard lock(g_sweepMutex);
        static uint32_t rotating = 0;
        for (uint32_t r = 0; r < 10; r++)
        {
            if (uint32_t kick = TakeRegister(REG_CONTEXT_KICK + r * 4))
            {
                for (uint32_t bit = 0; bit < 32; bit++)
                {
                    if ((kick >> bit) & 1)
                    {
                        const uint32_t index = r * 32 + bit;
                        if (index < kContextCount)
                        {
                            g_enabled[index] = true;
                            ++g_kicks;
                        }
                    }
                }
            }
            if (uint32_t lock = TakeRegister(REG_CONTEXT_LOCK + r * 4))
            {
                for (uint32_t bit = 0; bit < 32; bit++)
                {
                    const uint32_t index = r * 32 + bit;
                    if (((lock >> bit) & 1) && index < kContextCount)
                        g_enabled[index] = false;
                }
            }
            if (uint32_t clear = TakeRegister(REG_CONTEXT_CLEAR + r * 4))
            {
                for (uint32_t bit = 0; bit < 32; bit++)
                {
                    const uint32_t index = r * 32 + bit;
                    if (((clear >> bit) & 1) && index < kContextCount)
                        ClearContext(index);
                }
            }
        }

        for (uint32_t i = 0; i < kContextCount; i++)
        {
            if (g_enabled[i])
                RunContext(i);
        }

        // The XDK waits for the hardware to step past a context after locking it.
        rotating = (rotating + 1) % kContextCount;
        *Register(REG_CURRENT_CONTEXT_INDEX) = rotating;
        *Register(REG_NEXT_CONTEXT_INDEX) = (rotating + 1) % kContextCount;

    }

    void WorkerThread()
    {
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
        pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
        auto lastStats = std::chrono::steady_clock::now();
        while (true)
        {
            Sweep();

            const auto now = std::chrono::steady_clock::now();
            if (now - lastStats > std::chrono::seconds(10))
            {
                lastStats = now;
                uint32_t enabled = 0;
                for (auto& e : g_enabled)
                    enabled += e ? 1 : 0;
                LOGF_IMPL(Utility, "XmaHw", "kicks={} enabled={} frames={} blocks={} buffersDone={}", g_kicks.load(), enabled, g_frames.load(), g_blocks.load(), g_packets.load());
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
}

// Called by the audio thread right before the game's mixer runs: the hardware decodes within
// microseconds of a kick, so a voice started in this mixer frame finds its data. With only the
// 1 ms worker, a stream kicked just before could start a mixer frame (5.3 ms) late; music plays
// as two mono streams, so that put left and right a frame apart.
void Pump()
{
    if (g_initialized)
        Sweep();
}

void Initialize()
{
    static std::once_flag s_once;
    std::call_once(s_once, []
    {
        void* array = g_userHeap.AllocPhysical(kContextCount * kContextSize, 256);
        memset(array, 0, kContextCount * kContextSize);
        g_arrayGuest = g_memory.MapVirtual(array);
        *Register(REG_CONTEXT_ARRAY_ADDRESS) = g_arrayGuest & 0x1FFFFFFF; // physical, little endian
        LOGF_IMPL(Utility, "XmaHw", "XMA context array at 0x{:08X}", g_arrayGuest);
        g_initialized = true;
        std::thread(WorkerThread).detach();
    });
}

uint32_t CreateContext()
{
    Initialize();
    std::lock_guard lock(g_allocMutex);
    for (uint32_t i = 0; i < kContextCount; i++)
    {
        if (!g_allocated[i])
        {
            g_allocated[i] = true;
            g_enabled[i] = false;
            memset(g_memory.base + g_arrayGuest + i * kContextSize, 0, kContextSize);
            return g_arrayGuest + i * kContextSize;
        }
    }
    return 0;
}

void ReleaseContext(uint32_t context)
{
    if (g_arrayGuest == 0 || context < g_arrayGuest)
        return;
    const uint32_t index = (context - g_arrayGuest) / kContextSize;
    if (index >= kContextCount)
        return;
    std::lock_guard lock(g_allocMutex);
    g_enabled[index] = false;
    g_allocated[index] = false;
    memset(g_memory.base + context, 0, kContextSize);
}
}
