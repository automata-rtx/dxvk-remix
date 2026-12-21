#include "dusklight_atmosphere.slangh"

layout(rgba16f, binding = 0) RWTexture2D<float4> result;

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint2 p : SV_DispatchThreadID)
{
  result[p] = float4(atmoTransmittance((float2(p) + 0.5) / float2(256, 64)), 1.0);
}
