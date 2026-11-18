#pragma once

#include <cstdint>

// Minimal Xenos command processor.
//
// The game's own (statically linked) Direct3D code builds PM4 command buffers and submits them
// through the ring buffer, then waits on fences that the GPU writes back. Nothing renders here
// (drawing packets are skipped); this executes the synchronisation side of the stream (ring
// read pointer, memory/fence writes, scratch registers, waits and interrupts) and delivers
// vblank interrupts, so the game's render and main loops can run.
namespace GpuCP
{
    // Guest address for a GPU (physical) address. Physical memory lives at 0xA0000000.
    uint32_t GpuToGuest(uint32_t gpuAddress);

    void InitializeRingBuffer(uint32_t ringAddress, uint32_t sizeLog2);
    void EnableReadPointerWriteBack(uint32_t writebackAddress, uint32_t blockSizeLog2);
    void SetInterruptCallback(uint32_t callback, uint32_t userData);

    // VdSwap: fill the 64 dwords the caller reserved in its command buffer.
    void WriteSwapPacket(uint32_t bufferAddress);

    // Called when the game creates a shader: maps the GPU address of its microcode copy to the
    // guest shader container, so shader loads in the command stream (IM_LOAD) can be matched with
    // the recompiled shader cache.
    // The game frees the container after creating the shader, so a host copy is kept.
    void RegisterShaderMicrocode(uint32_t microcodeAddress, const uint8_t* container, uint32_t containerSize);

    // A draw (or resolve) packet, passed to Video::XenosDraw with the register state current.
    struct DrawInfo
    {
        uint32_t primitiveType;
        uint32_t count;            // vertices or indices
        uint32_t indexAddress;     // GPU address, 0 = not indexed
        uint32_t indexEndian;
        bool index32;
        uint32_t vertexShaderAddress; // microcode GPU addresses from IM_LOAD
        uint32_t pixelShaderAddress;
        // Unmatched immediate (IM_LOAD_IMMEDIATE) microcode, raw guest words; null otherwise.
        const uint32_t* vertexShaderImmediate;
        uint32_t vertexShaderImmediateSize;
        const uint32_t* pixelShaderImmediate;
        uint32_t pixelShaderImmediateSize;
        uint32_t packetAddress;    // guest address of the draw packet in an indirect buffer, 0 in the ring
        bool predicated;           // packet is predicated (executes only for the selected bins)
    };

    // Destination of the most recent resolve (EDRAM copy); the frontbuffer at swap time.
    uint32_t GetLastResolveAddress();
    // The display gamma ramp the game programmed (256 entries, 10:10:10 red/green/blue in bits
    // 20/10/0); false until a complete table was written.
    bool GetGammaRamp(uint32_t (&ramp)[256]);
    // Current predication bin select (which predicated tile the commands belong to).
    uint64_t GetBinSelect();
    uint64_t GetBinMask();

    // Shader constants written since the last call: ALU constants per block of 4 registers
    // (bit n = registers 4n..4n+3; vertex = c0-c255, pixel = c256-c511), fetch constant slots
    // (bit n = slot n) and the boolean constants.
    struct ConstantDirty
    {
        uint64_t vertex;
        uint64_t pixel;
        uint32_t fetch;
        bool booleans;
    };
    ConstantDirty TakeConstantDirty();
    // Log every draw, indirect buffer and bin packet (with address and predication) until turned off.
    void SetPacketTrace(bool enable);
    const uint8_t* FindShaderContainer(uint32_t microcodeAddress);
}
