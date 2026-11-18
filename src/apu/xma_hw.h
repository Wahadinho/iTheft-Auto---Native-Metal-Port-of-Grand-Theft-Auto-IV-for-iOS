#pragma once

#include <cstdint>

// Xbox 360 XMA decoder hardware (MMIO at 0x7FEA0000), modelled after Xenia's XmaDecoder.
//
// The kernel owns an array of 320 64-byte hardware contexts and publishes its physical address
// in register 0x1800; the game's (inlined XDK) XMA code computes context indices from it and
// enables, disables and clears contexts by setting bits in the kick (0x1940), lock (0x1980) and
// clear (0x19C0) registers. A worker thread picks those up and runs the enabled contexts.
// Enabled contexts are decoded with Xenia's XMA context logic (apu/xma_decoder.cpp, ffmpeg
// xmaframes) straight into the game's output ring.
namespace XmaHw
{
    void Initialize();
    uint32_t CreateContext();             // guest address of a free context, 0 if none
    void ReleaseContext(uint32_t context);
    void Pump();                          // run the hardware once now (audio thread, before mixing)
}
