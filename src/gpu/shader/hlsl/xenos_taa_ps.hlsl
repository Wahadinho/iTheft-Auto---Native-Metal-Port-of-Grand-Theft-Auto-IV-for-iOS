// Temporal anti-aliasing for GTA IV (LibertyRecomp's Xenos bridge, issue #47).
//
// The console rendered the G-buffer with 2x MSAA; the host renders one sample, so sub-pixel
// geometry, specular sparkle and alpha-tested edges shimmer while the camera moves. This pass
// accumulates the final composite (rage_postfx/12-19, tonemapped LDR) over frames:
//
// - The bridge jitters gWorldViewProj (vertex shader registers c8-c11, tagged by XenosRecomp) by
//   a sub-pixel Halton offset each frame, and records the unjittered matrix, the viewport
//   registers it drew with and the depth surface for every scene draw (reprojecting with the
//   unjittered matrices keeps the history on the centred grid). The composite's slot 1 is that depth
//   surface's resolve, so at the composite the current and previous frame's matrices are known.
// - This pass reconstructs each pixel's clip position from its depth and the current frame's
//   inverse matrix, reprojects it with the previous frame's matrix, and samples the accumulated
//   history at that position (manual bilinear, no sampler state needed).
// - The history is clamped to the current frame's 3x3 neighbourhood min/max (per channel), which
//   bounds ghosting of moving objects when the reprojection is wrong - there are no per-object
//   motion vectors, camera reprojection only.
// - Output 0 goes back into the composite target (so the resolve and present pick it up like the
//   console's frame), output 1 is the new history. A copy of the composite output is passed as
//   the current frame's colour (a render target cannot be sampled while it is bound).
//
// Push constants (SharedConstants root descriptor, see TaaConstants in xenos_bridge.inl):
// matrices as 4 rows in the row-vector convention clip = p.x*m0 + p.y*m1 + p.z*m2 + m3 (the same
// convention the scene draw clip-bounds debug log uses for c8-c11).

#include "../../../../tools/XenosRecomp/XenosRecomp/shader_common.h"

#ifdef __spirv__

#define g_InvCurViewProj(INDEX) vk::RawBufferLoad<float4>(g_PushConstants.SharedConstants + (INDEX) * 16, 0x10)
#define g_PrevViewProj(INDEX) vk::RawBufferLoad<float4>(g_PushConstants.SharedConstants + 64 + (INDEX) * 16, 0x10)
#define g_CurXScale vk::RawBufferLoad<float4>(g_PushConstants.SharedConstants + 128)
#define g_CurZScale vk::RawBufferLoad<float2>(g_PushConstants.SharedConstants + 144)
#define g_PrevXScale vk::RawBufferLoad<float4>(g_PushConstants.SharedConstants + 160)
#define g_HalfPixel vk::RawBufferLoad<float4>(g_PushConstants.SharedConstants + 176)  // xy: current, zw: previous frame
#define g_Params vk::RawBufferLoad<float4>(g_PushConstants.SharedConstants + 192)     // x: renderScale, y: historyBlend, z: velocityReject, w: flags
#define g_Size vk::RawBufferLoad<int4>(g_PushConstants.SharedConstants + 208)          // xy: width/height
#define g_Descriptors vk::RawBufferLoad<uint4>(g_PushConstants.SharedConstants + 224)   // x: current, y: depth, z: history

#else

cbuffer SharedConstants : register(b2, space4)
{
    float4 g_InvCurViewProjRows[4] : packoffset(c0);
    float4 g_PrevViewProjRows[4] : packoffset(c4);
    float4 g_CurXScale : packoffset(c8);   // xScale, xOffset, yScale, yOffset (guest pixels)
    float2 g_CurZScale : packoffset(c9);   // zScale, zOffset
    float4 g_PrevXScale : packoffset(c10);
    float4 g_HalfPixel : packoffset(c11);
    float4 g_Params : packoffset(c12);
    int4 g_Size : packoffset(c13);
    uint4 g_Descriptors : packoffset(c14);
};

#define g_InvCurViewProj(INDEX) g_InvCurViewProjRows[INDEX]
#define g_PrevViewProj(INDEX) g_PrevViewProjRows[INDEX]

#endif

#define TAA_FLAG_RESET 1

struct PSOutput
{
    float4 color : SV_Target0;   // back into the composite target
    float4 history : SV_Target1; // the new history
};

float4 ApplyRows(float4 p, float4 m0, float4 m1, float4 m2, float4 m3)
{
    return p.x * m0 + p.y * m1 + p.z * m2 + m3;
}

// Manual bilinear (the present pass's SmoothScaling pattern): no sampler descriptor needed.
float4 SampleHistory(Texture2D<float4> history, float2 px, int2 maxP)
{
    float2 s = px - 0.5;
    int2 b = int2(floor(s));
    float2 f = s - float2(b);
    int2 t0 = clamp(b, int2(0, 0), maxP), t1 = clamp(b + int2(1, 1), int2(0, 0), maxP);
    float4 c00 = history.Load(int3(t0.x, t0.y, 0));
    float4 c10 = history.Load(int3(t1.x, t0.y, 0));
    float4 c01 = history.Load(int3(t0.x, t1.y, 0));
    float4 c11 = history.Load(int3(t1.x, t1.y, 0));
    return lerp(lerp(c00, c10, f.x), lerp(c01, c11, f.x), f.y);
}

PSOutput shaderMain(in float4 position : SV_Position)
{
    Texture2D<float4> current = g_Texture2DDescriptorHeap[g_Descriptors.x];
    Texture2D<float4> depth = g_Texture2DDescriptorHeap[g_Descriptors.y];
    Texture2D<float4> history = g_Texture2DDescriptorHeap[g_Descriptors.z];

    const int2 p = int2(position.xy);
    const int2 maxP = g_Size.xy - int2(1, 1);
    const float4 cur = current.Load(int3(p, 0));

    PSOutput output;
    output.color = cur;
    output.history = cur;

    if (g_Params.w == 0.0 && all(p >= int2(0, 0)) && all(p < g_Size.xy))
    {
        // Surface pixel -> clip position of this frame's draw. The translated shaders also shift
        // oPos by the D3D9 half-pixel offset (in NDC), the same constant every frame: undo it on
        // the way in and re-apply it on the way out, or the history is sampled half a pixel off.
        const float2 guest = (float2(p) + 0.5) / g_Params.x;
        const float2 ndc = float2(guest.x - g_CurXScale.y, guest.y - g_CurXScale.w) / float2(g_CurXScale.x, g_CurXScale.z) - g_HalfPixel.xy;
        const float zOverW = (depth.Load(int3(p, 0)).r - g_CurZScale.y) / g_CurZScale.x;

        const float4 world = ApplyRows(float4(ndc, zOverW, 1.0),
            g_InvCurViewProj(0), g_InvCurViewProj(1), g_InvCurViewProj(2), g_InvCurViewProj(3));
        const float4 prevClip = ApplyRows(world,
            g_PrevViewProj(0), g_PrevViewProj(1), g_PrevViewProj(2), g_PrevViewProj(3));

        const float2 prevNdc = prevClip.xy / max(prevClip.w, 1e-6);
        const float2 prevGuest = float2(g_PrevXScale.y, g_PrevXScale.w) + prevNdc * float2(g_PrevXScale.x, g_PrevXScale.z) + g_HalfPixel.zw;
        const float2 prevPx = prevGuest * g_Params.x - 0.5;

        // Camera reprojection only: above a velocity threshold the history is not trusted.
        const float velocity = length(float2(p) - prevPx);
        if (velocity < g_Params.z && all(prevPx > float2(-1.0, -1.0)) && all(prevPx < float2(g_Size.xy)))
        {
            // Clamp the history into the current frame's 3x3 neighbourhood (ghost bound).
            float4 lo = cur, hi = cur;
            [unroll]
            for (int y = -1; y <= 1; y++)
            {
                [unroll]
                for (int x = -1; x <= 1; x++)
                {
                    const float4 c = current.Load(int3(clamp(p + int2(x, y), int2(0, 0), maxP), 0));
                    lo = min(lo, c);
                    hi = max(hi, c);
                }
            }
            const float4 hist = clamp(SampleHistory(history, prevPx, maxP), lo, hi);
            output.color = lerp(cur, hist, g_Params.y);
            output.history = output.color;
        }
    }

    return output;
}
