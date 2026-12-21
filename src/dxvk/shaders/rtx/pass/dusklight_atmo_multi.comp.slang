#include "dusklight_atmosphere.slangh"

layout(rgba16f, binding = 0) RWTexture2D<float4> result;
layout(binding = 1) Texture2D<float4> trans;
layout(binding = 2) SamplerState linearClamp;

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint2 p : SV_DispatchThreadID)
{
  result[p] = float4(atmoMulti((float2(p) + 0.5) / 32.0, trans, linearClamp), 1.0);
}
