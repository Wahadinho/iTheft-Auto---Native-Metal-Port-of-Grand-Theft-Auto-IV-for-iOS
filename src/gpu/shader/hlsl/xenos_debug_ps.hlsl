// Debug pixel shader for the Xenos bridge: solid magenta in every render target, so geometry
// coverage is visible regardless of textures, constants or the game's own pixel shader.
#include "../../../../tools/XenosRecomp/XenosRecomp/shader_common.h"

struct Output
{
    float4 oC0 : SV_Target0;
    float4 oC1 : SV_Target1;
    float4 oC2 : SV_Target2;
    float4 oC3 : SV_Target3;
};

Output shaderMain(in float4 iPos : SV_Position)
{
    Output output;
    output.oC0 = float4(1.0, 0.0, 1.0, 1.0);
    output.oC1 = float4(1.0, 0.0, 1.0, 1.0);
    output.oC2 = float4(1.0, 0.0, 1.0, 1.0);
    output.oC3 = float4(1.0, 0.0, 1.0, 1.0);
    return output;
}
