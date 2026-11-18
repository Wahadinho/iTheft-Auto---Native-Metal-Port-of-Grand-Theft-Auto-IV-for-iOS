// EDRAM aliasing, reverse of xenos_color_to_depth_ps (LibertyRecomp's Xenos bridge): a depth
// buffer resolved to memory is fetched as a k_8_8_8_8 color texture. GTA IV's deferred lighting
// reads the G-buffer depth resolve that way to get the stencil byte (material flags). The 32-bit
// EDRAM word of D24(F)S8 is depth24 << 8 | stencil, and as k_8_8_8_8 its bytes are
// R = bits 0-7 (stencil), G = 8-15, B = 16-23, A = 24-31.

struct DepthToColorConstants
{
    uint DepthDescriptorIndex;
    uint StencilDescriptorIndex; // bit 31: the depth is unorm24 (k_24_8) instead of 20e4 (k_24_8_FLOAT)
};

[[vk::push_constant]] ConstantBuffer<DepthToColorConstants> g_Push : register(b3, space4);

[[vk::binding(0, 0)]] Texture2D<float4> g_Texture2DDescriptorHeap[] : register(t0, space0);
[[vk::binding(0, 0)]] Texture2D<uint4> g_UintTexture2DDescriptorHeap[] : register(t0, space1);

uint Float32To20e4(float value)
{
    uint bits = asuint(clamp(value, 0.0, 1.99999988));
    if (bits < 0x38800000) // below 2^-14: denormal in 20e4
    {
        uint shift = 113 - (bits >> 23);
        bits = shift < 24 ? (0x800000 | (bits & 0x7FFFFF)) >> shift : 0;
    }
    else
    {
        bits += 0xC8000000; // exponent bias 127 -> 15
    }
    return (bits >> 3) & 0xFFFFFF;
}

float4 shaderMain(in float4 position : SV_Position) : SV_Target
{
    float depth = g_Texture2DDescriptorHeap[g_Push.DepthDescriptorIndex].Load(int3(position.xy, 0)).r;
    uint stencil = g_UintTexture2DDescriptorHeap[g_Push.StencilDescriptorIndex & 0x7FFFFFFF].Load(int3(position.xy, 0)).r & 0xFF;
    uint depth24 = (g_Push.StencilDescriptorIndex & 0x80000000) != 0 ? uint(round(saturate(depth) * 16777215.0)) : Float32To20e4(depth);
    uint word = (depth24 << 8) | stencil;
    return float4(word & 0xFF, (word >> 8) & 0xFF, (word >> 16) & 0xFF, word >> 24) / 255.0;
}
