#include "copy_common.hlsli"

// EDRAM aliasing (LibertyRecomp's Xenos bridge): a k_8_8_8_8 color surface was written over the
// EDRAM of a depth buffer, which is then used as depth. The 32-bit EDRAM word of the color is
// R | G << 8 | B << 16 | A << 24; read as D24FS8 its upper 24 bits are the depth (20e4 float) and
// the lower 8 bits the stencil (restored by xenos_color_to_stencil_ps).

Texture2D<float4> g_Texture2DDescriptorHeap[] : register(t0, space0);

float Float20e4ToFloat32(uint f24)
{
    uint mantissa = f24 & 0xFFFFF;
    uint exponent = f24 >> 20;
    if (exponent == 0)
    {
        if (mantissa == 0)
            return 0.0;
        // Normalize the denormal (as Xenia's xenos::Float20e4To32).
        uint lzcnt = 31 - firstbithigh(mantissa) - 11;
        exponent = uint(1 - int(lzcnt));
        mantissa = (mantissa << lzcnt) & 0xFFFFF;
    }
    return asfloat(((exponent + 112) << 23) | (mantissa << 3));
}

float shaderMain(in float4 position : SV_Position) : SV_Depth
{
    float4 color = g_Texture2DDescriptorHeap[g_PushConstants.ResourceDescriptorIndex & 0xFFFFFF].Load(int3(position.xy, 0));
    uint4 bytes = uint4(round(saturate(color) * 255.0));
    uint word = bytes.r | (bytes.g << 8) | (bytes.b << 16) | (bytes.a << 24);
    return Float20e4ToFloat32(word >> 8);
}
