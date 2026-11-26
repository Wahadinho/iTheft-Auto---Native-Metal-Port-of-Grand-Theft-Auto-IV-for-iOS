// GTA IV's edge anti-aliasing without MSAA (LibertyRecomp's Xenos bridge). On the console the
// G-buffer is drawn with 2x MSAA and PS_AAMergeFragments (deferred_lighting/62) compares the two
// samples of RT0: a pixel whose samples differ lies on a geometry edge, and the neighbour the
// second sample resembles is across the edge. It stores that direction in G-buffer 2 alpha as a
// code/255 (bit 0 up, 1 right, 2 down, 3 left; the highest set bit counts), and the final
// composite (rage_postfx/12-19) blends the pixel 50/50 with a tap on that side. Host surfaces
// have one sample, so every code was 0 and the blend never ran.
//
// This pass writes the codes from the scene depth instead, into the alpha channel only (the
// pipeline's write mask). Depth is affine in 1 / z across a plane in either depth convention,
// so its second difference is zero inside a surface and large at silhouettes and creases.
//
// Push constants: the depth texture's descriptor; bit 31 of the flags: reversed depth (far = 0,
// GTA IV's), bits 0-15: the threshold on the second difference relative to the pixel's 1 / z, in 1/65536.

struct EdgeCodesConstants
{
    uint DepthDescriptorIndex;
    uint Flags;
};

[[vk::push_constant]] ConstantBuffer<EdgeCodesConstants> g_Push : register(b3, space4);

[[vk::binding(0, 0)]] Texture2D<float4> g_Texture2DDescriptorHeap[] : register(t0, space0);

float4 shaderMain(in float4 position : SV_Position) : SV_Target
{
    Texture2D<float4> depth = g_Texture2DDescriptorHeap[g_Push.DepthDescriptorIndex];
    uint width, height;
    depth.GetDimensions(width, height);
    const int2 p = int2(position.xy);
    const int2 maxP = int2(width, height) - 1;
    const bool reversed = (g_Push.Flags & 0x80000000) != 0;
    const float threshold = float(g_Push.Flags & 0xFFFF) / 65536.0;

    // 1 / z up to a constant factor (far plane at 0).
    float w[5];
    const int2 offsets[5] = { int2(0, 0), int2(0, -1), int2(1, 0), int2(0, 1), int2(-1, 0) };
    [unroll]
    for (int i = 0; i < 5; i++)
    {
        float d = depth.Load(int3(clamp(p + offsets[i], 0, maxP), 0)).r;
        w[i] = reversed ? d : 1.0 - d;
    }

    const float scale = 1.0 / max(w[0], 1e-6);
    const float vertical = abs(w[1] + w[3] - 2.0 * w[0]) * scale;
    const float horizontal = abs(w[2] + w[4] - 2.0 * w[0]) * scale;
    uint code = 0;
    if (max(vertical, horizontal) > threshold)
    {
        // The neighbour across the edge: the one furthest from this pixel in the stronger direction.
        if (vertical >= horizontal)
            code = abs(w[1] - w[0]) >= abs(w[3] - w[0]) ? 1 : 4;
        else
            code = abs(w[2] - w[0]) >= abs(w[4] - w[0]) ? 2 : 8;
    }
    return float4(0.0, 0.0, 0.0, float(code) / 255.0);
}
