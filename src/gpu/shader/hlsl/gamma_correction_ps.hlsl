#include "../../../../tools/XenosRecomp/XenosRecomp/shader_common.h"

#ifdef __spirv__

#define g_Gamma vk::RawBufferLoad<float>(g_PushConstants.SharedConstants + 0)
#define g_TextureDescriptorIndex vk::RawBufferLoad<uint>(g_PushConstants.SharedConstants + 4)

#define g_ViewportOffset vk::RawBufferLoad<int2>(g_PushConstants.SharedConstants + 8)
#define g_ViewportSize vk::RawBufferLoad<int2>(g_PushConstants.SharedConstants + 16)
#define g_ContentSize vk::RawBufferLoad<int2>(g_PushConstants.SharedConstants + 24)
#define g_UseGammaRamp vk::RawBufferLoad<uint>(g_PushConstants.SharedConstants + 32)
#define g_GammaRamp(i) vk::RawBufferLoad<uint>(g_PushConstants.SharedConstants + 36 + (i) * 4)
#define g_SmoothScaling vk::RawBufferLoad<uint>(g_PushConstants.SharedConstants + 1060)

#else

cbuffer SharedConstants : register(b2, space4)
{
    float g_Gamma;
    uint g_TextureDescriptorIndex;
    int2 g_ViewportOffset;
    int2 g_ViewportSize;
    int2 g_ContentSize;
    uint g_UseGammaRamp;
    uint g_GammaRampEntries[256];
    uint g_SmoothScaling;
};
#define g_GammaRamp(i) g_GammaRampEntries[i]

#endif

float4 shaderMain(in float4 position : SV_Position) : SV_Target
{
    Texture2D<float4> texture = g_Texture2DDescriptorHeap[g_TextureDescriptorIndex];
    
    int2 movedPosition = int2(position.xy) - g_ViewportOffset;
    bool boxed = any(movedPosition < 0) || any(movedPosition >= g_ViewportSize);
    if (boxed) movedPosition = 0;
    
    // Scale when the presented texture is not the viewport size (the frontbuffer is 1280x720).
    uint textureWidth, textureHeight;
    texture.GetDimensions(textureWidth, textureHeight);
    // Only the top-left content region of a (square) EDRAM surface is the frontbuffer.
    if (g_ContentSize.x > 0 && g_ContentSize.y > 0)
    {
        textureWidth = g_ContentSize.x;
        textureHeight = g_ContentSize.y;
    }
    float2 scale = float2(textureWidth, textureHeight) / float2(g_ViewportSize);
    float4 color;
    if (boxed)
    {
        color = 0.0;
    }
    else if (g_SmoothScaling != 0 && any(int2(textureWidth, textureHeight) != g_ViewportSize))
    {
        // Bilinear, clamped to the content region (a square EDRAM surface holds more than the
        // frontbuffer): a 1280x720 image enlarged by a non-integer factor without blocky texels.
        float2 source = (float2(movedPosition) + 0.5) * scale - 0.5;
        int2 maxTexel = int2(textureWidth, textureHeight) - 1;
        int2 base = int2(floor(source));
        float2 f = source - float2(base);
        int2 t0 = clamp(base, 0, maxTexel), t1 = clamp(base + 1, 0, maxTexel);
        float4 c00 = texture.Load(int3(t0.x, t0.y, 0)), c10 = texture.Load(int3(t1.x, t0.y, 0));
        float4 c01 = texture.Load(int3(t0.x, t1.y, 0)), c11 = texture.Load(int3(t1.x, t1.y, 0));
        color = lerp(lerp(c00, c10, f.x), lerp(c01, c11, f.x), f.y);
    }
    else
    {
        int2 texel = int2(float2(movedPosition) * scale);
        color = texture.Load(int3(texel, 0));
    }
    if (g_UseGammaRamp != 0)
    {
        // The 360's scanout gamma ramp: the 8 bpc value indexes 256 entries of 10:10:10 output.
        uint3 index = uint3(round(saturate(color.rgb) * 255.0));
        color.r = float((g_GammaRamp(index.r) >> 20) & 0x3FF) / 1023.0;
        color.g = float((g_GammaRamp(index.g) >> 10) & 0x3FF) / 1023.0;
        color.b = float(g_GammaRamp(index.b) & 0x3FF) / 1023.0;
    }
    color.rgb = pow(color.rgb, g_Gamma);
    return color;
}
