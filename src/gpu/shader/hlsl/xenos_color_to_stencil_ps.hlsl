#include "copy_common.hlsli"

// Stencil half of xenos_color_to_depth_ps: one pass per stencil bit (push constant bits 24-31),
// drawn with that bit as the stencil write mask and REPLACE with 0xFF; pixels whose stencil byte
// (the color's red channel) has the bit clear are discarded.

Texture2D<float4> g_Texture2DDescriptorHeap[] : register(t0, space0);

void shaderMain(in float4 position : SV_Position)
{
    float4 color = g_Texture2DDescriptorHeap[g_PushConstants.ResourceDescriptorIndex & 0xFFFFFF].Load(int3(position.xy, 0));
    uint stencil = uint(round(saturate(color.r) * 255.0));
    uint bit = g_PushConstants.ResourceDescriptorIndex >> 24;
    if (((stencil >> bit) & 1) == 0)
        discard;
}
